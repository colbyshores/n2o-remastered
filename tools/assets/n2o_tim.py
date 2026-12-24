"""PS1 TIM images: parse, decode with a palette, and find the image a texture page points at."""
import struct
from dataclasses import dataclass

import numpy as np

CLEAR, SOLID, SEMI = 0, 1, 2            # texel kinds: colour 0; bit 15 clear; bit 15 (STP) set
TEXELS_PER_WORD = {0: 4, 1: 2, 2: 1}    # by pixel mode: 4 bpp, 8 bpp, 16 bpp


@dataclass
class Tim:
    mode: int
    clut_xy: tuple | None               # VRAM position of the palette
    clut: np.ndarray | None             # u16 [rows, colours]
    x: int                              # VRAM position of the pixels, in 16-bit words
    y: int
    words: np.ndarray                   # u16 [h, w in words]

    @property
    def width(self):
        return self.words.shape[1] * TEXELS_PER_WORD[self.mode]

    @property
    def height(self):
        return self.words.shape[0]


def parse_tims(data, offset=0):
    """Every TIM of a list laid end to end."""
    tims = []
    while offset + 8 <= len(data) and struct.unpack_from("<I", data, offset)[0] == 0x10:
        flags, p = struct.unpack_from("<I", data, offset + 4)[0], offset + 8
        clut = clut_xy = None
        if flags & 8:
            size, cx, cy, cw, ch = struct.unpack_from("<IHHHH", data, p)
            clut, clut_xy = np.frombuffer(data, "<u2", cw * ch, p + 12).reshape(ch, cw), (cx, cy)
            p += size
        size, x, y, w, h = struct.unpack_from("<IHHHH", data, p)
        if flags & 7 > 2:
            raise ValueError(f"TIM pixel mode {flags & 7} is not supported")
        tims.append(Tim(flags & 7, clut_xy, clut, x, y, np.frombuffer(data, "<u2", w * h, p + 12).reshape(h, w)))
        offset = p + size
    return tims


def decode(tim, clut=None):
    """(rgb u8 [h, w, 3], kind u8 [h, w]); kind is CLEAR, SOLID or SEMI."""
    clut = clut if clut is not None else tim.clut[0] if tim.clut is not None else None
    if tim.mode == 2:
        colours = tim.words
    else:
        bits, n = (4, 4) if tim.mode == 0 else (8, 2)
        index = np.stack([tim.words >> (bits * i) & ((1 << bits) - 1) for i in range(n)], -1)
        colours = clut[index.reshape(tim.height, -1)]
    five = np.stack([colours >> s & 31 for s in (0, 5, 10)], -1).astype(np.uint8)
    kind = np.where(colours == 0, CLEAR, np.where(colours & 0x8000, SEMI, SOLID)).astype(np.uint8)
    return five << 3 | five >> 2, kind


def page_xy(tpage):
    return (tpage & 15) * 64, (tpage >> 4 & 1) * 256


def clut_xy(cba):
    return (cba & 63) * 16, cba >> 6


def find(tims, tpage, cba, uvs):
    """(image number, [(x, y) texel inside the image]) for one textured polygon."""
    mode, (px, py) = tpage >> 7 & 3, page_xy(tpage)
    per_word = TEXELS_PER_WORD[mode]
    for number, tim in enumerate(tims):
        x0, y0 = (tim.x - px) * per_word, tim.y - py
        if tim.mode == mode and all(x0 <= u < x0 + tim.width and y0 <= v < y0 + tim.height for u, v in uvs):
            if mode != 2 and tim.clut_xy != clut_xy(cba):
                raise ValueError(f"image {number} is used with a palette of its own at {clut_xy(cba)}")
            return number, [(u - x0, v - y0) for u, v in uvs]
    raise ValueError(f"no image at page {tpage:#x} for {uvs}")
