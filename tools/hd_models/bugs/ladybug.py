"""The ladybug, model 56: a high round shell with seven black spots, a black collar with two cream patches, red eyes, grey jaws."""
import numpy as np

import ink
import source
from bugs.beetle_kin import facing, lift
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from insect import Insect
from kit import Atlas, Blob, Loft, limb

ATLAS = Atlas({"shell": (0, 0, 280, 512), "neck": (280, 0, 144, 120), "head": (280, 120, 144, 168), "leg": (424, 0, 88, 352), "eye": (280, 288, 96, 80),
               "jaw": (280, 368, 88, 144), "feeler": (424, 352, 32, 160), "lip": (456, 352, 56, 80)})
BELLY = (15 / 32, 0.14)

# (knee, foot, where it leaves the body); the original's are flat cards that never move
LEGS = [((104, -34, 80), (134, -82, 117), (48, -12, 40)), ((118, -34, -20), (158, -80, -35), (54, -12, -10)), ((104, -34, -112), (135, -77, -162), (48, -12, -52))]
LEGS += [((-112, -34, 74), (-151, -83, 97), (-50, -12, 38)), ((-122, -34, -24), (-158, -80, -40), (-54, -12, -10)), ((-108, -34, -118), (-141, -77, -171), (-48, -12, -54))]
LIMB = [(0.0, 9), (0.35, 11.5, 0, 6), (0.78, 9.5, 0, 6), (0.95, 7.2, 0, 2), (1.0, 7.4), (1.12, 6), (1.4, 7), (1.60, 6), (1.66, 4.4), (1.84, 4.8), (1.92, 3.4), (2.0, 2.2)]


def shell_shape(s, t, x, y):
    seam = np.maximum(0, 1 - np.abs(t - 0.5) / 0.05) ** 1.5 * smooth(0.03, 0.12, s) * smooth(1.0, 0.85, s)
    return x, y - 4 * seam


def shell_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return bump(h, 0.50, 0.035) * 2.2 - bump(h, 0.55, 0.025) * 1.3 - 1.8 * bump(h, 1.0, 0.02) - 1.6 * smooth(0.45, 0.38, h) * np.maximum(0, np.cos(s * 2 * np.pi * 7)) ** 8


def neck_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return bump(h, 0.50, 0.05) * 1.6 + bump(s, 0.86, 0.06) * 1.4


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.6 * bump(np.abs(h - 1), 0.17, 0.05) * smooth(0.35, 0.45, s) * smooth(0.9, 0.8, s) - 1.8 * bump(s, 0.74, 0.03) * smooth(0.4, 0.5, h)


def leg_detail(s, t):
    ring = -1.8 * bump(s, 0.40, 0.012) - 1.8 * bump(s, 0.50, 0.012) - 1.5 * bump(s, 0.80, 0.01) - 1.2 * bump(s, 0.90, 0.01)
    return ring + 1.7 * np.maximum(0, np.cos(s * 2 * np.pi * 26)) ** 4 * smooth(0.5, 0.55, s) * smooth(0.8, 0.77, s) * bump(np.minimum(t, 1 - t), 0.02, 0.13)


def make():
    parts = [
        Loft("shell", [(0, 0, 107, 58, 50, 16), (0, 0, 104, 74, 66, 19, 0.95, 0.7), (0, 0, 95, 92, 83, 21, 0.95, 0.7), (0, 0, 77, 109, 100, 22, 0.95, 0.65), (0, 0, 40, 129, 120, 23, 0.95, 0.6),
                       (0, 0, 0, 138, 131, 23, 0.95, 0.6), (0, 0, -52, 134, 128, 23, 0.95, 0.6), (0, 0, -109, 120, 115, 22, 0.95, 0.65), (0, 0, -148, 98, 88, 21, 0.95, 0.7),
                       (0, 0, -172, 72, 61, 20), (0, -2, -188, 42, 33, 17), (0, -4, -196, 18, 14, 11), (0, -5, -199, 0, 0, 0)],
             straight=(0, 0, 1), shape=shell_shape, detail=shell_detail, flat=(True, False), sides=(8, 64), belly=BELLY, share=6),
        Loft("neck", [(0, 0, 88, 74, 64, 20), (0, 0, 103, 75, 63, 21, 0.95, 0.7), (0, 0, 116, 68, 54, 21, 0.95, 0.75), (0, 0, 127, 59, 44, 20, 0.95, 0.8), (0, 0, 134, 50, 34, 17), (0, 0, 137, 40, 25, 13)],
             straight=(0, 0, 1), flat=(True, True), sides=(6, 48), detail=neck_detail, belly=BELLY),
        Loft("head", [(0, -5, 120, 47, 36, 22), (0, -5, 134, 46, 36, 23), (0, -7, 147, 41, 32, 24), (0, -10, 159, 33, 26, 21), (0, -14, 168, 26, 18, 16), (0, -17, 173, 17, 9, 9)],
             straight=(0, 0, 1), flat=(True, True), sides=(6, 40), detail=head_detail, belly=BELLY),
    ]
    for i, (knee, foot, body) in enumerate(LEGS):
        parts.append(limb(f"leg.{i}", body, knee, foot, LIMB, skin="leg", detail=leg_detail, flat=(True, True), sides=(3, 14), share=1.8))
    for i, x in enumerate((1, -1)):
        parts += [
            facing(f"eye.{i}", (x * 33, 3, 149), (x * 0.62, 0.46, 0.64), (x * -0.5, -0.5, 0.5), (18, 11, 14), skin="eye", sides=(4, 24), share=2.5),
            Loft(f"jaw.{i}", [(x * 27, -20, 150, 13, 10, 9), (x * 32, -24, 163, 12, 9, 9), (x * 30, -28, 174, 10, 8, 8), (x * 21, -31, 181, 7.5, 6, 6), (x * 10, -33, 184, 4.5, 4, 4), (x * 3, -34, 184, 1.5, 1.5, 1.5)],
                 skin="jaw", flat=(True, True), sides=(3, 16), share=4),
            Loft(f"feeler.{i}", [(x * 16, 12, 154, 4.2, 4.2, 4.2), (x * 24, 24, 169, 3.5, 3.5, 3.5), (x * 37, 34, 193, 3.5, 3.5, 3.5), (x * 42, 38, 202, 5.6, 5.6, 5.6), (x * 47, 41, 210, 3, 3, 3)],
                 skin="feeler", least=600, flat=(True, True), sides=(3, 10), share=3, detail=lambda s, t: 1.0 * np.abs(np.cos(s * np.pi * 8)) ** 0.6 - 0.8),
        ]
    parts.append(Blob("lip", (0, -19, 171), (13, 0, 0), (0, 5, 5), (0, -5, 5), skin="lip", least=600, sides=(4, 16), share=1.5))
    return Insect(0x56, "ladybug", parts, ATLAS, {"shell": shell, "neck": neck, "head": head, "leg": leg, "eye": eye, "jaw": jaw, "feeler": feeler, "lip": lip},
                  handles=0, flags=source.LIT | source.FADE)


# ------------------------------------------------------------------------------- colours

LIGHT = 0.64
BLACK, SOOT, GREY, PALE, CREAM = rgb(12, 11, 11), rgb(40, 39, 34), rgb(104, 104, 90), rgb(186, 186, 168), rgb(250, 242, 208)
ORANGE, RED, WINE = rgb(236, 62, 12), rgb(200, 40, 18), rgb(84, 2, 2)
# each spot: place in the original, its half length across the shell and along it, and how much it leans
SPOTS = [((63, 114, -43), 25, 27), ((131, 38, 17), 27, 28), ((101, 32, -146), 25, 27)]


def done(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def shell(k):
    x, y, z = np.abs(k.p[..., 0]), k.p[..., 1], k.p[..., 2]
    colour = mix(RED, ORANGE, smooth(0.52, 0.80, k.h) * smooth(-190, -90, z))
    colour = mix(colour, rgb(250, 84, 20), bump(np.hypot((k.h - 0.80) / 0.22, (z - 20) / 95), 0, 1) * 0.7)
    colour = colour * (0.94 + 0.12 * cloud(k.p, 30, 3))[..., None]
    colour = mix(colour, rgb(255, 178, 140), bump(np.hypot((k.h - 0.76) / 0.07, (z - 50) / 34), 0, 1) * 0.28)       # a soft shine on the shoulder
    colour = mix(colour, WINE, bump(k.h, 1.0, 0.030) * 0.95)
    for c, across, along in SPOTS:
        d = np.hypot(np.sqrt((x - c[0]) ** 2 + (y - c[1]) ** 2) / across, (z - c[2]) / along)
        d = d + 0.05 * (noise(k.p, 11, 8) - 0.5)
        colour = mix(colour, WINE, smooth(1.12, 1.0, d) * 0.85)
        colour = mix(colour, BLACK, smooth(1.0, 0.92, d))
        colour = mix(colour, rgb(84, 76, 80), bump(np.hypot((d - 0.45) / 0.35, (z - c[2] - 9) / 16), 0, 1) * 0.35)
    d = np.maximum(np.hypot(x / 27, (z - 63) / 30), 0) + 0.05 * (noise(k.p, 11, 9) - 0.5)                          # the one over the seam, behind the collar
    colour = mix(colour, WINE, smooth(1.12, 1.0, d) * 0.85)
    colour = mix(colour, BLACK, smooth(1.0, 0.92, d))
    colour = mix(colour, WINE, bump(k.h, 1.0, 0.022) * smooth(1.0, 0.8, d) * 0.9)
    front = smooth(84, 90, z)
    patch = bump(np.hypot((x - 19) / 13, (z - 92) / 13), 0, 1)                                                 # two white dabs in front of it
    colour = mix(colour, CREAM, smooth(0.15, 0.45, patch))
    colour = mix(colour, BLACK, smooth(9, 7, x) * smooth(80, 86, z))
    colour = mix(colour, rgb(255, 186, 156), bump(k.s, 0.045, 0.028) * smooth(0.5, 0.56, k.h) * smooth(27, 33, x) * 0.8 * front)
    colour = mix(colour, rgb(60, 8, 6), bump(k.h, 0.52, 0.02) * 0.5)
    under = mix(rgb(60, 28, 22), BLACK, np.abs(np.cos(k.s * 2 * np.pi * 3.5)) ** 0.7)
    return lift(k, done(k, mix(colour, under, smooth(0.475, 0.44, k.h))))


def neck(k):
    x, z = np.abs(k.p[..., 0]), k.p[..., 2]
    colour = mix(BLACK, SOOT, bump(k.h, 0.74, 0.2) * 0.5)
    middle = smooth(1.0, 0.75, x / np.interp(z, (102, 134), (13, 27)))                                          # the grey wedge that widens towards the head
    colour = mix(colour, mix(GREY, PALE, bump(x, 0, 7) * 0.7) * (0.8 + 0.4 * cloud(k.p, 6, 4))[..., None], middle * smooth(0.5, 0.6, k.h))
    d = (np.abs((k.h - 0.735) / 0.10) ** 3 + np.abs((z - 116) / 12) ** 3) ** (1 / 3) + 0.06 * (noise(k.p, 9, 5) - 0.5)
    colour = mix(colour, PALE * 0.9, smooth(1.10, 0.98, d))
    colour = mix(colour, CREAM, smooth(0.98, 0.86, d))
    colour = mix(colour, rgb(220, 214, 190), bump(k.s, 0.86, 0.05) * smooth(0.56, 0.66, k.h) * 0.8)
    colour = mix(colour, rgb(96, 4, 8), bump(k.s, 0.93, 0.035) * smooth(0.56, 0.66, k.h) * 0.9)
    return done(k, mix(colour, BLACK, smooth(0.5, 0.42, k.h)))


def head(k):
    colour = mix(BLACK, SOOT, cloud(k.p, 9, 3))
    x = np.abs(k.p[..., 0])
    face = bump(k.h, 1.0, 0.16) * smooth(0.25, 0.4, k.s)
    colour = mix(colour, mix(GREY, PALE, cells(k.s * 16, k.h * 20, 4)[0]), np.clip(face * 1.2, 0, 1) * (0.35 + 0.5 * smooth(0.45, 0.65, cloud(k.p, 5, 6))))
    colour = mix(colour, CREAM, bump(np.hypot((x - 13) / 5, (k.s - 0.36) / 0.05), 0, 1) * 0.8)
    snout = smooth(0.70, 0.76, k.s) * smooth(0.42, 0.5, k.h)
    colour = mix(colour, mix(GREY, PALE, bump(k.s, 0.82, 0.06) * 0.8 + 0.2 * cloud(k.p, 6, 2)), snout)
    colour = mix(colour, BLACK, smooth(0.93, 0.98, k.s) * 0.8)
    return done(k, mix(colour, BLACK, smooth(0.42, 0.34, k.h)))


def eye(k):
    near, second = cells(k.s * 14, k.h * 12, 4)
    colour = mix(rgb(120, 10, 6), rgb(230, 46, 22), smooth(0.05, 0.5, second - near) * 0.9)
    colour = mix(colour, rgb(255, 140, 84), bump(np.hypot((k.s - 0.45) * 1.2, k.h - 0.80), 0, 0.30) * 0.8)
    colour = mix(colour, rgb(255, 236, 214), bump(np.hypot((k.s - 0.42) * 1.3, k.h - 0.86), 0, 0.12))
    return done(k, mix(colour, rgb(50, 2, 4), smooth(0.45, 0.2, k.h) * 0.8))


def leg(k):
    colour = mix(rgb(24, 23, 21), BLACK, smooth(0.5, 0.12, k.h))
    colour = mix(colour, rgb(196, 194, 172), bump(k.h, 0.84, 0.15) * (0.45 + 0.55 * smooth(0.35, 0.7, noise(np.stack([k.s * 26, k.h * 3, 0 * k.s], -1), 1.0, 5))) * smooth(0.05, 0.16, k.s) * 0.85)
    for at in (0.40, 0.50, 0.80, 0.90):
        colour = mix(colour, rgb(8, 8, 8), bump(k.s, at, 0.022) * 0.9)
    hairs = smooth(0.60, 0.8, noise(np.stack([k.s * 130, k.h * 7, 0 * k.s], -1), 1.0, 9)) * smooth(0.48, 0.55, k.s)
    return done(k, mix(colour, rgb(10, 10, 10), hairs * 0.6))


def jaw(k):
    colour = mix(GREY, PALE, bump(k.h, 0.80, 0.24) * 0.9)
    colour = mix(colour, CREAM, bump(np.hypot((k.h - 0.84) / 0.1, (k.s - 0.45) / 0.3), 0, 1) * 0.8)
    colour = mix(colour, SOOT, bump(k.s, 0.24, 0.03) * 0.7)
    colour = mix(colour, rgb(24, 22, 20), smooth(0.78, 0.97, k.s))
    return done(k, mix(colour, colour * 0.35, smooth(0.45, 0.12, k.h)))


def lip(k):
    return done(k, mix(GREY, CREAM, bump(k.s, 0.5, 0.2) * 0.6 + 0.2 * bump(k.h, 0.8, 0.3)))


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 8)) ** 0.6
    return done(k, ramp(k.s, (0, rgb(40, 40, 42)), (0.35, rgb(120, 26, 34)), (1, rgb(216, 40, 46))) * ((0.55 + 0.45 * joint) * (0.65 + 0.35 * k.h))[..., None], 0.6)
