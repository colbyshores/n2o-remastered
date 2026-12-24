#!/usr/bin/env python3
"""Contact sheets drawn from a Linux pack, to check models, images and walls by eye.

usage: n2o_preview.py build-assets/linux/n2o.pak OUTDIR [--models 0-146]
       n2o_preview.py build-assets/linux/n2o.pak build-assets --look      look_sheet.png: the original
                      pixels beside the upscaled ones, about as large as the game draws them at 1280x720
"""
import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import n2o_pack as pack

BACK = (40, 44, 60)
LIGHT = np.array((0.35, 0.7, -0.62))


def texture(entries, number, kind="tex"):
    blob = entries[f"{kind}/{number:03d}"]
    w, h, _, _ = pack.IMAGE.unpack_from(blob)
    return np.frombuffer(blob, np.uint8, w * h * 4, pack.IMAGE.size).reshape(h, w, 4)


def load_model(blob):
    nv, ni, nr, radius = pack.MODEL_HEADER.unpack_from(blob)
    ranges = [pack.RANGE.unpack_from(blob, pack.MODEL_HEADER.size + i * pack.RANGE.size) for i in range(nr)]
    at = pack.MODEL_HEADER.size + nr * pack.RANGE.size
    dtype = np.dtype([("pos", "<f4", 3), ("uv", "<f4", 2), ("color", "u1", 4), ("normal", "i1", 4)])
    return ranges, np.frombuffer(blob, dtype, nv, at), np.frombuffer(blob, "<u2", ni, at + nv * dtype.itemsize), radius


def draw_model(entries, blob, size, yaw=0.7, pitch=0.45, images=None, kind="tex"):
    """Orthographic view down +z, front = clockwise on screen, shaded as render.h describes."""
    ranges, v, index, radius = load_model(blob)
    colour, depth = np.full((size, size, 3), BACK, np.float32), np.full((size, size), np.inf, np.float32)
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    turn = np.array(((1, 0, 0), (0, cp, -sp), (0, sp, cp))) @ np.array(((cy, 0, sy), (0, 1, 0), (-sy, 0, cy)))
    if not len(v):
        return colour.astype(np.uint8)
    p = (v["pos"] - (v["pos"].max(0) + v["pos"].min(0)) / 2) @ turn.T
    p = p * (size * 0.47 / max(np.abs(p[:, :2]).max(), 1e-6))
    sx, sy_, z = size / 2 + p[:, 0], size / 2 - p[:, 1], p[:, 2]
    shade = v["color"][:, :3] / 255
    lit = shade * (0.35 + 0.9 * np.clip(v["normal"][:, :3] / 127 @ (turn.T @ LIGHT), 0, None))[:, None]
    for first, count, image, blend, flags in ranges:
        tex = texture(entries, images[image][0], kind) if image != pack.NO_TEXTURE else None
        rgb = lit if flags & pack.LIT else shade
        for a, b, c in index[first:first + count].reshape(-1, 3):
            area = (sx[b] - sx[a]) * (sy_[c] - sy_[a]) - (sx[c] - sx[a]) * (sy_[b] - sy_[a])
            if abs(area) < 1e-6 or area < 0 and not flags & pack.TWO_SIDED:
                continue
            x0, x1 = max(int(min(sx[[a, b, c]])), 0), min(int(max(sx[[a, b, c]])) + 1, size)
            y0, y1 = max(int(min(sy_[[a, b, c]])), 0), min(int(max(sy_[[a, b, c]])) + 1, size)
            gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
            wb = ((gx - sx[a]) * (sy_[c] - sy_[a]) - (sx[c] - sx[a]) * (gy - sy_[a])) / area
            wc = ((sx[b] - sx[a]) * (gy - sy_[a]) - (gx - sx[a]) * (sy_[b] - sy_[a])) / area
            w = np.stack([1 - wb - wc, wb, wc], -1)
            zz = w @ z[[a, b, c]]
            view = np.s_[y0:y1, x0:x1]
            hit = (w >= -1e-6).all(-1) & (zz <= depth[view] + (1e-3 if blend >= pack.MIX else 0))
            out, alpha = w @ rgb[[a, b, c]], np.ones(hit.shape)
            if tex is not None:
                uv = w @ v["uv"][[a, b, c]] * tex.shape[1::-1]
                texel = tex[tuple(np.clip(uv.astype(int), 0, np.array(tex.shape[1::-1]) - 1)[..., i] for i in (1, 0))] / 255
                out, alpha = np.clip(out * texel[..., :3] * 2, 0, 1), texel[..., 3]
            old = colour[view]
            if blend <= pack.CUTOUT:
                hit &= alpha >= 0.5 if blend == pack.CUTOUT else True
                depth[view] = np.where(hit, zz, depth[view])
                new = out * 255
            else:
                source, k = out * 255 * alpha[..., None], blend - pack.MIX
                new = (old * (1 - alpha[..., None] / 2) + source / 2, old + source, old - source, old + source / 4)[k]
            colour[view] = np.where(hit[..., None], np.clip(new, 0, 255), old)
    return colour.astype(np.uint8)


def sheet(tiles, columns, size, path):
    rows = -(-len(tiles) // columns)
    out = Image.new("RGB", (columns * (size + 4), rows * (size + 16)), (12, 12, 16))
    ink = ImageDraw.Draw(out)
    for i, (label, pixels) in enumerate(tiles):
        x, y = i % columns * (size + 4), i // columns * (size + 16)
        out.paste(Image.fromarray(pixels), (x, y + 12))
        ink.text((x + 2, y), label, fill=(220, 220, 220))
    path.parent.mkdir(parents=True, exist_ok=True)
    out.save(path)
    print(path)


def over_checker(rgba, size):
    small = np.asarray(Image.fromarray(rgba).resize((size, size), Image.Resampling.BOX)).astype(np.float32)
    return on_checker(small)


def on_checker(small):
    yy, xx = np.mgrid[0:small.shape[0], 0:small.shape[1]]
    back = np.where((xx // 8 + yy // 8) % 2, 110, 70)[..., None]
    a = small[..., 3:] / 255
    return (small[..., :3] * a + back * (1 - a)).astype(np.uint8)


# What the look sheet shows: a varied set. Walls are (level, tile); models are drawn with both sets of textures.
LOOK_WALLS = ((0, 0), (0, 1), (0, 3), (2, 1), (5, 9), (9, 3), (10, 0), (13, 18), (18, 0), (20, 5))
LOOK_MODELS = (2, 9, 50, 71, 78)
LOOK_IMAGES = (119, 113, 116, 87, 60, 76)
CELL = 256


def cut(entries, ref, kind):
    """The pixels an image reference names."""
    pixels = texture(entries, ref[0], kind)
    h, w = pixels.shape[:2]
    return pixels[round(ref[3] * h):round(ref[5] * h), round(ref[2] * w):round(ref[4] * w)]


def shown(pixels, width, height, kind):
    """Scaled as the game samples it: nearest texel for the originals, filtered for the new art."""
    method = Image.Resampling.NEAREST if kind == "old" else Image.Resampling.BICUBIC
    premultiplied = pixels.astype(np.float32)
    premultiplied[..., :3] *= premultiplied[..., 3:] / 255
    planes = [np.asarray(Image.fromarray(premultiplied[..., c]).resize((width, height), method)) for c in range(4)]
    out = np.clip(np.dstack(planes), 0, 255)
    out[..., :3] *= 255 / np.maximum(out[..., 3:], 1)
    return on_checker(np.clip(out, 0, 255))


def look_sheet(entries, images, path):
    pairs = []
    for level, tile in LOOK_WALLS:
        ref = pack.REF.unpack_from(entries[f"walls/{level:02d}"], tile * pack.REF.size)
        pairs.append((f"level {level} tile {tile}", [np.tile(shown(cut(entries, ref, k), CELL, CELL // 2, k), (2, 1, 1))
                                                     for k in ("old", "tex")]))
    for model in LOOK_MODELS:
        blob = entries[f"model/{model:03d}"]
        fine = Image.fromarray(draw_model(entries, blob, 3 * CELL, images=images))
        pairs.append((f"model {model}", [draw_model(entries, blob, CELL, images=images, kind="old"),
                                         np.asarray(fine.resize((CELL, CELL), Image.Resampling.BOX))]))
    for image in LOOK_IMAGES:
        old = cut(entries, images[image], "old")
        scale = CELL / max(old.shape[:2])
        size = max(1, round(old.shape[1] * scale)), max(1, round(old.shape[0] * scale))
        cell = [np.full((CELL, CELL, 3), BACK, np.uint8) for _ in range(2)]
        for target, kind in zip(cell, ("old", "tex")):
            target[:size[1], :size[0]] = shown(cut(entries, images[image], kind), *size, kind)
        pairs.append((f"image {image}", cell))
    tiles = [(f"{label}: {name}", pixels) for label, both in pairs for name, pixels in zip(("original", "upscaled"), both)]
    sheet(tiles, 8, CELL, path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--models", default="0-146")
    ap.add_argument("--size", type=int, default=150)
    ap.add_argument("--look", action="store_true", help="only look_sheet.png")
    a = ap.parse_args()
    entries = pack.read(a.pack.read_bytes())
    images = [pack.REF.unpack_from(entries["images"], i) for i in range(0, len(entries["images"]), pack.REF.size)]
    if a.look:
        return look_sheet(entries, images, a.out / "look_sheet.png")
    lo, hi = (int(x) for x in (a.models.split("-") * 2)[:2])
    tiles = [(f"model {i}", draw_model(entries, entries[f"model/{i:03d}"], a.size, images=images))
             for i in range(lo, hi + 1)]
    for i in range(0, len(tiles), 50):
        sheet(tiles[i:i + 50], 10, a.size, a.out / f"models_{lo + i:03d}.png")
    names = sorted(n for n in entries if n.startswith("tex/"))
    pages = [(n, over_checker(texture(entries, int(n[4:])), 96)) for n in names]
    for i in range(0, len(pages), 160):
        sheet(pages[i:i + 160], 16, 96, a.out / f"textures_{i:03d}.png")


if __name__ == "__main__":
    main()
