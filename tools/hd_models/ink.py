"""Painting: every skin of an insect is coloured by a function of its texels' places on the surface."""
import math

import numpy as np
from PIL import Image

import source
import view
from kit import bump, smooth, unit                      # noqa: F401  (painters use them from here)

OVER = 2                    # textures are painted at twice their size
EMBOSS_FROM = unit(np.array((0.0, 0.8, 0.6)))


def _hash(x, y, z, seed):
    h = (x * 374761393 + y * 668265263 + z * 2147483647 + seed * 1274126177) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def noise(p, size, seed=0):
    """Smooth noise in 0..1 at points [..., 3], with lumps of about `size` units."""
    q = np.asarray(p, float) / size + 1000.0
    i = np.floor(q).astype(np.int64)
    f = q - i
    f = f * f * (3 - 2 * f)
    out = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * (f[..., 2] if dz else 1 - f[..., 2])
                out = out + w * _hash(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz, seed)
    return out


def cloud(p, size, seed=0, octaves=3):
    total, weight = 0.0, 0.0
    for k in range(octaves):
        total = total + noise(p, size / 2 ** k, seed + k) / 2 ** k
        weight += 1 / 2 ** k
    return total / weight


def cells(a, b, seed=0):
    """(distance to the nearest point, distance to the second) of a jittered unit grid over the plane (a, b)."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    i, j = np.floor(a).astype(np.int64), np.floor(b).astype(np.int64)
    near, second = np.full(a.shape, 9.0), np.full(a.shape, 9.0)
    for di in (-1, 0, 1):
        for dj in (-1, 0, 1):
            x = i + di + 0.15 + 0.7 * _hash(i + di, j + dj, 0, seed)
            y = j + dj + 0.15 + 0.7 * _hash(i + di, j + dj, 1, seed)
            d = np.hypot(a - x, b - y)
            second = np.where(d < near, near, np.minimum(second, d))
            near = np.minimum(near, d)
    return near, second


def rgb(*c):
    """0-255 to 0-1."""
    return np.array(c, float) / 255


def mix(a, b, k):
    k = np.asarray(k, float)
    k = k[..., None] if np.ndim(k) and (np.ndim(a) > np.ndim(k) or np.ndim(b) > np.ndim(k) or np.shape(a)[-1:] == (3,)) else k
    return np.asarray(a) * (1 - k) + np.asarray(b) * k


def ramp(x, *stops):
    """Colour along x from (place, colour) stops."""
    at = [s[0] for s in stops]
    return np.stack([np.interp(x, at, [s[1][k] for s in stops]) for k in range(3)], -1)


def picture(number, big=True):
    """An image of the original art as float RGBA, upscaled by n2o_hd's method (kept by content in build-assets/hd/upscaled)."""
    import n2o_convert
    import n2o_hd
    rgb8, alpha = source._disc()[2][number]
    if big:
        scaler = n2o_hd.Upscaler(n2o_convert.TOOLS, source.OUT / "upscaled", 512)
        scaler.prepare([(rgb8, alpha, False)])
        path = source.OUT / "upscaled" / f"{n2o_hd.key_of(rgb8, alpha, False)}.png"
        return np.asarray(Image.open(path)).astype(float) / 255
    return np.dstack([rgb8, alpha]).astype(float) / 255


def pick(image, size, x, y, blur=0.0):
    """Bilinear lookup at original texel coordinates (x, y); size = (width, height) of the original."""
    h, w = image.shape[:2]
    if blur:
        small = Image.fromarray((image * 255).astype(np.uint8)).resize((max(int(w / blur), 1), max(int(h / blur), 1)), Image.Resampling.BOX)
        image = np.asarray(small).astype(float) / 255
        h, w = image.shape[:2]
    a = np.clip((np.asarray(x) + 0.5) / size[0] * w - 0.5, 0, w - 1.001)
    b = np.clip((np.asarray(y) + 0.5) / size[1] * h - 0.5, 0, h - 1.001)
    i, j = a.astype(int), b.astype(int)
    f, g = (a - i)[..., None], (b - j)[..., None]
    return (image[j, i] * (1 - f) + image[j, i + 1] * f) * (1 - g) + (image[j + 1, i] * (1 - f) + image[j + 1, i + 1] * f) * g


class Skin:
    """What a painter gets: s along, t around (0 below, 0.5 on top), h = 2t, points p, normals n, on the first part that
    wears this skin; `emboss` lights the part's own fine relief."""

    def __init__(self, part, atlas):
        u, v = atlas.texels(part.skin, OVER)
        self.part, self.s = part, np.clip(v, 0, 1)
        self.t = part.around(u)
        self.h = 2 * self.t
        inner = np.clip(self.s, 0.004, 0.996)
        self.p, self.n = part.surface(inner, self.t)
        self.length = getattr(part, "length", 1.0)
        if part.detail:
            _, rough = part.surface(inner, self.t, True)
            self.emboss = (rough - self.n) @ EMBOSS_FROM
        else:
            self.emboss = np.zeros(self.s.shape)


def shade_directions(count=128):
    k = np.arange(count) + 0.5
    y, a = 1 - 2 * k / count, math.pi * (1 + 5 ** 0.5) * k
    r = np.sqrt(1 - y * y)
    return np.stack([r * np.cos(a), y, r * np.sin(a)], -1)


class Sky:
    """How much of the sky a point sees, 0..1, from depth pictures of `mesh` taken all round. floor: is there a wall below."""

    def __init__(self, mesh, size=420):
        self.size = size
        self.reach = float(np.linalg.norm(mesh.v["pos"].astype(float), axis=1).max())
        self.scale = size * 0.49 / self.reach
        self.views = []
        for d in shade_directions():                    # the camera stands at d and looks at the middle
            z = -d
            x = unit(np.cross((0.0, 1.0, 0.0) if abs(d[1]) < 0.95 else (0.0, 0.0, 1.0), z))
            rot = np.stack([x, np.cross(z, x), z])
            c = view.Canvas(size, size, 1)
            c.add(mesh, {}, rot, (size / 2, size / 2), self.scale, plain=(1, 1, 1))
            self.views.append((d, rot, np.where(c.depth > 0, 1 / np.maximum(c.depth, 1e-9) - 5e4, 1e9)))

    def seen(self, points, normals, floor=True):
        seen, total = np.zeros(points.shape[:-1]), np.zeros(points.shape[:-1])
        lift, half = points + normals * self.reach * 0.006, self.size / 2
        for d, rot, depth in self.views:
            weight = np.maximum(normals @ d, 0)
            q = lift @ rot.T
            i = np.clip((half + q[..., 0] * self.scale).astype(int), 0, self.size - 1)
            j = np.clip((half - q[..., 1] * self.scale).astype(int), 0, self.size - 1)
            free = (q[..., 2] <= depth[j, i] + self.reach * 0.004).astype(float)
            if floor and d[1] < 0:                      # the wall below is lit too: it takes about half
                free *= 0.55
            seen += weight * free
            total += weight
        return seen / np.maximum(total, 1e-9)


def finish(k, colour, relief=1.0, grain=0.05, light=1.0):
    """The last step of most painters: the part's fine relief shaded in, a little grain, the brightness."""
    out = colour * (1 + relief * 1.1 * np.clip(k.emboss, -0.5, 0.5))[..., None]
    out = out * (1 + grain * (cloud(k.p, 5, 7) - 0.5) * 2)[..., None]
    return np.clip(out * light, 0, 1)


def stroke(x, y, points):
    """(distance to a curve through the points, how far along it 0..1) in the plane."""
    from scipy.interpolate import PchipInterpolator
    points = np.array(points, float)
    at = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(points, axis=0).T))])
    dense = np.linspace(0, 1, 40)
    curve = PchipInterpolator(at / at[-1], points, axis=0)(dense)
    best, place = np.full(np.shape(x), np.inf), np.zeros(np.shape(x))
    for i in range(len(curve) - 1):
        a, d = curve[i], curve[i + 1] - curve[i]
        f = np.clip(((x - a[0]) * d[0] + (y - a[1]) * d[1]) / (d @ d), 0, 1)
        r = np.hypot(x - a[0] - f * d[0], y - a[1] - f * d[1])
        closer = r < best
        best = np.where(closer, r, best)
        place = np.where(closer, (i + f) / (len(curve) - 1), place)
    return best, place
