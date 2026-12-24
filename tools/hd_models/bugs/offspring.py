"""The widow's offspring, model 62: small, bone white, legs like thorns; and model 61, dark with red eyes and bloody white legs,
which the game shows where a widow burst. They share a picture: one half each."""
import numpy as np

import ink
from bugs.family import Kin
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Blob, Loft

ATLAS = Atlas({"head": (0, 0, 256, 156), "abdomen": (0, 156, 256, 168), "thorn": (0, 324, 96, 188), "thigh": (96, 324, 64, 100), "fang": (160, 324, 64, 100), "eye": (96, 424, 64, 64),
               "body": (256, 0, 256, 272), "bone": (256, 272, 104, 240), "palp": (360, 272, 80, 140), "ember": (360, 412, 64, 64)})

# 62: (x of the knee, of the foot, z of the hip, knee, foot), all four of a side
THORNS = [(32, 60, 4, 8, 19), (49, 89, 0, 0, 1), (49, 89, -11, -15, -21), (34, 61, -22, -29, -43)]
# 61: hip and foot (x, z), right front to back, then left
STRAWS = [((29, 28), (84, 156), -70), ((35, 10), (165, 72), -70), ((35, -8), (187, -50), -70), ((32, -22), (133, -168), -70),
          ((-23, 28), (-71, 160), -69), ((-29, 13), (-141, 73), -70), ((-29, -8), (-167, -52), -69), ((-26, -23), (-128, -160), -70)]


def head_shape(s, t, x, y):
    h = 2 * np.minimum(t, 1 - t)
    return x, y - 2.6 * bump(np.hypot((s - 0.50) * 1.5, (h - 0.80) * 0.8), 0, 0.14)      # hollow under the brows


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.0 * bump(h, 1.0, 0.05) * smooth(0.55, 0.65, s) + 0.8 * bump(np.hypot((s - 0.50) * 1.5, (h - 0.80) * 0.8), 0.15, 0.04) - 1.2 * bump(s, 0.80, 0.03) * smooth(0.5, 0.6, h)


def abdomen_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    ribs = np.maximum(0, np.cos((s - 0.10 * (1 - h)) * 2 * np.pi * 7)) ** 4
    return 1.3 * ribs * smooth(0.45, 0.6, h) * smooth(0.2, 0.3, s) * smooth(0.95, 0.85, s) + 1.2 * bump(h, 1.0, 0.06)


def body_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return 2.2 * (cloud(np.stack([s * 16, h * 13, 0 * s], -1), 1.0, 6) - 0.5) - 1.6 * bump(s - 0.06 * h, 0.44, 0.03) * smooth(0.45, 0.6, h)


def straw(i, hip, foot, low):
    (x, z), (fx, fz) = hip, foot
    side, rows = np.sign(x), []
    for q, r, up in ((0.0, 4, 0), (0.06, 6, 0), (0.16, 6, 0.5), (0.30, 5.2, 1), (0.36, 4.2, 1), (0.42, 5, 1), (0.64, 4, 0.5), (0.69, 3, 0.5), (0.74, 3.5, 0), (0.92, 1.9, 0), (1.0, 0, 0)):
        rows.append((x + (fx - x) * q, -63 + (low + 65) * q + up, z + (fz - z) * q, r, r * 0.55, r * 0.45))
    return Loft(f"bone.{i}", rows, skin="bone", flat=(True, False), sides=(3, 14), share=2.4, detail=lambda s, t: -1.0 * (bump(s, 0.36, 0.02) + bump(s, 0.69, 0.016)))


def make():
    family = {}
    paint = {"head": head, "abdomen": abdomen, "thorn": thorn, "thigh": thigh, "fang": fang, "eye": eye, "body": body, "bone": bone, "palp": palp, "ember": ember}
    white = [
        Loft("abdomen", [(1, -64, 1, 0, 0, 0), (1, -64, 0, 14, 12, 9), (1, -63, -5, 29, 24, 13), (1, -62, -14, 38, 31, 15), (1, -63, -23, 37, 28, 14), (1, -64, -32, 28, 19, 12), (1, -66, -39, 15, 10, 8), (1, -67, -43, 0, 0, 0)],
             straight=(0, 0, -1), detail=abdomen_detail, sides=(8, 48), belly=(13 / 32, 0.16)),
        Loft("head", [(1, -68, -7, 21, 15, 9), (1, -67, 2, 26, 19, 11), (1, -67, 12, 28, 21, 11), (1, -68, 20, 23, 16, 10), (1, -70, 27, 15, 10, 8), (1, -71, 31, 7, 5, 5), (1, -71, 33, 0, 0, 0)],
             straight=(0, 0, 1), flat=(True, False), shape=head_shape, detail=head_detail, sides=(8, 48), share=1.4, belly=(13 / 32, 0.16)),
    ]
    dark = [
        Loft("body", [(3, -58, -43, 0, 0, 0), (3, -58, -42, 14, 11, 9), (3, -58, -36, 25, 20, 11), (3, -59, -24, 34, 28, 11), (3, -60, -8, 37, 27, 10), (3, -60, 10, 37, 23, 10), (3, -61, 28, 34, 21, 9),
                      (3, -62, 40, 27, 15, 8), (3, -63, 50, 16, 9, 7), (3, -63, 55, 0, 0, 0)],
             straight=(0, 0, 1), detail=body_detail, sides=(8, 48), share=1.2, belly=(13 / 32, 0.16)),
        *(straw(i, *k) for i, k in enumerate(STRAWS)),
    ]
    for i, x in enumerate((1, -1)):
        for j, (knee, foot, a, b, c) in enumerate(THORNS):
            k, f = knee, foot
            upper = [(19, -67, a, 3, 3.2, 3.2), (19 + (k - 19) * 0.45, -58, a + (b - a) * 0.45, 3.5, 3.8, 3.8), (k - 6, -47, b, 3.6, 4, 4), (k + 3, -37, b, 2.6, 2.4, 2.4)]
            lower = [(k - 1, -25, b, 0, 0, 0), (k + 1, -30, b, 1.7, 1.6, 2.6), (k + 4.5, -38, b, 3.3, 3.2, 6.5), (k + 10, -46, b + (c - b) * 0.2, 3.7, 3.8, 6.5), (k + (f - k) * 0.52, -57, b + (c - b) * 0.5, 3, 3.4, 4),
                    (k + (f - k) * 0.80, -69, b + (c - b) * 0.8, 1.8, 2, 2), (f, -78, c, 0, 0, 0)]
            white += [Loft(f"thigh.{i}{j}", [(1 + x * row[0], *row[1:]) for row in upper], skin="thigh", flat=(True, True), sides=(3, 12), share=1.6),
                      Loft(f"thorn.{i}{j}", [(1 + x * row[0], *row[1:]) for row in lower], skin="thorn", sides=(3, 14), share=2.2, detail=lambda s, t: -0.6 * bump(s, 0.62, 0.02))]
        white += [Loft(f"fang.{i}", [(1 + x * 7, -69, 24, 4.2, 4, 4), (1 + x * 7.5, -71, 29, 4, 3.8, 3.8), (1 + x * 6.5, -74.5, 32, 2.6, 2.4, 2.4), (1 + x * 5, -78, 33, 0, 0, 0)], skin="fang", up=(0, 0.6, 0.8), flat=(True, False),
                       least=600, sides=(3, 12), share=1.5),
                  Blob(f"eye.{i}", (1 + x * 9.5, -57.5, 21), (x * 5.2, 2.6, -2.5), (x * -1, 2.6, 1.2), (x * 1, -1.2, 2.2), skin="eye", least=1200, sides=(4, 16), share=2)]
        dark += [Loft(f"palp.{i}", [(3 + x * 9, -64, 44, 6, 6, 6), (3 + x * 11, -63, 56, 5.6, 5.2, 5.2), (3 + x * 13, -63, 66, 4.8, 4.6, 4.6), (3 + x * 13, -66, 80, 3.4, 3.2, 3.2), (3 + x * 12, -70, 94, 0, 0, 0)], skin="palp",
                      flat=(True, False), sides=(3, 12), share=1.6)]
        for j, (ex, ey, ez, r) in enumerate(EMBERS):
            dark.append(Blob(f"ember.{i}{j}", (3 + x * ex, ey, ez), (x * r, 0, -r * 0.3), (0, r * 0.8, r * 0.5), (0, -r * 0.4, r * 0.8), skin="ember", least=1200, sides=(4, 12), share=2))
    return [Kin(0x62, "widow's offspring", white, ATLAS, paint, handles=0, family=family,
                light=lambda n: 1.05 + 0.80 * np.maximum(n @ (0.0, 0.9, 0.45), 0) + 0.12 * n[:, 2]), Kin(0x61, "widow's remains", dark, ATLAS, paint, handles=0, family=family)]


EMBERS = ((6, -51, 46, 3.6), (14, -50, 41, 3.2), (22, -53, 38, 3.4), (10, -57, 50, 2.4))      # the red eyes of 61: x from the middle, y, z, size


# ------------------------------------------------------------------------------- colours, those of pictures 14 and 251

IVORY, BONE, GREY, SHADE, HOLE = rgb(240, 255, 214), rgb(214, 226, 190), rgb(152, 160, 136), rgb(72, 78, 58), rgb(10, 10, 10)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=0.74)


def slot(x, y, at, long, high, tilt):
    """0 at the middle of a slanted oval .. 1 at its edge, on the face."""
    a, b = x - at[0], y - at[1]
    c, s = np.cos(tilt), np.sin(tilt)
    return np.hypot((a * c + b * s) / long, (b * c - a * s) / high)


def head(k):
    colour = ramp(k.h, (0.40, SHADE), (0.55, GREY), (0.72, BONE), (0.9, IVORY))
    colour = mix(colour, GREY, bump(k.s, 0.10, 0.2) * 0.6)
    x, y, front = np.abs(k.p[..., 0] - 1), k.p[..., 1], smooth(0.32, 0.40, k.s)
    colour = mix(colour, GREY, bump(k.h, 1.0, 0.06) * smooth(0.52, 0.62, k.s) * 0.8)
    for at, long, high, tilt in (((9.5, -57.5), 6.0, 2.6, 0.45), ((18.5, -58), 4.0, 2.6, 0.6), ((7.0, -64.5), 2.6, 1.5, 0.3), ((14.5, -64.5), 2.8, 1.5, 0.5)):      # the eyes: dark slits that slant like the original's
        d = slot(x, y, at, long, high, tilt)
        colour = mix(colour, rgb(120, 124, 98), bump(d, 1.0, 0.75) * front * 0.75)
        colour = mix(colour, HOLE, smooth(1.10, 0.85, d) * front)
    colour = mix(colour, rgb(44, 46, 34), bump(k.s, 0.80, 0.03) * smooth(0.5, 0.65, k.h) * 0.8)
    colour = mix(colour, HOLE, bump(k.h, 0.47, 0.05) * smooth(0.6, 0.7, k.s) * 0.8)
    colour = mix(colour, GREY, smooth(0.45, 0.8, cloud(k.p, 6, 3)) * 0.35)
    return finish(k, colour)


def abdomen(k):
    ribs = np.maximum(0, np.cos((k.s - 0.10 * (1 - k.h)) * 2 * np.pi * 7)) ** 2 * smooth(0.45, 0.6, k.h)
    colour = ramp(k.h, (0.35, SHADE), (0.55, GREY), (0.80, BONE), (1.0, rgb(232, 238, 214)))
    colour = mix(colour, mix(GREY, SHADE, 0.35), (1 - ribs) * smooth(0.2, 0.3, k.s) * 0.55)
    colour = mix(colour, IVORY, bump(k.h, 1.0, 0.09) * 0.7)
    colour = mix(colour, rgb(150, 132, 146), bump(k.s, 0.24, 0.16) * smooth(0.5, 0.8, k.h) * 0.45)      # the violet shade behind the head
    veins = cells(k.s * 9, k.h * 8, 5)
    colour = mix(colour, rgb(120, 122, 104), smooth(0.09, 0.02, veins[1] - veins[0]) * 0.4 * smooth(0.45, 0.6, k.h))
    return finish(k, colour)


def thorn(k):
    colour = ramp(k.s, (0, rgb(120, 124, 98)), (0.12, BONE), (0.35, IVORY), (0.62, BONE), (0.85, rgb(186, 192, 160)), (1, rgb(74, 70, 50)))
    colour = mix(colour, SHADE, bump(k.s, 0.62, 0.025) * 0.7)
    colour = mix(colour, IVORY, bump(k.h, 0.95, 0.12) * 0.5)
    grain = noise(np.stack([k.s * 8, k.h * 15, 0 * k.s], -1), 1.0, 4)
    return finish(k, mix(colour, colour * 0.5, smooth(0.55, 0.15, k.h)) * (0.86 + 0.22 * grain)[..., None])


def thigh(k):
    colour = ramp(k.s, (0, GREY), (0.4, BONE), (1, rgb(196, 206, 172)))
    return finish(k, mix(colour, colour * 0.45, smooth(0.6, 0.2, k.h)))


def fang(k):
    return finish(k, ramp(k.s, (0, GREY), (0.35, BONE), (0.6, rgb(150, 150, 122)), (1, HOLE)) * (0.5 + 0.5 * k.h)[..., None])


def eye(k):
    colour = mix(HOLE, rgb(40, 42, 40), bump(k.h, 0.9, 0.4))
    return finish(k, mix(colour, rgb(220, 235, 210), bump(np.hypot(k.s - 0.45, k.h - 0.84), 0, 0.13) * 0.9), 0)


def body(k):
    lumps = cloud(k.p, 11, 6)
    colour = ramp(lumps, (0.25, rgb(24, 24, 24)), (0.45, rgb(66, 68, 66)), (0.62, rgb(112, 118, 110)), (0.8, rgb(176, 184, 166)))
    colour = mix(colour, rgb(24, 24, 26), smooth(0.48, 0.80, k.s) * 0.75)                             # darker towards the head
    pale = smooth(0.62, 0.8, noise(k.p, 6, 9)) * smooth(0.6, 0.4, k.s)
    colour = mix(colour, rgb(206, 208, 176), pale * 0.6)
    colour = mix(colour, rgb(150, 156, 148), bump(np.hypot((k.s - 0.60) * 1.2, k.h - 0.86), 0, 0.15) * 0.5)
    drops = smooth(0.30, 0.16, cells(k.s * 15, k.h * 11, 12)[0]) * smooth(0.55, 0.75, noise(k.p, 14, 2))
    colour = mix(colour, rgb(176, 14, 10), drops * smooth(0.45, 0.6, k.h) * 0.85)
    x, y = np.abs(k.p[..., 0] - 3), k.p[..., 1]
    front = smooth(0.62, 0.70, k.s)
    for ex, ey, _, r in EMBERS:                                                                      # the eyes, for the far levels
        d = np.hypot(x - ex, y - ey)
        colour = mix(colour, rgb(70, 2, 2), bump(d, 0, r * 2.0) * front * 0.9)
        colour = mix(colour, rgb(250, 22, 14), smooth(r * 1.15, r * 0.7, d) * front)
    colour = mix(colour, rgb(26, 22, 22), smooth(0.44, 0.3, k.h) * 0.8)
    return finish(k, colour * 0.92, 1.3)


def bone(k):
    colour = mix(rgb(206, 200, 164), rgb(238, 234, 204), bump(k.h, 0.85, 0.3))
    runs = noise(np.stack([k.s * 13, k.h * 3.2, 0 * k.s], -1), 1.0, 7) + 0.26 * smooth(0.45, 0.95, k.s)
    colour = mix(colour, rgb(206, 60, 44), smooth(0.56, 0.66, runs) * 0.7)                            # bloody, more so towards the tip
    colour = mix(colour, rgb(190, 8, 8), smooth(0.66, 0.80, runs))
    colour = mix(colour, rgb(70, 12, 10), (bump(k.s, 0.36, 0.025) + bump(k.s, 0.69, 0.02)) * 0.8 + smooth(0.95, 1.0, k.s) * 0.6)
    return finish(k, mix(colour, colour * 0.38, smooth(0.6, 0.2, k.h)) * 0.72)


def palp(k):
    return finish(k, mix(rgb(34, 32, 34), rgb(74, 70, 72), bump(k.h, 0.85, 0.25) * smooth(1.0, 0.6, k.s)))


def ember(k):
    colour = mix(rgb(250, 20, 12), rgb(110, 0, 0), smooth(0.55, 0.2, k.h))
    return ink.finish(k, mix(colour, rgb(255, 210, 190), bump(np.hypot(k.s - 0.5, k.h - 0.8), 0, 0.2)), light=0.9)
