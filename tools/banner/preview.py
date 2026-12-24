"""A picture of the banner through the HOME Menu's camera, for where things are and how they move. The menu itself runs in no
emulator here; it also cuts the corners off (the ellipse is a guess at how much) and turns the scene, `sway` of preview.gif."""
import math

import numpy as np
from PIL import Image, ImageDraw

import build as b

WIDE, HIGH, FINE = 400, 240, 3


def matrix(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def draw(nodes, pictures, step, sway=0.0):
    w, h = WIDE * FINE, HIGH * FINE
    colour, depth = np.full((h, w, 3), 235.0), np.full((h, w), np.inf)
    colour[:] = np.linspace(250, 205, h)[:, None, None]
    whole, seat = matrix(b.turn("y", sway)), nodes["seat"]
    for name in b.NODES[1:]:
        n = nodes[name]
        at, _, uv, triangles = n["mesh"]
        if name != "logo":
            if "angles" in n:
                a = n["angles"][step % b.LOOP]
                at = at @ np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]]).T
            at = ((at + n["at"]) @ matrix(seat["turn"]).T + seat["at"]) @ whole.T
        away = b.CAMERA_Z - at[:, 2]
        k = 1 / (away * math.tan(b.FIELD / 2))
        p = np.stack([(at[:, 0] * k / b.ASPECT + 1) * w / 2, (1 - (at[:, 1] - b.CAMERA_Y) * k) * h / 2], 1)
        art = pictures[n["picture"]].astype(np.float64)
        for t in triangles:
            q, z = p[t], away[t]
            area = (q[1, 0] - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[1, 1] - q[0, 1]) * (q[2, 0] - q[0, 0])
            if area >= 0:                                                   # its back
                continue
            low, high = np.maximum(np.floor(q.min(0)), 0).astype(int), np.minimum(np.ceil(q.max(0)) + 1, (w, h)).astype(int)
            if (low >= high).any():
                continue
            y, x = np.mgrid[low[1]:high[1], low[0]:high[0]] + 0.5
            c = np.stack([((q[(i + 1) % 3, 0] - x) * (q[(i + 2) % 3, 1] - y) - (q[(i + 1) % 3, 1] - y) * (q[(i + 2) % 3, 0] - x)) / area for i in range(3)], -1)
            far = 1 / (c / z).sum(-1)
            region = np.s_[low[1]:high[1], low[0]:high[0]]
            seen = (c >= 0).all(-1) & (far < depth[region])
            if not seen.any():
                continue
            s = ((c / z) @ uv[t]) * far[..., None] * art.shape[1::-1] - 0.5
            i = np.clip(np.floor(s), 0, np.array(art.shape[1::-1]) - 2).astype(int)
            f = np.clip(s - i, 0, 1)
            texel = sum(art[i[..., 1] + v, i[..., 0] + u] * (np.abs(1 - u - f[..., 0]) * np.abs(1 - v - f[..., 1]))[..., None] for u in (0, 1) for v in (0, 1))
            cover = texel[..., 3:] / 255 * seen[..., None]
            colour[region] = texel[..., :3] * cover + colour[region] * (1 - cover)
            if name != "logo":
                depth[region] = np.where(seen, far, depth[region])
    return Image.fromarray(colour.round().astype(np.uint8)).resize((WIDE, HIGH), Image.Resampling.BOX)


def write(nodes, pictures, out):
    still = draw(nodes, pictures, 0)
    big = still.resize((WIDE * 2, HIGH * 2), Image.Resampling.LANCZOS)
    ImageDraw.Draw(big).ellipse((0, 0, WIDE * 2 - 1, HIGH * 2 - 1), outline=(0, 160, 0))
    big.save(out / "preview.png")
    frames = [draw(nodes, pictures, i) for i in range(b.LOOP)]
    frames[0].save(out / "preview.gif", save_all=True, append_images=frames[1:], duration=50, loop=0)
