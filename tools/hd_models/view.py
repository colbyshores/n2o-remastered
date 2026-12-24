"""Pictures of models as the game shades them (n2o/render.h): the rasteriser, the lights, poses, sheets."""
import ctypes
import hashlib
import math
import os
import subprocess
import tempfile
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import source

CORNER = np.dtype([(n, "<f4") for n in "x y iw u v r g b a".split()])
BACK = (0.13, 0.14, 0.19)


class _Texture(ctypes.Structure):
    _fields_ = [("size", ctypes.c_int), ("levels", ctypes.c_int), ("level", ctypes.c_void_p * 12)]


@lru_cache(None)
def _library():
    code = Path(__file__).with_name("raster.c")
    folder = Path(os.environ.get("HD_WORK", tempfile.gettempdir()))
    lib = folder / f"raster-{hashlib.sha256(code.read_bytes()).hexdigest()[:12]}.so"
    if not lib.exists():
        folder.mkdir(parents=True, exist_ok=True)
        subprocess.run(["gcc", "-O2", "-ffp-contract=off", "-shared", "-fPIC", code, "-o", lib, "-lm"], check=True)
    return ctypes.CDLL(str(lib))


class Picture:
    def __init__(self, rgba, nearest=False):
        side = max(rgba.shape[:2])
        if rgba.shape[0] != rgba.shape[1]:          # originals: stretch to a square, texel for texel
            side = int(np.lcm(rgba.shape[0], rgba.shape[1]))
            rgba = rgba.repeat(side // rgba.shape[0], 0).repeat(side // rgba.shape[1], 1)
        self.levels, self.nearest = [np.ascontiguousarray(rgba)], nearest
        while self.levels[-1].shape[0] > 8 and self.levels[-1].shape[0] % 2 == 0 and not nearest:
            p = self.levels[-1].astype(np.uint16)
            self.levels.append(((p[::2, ::2] + p[1::2, ::2] + p[::2, 1::2] + p[1::2, 1::2] + 2) >> 2).astype(np.uint8))
        self.c = _Texture(rgba.shape[0], len(self.levels), (ctypes.c_void_p * 12)(*[l.ctypes.data for l in self.levels]))


def turn(yaw=0.0, pitch=0.0, roll=0.0):
    """Model to eye: yaw about the model's up, then pitch towards the viewer (positive = seen from above)."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return (np.array(((1, 0, 0), (0, cp, sp), (0, -sp, cp))) @ np.array(((cr, -sr, 0), (sr, cr, 0), (0, 0, 1)))
            @ np.array(((cy, 0, sy), (0, 1, 0), (-sy, 0, cy))))


def posed(mesh, moves):
    """Vertex positions with the handles displaced."""
    pos = mesh.v["pos"].astype(np.float64)
    if moves is None:
        return pos
    m = np.vstack([np.asarray(moves, float), np.zeros((256 - len(moves), 3))])
    return pos + sum(m[mesh.v["handle"][:, k]] * (mesh.v["weight"][:, k] / 255.0)[:, None] for k in (0, 1))


# View space: x right, y up, z forward. The lights hang on the camera (view.c, view_of): white from above and behind, a
# little red from below, a little green from the right, red ambient.
LIGHTS = (((0, 1, -0.5), (2, 2, 2)), ((0, -1, 0), (0.25, 0, 0)), ((1, 0, 0), (0, 0.25, 0)))
AMBIENT = (60 / 256, 0, 0)


class Canvas:
    def __init__(self, width, height, over=3, back=BACK):
        self.w, self.h, self.over = width, height, over
        W, H = width * over, height * over
        self.rgb = np.empty((H, W, 3), np.float32)
        self.rgb[:] = back
        self.depth = np.zeros((H, W), np.float32)
        self.ids = np.full((H, W), -1, np.int32)
        self.count = 0

    def add(self, mesh, pictures, rot, at, scale=1.0, focal=None, moves=None, pos=None, plain=None, light=None):
        """Orthographic: `at` = pixel of the model's origin, `scale` = pixels per unit. With `focal` (pixels) perspective:
        `at` = eye position of the origin (x, y up, z forward) and (w/2, h/2) the axis. plain = one colour, no light."""
        p = (posed(mesh, moves) if pos is None else pos) @ rot.T * (scale if focal else 1.0)
        o = self.over
        if focal:
            e = p + np.asarray(at, float)
            sx, sy = (self.w / 2 + e[:, 0] / e[:, 2] * focal) * o, (self.h / 2 - e[:, 1] / e[:, 2] * focal) * o
            iw = 1 / np.maximum(e[:, 2], 1e-3)
        else:
            sx, sy = (at[0] + p[:, 0] * scale) * o, (at[1] - p[:, 1] * scale) * o
            iw = 1 / (5e4 + p[:, 2])
        n = mesh.v["normal"][:, :3].astype(float) @ (light if light is not None else rot).T
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6)
        lit = np.array(AMBIENT) + sum(np.maximum(n @ np.array(d, float), 0)[:, None] * np.array(c, float) for d, c in LIGHTS)
        base = mesh.v["color"] / 255.0
        order = sorted(range(len(mesh.ranges)), key=lambda k: mesh.ranges[k][3] >= source.MIX)
        for k in order:
            first, count, key, blend, flags = mesh.ranges[k]
            tri = mesh.i[first // 3:(first + count) // 3].ravel()
            c = np.empty(len(tri), CORNER)
            c["x"], c["y"], c["iw"] = sx[tri], sy[tri], iw[tri]
            c["u"], c["v"] = mesh.v["uv"][tri].T
            col = base[tri].copy()
            if flags & source.LIT:
                col[:, :3] *= lit[tri]
            texture = pictures.get(key) if key != source.NO_TEXTURE and plain is None else None
            if plain is not None:
                col[:] = (*plain, 1)
            col = np.clip(col, 0, 1)
            c["r"], c["g"], c["b"], c["a"] = col.T
            h, w = self.depth.shape
            _library().draw(c.ctypes.data_as(ctypes.c_void_p), len(tri) // 3, ctypes.byref(texture.c) if texture else None,
                            source.OPAQUE if plain is not None else blend, int(bool(flags & source.TWO_SIDED)),
                            int(bool(texture and texture.nearest)), self.rgb.ctypes.data_as(ctypes.c_void_p),
                            self.depth.ctypes.data_as(ctypes.c_void_p), self.ids.ctypes.data_as(ctypes.c_void_p),
                            self.count, w, h)
            self.count += len(tri) // 3

    def image(self):
        o = self.over
        p = self.rgb.reshape(self.h, o, self.w, o, 3).mean((1, 3))
        return Image.fromarray((np.clip(p, 0, 1) * 255 + 0.5).astype(np.uint8))

    def mask(self):
        return self.ids >= 0


def fit(pos, rot, width, height, fill=0.92):
    """(at, scale) that centres the posed model in a cell."""
    p = pos @ rot.T
    lo, hi = p[:, :2].min(0), p[:, :2].max(0)
    s = fill * min(width / max(hi[0] - lo[0], 1e-6), height / max(hi[1] - lo[1], 1e-6))
    return (width / 2 - s * (lo[0] + hi[0]) / 2, height / 2 + s * (lo[1] + hi[1]) / 2), s


def original_pictures(textures, nearest=True):
    return {k: Picture(p, nearest) for k, p in textures.items()}


def label(image, text, at=(5, 3), fill=(235, 235, 235)):
    ImageDraw.Draw(image).text(at, text, fill=fill)
    return image


def grid(cells, columns, gap=4, back=(14, 14, 18)):
    w, h = max(c.width for c in cells), max(c.height for c in cells)
    rows = -(-len(cells) // columns)
    out = Image.new("RGB", (columns * (w + gap) + gap, rows * (h + gap) + gap), back)
    for i, c in enumerate(cells):
        out.paste(c, (gap + i % columns * (w + gap), gap + i // columns * (h + gap)))
    return out
