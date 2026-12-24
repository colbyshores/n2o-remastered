"""The caterpillar: 1B the head, 1C a segment, which the game draws four times, 6D the tail. Shot apart, each rolls away on its
own and shows its red inside. One picture for the three."""
import numpy as np

import ink
from bugs.family import Kin
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Blob, Loft

ATLAS = Atlas({"segment": (0, 0, 256, 232), "tail": (256, 0, 256, 232), "head": (0, 232, 232, 280), "eye": (232, 232, 140, 150),
               "flesh": (232, 382, 140, 130), "foot": (372, 232, 80, 140), "jaw": (372, 372, 80, 140), "feeler": (452, 232, 48, 280)})
BELLY = (0.42, 0.24)
SEGMENT = [(102, 0, 80, 62, 60), (98, 0, 92, 69, 67), (86, 0, 112, 80, 79), (64, 0, 128, 91, 91), (30, 0, 130, 90, 90), (0, 0, 131, 91, 91), (-34, 0, 130, 90, 90), (-68, 0, 128, 91, 91), (-88, 0, 110, 79, 78), (-97, 0, 92, 69, 67), (-101, 0, 80, 62, 60)]
TAIL = [(102, 4, 80, 62, 60), (98, 4, 92, 69, 67), (86, 4, 112, 80, 79), (64, 3, 128, 92, 90), (30, 3, 130, 91, 90), (0, 3, 131, 92, 90), (-44, 3, 131, 90, 84), (-72, 9, 117, 78, 71), (-100, 17, 99, 62, 53), (-126, 28, 80, 48, 41), (-145, 38, 62, 36, 32),
        (-156, 46, 38, 20, 19), (-160, 49, 0, 0, 0)]
HEAD = [(-101, -4, 80, 58, 58), (-96, -4, 92, 65, 65), (-60, -5, 119, 89, 80), (-1, -7, 131, 107, 84), (45, -12, 129, 103, 86), (92, -24, 112, 86, 74), (122, -42, 82, 60, 56), (145, -60, 54, 35, 38), (163, -70, 32, 15, 19), (172, -73, 15, 6, 9), (175, -74, 0, 0, 0)]


def body_detail(rows):
    top, bottom = rows[0][0], rows[-1][0]

    def detail(s, t):
        h, folds = 2 * np.minimum(t, 1 - t), 0.0
        for at in (0.17, 0.30, 0.70 if len(rows) == 11 else 0.60, 0.83 if len(rows) == 11 else 0.74):              # soft folds of the skin
            folds = folds - 3.0 * bump(s + 0.012 * np.sin(h * 17), at, 0.028)
        side = -2.6 * bump(h, 0.50, 0.035) * bump(s, 0.5, 0.42)
        return folds + side + 1.2 * (cells(s * 22, h * 15, 5)[0] - 0.5) - 0.8
    return detail


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -2.4 * bump(h, 1.0, 0.03) * smooth(0.08, 0.2, s) * smooth(0.62, 0.55, s) - 2.0 * bump(s - 0.10 * (1 - h), 0.83, 0.02) * smooth(0.45, 0.6, h) + 1.0 * (cells(s * 26, h * 18, 7)[0] - 0.8)


def loft(name, rows, **more):
    return Loft(name, [(0, y, z, w, up, low, 0.90, 0.92) for z, y, w, up, low in rows], straight=(0, 0, -1 if rows[0][0] > rows[-1][0] else 1), sides=(8, 56), belly=BELLY, **more)


def inside(name, y, z, way):
    """The red flesh that shows where the caterpillar is cut."""
    rows = [(0, y, z - way * 8, 58, 44, 43), (0, y, z - way * 1, 79, 61, 59), (0, y, z + way * 2.5, 66, 51, 49), (0, y, z + way * 4.5, 32, 25, 24), (0, y, z + way * 5, 0, 0, 0)]
    return Loft(name, rows, straight=(0, 0, way), skin="flesh", flat=(True, False), sides=(8, 32), share=0.6)


def make():
    family = {}
    paint = {"segment": segment, "tail": tail, "head": head, "eye": eye, "flesh": flesh, "foot": foot, "jaw": jaw, "feeler": feeler}
    body = [loft("segment", SEGMENT, flat=(True, True), detail=body_detail(SEGMENT), share=1.2), inside("flesh.0", 0, 101, 1), inside("flesh.1", 0, -100, -1)]
    end = [loft("tail", TAIL, flat=(True, False), detail=body_detail(TAIL), share=1.2), inside("flesh.0", 4, 101, 1)]
    front = [loft("head", HEAD, flat=(True, False), detail=head_detail, share=1.2), inside("flesh.0", -4, -100, -1)]
    for i, x in enumerate((1, -1)):
        body.append(Loft(f"foot.{i}", [(x * 62, -52, 0, 30, 28, 24), (x * 88, -64, 0, 27, 24, 22), (x * 112, -77, 0, 20, 17, 17), (x * 128, -85, 0, 16, 13, 13), (x * 143, -92, 0, 12, 10, 9), (x * 164, -103, 0, 0, 0, 0)],
                         skin="foot", flat=(True, False), sides=(4, 24), share=1.2, detail=lambda s, t: -2.0 * (bump(s, 0.40, 0.03) + bump(s, 0.66, 0.03))))
        front += [
            Blob(f"eye.{i}", (x * 74, 37, 26), (x * 5, -13, 76), (x * 29, 47, 10), (x * 50, -31, -8), skin="eye", sides=(6, 40), share=3.5),
            Loft(f"jaw.{i}", [(x * 24, -84, 142, 12, 9, 9), (x * 26, -92, 157, 11, 8, 8), (x * 19, -98, 169, 7.5, 5.5, 5.5), (x * 8, -101, 175, 2.6, 2.4, 2.4), (x * 4, -101, 176, 0, 0, 0)], skin="jaw", up=(0, 0.6, 0.8), flat=(True, False),
                 least=600, sides=(4, 14), share=1.2),
            Loft(f"feeler.{i}", [(x * 42, 58, 92, 7, 7, 7), (x * 56, 74, 98, 6, 6, 6), (x * 102, 118, 112, 5, 5, 5), (x * 140, 137, 125, 4.8, 4.8, 4.8), (x * 180, 150, 141, 4.6, 4.6, 4.6), (x * 200, 143, 150, 4.6, 4.6, 4.6), (x * 217, 131, 160, 3, 3, 3)],
                 skin="feeler", up=(0, 0.6, 0.8), flat=(True, True), sides=(3, 10), share=2.5, detail=lambda s, t: 1.6 * np.abs(np.cos(s * np.pi * 12)) ** 0.6 - 1.2)]

    def light(n):                                           # they roll when they are loose: only gently brighter above
        return 1.02 + 0.62 * np.maximum(n @ (0.0, 0.92, 0.38), 0) - 0.22 * np.maximum(-n[:, 1], 0)
    return [Kin(n, f"caterpillar, {what}", parts, ATLAS, paint, handles=0, family=family, light=light) for n, what, parts in ((0x1C, "segment", body), (0x1B, "head", front), (0x6D, "tail", end))]


# ------------------------------------------------------------------------------- colours, those of pictures 51 to 53

BLACK, FOREST, LEAF, PALE, MILK, ORANGE = rgb(6, 14, 6), rgb(10, 62, 6), rgb(108, 168, 88), rgb(160, 210, 136), rgb(224, 242, 214), rgb(226, 104, 40)
SLATE, STONE, TEAL = rgb(34, 50, 38), rgb(150, 162, 140), rgb(104, 164, 146)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=0.80)


def skin(k, z, top):
    """The body by its place along the caterpillar: pale green, dark rings, a black saddle with orange spots, a grey belly."""
    wave = 5 * np.sin(k.h * 21) + 9 * (cloud(k.p, 22, 4) - 0.5)
    colour = mix(LEAF, PALE, smooth(0.3, 0.7, cloud(k.p, 26, 3)))
    grains = cells(k.s * 40, k.h * 26, 6)[0]
    milky = bump(z, 57, 20) + bump(z, -62 if top > 0 else -74, 34 if top > 0 else 52)
    colour = mix(colour, MILK, milky * smooth(0.55, 0.75, k.h) * smooth(0.75, 0.25, grains) * 0.9)
    for at, wide in ((84, 7), (71, 4), (-84, 7)):
        colour = mix(colour, FOREST, bump(z + wave * 0.6, at, wide * 1.8) * 0.95 * (1 if at > 0 or top > 0 else 0))
    saddle = smooth(45, 37, z + wave) * smooth(-41, -33, z + wave)
    colour = mix(colour, FOREST, smooth(54, 44, z + wave) * smooth(-50, -40, z + wave))
    colour = mix(colour, BLACK, saddle)
    angle = (k.h - 0.5) * 2 * 5.0 + 1                                             # spots: one on top, two down each side
    f = np.abs((angle + 0.0) % 2 - 1)
    d = np.hypot((z - 2) / 27, (1 - f) / 0.46)
    inside_ = smooth(1.05, 0.88, d) * smooth(0.46, 0.52, k.h)
    colour = mix(colour, mix(ORANGE, rgb(255, 176, 84), smooth(0.7, 0.1, d)), inside_)
    under = smooth(0.50, 0.44, k.h + 0.02 * np.sin(z * 0.12))
    blot = smooth(0.50, 0.62, cloud(k.p, 34, 12))
    belly = mix(mix(STONE, rgb(108, 128, 98), cloud(k.p, 12, 8)), SLATE, blot * 0.9)
    colour = mix(colour, belly, under)
    colour = mix(colour, BLACK, bump(k.h, 0.50, 0.035) * 0.45 * smooth(96, 80, np.abs(z)))
    hairs = smooth(0.72, 0.9, noise(np.stack([k.s * 46, k.h * 120, 0 * k.s], -1), 1.0, 9))
    return mix(colour, colour * 0.55, hairs * 0.5)


def segment(k):
    return finish(k, skin(k, k.p[..., 2], 1))


def tail(k):
    z = k.p[..., 2]
    colour = skin(k, z, -1)
    colour = mix(colour, FOREST, bump(z + 6 * np.sin(k.h * 13), -122, 14) * smooth(0.45, 0.55, k.h) * 0.75)
    return finish(k, mix(colour, mix(FOREST, BLACK, 0.4), smooth(-140, -156, z) * 0.85))


def head(k):
    x, y, z = np.abs(k.p[..., 0]), k.p[..., 1], k.p[..., 2]
    colour = mix(rgb(108, 172, 104), TEAL, smooth(0.35, 0.75, cloud(k.p, 24, 3)) * 0.6)
    colour = mix(colour, MILK, bump(np.hypot(x / 40, (z - 132) / 46), 0, 1.0) * smooth(0.55, 0.7, k.h))                                    # the white of the nose
    line = smooth(17, 9, x) * smooth(0.6, 0.8, k.h) * smooth(118, 90, z)
    round_eye = smooth(0.52, 0.62, k.h) * smooth(112, 92, z + 0.25 * x) * smooth(-88, -66, z)
    colour = mix(colour, mix(rgb(48, 56, 16), rgb(24, 40, 10), cloud(k.p, 14, 5)), round_eye * (1 - line) * 0.95)                       # dark round the eyes
    colour = mix(colour, FOREST, bump(x, 21, 7) * smooth(0.6, 0.8, k.h) * smooth(100, 80, z) * 0.7)
    d = np.hypot((z - 24) / 80, (np.abs(np.arctan2(y + 12, x) - 0.72)) / 0.60)                                                             # the eyes, for the far levels
    colour = mix(colour, ramp(d, (0.1, rgb(226, 84, 50)), (0.45, rgb(196, 44, 18)), (0.86, rgb(150, 20, 2)), (1.0, rgb(44, 16, 4))), smooth(1.06, 0.96, d) * smooth(0.5, 0.55, k.h))
    colour = mix(colour, FOREST, bump(k.s - 0.10 * (1 - k.h), 0.83, 0.028) * smooth(0.45, 0.6, k.h) * 0.5)
    under = smooth(0.52, 0.45, k.h)
    blot = smooth(0.50, 0.60, cloud(k.p, 40, 14))
    belly = mix(mix(STONE, TEAL, bump(cloud(k.p, 40, 14), 0.52, 0.06) * 0.8), SLATE, blot)
    colour = mix(colour, belly, under)
    colour = mix(colour, rgb(26, 40, 14), smooth(-84, -96, z) * 0.7)
    return finish(k, colour)


def eye(k):
    near, second = cells(k.s * 26, k.h * 20, 3)
    d = np.hypot((k.s - 0.56) * 1.25, (k.h - 0.70) * 1.0)
    colour = ramp(d, (0, rgb(255, 176, 150)), (0.07, rgb(244, 112, 76)), (0.22, rgb(206, 62, 32)), (0.36, rgb(182, 28, 4)), (0.60, rgb(122, 14, 0)))
    colour = colour * (0.78 + 0.28 * smooth(0.04, 0.4, second - near))[..., None]
    return finish(k, mix(colour, rgb(255, 236, 224), bump(np.hypot((k.s - 0.42) * 1.2, k.h - 0.86), 0, 0.09) * 0.85), 0.5)


def flesh(k):
    """Red, with a pale marrow and an ochre edge, as the original's cut ends."""
    r = 1 - k.s
    rag = cloud(k.p * (1, 1, 0.2), 20, 5) - 0.50
    colour = ramp(r + 0.62 * rag, (0.0, rgb(255, 222, 184)), (0.16, rgb(250, 190, 140)), (0.24, rgb(238, 40, 6)), (0.52, rgb(226, 14, 0)), (0.62, rgb(150, 70, 0)), (0.72, rgb(116, 84, 0)), (0.80, FOREST), (1, FOREST))
    knots = cells(k.p[..., 0] / 11, k.p[..., 1] / 11, 9)
    colour = mix(colour, rgb(120, 4, 0), smooth(0.14, 0.02, knots[1] - knots[0]) * smooth(0.18, 0.28, r) * 0.25)
    return finish(k, colour)


def foot(k):
    colour = ramp(k.s, (0, LEAF), (0.38, rgb(116, 160, 84)), (0.42, FOREST), (0.48, rgb(96, 136, 64)), (0.66, FOREST), (0.72, rgb(70, 96, 40)), (1, BLACK))
    colour = mix(colour, MILK, bump(k.h, 0.84, 0.15) * (bump(k.s, 0.24, 0.14) + 0.7 * bump(k.s, 0.55, 0.08)) * 0.6)
    return finish(k, mix(colour, colour * 0.4, smooth(0.5, 0.2, k.h)))


def jaw(k):
    colour = ramp(k.s, (0, rgb(70, 90, 40)), (0.4, rgb(110, 84, 40)), (0.75, rgb(60, 34, 18)), (1, rgb(14, 8, 6)))
    return finish(k, mix(colour, MILK, bump(k.h, 0.82, 0.14) * bump(k.s, 0.4, 0.25) * 0.6))


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 12)) ** 0.6
    return finish(k, mix(rgb(54, 60, 54), rgb(156, 160, 154), joint) * (0.6 + 0.4 * k.h)[..., None], 0.6)
