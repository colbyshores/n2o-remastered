"""The ant leader, model 75: the ant of ant.py with a larger head, long jaws, longer legs, and a gaster held up high that
carries three yellow chevrons. Its followers are model 46."""
import numpy as np

from bugs import ant
from bugs.ant import BLACK, CREAM, WINE, finish, gloss, plates
from ink import bump, cloud, mix, noise, ramp, rgb, smooth
from insect import Insect
from kit import Atlas, Blob, Loft, limb, unit

ATLAS = Atlas({"gaster": (0, 0, 216, 280), "chest": (0, 280, 216, 232), "head": (216, 0, 200, 200), "leg": (216, 200, 104, 312),
               "eye": (416, 0, 96, 88), "jaw": (416, 88, 96, 424), "scape": (320, 200, 48, 156), "whip": (320, 356, 48, 156)})

# (knee, foot) in the game's order (k_leader), y up, and where the leg meets the body
LEGS = [((94, 88, -142), (128, -80, -214), (18, 26, -66)), ((108, 92, -74), (155, -79, -132), (24, 26, -27)), ((101, 88, 71), (142, -79, 140), (28, 26, 18)),
        ((-96, 87, -142), (-142, -78, -210), (-18, 26, -66)), ((-112, 88, -71), (-164, -80, -128), (-24, 26, -27)), ((-106, 90, 76), (-150, -79, 143), (-28, 26, 18))]
LIMB = [(0.0, 9), (0.14, 11, 0, -3), (0.24, 7.5, 0, -2), (0.5, 11.5, 0, 1), (0.8, 13, 0, 1), (0.94, 9.5, 0, 0), (1.0, 8.5), (1.07, 7.5), (1.22, 11, 2, 0), (1.38, 12, 2, 0),
        (1.52, 8), (1.58, 5.4), (1.78, 5.2), (1.96, 4.4, 0, 1), (2.02, 4, 7, 2), (2.03, 1.6, 20, 1)]

# The gaster points up and back: its spine starts at the waist, `along` units on it.
WAIST, RISE = np.array((0.0, 29.0, -104.0)), unit(np.array((0.0, 0.574, -0.819)))
GASTER = [(-4, 0, 0, 0), (-1, 12, 11, 9), (10, 27, 30, 14), (30, 44, 52, 21), (58, 58, 69, 30), (94, 71, 80, 39), (130, 78, 82, 44), (164, 74, 73, 42), (198, 58, 53, 34),
          (228, 39, 31, 24), (248, 25, 15, 15), (261, 12, 7, 7), (265, 0, 0, 0)]
CHEVRONS = (30, 58, 87)                                    # where their points lie, `along` the spine
EDGES = (0.545, 0.665, 0.775, 0.875)


def gaster_detail(s, t):
    return plates(s, EDGES, 2.8, 0.09)


def make():
    parts = [
        Loft("gaster", [(*(WAIST + RISE * a), w, up, down) for a, w, up, down in GASTER], straight=RISE, detail=gaster_detail, sides=(6, 56), belly=(13 / 32, 0.2)),
        Loft("chest", [(0, 33, 80, 13, 13, 13), (0, 35, 64, 21, 21, 17), (0, 41, 46, 33, 33, 23), (0, 44, 20, 42, 41, 28), (0, 43, -4, 41, 41, 27), (0, 40, -32, 34, 35, 24),
                       (0, 36, -58, 26, 27, 20), (0, 32, -78, 14, 16, 13), (0, 30, -87, 9, 10, 9), (0, 33, -96, 12, 24, 11), (0, 31, -105, 10, 17, 10), (0, 30, -115, 9, 9, 9)],
             straight=(0, 0, -1), detail=ant.chest_detail, flat=(True, True), sides=(6, 48), belly=(13 / 32, 0.2)),
        Loft("head", [(0, 33, 64, 0, 0, 0), (0, 32, 67, 23, 18, 16), (0, 28, 79, 42, 31, 25), (0, 22, 99, 53, 38, 32, 0.92, 0.95), (0, 13, 122, 54, 37, 33, 0.92, 0.95),
                      (0, 1, 143, 46, 31, 27), (0, -9, 160, 35, 21, 17), (0, -16, 173, 20, 12, 10), (0, -19, 179, 0, 0, 0)],
             straight=(0, -0.32, 0.947), detail=ant.head_detail, sides=(6, 52), share=1.2, belly=(13 / 32, 0.2)),
    ]
    for i, (knee, foot, body) in enumerate(LEGS):
        parts.append(limb(f"leg.{i}", body, knee, foot, LIMB, (2 * i, 2 * i + 1), skin="leg", detail=ant.leg_detail, flat=(True, True), sides=(3, 16), share=3))
    for i, x in enumerate((1, -1)):
        parts += [
            Blob(f"eye.{i}", (x * 42, 32, 126), (x * 6, -6, 17), (x * 5, 15, 5), (x * 10, -3, -2), skin="eye", least=600, sides=(4, 28), share=1.5),
            Loft(f"jaw.{i}", [(x * 34, 4, 128, 13, 11, 11), (x * 47, -4, 142, 14, 12, 12), (x * 61, -17, 160, 13.5, 11, 11), (x * 66, -29, 176, 12, 9.5, 9.5), (x * 58, -42, 192, 10, 8, 8),
                              (x * 41, -54, 207, 8, 6.5, 6.5), (x * 22, -64, 220, 5.5, 4.5, 4.5), (x * 9, -69, 228, 2.4, 2.2, 2.2), (x * 4, -70, 230, 0, 0, 0)],
                 skin="jaw", up=(0, 0.6, 0.8), flat=(True, False), sides=(4, 18), share=3, detail=jaw_detail),
            Loft(f"scape.{i}", [(x * 9, 25, 132, 4.4, 4.4, 4.4), (x * 14, 31, 140, 5.4, 5.4, 5.4), (x * 18, 34, 144, 4, 4, 4), (x * 34, 48, 157, 4, 4, 4), (x * 51, 60, 170, 5, 5, 5), (x * 56, 61, 176, 3.2, 3.2, 3.2)],
                 skin="scape", flat=(True, True), sides=(3, 10), share=3),
            Loft(f"whip.{i}", [(x * 50, 61, 168, 3.2, 3.2, 3.2), (x * 57, 58, 183, 4, 4, 4), (x * 73, 43, 230, 4.5, 4.5, 4.5), (x * 84, 31, 262, 5, 5, 5), (x * 89, 26, 276, 2.4, 2.4, 2.4)],
                 skin="whip", flat=(True, True), sides=(3, 10), share=3, detail=lambda s, t: 1.5 * np.abs(np.cos(s * np.pi * 10)) ** 0.6 - 1.2),
        ]
    return Insect(0x75, "ant leader", parts, ATLAS, {"gaster": gaster, "chest": ant.chest, "head": ant.head, "leg": ant.leg, "eye": ant.eye, "jaw": jaw, "scape": ant.feeler, "whip": ant.whip},
                  handles=12)


def jaw_detail(s, t):
    return -2.0 * bump(s, 0.20, 0.02) - 1.4 * bump(np.minimum(t, 1 - t), 0.36, 0.03) * bump(s, 0.5, 0.3)


# ------------------------------------------------------------------------------- colours: the ant's, but for the gaster and the jaws

def gaster(k):
    along, x, front = (k.p - WAIST) @ RISE, np.abs(k.p[..., 0]), smooth(0.44, 0.56, k.h)
    v = along - 0.80 * x                                    # the chevrons' own direction
    colour = ramp(v, (0, rgb(150, 38, 34)), (24, rgb(132, 24, 24)), (52, rgb(112, 20, 22)), (84, WINE), (104, rgb(46, 16, 22)), (126, BLACK), (260, rgb(24, 14, 18)))
    colour = mix(colour, rgb(212, 120, 104), bump(np.hypot((k.s - 0.17) / 0.05, (k.h - 0.93) / 0.10), 0, 1.6) * 0.6)
    colour = mix(colour, rgb(112, 74, 90), bump(k.h, 0.82, 0.2) * (bump(k.s, 0.60, 0.05) + 0.7 * bump(k.s, 0.72, 0.05)) * 0.55)
    edge = 1.3 * (noise(k.p, 4, 3) - 0.5)
    for i, at in enumerate(CHEVRONS):
        half, reach = 7.0, (47, 57, 63)[i]
        mid = v - at
        on = smooth(half + 1.2, half - 0.6, np.abs(mid) + edge) * smooth(reach + 2, reach - 4, x + edge) * front
        rim = smooth(half + 6, half, np.abs(mid)) * smooth(reach + 9, reach, x) * front
        colour = mix(colour, rgb(44, 12, 14), rim * 0.75)
        glint = bump(mid, -14, 7) * smooth(reach, reach - 12, x) * front * smooth(0.35, 0.7, noise(k.p * (1, 1, 1), 5, 4))
        colour = mix(colour, rgb(206, 118, 108), glint * 0.55)
        colour = mix(colour, mix(rgb(255, 214, 24), rgb(236, 150, 6), smooth(-half, half, mid)), on)
    for e in EDGES:
        colour = mix(colour, colour * 0.35, bump(k.s, e + 0.012, 0.018))
        colour = mix(colour, rgb(150, 84, 70), bump(k.s, e - 0.012, 0.012) * 0.35 * front)
    colour = mix(colour, colour * 0.45, smooth(0.42, 0.2, k.h))
    hairs = smooth(0.70, 0.9, noise(np.stack([k.s * 32, k.h * 90, 0 * k.s], -1), 1.0, 5))
    return finish(k, mix(colour, rgb(176, 104, 84), hairs * 0.16 * front))


def jaw(k):
    colour = ramp(k.s, (0, rgb(110, 22, 22)), (0.18, rgb(150, 32, 30)), (0.6, rgb(158, 40, 36)), (0.85, rgb(96, 22, 24)), (1, rgb(24, 10, 14)))
    colour = mix(colour, CREAM, bump(k.h, 0.80, 0.16) * (0.9 * bump(k.s, 0.38, 0.13) + 0.8 * bump(k.s, 0.66, 0.12)) * 0.7)
    colour = mix(colour, rgb(34, 10, 12), bump(k.s, 0.20, 0.025) * 0.9)
    teeth = smooth(0.1, 0.7, np.cos(k.s * 2 * np.pi * 13)) * smooth(0.35, 0.45, k.s)
    colour = mix(colour, rgb(26, 8, 10), teeth * bump(k.h, 0.40, 0.18) * 0.75)
    colour = mix(colour, colour * 0.35, smooth(0.45, 0.1, k.h))
    return finish(k, colour * (0.9 + 0.2 * cloud(k.p, 7, 6))[..., None])
