"""The yellow beetle, model 04, and 1D, the same after a hit. The red beetle's build; black and yellow wing cases that turn
amber towards the tail, a snout between two large pink eyes, pale jaws."""
import numpy as np

import source
from bugs import beetle
from bugs.beetle_kin import Bend, Variant, dead, facing, lift
from ink import bump, cells, cloud, finish, mix, noise, pick, picture, ramp, rgb, smooth
from kit import Atlas, Loft

ATLAS = Atlas({"case": (0, 0, 232, 360), "leg": (232, 0, 104, 360), "feeler": (336, 0, 32, 360), "eye": (368, 0, 144, 128),
               "tail": (368, 128, 144, 96), "jaw": (368, 224, 72, 136), "collar": (0, 360, 232, 152), "head": (232, 360, 200, 152)})
BEND = Bend([(-300, 18, 126, -270), (-249, 20, 90, -217), (-111, 11.6, 19, -115), (-3, 0, -1, -2), (89, -3, 11, 87), (111, -3, 25, 109), (201, -10, 64, 183),
             (231, -17, 88, 209), (265, -28, 109, 238)])


def make():
    red = {p.name: p for p in beetle.make().parts}
    parts = [red["case"], red["tail"], red["collar"],
             Loft("head", [(0, -34, 188, 45, 29, 25), (0, -34, 205, 46, 33, 26), (0, -37, 224, 40, 27, 28), (0, -44, 240, 29, 21, 27), (0, -55, 254, 18, 17, 21),
                           (0, -67, 262, 10, 11, 12), (0, -73, 267, 4, 4, 5)],
                  straight=(0, 0, 1), flat=(True, True), sides=(6, 40), detail=head_detail, share=1.3),
             *(red[f"leg.{i}"] for i in range(6))]
    for i, x in enumerate((1, -1)):
        parts += [
            facing(f"eye.{i}", (x * 27, -28, 221), (x * 0.62, 0.62, 0.48), (x * -0.2, -0.5, 0.85), (25, 14, 19), skin="eye", sides=(5, 24), share=2.5),
            Loft(f"jaw.{i}", [(x * 19, -55, 238, 7, 8, 8), (x * 19, -63, 251, 7, 7, 7), (x * 14, -72, 262, 5.5, 5, 5), (x * 7, -79, 269, 3.5, 3, 3), (x * 1.5, -82, 271, 1.2, 1, 1)],
                 skin="jaw", flat=(True, True), sides=(3, 14), share=6),
            Loft(f"feeler.{i}", [(x * 26, -42, 230, 4.5, 4.5, 4.5), (x * 44, -20, 238, 4.2, 4.2, 4.2), (x * 72, 2, 240, 4.6, 4.6, 4.6), (x * 118, 15, 226, 4, 4, 4),
                                 (x * 160, 27, 212, 3.6, 3.6, 3.6), (x * 184, 35, 204, 2.6, 2.6, 2.6)], skin="feeler", least=600, flat=(True, True),
                 sides=(3, 10), share=3, detail=red["feeler.0"].detail),
        ]
    alive = Variant(4, "yellow beetle", parts, ATLAS, {"case": case, "tail": tail, "collar": collar, "head": head, "leg": leg, "jaw": jaw, "eye": eye,
                                                       "feeler": feeler}, handles=6, flags=source.LIT | source.FADE)
    return [alive, dead(0x1D, "yellow beetle, dead", alive, BEND)]


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return 2.4 * bump(h, 1.0, 0.13) * smooth(0.25, 0.4, s) - 1.8 * bump(h, 0.83, 0.05) * smooth(0.25, 0.4, s) * smooth(0.95, 0.85, s)


# ------------------------------------------------------------------------------- colours

LIGHT = 0.70
BLACK, YELLOW, CREAM, AMBER, BROWN = rgb(14, 12, 8), rgb(238, 190, 26), rgb(255, 244, 150), rgb(214, 136, 34), rgb(96, 52, 34)


def done(k, colour, relief=1.0):
    return finish(k, colour, relief, light=LIGHT)


def case(k):
    art = picture(256)
    z = k.p[..., 2]
    # The original's picture shows the whole back from above. Its right half is the clearer one; both sides get it.
    along = (-249, -111, -3, 89)
    at = [np.interp(z, along, x) for x in ((17, 3, 0, 4), (18.5, 10, 9, 10.5), (21, 16, 17, 17), (23, 23, 23.5, 24.5), (31.5, 31.5, 31.5, 31.5))]
    marks = (0.41, 0.52, 0.77, 0.887, 1.0)
    across = np.zeros(z.shape)
    for i in range(4):
        f = (k.h - marks[i]) / (marks[i + 1] - marks[i])
        across = np.where((f >= 0) | (i == 0), at[i] + (at[i + 1] - at[i]) * np.clip(f, 0, 1), across)
    down = np.interp(-z, (-118, -89, 3, 111, 249, 256), (8.6, 11.5, 21, 31, 37.5, 38))
    right = pick(art, (64, 40), 63 - across, down)[..., :3]
    left = pick(art, (64, 40), across, down, blur=14)[..., :3]
    dark = smooth(0.40, 0.20, pick(art, (64, 40), 63 - across, down, blur=5)[..., :3].mean(-1))
    rear = smooth(-30, -130, z)
    ground = mix(mix(YELLOW, rgb(214, 140, 28), cloud(k.p, 26, 3) * 0.5), mix(AMBER, rgb(156, 84, 24), cloud(k.p * (1, 1, 0.4), 14, 5)), rear)
    ground = mix(ground, CREAM, bump(np.hypot((k.h - 0.74) / 0.15, (z - 58) / 44), 0, 1) * 0.9)         # the pale shoulders
    colour = mix(ground, right, 0.45 - 0.2 * rear)
    colour = mix(colour, left, 0.12)
    dark = dark * (1 - 0.85 * bump(np.hypot((k.h - 0.74) / 0.12, (z - 62) / 34), 0, 1)) * (1 - 0.35 * rear)
    colour = mix(colour, mix(BLACK, BROWN, 0.55 * rear + 0.1), dark)
    colour = mix(colour, rgb(94, 48, 34), bump(k.h, 1.0, 0.03) * 0.8)                                  # the brown seam
    belly = smooth(0.43, 0.38, k.h)
    under = mix(rgb(118, 70, 20), rgb(40, 22, 12), np.abs(np.cos(k.s * 2 * np.pi * 3.5)) ** 0.7)
    under = mix(under, BLACK, bump(k.h, 0, 0.09) * 0.7)
    colour = mix(colour, under, belly)
    colour = mix(colour, rgb(26, 14, 8), smooth(0.95, 0.985, k.s) * 0.8)
    return lift(k, done(k, colour))


def tail(k):
    colour = ramp(k.s, (0, rgb(22, 14, 9)), (0.5, rgb(14, 9, 7)), (1, rgb(8, 6, 5)))
    return done(k, colour + rgb(36, 26, 14) * (bump(k.h, 0.82, 0.3) * 0.55)[..., None], 1.2)


def collar(k):
    gold = mix(rgb(244, 190, 40), rgb(188, 100, 20), cloud(k.p * (1, 1, 0.3), 13, 3) * 0.75)
    side = bump(np.hypot((k.h - 0.72) / 0.13, (k.s - 0.33) / 0.26), 0, 1)
    colour = mix(gold, CREAM, smooth(0.1, 0.6, side))
    edge = 0.045 * (noise(k.p, 9, 4) - 0.5)
    front = smooth(0.545, 0.515, k.s + edge)                                                    # two black fields, a brown line between them
    black = smooth(0.80, 0.83, k.h + edge) * front * (1 - 0.0 * k.s)
    colour = mix(colour, BROWN, smooth(0.765, 0.79, k.h + edge) * smooth(0.57, 0.54, k.s + edge) * 0.8)
    colour = mix(colour, BLACK, black)
    colour = mix(colour, rgb(150, 84, 40), bump(k.h, 1.0, 0.035) * front * 0.9)
    colour = mix(colour, BROWN, bump(np.hypot((k.h - 0.53) / 0.06, (k.s - 0.42) / 0.17), 0, 1) * 0.9)
    colour = mix(colour, rgb(255, 214, 90), bump(k.s, 0.70, 0.10) * smooth(0.42, 0.55, k.h) * 0.7)
    colour = mix(colour, rgb(20, 12, 8), smooth(0.86, 0.91, k.s) * 0.95)                              # the dark gap before the head
    colour = mix(colour, rgb(58, 34, 14), smooth(0.40, 0.33, k.h))
    return done(k, colour)


def head(k):
    colour = mix(rgb(150, 50, 78), rgb(92, 30, 44), cloud(k.p, 9, 11))
    ridge = bump(k.h, 1.0, 0.17) * smooth(0.22, 0.4, k.s)
    colour = mix(colour, rgb(66, 18, 34), bump(k.h, 0.82, 0.07) * 0.85)
    colour = mix(colour, mix(rgb(236, 168, 116), rgb(255, 232, 190), bump(k.h, 1.0, 0.07)), np.clip(ridge * 1.7, 0, 1))
    colour = mix(colour, rgb(104, 168, 118), bump(k.h, 0.88, 0.04) * bump(k.s, 0.42, 0.16) * 0.55)     # the greenish edge of the original's ridge
    colour = mix(colour, rgb(206, 118, 84), smooth(0.62, 0.8, k.s) * smooth(0.45, 0.6, k.h) * (1 - ridge) * 0.7)
    colour = mix(colour, rgb(40, 14, 16), smooth(0.9, 0.97, k.s))
    colour = mix(colour, rgb(54, 20, 26), smooth(0.46, 0.34, k.h))
    return done(k, colour)


def eye(k):
    near, second = cells(k.s * 15, k.h * 12, 4)
    colour = mix(rgb(112, 26, 60), rgb(188, 70, 122), smooth(0.05, 0.45, second - near) * 0.9)
    colour = mix(colour, rgb(110, 30, 62), smooth(0.45, 0.95, np.abs(k.s - 0.5) * 2) * 0.6)
    colour = mix(colour, rgb(255, 150, 214), bump(np.hypot((k.s - 0.40) * 1.2, k.h - 0.80), 0, 0.30) * 0.85)
    colour = mix(colour, rgb(255, 240, 246), bump(np.hypot((k.s - 0.36) * 1.3, k.h - 0.86), 0, 0.12))
    return done(k, mix(colour, rgb(40, 12, 22), smooth(0.45, 0.2, k.h)))


def leg(k):
    colour = mix(rgb(214, 180, 24), rgb(96, 72, 10), smooth(0.5, 0.12, k.h))
    colour = mix(colour, rgb(250, 246, 176), bump(k.h, 0.80, 0.22) * (bump(k.s, 0.22, 0.14) + 0.7 * bump(k.s, 0.49, 0.08) + 0.8 * bump(k.s, 0.74, 0.08)) * 0.85)
    for at in (0.115, 0.415, 0.82, 0.88):
        colour = mix(colour, rgb(70, 46, 10), bump(k.s, at, 0.022) * 0.85)
    hairs = smooth(0.62, 0.85, noise(np.stack([k.s * 130, k.h * 7, 0 * k.s], -1), 1.0, 9)) * smooth(0.45, 0.5, k.s)
    return done(k, mix(colour, rgb(66, 44, 8), hairs * 0.45))


def jaw(k):
    colour = ramp(k.s, (0, rgb(186, 96, 70)), (0.3, rgb(250, 214, 168)), (0.7, rgb(255, 240, 214)), (0.88, rgb(178, 90, 60)), (1, rgb(50, 18, 16)))
    return done(k, mix(colour, colour * 0.4, smooth(0.45, 0.12, k.h)))


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 11)) ** 0.6
    colour = ramp(k.s, (0, rgb(150, 128, 50)), (0.4, rgb(180, 168, 40)), (1, rgb(255, 250, 20)))
    return done(k, colour * ((0.55 + 0.45 * joint) * (0.6 + 0.4 * k.h))[..., None], 0.6)
