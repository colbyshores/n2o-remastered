"""The last boss, type 20. The game puts it together (draw_last_boss, place.c): 3A the shell with the tail curled under it,
86 the neck and the two claws, 89 the head, which bites, and three times each the legs 87 (right) and 88 (left), which it turns
about the middle of the body. One picture for all five. The triangle numbers count each model once."""
import numpy as np
from scipy.interpolate import PchipInterpolator

import ink
from bugs.family import Kin
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Blob, Loft, Part, unit

ATLAS = Atlas({"shell": (0, 0, 190, 392), "neck": (0, 392, 190, 120), "head": (190, 0, 200, 228), "arm": (390, 0, 122, 280),
               "leg": (190, 228, 110, 284), "rib": (300, 228, 90, 120), "spike": (300, 348, 90, 164), "chin": (390, 280, 82, 92),
               "eye": (472, 280, 40, 92), "tooth": (390, 372, 60, 80), "spur": (450, 372, 62, 140)})


class Curl(Part):
    """A tube whose back runs through `crest` and its inside through `base`, both (y, z); wide: half widths."""

    def __init__(self, name, rows, narrow=None, **more):
        super().__init__(name, **more)
        rows = np.array(rows, float)
        middle = (rows[:, 0:2] + rows[:, 2:4]) / 2
        step = np.sqrt((np.diff(middle, axis=0) ** 2).sum(1) + np.diff(rows[:, 4]) ** 2)
        self.length, self.at, self.narrow = float(step.sum()), np.concatenate([[0], np.cumsum(step)]) / step.sum(), narrow
        self.curve = PchipInterpolator(self.at, np.column_stack([middle, (rows[:, 0:2] - rows[:, 2:4]) / 2, rows[:, 4]]), axis=0)

    def form(self, s, t):
        r, a = self.curve(np.clip(s, 0, 1)), 2 * np.pi * t
        sn, cs = np.sin(a), -np.cos(a)
        x = r[..., 4] * np.sign(sn) * np.abs(sn) ** 0.92
        if self.narrow:
            x = x * self.narrow(np.clip(s, 0, 1), cs)
        return np.concatenate([x[..., None], r[..., :2] + r[..., 2:4] * cs[..., None]], -1)


# back (y, z), inside (y, z), half width: from behind the head over the back, down and forward again to the sting
BODY = [(118, 106, 118, 106, 0), (138, 104, 98, 101, 32), (149, 96, 86, 92, 53), (154, 74, 79, 76, 62), (157, 40, 76, 44, 66), (158, 0, 75, 0, 65), (154, -72, 75, -66, 65), (148, -116, 73, -108, 66),
        (134, -164, 65, -136, 65), (99, -204, 55, -153, 58), (49, -221, 39, -162, 48), (3, -210, 21, -164, 40), (-24, -184, 6, -154, 32), (-31, -160, -3, -146, 21), (-18, -146, -18, -146, 0)]
EDGES = (0.13, 0.235, 0.34, 0.445, 0.55, 0.65, 0.74, 0.82, 0.89)
FLESH = 0.41                                                # so far along the body the sides are open between the ribs

DOWN, FRONT, TOP = unit(np.array((0.0, -0.83, 0.55))), unit(np.array((0.0, 0.55, 0.83))), np.array((0.0, 167.0, 118.0))
HEAD = [(-7, 0, 0, 0), (-5, 36, 7, 5), (2, 58, 16, 8), (16, 62, 26, 9), (36, 56, 37, 10), (56, 54, 46, 11), (75, 66, 44, 10), (90, 53, 41, 11), (108, 44, 38, 11), (125, 37, 36, 11), (144, 29, 27, 9), (156, 23, 16, 8), (162, 13, 7, 6), (164, 0, 0, 0)]
EYES = (("eye.a", 62, 31, 10, 6.5), ("eye.b", 49, 45, 7, 5), ("eye.c", 78, 26, 6, 4.5))       # name, `down` the head, x, long, high


def plates(s, edges, height, reach):
    out = 0.0
    for e in edges:
        out = out + height * np.where(s < e, smooth(e - reach, e - 0.004, s), smooth(e + 0.008, e, s))
    return out


def shell_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    armour = np.maximum(smooth(0.60, 0.66, h), smooth(FLESH - 0.01, FLESH + 0.05, s) * smooth(0.12, 0.3, h))
    rough = cells(s * 34, h * 13, 4)
    return armour * (plates(s, EDGES, 6.0, 0.08) - 0.5 * smooth(0.10, 0.02, rough[1] - rough[0])) - 1.6 * bump(h, 1.0, 0.04) * smooth(0.1, 0.2, s)


def neck_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return plates(s, (0.30, 0.58), 4.0, 0.13) * smooth(0.45, 0.6, h) + 1.6 * (noise(np.stack([s * 14, h * 24, 0 * s], -1), 1.0, 5) - 0.5)


def head_shape(s, t, x, y):
    h = 2 * np.minimum(t, 1 - t)
    bone = bump(h, 0.90, 0.07) * bump(s, 0.62, 0.24)                # the two pale ridges beside the nose
    pit = bump(np.hypot((s - 0.46) * 1.7, h - 0.74), 0, 0.13)       # the hollow of the large eye
    return x, y + 4.0 * bone - 5.5 * pit - 3.0 * bump(h, 1.0, 0.05) * smooth(0.40, 0.5, s) * smooth(0.95, 0.85, s)


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    creases = noise(np.stack([s * 13 + 3 * np.abs(h - 0.8), h * 26, 0 * s], -1), 1.0, 8)
    return 3.0 * (creases - 0.5) * smooth(0.5, 0.6, h) - 1.8 * bump(s - 0.12 * (1 - h), 0.30, 0.03) * smooth(0.5, 0.7, h)


def arm_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    cords = noise(np.stack([s * 9 + h, h * 11, 0 * s], -1), 1.0, 3)
    return 2.6 * (cords - 0.5) - 2.0 * bump(s, 0.30, 0.02) - 2.0 * bump(s, 0.50, 0.018)


def leg_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.8 * bump(s, 0.185, 0.014) - 1.8 * bump(s, 0.455, 0.014) - 1.4 * bump(s, 0.80, 0.012) - 1.2 * bump(h, 0.52, 0.05) * smooth(0.5, 0.55, s) * smooth(0.95, 0.85, s)


def body():
    parts = [Curl("shell", BODY, narrow=lambda s, cs: 1 - 0.20 * smooth(0.15, -0.35, cs) * smooth(FLESH + 0.03, FLESH - 0.06, s), detail=shell_detail, sides=(6, 48), belly=(13 / 32, 0.3)),
             Loft("sting", [(0, -17, -152, 15, 12, 11), (0, -18, -141, 11, 9, 8), (0, -20, -126, 6, 5, 5), (0, -21, -111, 0, 0, 0)], skin="spike", flat=(True, False), sides=(3, 14), share=1.2)]
    for i, x in enumerate((1, -1)):
        for j, z in enumerate((78, 25, -26, -70)):
            parts.append(Loft(f"rib.{i}{j}", [(x * 48, 143, z, 4, 6, 6), (x * 58, 132, z, 6, 14, 14), (x * 64, 117, z, 6, 16, 16), (x * 64, 101, z + 1, 5.5, 11, 11), (x * 60, 86, z + 2, 3.5, 5.5, 5.5), (x * 53, 73, z + 3, 0, 0, 0)],
                              up=(0, 0, 1), skin="rib", least=600, flat=(True, False), sides=(4, 14), share=1.3))
    return parts


def front():
    parts = [Loft("neck", [(0, 116, 66, 46, 24, 30), (0, 117, 80, 60, 36, 36), (0, 117, 98, 72, 46, 38), (0, 114, 120, 84, 42, 34), (0, 109, 138, 88, 30, 28), (0, 104, 150, 72, 18, 20), (0, 102, 157, 0, 0, 0)],
                  straight=(0, 0, 1), flat=(True, False), detail=neck_detail, sides=(5, 36), belly=(13 / 32, 0.25)),
             Loft("chin", [(0, 84, 104, 30, 18, 20), (0, 66, 128, 28, 15, 18), (1, 51, 152, 23, 11, 14), (2, 40, 172, 14, 7, 9), (3, 33, 185, 6, 4, 4), (3, 31, 189, 0, 0, 0)], up=(0, 0.8, 0.6), flat=(True, False), least=600, sides=(4, 20), share=0.8)]
    for i, x in enumerate((1, -1)):
        parts += [
            Loft(f"arm.{i}", [(x * 56, 130, 112, 22, 24, 24), (x * 78, 130, 122, 20, 21, 21), (x * 104, 121, 128, 17, 17, 18), (x * 132, 106, 134, 20, 21, 21), (x * 156, 82, 145, 23, 23, 23), (x * 172, 54, 166, 20, 20, 20),
                              (x * 187, 28, 194, 15, 16, 16), (x * 205, 4, 226, 10, 11.5, 11.5), (x * 209, -22, 252, 6, 7, 7), (x * 207, -48, 278, 0, 0, 0)],
                 skin="arm", up=(0, 0.7, 0.7), flat=(True, False), sides=(4, 24), share=1.6, detail=arm_detail),
            Loft(f"barb.{i}", [(x * 156, 92, 142, 14, 15, 15), (x * 172, 98, 134, 11, 11, 11), (x * 190, 106, 124, 6, 6, 6), (x * 208, 113, 114, 0, 0, 0)], skin="spike", up=(0, 0.6, 0.8), flat=(True, False), sides=(3, 14), share=1.8),
            Loft(f"claw.{i}", [(x * 156, 64, 164, 15, 16, 16), (x * 148, 48, 184, 13, 14, 14), (x * 143, 28, 206, 8.5, 9, 9), (x * 142, 0, 231, 0, 0, 0)], skin="spike", up=(0, 0.7, 0.7), flat=(True, False), sides=(4, 14), share=1.8)]
    return parts


def skull():
    head = Loft("head", [(*(TOP + DOWN * a - FRONT * 4), w, up, back, 1.15, 1) for a, w, up, back in HEAD], up=FRONT, straight=DOWN, shape=head_shape, detail=head_detail, sides=(6, 44), share=2.2, belly=(13 / 32, 0.12))
    parts = [head]
    for i, x in enumerate((1, -1)):
        parts.append(Loft(f"horn.{i}", [(x * 42, 158, 126, 15, 9, 9), (x * 54, 163, 119, 10, 6, 6), (x * 67, 168, 109, 0, 0, 0)], skin="tooth", flat=(True, False), least=600, sides=(4, 12), share=1.4))
        for name, a, at, long, high in EYES:
            s = head.s_of(1, TOP[1] + DOWN[1] * a - FRONT[1] * 4)
            t = np.linspace(0.27, 0.5, 200)
            p, n = head.surface(np.full(200, s), t)
            k = np.abs(np.abs(p[:, 0]) - at).argmin()
            p, n = p[k] * (x * np.sign(p[k, 0]), 1, 1), n[k] * (x * np.sign(p[k, 0]), 1, 1)
            along = unit(np.array((x * 0.86, 0.5, 0.0)) - n * n.dot((x * 0.86, 0.5, 0.0)))
            parts.append(Blob(f"{name}.{i}", p - n * 1.5, along * long, np.cross(n, along) * high * x, n * high * 0.8, skin="eye", least=600 if name == "eye.a" else 1200, sides=(4, 16), share=1.8))
        for j, (tx, y, z, long) in enumerate(((7, 40, 208, 14), (18, 45, 200, 12))):
            parts.append(Loft(f"tooth.{i}{j}", [(x * tx, y, z, 4, 4, 4), (x * tx, y - long * 0.5, z + 2.5, 3, 3, 3), (x * tx * 0.9, y - long, z + 1, 0, 0, 0)], skin="tooth", up=(0, 0, 1), flat=(True, False), least=1200, sides=(3, 10), share=1))
    return parts


def leg(x):
    rows = [(50, 103, 13, 28, 24), (66, 98, 17, 29, 24), (90, 90, 16, 19, 19), (128, 101, 15, 15, 15), (164, 115, 15, 14, 15), (184, 120, 15, 15, 16), (203, 107, 17, 15, 16), (220, 70, 17, 13, 13),
            (238, 18, 16, 13, 13), (246, -12, 14, 11, 12), (249, -48, 8, 6, 7), (249, -85, 0, 0, 0)]
    return [Loft("leg", [(x * a, y, 0, w, up, low) for a, y, w, up, low in rows], skin="leg", up=(x * 0.35, 1, 0), flat=(True, False), sides=(3, 24), share=1.5, detail=leg_detail),
            Loft("spur", [(x * 185, 116, 0, 14, 21, 21), (x * 185, 127, 0, 11, 14.5, 15), (x * 185, 141, 0, 5.5, 6.5, 7), (x * 185, 154, 0, 0, 0, 0)], skin="spur", up=(1, 0, 0), flat=(True, False), sides=(4, 14), share=1)]


def make():
    family = {}
    paint = {"shell": shell, "rib": rib, "neck": neck, "chin": chin, "arm": arm, "spike": spike, "head": head, "eye": eye, "tooth": tooth, "leg": leg_skin, "spur": spur}
    return [Kin(n, f"last boss, {what}", parts, ATLAS, paint, handles=0, share=share, family=family, poses=False)
            for n, what, parts, share in ((0x3A, "body", body(), 0.30), (0x86, "neck and claws", front(), 0.28), (0x89, "head", skull(), 0.22), (0x87, "right leg", leg(1), 0.10), (0x88, "left leg", leg(-1), 0.10))]


# ------------------------------------------------------------------------------- colours, those of pictures 66 to 69

PITCH, MOSS, OLIVE, HUSK, CREAM = rgb(18, 14, 8), rgb(54, 47, 27), rgb(108, 97, 60), rgb(178, 160, 112), rgb(252, 236, 192)
FLUSH, BLOOD = rgb(196, 158, 146), rgb(98, 20, 14)


def finish(k, colour, relief=1.2, glow=0.75):
    """The game lights the original of this one, with red from below: here that is in the picture."""
    colour = mix(colour, colour * rgb(190, 84, 66) + rgb(16, 2, 1), smooth(0.66, 0.30, k.h) * glow)
    return ink.finish(k, colour, relief, light=0.57)


def between(s, edges):
    marks, out = (0.0, *edges, 1.0), np.zeros(np.shape(s))
    for a, b in zip(marks[:-1], marks[1:]):
        out = np.where((s >= a) & (s < b), (s - a) / (b - a), out)
    return out


def shell(k):
    f = between(k.s, EDGES)
    colour = ramp(f, (0, PITCH), (0.08, MOSS), (0.28, OLIVE), (0.55, HUSK), (0.80, OLIVE), (0.95, MOSS), (1, PITCH))
    colour = mix(colour, CREAM, bump(f, 0.55, 0.34) * (bump(k.h, 0.93, 0.19)) * 0.85)             # the pale sheen across each plate
    colour = mix(colour, MOSS, smooth(0.80, 0.62, k.h) * 0.55)
    colour = mix(colour, PITCH, bump(k.h, 0.62, 0.045) * smooth(FLESH + 0.05, FLESH - 0.05, k.s) * 0.9)
    crack = cells(k.s * 34, k.h * 13, 4)
    colour = mix(colour, MOSS, smooth(0.10, 0.02, crack[1] - crack[0]) * 0.30 * smooth(0.5, 0.65, k.h))
    colour = mix(colour, MOSS, smooth(0.50, 0.75, cloud(k.p, 15, 7)) * 0.5)
    meat = 0.5 + 0.5 * np.cos(k.s * 2 * np.pi * 38 + 3 * np.sin(k.h * 9))
    flesh = mix(rgb(46, 10, 8), mix(BLOOD, rgb(150, 54, 40), bump(k.h, 0.35, 0.3)), meat * 0.8)
    inside = np.maximum(smooth(0.61, 0.585, k.h) * smooth(FLESH + 0.02, FLESH - 0.03, k.s), smooth(0.42, 0.30, k.h) * 0.75)
    return finish(k, mix(colour, flesh, inside))


def rib(k):
    colour = ramp(k.s, (0, OLIVE), (0.30, HUSK), (0.60, rgb(170, 152, 108)), (0.85, rgb(110, 88, 56)), (1, PITCH))
    colour = mix(colour, HUSK, bump(k.h, 0.5, 0.18) * bump(k.s, 0.4, 0.35) * 0.3)
    colour = mix(colour, MOSS, (smooth(0.18, 0.05, k.h) + smooth(0.82, 0.95, k.h)) * 0.5)
    return finish(k, colour, glow=0)


def neck(k):
    crease = noise(np.stack([k.s * 14, k.h * 24, 0 * k.s], -1), 1.0, 5)
    colour = mix(MOSS, OLIVE, smooth(0.3, 0.75, crease))
    colour = mix(colour, HUSK, bump(k.h, 0.92, 0.2) * (bump(k.s, 0.24, 0.10) + bump(k.s, 0.50, 0.12)) * 0.75)
    colour = mix(colour, PITCH, (bump(k.s, 0.31, 0.03) + bump(k.s, 0.59, 0.03)) * 0.85)
    colour = mix(colour, rgb(56, 16, 12), smooth(0.48, 0.3, k.h) * 0.85)
    return finish(k, colour)


def chin(k):
    folds = 0.5 + 0.5 * np.cos(k.s * 2 * np.pi * 8)
    colour = mix(rgb(40, 8, 8), rgb(118, 30, 24), folds * smooth(0.5, 0.9, k.h))
    return finish(k, mix(colour, mix(PITCH, MOSS, 0.5), smooth(0.62, 0.45, k.h)))


def streaks(k, seed, long=5.0, wide=13.0):
    return noise(np.stack([k.s * long + 1.5 * k.h, k.h * wide, 0 * k.s], -1), 1.0, seed) * 0.65 + noise(np.stack([k.s * long * 2.3, k.h * wide * 2.1, 0 * k.s], -1), 1.0, seed + 1) * 0.35


def arm(k):
    grain = streaks(k, 3)
    upper = mix(rgb(40, 34, 20), rgb(150, 134, 96), smooth(0.35, 0.72, grain))
    claw = mix(rgb(30, 22, 20), mix(FLUSH, rgb(222, 194, 184), bump(k.h, 0.85, 0.25)), smooth(0.38, 0.56, grain))
    colour = mix(upper, claw, smooth(0.44, 0.62, k.s))
    colour = mix(colour, PITCH, (bump(k.s, 0.30, 0.028) + bump(k.s, 0.50, 0.024)) * 0.8)
    colour = mix(colour, rgb(110, 34, 28), smooth(0.86, 1.0, k.s) * 0.7)
    return finish(k, mix(colour, colour * rgb(96, 60, 54), smooth(0.55, 0.2, k.h)))


def spike(k):
    colour = ramp(k.s, (0, MOSS), (0.25, rgb(150, 130, 112)), (0.55, FLUSH), (0.85, rgb(150, 86, 74)), (1, rgb(70, 18, 14)))
    colour = mix(colour, rgb(246, 232, 224), bump(k.h, 0.86, 0.16) * bump(k.s, 0.45, 0.35) * 0.75)
    colour = mix(colour, rgb(48, 30, 26), smooth(0.60, 0.42, streaks(k, 6, 4, 10)) * 0.55 * smooth(0.8, 0.6, k.s))
    return finish(k, mix(colour, colour * 0.45, smooth(0.5, 0.2, k.h)))


def head(k):
    grain = noise(np.stack([k.s * 13 + 3 * np.abs(k.h - 0.8), k.h * 26, 0 * k.s], -1), 1.0, 8)
    colour = mix(rgb(32, 27, 15), rgb(112, 100, 68), smooth(0.25, 0.8, 0.6 * grain + 0.4 * cloud(k.p, 14, 2)))
    colour = mix(colour, HUSK, bump(np.hypot((k.s - 0.20) * 2.0, k.h - 0.90), 0, 0.22) * 0.6)                       # the brow
    ridge = bump(k.h, 0.885, 0.095) * smooth(0.42, 0.52, k.s) * smooth(0.90, 0.74, k.s)
    colour = mix(colour, rgb(250, 226, 200), ridge)                                                         # the pale ridges beside the nose
    colour = mix(colour, HUSK, bump(k.h, 0.62, 0.06) * bump(k.s, 0.56, 0.12) * 0.6)
    colour = mix(colour, PITCH, bump(k.h, 1.0, 0.05) * smooth(0.36, 0.46, k.s) * smooth(0.92, 0.82, k.s) * 0.8)
    x, down = np.abs(k.p[..., 0]), (k.p - TOP) @ DOWN
    for _, a, at, long, high in EYES:                                                                             # sockets, also for the far level
        d = np.hypot(((x - at) * 0.86 - (down - a) * 0.5) / long, ((down - a) * 0.86 + (x - at) * 0.5) / high)
        colour = mix(colour, rgb(150, 138, 106), bump(d, 1.75, 0.5) * smooth(0.5, 0.55, k.h) * 0.45)
        colour = mix(colour, rgb(8, 6, 6), smooth(1.35, 1.0, d) * smooth(0.5, 0.55, k.h))
    colour = mix(colour, rgb(96, 34, 26), smooth(0.75, 0.95, k.s) * 0.45)
    bars = smooth(0.0, 0.5, np.cos(k.h * 2 * np.pi * 6.5))                                                       # the teeth of the original: pale bars at the lip
    lip = smooth(0.86, 0.875, k.s) * smooth(0.52, 0.6, k.h)
    colour = mix(colour, mix(rgb(20, 8, 6), rgb(230, 206, 188), bars), lip * 0.95)
    return finish(k, mix(colour, PITCH, smooth(0.46, 0.34, k.h) * 0.85), 1.4)


def eye(k):
    colour = mix(rgb(6, 5, 6), rgb(58, 46, 30), bump(k.h, 0.9, 0.35) * 0.8)
    return finish(k, mix(colour, rgb(255, 250, 226), bump(np.hypot(k.s - 0.55, (k.h - 0.82) * 0.9), 0, 0.13)), 0)


def tooth(k):
    colour = ramp(k.s, (0, OLIVE), (0.35, rgb(196, 176, 150)), (0.8, rgb(236, 218, 200)), (1, rgb(180, 140, 124)))
    return finish(k, mix(colour, colour * 0.45, smooth(0.5, 0.2, k.h)))


def leg_skin(k):
    grain = streaks(k, 9, 3.0, 9.0)
    colour = mix(rgb(82, 76, 46), rgb(136, 126, 84), smooth(0.3, 0.75, grain))
    colour = mix(colour, rgb(196, 186, 146), bump(k.h, 0.82, 0.18) * (bump(k.s, 0.34, 0.12) + 0.8 * bump(k.s, 0.62, 0.15)) * 0.7)
    colour = mix(colour, rgb(66, 74, 34), bump(k.s, 0.45, 0.07) * 0.6)                                              # greener at the knee
    for at, wide in ((0.185, 0.02), (0.455, 0.02), (0.80, 0.016)):
        colour = mix(colour, PITCH, bump(k.s, at, wide) * 0.85)
    colour = mix(colour, mix(rgb(110, 60, 46), PITCH, smooth(0.93, 1.0, k.s)), smooth(0.80, 0.92, k.s) * 0.75)
    return finish(k, mix(colour, colour * rgb(110, 84, 70), smooth(0.55, 0.2, k.h)))


def spur(k):
    colour = ramp(k.s, (0, rgb(120, 112, 70)), (0.5, rgb(150, 138, 96)), (0.85, rgb(176, 158, 128)), (1, rgb(90, 60, 46)))
    return finish(k, mix(colour, colour * 0.5, smooth(0.5, 0.1, k.h) * 0.4), glow=0)
