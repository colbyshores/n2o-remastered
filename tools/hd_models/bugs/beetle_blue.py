"""The blue beetle, model 09, and 1F, the same after a hit. The red beetle's build; marbled green wing cases that rise over the
collar in two humps, a violet forehead, amber eyes, and pale jaws like a stag beetle's."""
import numpy as np

import source
from bugs import beetle
from bugs.beetle_kin import Bend, Variant, dead, facing, lift
from ink import bump, cells, cloud, finish, mix, noise, pick, picture, ramp, rgb, smooth
from kit import Atlas, Loft

ATLAS = Atlas({"case": (0, 0, 232, 360), "leg": (232, 0, 104, 360), "feeler": (336, 0, 32, 360), "eye": (368, 0, 64, 64), "tooth": (432, 0, 80, 64),
               "tail": (368, 64, 144, 96), "jaw": (368, 160, 144, 200), "collar": (0, 360, 184, 152), "hump": (184, 360, 152, 152), "head": (336, 360, 176, 152)})
BEND = Bend([(-299, 18, 128, -262), (-245, 20, 74, -207), (-107, 10.5, 14.5, -110), (1, 0, 2, -1), (94, -6, 15, 89), (115, -12, 34, 120), (138, -16, 50, 146),
             (205, -17, 75, 199), (240, -20, 97, 231), (295, -32, 114, 298), (353, -40, 140, 340)])
BELLY = beetle.BELLY


def make():
    red = {p.name: p for p in beetle.make().parts}
    parts = [
        Loft("case", [(0, -10, 134, 0, 0, 0), (0, -10, 131, 40, 34, 34), (0, -10, 121, 64, 49, 44), (0, -9, 101, 87, 62, 48), (0, -8, 60, 102, 75, 50, 0.93, 0.9),
                      (0, -8, 2, 108, 82, 50, 0.93, 0.85), (0, -10, -58, 106, 79, 48, 0.94, 0.85), (0, -13, -107, 101, 76, 46, 0.93, 0.85), (0, -19, -160, 92, 66, 44, 0.94, 0.9),
                      (0, -27, -205, 79, 52, 39), (0, -34, -230, 63, 38, 33), (0, -39, -245, 42, 23, 24), (0, -42, -252, 20, 10, 12), (0, -43, -255, 0, 0, 0)],
             straight=(0, 0, 1), shape=beetle.case_shape, detail=case_detail, sides=(8, 64), share=0.8, belly=BELLY),
        red["tail"], red["collar"],
        Loft("head", [(0, -30, 192, 46, 34, 27), (0, -30, 210, 48, 34, 28, 0.9, 0.9), (0, -32, 228, 45, 31, 27, 0.9, 0.9), (0, -35, 244, 46, 25, 23, 0.85, 0.9),
                      (0, -39, 256, 43, 17, 18, 0.8, 0.9), (0, -42, 264, 34, 9, 12)],
             straight=(0, 0, 1), flat=(True, True), sides=(6, 40), detail=head_detail, belly=BELLY),
        *(red[f"leg.{i}"] for i in range(6))]
    for i, x in enumerate((1, -1)):
        parts += [
            # the wing case's shoulder, which stands out forward over the collar
            Loft(f"hump.{i}", [(x * 36, 30, -90, 28, 28, 30), (x * 40, 36, -40, 38, 38, 34), (x * 44, 39, 20, 44, 40, 38), (x * 45, 41, 70, 44, 37, 40), (x * 46, 44, 108, 37, 32, 40),
                               (x * 48, 52, 136, 25, 23, 34), (x * 49, 63, 151, 13, 13, 18), (x * 49, 71, 157, 4, 5, 6)],
                 straight=(0, 0, 1), skin="hump", flat=(True, True), sides=(4, 32), share=1.2, detail=hump_detail),
            facing(f"eye.{i}", (x * 41, -21, 226), (x * 0.8, 0.5, 0.33), (x * -0.2, -0.3, 0.9), (15, 9, 12), skin="eye", least=600, sides=(5, 24), share=1.5),
            Loft(f"jaw.{i}", [(x * 26, -45, 244, 23, 14, 13), (x * 39, -48, 262, 25, 14, 13), (x * 53, -54, 281, 24, 13, 12), (x * 59, -60, 299, 21, 12, 11), (x * 52, -67, 320, 16, 10, 9),
                              (x * 34, -74, 338, 9, 6.5, 6.5), (x * 14, -79, 349, 5, 4, 4), (x * 2, -81, 353, 1.5, 1.5, 1.5)],
                 skin="jaw", flat=(True, True), sides=(3, 20), share=5, detail=jaw_detail),
            Loft(f"tooth.{i}", [(x * 52, -63, 312, 9, 6, 6), (x * 36, -66, 312, 7, 5, 5), (x * 24, -67, 306, 4, 3.5, 3.5), (x * 17, -67, 300, 1.2, 1.2, 1.2)], skin="tooth", least=600,
                 flat=(True, True), sides=(3, 12), share=3),
            Loft(f"feeler.{i}", [(x * 33, -10, 236, 5, 5, 5), (x * 46, 8, 242, 4.2, 4.2, 4.2), (x * 72, 29, 247, 4.6, 4.6, 4.6), (x * 115, 44, 235, 4, 4, 4),
                                 (x * 158, 59, 221, 3.6, 3.6, 3.6), (x * 183, 67, 212, 2.6, 2.6, 2.6)], skin="feeler", least=600, flat=(True, True),
                 sides=(3, 10), share=3, detail=red["feeler.0"].detail),
        ]
    alive = Variant(9, "blue beetle", parts, ATLAS, {"case": case, "hump": hump, "tail": tail, "collar": collar, "head": head, "leg": leg, "jaw": jaw, "tooth": tooth,
                                                     "eye": eye, "feeler": feeler}, handles=6, flags=source.LIT | source.FADE)
    return [alive, dead(0x1F, "blue beetle, dead", alive, BEND)]


def case_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    a, b = s * 30, h * 13
    lumps = smooth(0.55, 0.1, cells(a, b, 5)[0]) * smooth(0.46, 0.54, h) * smooth(0.985, 0.95, h) * smooth(0.04, 0.12, s) * smooth(0.99, 0.9, s)
    rim = bump(h, 0.42, 0.035) * 2.2 - bump(h, 0.47, 0.03) * 1.2
    rings = -1.6 * smooth(0.40, 0.3, h) * np.maximum(0, np.cos(s * 2 * np.pi * 7)) ** 8
    return 1.5 * lumps + rim + rings - 2.0 * bump(h, 1.0, 0.03)


def hump_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return 1.4 * smooth(0.55, 0.1, cells(s * 15, h * 9, 6)[0]) * smooth(0.98, 0.9, s)


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -bump(s, 0.74, 0.03) * 2.0 * smooth(0.45, 0.55, h) + 1.5 * bump(h, 1.0, 0.08) * smooth(0.72, 0.6, s) * smooth(0.1, 0.25, s) - 1.4 * bump(s, 0.90, 0.025) * smooth(0.45, 0.55, h)


def jaw_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return 0.5 * np.cos(s * 2 * np.pi * 14) * smooth(0.5, 0.6, h) * smooth(0.12, 0.2, s) * smooth(0.8, 0.6, s) - 1.2 * bump(s, 0.10, 0.025)


# ------------------------------------------------------------------------------- colours

LIGHT = 0.60
TEAL, GREEN, MOSS, NIGHT, ICE = rgb(20, 146, 142), rgb(64, 208, 92), rgb(176, 212, 128), rgb(24, 62, 92), rgb(220, 238, 250)


def done(k, colour, relief=1.0):
    return finish(k, colour, relief, light=LIGHT)


def marble(p, seed=0):
    """The green stone of its back: large fields of teal and moss, broken by dark blue, bright green and pale chips."""
    p = p * (1, 1, 0.75)
    colour = mix(TEAL, rgb(44, 112, 118), smooth(0.35, 0.65, cloud(p, 34, 3 + seed)))
    colour = mix(colour, MOSS, smooth(0.47, 0.60, cloud(p, 26, 9 + seed)) * 0.85)
    colour = mix(colour, GREEN, smooth(0.56, 0.64, cloud(p, 13, 15 + seed)) * 0.9)
    colour = mix(colour, NIGHT, smooth(0.60, 0.70, cloud(p, 15, 21 + seed)) * 0.85)
    return mix(colour, ICE, smooth(0.64, 0.72, cloud(p, 10, 27 + seed)) * 0.8)


def case(k):
    art = picture(144)
    z = k.p[..., 2]
    along = (-245, -107, 1, 93)
    at = [np.interp(z, along, x) for x in ((9, 5, 2.5, 5), (14, 11, 9, 10), (20, 18, 18, 18), (25, 24.5, 24, 24), (31, 31, 31, 31))]
    marks = (0.41, 0.52, 0.77, 0.887, 1.0)
    across = np.zeros(z.shape)
    for i in range(4):
        f = (k.h - marks[i]) / (marks[i + 1] - marks[i])
        across = np.where((f >= 0) | (i == 0), at[i] + (at[i + 1] - at[i]) * np.clip(f, 0, 1), across)
    down = np.interp(-z, (-135, -93, -1, 107, 245, 255), (6.5, 8, 18, 32, 45.5, 46.5))
    old, soft = pick(art, (32, 48), across, down)[..., :3], pick(art, (32, 48), across, down, blur=18)[..., :3]
    colour = mix(mix(marble(k.p * (0, 1, 1) + np.abs(k.p) * (1, 0, 0)), old * 1.15, 0.35), soft * 1.25, 0.2)
    colour = mix(colour, rgb(178, 206, 150), bump(k.h, 0.63, 0.11) * smooth(80, 30, z) * smooth(-190, -120, z) * 0.35)      # the light band along each side
    chips = smooth(0.16, 0.05, cells(k.s * 30, k.h * 13, 5)[0])
    colour = mix(colour, ICE, chips * 0.35 * smooth(0.45, 0.6, k.h))
    colour = mix(colour, rgb(10, 34, 42), bump(k.h, 1.0, 0.03) * 0.75)
    under = mix(rgb(34, 92, 84), rgb(10, 34, 38), np.abs(np.cos(k.s * 2 * np.pi * 3.5)) ** 0.7)
    colour = mix(colour, under, smooth(0.43, 0.38, k.h))
    colour = mix(colour, rgb(8, 22, 28), smooth(0.95, 0.985, k.s) * 0.8)
    return lift(k, done(k, colour))


def hump(k):
    colour = marble(k.p * (0, 1, 1) + np.abs(k.p) * (1, 0, 0))
    edge = 0.10 * (noise(k.p, 14, 3) - 0.5)
    colour = mix(colour, ICE, bump(k.h + edge, 0.70, 0.13) * smooth(0.55, 0.8, k.s + edge) * smooth(1.0, 0.95, k.s) * 0.85)    # the pale lips of the original's humps
    colour = mix(colour, GREEN, bump(k.s, 0.90, 0.07) * smooth(0.75, 0.9, k.h) * 0.6)
    colour = mix(colour, ICE, smooth(0.16, 0.05, cells(k.s * 15, k.h * 9, 6)[0]) * 0.35)
    front = smooth(0.70, 0.86, k.s)                                 # it overhangs, so the light misses it; the original's is the brightest place
    colour = mix(colour, rgb(16, 58, 66), smooth(0.5, 0.25, k.h) * 0.7 * (1 - front))
    colour = mix(colour, mix(rgb(70, 214, 120), ICE, bump(k.h, 0.42, 0.16) * 0.8), front * smooth(0.66, 0.5, k.h) * (0.25 + 0.6 * cloud(k.p, 14, 31)))
    return np.clip(done(k, colour) * (1 + 1.3 * front * smooth(0.70, 0.45, k.h))[..., None], 0, 1)


def tail(k):
    colour = ramp(k.s, (0, rgb(10, 20, 24)), (0.5, rgb(8, 14, 18)), (1, rgb(5, 8, 11)))
    return done(k, colour + rgb(20, 44, 50) * (bump(k.h, 0.82, 0.3) * 0.55)[..., None], 1.2)


def collar(k):
    old = pick(picture(144), (32, 48), np.interp(k.h, (0.41, 0.55, 0.8, 1), (5, 13, 21, 31)), np.interp(k.p[..., 2], (138, 205), (7, 0.5)))[..., :3]
    colour = mix(marble(k.p, 5), old, 0.35)
    colour = mix(colour, rgb(20, 140, 136), bump(k.h, 1.0, 0.22) * 0.6)
    colour = mix(colour, ICE, bump(np.hypot((k.h - 0.72) / 0.14, (k.s - 0.70) / 0.12), 0, 1) * 0.7)
    colour = mix(colour, NIGHT, smooth(0.86, 0.91, k.s) * 0.9)
    colour = mix(colour, rgb(12, 40, 44), smooth(0.40, 0.33, k.h))
    return done(k, colour)


def head(k):
    violet = mix(rgb(72, 56, 206), rgb(50, 26, 138), cloud(k.p, 11, 11))
    violet = mix(violet, rgb(150, 110, 255), bump(k.h, 1.0, 0.10) * smooth(0.12, 0.3, k.s) * 0.8)
    colour = mix(rgb(82, 30, 26), violet, smooth(0.56, 0.62, k.h + 0.03 * (noise(k.p, 8, 2) - 0.5)))
    colour = mix(colour, rgb(36, 10, 24), bump(k.h, 0.59, 0.035) * 0.9)
    lip = smooth(0.72, 0.77, k.s) * smooth(0.40, 0.5, k.h)
    brass = mix(rgb(156, 86, 70), rgb(236, 176, 40), smooth(0.45, 0.62, cloud(k.p * (0.6, 1, 1), 8, 5)))
    brass = mix(brass, rgb(255, 222, 130), bump(k.s, 0.93, 0.04) * 0.8)
    colour = mix(colour, brass, lip)
    colour = mix(colour, rgb(70, 28, 22), bump(k.s, 0.74, 0.03) * smooth(0.45, 0.55, k.h) * 0.9)
    return done(k, mix(colour, rgb(30, 14, 24), smooth(0.40, 0.32, k.h)))


def eye(k):
    near, second = cells(k.s * 13, k.h * 11, 4)
    colour = mix(rgb(66, 22, 22), rgb(196, 108, 54), smooth(0.05, 0.5, second - near) * 0.85)
    colour = mix(colour, rgb(255, 226, 150), bump(np.hypot((k.s - 0.42) * 1.2, k.h - 0.82), 0, 0.24))
    return done(k, mix(colour, rgb(30, 8, 20), smooth(0.45, 0.2, k.h) * 0.7))


def leg(k):
    colour = mix(rgb(16, 92, 226), rgb(4, 32, 110), smooth(0.5, 0.12, k.h))
    colour = mix(colour, rgb(150, 214, 255), bump(k.h, 0.80, 0.22) * (bump(k.s, 0.22, 0.14) + 0.6 * bump(k.s, 0.49, 0.08) + 0.9 * bump(k.s, 0.76, 0.08)) * 0.85)
    for at in (0.115, 0.415, 0.82, 0.88):
        colour = mix(colour, rgb(4, 18, 66), bump(k.s, at, 0.022) * 0.85)
    hairs = smooth(0.62, 0.85, noise(np.stack([k.s * 130, k.h * 7, 0 * k.s], -1), 1.0, 9)) * smooth(0.45, 0.5, k.s)
    return done(k, mix(colour, rgb(4, 20, 70), hairs * 0.45))


def horn(k):
    colour = mix(rgb(226, 206, 178), rgb(178, 150, 138), cloud(k.p * (1, 1, 0.5), 14, 4))
    colour = mix(colour, rgb(255, 246, 232), bump(k.h, 0.88, 0.14) * 0.7)
    return mix(colour, rgb(84, 48, 66), smooth(0.68, 0.36, k.h) * 0.9)


def jaw(k):
    colour = mix(horn(k), rgb(92, 24, 58), smooth(0.14, 0.0, k.s) * 0.7)
    return done(k, mix(colour, rgb(60, 26, 40), smooth(0.88, 1.0, k.s) * 0.85))


def tooth(k):
    return done(k, mix(horn(k), rgb(66, 22, 46), smooth(0.45, 1.0, k.s) * 0.9))


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 11)) ** 0.6
    colour = ramp(k.s, (0, rgb(150, 56, 50)), (0.4, rgb(186, 80, 30)), (1, rgb(236, 196, 20)))
    return done(k, colour * ((0.55 + 0.45 * joint) * (0.6 + 0.4 * k.h))[..., None], 0.6)
