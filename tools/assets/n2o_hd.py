#!/usr/bin/env python3
"""Optional upscaled art: Real-ESRGAN twice (4x each), then down to a 512 master.

The method is ../mdk-sdl/mdk_3ds/tools/build_hd_mod.py's: clear texels are filled from their
neighbours, only tiling images wrap at the edges, and alpha goes through by itself. Results are
kept in build-assets/hd by content, so each image is upscaled once.

usage: n2o_hd.py --disc disc/n2o.cue [--images 70,118] [--walls 13:12,0:3] [--name contact_sheet]
       writes build-assets/<name>.png: original, one pass and two passes side by side
"""
import argparse
import hashlib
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

import n2o_texture

URL = ("https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/"
       "realesrgan-ncnn-vulkan-20220424-ubuntu.zip")
SHA256 = "e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96"
TOOL = "realesrgan-ncnn-vulkan"
MODEL, FACTOR, MARGIN, MASTER = "realesrgan-x4plus", 4, 8, 512
# Lettering the GAN mangles (seen on build-assets/lettering_sheet.png): these keep the Lanczos resize.
# Checked and fine: 12, 48, 87, 91, 94, 102, 113, 116, 242.
KEEP_PLAIN = (49, 70, 97, 114, 118, 119, 120, 225, 226, 240)
KEEP_PLAIN_WALLS = ((2, 4), (2, 6))         # (level, tile): letters carved in stone
GPU = os.environ.get("N2O_GPU", "0")
TILE = 128                                  # small tiles keep the GPU responsive for others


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
    with tempfile.TemporaryDirectory(prefix="gan-") as tmp:
        source, result = Path(tmp) / "in", Path(tmp) / "out"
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
                raise RuntimeError(f"{TOOL} failed:\n" + "\n".join((done.stdout + done.stderr).splitlines()[-10:]))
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


class Upscaler:
    """A `scale` for n2o_texture.Textures; give prepare() every image first."""

    def __init__(self, tools, cache, size, plain=(), batch=150):
        self.tools, self.cache, self.batch = tools, Path(cache), batch
        self.plain = {key_of(*image) for image in plain}
        # Big batches: every start of the tool first compiles its shaders, which takes minutes.
        self.shrink = MASTER // size        # how much smaller this tier is than the master

    def prepare(self, images):
        todo = {}
        for rgb, alpha, wrap in images:
            key = key_of(rgb, alpha, wrap)
            if key not in self.plain and not (self.cache / f"{key}.png").exists():
                todo[key] = (rgb, alpha, wrap)
        keys = sorted(todo)
        for i in range(0, len(keys), self.batch):
            done = two_passes(install(self.tools), {k: todo[k] for k in keys[i:i + self.batch]})
            self.cache.mkdir(parents=True, exist_ok=True)
            for key, (_, big) in done.items():
                part = self.cache / f"{key}.part"
                Image.fromarray(big).save(part, "PNG", compress_level=1)
                part.replace(self.cache / f"{key}.png")
            print(f"upscaled {min(i + self.batch, len(keys))} of {len(keys)}", flush=True)

    def __call__(self, rgb, alpha, width, height, wrap):
        key, w, h = key_of(rgb, alpha, wrap), width * self.shrink, height * self.shrink
        if key in self.plain:
            out = n2o_texture.enlarge(rgb, alpha, w, h, wrap)
        else:
            big = np.asarray(Image.open(self.cache / f"{key}.png"))
            out = np.dstack([n2o_texture.resize(big[..., :3], w, h, wrap), n2o_texture.resize(big[..., 3], w, h, wrap)])
        for _ in range(self.shrink.bit_length() - 1):
            out = n2o_texture.halve(out)
        return out


def contact_sheet(tool, chosen, path, cell=360):
    """chosen: [(label, rgb, alpha, wrap)]. Two blocks of original | one pass | two passes."""
    results = two_passes(tool, {f"{i:02d}": (rgb, alpha, wrap) for i, (_, rgb, alpha, wrap) in enumerate(chosen)})
    rows, block = -(-len(chosen) // 2), 3 * (cell + 6) + 18
    sheet = Image.new("RGB", (2 * block, rows * (cell + 24) + 6), (16, 16, 20))
    ink = ImageDraw.Draw(sheet)
    yy, xx = np.mgrid[0:cell, 0:cell]
    checker = np.where((xx // 16 + yy // 16) % 2, 96, 64)[..., None]
    for i, (label, rgb, alpha, wrap) in enumerate(chosen):
        x0, y0 = i % 2 * block + 6, i // 2 * (cell + 24) + 18
        plain = np.dstack([rgb, alpha])
        for column, (title, pixels) in enumerate(zip(("original", "one pass", "two passes"), (plain, *results[f"{i:02d}"]))):
            method = Image.Resampling.NEAREST if column == 0 else Image.Resampling.LANCZOS
            if column:                      # as the 512 texture would look
                pixels = n2o_texture.resize(pixels, MASTER, MASTER, wrap)
            shown = np.asarray(Image.fromarray(pixels).resize((cell, cell), method)).astype(np.float32)
            a = shown[..., 3:] / 255
            x = x0 + column * (cell + 6)
            sheet.paste(Image.fromarray((shown[..., :3] * a + checker * (1 - a)).astype(np.uint8)), (x, y0))
            ink.text((x + 2, y0 - 13), f"{label}  {title}", fill=(225, 225, 225))
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(path)
    print(path)


# Image numbers of a varied set (creatures, ship, effects, fonts, pads, logos) and (level, panel) walls.
SHEET_IMAGES = (0, 12, 22, 51, 60, 70, 76, 78, 79, 82, 89, 98, 100, 113, 116, 133, 141, 169)
SHEET_WALLS = ((0, 0), (0, 3), (3, 1), (5, 7), (9, 4), (13, 12))


def main():
    import n2o_convert                      # imported here: n2o_convert imports this module
    import n2o_tim
    import n2o_tubes
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--disc", type=Path, required=True)
    ap.add_argument("--images", help="image numbers instead of the standard set")
    ap.add_argument("--walls", help="level:tile pairs instead of the standard set")
    ap.add_argument("--name", default="contact_sheet")
    a = ap.parse_args()
    n2o_texture.be_nice()
    tims = n2o_tim.parse_tims(n2o_tubes.read_disc_file(a.disc, "SHIP.TIM"))
    numbers, walls = SHEET_IMAGES, SHEET_WALLS
    if a.images or a.walls:
        numbers = [int(i) for i in a.images.split(",")] if a.images else []
        walls = [tuple(map(int, w.split(":"))) for w in a.walls.split(",")] if a.walls else []
    chosen = [(f"image {i}", *n2o_convert.visible(tims[i]), False) for i in numbers]
    levels = n2o_tubes.unpack_levels(n2o_tubes.read_disc_file(a.disc, "PSXMAP.TRM"))
    for level, panel in walls:
        chosen.append((f"level {level} wall {panel}", *n2o_convert.wall_tiles(levels[level])[panel], True))
    contact_sheet(install(n2o_convert.TOOLS), chosen, n2o_convert.WORK / f"{a.name}.png")


if __name__ == "__main__":
    main()
