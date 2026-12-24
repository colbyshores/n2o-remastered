"""The ant, model 46: glossy red, black eyes, a gaster that turns black, ringed shins."""
import numpy as np

import ink
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from insect import Insect
from kit import Atlas, Blob, Loft, limb

ATLAS = Atlas({"gaster": (0, 0, 208, 232), "chest": (0, 232, 208, 280), "head": (208, 0, 208, 200), "leg": (208, 200, 112, 312),
               "eye": (416, 0, 96, 96), "jaw": (416, 96, 96, 104), "scape": (320, 200, 48, 156), "whip": (320, 356, 48, 156)})

# (knee, foot) in the game's order (k_ant), y up, and where the leg meets the body
LEGS = [((78, 37, -122), (114, -80, -178), (16, 24, -62)), ((94, 36, -63), (137, -80, -112), (22, 23, -26)), ((88, 38, 60), (128, -80, 116), (26, 24, 20)),
        ((-85, 36, -122), (-124, -80, -176), (-16, 24, -62)), ((-99, 36, -60), (-146, -80, -108), (-22, 23, -26)), ((-95, 36, 63), (-134, -80, 120), (-26, 24, 20))]
LIMB = [(0.0, 8), (0.16, 9.5, 0, -3), (0.27, 6.5, 0, -2), (0.5, 9.5, 0, 2), (0.8, 10.5, 0, 3), (0.94, 8.5, 0, 2), (1.0, 7.5), (1.08, 6), (1.3, 7.2, 2, 0),
        (1.56, 6), (1.62, 4.4), (1.8, 4.2), (1.96, 3.6), (2.02, 3.2, 6, 0), (2.03, 1.4, 17, -1)]


def plates(s, edges, height, reach=0.10):
    """Overlapping plates: each rises towards its rear edge and drops to the next."""
    out = 0.0
    for e in edges:
        out = out + height * np.where(s < e, smooth(e - reach, e - 0.008, s), smooth(e + 0.012, e, s))
    return out


def gaster_detail(s, t):
    return plates(s, (0.33, 0.52, 0.70, 0.86), 2.6)


def chest_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return (-3.2 * bump(s + 0.10 * (h - 0.6), 0.34, 0.03) - 2.6 * bump(s - 0.05 * (h - 0.6), 0.53, 0.025)) * smooth(0.25, 0.4, h) - 1.6 * bump(h, 0.42, 0.05) * bump(s, 0.4, 0.3)


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return (-2.4 * bump(h, 1.0, 0.045) * smooth(0.25, 0.4, s) * smooth(0.72, 0.66, s) - 2.6 * bump(s - 0.07 * (1 - h), 0.72, 0.025) * smooth(0.5, 0.6, h)
            + 1.6 * bump(np.abs(h - 0.86), 0, 0.05) * bump(s, 0.62, 0.14))


def leg_detail(s, t):
    rings = plates(s, (0.655, 0.70, 0.745, 0.79, 0.835, 0.88, 0.925), 1.5, 0.035)
    return rings - 1.6 * bump(s, 0.135, 0.012) - 1.8 * bump(s, 0.455, 0.012)


def make():
    parts = [
        Loft("gaster", [(0, 29, -106, 0, 0, 0), (0, 30, -110, 13, 14, 12), (0, 33, -124, 32, 28, 24), (0, 37, -148, 50, 41, 36), (0, 39, -178, 60, 47, 42),
                        (0, 38, -208, 61, 47, 42), (0, 35, -240, 53, 43, 36), (0, 28, -270, 38, 32, 26), (0, 18, -296, 18, 15, 13), (0, 13, -307, 7, 6, 6), (0, 11, -311, 0, 0, 0)],
             straight=(0, 0, 1), detail=gaster_detail, sides=(6, 56), belly=(13 / 32, 0.2)),
        Loft("chest", [(0, 32, 76, 13, 13, 13), (0, 34, 62, 20, 20, 16), (0, 41, 46, 34, 33, 23), (0, 44, 20, 43, 41, 27), (0, 43, -4, 42, 41, 26), (0, 40, -32, 34, 32, 22),
                       (0, 35, -54, 24, 23, 17), (0, 30, -70, 12, 13, 11), (0, 29, -78, 8.5, 9, 8), (0, 31, -89, 11, 20, 9), (0, 30, -99, 9, 15, 8), (0, 29, -112, 8, 8, 8)],
             straight=(0, 0, -1), detail=chest_detail, flat=(True, True), sides=(6, 48), belly=(13 / 32, 0.2)),
        Loft("head", [(0, 27, 66, 0, 0, 0), (0, 26, 69, 19, 15, 14), (0, 23, 79, 34, 27, 23), (0, 19, 97, 43, 34, 29, 0.92, 0.95), (0, 11, 118, 44, 33, 30, 0.92, 0.95),
                      (0, 1, 137, 38, 28, 24), (0, -8, 152, 29, 19, 15), (0, -14, 163, 17, 11, 9), (0, -17, 169, 0, 0, 0)],
             straight=(0, -0.32, 0.947), detail=head_detail, sides=(6, 52), share=1.2, belly=(13 / 32, 0.2)),
    ]
    for i, (knee, foot, body) in enumerate(LEGS):
        parts.append(limb(f"leg.{i}", body, knee, foot, LIMB, (2 * i, 2 * i + 1), skin="leg", detail=leg_detail, flat=(True, True), sides=(3, 16), share=3))
    for i, x in enumerate((1, -1)):
        parts += [
            Blob(f"eye.{i}", (x * 34, 27, 121), (x * 5, -5, 14), (x * 4, 13, 4), (x * 9, -3, -2), skin="eye", least=600, sides=(4, 28), share=1.5),
            Loft(f"jaw.{i}", [(x * 17, -14, 150, 10, 8, 8), (x * 22, -21, 163, 9.5, 7, 7), (x * 18, -27, 173, 8, 5, 5), (x * 9, -30, 179, 5, 3.5, 3.5), (x * 1, -31, 180, 1.5, 1.5, 1.5)],
                 skin="jaw", flat=(True, True), sides=(4, 16), share=4),
            Loft(f"scape.{i}", [(x * 9, 16, 128, 4, 4, 4), (x * 14, 27, 138, 5, 5, 5), (x * 18, 32, 143, 3.8, 3.8, 3.8), (x * 34, 47, 157, 3.8, 3.8, 3.8), (x * 51, 60, 170, 4.8, 4.8, 4.8), (x * 56, 61, 176, 3, 3, 3)],
                 skin="scape", flat=(True, True), sides=(3, 10), share=3),
            Loft(f"whip.{i}", [(x * 50, 61, 168, 3, 3, 3), (x * 57, 58, 183, 3.7, 3.7, 3.7), (x * 73, 43, 230, 4.3, 4.3, 4.3), (x * 84, 31, 262, 4.9, 4.9, 4.9), (x * 89, 26, 276, 2.4, 2.4, 2.4)],
                 skin="whip", flat=(True, True), sides=(3, 10), share=3, detail=lambda s, t: 1.5 * np.abs(np.cos(s * np.pi * 10)) ** 0.6 - 1.2),
        ]
    return Insect(0x46, "ant", parts, ATLAS, {"gaster": gaster, "chest": chest, "head": head, "leg": leg, "eye": eye, "jaw": jaw, "scape": feeler, "whip": whip},
                  handles=12)


# ------------------------------------------------------------------------------- colours: the original's own

LIGHT = 0.70                # the round forms catch more light than the original's flat ones


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


RED, ROSE, WINE, BLACK, CREAM = rgb(152, 30, 28), rgb(196, 86, 76), rgb(84, 18, 20), rgb(28, 16, 22), rgb(208, 158, 142)


def gloss(k, along, up, long, wide):
    """A crisp shine on a hard shell, soft at its rim."""
    d = np.hypot((k.s - along) / long, (k.h - up) / wide)
    return smooth(1.0, 0.45, d) * 0.75 + 0.25 * smooth(1.9, 0.5, d)


def gaster(k):
    colour = ramp(k.s + 0.05 * (k.h - 0.5), (0.0, rgb(96, 20, 20)), (0.17, rgb(158, 52, 46)), (0.31, rgb(128, 22, 22)), (0.45, WINE), (0.58, BLACK), (1.0, rgb(24, 14, 18)))
    colour = mix(colour, CREAM, gloss(k, 0.225, 0.93, 0.07, 0.16) * 0.75)
    colour = mix(colour, rgb(96, 60, 72), bump(k.h, 0.80, 0.2) * (bump(k.s, 0.62, 0.08) + 0.7 * bump(k.s, 0.79, 0.07)) * 0.55)
    for e in (0.33, 0.52, 0.70, 0.86):
        colour = mix(colour, colour * 0.35, bump(k.s, e + 0.012, 0.02))
        colour = mix(colour, rgb(190, 104, 74), bump(k.s, e - 0.012, 0.012) * 0.35 * smooth(0.3, 0.6, k.h))
    colour = mix(colour, colour * 0.45, smooth(0.42, 0.2, k.h))
    hairs = smooth(0.70, 0.9, noise(np.stack([k.s * 60, k.h * 60, 0 * k.s], -1) * (0.45, 1.6, 1), 1.0, 5))
    colour = mix(colour, rgb(196, 120, 90), hairs * 0.16 * smooth(0.3, 0.5, k.h))
    return finish(k, colour)


def chest(k):
    colour = mix(rgb(140, 26, 28), rgb(170, 46, 44), cloud(k.p, 26, 2))
    colour = mix(colour, rgb(228, 136, 138), gloss(k, 0.24, 0.86, 0.10, 0.12) * 0.7)
    colour = mix(colour, rgb(206, 100, 92), (gloss(k, 0.43, 0.84, 0.05, 0.10) + gloss(k, 0.61, 0.82, 0.045, 0.10)) * 0.5)
    colour = mix(colour, WINE, bump(k.s + 0.10 * (k.h - 0.6), 0.34, 0.04) * 0.75 * smooth(0.25, 0.4, k.h))
    colour = mix(colour, WINE, bump(k.s - 0.05 * (k.h - 0.6), 0.53, 0.035) * 0.7 * smooth(0.25, 0.4, k.h))
    colour = mix(colour, rgb(50, 12, 14), smooth(0.56, 0.3, k.h) * 0.85)
    colour = mix(colour, rgb(120, 40, 28), smooth(0.70, 0.78, k.s) * 0.7)
    fine = noise(np.stack([k.s * 90, k.h * 30, 0 * k.s], -1), 1.0, 6)
    return finish(k, colour * (0.94 + 0.12 * fine)[..., None])


def head(k):
    colour = mix(rgb(158, 26, 24), rgb(116, 18, 18), cloud(k.p, 16, 4))
    colour = mix(colour, rgb(84, 14, 16), smooth(0.24, 0.10, k.s) * 0.8)
    colour = mix(colour, CREAM, gloss(k, 0.34, 0.86, 0.085, 0.085) * 0.9)                     # the shines of the original's forehead
    colour = mix(colour, rgb(212, 130, 112), gloss(k, 0.60, 0.88, 0.085, 0.030) * 0.75)
    for at, wide, reach in ((1.0, 0.035, 0.30), (0.925, 0.016, 0.44), (0.835, 0.014, 0.50)):    # dark lines down the face
        colour = mix(colour, rgb(44, 8, 10), bump(k.h - 0.10 * (k.s - 0.5), at, wide) * smooth(reach, reach + 0.08, k.s) * smooth(0.76, 0.70, k.s) * 0.85)
    around = np.hypot((k.s - 0.52) * 1.25, k.h - 0.68)
    colour = mix(colour, rgb(34, 8, 12), bump(around, 0, 0.27) * 0.95)                        # dark round the eye
    colour = mix(colour, rgb(18, 10, 14), smooth(0.17, 0.14, around))                         # the eye itself, for the far level
    colour = mix(colour, rgb(236, 222, 214), smooth(0.05, 0.03, np.hypot(k.s - 0.49, k.h - 0.75)))
    lip = k.s - 0.07 * (1 - k.h)
    colour = mix(colour, rgb(206, 150, 130), bump(lip, 0.775, 0.045) * smooth(0.55, 0.7, k.h) * smooth(1.0, 0.94, k.h) * 0.85)    # pale lip
    colour = mix(colour, rgb(26, 6, 8), bump(lip, 0.72, 0.020) * smooth(0.5, 0.6, k.h) * 0.9)
    colour = mix(colour, rgb(24, 6, 8), smooth(0.83, 0.88, lip) * 0.95)                       # the mouth
    colour = mix(colour, rgb(44, 8, 10), smooth(0.42, 0.2, k.h) * 0.85)
    pits = cells(k.s * 46, k.h * 40, 8)[0]
    return finish(k, colour * (0.86 + 0.2 * smooth(0.1, 0.4, pits))[..., None])


def leg(k):
    colour = ramp(k.s, (0, WINE), (0.12, rgb(126, 24, 24)), (0.3, rgb(122, 34, 30)), (0.45, rgb(96, 20, 20)), (0.62, rgb(116, 38, 34)), (0.95, rgb(96, 40, 36)), (1, BLACK))
    shine = bump(k.h, 0.78, 0.2) * (0.9 * bump(k.s, 0.36, 0.1) + 0.6 * bump(k.s, 0.2, 0.08) + 0.6 * bump(k.s, 0.56, 0.09))
    colour = mix(colour, CREAM, shine * 0.75)
    ends = (0.655, 0.70, 0.745, 0.79, 0.835, 0.88, 0.925)
    for e in ends:                                                                            # the shin's rings
        colour = mix(colour, rgb(34, 12, 14), bump(k.s, e + 0.008, 0.013) * 0.9)
        colour = mix(colour, rgb(204, 146, 130), bump(k.s, e - 0.016, 0.014) * smooth(0.4, 0.8, k.h) * 0.75)
    for at in (0.135, 0.455):
        colour = mix(colour, rgb(34, 10, 12), bump(k.s, at, 0.02) * 0.9)
    colour = mix(colour, colour * 0.3, smooth(0.56, 0.25, k.h))
    return finish(k, colour)


def eye(k):
    near, second = cells(k.s * 15, k.h * 12, 3)
    colour = mix(rgb(16, 10, 14), rgb(70, 40, 50), smooth(0.04, 0.45, second - near) * (0.25 + 0.75 * k.h)[..., None][..., 0])
    colour = mix(colour, rgb(236, 224, 220), bump(np.hypot(k.s - 0.42, (k.h - 0.80) * 0.9), 0, 0.16) * 0.95)
    colour = mix(colour, rgb(120, 96, 110), bump(np.hypot(k.s - 0.68, (k.h - 0.66) * 0.9), 0, 0.12) * 0.5)
    return finish(k, colour)


def jaw(k):
    colour = ramp(k.s, (0, RED), (0.25, rgb(150, 60, 46)), (0.5, rgb(170, 96, 74)), (0.7, rgb(74, 22, 20)), (1, rgb(20, 8, 10)))
    teeth = smooth(0.2, 0.7, np.cos(k.s * 2 * np.pi * 9)) * smooth(0.45, 0.55, k.s)
    colour = mix(colour, rgb(26, 8, 10), teeth * bump(k.h, 0.45, 0.25) * 0.8)
    colour = mix(colour, colour * 0.35, smooth(0.45, 0.1, k.h))
    return finish(k, colour)


def feeler(k):
    colour = mix(rgb(96, 14, 14), rgb(176, 48, 40), bump(k.h, 0.85, 0.35))
    colour = mix(colour, rgb(40, 8, 10), np.maximum(smooth(0.86, 0.95, k.s), bump(k.s, 0.26, 0.04)))
    return finish(k, colour)


def whip(k):
    joint = np.abs(np.cos(k.s * np.pi * 10)) ** 0.6
    return finish(k, mix(rgb(38, 8, 10), rgb(156, 34, 28), joint) * (0.55 + 0.45 * k.h)[..., None], 0.6)
