"""The black widow. The game draws two models at one place: 4A, the legs and the front of the body, which moves its legs,
and 60, the round black abdomen with the red hourglass, which does not move. Both get a detailed version; their triangles
together make the budget."""
import numpy as np

from ink import bump, cloud, finish, mix, noise, ramp, rgb, smooth
from insect import Insect
from kit import Atlas, Blob, Loft, limb

FRONT = Atlas({"leg": (0, 0, 176, 512), "chest": (176, 0, 240, 264), "fang": (176, 264, 96, 248), "palp": (272, 264, 80, 248), "eye": (416, 0, 64, 64)})
REAR = Atlas({"abdomen": (0, 0, 512, 416), "spinner": (0, 416, 128, 96)})

# (knee, foot) in the game's order (k_widow), y up, and where the leg meets the body
LEGS = [((113, 29, -132), (185, -80, -299), (24, -52, -22)), ((102, 30, -32), (265, -80, -81), (27, -51, -10)), ((82, 30, 44), (233, -80, 147), (27, -51, 6)),
        ((70, 48, 148), (113, -80, 303), (22, -52, 22)), ((-110, 29, -120), (-187, -75, -295), (-24, -52, -22)), ((-92, 30, -32), (-263, -81, -81), (-27, -51, -10)),
        ((-77, 29, 51), (-235, -78, 145), (-27, -51, 6)), ((-68, 47, 148), (-112, -77, 303), (-22, -52, 22))]
LIMB = [(0.0, 6), (0.10, 7.5), (0.17, 5), (0.45, 6, 0, 3), (0.80, 6.4, 0, 4), (0.93, 8.2, 0, 2), (1.0, 8.8), (1.10, 6.8), (1.18, 6.6), (1.36, 7.4), (1.52, 5), (1.56, 4.2),
        (1.8, 4), (1.86, 3.2), (1.97, 2.6), (2.0, 1.2)]


def leg_detail(s, t):
    bristles = np.maximum(0, np.cos(s * 2 * np.pi * 26)) ** 4 * bump(np.minimum(t, 1 - t), 0.27, 0.07) * smooth(0.5, 0.56, s)
    return -2.0 * bump(s, 0.085, 0.01) - 1.8 * bump(s, 0.40, 0.012) - 2.0 * bump(s, 0.505, 0.012) - 1.4 * bump(s, 0.715, 0.01) - 1.2 * bump(s, 0.89, 0.01) + 1.3 * bristles


def chest_shape(s, t, x, y):
    pit = bump(s, 0.40, 0.16) * bump(np.minimum(t, 1 - t), 0.5, 0.12)
    return x, y - 5 * pit


def chest_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    rays = np.maximum(0, np.cos((s - 0.40 + 0.22 * (h - 0.9)) * 2 * np.pi * 6)) ** 6 * smooth(0.98, 0.8, h) * smooth(0.45, 0.55, h) * smooth(0.12, 0.2, s) * smooth(0.7, 0.62, s)
    return -1.7 * rays - 2.2 * bump(s + 0.16 * (h - 1), 0.68, 0.025) * smooth(0.55, 0.65, h)


def abdomen_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    dents = 0
    for a, b in ((0.32, 0.86), (0.46, 0.84), (0.60, 0.84)):
        dents = dents + bump(np.hypot((s - a) * 1.6, h - b), 0, 0.05)
    return -2.2 * dents


def make():
    front = [
        Loft("chest", [(0, -56, -50, 0, 0, 0), (0, -56, -48, 12, 9, 8), (0, -55, -38, 25, 17, 14), (0, -54, -20, 34, 24, 18), (0, -54, 2, 36, 27, 19), (0, -54, 24, 31, 26, 18),
                       (0, -54, 40, 24, 23, 16, 0.85, 0.95), (0, -56, 51, 17, 16, 12, 0.85, 1), (0, -58, 57, 0, 0, 0)],
             straight=(0, 0, 1), shape=chest_shape, detail=chest_detail, sides=(6, 48), share=1.3)]
    for i, (knee, foot, body) in enumerate(LEGS):
        front.append(limb(f"leg.{i}", body, knee, foot, LIMB, (2 * i, 2 * i + 1), skin="leg", detail=leg_detail, flat=(True, False), sides=(3, 14), share=2.6))
    for i, x in enumerate((1, -1)):
        front += [
            Loft(f"fang.{i}", [(x * 8, -56, 46, 7, 7, 7), (x * 10, -60, 58, 8, 8, 8), (x * 10, -68, 64, 6.5, 6, 6), (x * 8, -76, 63, 3, 3, 3), (x * 5, -79, 58, 1, 1, 1)],
                 skin="fang", up=(0, 0.6, 0.8), flat=(True, True), sides=(3, 14), share=2),
            Loft(f"palp.{i}", [(x * 14, -57, 42, 5, 5, 5), (x * 16, -47, 62, 5, 5, 5), (x * 16, -45, 76, 5.5, 5.5, 5.5), (x * 14, -54, 90, 5, 5, 5), (x * 12, -63, 100, 3, 3, 3)],
                 skin="palp", up=(0, 0.8, 0.6), flat=(True, True), sides=(3, 12), share=2),
            Blob(f"eye.{i}", (x * 6, -41, 47), (0, 0, 5), (0, 5, 0), (x * 5, 0, 0), skin="eye", least=1200, sides=(4, 14), share=2),
            Blob(f"eye2.{i}", (x * 15, -40, 42), (0, 0, 4.4), (0, 4.4, 0), (x * 4.4, 0, 0), skin="eye", least=1200, sides=(4, 14), share=2),
        ]
    rear = [
        Loft("abdomen", [(0, -44, -37, 0, 0, 0), (0, -42, -39, 20, 16, 14), (0, -33, -47, 45, 37, 32), (0, -20, -63, 66, 57, 48), (0, -11, -86, 79, 71, 58), (0, -6, -112, 84, 74, 66),
                         (0, -6, -138, 80, 71, 66), (0, -10, -164, 68, 61, 60), (0, -17, -190, 49, 45, 50), (0, -27, -210, 28, 26, 33), (0, -34, -221, 12, 11, 15), (0, -37, -225, 0, 0, 0)],
             straight=(0, 0, -1), detail=abdomen_detail, sides=(8, 72), belly=(13 / 32, 0.2)),
        Loft("spinner", [(0, -52, -196, 14, 12, 12), (0, -58, -210, 10, 8, 8), (0, -62, -222, 5, 4, 4), (0, -63, -226, 0, 0, 0)], flat=(True, False), least=1200, sides=(4, 16), share=0.6),
    ]
    return [Insect(0x4A, "black widow, legs", front, FRONT, {"leg": leg, "chest": chest, "fang": fang, "palp": palp, "eye": eye}, handles=16, share=0.74),
            Insect(0x60, "black widow, abdomen", rear, REAR, {"abdomen": abdomen, "spinner": spinner}, handles=0, share=0.26)]


# ------------------------------------------------------------------------------- colours

BLACK, COAL, SHEEN, RED, DARK = rgb(14, 14, 16), rgb(30, 30, 33), rgb(104, 106, 142), rgb(206, 4, 4), rgb(52, 2, 4)


def leg(k):
    colour = mix(rgb(130, 3, 3), rgb(170, 10, 8), bump(k.h, 0.8, 0.2))
    colour = mix(colour, DARK, smooth(0.52, 0.2, k.h))
    colour = mix(colour, rgb(255, 96, 80), bump(k.h, 0.80, 0.13) * (bump(k.s, 0.29, 0.1) + bump(k.s, 0.62, 0.09) + 0.5 * bump(k.s, 0.8, 0.08)) * 0.5)
    for at, wide in ((0.085, 0.018), (0.40, 0.014), (0.505, 0.018), (0.715, 0.016), (0.89, 0.014)):      # black joints
        colour = mix(colour, rgb(26, 4, 6), bump(k.s, at, wide * 1.6) * 0.92)
    colour = mix(colour, rgb(40, 4, 6), smooth(0.93, 0.99, k.s) + smooth(0.06, 0.02, k.s))
    hairs = smooth(0.62, 0.85, noise(np.stack([k.s * 150, k.h * 9, 0 * k.s], -1), 1.0, 9))
    return finish(k, mix(colour, rgb(50, 4, 6), hairs * 0.35))


def chest(k):
    colour = mix(COAL, BLACK, cloud(k.p, 14, 3) * 0.6)
    colour = mix(colour, rgb(92, 92, 100), bump(k.h, 0.88, 0.2) * bump(k.s, 0.55, 0.14) * 0.6)
    colour = mix(colour, SHEEN * 0.7, bump(k.h, 0.72, 0.22) * bump(k.s, 0.3, 0.2) * 0.45)
    colour = mix(colour, rgb(92, 12, 12), smooth(0.36, 0.2, k.h) * 0.55)
    x, y = np.abs(k.p[..., 0]), k.p[..., 1]
    for a, b, r in ((6, -41, 5.5), (15, -40, 5.0), (8, -48, 3.6), (17, -47, 3.4)):                    # the eyes, also for the far levels
        d = np.hypot(x - a, y - b)
        front = smooth(0.72, 0.80, k.s)
        colour = mix(colour, rgb(90, 0, 0), bump(d, 0, r * 1.7) * front * 0.8)
        colour = mix(colour, rgb(250, 24, 16), smooth(r, r * 0.6, d) * front)
        colour = mix(colour, rgb(255, 190, 170), smooth(r * 0.4, r * 0.15, np.hypot(x - a + 1, y - b - 1.4)) * front)
    return finish(k, colour, 1.3)


def abdomen(k):
    colour = mix(COAL * 0.85, BLACK, cloud(k.p, 30, 3) * 0.7)
    colour = mix(colour, SHEEN * 0.70, bump(np.hypot((k.s - 0.27) * 1.5, (k.h - 1.0) * 0.9), 0, 0.42) ** 1.3 * 0.85)     # the blue shine of the original
    colour = mix(colour, rgb(66, 62, 74), bump(k.h, 0.62, 0.12) * bump(k.s, 0.42, 0.28) * 0.5)
    # The hourglass, at the place and size of the original's: from the top of the back down its rear.
    x, down = np.abs(k.p[..., 0]), k.s
    half = np.interp(down, (0.615, 0.635, 0.705, 0.73, 0.76, 0.845, 0.875), (40, 40, 13, 11, 14, 31, 29))
    inside = smooth(1.6, -1.6, x - half) * smooth(0.609, 0.619, down) * smooth(0.882, 0.870, down) * smooth(0.5, 0.6, k.h)
    edge = bump(x - half, 0, 5) * smooth(0.601, 0.616, down) * smooth(0.89, 0.875, down)
    colour = mix(colour, rgb(60, 0, 2), edge * 0.8)
    red = mix(rgb(255, 40, 34), rgb(200, 6, 6), smooth(0.60, 0.84, down))
    colour = mix(colour, red * (0.92 + 0.16 * noise(k.p, 7, 5))[..., None], inside)
    near = noise(np.stack([k.s * 150, k.h * 170, 0 * k.s], -1), 1.0, 8)
    colour = colour + rgb(70, 64, 70) * (smooth(0.74, 0.92, near) * 0.30 * smooth(0.3, 0.6, k.h) * (1 - inside))[..., None]    # short hairs
    return finish(k, colour, 1.3)


def spinner(k):
    return finish(k, mix(rgb(44, 20, 20), rgb(90, 50, 44), bump(k.h, 0.8, 0.3)))


def fang(k):
    colour = ramp(k.s, (0, COAL), (0.4, rgb(60, 56, 60)), (0.55, rgb(110, 16, 14)), (0.75, rgb(60, 6, 8)), (1, rgb(14, 6, 8)))
    return finish(k, mix(colour, rgb(150, 130, 134), bump(k.h, 0.8, 0.18) * bump(k.s, 0.3, 0.2) * 0.6))


def palp(k):
    colour = mix(rgb(38, 33, 36), rgb(92, 80, 84), bump(k.h, 0.8, 0.22) * 0.8)
    for at in (0.3, 0.55, 0.8):
        colour = mix(colour, BLACK, bump(k.s, at, 0.04) * 0.9)
    return finish(k, mix(colour, colour * 0.4, smooth(0.5, 0.15, k.h)))


def eye(k):
    colour = mix(rgb(220, 14, 10), rgb(80, 0, 0), smooth(0.6, 0.25, k.h))
    return finish(k, mix(colour, rgb(255, 210, 196), bump(np.hypot(k.s - 0.65, k.h - 0.78), 0, 0.2)))
