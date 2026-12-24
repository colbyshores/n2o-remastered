"""The fly, model 48: a greenbottle. Polished green metal, raspberry eyes, a silver face, bristles, two wings the game beats."""
import numpy as np

import ink
from bugs.wasp import Ridged, ridged
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth, stroke
from kit import Atlas, Blob, Loft, Sheet

ATLAS = Atlas({"wing": (0, 0, 184, 384), "abdomen": (184, 0, 144, 256), "chest": (184, 256, 144, 256), "head": (328, 0, 112, 216), "eye": (328, 216, 112, 168), "leg": (440, 0, 48, 400),
               "shield": (328, 384, 112, 128), "feeler": (488, 0, 24, 128), "bristle": (488, 128, 24, 128), "trunk": (440, 400, 72, 112), "scale": (0, 384, 88, 88)})

# body, knee, foot; left side front to back, then right
LEGS = [((-34, 25, 14), (-86, 34, 57), (-136, -80, 114)), ((-37, 25, -22), (-102, 34, 0), (-169, -80, 36)), ((-29, 25, -54), (-72, 34, -99), (-120, -80, -157)),
        ((40, 25, 16), (85, 34, 54), (132, -80, 112)), ((38, 25, -22), (99, 34, 5), (165, -79, 48)), ((30, 25, -52), (71, 34, -98), (110, -80, -164))]
# Wing corners: front root, front tip (outer handle), rear root, rear tip (inner handle); right, left.
WINGS = {1: ((30, 54, 55), (271, 120, 69), (30, 64, -55), (207, 156, -69)), -1: ((-30, 54, 55), (-281, 120, 69), (-30, 64, -55), (-209, 156, -69))}


def leg(name, hip, knee, foot):
    j = [np.array(p, float) for p in (hip, knee, foot)]
    out = np.array((np.sign(hip[0]), 0, 0.0))
    ahead = np.array((0, 0, np.sign(foot[2] - knee[2]))) * 0.4 + out
    rows = []
    for a, q, r, off, down in ((0, 0.0, 7, 0, 0), (0, 0.14, 8.5, 0, 0), (0, 0.27, 5.5, 0, 0), (0, 0.55, 7.5, 0, 2), (0, 0.85, 7, 0, 2), (0, 0.98, 5.8, 0, 0), (1, 0.05, 5.2, 1, 0), (1, 0.28, 6.2, 3, 0), (1, 0.52, 5.4, 2, 0),
                               (1, 0.56, 3.8, 1, 0), (1, 0.75, 4.2, 0, 0), (1, 0.93, 3.8, 0, 0), (1, 0.975, 3.6, 3, 0), (1, 0.985, 1.4, 11, 0)):
        rows.append((*(j[a] + (j[a + 1] - j[a]) * q + ahead * off + (0, down, 0)), r, r, r))
    return Loft(name, rows, skin="leg", up=(0, 0.95, 0.3 * np.sign(hip[2] - foot[2] + 1e-3)), flat=(True, True), sides=(3, 14), share=3, detail=leg_detail)


RINGS = (0.735, 0.785, 0.835, 0.885, 0.93)


def leg_detail(s, t):
    spines = np.maximum(0, np.cos(s * 2 * np.pi * 26)) ** 5 * smooth(0.18, 0.24, s) * smooth(0.97, 0.94, s) * bump(np.abs(np.minimum(t, 1 - t) - 0.12), 0.0, 0.10)
    return 3.2 * spines - 1.2 * sum(bump(s, at, 0.012) for at in RINGS) - 1.3 * bump(s, 0.13, 0.014) - 1.5 * bump(s, 0.415, 0.014)


PLATES = (0.40, 0.605, 0.79)                               # where the tail's plates end


def tail_detail(s, t):
    out = 0.0
    for e in PLATES:
        out = out + 2.4 * np.where(s < e, smooth(e - 0.12, e - 0.006, s), smooth(e + 0.014, e, s))
    return out - 1.4 * bump(2 * np.minimum(t, 1 - t), 0.40, 0.05) * bump(s, 0.5, 0.35)


def chest_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return (-2.6 * bump(s - 0.05 * (1 - h), 0.44, 0.022) * smooth(0.45, 0.55, h) - 1.8 * bump(h, 0.55, 0.035) * bump(s, 0.48, 0.32) - 1.6 * bump(s + 0.12 * (h - 0.5), 0.52, 0.02) * smooth(0.5, 0.42, h)
            + 1.0 * bump(np.abs(h - 0.80), 0, 0.04) * bump(s, 0.5, 0.4))


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -2.4 * bump(np.abs(h - 0.86), 0, 0.03) * smooth(0.32, 0.40, s) * smooth(0.72, 0.66, s) - 1.6 * bump(h, 1.0, 0.05) * smooth(0.30, 0.24, s)


def wing_edge(u):
    """(rear, front) edge at u, 0..1 along the sheet: a lobe at the root, then one broad blade with a round tip."""
    u = np.asarray(u, float)
    tip = np.clip((u - 0.58) / 0.405, 0, 1)
    ro = 1 - np.sqrt(np.maximum(1 - tip ** 2.3, 0))
    rear = np.interp(u, (0, 0.03, 0.08, 0.13, 0.17, 0.19, 0.21, 0.25, 0.33, 0.45, 0.60, 1), (0.56, 0.34, 0.17, 0.10, 0.10, 0.145, 0.11, 0.045, 0.012, 0.004, 0.012, 0.03)) + 0.56 * ro
    return rear, 0.80 + 0.185 * smooth(0.0, 0.14, u) - 0.39 * ro ** 1.25


def wing(side):
    """A sheet between the original's four corners, a little arched; its texture holds the outline."""
    front_root, front_tip, rear_root, rear_tip = (np.array(p, float) for p in WINGS[side])

    def form(u, v):
        a, b = np.asarray(u, float)[..., None], np.asarray(v, float)[..., None]
        p = (rear_root * (1 - a) + rear_tip * a) * (1 - b) + (front_root * (1 - a) + front_tip * a) * b
        return p + np.array((-0.3 * side, 0.9, 0.2)) * (10 * np.sin(np.pi * b) * np.sin(np.pi * np.clip(a, 0, 1)))

    def weights(p, s, uv):
        u, v = uv[:, 1], uv[:, 0]
        return np.tile((0, 2) if side > 0 else (1, 3), (len(p), 1)), np.stack([u * v, u * (1 - v)], 1)
    return Sheet(f"wing.{side}", form, {12000: (24, 10), 1200: (6, 3), 600: (4, 2), 300: (2, 1)}, skin="wing", weights=weights)


def make():
    parts = [
        Loft("abdomen", [(0, 38, -48, 14, 12, 12), (0, 43, -62, 30, 24, 22), (0, 50, -78, 50, 40, 34), (0, 57, -98, 60, 45, 41), (0, 65, -122, 62, 43, 43), (0, 70, -146, 56, 37, 37), (0, 71, -168, 42, 27, 27),
                         (0, 69, -186, 25, 16, 16), (0, 66, -198, 11, 7, 7), (0, 65, -204, 0, 0, 0)],
             flat=(True, False), detail=tail_detail, sides=(6, 56), belly=(13 / 32, 0.22), share=1.2),
        ridged(Loft("chest", [(0, 10, 90, 18, 16, 14), (0, 14, 80, 31, 28, 23), (0, 16, 66, 38, 32, 27), (0, 21, 40, 45, 38, 32), (0, 25, 14, 48, 42, 35), (0, 29, -14, 46, 36, 33), (0, 34, -36, 38, 27, 26),
                              (0, 38, -52, 28, 18, 20), (0, 40, -66, 18, 14, 16)],
                    straight=(0, 0, -1), flat=(True, True), detail=chest_detail, sides=(6, 52), belly=(13 / 32, 0.2))),
        Blob("shield", (0, 47, -45), (0, -4, -20), (0, 14, -3), (25, 0, 0), skin="shield", sides=(5, 32), share=1.5),
        ridged(Loft("head", [(0, 46, 82, 0, 0, 0), (0, 43, 84, 18, 14, 14), (0, 32, 88, 32, 22, 24), (0, 14, 92, 38, 34, 32), (0, -5, 93, 38, 34, 30), (0, -24, 92, 34, 31, 26), (0, -42, 93, 24, 20, 17),
                             (0, -54, 92, 13, 9, 9), (0, -59, 91, 0, 0, 0)], straight=(0, -1, 0), up=(0, 0, 1), detail=head_detail, sides=(6, 44), belly=(12 / 32, 0.2))),
        Loft("trunk", [(0, -44, 97, 9, 9, 9), (0, -56, 98, 7, 7, 7), (0, -63, 100, 9, 9, 8), (0, -68, 101, 12, 11, 9), (0, -71, 101, 8, 7, 6), (0, -72, 101, 0, 0, 0)], up=(0, 0, 1), flat=(True, False), least=12000, sides=(4, 20), share=2),
    ]
    for i, joints in enumerate(LEGS):
        parts.append(leg(f"leg.{i}", *joints))
    for i, x in enumerate((1, -1)):
        parts += [
            Blob(f"eye.{i}", (x * 30, 12, 93), (x * -4, -36, -3), (x * 5, -2, 31), (x * 26, -3, -5), skin="eye", sides=(6, 40), share=2),
            Loft(f"feeler.{i}", [(x * 5, 16, 122, 3.6, 3.6, 3.6), (x * 6, 10, 130, 4.8, 4.8, 4.8), (x * 6.5, -2, 133, 5.2, 5.2, 5.2), (x * 6, -9, 132, 2.4, 2.4, 2.4)], skin="feeler", up=(0, 0, 1), least=1200, flat=(True, True),
                 sides=(3, 12), share=3),
            Loft(f"bristle.{i}", [(x * 4, 12, 126, 2.6, 2.6, 2.6), (x * 7, 21, 138, 2.4, 2.4, 2.4), (x * 9.5, 28, 147, 1.2, 1.2, 1.2)], skin="bristle", least=600, flat=(True, True), sides=(3, 6), share=3),
            Loft(f"scale.{i}", [(x * 28, 50, -40, 5, 3, 3), (x * 38, 52, -48, 12, 3.5, 3.5), (x * 46, 52, -57, 11, 3, 3), (x * 50, 51, -65, 3, 1.5, 1.5)], skin="scale", least=12000, up=(0, 1, 0), flat=(True, True), sides=(4, 16), share=1.5),
        ]
    return Ridged(0x48, "fly", parts, ATLAS, {"wing": wing_skin, "abdomen": abdomen, "chest": chest, "shield": shield, "head": head, "trunk": trunk, "eye": eye, "leg": leg_skin, "feeler": feeler, "bristle": bristle, "scale": scale},
                  handles=4, sheets=[wing(1), wing(-1)])


# ------------------------------------------------------------------------------- colours: the original's own

LIGHT = 0.64                # the round forms catch more light than the original's flat ones
NIGHT, FOREST, GREEN, LEAF, LIME, PALE = rgb(4, 14, 8), rgb(10, 42, 12), rgb(18, 80, 14), rgb(72, 116, 16), rgb(136, 156, 28), rgb(180, 206, 126)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def metal(x):
    """The original's green from black to its white shine, for x 0..1."""
    return ramp(x, (0, NIGHT), (0.2, FOREST), (0.42, GREEN), (0.62, LEAF), (0.80, LIME), (0.94, PALE), (1, rgb(196, 214, 158)))


def spot(k, along, up, long, wide):
    d = np.hypot((k.s - along) / long, (k.h - up) / wide)
    return smooth(1.0, 0.0, d)


def polish(k, x):
    """Grain and a breath of blue where the metal turns away."""
    x = x + 0.10 * (cloud(k.p, 9, 5) - 0.5) + 0.05 * (noise(np.stack([k.s * 120, k.h * 90, 0 * k.s], -1), 1.0, 8) - 0.5)
    return mix(metal(np.clip(x, 0, 1)), rgb(12, 96, 88), bump(k.h, 0.60, 0.16) * smooth(0.6, 0.3, x) * 0.45)


# Veins as curves in (u along, v from the rear edge 0 to the front edge 1 of the blade), width at the root and at the tip.
VEINS = [([(0, 0.93), (0.4, 0.975), (0.8, 0.97), (0.97, 0.72)], 0.044, 0.018), ([(0, 0.84), (0.25, 0.88), (0.48, 0.96)], 0.024, 0.012), ([(0, 0.78), (0.30, 0.80), (0.62, 0.84), (0.86, 0.90)], 0.022, 0.011),
         ([(0.20, 0.77), (0.45, 0.70), (0.75, 0.70), (0.965, 0.72)], 0.016, 0.010), ([(0, 0.70), (0.25, 0.60), (0.55, 0.50), (0.74, 0.42), (0.80, 0.50), (0.90, 0.64)], 0.022, 0.010),
         ([(0.44, 0.70), (0.45, 0.54)], 0.012, 0.012), ([(0, 0.62), (0.20, 0.42), (0.42, 0.24), (0.62, 0.12)], 0.018, 0.009), ([(0.62, 0.47), (0.55, 0.17)], 0.011, 0.009), ([(0.04, 0.55), (0.15, 0.32), (0.30, 0.10)], 0.013, 0.007),
         ([(0.03, 0.5), (0.09, 0.2)], 0.010, 0.007)]
ASPECT = 2.0


def wing_skin(u, v):
    rear, front = wing_edge(u)
    veins, warm = np.zeros(u.shape), np.zeros(u.shape)
    for points, root, tip in VEINS:
        at = [wing_edge(a) for a, _ in points]
        d, along = stroke(u * ASPECT, v, [(a * ASPECT, r + (f - r) * b) for (a, b), (r, f) in zip(points, at)])
        w = 0.72 * (root + (tip - root) * along)
        veins = np.maximum(veins, smooth(w * 1.3, w * 0.5, d) * (1 - 0.25 * along))
        warm = np.maximum(warm, smooth(w * 4, w, d))
    slope = np.minimum(np.minimum(v - rear, front - v), (0.997 - u) * 1.8)
    fringe = noise(np.stack([u * 210, v * 80, 0 * u], -1), 1.0, 3)
    inside = smooth(-0.006, 0.006, slope - 0.005 * fringe)
    rim = bump(slope, 0.011, 0.013) * (0.5 + 0.5 * fringe)
    line = mix(rgb(156, 156, 112), rgb(236, 230, 156), smooth(0.55, 0.0, u))
    veil = mix(rgb(136, 142, 130), rgb(168, 164, 186), cloud(np.stack([u * 9, v * 4, 0 * u], -1), 1.0, 2))
    veil = mix(veil, rgb(150, 182, 146), bump((u * 1.7 + v * 0.9) % 0.6, 0.3, 0.22) * 0.5)                      # a hint of sheen
    veil = mix(veil, rgb(214, 208, 146), smooth(0.16, 0.0, u) * 0.6)
    veil = veil * (0.78 + 0.22 * smooth(0.0, 0.10, slope))[..., None]
    colour = mix(mix(veil, line * 0.55, warm * 0.6), line, np.maximum(veins, rim * 0.8))
    cover = inside * np.maximum(0.46, np.maximum(veins, rim * 0.9))                                             # below a half: not drawn solid
    return np.dstack([colour, cover])


def hairs(k, along, across, seed):
    return smooth(0.70, 0.9, noise(np.stack([k.s * along, k.h * across, 0 * k.s], -1), 1.0, seed))


def abdomen(k):
    s, h = k.s, k.h
    x = 0.12 + 0.30 * smooth(0.45, 0.85, h) * smooth(0.95, 0.6, s) + 0.62 * spot(k, 0.32, 0.96, 0.13, 0.42) + 0.34 * spot(k, 0.475, 0.95, 0.075, 0.45) + 0.30 * spot(k, 0.665, 0.95, 0.07, 0.4) + 0.18 * spot(k, 0.85, 0.95, 0.06, 0.4)
    x = x * smooth(0.02, 0.20, s) * (1 - 0.35 * smooth(0.55, 0.95, s))
    colour = polish(k, x)
    for e in PLATES:
        colour = mix(colour, NIGHT * 0.6, bump(s, e + 0.012, 0.018) * 0.95)
        colour = mix(colour, LIME, bump(s, e - 0.016, 0.012) * smooth(0.55, 0.9, h) * 0.35)
    colour = mix(colour, colour * 0.4, smooth(0.44, 0.3, h))
    return finish(k, mix(colour, NIGHT, hairs(k, 60, 150, 5) * 0.28))


def chest(k):
    s, h = k.s, k.h
    seam = s - 0.05 * (1 - h)
    x = 0.14 + 0.32 * smooth(0.45, 0.8, h) * smooth(0.98, 0.7, s) + 0.72 * spot(k, 0.33, 1.0, 0.18, 0.44) * smooth(0.46, 0.43, seam) + 0.66 * spot(k, 0.51, 1.0, 0.18, 0.46) * smooth(0.42, 0.45, seam) + 0.25 * spot(k, 0.45, 0.62, 0.15, 0.16)
    colour = polish(k, x)
    for at in (0.90, 0.72):                                                     # dark stripes along the back
        colour = mix(colour, FOREST, bump(h, at, 0.028) * bump(s, 0.50, 0.32) * 0.55)
    colour = mix(colour, NIGHT, bump(seam, 0.44, 0.024) * smooth(0.42, 0.52, h) * 0.95)
    colour = mix(colour, NIGHT, bump(h, 0.55, 0.03) * bump(s, 0.48, 0.32) * 0.7)
    colour = mix(colour, colour * 0.45, smooth(0.46, 0.25, h))
    return finish(k, mix(colour, NIGHT, hairs(k, 46, 130, 6) * 0.3))


def shield(k):
    colour = polish(k, 0.18 + 0.75 * spot(k, 0.46, 0.92, 0.30, 0.5))
    colour = mix(colour, NIGHT, smooth(0.16, 0.05, k.s) * 0.9)
    return finish(k, mix(colour, colour * 0.35, smooth(0.5, 0.3, k.h)))


def head(k):
    x, y = np.abs(k.p[..., 0]), k.p[..., 1]
    front = smooth(0.52, 0.64, k.h)
    colour = mix(rgb(0, 20, 24), rgb(16, 44, 48), cloud(k.p, 9, 4))
    silver = mix(rgb(104, 104, 146), rgb(186, 180, 200), cloud(k.p, 6, 9))
    wide = np.interp(y, (-46, -28, -8, 12, 30, 44), (18, 30, 30, 20, 16, 16))
    colour = mix(colour, silver, smooth(1.1, 0.85, x / wide) * front * smooth(-52, -44, y))
    colour = mix(colour, rgb(20, 34, 44), smooth(1.0, 0.75, x / np.interp(y, (16, 26, 40), (3, 8, 12))) * smooth(14, 22, y) * front * 0.9)                # the dark forehead stripe
    colour = mix(colour, rgb(20, 30, 40), smooth(1.15, 0.8, np.hypot((x - 7) / 8, (y - 3) / 14)) * front * 0.85)   # hollows of the feelers
    colour = mix(colour, rgb(222, 150, 156), smooth(1.1, 0.4, np.hypot(x / 15, (y + 29) / 13)) * front * 0.9)      # the pink mouth
    colour = mix(colour, rgb(12, 20, 26), smooth(0.1, 0.7, np.cos(np.arctan2(x, 6 - y) * 15)) * smooth(-10, -20, y) * front * 0.85)
    colour = mix(colour, rgb(16, 20, 28), hairs(k, 60, 40, 3) * 0.6)
    return finish(k, colour * (1.1 + 0.3 * smooth(10, -40, y))[..., None])


def eye(k):
    near, second = cells(k.s * 22, k.h * 17, 4)
    facets = smooth(0.03, 0.4, second - near)
    colour = ramp(k.h, (0, rgb(38, 12, 18)), (0.35, rgb(92, 32, 44)), (0.62, rgb(156, 54, 74)), (0.85, rgb(204, 84, 118)), (1, rgb(214, 96, 130)))
    colour = colour * (0.72 + 0.32 * facets)[..., None]
    shine = np.hypot((k.s - 0.34) * 1.15, (k.h - 0.78) * 0.85)
    colour = mix(colour, rgb(236, 160, 178), bump(shine, 0, 0.30) * 0.55)
    colour = mix(colour, rgb(250, 238, 236), bump(shine, 0, 0.15) * 0.9)
    colour = mix(colour, rgb(60, 18, 30), smooth(0.70, 0.92, k.s) * 0.6)
    return finish(k, colour)


def leg_skin(k):
    colour = ramp(k.s, (0, NIGHT), (0.13, FOREST), (0.2, rgb(26, 84, 16)), (0.40, rgb(20, 62, 14)), (0.46, rgb(30, 92, 18)), (0.70, rgb(20, 66, 14)), (1, rgb(10, 30, 10)))
    gleam = 0.55 + 0.45 * np.cos(k.s * 2 * np.pi * 6.5)
    colour = mix(colour, LIME, bump(k.h, 0.74, 0.22) * smooth(0.13, 0.2, k.s) * (0.5 + 0.5 * gleam))
    colour = mix(colour, PALE * 1.15, bump(k.h, 0.80, 0.15) * smooth(0.13, 0.2, k.s) * gleam)
    colour = mix(colour, NIGHT, smooth(0.5, 0.2, k.h) * 0.75)
    for at in (0.13, 0.415, *RINGS):
        colour = mix(colour, NIGHT, bump(k.s, at, 0.015) * 0.9)
    return finish(k, colour)


def feeler(k):
    return finish(k, ramp(k.s, (0, rgb(60, 58, 80)), (0.3, rgb(120, 112, 140)), (0.75, rgb(168, 150, 170)), (1, rgb(70, 50, 60))) * (0.55 + 0.45 * k.h)[..., None])


def bristle(k):
    return finish(k, ramp(k.s, (0, rgb(20, 40, 20)), (0.5, rgb(16, 110, 20)), (1, rgb(60, 190, 40))))


def trunk(k):
    colour = ramp(k.s, (0, rgb(24, 30, 36)), (0.45, rgb(40, 42, 52)), (0.6, rgb(70, 54, 64)), (0.8, rgb(120, 78, 86)), (1, rgb(60, 36, 44)))
    return finish(k, mix(colour, colour * 0.4, smooth(0.45, 0.1, k.h)))


def scale(k):
    return finish(k, mix(rgb(150, 160, 110), rgb(232, 236, 196), k.s) * (0.8 + 0.2 * np.cos(k.h * 20))[..., None])
