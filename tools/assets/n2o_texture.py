"""Square power-of-two textures: resize, atlas pages, and encoding for each target."""
import hashlib
import os
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from PIL import Image

import n2o_pack as pack

TEX3DS = os.environ.get("TEX3DS", "/opt/devkitpro/tools/bin/tex3ds")
TEX3DS_FLAGS = ["-m", "gaussian", "-z", "none"]
JOBS = 2                        # tex3ds runs threads of its own
PAGE_UNITS = 128                # an atlas page is 128 x 128 original texels
PAD_UNITS = 2                   # copied edge texels around each atlas image
SMALL = (32, 30)                # images under this size go to an atlas
WRAP_PAD = 8


@dataclass
class Placed:
    """Where an image ended up. Texels map to their centres, so edges never sample a neighbour."""
    texture: int
    alpha: bool
    rect: tuple                 # u0, v0, u1, v1
    width: int = 1
    height: int = 1

    def map(self, x, y):
        u0, v0, u1, v1 = self.rect
        return u0 + (u1 - u0) * (x + 0.5) / self.width, v0 + (v1 - v0) * (y + 0.5) / self.height

    def ref(self):
        return pack.REF.pack(self.texture, self.alpha, *self.rect)


NOWHERE = Placed(pack.NO_TEXTURE, False, (0.0, 0.0, 0.0, 0.0))


def be_nice(level=15):
    """Lowers this process's priority, and so that of the tools it starts, to `level` at most once."""
    os.nice(max(0, level - os.nice(0)))


def bleed(rgb, solid):
    """Fills clear texels with the mean of their filled 8-neighbours, ring after ring."""
    out, known = rgb.astype(np.float32), solid.copy()
    if not known.any():
        return np.zeros_like(rgb)
    while not known.all():
        colour = np.pad(out * known[..., None], ((1, 1), (1, 1), (0, 0)))
        count = np.pad(known.astype(np.float32), 1)
        total, n = np.zeros_like(out), np.zeros(known.shape, np.float32)
        h, w = known.shape
        for dy in range(3):
            for dx in range(3):
                total += colour[dy:dy + h, dx:dx + w]
                n += count[dy:dy + h, dx:dx + w]
        grow = ~known & (n > 0)
        out[grow] = total[grow] / n[grow, None]
        known |= grow
    return np.rint(out).astype(np.uint8)


def resize(pixels, width, height, wrap=False, method=Image.Resampling.LANCZOS):
    """Resizes u8 [h, w] or [h, w, c]; wrap = the image tiles, so its edges filter across."""
    h, w = pixels.shape[:2]
    if (w, h) == (width, height):
        return pixels
    pad = min(WRAP_PAD, h, w) if wrap else 0
    if pad:
        pixels = np.pad(pixels, ((pad, pad), (pad, pad)) + ((0, 0),) * (pixels.ndim - 2), mode="wrap")
    return np.asarray(Image.fromarray(pixels).resize((width, height), method, (pad, pad, pad + w, pad + h)))


def enlarge(rgb, alpha, width, height, wrap=False):
    """RGBA at the wanted size without upscaling art: Lanczos colour, bilinear alpha."""
    colour = resize(bleed(rgb, alpha > 0), width, height, wrap)
    cover = resize(alpha, width, height, wrap, Image.Resampling.BILINEAR)
    return np.dstack([colour, cover])


def halve(pixels):
    p = pixels.astype(np.uint16)
    return ((p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2] + 2) >> 2).astype(np.uint8)


def encode_linux(rgba):
    side, alpha = rgba.shape[0], bool((rgba[..., 3] < 255).any())
    levels = [rgba]
    while levels[-1].shape[0] > 8:
        levels.append(halve(levels[-1]))
    return pack.IMAGE.pack(side, side, len(levels), alpha) + b"".join(level.tobytes() for level in levels)


def encode_3ds(rgba, cache, quality="high"):
    """tex3ds output, kept by content: high-quality ETC1 is slow."""
    fmt = "etc1a4" if (rgba[..., 3] < 255).any() else "etc1"
    flags = ["-f", fmt, "-q", quality, *TEX3DS_FLAGS]
    key = hashlib.sha256(" ".join([*flags, str(rgba.shape)]).encode() + rgba.tobytes()).hexdigest()
    done = Path(cache) / f"{key}.t3x"
    if not done.exists():
        with tempfile.TemporaryDirectory(prefix="tex3ds-") as tmp:
            png, out = Path(tmp) / "in.png", Path(tmp) / "out.t3x"
            Image.fromarray(rgba).save(png)
            run = subprocess.run([TEX3DS, *flags, png, "-o", out], capture_output=True, text=True)
            if run.returncode or not out.exists():
                raise RuntimeError(f"tex3ds failed: {(run.stderr or run.stdout).strip()[:200]}")
            pack.write_atomic(done, out.read_bytes())
    return done.read_bytes()


def shelve(sizes, page):
    """Shelf packing, tallest first: {key: (page number, x, y)} for {key: (w, h)}."""
    places, number, x, y, shelf = {}, 0, 0, 0, 0
    for key in sorted(sizes, key=lambda k: (-sizes[k][1], -sizes[k][0], k)):
        w, h = sizes[key]
        if x + w > page:
            x, y, shelf = 0, y + shelf, 0
        if y + h > page:
            number, x, y, shelf = number + 1, 0, 0, 0
        places[key] = (number, x, y)
        x, shelf = x + w, max(shelf, h)
    return places


@dataclass
class Textures:
    """Collects the textures of one pack. `scale(rgb, alpha, w, h, wrap)` returns RGBA."""
    size: int
    scale: object = enlarge
    pixels: list = field(default_factory=list)
    known: dict = field(default_factory=dict)

    def add(self, rgb, alpha, wrap=False):
        """An image with a texture of its own; the same image twice is stored once."""
        key = (rgb.shape, rgb.tobytes(), alpha.tobytes(), wrap)
        if key not in self.known:
            rgba = self.scale(rgb, alpha, self.size, self.size, wrap)
            self.known[key] = Placed(len(self.pixels), bool((alpha < 255).any()), (0.0, 0.0, 1.0, 1.0),
                                     rgb.shape[1], rgb.shape[0])
            self.pixels.append(rgba)
        return self.known[key]

    def add_atlas(self, images):
        """{key: Placed} for {key: (rgb, alpha)} small images on shared pages."""
        unit = self.size // PAGE_UNITS
        even = {k: (rgb.shape[1] + 2 * PAD_UNITS + 1 & ~1, rgb.shape[0] + 2 * PAD_UNITS + 1 & ~1)
                for k, (rgb, _) in images.items()}
        # Opaque images get pages of their own, which then need no alpha.
        placed = {}
        for clear in (False, True):
            chosen = {k: even[k] for k in images if bool((images[k][1] < 255).any()) == clear}
            places = shelve(chosen, PAGE_UNITS)
            base, pages = len(self.pixels), 1 + max((p for p, _, _ in places.values()), default=-1)
            for _ in range(pages):
                self.pixels.append(np.full((self.size, self.size, 4), (0, 0, 0, 0 if clear else 255), np.uint8))
            for k, (page, x, y) in places.items():
                rgb, alpha = images[k]
                h, w = alpha.shape
                big = self.scale(rgb, alpha, w * unit, h * unit, False)
                pad = PAD_UNITS * unit
                right, below = (even[k][0] - w - PAD_UNITS) * unit, (even[k][1] - h - PAD_UNITS) * unit
                cell = np.pad(big, ((pad, below), (pad, right), (0, 0)), mode="edge")
                self.pixels[base + page][y * unit:(y + even[k][1]) * unit, x * unit:(x + even[k][0]) * unit] = cell
                rect = [(x + PAD_UNITS) / PAGE_UNITS, (y + PAD_UNITS) / PAGE_UNITS,
                        (x + PAD_UNITS + w) / PAGE_UNITS, (y + PAD_UNITS + h) / PAGE_UNITS]
                placed[k] = Placed(base + page, clear, tuple(rect), w, h)
        return placed

    def encode(self, target, cache, quality):
        """{tex/NNN: blob}"""
        def one(rgba):
            return encode_linux(rgba) if target == "linux" else encode_3ds(rgba, cache, quality)
        with ThreadPoolExecutor(JOBS) as pool:
            return {f"tex/{i:03d}": blob for i, blob in enumerate(pool.map(one, self.pixels))}
