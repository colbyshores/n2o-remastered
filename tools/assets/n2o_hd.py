#!/usr/bin/env python3
"""The upscaled art: Real-ESRGAN twice (4x each), colours matched to the original, then resized for a tier.

The method is ../mdk-sdl/mdk_3ds/tools/build_hd_mod.py's: clear texels are filled from their
neighbours, only tiling images wrap at the edges, and alpha goes through by itself. The upscaler's
output is kept in build-assets/masters by content, so each image is upscaled once.

usage: n2o_hd.py --disc disc/n2o.cue [--images 70,118] [--walls 13:12,0:3] [--name colour_sheet]
       writes build-assets/<name>.png: original, upscaler alone and corrected, side by side
"""
import argparse
import contextlib
import fcntl
import hashlib
import io
import os
import shutil
import stat
import subprocess
import tempfile
import urllib.request
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import n2o_pack as pack
import n2o_texture

URL = ("https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/"
       "realesrgan-ncnn-vulkan-20220424-ubuntu.zip")
SHA256 = "e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96"
TOOL = "realesrgan-ncnn-vulkan"
MODEL, FACTOR, MARGIN, MASTER = "realesrgan-x4plus", 4, 8, 512
# Lettering the GAN mangles (seen on build-assets/lettering_sheet.png): these keep the Lanczos resize.
# 71 is an S, and 88 is palettes rather than a picture. Checked and fine: 12, 48, 87, 91, 94, 102, 113, 116, 242.
KEEP_PLAIN = (49, 70, 71, 88, 97, 114, 118, 120, 225, 226, 240)
KEEP_PART = {119: (38, 42, 103, 64)}        # the logo: upscaled but for its small "nitrous oxide" (texels)
SOFT_WALLS = {(0, 1): 0.8, (0, 4): 0.8}     # stage 1's bricks: their highlights became cracked wood; share that is only enlarged
FEATHER = 2
SAME = 8                                    # of 255: one step of the PS1, so a texel that does not move
KEEP_PLAIN_WALLS = ((2, 4), (2, 6))         # (level, tile): letters carved in stone
MASTERS = Path(__file__).resolve().parents[2] / "build-assets" / "masters"
GPU = os.environ.get("N2O_GPU", "0")
TILE = 128                                  # small tiles keep the GPU responsive for others


@contextlib.contextmanager
def only_one(folder=MASTERS):
    """Waits until nobody else here uses the upscaler, and gives a temporary folder beside the masters."""
    folder.mkdir(parents=True, exist_ok=True)
    with open(folder / ".lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        with tempfile.TemporaryDirectory(prefix="work-", dir=folder) as work:
            yield Path(work)


def install(tools):
    """Path of the upscaler, downloaded once and checked against its pinned hash."""
    folder = Path(tools) / "realesrgan"
    if (folder / TOOL).is_file():
        return folder / TOOL
    Path(tools).mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="download-", dir=tools) as download:
        archive, unpacked = Path(download) / "download.zip", Path(download) / "unpacked"
        with urllib.request.urlopen(URL, timeout=60) as response, open(archive, "wb") as out:
            shutil.copyfileobj(response, out)
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        if digest != SHA256:
            raise RuntimeError(f"upscaler archive has SHA-256 {digest}, expected {SHA256}")
        with zipfile.ZipFile(archive) as z:
            z.extractall(unpacked)
        tool = unpacked / TOOL
        tool.chmod(tool.stat().st_mode | stat.S_IXUSR)
        unpacked.rename(folder)
    return folder / TOOL


def run_gan(tool, images):
    """One 4x pass over {name: u8 [h, w, 3]}."""
    with only_one() as work:
        source, result = work / "in", work / "out"
        source.mkdir()
        result.mkdir()
        for name, pixels in images.items():
            Image.fromarray(pixels).save(source / f"{name}.png")
        done = subprocess.run([tool, "-i", source, "-o", result, "-n", MODEL, "-s", str(FACTOR),
                               "-g", GPU, "-t", str(TILE), "-j", "1:1:1", "-f", "png"],
                              cwd=tool.parent, capture_output=True, text=True)
        out = {}
        for name, pixels in images.items():
            path = result / f"{name}.png"
            if done.returncode or not path.exists():
                said = "\n".join((done.stdout + done.stderr).splitlines()[-10:])
                raise RuntimeError(f"{TOOL} failed (N2O_ART=plain does without it):\n{said}")
            out[name] = np.asarray(Image.open(path).convert("RGB"))
            if out[name].shape[0] != pixels.shape[0] * FACTOR:
                raise RuntimeError(f"{TOOL}: {name} has the wrong size")
        return out


def key_of(rgb, alpha, wrap):
    head = f"{MODEL} 2 passes v1 {rgb.shape} {wrap}".encode()
    return hashlib.sha256(head + rgb.tobytes() + alpha.tobytes()).hexdigest()[:32]


def two_passes(tool, jobs):
    """{key: (one pass RGBA, two passes RGBA)} for {key: (rgb, alpha, wrap)}, at 4x and 16x."""
    first, solid = {}, {}
    for key, (rgb, alpha, wrap) in jobs.items():
        mode = "wrap" if wrap else "edge"
        pad = ((MARGIN, MARGIN), (MARGIN, MARGIN))
        first[f"{key}-c"] = np.pad(n2o_texture.bleed(rgb, alpha > 0), (*pad, (0, 0)), mode=mode)
        solid[key] = bool((alpha == 255).all())
        if not solid[key]:
            first[f"{key}-a"] = np.repeat(np.pad(alpha, pad, mode=mode)[..., None], 3, axis=2)
    once = run_gan(tool, first)
    cut = MARGIN * FACTOR
    keep = cut - MARGIN                     # the second pass needs a margin too: it is already there
    twice = run_gan(tool, {name: p[keep:-keep, keep:-keep] for name, p in once.items()})

    def rgba(passes, key):
        colour = passes[f"{key}-c"][cut:-cut, cut:-cut]
        cover = np.full(colour.shape[:2], 255, np.uint8) if solid[key] else passes[f"{key}-a"][cut:-cut, cut:-cut, 1]
        return np.dstack([colour, cover])
    return {key: (rgba(once, key), rgba(twice, key)) for key in jobs}


def soften(pixels, wrap, sigma=2.0):
    """Gaussian blur of float [h, w, c]."""
    reach = int(3 * sigma)
    kernel = np.exp(-0.5 * (np.arange(-reach, reach + 1) / sigma) ** 2).astype(np.float32)
    kernel /= kernel.sum()
    for axis in (0, 1):
        pad = [(0, 0)] * 3
        pad[axis] = (reach, reach)
        wide, n = np.pad(pixels, pad, mode="wrap" if wrap else "edge"), pixels.shape[axis]
        pixels = sum(k * wide.take(np.arange(i, i + n), axis) for i, k in enumerate(kernel))
    return pixels


def spread(pixels, height, width, wrap):
    """Bicubic enlargement of float [h, w, c]."""
    h, w = pixels.shape[:2]
    pad = 4
    wide = np.pad(pixels, ((pad, pad), (pad, pad), (0, 0)), mode="wrap" if wrap else "edge").astype(np.float32)
    box = (pad, pad, pad + w, pad + h)
    return np.dstack([np.asarray(Image.fromarray(channel).resize((width, height), Image.Resampling.BICUBIC, box))
                      for channel in np.moveaxis(wide, -1, 0)])


def match(big, rgb, wrap):
    """Gives an upscaled picture the colours of its original, both u8 RGB. Three faults of the upscaler are undone:
    its tint (broad colours are the original's), its contrast (scaled to the original's, measured at the original's
    resolution) and the grain it wipes off (half of what is still missing texel by texel is put back, more the more
    contrast was lost). All of it would bring the PS1's dither patterns back too."""
    (h, w), (height, width) = rgb.shape[:2], big.shape[:2]
    out, want = big.astype(np.float32), rgb.astype(np.float32)

    def reduced(pixels):
        return pixels.reshape(h, height // h, w, width // w, 3).mean((1, 3))
    broad, broad_out = soften(want, wrap), soften(reduced(out), wrap)
    contrast = float(np.clip(((want - broad).std() + 0.01) / ((reduced(out) - broad_out).std() + 0.01), 0.5, 2))
    out = spread(broad, height, width, wrap) + (out - spread(broad_out, height, width, wrap)) * contrast
    out += spread(want - reduced(out), height, width, wrap) * 0.5 * max(contrast, 1)
    return np.rint(np.clip(out, 0, 255)).astype(np.uint8)


class Upscaler:
    """A `scale` for n2o_texture.Textures; give prepare() every image first. An image is (rgb, alpha, wrap).

    plain: images that are only enlarged. part: [(image, box)], enlarged only inside a box of texels (left, top, right,
    bottom). colours: [(image, whole)], its colours come from the upscaled whole it was cut from. frames: [(image, first
    frame)], what does not move looks as in the first frame, because the upscaler would draw it anew for each one.
    soft: [(image, share)], mixed with that much of the picture only enlarged."""

    def __init__(self, tools, cache, size, plain=(), part=(), colours=(), frames=(), soft=(), batch=150):
        self.tools, self.cache, self.batch = tools, Path(cache), batch
        self.plain = {key_of(*image) for image in plain}
        self.part = {key_of(*image): box for image, box in part}
        self.soft = {key_of(*image): share for image, share in soft}
        self.colours = {key_of(*image): whole for image, whole in colours if key_of(*whole) not in self.plain}
        self.frames = {key_of(*image): first for image, first in reversed(frames) if key_of(*image) != key_of(*first)}
        self.shrink = MASTER // size        # how much smaller this tier is than the master
        code = b"".join(Path(module).read_bytes() for module in (__file__, n2o_texture.__file__))
        self.finished = self.cache / f"finished-{hashlib.sha256(code).hexdigest()[:12]}"

    def prepare(self, images):
        todo = {}
        for rgb, alpha, wrap in images:
            key = key_of(rgb, alpha, wrap)
            if key not in self.plain and not (self.cache / f"{key}.png").exists():
                todo[key] = (rgb, alpha, wrap)
        keys = sorted(todo)
        # Big batches: every start of the tool first compiles its shaders, which takes minutes.
        for i in range(0, len(keys), self.batch):
            done = two_passes(install(self.tools), {k: todo[k] for k in keys[i:i + self.batch]})
            for key, (_, big) in done.items():
                save_png(self.cache / f"{key}.png", big)
            print(f"upscaled {min(i + self.batch, len(keys))} of {len(keys)}", flush=True)

    def __call__(self, rgb, alpha, width, height, wrap):
        out = self.master((rgb, alpha, wrap), width * self.shrink, height * self.shrink)
        for _ in range(self.shrink.bit_length() - 1):
            out = n2o_texture.halve(out)
        return out

    def master(self, image, w, h):
        """RGBA for the 512 tier, kept for the next pack by everything it depends on."""
        key = key_of(*image)
        related = [key_of(*table[key]) for table in (self.colours, self.frames) if key in table]
        name = f"{key} {w}x{h} {key in self.plain} {self.part.get(key)} {self.soft.get(key)} {related}"
        path = self.finished / f"{hashlib.sha256(name.encode()).hexdigest()[:32]}.png"
        if not path.exists():
            save_png(path, self.finish(image, key, w, h))
        return np.asarray(Image.open(path))

    def finish(self, image, key, w, h):
        rgb, alpha, wrap = image
        plain = n2o_texture.enlarge(rgb, alpha, w, h, wrap) if key in self.plain or key in self.part or key in self.soft else None
        if key in self.plain:
            return plain
        big = np.asarray(Image.open(self.cache / f"{key}.png"))
        if key in self.colours:
            colour = self.master(self.colours[key], w, h)[..., :3]
        else:
            colour = n2o_texture.resize(match(big[..., :3], n2o_texture.bleed(rgb, alpha > 0), wrap), w, h, wrap)
        out = np.dstack([colour, n2o_texture.resize(big[..., 3], w, h, wrap)])
        if key in self.soft:
            out = np.rint(out * (1 - self.soft[key]) + plain * self.soft[key]).astype(np.uint8)
        if key in self.part:
            share = soft_box(self.part[key], alpha.shape, (h, w))
            out = np.rint(out * (1 - share) + plain * share).astype(np.uint8)
        if key in self.frames:
            out = follow(out, np.dstack([rgb, alpha]), self.frames[key], self.master(self.frames[key], w, h), wrap)
        return out


def follow(out, frame, first, out_first, wrap):
    """An upscaled animation frame made to agree with the first one: exactly when it only scrolls, else where its
    texels are the same."""
    start = np.dstack(first[:2])
    for step in range(frame.shape[1]):
        if (np.roll(start, step, 1) == frame).all() and wrap:
            return np.roll(out_first, step * out.shape[1] // frame.shape[1], 1)
    same = (np.abs(frame.astype(int) - start).max(-1) <= SAME).astype(np.float32)[..., None]
    share = spread(np.clip(2 * soften(same, wrap, 1.0) - 1, 0, 1), *out.shape[:2], wrap).reshape(*out.shape[:2], 1)
    share = np.clip(share, 0, 1)
    return np.rint(out * (1 - share) + out_first * share).astype(np.uint8)


def save_png(path, pixels):
    png = io.BytesIO()
    Image.fromarray(pixels).save(png, "PNG", compress_level=1)
    pack.write_atomic(path, png.getvalue())


def soft_box(box, native, size):
    """[h, w, 1]: 1 inside a box of texels, falling to 0 over FEATHER texels outside it."""
    def ramp(first, last, length, n):
        at = (np.arange(n) + 0.5) * length / n
        return np.clip(1 - np.maximum(first - at, at - last) / FEATHER, 0, 1)
    left, top, right, bottom = box
    return np.outer(ramp(top, bottom, native[0], size[0]), ramp(left, right, native[1], size[1]))[..., None]


def colour_sheet(scaler, chosen, path, cell=300):
    """chosen: [(label, (rgb, alpha, wrap))]. Two blocks of original | upscaler alone | as in the 512 tier."""
    rows, block = -(-len(chosen) // 2), 3 * (cell + 6) + 18
    sheet = Image.new("RGB", (2 * block, rows * (cell + 24) + 6), (16, 16, 20))
    ink = ImageDraw.Draw(sheet)
    yy, xx = np.mgrid[0:cell, 0:cell]
    checker = np.where((xx // 16 + yy // 16) % 2, 96, 64)[..., None]
    for i, (label, image) in enumerate(chosen):
        x0, y0 = i % 2 * block + 6, i // 2 * (cell + 24) + 18
        alone = scaler.cache / f"{key_of(*image)}.png"
        columns = [("original", np.dstack(image[:2])), ("in the pack", scaler.master(image, MASTER, MASTER))]
        if alone.exists():
            columns.insert(1, ("upscaler alone", np.asarray(Image.open(alone))))
        for column, (title, pixels) in enumerate(columns):
            method = Image.Resampling.LANCZOS if column else Image.Resampling.NEAREST
            shown = np.asarray(Image.fromarray(pixels).resize((cell, cell), method)).astype(np.float32)
            a, x = shown[..., 3:] / 255, x0 + column * (cell + 6)
            sheet.paste(Image.fromarray((shown[..., :3] * a + checker * (1 - a)).astype(np.uint8)), (x, y0))
            ink.text((x + 2, y0 - 13), f"{label}  {title}", fill=(225, 225, 225))
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(path)
    print(path)


# (level, tile) walls whose colours or grain the upscaler changed most, and a few images.
SHEET_WALLS = ((0, 0), (0, 3), (0, 1), (7, 8), (10, 0), (13, 18), (20, 5), (6, 17))
SHEET_IMAGES = (119, 41, 76, 113)


def main():
    import n2o_convert                      # imported here: n2o_convert imports this module
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--disc", type=Path, required=True)
    ap.add_argument("--images", help="image numbers instead of the standard set")
    ap.add_argument("--walls", help="level:tile pairs instead of the standard set")
    ap.add_argument("--name", default="colour_sheet")
    a = ap.parse_args()
    n2o_texture.be_nice()
    numbers, tiles = SHEET_IMAGES, SHEET_WALLS
    if a.images or a.walls:
        numbers = [int(i) for i in a.images.split(",")] if a.images else []
        tiles = [tuple(map(int, w.split(":"))) for w in a.walls.split(",")] if a.walls else []
    _, _, pictures, splits, _, walls = n2o_convert.read_art(a.disc)
    chosen = [(f"level {level} tile {tile}", (*walls[level][tile], True)) for level, tile in tiles]
    chosen += [(f"image {i}", (*pictures[i], False)) for i in numbers]
    scaler = n2o_convert.upscaler(pictures, splits, walls, MASTER)
    colour_sheet(scaler, chosen, n2o_convert.WORK / f"{a.name}.png")


if __name__ == "__main__":
    main()
