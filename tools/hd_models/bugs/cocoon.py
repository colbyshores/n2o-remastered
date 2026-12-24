"""The cocoon: 17, which circles the tunnel, and 37, which falls and rolls, with ends that stand out. The same silk barrel, the
same picture; only the ends are pushed out. Both turn round their long axis, so no side of them is painted brighter."""
import numpy as np
from scipy.interpolate import PchipInterpolator

import ink
from bugs.family import Kin
from ink import bump, cloud, mix, noise, pick, picture, ramp, rgb, smooth
from kit import Atlas, Loft, Part

ATLAS = Atlas({"silk": (0, 0, 512, 464), "strand": (0, 464, 512, 48)})

# half of the barrel, from the middle of an end to the waist: (place, radius)
PLACE, RADIUS = (0, 0.05, 0.13, 0.20, 0.235, 0.27, 0.34, 0.42, 0.50), (0, 28, 74, 116, 132, 141, 160, 170, 173)
DEPTH = {0x17: (139, 140, 141, 141, 138, 126, 88, 44, 0), 0x37: (189, 183, 166, 148, 138, 126, 88, 44, 0)}
RIDGES = 16                                                 # round the whole barrel, as on the original
CORNER = 0.235                                              # where the end begins


class Barrel(Part):
    length = 700.0

    def __init__(self, name, depth, **more):
        super().__init__(name, **more)
        rows = np.column_stack([RADIUS, depth])
        both, places = np.concatenate([rows, rows[-2::-1] * (1, -1)]), np.concatenate([PLACE, 1 - np.array(PLACE)[-2::-1]])
        self.curve = PchipInterpolator(places, both, axis=0)

    def form(self, s, t):
        r, a = self.curve(np.clip(s, 0, 1)), 2 * np.pi * t
        end = np.minimum(np.clip(s, 0, 1), 1 - np.clip(s, 0, 1))
        square = 1 - 0.10 * np.cos(4 * a) * bump(end, CORNER, 0.17)      # the original's ends are square, its waist is not
        return np.stack([2 + r[..., 0] * square * np.sin(a), 2 - r[..., 0] * square * np.cos(a), r[..., 1]], -1)


def sides(s, h):
    """(how far from the nearer end, a wavy angle round the barrel 0..RIDGES / 2)."""
    end = np.minimum(s, 1 - s)
    return end, h * RIDGES / 2 + 0.22 * np.sin(end * 21) + 0.5 * (noise(np.stack([s * 7, h * 9, 0 * s], -1), 1.0, 3) - 0.5)


def threads(s, h):
    """Silk wound slantwise both ways: 0..1."""
    a = np.maximum(0, np.cos((s * 34 + h * 5) * 2 * np.pi)) ** 3
    b = np.maximum(0, np.cos((s * 31 - h * 6) * 2 * np.pi)) ** 3
    return np.maximum(a, 0.8 * b)


def silk_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    end, f = sides(s, h)
    barrel = smooth(CORNER, CORNER + 0.05, end)
    hollow = -1.0 - 2.5 * smooth(CORNER, CORNER - 0.03, end)
    return barrel * (-3.0 + 3.6 * np.abs(np.cos(np.pi * f)) ** 0.8 + 0.9 * threads(s, h) - 0.9) + (1 - barrel) * hollow + 1.5 * bump(end, CORNER, 0.018)


def strands(barrel):
    """Loose threads that lie over the silk; only close by."""
    out = []
    for i, (s, t, along, round_) in enumerate(((0.30, 0.42, 0.34, 0.30), (0.36, 0.62, 0.30, -0.26), (0.28, 0.80, 0.40, 0.24), (0.33, 0.06, 0.36, -0.30), (0.40, 0.25, 0.28, 0.28), (0.29, 0.95, 0.38, 0.22))):
        u = np.linspace(0, 1, 25)
        p, n = barrel.surface(s + along * u, t + round_ * u)
        lift = 1.2 + 3.2 * np.sin(np.pi * u) * (0.6 + 0.4 * np.cos(9 * u + i))
        out.append(Loft(f"strand.{i}", [(*(a + b * c), 1.5, 1.5, 1.5) for a, b, c in zip(p, n, lift)], skin="strand", least=12000, flat=(True, True), sides=(3, 6), share=3))
    return out


def make():
    family, out = {}, []
    for n in (0x17, 0x37):
        barrel = Barrel("silk", DEPTH[n], detail=silk_detail, sides=(8, 64))
        out.append((n, [barrel, *strands(barrel)]))
    return [Kin(n, f"cocoon {n:02X}", parts, ATLAS, {"silk": silk, "strand": strand}, handles=0, family=family,
                light=lambda n: 1.55 - 0.30 * n[:, 2] ** 2) for n, parts in out]


# ------------------------------------------------------------------------------- colours, those of pictures 64 and 65

UMBER, BROWN, OCHRE, STRAW, SHINE = rgb(40, 24, 2), rgb(80, 54, 12), rgb(140, 108, 44), rgb(204, 188, 100), rgb(240, 242, 180)


def strand(k):
    return ink.finish(k, mix(rgb(150, 126, 60), SHINE, bump(k.h, 0.8, 0.4)), 0, light=0.8)


def silk(k):
    end, f = sides(k.s, k.h)
    ridge = np.abs(np.cos(np.pi * f)) ** 0.8
    wound = threads(k.s, k.h)
    waist = smooth(0.24, 0.50, end)
    shade = -0.06 + 0.52 * waist + 0.50 * ridge * (0.45 + 0.55 * waist) + 0.10 * (cloud(k.p, 40, 3) - 0.5)
    side = ramp(shade, (0.05, UMBER), (0.30, BROWN), (0.55, OCHRE), (0.80, STRAW), (1.02, SHINE))
    side = mix(side, side * 0.62, (1 - wound) * 0.55)
    hairs = noise(np.stack([k.s * 160 + k.h * 30, k.h * 90, 0 * k.s], -1), 1.0, 6)
    side = mix(side, SHINE, smooth(0.70, 0.9, hairs) * 0.25 * (0.3 + waist))
    # The end is the original's own picture of it, dark plum with golden ribs and pale swellings: its left half, mirrored.
    x, y = np.abs(k.p[..., 0] - 2), k.p[..., 1] - 2
    art, at = picture(64), (np.clip(27.5 - x / 118 * 27.5, 0.5, 27.5), np.clip(22.5 - y / 118 * 22.5, 0.5, 44.5))
    face = mix(pick(art, (56, 46), *at)[..., :3], pick(art, (56, 46), *at, blur=5)[..., :3], 0.40)
    face = np.clip(face * 1.12, 0, 1)
    fine = noise(np.stack([k.s * 120, k.h * 40, 0 * k.s], -1), 1.0, 8)
    face = face * (0.86 + 0.28 * fine)[..., None]
    colour = mix(face, side, smooth(CORNER - 0.004, CORNER + 0.012, end))
    colour = mix(colour, rgb(206, 178, 92), bump(end, CORNER, 0.016) * 0.9)
    colour = mix(colour, UMBER, bump(end, CORNER + 0.028, 0.016) * 0.6)
    return ink.finish(k, colour, 0.8, light=0.76)
