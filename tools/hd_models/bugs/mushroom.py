"""The mushroom. Hits make it grow: 52, a brown cone, becomes 74, a red cap with white warts, then 7F, blue, and 92, green, each
with its cap tilted another way (mushroom_hit, kill.c). One stem, one kind of gills, one picture for all four."""
import numpy as np
from scipy.interpolate import PchipInterpolator

import ink
from bugs.family import Kin
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Loft, Part, unit

ATLAS = Atlas({"brown": (0, 0, 256, 164), "red": (256, 0, 256, 164), "blue": (0, 164, 256, 164), "green": (256, 164, 256, 164),
               "stem": (0, 328, 144, 184), "gills": (144, 328, 256, 184), "ring": (400, 328, 112, 80)})

CONE = [(0, 137), (10, 135.5), (23, 127), (42, 102), (64, 71), (84, 43), (95, 29.5), (101, 23), (101, 18), (96, 16.5), (84, 24), (62, 38), (44, 47), (39, 44)]            # (radius, height) from the top over the rim (the tenth) to its inside
LOW = [(0, 54), (18, 53), (38, 47), (60, 35), (80, 20.5), (94, 8), (100, 0), (100.5, -4.5), (97, -8), (92, -9), (80, -4), (60, 6), (44, 13), (39, 10)]
HIGH = [(0, 66), (18, 65), (38, 58), (60, 43), (80, 25), (94, 10), (100, 0), (100.5, -4.5), (97, -8), (92, -9), (80, -4), (60, 6), (44, 13), (39, 10)]
BENEATH_CONE = [(0, 56), (30, 54), (62, 44), (84, 30), (93, 20), (95, 15), (83, 21.5), (61, 35), (42, 44), (20, 47), (0, 47)]        # the gills: above, inside the cap;
BENEATH_DOME = [(0, 22), (30, 20), (60, 12), (82, 0), (90, -6.5), (91.5, -10.5), (80, -6.5), (60, 3.5), (42, 10), (20, 13), (0, 13)]    # below, just clear of it

# number: (skin, middle of the rim, the cap's upright, its profile)
CAPS = {0x52: ("brown", (-2, 0, 1), (0.0, 1.0, 0.0), CONE), 0x74: ("red", (-1, 67, -3), (0.0, 1.0, 0.25), LOW), 0x7F: ("blue", (-6, 65, -3), (0.28, 1.0, 0.22), HIGH), 0x92: ("green", (2, 66, -3), (-0.25, 1.0, 0.22), HIGH)}
WARTS = ((21, 90, 9), (24, 0, 8), (40, 180, 9), (45, 45, 10), (50, 128, 9.5), (66, 0, 9.5), (70, 82, 10.5), (72, 33, 9), (75, 160, 9), (89, 58, 9), (90, 17, 9), (90, 112, 9.5), (91, 140, 8), (91, 85, 7.5))
                                                            # on half the cap: distance from the top, degrees from the front, size


class Round(Part):
    """A profile of (radius, height) turned round an axis; t = 0.5 is the side that faces the player."""

    def __init__(self, name, profile, at, axis=(0, 1, 0), lobes=0.0, **more):
        super().__init__(name, **more)
        self.lobes = lobes
        rows = np.array(profile, float)
        step = np.hypot(*np.diff(rows, axis=0).T)
        self.length, self.places = float(step.sum()), np.concatenate([[0], np.cumsum(step)]) / step.sum()
        self.curve = PchipInterpolator(self.places, rows, axis=0)
        self.middle, self.axis = np.array(at, float), unit(np.array(axis, float))
        self.front = unit(np.array((0.0, 0.0, 1.0)) - self.axis * self.axis[2])
        self.side = np.cross(self.axis, self.front)

    def form(self, s, t):
        r, a = self.curve(np.clip(s, 0, 1)), 2 * np.pi * t
        lobes = 1 + self.lobes * np.cos(6 * a - 3 * np.pi) * smooth(20, 90, r[..., 0])      # a hint of the original's six corners
        out = self.side * np.sin(a)[..., None] - self.front * np.cos(a)[..., None]
        return self.middle + out * (r[..., 0] * lobes)[..., None] + self.axis * r[..., 1:]


def outside(profile, s):
    """s with 1 at the lip of the cap: what lies beyond is under it."""
    step = np.hypot(*np.diff(np.array(profile, float), axis=0).T)
    return s * step.sum() / step[:9].sum()


def warts(profile, s, h):
    """1 on a wart, 0 off it, and how far from the middle of the nearest."""
    rows = np.array(profile, float)
    places = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(rows, axis=0).T))])
    r, a = np.interp(s * places[-1], places, rows[:, 0]), (1 - h) * np.pi
    along = s * places[-1]
    best = np.full(np.shape(r), 9.0)
    for d, degrees, size in WARTS:
        at = np.radians(degrees)
        arc = np.interp(d, rows[:7, 0], places[:7])
        across = np.minimum(np.abs(a - at), 2 * np.pi - np.abs(a - at))
        across = np.minimum(across, a + at)                 # the other half is a mirror image
        gap = np.hypot(along - arc, across * np.maximum(r, 1))
        best = np.minimum(best, gap / size)
    return best


def dome_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    d, s = warts(LOW, s, h), outside(LOW, s)
    lines = np.maximum(0, np.cos(h * np.pi * 34)) ** 4 * smooth(0.62, 0.80, s) * smooth(0.90, 0.86, s)
    return 0.8 * smooth(1.05, 0.7, d) - 1.8 * bump(d, 1.18, 0.30) - 0.9 * lines


def cone_detail(s, t):
    h, s = 2 * np.minimum(t, 1 - t), outside(CONE, s)
    folds = np.cos(h * np.pi * 15 + 2.0 * noise(np.stack([s * 3, h * 5, 0 * s], -1), 1.0, 2))
    rags = noise(np.stack([h * 40, 0 * s, 0 * s], -1), 1.0, 6)
    return 1.5 * folds * smooth(0.25, 0.6, s) * smooth(0.95, 0.88, s) + 3.0 * (rags - 0.5) * smooth(0.80, 0.88, s) * smooth(0.97, 0.93, s)


def gill_detail(s, t):
    return 1.8 * np.cos(np.minimum(t, 1 - t) * 2 * np.pi * 18) * smooth(0.55, 0.60, s) * smooth(0.98, 0.85, s)


def stem_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return 0.9 * (noise(np.stack([s * 5, h * 13, 0 * s], -1), 1.0, 3) - 0.5) * 2


def make():
    family, out = {}, []
    paint = {"brown": brown, "red": cap(RED, LOW), "blue": cap(BLUE, HIGH), "green": cap(GREEN, HIGH), "stem": stem, "gills": gills, "ring": ring}
    for number, (skin, at, axis, profile) in CAPS.items():
        cone = number == 0x52
        spine = [(-2, -79, -11, 27, 23, 22), (-2, -72, -11, 26, 22, 22), (-2, -45, -11, 23.5, 20, 20), (-2, 0, -11, 22.5, 19, 19), (-2, 35, -11, 22, 18, 18), (-2, 62, -8, 20, 16, 16)] if cone else \
                [(-1, -75, -21, 26.5, 18.5, 18), (-1, -67, -21, 26, 18, 17.5), (-1, -40, -21, 24, 17, 17), (-1, 0, -22, 21.5, 16.5, 16.5), (-1, 30, -20, 20.5, 17.5, 17.5), (-1, 60, -12, 20, 17, 17), (-1, 84, -6, 19, 16, 16)]
        skirt = [(15, 8), (21, 6.5), (27, 0), (31, -7), (31.5, -11), (28.5, -12.5), (24, -7), (17, -5), (15, -8)]
        parts = [Round("cap", profile, at, axis, 0.03, skin=skin, flat=(False, True), detail=cone_detail if cone else dome_detail, sides=(8, 64), share=1.2),
                 Round("gills", BENEATH_CONE if cone else BENEATH_DOME, at, axis, 0.03, detail=gill_detail, sides=(8, 64), share=0.5),
                 Loft("stem", spine, up=(0, 0, 1), flat=(True, True), detail=stem_detail, sides=(5, 32), share=1.2)]
        parts.append(Round("ring", skirt, (-2, 18, -11) if cone else (-1, 28, -20), axis if not cone else (0, 1, 0), flat=(True, True), least=600, sides=(6, 32), share=0.7))
        out.append(Kin(number, f"mushroom, {skin}", parts, ATLAS, paint, handles=0, family=family, light=lambda n: 0.80 + 0.95 * np.maximum(n @ (0.0, 0.80, 0.60), 0) + 0.10 * n[:, 0]))
    return out


# ------------------------------------------------------------------------------- colours, those of pictures 109 to 112 and 161

RED, BLUE, GREEN = (rgb(196, 0, 0), rgb(92, 0, 6), rgb(255, 96, 70)), (rgb(0, 0, 200), rgb(0, 0, 92), rgb(84, 112, 255)), (rgb(0, 140, 0), rgb(0, 62, 6), rgb(110, 226, 84))
WHITE, CREAM, SOOT = rgb(250, 250, 244), rgb(236, 226, 194), rgb(30, 28, 20)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=0.88)


def cap(tones, profile):
    plain, deep, bright = tones

    def painter(k):
        s = outside(profile, k.s)
        colour = mix(plain, deep, smooth(0.45, 0.8, cloud(k.p, 30, 3)) * 0.45)
        streak = noise(np.stack([s * 5, k.h * 60, 0 * s], -1), 1.0, 4)
        colour = mix(colour, deep, smooth(0.5, 0.8, streak) * 0.35 * smooth(0.3, 0.7, s))
        colour = mix(colour, bright, bump(np.hypot((s - 0.34) / 0.17, (k.h - 0.80) / 0.20), 0, 1.0) * 0.55)              # a wet shine
        colour = mix(colour, deep, bump(s, 0.90, 0.05) * 0.5)
        colour = mix(colour, CREAM * 0.8, smooth(0.955, 0.985, s))                                                    # the lip under the rim
        d = warts(profile, k.s, k.h)
        colour = mix(colour, deep * 0.6, bump(d, 1.12, 0.35) * 0.65)
        crumbs = noise(k.p, 3.5, 8)
        return finish(k, mix(colour, WHITE * (1.05 + 0.14 * crumbs)[..., None], smooth(1.08, 0.92, d)) * 0.80, 0.5 - 0.42 * smooth(1.1, 0.9, d))
    return painter


def brown(k):
    s = outside(CONE, k.s)
    fibre = noise(np.stack([s * 5, k.h * 46, 0 * s], -1), 1.0, 4) * 0.6 + noise(np.stack([s * 9, k.h * 95, 0 * s], -1), 1.0, 5) * 0.4
    colour = mix(rgb(108, 78, 46), rgb(178, 138, 92), smooth(0.25, 0.78, fibre))
    edge = s + 0.05 * (fibre - 0.5)
    colour = mix(colour, rgb(184, 92, 14), smooth(0.335, 0.27, edge))                                                 # the orange crown
    colour = mix(colour, rgb(222, 148, 84), smooth(0.20, 0.08, edge))
    rags = noise(np.stack([k.h * 40, 0 * s, 0 * s], -1), 1.0, 6) + 0.4 * noise(np.stack([k.h * 90, s * 20, 0 * s], -1), 1.0, 7)
    colour = mix(colour, rgb(70, 46, 26), smooth(0.78, 0.90, s + 0.06 * (rags - 0.7)) * 0.8)
    colour = mix(colour, rgb(18, 12, 8), smooth(0.865, 0.90, s + 0.07 * (rags - 0.7)))                                # the burnt, ragged rim
    colour = mix(colour, rgb(220, 190, 150), smooth(0.70, 0.88, fibre) * 0.45 * smooth(0.4, 0.5, s) * smooth(0.85, 0.8, s))
    return finish(k, colour)


def stem(k):
    fibre = noise(np.stack([k.s * 5, k.h * 13, 0 * k.s], -1), 1.0, 3)
    colour = mix(rgb(222, 212, 178), rgb(248, 240, 212), smooth(0.25, 0.7, fibre))
    colour = mix(colour, rgb(150, 134, 100), smooth(0.40, 0.05, k.h) * 0.3)
    colour = mix(colour, rgb(148, 132, 96), smooth(0.12, 0.0, k.s) * 0.7)                                               # earth at the foot
    return finish(k, mix(colour, SOOT, smooth(0.74, 0.94, k.s) * 0.9))                                                   # dark under the cap


def gills(k):
    leaf = 0.5 + 0.5 * np.cos(k.h * np.pi * 36)
    colour = mix(rgb(84, 74, 52), CREAM, leaf ** 1.3)
    colour = mix(colour, SOOT, smooth(0.62, 0.84, k.s) * 0.92)
    return finish(k, colour)


def ring(k):
    frill = 0.5 + 0.5 * np.cos(k.h * np.pi * 16)
    return finish(k, mix(rgb(178, 164, 128), CREAM, frill) * (1 - 0.35 * smooth(0.55, 0.8, k.s))[..., None])
