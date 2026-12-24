"""The woodlouse, models 69, 6A and 6B: it walks, folds up and rolls away as a ball. One shell in three poses: every plate
has the same place along it and in the picture in each, and the face, the feelers and the legs are the same parts moved."""
import numpy as np
from scipy.interpolate import PchipInterpolator

import ink
from bugs.family import Kin
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Blob, Loft, Part, unit

ATLAS = Atlas({"shell": (0, 0, 248, 512), "face": (248, 0, 160, 232), "muzzle": (248, 232, 104, 120), "eye": (352, 232, 56, 80),
               "leg": (408, 0, 56, 256), "feeler": (464, 0, 48, 256)})

# The shell from the head's end (0) to the tail (1): where its plates lie is the same in every pose.
PLACE = (0, 0.02, 0.05, 0.13, 0.27, 0.40, 0.49, 0.62, 0.74, 0.86, 0.94, 0.985, 1)
EDGES = (0.275, 0.41, 0.54, 0.65, 0.735, 0.79, 0.84, 0.885, 0.925)      # where a plate ends over the next, from picture 196


def _round():
    """Curled up: sections stand round the middle of a ball."""
    turn = np.radians((-68, -64, -55, -22, 17, 52, 75, 120, 172, 212, 238, 252, 257))
    top, low = (62, 96, 119, 126, 124, 123, 122, 123, 119, 109, 96, 78, 62), (62, 27, 10, 6, 6, 6, 6, 6, 6, 9, 14, 33, 62)
    crest = [(r * np.sin(a), 2 + r * np.cos(a)) for r, a in zip(top, turn)]
    base = [(-14 + r * np.sin(a), 0 + r * np.cos(a)) for r, a in zip(low, turn)]
    base[0], base[-1] = crest[0], crest[-1]
    return crest, base


# pose: (crest (y, z) at each place, middle of the widest line, half width there)
POSES = {
    0x69: ([(-2, 139), (18, 140), (30, 138), (52, 110), (77, 60), (94, 0), (101, -60), (94, -130), (80, -200), (42, -270), (8, -306), (-18, -326), (-28, -331)],
           [(-2, 139), (-24, 134), (-36, 128), (-41, 108), (-42, 60), (-43, 0), (-45, -60), (-43, -130), (-38, -200), (-38, -268), (-35, -304), (-31, -325), (-28, -331)],
           (0, 46, 72, 110, 140, 154, 161, 155, 141, 94, 50, 19, 0)),
    0x6A: ([(-8, 142), (14, 148), (30, 149), (82, 110), (150, 58), (170, -8), (171, -66), (157, -116), (131, -160), (52, -230), (2, -270), (-36, -294), (-47, -301)],
           [(-8, 142), (-40, 132), (-50, 124), (-39, 90), (8, 34), (16, -14), (12, -58), (-6, -100), (-30, -140), (-60, -222), (-62, -262), (-54, -292), (-47, -301)],
           (0, 46, 72, 108, 140, 154, 161, 155, 141, 94, 52, 19, 0)),
    0x6B: (*_round(), (0, 48, 84, 103, 107, 107, 107, 107, 105, 93, 70, 32, 0)),
}


class Shell(Part):
    """crest(s) is the line over the back, base(s) the middle of the widest line; the belly is nearly flat."""
    length = 560.0

    def __init__(self, name, pose, **more):
        super().__init__(name, **more)
        crest, base, wide = (np.array(x, float) for x in pose)
        self.crest, self.base, self.wide = (PchipInterpolator(PLACE, x, axis=0) for x in (crest, base, wide))

    def form(self, s, t):
        s, a = np.clip(s, 0, 1), 2 * np.pi * t
        crest, base = self.crest(s), self.base(s)
        up, cs = crest - base, -np.cos(a)
        size = np.linalg.norm(up, axis=-1, keepdims=True)
        low = up / np.maximum(size, 1e-6) * np.minimum(size * 0.12, 9)
        yz = base + np.where(cs[..., None] > 0, up, low) * cs[..., None]
        return np.concatenate([(self.wide(s) * np.sin(a))[..., None], yz], -1)


def moved(part, turn, at, to):
    """The part turned about the x axis (nose down is positive) and carried from (y, z) `at` to `to`."""
    c, s = np.cos(np.radians(turn)), np.sin(np.radians(turn))
    rot = np.array(((1, 0, 0), (0, c, -s), (0, s, c)))
    form, start, end = part.form, np.array((0.0, *at)), np.array((0.0, *to))
    part.form = lambda a, b: (form(a, b) - start) @ rot.T + end
    return part


def sideways(part):
    """The game turns the ball a quarter further than the walking louse: its head is towards x."""
    form = part.form
    part.form = lambda a, b: form(a, b)[..., [2, 1, 0]] * (1.0, 1.0, -1.0)
    return part


def shell_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    out = 0.0
    for e in EDGES:
        out = out + 6.0 * np.where(s < e, smooth(e - 0.055, e - 0.004, s), smooth(e + 0.007, e, s))
    out = out * smooth(0.36, 0.5, h) + 2.6 * bump(h, 0.49, 0.03) * smooth(0.04, 0.1, s)
    knobs = cells(s * 60, h * 34, 4)[0]
    return out + 1.1 * smooth(0.35, 0.1, knobs) * smooth(0.5, 0.6, h)


def face_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    brow = bump(h - (0.93 - 0.62 * (s - 0.40)), 0, 0.07) * bump(s, 0.48, 0.22)
    return 2.6 * brow - 1.8 * bump(h, 1.0, 0.03) * smooth(0.2, 0.3, s) * smooth(0.62, 0.55, s)


# (z, y of the hip, half of the distance to the hip, y and half distance of the foot): walking, and folding
FEET = {0x69: [(110, -34, 88, -80, 120), (70, -34, 106, -80, 140), (30, -34, 122, -80, 152), (-10, -34, 134, -80, 164), (-90, -34, 134, -80, 169), (-160, -34, 122, -80, 159), (-230, -34, 94, -80, 130), (-270, -34, 62, -80, 90)],
        0x6A: [(100, -26, 84, -78, 120), (50, -4, 104, -42, 140), (20, 4, 120, -38, 152), (-10, 4, 134, -40, 164), (-90, -6, 134, -50, 169), (-130, -24, 122, -70, 159), (-190, -40, 94, -80, 130), (-230, -52, 62, -80, 88)]}
FACE = {0x69: (0, (-10, 141)), 0x6A: (11, (-25, 143)), 0x6B: (110, (-82, 29))}
FEELERS = {0x69: [(24, -20, 170), (50, -5, 180), (96, 10, 181), (106, 9, 177), (150, -9, 150), (196, -30, 121)],
           0x6A: [(22, -46, 170), (50, -28, 183), (96, -5, 184), (106, -5, 182), (150, -30, 161), (195, -59, 139)],
           0x6B: [(20, -104, -2), (48, -106, -4), (58, -103, -5), (114, -56, -9), (121, -44, -7), (137, 46, 5)]}


def make():
    family, all_ = {}, []
    paint = {"shell": shell, "face": face, "muzzle": muzzle, "eye": eye, "leg": leg, "feeler": feeler}
    for number, name in ((0x69, "woodlouse"), (0x6A, "woodlouse, folding"), (0x6B, "woodlouse, a ball")):
        turn, to = FACE[number]
        parts = [Shell("shell", POSES[number], detail=shell_detail, sides=(8, 64), belly=(13 / 32, 0.12)),
                 Loft("face", [(0, -14, 112, 50, 28, 22), (0, -13, 126, 63, 38, 27), (0, -13, 140, 68, 41, 29), (0, -15, 153, 62, 36, 26), (0, -20, 166, 44, 25, 20), (0, -26, 176, 22, 12, 12), (0, -28, 180, 0, 0, 0)],
                      straight=(0, 0, 1), flat=(True, False), sides=(6, 40), detail=face_detail, belly=(13 / 32, 0.2)),
                 Loft("muzzle", [(0, -21, 158, 24, 10, 12), (0, -25, 170, 25, 11, 12), (0, -29, 179, 20, 8, 9), (0, -32, 184, 11, 4, 5), (0, -33, 186, 0, 0, 0)],
                      straight=(0, -0.2, 0.98), flat=(True, False), sides=(5, 24), share=1.2)]
        for i, x in enumerate((1, -1)):
            parts.append(Blob(f"eye.{i}", (x * 32, 1, 157), (x * 16, 6, -8), (x * -2.5, 6.5, 4), (x * 3, -4, 8), skin="eye", least=600, sides=(4, 20), share=1.6))
        for p in parts[1:]:
            moved(p, turn, FACE[0x69][1], to)
        for i, x in enumerate((1, -1)):
            size = (4, 3.4, 4, 3.6, 3.4, 2)
            parts.append(Loft(f"feeler.{i}", [(x * a, b, c, r, r, r) for (a, b, c), r in zip(FEELERS[number], size)], up=(0, 0.8, 0.6), skin="feeler", flat=(True, True),
                              sides=(3, 10), share=3, detail=lambda s, t: 1.2 * np.abs(np.cos(s * np.pi * 9)) ** 0.6 - 0.9))
            for j, (z, hip_y, hip, foot_y, foot) in enumerate(FEET.get(number, ())):
                parts.append(Loft(f"leg.{i}{j}", [(x * hip, hip_y, z, 8, 8, 8), (x * (hip + (foot - hip) * 0.55), hip_y - 14, z + 3, 7.5, 7.5, 7.5), (x * (foot - 6), (hip_y + foot_y) / 2 - 8, z + 2, 5.5, 5.5, 5.5),
                                                  (x * foot, foot_y, z, 0, 0, 0)], skin="leg", least=300 if j in (0, 6) else 600, flat=(True, False), sides=(3, 12), share=1.5))
        if number == 0x6B:
            parts = [sideways(p) for p in parts]
        all_.append(Kin(number, name, parts, ATLAS, paint, handles=0, family=family,
                        light=(lambda n: 1.62 - 0.55 * n[:, 2] ** 2) if number == 0x6B else None))      # it rolls round z
    return all_


# ------------------------------------------------------------------------------- colours, those of pictures 195 and 196

DARK, BROWN, OLIVE, AMBER, PALE = rgb(26, 12, 1), rgb(52, 27, 3), rgb(74, 52, 8), rgb(150, 98, 8), rgb(200, 166, 146)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=0.90)


def shell(k):
    marks = (0.0, *EDGES, 1.0)
    f, size = np.zeros(k.s.shape), np.ones(k.s.shape)
    for a, b in zip(marks[:-1], marks[1:]):
        inside = (k.s >= a) & (k.s < b)
        f, size = np.where(inside, (k.s - a) / (b - a), f), np.where(inside, b - a, size)
    colour = mix(DARK, BROWN, cloud(k.p, 26, 3))
    colour = mix(colour, OLIVE, bump(f, 0.35, 0.42) * 0.45)
    stripes = bump(k.h, 0.70, 0.055) + bump(k.h, 0.90, 0.05)                 # the lighter lines along the original's back
    colour = mix(colour, mix(OLIVE, AMBER, 0.45), stripes * smooth(0.95, 0.4, f) * 0.62)
    spots = smooth(0.42, 0.18, cells(k.s * 26, k.h * 15, 5)[0])
    colour = mix(colour, rgb(112, 80, 30), spots * 0.22 * smooth(0.5, 0.6, k.h))
    behind = bump(f, 0.22, 0.20) * smooth(0.0, 0.05, f)
    colour = mix(colour, PALE, behind * (bump(k.h, 1.0, 0.15) * 0.95 + bump(k.h, 0.72, 0.07) * 0.45) * smooth(0.02, 0.12, size))
    at = np.min([np.abs(k.s - e) for e in EDGES], 0)
    wide = np.interp(k.s, (0.27, 0.5, 0.75, 0.93), (0.011, 0.010, 0.0075, 0.006))
    before = np.min([np.where(k.s <= e, e - k.s, 9) for e in EDGES], 0)
    after = np.min([np.where(k.s > e, k.s - e, 9) for e in EDGES], 0)
    band = smooth(wide * 2.3, wide * 1.7, before)                             # each plate ends in an amber band
    colour = mix(colour, mix(rgb(142, 88, 6), rgb(186, 122, 14), smooth(0.45, 0.85, k.h)), band)
    colour = mix(colour, rgb(236, 206, 158), bump(before, wide, wide) * bump(k.h, 1.0, 0.16) * 0.7)
    colour = mix(colour, rgb(20, 8, 0), smooth(0.010, 0.002, after) * 0.85)
    rim = smooth(0.545, 0.525, k.h) * smooth(0.475, 0.49, k.h)
    colour = mix(colour, rgb(150, 96, 14), rim * 0.85)
    hood = bump(k.s, 0.062, 0.020) * smooth(0.47, 0.5, k.h)      # the line round the hood over the face
    colour = mix(colour, rgb(178, 116, 18), hood * 0.9)
    colour = mix(colour, DARK * 0.8, smooth(0.47, 0.38, k.h) * 0.9)
    return finish(k, colour)


def face(k):
    colour = mix(DARK, BROWN, cloud(k.p, 12, 3))
    colour = mix(colour, rgb(120, 88, 24), bump(np.hypot((k.s - 0.42) * 1.4, k.h - 0.92), 0, 0.12) * 0.8)            # pale marks on the forehead
    colour = mix(colour, rgb(170, 146, 96), bump(np.hypot((k.s - 0.42) * 1.4, k.h - 0.93), 0, 0.05) * 0.8)
    colour = mix(colour, rgb(112, 80, 22), bump(np.hypot((k.s - 0.33) * 1.4, k.h - 0.72), 0, 0.12) * 0.6)
    x, y = np.abs(k.p[..., 0]), k.p[..., 1]
    socket = np.hypot((x - 33) * 0.86 + (y - 0) * 0.42, ((y - 0) * 0.90 - (x - 33) * 0.43) * 1.7) / 20            # black round the eyes, also for the far level
    front = smooth(0.42, 0.50, k.s)
    colour = mix(colour, rgb(120, 82, 18), bump(socket, 1.35, 0.35) * front * 0.65)
    colour = mix(colour, rgb(6, 5, 8), smooth(1.15, 0.95, socket) * front)
    glint = np.hypot((x - 30) * 0.86 + (y - 3) * 0.42, ((y - 3) * 0.90 - (x - 30) * 0.43) * 2.6) / 8
    colour = mix(colour, rgb(226, 226, 236), smooth(1.0, 0.5, glint) * front)
    colour = mix(colour, rgb(14, 7, 2), bump(k.h, 1.0, 0.035) * smooth(0.2, 0.3, k.s) * smooth(0.62, 0.55, k.s) * 0.8)
    colour = mix(colour, DARK * 0.6, smooth(0.42, 0.25, k.h) * 0.8)
    pits = cells(k.s * 26, k.h * 26, 8)[0]
    return finish(k, colour * (0.84 + 0.22 * smooth(0.1, 0.4, pits))[..., None])


def muzzle(k):
    colour = ramp(k.h, (0.3, rgb(52, 32, 6)), (0.55, rgb(108, 82, 30)), (0.8, rgb(124, 102, 66)), (1, rgb(140, 124, 100)))
    colour = mix(colour, rgb(170, 164, 158), bump(np.hypot(k.s - 0.62, (k.h - 0.92) * 1.2), 0, 0.22) * 0.6)
    colour = mix(colour, rgb(10, 5, 2), bump(k.h - 0.10 * np.cos(k.s * 5), 0.44, 0.07) * smooth(0.25, 0.4, k.s) * 0.95)       # the mouth
    colour = mix(colour, rgb(30, 16, 4), smooth(0.32, 0.12, k.s) * 0.85)
    return finish(k, colour)


def eye(k):
    colour = mix(rgb(5, 5, 8), rgb(36, 32, 44), bump(k.h, 0.9, 0.5) * 0.7)
    d = np.hypot((k.s - 0.48) / 0.20, (k.h - 0.80) / 0.13)
    return finish(k, mix(colour, rgb(255, 255, 255), smooth(1.0, 0.4, d) * 0.95), 0)


def leg(k):
    colour = ramp(k.s, (0, DARK), (0.2, rgb(92, 66, 16)), (0.45, rgb(150, 126, 70)), (0.62, rgb(80, 54, 12)), (0.85, rgb(146, 122, 74)), (1, rgb(40, 24, 6)))
    for at in (0.36, 0.68):
        colour = mix(colour, rgb(14, 8, 2), bump(k.s, at, 0.035) * 0.9)
    return finish(k, colour * (0.4 + 0.6 * smooth(0.2, 0.7, k.h))[..., None])


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 9)) ** 0.6
    return finish(k, mix(rgb(44, 30, 6), rgb(150, 118, 40), joint) * (0.55 + 0.45 * k.h)[..., None], 0.6)
