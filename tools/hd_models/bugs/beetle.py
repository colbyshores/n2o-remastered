"""The beetle, model 08 (red). Ridged wing cases with a sunken seam, a narrow collar, golden jaws, a black tail."""
import numpy as np

import ink
import source
from ink import bump, cells, cloud, mix, noise, pick, picture, ramp, rgb, smooth
from insect import Insect
from kit import Atlas, Blob, Loft

ATLAS = Atlas({"case": (0, 0, 232, 360), "leg": (232, 0, 104, 360), "feeler": (336, 0, 32, 360), "eye": (368, 0, 64, 64),
               "tail": (368, 64, 144, 96), "jaw": (368, 160, 56, 200), "tooth": (424, 160, 40, 120), "collar": (0, 360, 232, 152),
               "head": (232, 360, 200, 152)})

BELLY = (13 / 32, 0.16)

# foot groups in the game's order (k_beetle): x of knee, x of foot, z; where the leg leaves the body
LEGS = [(-151, -199, 114, 84), (137, 187, 114, 84), (173, 222, 0, -4), (179, 229, -108, -84), (-189, -240, 0, -4), (-189, -239, -108, -84)]


def case_shape(s, t, x, y):
    seam = np.maximum(0, 1 - np.abs(t - 0.5) / 0.075) ** 1.5 * smooth(0.02, 0.2, s) * smooth(1.0, 0.8, s)
    under = smooth(0.225, 0.175, np.minimum(t, 1 - t))          # below the rim the belly is narrower
    return x * (1 - 0.17 * under), y - 15 * seam


def case_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    ribs = np.cos((h - 0.46) / 0.54 * 2 * np.pi * 7)            # seven furrows on each wing case
    on = smooth(0.46, 0.54, h) * smooth(0.985, 0.95, h) * smooth(0.10, 0.24, s) * smooth(0.99, 0.9, s)
    pits = 0.5 + 0.5 * np.cos(s * 2 * np.pi * 46)
    rim = bump(h, 0.42, 0.035) * 2.2 - bump(h, 0.47, 0.03) * 1.2
    rings = -1.6 * smooth(0.40, 0.3, h) * np.maximum(0, np.cos(s * 2 * np.pi * 7)) ** 8
    return on * (1.5 * ribs - 0.9 * pits * smooth(0.0, -1.0, ribs)) + rim + rings - 2.0 * bump(h, 1.0, 0.03)


def leg(i, knee, foot, z, z_body):
    side = np.sign(knee)
    rows = [(side * 58, -44, z_body, 11, 11, 11), (side * 82, -36, z_body + (z - z_body) * 0.35, 15, 14, 13),
            (side * (abs(knee) - 26), -13, z + (z_body - z) * 0.12, 14, 13, 12), (knee, -6, z, 9.5, 10, 10),
            (knee + side * 9, -18, z, 8, 9, 8), (knee + (foot - knee) * 0.62, -50, z, 7, 8, 7), (foot - side * 6, -69, z, 5, 5, 5),
            (foot + side * 6, -75, z, 4.5, 4, 3), (foot + side * 20, -78, z + 3, 2.2, 2, 1.5)]

    def weights(p, s, uv):
        w = smooth(80, abs(knee) - 8, np.abs(p[:, 0]))
        return np.tile((i, 255), (len(p), 1)), np.stack([w, 0 * w], 1)
    return Loft(f"leg.{i}", rows, skin="leg", share=2.6, flat=(True, True), detail=leg_detail, weights=weights, sides=(3, 14))


def leg_detail(s, t):
    ring = -bump(s, 0.415, 0.012) * 2 - bump(s, 0.115, 0.012) * 2 - bump(s, 0.82, 0.01) * 1.2 - bump(s, 0.88, 0.01) * 1.2
    spines = np.maximum(0, np.cos(s * 2 * np.pi * 30)) ** 4 * smooth(0.45, 0.5, s) * smooth(0.82, 0.78, s) * bump(np.minimum(t, 1 - t), 0.0, 0.12)
    return ring + 1.6 * spines


def make():
    parts = [
        Loft("case", [(0, -22, 121, 0, 0, 0), (0, -21, 119, 40, 26, 28), (0, -18, 110, 74, 50, 40), (0, -15, 90, 93, 65, 45),
                      (0, -12, 48, 104, 74, 48, 0.94, 0.9), (0, -11, 0, 108, 76, 50, 0.94, 0.85), (0, -13, -60, 106, 73, 49, 0.95, 0.85),
                      (0, -16, -107, 101, 71, 48, 0.94, 0.85), (0, -21, -160, 92, 62, 45, 0.95, 0.9), (0, -28, -205, 79, 49, 40), (0, -35, -230, 63, 36, 33),
                      (0, -40, -245, 42, 22, 24), (0, -43, -252, 20, 10, 12), (0, -44, -255, 0, 0, 0)],
             straight=(0, 0, 1), shape=case_shape, detail=case_detail, sides=(8, 64), share=0.8, belly=BELLY),
        Loft("tail", [(0, -42, -196, 68, 36, 30), (0, -43, -224, 65, 34, 30), (0, -47, -252, 52, 27, 25), (0, -53, -276, 33, 17, 18), (0, -58, -293, 14, 8, 10), (0, -60, -301, 0, 0, 0)],
             straight=(0, 0, 1), flat=(True, False), sides=(5, 30), share=0.5,
             detail=lambda s, t: -1.5 * np.maximum(0, np.cos(s * 2 * np.pi * 5)) ** 6),
        Loft("collar", [(0, -26, 100, 54, 40, 32), (0, -25, 116, 62, 46, 35), (0, -23, 140, 65, 48, 37, 0.9, 0.9), (0, -23, 170, 60, 44, 36, 0.9, 0.9),
                        (0, -24, 193, 54, 38, 33, 0.92, 0.9), (0, -26, 206, 44, 28, 25), (0, -28, 211, 0, 0, 0)],
             straight=(0, 0, 1), flat=(True, False), sides=(6, 48), detail=collar_detail, belly=BELLY),
        Loft("head", [(0, -30, 194, 46, 26, 27), (0, -30, 212, 50, 28, 29, 0.9, 0.9), (0, -33, 232, 45, 25, 27, 0.9, 0.9), (0, -39, 250, 36, 19, 23),
                      (0, -46, 264, 25, 11, 14), (0, -50, 271, 0, 0, 0)],
             straight=(0, 0, 1), flat=(True, False), sides=(6, 40), detail=head_detail, belly=BELLY),
        *(leg(i, *k) for i, k in enumerate(LEGS)),
    ]
    for i, x in enumerate((1, -1)):
        parts += [
            Loft(f"jaw.{i}", [(x * 22, -48, 246, 11, 9, 9), (x * 34, -56, 262, 11, 9, 9), (x * 41, -65, 279, 9, 7.5, 7.5), (x * 35, -73, 294, 6.5, 5.5, 5.5),
                              (x * 20, -78, 303, 3.5, 3.5, 3.5), (x * 6, -80, 306, 1.2, 1.2, 1.2)], skin="jaw", flat=(True, True), sides=(4, 14), share=9),
            Loft(f"tooth.{i}", [(x * 9, -52, 258, 7, 6, 6), (x * 11, -62, 274, 5.5, 5, 5), (x * 7, -71, 289, 2, 2, 2)], skin="tooth", least=600,
                 flat=(True, True), sides=(3, 10), share=2),
            Blob(f"eye.{i}", (x * 41, -23, 221), (x * 4, 3, 15), (x * 3, 16, -2), (x * 13, -3, -2), skin="eye", least=600, sides=(4, 24), share=1.5),
            Loft(f"feeler.{i}", [(x * 31, -20, 234, 5, 5, 5), (x * 50, -4, 240, 4.2, 4.2, 4.2), (x * 74, 9, 242, 4.6, 4.6, 4.6), (x * 118, 20, 229, 4, 4, 4),
                                 (x * 160, 29, 213, 3.6, 3.6, 3.6), (x * 186, 35, 203, 2.6, 2.6, 2.6)], skin="feeler", flat=(True, True),
                 sides=(3, 10), share=3, detail=lambda s, t: 1.3 * np.abs(np.cos(s * np.pi * 11)) ** 0.6 - 1),
        ]
    return Insect(8, "red beetle", parts, ATLAS, {"case": case, "tail": tail, "collar": collar, "head": head, "leg": leg_skin, "jaw": jaw,
                                                  "tooth": jaw, "eye": eye, "feeler": feeler}, handles=6, flags=source.LIT | source.FADE)


def collar_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return bump(h, 0.42, 0.05) * 2 - bump(s, 0.80, 0.05) * 1.8 * smooth(0.4, 0.5, h) - bump(h, 1.0, 0.03) * 1.6


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -bump(s, 0.67, 0.03) * 1.8 * smooth(0.45, 0.55, h) - 1.5 * bump(np.abs(h - 0.8), 0.08, 0.05) * smooth(0.3, 0.45, s) * smooth(0.62, 0.55, s)


# ------------------------------------------------------------------------------- colours

RED, DEEP, MAROON, PALE, GOLD = rgb(214, 6, 4), rgb(120, 8, 10), rgb(46, 12, 14), rgb(232, 168, 176), rgb(236, 172, 30)
LIGHT = 0.64                # the original is drawn unlit; the lights double a colour that faces them


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def case(k):
    art = picture(174)
    z = k.p[..., 2]
    # The original's half picture: down it runs along the back; across it from the rim, whose place moves in towards the
    # tail, over the shoulder line to the seam.
    along = (-114, -92, 0, 107, 185, 235, 255)

    def across(rim, shoulder, seam):
        a, b, c = (np.interp(-z, along, x) for x in (rim, shoulder, seam))
        return np.where(k.h < 0.6, a + (b - a) * np.clip((k.h - 0.41) / 0.19, 0, 1), b + (c - b) * np.clip((k.h - 0.6) / 0.4, 0, 1))
    across, down = (across((2, 4, 4.5, 6, 11, 16, 18), (10, 11, 11, 13, 18, 24, 25), (31,) * 7),
                    across((9, 11, 22, 34, 39, 41, 42), (8, 11, 22, 34, 41, 45, 45), (8, 11, 22, 35, 42, 46.5, 47)))
    base = pick(art, (32, 49), across, down)[..., :3]
    soft = pick(art, (32, 49), across, down, blur=22)[..., :3]
    colour = mix(base, soft, 0.35)
    grey = colour.mean(-1, keepdims=True)
    colour = np.clip(grey + (colour - grey) * 1.12, 0, 1)
    colour = mix(colour, colour * rgb(120, 60, 66), bump(k.h, 1.0, 0.018))
    belly = smooth(0.43, 0.38, k.h)
    dark = ramp(k.s, (0, MAROON), (0.5, rgb(74, 12, 14)), (1, rgb(20, 8, 10)))
    colour = mix(colour, dark, belly)
    colour = mix(colour, rgb(20, 8, 10), smooth(0.95, 0.985, k.s) * 0.8)
    return finish(k, colour, 1.0)


def tail(k):
    colour = ramp(k.s, (0, rgb(24, 10, 12)), (0.5, rgb(20, 11, 14)), (1, rgb(12, 8, 11)))
    colour = colour + rgb(52, 30, 36) * (bump(k.h, 0.82, 0.3) * 0.55)[..., None]
    return finish(k, colour, 1.2)


def collar(k):
    streak = pick(picture(174), (32, 49), np.interp(k.h, (0, 0.4, 1), (4, 9, 31)), 1 + 7 * (1 - k.s))[..., :3]
    red = mix(rgb(236, 12, 8), DEEP, cloud(k.p * (1, 1, 0.35), 16, 3) * 0.7)
    colour = mix(red, streak, 0.45)
    colour = mix(colour, MAROON, bump(k.h, 0.74, 0.09) * smooth(0.05, 0.3, k.s) * smooth(0.7, 0.5, k.s) * 0.85)
    band = smooth(0.60, 0.68, k.s) * smooth(0.93, 0.86, k.s) * smooth(0.38, 0.5, k.h)          # the pale band behind the head
    colour = mix(colour, mix(PALE, rgb(250, 226, 220), bump(k.h, 1.0, 0.35)), band * (0.75 + 0.25 * cloud(k.p, 9, 5)))
    colour = mix(colour, rgb(60, 12, 14), smooth(0.40, 0.33, k.h))
    return finish(k, colour)


def head(k):
    colour = mix(rgb(240, 22, 10), rgb(176, 12, 6), cloud(k.p, 10, 11) * 0.8)
    colour = mix(colour, rgb(255, 128, 96), smooth(1.0, 0.4, np.hypot((k.s - 0.42) / 0.10, (k.h - 0.88) / 0.07)) * 0.65)
    colour = mix(colour, MAROON, bump(k.h, 0.64, 0.12) * bump(k.s, 0.35, 0.3) * 0.9)
    colour = mix(colour, MAROON, bump(k.h, 1.0, 0.045) * smooth(0.10, 0.22, k.s) * smooth(0.62, 0.50, k.s) * 0.85)
    colour = mix(colour, MAROON, bump(k.s, 0.65, 0.04) * smooth(0.45, 0.55, k.h) * 0.95)
    lip = smooth(0.67, 0.72, k.s) * smooth(0.38, 0.5, k.h)
    colour = mix(colour, mix(GOLD, rgb(250, 214, 130), bump(k.h, 1.0, 0.25)), lip)
    colour = mix(colour, rgb(96, 40, 16), lip * bump(k.h, 1.0, 0.04))
    colour = mix(colour, rgb(110, 48, 16), smooth(0.86, 0.95, k.s) * lip * 0.9)
    colour = mix(colour, rgb(56, 14, 14), smooth(0.40, 0.32, k.h))
    pits = cells(k.s * 34, k.h * 30, 8)[0]
    return finish(k, colour * (0.84 + 0.2 * smooth(0.1, 0.4, pits))[..., None])


def leg_skin(k):
    colour = mix(rgb(226, 14, 10), rgb(110, 6, 8), smooth(0.5, 0.12, k.h))
    colour = mix(colour, rgb(255, 170, 158), bump(k.h, 0.80, 0.22) * (bump(k.s, 0.22, 0.14) + 0.8 * bump(k.s, 0.49, 0.08) + 0.6 * bump(k.s, 0.74, 0.08)) * 0.8)
    for at in (0.115, 0.415, 0.82, 0.88):
        colour = mix(colour, rgb(44, 6, 8), bump(k.s, at, 0.022) * 0.85)
    colour = mix(colour, rgb(60, 12, 12), smooth(0.86, 0.97, k.s) * 0.75)
    hairs = smooth(0.62, 0.85, noise(np.stack([k.s * 130, k.h * 7, 0 * k.s], -1), 1.0, 9)) * smooth(0.45, 0.5, k.s)
    colour = mix(colour, rgb(50, 8, 8), hairs * 0.45)
    return finish(k, colour)


def jaw(k):
    colour = ramp(k.s, (0, rgb(170, 84, 18)), (0.25, GOLD), (0.6, rgb(252, 206, 90)), (0.85, rgb(150, 70, 14)), (1, rgb(70, 28, 12)))
    colour = mix(colour, colour * 0.35, smooth(0.45, 0.12, k.h))
    colour = mix(colour, rgb(255, 240, 180), bump(k.h, 0.82, 0.16) * bump(k.s, 0.45, 0.35) * 0.6)
    return finish(k, colour)


def eye(k):
    a, b = k.s * 13, k.h * 11
    near, second = cells(a, b, 4)
    colour = mix(rgb(46, 16, 18), rgb(104, 44, 26), smooth(0.05, 0.5, second - near) * 0.8)
    colour = mix(colour, rgb(250, 214, 140), bump(np.hypot((k.s - 0.55) * 1.3, k.h - 0.78), 0, 0.22) * 0.95)
    colour = mix(colour, rgb(24, 8, 10), smooth(0.45, 0.2, k.h) * 0.7)
    return finish(k, colour)


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 11)) ** 0.6
    colour = mix(rgb(70, 6, 8), rgb(214, 24, 18), joint) * (0.6 + 0.4 * k.h)[..., None]
    return finish(k, colour, 0.6)
