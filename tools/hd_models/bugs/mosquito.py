"""The mosquito, model 49: amber body in scaled rings, violet eyes, long yellow legs, two veined wings that the game beats."""
import numpy as np

import ink
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth, stroke
from insect import Insect
from kit import Atlas, Blob, Loft, Sheet

ATLAS = Atlas({"wing": (0, 0, 176, 400), "abdomen": (176, 0, 136, 400), "chest": (312, 0, 136, 168), "eye": (312, 168, 104, 104), "head": (312, 272, 104, 128),
               "leg": (448, 0, 32, 512), "needle": (480, 0, 32, 256), "feeler": (480, 256, 32, 256), "palp": (416, 168, 32, 232), "knob": (0, 400, 64, 64)})

# The legs of the original, joint by joint: body, knee, shin, ankle, toe; right side front to back, then left.
RIGHT = [((22, -14, 2), (72, 66, 17), (88, -46, 62), (100, -85, 102), (112, -104, 155)),
         ((24, -14, -22), (82, 65, -43), (133, -46, -83), (168, -83, -118), (214, -104, -182)),
         ((21, -4, -50), (64, 60, -91), (106, -41, -182), (121, -86, -232), (172, -106, -290))]
# Wing corners, right side: front root, front tip (outer handle), rear root, rear tip (inner handle).
FRONT_ROOT, FRONT_TIP, REAR_ROOT, REAR_TIP = (np.array(p, float) for p in ((28, 23, 9), (207, 143, 32), (8, 50, -37), (156.5, 157, -48)))


def leg(name, side, joints):
    j = [np.array((side * x, y, z), float) for x, y, z in joints]
    rows = []
    for a, b, f, r in ((0, 1, 0.0, 4.8), (0, 1, 0.14, 5), (0, 1, 0.30, 3.8), (0, 1, 0.72, 4.2), (0, 1, 0.95, 4.8), (1, 2, 0.03, 4.4), (1, 2, 0.12, 3.6), (1, 2, 0.88, 3.5), (2, 3, 0.02, 4.0),
                       (2, 3, 0.2, 3.2), (2, 3, 0.95, 3.1), (3, 4, 0.15, 3.0), (3, 4, 0.85, 2.6), (3, 4, 1.0, 1.2)):
        rows.append((*(j[a] + (j[b] - j[a]) * f), r, r, r))
    return Loft(name, rows, skin="leg", up=(side * 0.3, 0.9, 0.2), flat=(True, True), sides=(3, 10), share=4)


def wing_edge(u):
    """(rear, front) edge of the wing at u, 0..1 across its sheet: narrow at the root, a round tip."""
    tip = np.clip((np.asarray(u, float) - 0.76) / 0.235, 0, 1)
    round_off = 1 - np.sqrt(np.maximum(1 - tip ** 2.4, 0))
    return 0.02 + 0.72 * (1 - smooth(0.0, 0.30, u)) + 0.42 * round_off, 0.985 - 0.10 * (1 - smooth(0.0, 0.12, u)) - 0.545 * round_off


def wing(side):
    """A sheet between the original's four corners, a little arched; its texture holds the outline."""
    def form(u, v):
        a, b = np.asarray(u, float)[..., None], np.asarray(v, float)[..., None]
        p = (REAR_ROOT * (1 - a) + REAR_TIP * a) * (1 - b) + (FRONT_ROOT * (1 - a) + FRONT_TIP * a) * b
        p = p + np.array((-0.35, 0.9, 0.1)) * (10 * np.sin(np.pi * b) * np.sin(np.pi * np.clip(a, 0, 1)))
        return p * (side, 1, 1)

    def weights(p, s, uv):
        u, v = uv[:, 1], uv[:, 0]
        return np.tile((0, 2) if side > 0 else (1, 3), (len(p), 1)), np.stack([u * v, u * (1 - v)], 1)
    return Sheet(f"wing.{side}", form, {12000: (24, 10), 1200: (6, 3), 600: (4, 2), 300: (2, 1)}, skin="wing", weights=weights)


def abdomen_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    f = s * 7.6 + 0.12
    ring = f % 1
    return 2.0 * smooth(0.0, 0.85, ring) * smooth(1.0, 0.93, ring) - 1.6 * bump(h, 0.40, 0.05)


def make():
    parts = [
        Loft("abdomen", [(0, 13, -38, 18, 15, 14), (0, 13, -56, 21, 16, 16), (0, 13, -80, 21, 16, 16), (0, 12.5, -130, 19, 15.5, 15), (0, 12, -180, 17, 14.5, 14), (0, 12, -215, 15, 13, 13),
                         (0, 12, -236, 11, 9, 9), (0, 12, -250, 5, 4, 4), (0, 12, -255, 0, 0, 0)],
             straight=(0, 0, -1), flat=(True, False), detail=abdomen_detail, sides=(4, 40)),
        Loft("chest", [(0, 11, 38, 0, 0, 0), (0, 12, 35, 10, 10, 9), (0, 14, 22, 23, 22, 22), (0, 15, 4, 30, 32, 32), (0, 16, -16, 29, 31, 32), (0, 14, -34, 25, 23, 24), (0, 13, -48, 17, 13, 14), (0, 13, -56, 0, 0, 0)],
             straight=(0, 0, -1), sides=(5, 48), detail=lambda s, t: -1.2 * bump(np.abs(4 * np.minimum(t, 1 - t) - 1.66), 0, 0.06) * bump(s, 0.45, 0.3)),
        Loft("head", [(0, 12, 26, 6, 6, 6), (0, 10, 36, 7, 7, 7), (0, 10, 44, 13, 15, 13), (0, 8, 58, 14, 17, 15), (0, 2, 71, 10, 11, 9), (0, -5, 80, 5, 5, 5)], straight=(0, -0.2, 0.98), flat=(True, True), sides=(4, 24)),
        Loft("needle", [(0, -6, 76, 4.6, 4.6, 4.6), (0, -17, 88, 3.6, 3.6, 3.6), (0, -32, 104, 3, 3, 3), (0, -40, 113, 3.2, 3.2, 3.2), (0, -45, 118, 0.8, 0.8, 0.8)], flat=(True, True), sides=(3, 10), share=4),
    ]
    for i, side in enumerate((1, -1)):
        parts += [leg(f"leg.{3 * i + k}", side, joints) for k, joints in enumerate(RIGHT)]
        parts += [
            Blob(f"eye.{i}", (side * 10.5, 10, 57), (0, -4, 16), (side * -2, 18, 3), (side * 11.5, 1, 0), skin="eye", sides=(6, 32), share=5),
            Loft(f"feeler.{i}", [(side * 6, 4, 72, 4.5, 4.5, 4.5), (side * 8, 5, 77, 4, 4, 4), (side * 11, 5, 84, 1.8, 1.8, 1.8), (side * 20, 2, 104, 1.6, 1.6, 1.6), (side * 28, -6, 124, 1.0, 1.0, 1.0)],
                 skin="feeler", least=1200, flat=(True, True), sides=(3, 6), share=4),
            Loft(f"palp.{i}", [(side * 5, -5, 74, 2.6, 2.6, 2.6), (side * 8, -11, 84, 2.4, 2.4, 2.4), (side * 9, -19, 94, 2.6, 2.6, 2.6), (side * 8, -24, 99, 1, 1, 1)], skin="palp", least=1200, flat=(True, True),
                 sides=(3, 8), share=4),
            Loft(f"knob.{i}", [(side * 20, 24, -28, 1.8, 1.8, 1.8), (side * 32, 29, -36, 1.8, 1.8, 1.8), (side * 37, 30, -39, 4, 4, 4), (side * 42, 31, -42, 1, 1, 1)], skin="knob", least=1200, flat=(True, True),
                 sides=(3, 10), share=3),
        ]
    return Insect(0x49, "mosquito", parts, ATLAS, {"wing": wing_skin, "abdomen": abdomen, "chest": chest, "eye": eye, "head": head, "leg": leg_skin, "needle": needle, "feeler": feeler, "palp": feeler, "knob": knob},
                  handles=4, sheets=[wing(1), wing(-1)])


# ------------------------------------------------------------------------------- colours

LIGHT = 0.62                # the round forms catch more light than the original's flat ones


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


AMBER, UMBER, GOLD, BARK = rgb(118, 64, 12), rgb(58, 30, 8), rgb(176, 100, 26), rgb(34, 20, 10)

# Veins as curves in (u along, v from the rear edge 0 to the front edge 1), with their width at the root and at the tip.
VEINS = [([(0, 0.93), (0.5, 0.975), (0.85, 0.97), (1.0, 0.72)], 0.034, 0.016), ([(0, 0.86), (0.3, 0.90), (0.62, 0.955)], 0.020, 0.010),
         ([(0, 0.80), (0.35, 0.82), (0.75, 0.86), (0.93, 0.90)], 0.022, 0.010), ([(0.27, 0.80), (0.45, 0.72), (0.66, 0.70), (0.97, 0.76)], 0.013, 0.009),
         ([(0.62, 0.70), (0.76, 0.62), (0.985, 0.58)], 0.011, 0.008), ([(0.40, 0.735), (0.55, 0.60), (0.75, 0.50), (0.985, 0.44)], 0.012, 0.008),
         ([(0, 0.70), (0.30, 0.60), (0.52, 0.45), (0.72, 0.36), (0.95, 0.30)], 0.017, 0.008), ([(0.62, 0.40), (0.76, 0.25), (0.88, 0.16)], 0.010, 0.007),
         ([(0, 0.60), (0.25, 0.42), (0.42, 0.24), (0.58, 0.05)], 0.015, 0.008), ([(0.34, 0.33), (0.52, 0.24), (0.72, 0.06)], 0.010, 0.007),
         ([(0, 0.48), (0.16, 0.30), (0.28, 0.06)], 0.012, 0.007), ([(0.40, 0.735), (0.41, 0.53)], 0.009, 0.009), ([(0.55, 0.60), (0.56, 0.43)], 0.008, 0.008)]


def wing_skin(u, v):
    rear, front = wing_edge(u)
    veins, warm = np.zeros(u.shape), np.zeros(u.shape)
    for points, root, tip in VEINS:
        at = [wing_edge(a) for a, _ in points]
        d, along = stroke(u * 2.1, v, [(a * 2.1, r + (f - r) * b) for (a, b), (r, f) in zip(points, at)])
        w = 0.72 * (root + (tip - root) * along)
        veins = np.maximum(veins, smooth(w * 1.3, w * 0.5, d) * (1 - 0.25 * along))
        warm = np.maximum(warm, smooth(w * 4, w, d))
    slope = np.minimum(np.minimum(v - rear, front - v), (0.997 - u) * 1.8)
    fringe = noise(np.stack([u * 210, v * 80, 0 * u], -1), 1.0, 3)
    inside = smooth(-0.006, 0.006, slope - 0.006 * fringe)
    rim = bump(slope, 0.012, 0.014) * (0.5 + 0.5 * fringe)
    line = mix(rgb(150, 152, 108), rgb(226, 222, 152), smooth(0.55, 0.0, u))
    veil = mix(rgb(134, 140, 126), rgb(170, 166, 190), cloud(np.stack([u * 9, v * 4, 0 * u], -1), 1.0, 2))
    veil = mix(veil, rgb(158, 178, 160), bump((u * 1.7 + v * 0.9) % 0.6, 0.3, 0.22) * 0.5)                     # a hint of sheen
    veil = veil * (0.78 + 0.22 * smooth(0.0, 0.10, slope))[..., None]
    colour = mix(mix(veil, line * 0.55, warm * 0.6), line, np.maximum(veins, rim * 0.8))
    cover = inside * np.maximum(0.46, np.maximum(veins, rim * 0.9))                                             # below a half: not drawn solid
    return np.dstack([colour, cover])


def abdomen(k):
    f = k.s * 7.6 + 0.12
    ring = f % 1
    colour = ramp(ring, (0.0, UMBER), (0.25, AMBER), (0.7, GOLD), (0.86, rgb(190, 128, 56)), (0.93, UMBER), (1.0, BARK))
    colour = mix(colour, rgb(110, 60, 16), smooth(0.7, 0.42, k.h) * 0.6)
    colour = mix(colour, BARK, smooth(0.42, 0.22, k.h) * 0.75)
    colour = mix(colour, BARK, bump(k.h, 1.0, 0.07) * 0.55 * smooth(0.95, 0.6, ring))
    near, _ = cells(k.s * 70, k.h * 16, 6)                                                                      # scales
    colour = colour * (1.10 - 0.42 * smooth(0.25, 0.6, near))[..., None]
    return finish(k, colour)


def chest(k):
    colour = mix(AMBER, rgb(116, 60, 14), cloud(k.p, 12, 3))
    colour = mix(colour, rgb(255, 170, 60), bump(np.hypot((k.s - 0.40) * 1.1, k.h - 1.0), 0, 0.36) * 0.75)
    for at, wide in ((1.0, 0.035), (0.84, 0.03)):
        colour = mix(colour, BARK, bump(k.h, at, wide) * bump(k.s, 0.42, 0.34) * 0.75)
    colour = mix(colour, rgb(226, 206, 160), bump(k.h, 0.50, 0.05) * bump(k.s, 0.42, 0.3) * noise(k.p, 4, 5) * 0.8)
    colour = mix(colour, BARK, smooth(0.44, 0.2, k.h) * 0.8)
    hairs = smooth(0.66, 0.88, noise(np.stack([k.s * 26, k.h * 60, 0 * k.s], -1), 1.0, 5))
    return finish(k, mix(colour, rgb(60, 34, 12), hairs * 0.4))


def eye(k):
    near, second = cells(k.s * 17, k.h * 14, 4)
    facets = smooth(0.03, 0.4, second - near)
    colour = ramp(k.h, (0, rgb(30, 20, 74)), (0.4, rgb(70, 54, 170)), (0.75, rgb(108, 94, 226)), (1, rgb(136, 124, 244)))
    colour = colour * (0.62 + 0.42 * facets)[..., None]
    colour = mix(colour, rgb(236, 236, 255), bump(np.hypot(k.s - 0.60, (k.h - 0.76) * 0.9), 0, 0.13) * 0.9)
    return finish(k, colour)


def head(k):
    colour = mix(rgb(44, 38, 22), rgb(96, 82, 56), noise(k.p, 3, 4) * smooth(0.3, 0.8, k.h))
    return finish(k, mix(colour, rgb(150, 140, 160), bump(k.h, 1.0, 0.12) * 0.4))


def leg_skin(k):
    colour = ramp(k.s, (0, rgb(150, 78, 20)), (0.16, rgb(188, 186, 78)), (0.55, rgb(166, 170, 30)), (0.78, rgb(158, 126, 16)), (1, rgb(112, 64, 10)))
    for at in (0.265, 0.60, 0.775):
        colour = mix(colour, rgb(236, 226, 170), bump(k.s, at + 0.022, 0.016) * 0.8)                            # pale bands past each dark joint
        colour = mix(colour, rgb(46, 34, 8), bump(k.s, at, 0.02) * 0.9)
    for at in (0.85, 0.91, 0.96):
        colour = mix(colour, rgb(50, 32, 8), bump(k.s, at, 0.012) * 0.7)
    return finish(k, mix(colour, colour * 0.5, smooth(0.5, 0.1, k.h)))


def needle(k):
    colour = ramp(k.s, (0, rgb(80, 74, 30)), (0.45, rgb(60, 56, 16)), (0.5, rgb(170, 160, 90)), (0.6, rgb(64, 58, 16)), (1, rgb(30, 24, 10)))
    return finish(k, mix(colour, colour * 0.5, smooth(0.5, 0.1, k.h)))


def feeler(k):
    colour = ramp(k.s, (0, rgb(130, 84, 26)), (0.15, rgb(150, 110, 50)), (0.25, rgb(74, 60, 26)), (1, rgb(50, 40, 18)))
    return finish(k, colour * (0.8 + 0.3 * np.cos(k.s * 2 * np.pi * 12))[..., None])


def knob(k):
    return finish(k, ramp(k.s, (0, rgb(120, 96, 50)), (0.5, rgb(190, 176, 120)), (1, rgb(150, 120, 70))))
