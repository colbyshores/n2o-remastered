"""The termite. The game draws 55, body and legs, and 85, the golden head with its long jaws, which nods and flies off when it
dies: both are closed where they meet. One picture for the two."""
import numpy as np

import ink
from bugs.family import Kin
from ink import bump, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Loft, limb

ATLAS = Atlas({"abdomen": (0, 0, 200, 304), "chest": (0, 304, 200, 208), "head": (200, 0, 200, 256), "leg": (400, 0, 112, 312),
               "jaw": (200, 256, 104, 256), "lip": (304, 256, 96, 56), "whip": (304, 312, 48, 200)})

# (knee, foot) in the game's order (k_termite), y up, and where the leg meets the body
LEGS = [((78, 24, -96), (118, -88, -158), (28, 14, -60)), ((88, 24, -56), (145, -88, -102), (30, 13, -29)), ((82, 24, 42), (128, -88, 101), (34, 13, 17)),
        ((-84, 24, -97), (-126, -88, -152), (-28, 14, -60)), ((-97, 24, -53), (-150, -88, -98), (-30, 13, -29)), ((-94, 24, 46), (-141, -88, 104), (-34, 13, 17))]
LIMB = [(0.0, 9), (0.16, 11, 0, -3), (0.27, 7.5, 0, -2), (0.52, 10.5, 0, 1), (0.82, 11.5, 0, 0), (0.94, 9.5), (1.0, 8.5), (1.07, 7.5), (1.25, 9.5, 1, 0),
        (1.50, 8), (1.60, 6), (1.64, 5), (1.80, 4.8), (1.94, 4.2, 0, 1), (2.0, 4, 5, 3), (2.02, 1.6, 18, 2)]
EDGES = (0.165, 0.275, 0.375, 0.47, 0.565, 0.66, 0.755, 0.85)       # the rear edges of the abdomen's plates
SEAMS = (0.42, 0.66, 0.84)                                  # and of the thorax's


def plates(s, edges, height, reach=0.085):
    out = 0.0
    for e in edges:
        out = out + height * np.where(s < e, smooth(e - reach, e - 0.006, s), smooth(e + 0.010, e, s))
    return out


def abdomen_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    rim = 1.5 * bump(h, 0.47, 0.035) - 2.2 * bump(h, 0.42, 0.03)
    return plates(s, EDGES, 3.6) * smooth(0.1, 0.4, h) + rim * smooth(0.04, 0.12, s) * smooth(0.98, 0.9, s)


def chest_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return plates(s, SEAMS, 3.0, 0.14) * smooth(0.35, 0.5, h) - 1.8 * bump(h, 0.40, 0.04) - 1.4 * bump(h, 1.0, 0.035) * smooth(0.12, 0.2, s)


def head_shape(s, t, x, y):
    ridge = np.maximum(0, 1 - np.abs(t - 0.5) / 0.03) * smooth(0.12, 0.25, s) * smooth(0.80, 0.62, s)
    return x, y + 1.6 * ridge


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    arms = bump(h - (1 - 1.6 * (s - 0.66)), 0, 0.03) * smooth(0.64, 0.67, s) * smooth(0.86, 0.80, s)          # the seam forks over the mouth
    return -1.5 * arms - 1.5 * bump(h, 0.40, 0.04) - 2.0 * bump(s, 0.10, 0.02) * smooth(0.4, 0.5, h)


def leg_detail(s, t):
    spines = np.maximum(0, np.cos(s * 2 * np.pi * 27)) ** 4 * bump(np.minimum(t, 1 - t), 0.02, 0.10) * smooth(0.52, 0.56, s) * smooth(0.96, 0.92, s)
    return 2.4 * spines - 1.6 * bump(s, 0.135, 0.012) - 1.8 * bump(s, 0.452, 0.012) - 1.4 * bump(s, 0.765, 0.01) - 1.0 * (bump(s, 0.82, 0.01) + bump(s, 0.88, 0.01))



def make():
    family = {}
    paint = {"abdomen": abdomen, "chest": chest, "head": head, "leg": leg, "jaw": jaw, "lip": lip, "whip": whip}
    body = [
        Loft("abdomen", [(0, 20, -60, 0, 0, 0), (0, 20, -62, 22, 18, 14), (0, 20, -72, 36, 30, 23), (0, 18, -95, 46, 37, 29), (0, 16, -130, 54, 41, 35), (0, 13, -170, 59, 44, 38),
                         (0, 9, -205, 58, 43, 39), (0, 4, -240, 54, 40, 36), (0, -3, -270, 47, 34, 28), (0, -9, -292, 36, 25, 21), (0, -15, -307, 22, 13, 13), (0, -20, -316, 9, 5, 6), (0, -21, -319, 0, 0, 0)],
             straight=(0, 0, -1), detail=abdomen_detail, sides=(6, 56), belly=(13 / 32, 0.18)),
        Loft("chest", [(0, 28, 92, 0, 0, 0), (0, 28, 89, 14, 10, 10), (0, 28, 78, 22, 15, 15), (0, 29, 66, 32, 22, 21), (0, 29, 58, 48, 30, 28), (0, 29, 42, 51, 34, 30), (0, 29, 16, 46, 32, 28),
                       (0, 28, -8, 42, 30, 27), (0, 27, -34, 41, 30, 27), (0, 26, -58, 37, 28, 25), (0, 25, -72, 31, 21, 20), (0, 24, -86, 20, 12, 12)],
             straight=(0, 0, -1), detail=chest_detail, flat=(False, True), sides=(6, 48), belly=(13 / 32, 0.18)),
    ]
    for i, (knee, foot, at) in enumerate(LEGS):
        body.append(limb(f"leg.{i}", at, knee, foot, LIMB, (2 * i, 2 * i + 1), skin="leg", detail=leg_detail, flat=(True, True), sides=(3, 16), share=2.6))
    front = [
        Loft("head", [(0, 26, 45, 0, 0, 0), (0, 26, 47, 30, 18, 14), (0, 26, 54, 44, 26, 23), (0, 25, 70, 50, 32, 27), (0, 20, 100, 51, 32, 29, 0.95, 0.95), (0, 8, 139, 48, 31, 28, 0.95, 0.95),
                      (0, -4, 170, 45, 24, 21), (0, -10, 188, 40, 16, 15), (0, -13, 200, 31, 10, 10), (0, -15, 208, 19, 5, 6), (0, -15, 211, 0, 0, 0)],
             straight=(0, 0, 1), shape=head_shape, detail=head_detail, sides=(6, 56), belly=(13 / 32, 0.18)),
        Loft("lip", [(0, -13, 194, 20, 7, 7), (0, -15, 206, 19, 6, 6), (0, -18, 218, 14, 4.5, 4.5), (0, -20, 226, 7, 3, 3), (0, -21, 229, 0, 0, 0)], flat=(True, False), least=600, sides=(4, 20), share=0.8),
    ]
    for i, x in enumerate((1, -1)):
        front += [
            Loft(f"jaw.{i}", [(x * 30, -15, 186, 14, 10, 10), (x * 36, -19, 203, 14.5, 10, 10), (x * 38, -26, 224, 13, 9, 9), (x * 34, -34, 247, 11, 7.5, 7.5), (x * 26, -42, 269, 8.5, 6, 6),
                              (x * 15, -48, 288, 5.5, 4, 4), (x * 6, -52, 300, 2.6, 2.2, 2.2), (x * 2, -53, 304, 0, 0, 0)],
                 skin="jaw", flat=(True, False), sides=(4, 18), share=3, detail=jaw_detail),
            Loft(f"whip.{i}", [(x * 36, 0, 192, 3.6, 3.6, 3.6), (x * 47, 6, 206, 3.6, 3.6, 3.6), (x * 60, 11, 220, 3.8, 3.8, 3.8), (x * 78, 8, 247, 4, 4, 4), (x * 95, 3, 274, 4, 4, 4), (x * 105, -2, 290, 2.6, 2.6, 2.6)],
                 skin="whip", flat=(True, True), sides=(3, 10), share=3, detail=lambda s, t: 1.7 * np.abs(np.cos(s * np.pi * 14)) ** 0.7 - 1.2),
        ]
    return [Kin(0x55, "termite, body", body, ATLAS, paint, handles=12, share=0.66, family=family, poses=False),
            Kin(0x85, "termite, head", front, ATLAS, paint, handles=0, share=0.34, family=family, poses=False)]


def jaw_detail(s, t):
    teeth = np.maximum(0, np.cos(s * 2 * np.pi * 9)) ** 3 * bump(s, 0.5, 0.25) * bump(np.minimum(t, 1 - t), 0.27, 0.10)
    return -1.6 * bump(s, 0.13, 0.02) + 1.2 * teeth


# ------------------------------------------------------------------------------- colours, those of picture 166

BROWN, RUST, ORANGE, GOLD, LEMON, CREAM = rgb(58, 22, 2), rgb(140, 66, 6), rgb(212, 118, 14), rgb(238, 172, 18), rgb(252, 218, 60), rgb(255, 246, 176)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=0.64)


def gloss(k, along, up, long, wide):
    d = np.hypot((k.s - along) / long, (k.h - up) / wide)
    return smooth(1.0, 0.35, d) * 0.75 + 0.25 * smooth(1.9, 0.5, d)


def between(s, edges):
    """0 just behind one edge .. 1 at the next."""
    marks = (0.0, *edges, 1.0)
    out = np.zeros(np.shape(s))
    for a, b in zip(marks[:-1], marks[1:]):
        out = np.where((s >= a) & (s < b), (s - a) / (b - a), out)
    return out


def abdomen(k):
    f = between(k.s, EDGES)
    back = ramp(f, (0, BROWN), (0.10, rgb(112, 50, 4)), (0.35, rgb(186, 92, 8)), (0.62, ORANGE), (0.80, GOLD), (0.90, rgb(196, 104, 10)), (0.97, BROWN), (1, BROWN))
    side = ramp(f, (0, rgb(92, 50, 4)), (0.2, rgb(170, 116, 16)), (0.55, rgb(240, 200, 64)), (0.8, rgb(255, 228, 112)), (0.95, rgb(110, 60, 6)), (1, rgb(70, 32, 2)))
    colour = mix(side, back, smooth(0.60, 0.67, k.h + 0.02 * np.cos(f * 6.28)))
    colour = mix(colour, CREAM, bump(k.h, 0.90, 0.10) * bump(f, 0.70, 0.20) * smooth(0.0, 0.1, k.s) * 0.55)
    colour = mix(colour, rgb(110, 46, 4), bump(k.h, 1.0, 0.055) * 0.55)                       # a darker line down the back
    colour = mix(colour, BROWN, bump(k.h, 0.63, 0.03) * 0.6)
    colour = mix(colour, BROWN, smooth(0.90, 0.985, k.s) * 0.75)
    colour = mix(colour, rgb(60, 24, 8), smooth(0.38, 0.20, k.h) * 0.85)
    fine = noise(np.stack([k.s * 130, k.h * 26, 0 * k.s], -1), 1.0, 6)
    return finish(k, colour * (0.90 + 0.2 * fine)[..., None])


def chest(k):
    f = between(k.s, SEAMS)
    colour = ramp(f, (0, BROWN), (0.12, RUST), (0.45, ORANGE), (0.75, GOLD), (0.88, LEMON), (0.96, BROWN), (1, BROWN))
    colour = mix(colour, ramp(k.s, (0, RUST), (0.2, GOLD), (0.40, rgb(250, 200, 60)), (0.42, RUST)), smooth(SEAMS[0], SEAMS[0] - 0.02, k.s) * 0.8)
    colour = mix(colour, CREAM, (gloss(k, 0.31, 0.80, 0.085, 0.13) + 0.8 * gloss(k, 0.565, 0.80, 0.05, 0.12) + 0.7 * gloss(k, 0.77, 0.82, 0.035, 0.10)) * 0.8)
    for e in SEAMS:
        colour = mix(colour, BROWN, bump(k.s, e + 0.004, 0.016) * smooth(0.3, 0.5, k.h) * 0.9)
    colour = mix(colour, rgb(120, 52, 4), bump(k.h, 1.0, 0.05) * smooth(0.2, 0.3, k.s) * 0.75)
    colour = mix(colour, rgb(62, 24, 8), smooth(0.46, 0.26, k.h) * 0.85)
    return finish(k, colour * (0.90 + 0.2 * cloud(k.p, 12, 2))[..., None])


def head(k):
    colour = ramp(k.h, (0.40, RUST), (0.60, rgb(208, 104, 8)), (0.80, rgb(230, 138, 12)), (1.0, rgb(200, 104, 10)))
    colour = mix(colour, rgb(150, 64, 4), smooth(0.22, 0.06, k.s) * 0.85)
    colour = mix(colour, LEMON, bump(np.hypot((k.s - 0.52) / 0.32, (k.h - 0.80) / 0.17), 0, 1.0) * 0.85)      # the two shines of the original
    colour = mix(colour, CREAM, bump(np.hypot((k.s - 0.55) / 0.13, (k.h - 0.79) / 0.05), 0, 1.0) * 0.85)
    ridge = bump(k.h, 1.0, 0.030) * smooth(0.10, 0.2, k.s) * smooth(0.70, 0.64, k.s)
    colour = mix(colour, rgb(120, 54, 4), bump(k.h, 0.955, 0.03) * smooth(0.10, 0.2, k.s) * smooth(0.70, 0.64, k.s) * 0.8)
    colour = mix(colour, rgb(255, 232, 96), ridge)                                                          # the yellow line over the crown
    arms = bump(k.h - (1 - 1.6 * (k.s - 0.66)), 0, 0.035) * smooth(0.64, 0.67, k.s) * smooth(0.86, 0.80, k.s)
    colour = mix(colour, rgb(110, 46, 4), arms * 0.85)
    colour = mix(colour, rgb(150, 66, 6), smooth(0.78, 0.88, k.s) * 0.8)
    colour = mix(colour, rgb(66, 26, 8), smooth(0.46, 0.28, k.h) * 0.85)
    return finish(k, colour * (0.92 + 0.16 * cloud(k.p, 9, 5))[..., None])


def lip(k):
    return finish(k, mix(ramp(k.s, (0, RUST), (0.5, GOLD), (1, rgb(150, 70, 8))), CREAM, gloss(k, 0.5, 0.95, 0.2, 0.2) * 0.6))


def leg(k):
    colour = ramp(k.s, (0, RUST), (0.12, ORANGE), (0.3, GOLD), (0.45, RUST), (0.6, rgb(230, 146, 16)), (0.76, rgb(200, 112, 12)), (0.95, rgb(170, 88, 10)), (1, BROWN))
    colour = mix(colour, CREAM, bump(k.h, 0.80, 0.18) * (0.9 * bump(k.s, 0.31, 0.11) + 0.8 * bump(k.s, 0.61, 0.10) + 0.5 * bump(k.s, 0.85, 0.05)) * 0.75)
    for at, wide in ((0.135, 0.02), (0.452, 0.024), (0.765, 0.016), (0.82, 0.012), (0.88, 0.012)):
        colour = mix(colour, BROWN, bump(k.s, at, wide) * 0.9)
    spines = np.maximum(0, np.cos(k.s * 2 * np.pi * 27)) ** 4 * smooth(0.45, 0.1, k.h) * smooth(0.52, 0.56, k.s)
    colour = mix(colour, BROWN, spines * 0.7)
    return finish(k, mix(colour, colour * rgb(120, 80, 50), smooth(0.58, 0.22, k.h)))


def jaw(k):
    colour = ramp(k.s, (0, RUST), (0.15, ORANGE), (0.4, GOLD), (0.7, ORANGE), (0.88, rgb(120, 52, 4)), (1, rgb(40, 14, 2)))
    colour = mix(colour, CREAM, bump(k.h, 0.84, 0.13) * bump(k.s, 0.42, 0.28) * 0.75)
    colour = mix(colour, rgb(112, 46, 2), bump(k.h, 0.62, 0.06) * smooth(0.14, 0.2, k.s) * 0.8)                # the grain of the original's jaws
    colour = mix(colour, BROWN, bump(k.s, 0.13, 0.025) * 0.85)
    teeth = np.maximum(0, np.cos(k.s * 2 * np.pi * 9)) ** 2 * bump(k.s, 0.5, 0.27)
    colour = mix(colour, rgb(70, 26, 2), teeth * bump(k.h, 0.48, 0.12) * 0.85)
    return finish(k, mix(colour, colour * 0.35, smooth(0.45, 0.15, k.h)))


def whip(k):
    joint = np.abs(np.cos(k.s * np.pi * 14)) ** 0.7
    colour = mix(rgb(84, 40, 8), ramp(k.s, (0, rgb(150, 84, 16)), (1, rgb(226, 178, 44))), joint)
    return finish(k, colour * (0.55 + 0.45 * k.h)[..., None], 0.6)
