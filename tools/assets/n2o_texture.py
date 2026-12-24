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
SPREAD = 3                      # stored texels per original one, at least, where a side is no power of two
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
    (height, width), alpha = rgba.shape[:2], bool((rgba[..., 3] < 255).any())
    levels = [rgba]
    while len(levels) < pack.mips_of(width, height):
        levels.append(halve(levels[-1]))
    return pack.IMAGE.pack(width, height, len(levels), alpha) + b"".join(level.tobytes() for level in levels)


def encode_3ds(rgba, cache, quality="high", exact=False):
    """tex3ds output, kept by content: high-quality ETC1 is slow. exact: every pixel as it is, and no mipmaps."""
    fmt = "etc1a4" if (rgba[..., 3] < 255).any() else "etc1"
    flags = ["-f", "rgba8", "-z", "none"] if exact else ["-f", fmt, "-q", quality, *TEX3DS_FLAGS]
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


def quantise(rgb, alpha):
    """RGBA with nothing but what the PS1 can show: 5 bits a colour, clear texels black."""
    five = (rgb >> 3) * (alpha > 0)[..., None]
    return np.dstack([five << 3 | five >> 2, np.where(alpha > 0, 255, 0)]).astype(np.uint8)


def power_side(length, most):
    """The side a 3DS texture needs for `length` original texels. Powers of two are stored one to one. The hardware has
    no others, so any other length is stretched, at least SPREAD times to keep every edge within 1/6 of a texel."""
    if length >= 8 and length & (length - 1) == 0:
        return length
    side = 8
    while side < SPREAD * length and side < most or side < length:
        side *= 2
    return side


def stretch(rgba, width, height):
    """Nearest texel: no colour is mixed."""
    h, w = rgba.shape[:2]
    return rgba[(2 * np.arange(height) + 1) * h // (2 * height)][:, (2 * np.arange(width) + 1) * w // (2 * width)]


# Texel order of a PICA200 texture: tiles of 8 x 8, each in Z order.
Z_ORDER = [sum((i >> 2 * b + 1 & 1) << b for b in range(3)) * 8 + sum((i >> 2 * b & 1) << b for b in range(3))
           for i in range(64)]


def encode_old(rgba, target, most):
    """The original pixels: RGBA8 at native size on Linux, RGBA5551 .t3x on the 3DS (the bytes tex3ds would write)."""
    alpha = bool((rgba[..., 3] < 255).any())
    if target == "linux":
        return pack.IMAGE.pack(rgba.shape[1], rgba.shape[0], 1, alpha) + rgba.tobytes()
    w, h = (power_side(n, most) for n in (rgba.shape[1], rgba.shape[0]))
    r, g, b, a = np.moveaxis(stretch(rgba, w, h).astype(np.uint16), -1, 0)
    texels = (r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | a >> 7
    tiles = texels.reshape(h // 8, 8, w // 8, 8).transpose(0, 2, 1, 3).reshape(-1, 64)[:, Z_ORDER]
    return pack.t3x_header(w, h, pack.T3X_RGBA5551, 0, 2 * w * h) + tiles.astype("<u2").tobytes()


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
    pixels: list = field(default_factory=list)      # RGBA, size x size
    old: list = field(default_factory=list)         # the same from the original pixels, or None if there are none
    known: dict = field(default_factory=dict)
    exact: set = field(default_factory=set)         # numbers of textures that keep their shape and pixels

    def add(self, rgb, alpha, wrap=False):
        """An image with a texture of its own; the same image twice is stored once."""
        key = (rgb.shape, rgb.tobytes(), alpha.tobytes(), wrap)
        if key not in self.known:
            rgba = self.scale(rgb, alpha, self.size, self.size, wrap)
            self.known[key] = Placed(len(self.pixels), bool((alpha < 255).any()), (0.0, 0.0, 1.0, 1.0),
                                     rgb.shape[1], rgb.shape[0])
            self.pixels.append(rgba)
            self.old.append(quantise(rgb, alpha))
        return self.known[key]

    def add_new(self, rgba):
        """A texture the disc has no original of, already at its size."""
        self.pixels.append(rgba)
        self.old.append(None)
        return Placed(len(self.pixels) - 1, bool((rgba[..., 3] < 255).any()), (0.0, 0.0, 1.0, 1.0), *rgba.shape[1::-1])

    def add_exact(self, rgba, corner):
        """The same, shown pixel by pixel, of any shape; corner: (u, v) where the picture in it ends."""
        self.exact.add(len(self.pixels))
        placed = self.add_new(rgba)
        placed.rect = (0.0, 0.0, *corner)
        return placed

    def add_atlas(self, images):
        """{key: Placed} for {key: (rgb, alpha)} small images on shared pages."""
        unit = self.size // PAGE_UNITS
        even = {k: (rgb.shape[1] + 2 * PAD_UNITS + 1 & ~1, rgb.shape[0] + 2 * PAD_UNITS + 1 & ~1)
                for k, (rgb, _) in images.items()}

        def paste(page, x, y, cell, image, scale):
            """`image` into its cell, its edge texels copied into the space around it."""
            h, w, (cw, ch), pad = *image.shape[:2], cell, PAD_UNITS * scale
            padded = np.pad(image, ((pad, ch * scale - h - pad), (pad, cw * scale - w - pad), (0, 0)), mode="edge")
            page[y * scale:(y + ch) * scale, x * scale:(x + cw) * scale] = padded

        # Opaque images get pages of their own, which then need no alpha.
        placed = {}
        for clear in (False, True):
            chosen = {k: even[k] for k in images if bool((images[k][1] < 255).any()) == clear}
            places = shelve(chosen, PAGE_UNITS)
            base, pages = len(self.pixels), 1 + max((p for p, _, _ in places.values()), default=-1)
            empty = (0, 0, 0, 0 if clear else 255)
            self.pixels += [np.full((self.size, self.size, 4), empty, np.uint8) for _ in range(pages)]
            self.old += [np.full((PAGE_UNITS, PAGE_UNITS, 4), empty, np.uint8) for _ in range(pages)]
            for k, (page, x, y) in places.items():
                rgb, alpha = images[k]
                h, w = alpha.shape
                paste(self.pixels[base + page], x, y, even[k], self.scale(rgb, alpha, w * unit, h * unit, False), unit)
                paste(self.old[base + page], x, y, even[k], quantise(rgb, alpha), 1)
                rect = [(x + PAD_UNITS) / PAGE_UNITS, (y + PAD_UNITS) / PAGE_UNITS,
                        (x + PAD_UNITS + w) / PAGE_UNITS, (y + PAD_UNITS + h) / PAGE_UNITS]
                placed[k] = Placed(base + page, clear, tuple(rect), w, h)
        return placed

    def encode(self, target, cache, quality):
        """{tex/NNN: blob} and, wherever there are original pixels, {old/NNN: blob}"""
        def one(numbered):
            i, rgba = numbered
            return encode_linux(rgba) if target == "linux" else encode_3ds(rgba, cache, quality, i in self.exact)
        with ThreadPoolExecutor(JOBS) as pool:
            made = {f"tex/{i:03d}": blob for i, blob in enumerate(pool.map(one, enumerate(self.pixels)))}
        return made | {f"old/{i:03d}": encode_old(rgba, target, self.size)
                       for i, rgba in enumerate(self.old) if rgba is not None}
