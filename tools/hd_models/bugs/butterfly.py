"""The butterfly: a swallowtail, models 32 (fresh), 33 and 34 (redder each time it is hurt). One shape and one picture, to the
byte: as in the original only the vertex colours differ. The wings are opaque and have two faces of their own brightness; the
game folds them. check.py and sheets.py take one colour at a time: butterfly.32, butterfly.33, butterfly.34."""
import numpy as np

import ink
import insect
import kit
import source
from bugs.wasp import Variant, ridged, views
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Blob, Loft, Sheet

ATLAS = Atlas({"wing": (0, 0, 344, 384), "thorax": (344, 0, 168, 176), "abdomen": (344, 176, 168, 208), "head": (0, 384, 176, 128), "eye": (176, 384, 104, 104), "leg": (280, 384, 56, 128),
               "feeler": (336, 384, 40, 128), "palp": (376, 384, 40, 128)})

# The wing's corners: front root, front tip, rear root, rear tip; right, left. The game moves the tips: (rear, front) handle.
CORNERS = {1: ((36, 0, 50), (83, 349, 50), (1, 0, -367), (44, 172, -370)), -1: ((-34, 0, 50), (-90, 347, 50), (-1, 0, -367), (-43, 172, -370))}
HANDLES = {1: (0, 1), -1: (2, 3)}
# Colours of those corners as in the original, outside and inside (the side that faces the other wing); its rear corners are
# almost black, here a little less so.
SHINE = {0x32: (((143, 143, 143), (72, 72, 72), (30, 30, 30), (30, 30, 30)), ((255, 255, 255), (128, 128, 128), (52, 52, 52), (56, 56, 56))),
         0x33: (((143, 54, 70), (76, 8, 22), (30, 5, 22), (30, 4, 20)), ((255, 206, 255), (134, 34, 64), (52, 20, 40), (54, 16, 36))),
         0x34: (((159, 0, 124), (90, 0, 56), (46, 0, 14), (46, 0, 10)), ((255, 90, 186), (146, 4, 14), (62, 6, 8), (62, 6, 8)))}
# How the rest changes colour with each hurt.
TINT = {0x32: {}, 0x33: {"thorax": (1, 0.72, 0.95), "abdomen": (1, 0.72, 0.95), "head": (1, 0.86, 1), "palp": (1, 0.86, 1), "leg": (1, 0.80, 0.85)},
        0x34: {"thorax": (1.2, 0.26, 0.62), "abdomen": (1.2, 0.26, 0.62), "head": (1.15, 0.55, 0.85), "palp": (1.15, 0.55, 0.85), "leg": (1.05, 0.45, 0.68), "eye": (1.05, 0.92, 0.85)}}
GRID = {12000: (24, 22), 1200: (6, 5), 600: (4, 3), 300: (2, 2)}


class Butterfly(Variant):
    """Its wings are drawn once, not twice, with a colour for each face; its light is in the vertex colours from the start."""

    def tessellate(self, budget):
        parts = [p for p in self.parts if p.least <= budget]
        samplers = [self.sampler(p, budget == insect.LEVELS[0]) for p in parts]
        shine, tint = SHINE[self.number], TINT[self.number]
        wings = [two_faces(w, budget, self.atlas, shine) for w in self.sheets]
        vs, ts, count, solid = [], [], 0, 0
        for k, (r, m) in zip(samplers, kit.allot(samplers, budget - sum(len(t) for _, t in wings))):
            v, t = kit.tessellate_part(k, r, m, self.atlas)
            v = insect.painted(source.Mesh(v, t, [(0, t.size, source.OWN_TEXTURE, source.OPAQUE, source.LIT)])).v
            v["color"][:, :3] = np.clip(np.rint(v["color"][:, :3] * np.array(tint.get(k.part.skin, (1, 1, 1)))), 0, 255)
            vs.append(v)
            ts.append(t + count)
            count += len(v)
            solid += t.size
        for v, t in wings:
            vs.append(v)
            ts.append(t + count)
            count += len(v)
        ts = np.concatenate(ts)
        self.levels[budget] = source.Mesh(np.concatenate(vs), ts, [(0, solid, source.OWN_TEXTURE, source.OPAQUE, source.FADE),
                                                                   (solid, ts.size - solid, source.OWN_TEXTURE, source.CUTOUT, source.FADE)])
        return self.levels[budget]


def two_faces(sheet, level, atlas, shine):
    v, t = kit.tessellate_sheet(sheet, level, atlas)
    a, b = sheet.grid[level]
    s, x = (g.ravel()[:, None] for g in np.meshgrid(np.linspace(0, 1, a + 1), np.linspace(0, 1, b + 1), indexing="ij"))
    p = v["pos"].astype(float)
    across = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]).sum(0)
    outside = t if across[0] * sheet.side > 0 else t[:, ::-1]
    out = []
    for colours in shine:
        c = [np.array(k, float) for k in colours]
        w = v.copy()
        w["color"][:, :3] = np.rint((c[0] * (1 - x) + c[1] * x) * (1 - s) + (c[2] * (1 - x) + c[3] * x) * s)
        out.append(w)
    return np.concatenate(out), np.concatenate([outside, outside[:, ::-1] + len(v)])


def wing(side):
    """(s along the body from the front edge to the rear, x from the root to the tip); hardly bowed."""
    root, tip, rear_root, rear_tip = (np.array(p, float) for p in CORNERS[side])

    def form(s, x):
        s, x = np.asarray(s, float)[..., None], np.asarray(x, float)[..., None]
        p = (root * (1 - x) + tip * x) * (1 - s) + (rear_root * (1 - x) + rear_tip * x) * s
        return p + np.array((side * 7.0, 0, 0)) * np.sin(np.pi * np.clip(x, 0, 1)) * (1 - 0.6 * s)

    def weights(p, s, uv):
        s, x = uv[:, 1], uv[:, 0]
        return np.tile(HANDLES[side], (len(p), 1)), np.stack([s * x, (1 - s) * x], 1)
    sheet = Sheet(f"wing.{side}", form, GRID, skin="wing", weights=weights)
    sheet.side = side
    return sheet


def fur(s, t):
    return 1.4 * (noise(np.stack([s * 12, t * 190, 0 * s], -1), 1.0, 5) - 0.5) * smooth(0.0, 0.1, s)


RINGS = 8


def rings(s, t):
    f = (s * RINGS + 0.15) % 1
    return 1.8 * smooth(0.0, 0.85, f) * smooth(1.0, 0.94, f) * smooth(1.0, 0.9, s)


def limb(name, points, radii, skin, **more):
    return Loft(name, [(*p, r, r, r) for p, r in zip(points, radii)], skin=skin, flat=(True, True), **more)


def leg(name, hip, knee, foot):
    j = [np.array(p, float) for p in (hip, knee, foot)]
    at = [j[0] * (0.7, 1, 1) + (0, 4, 0), j[0], j[0] + (j[1] - j[0]) * 0.6, j[1], j[1] + (j[2] - j[1]) * 0.12, j[1] + (j[2] - j[1]) * 0.55, j[2] - (0, 1, 0), j[2] + (np.sign(hip[0]) * 4, -2, 3)]
    return limb(name, at, (3.4, 3.8, 3.4, 3.4, 2.8, 2.5, 2.2, 0.9), "leg", up=(0, 0.3, 1), sides=(3, 10), share=3)


def butterfly(number):
    parts = [
        ridged(Loft("thorax", [(0, 9, 62, 20, 19, 17), (0, 9, 50, 33, 28, 23), (0, 8, 30, 41, 33, 27), (0, 7, 6, 40, 32, 27), (0, 5, -18, 34, 28, 24), (0, 3, -38, 27, 23, 20), (0, 2, -52, 20, 18, 16)], straight=(0, 0, -1),
                    flat=(True, True), detail=fur, sides=(6, 44), belly=(13 / 32, 0.24))),
        Loft("abdomen", [(0, 3, -34, 24, 20, 18), (0, 2, -56, 27, 22, 20), (0, 0, -90, 26, 21, 20), (0, -2, -130, 22, 18, 17), (0, -4, -172, 16, 13.5, 13), (0, -6, -210, 10, 9, 8), (0, -7.5, -236, 5, 4.5, 4), (0, -8, -248, 0, 0, 0)],
             straight=(0, 0, -1), flat=(True, False), detail=rings, sides=(5, 40), belly=(13 / 32, 0.24)),
        ridged(Loft("head", [(0, 9, 50, 22, 22, 18), (0, 8, 62, 30, 24, 20), (0, 5, 76, 28, 21, 18), (0, 2, 88, 20, 16, 14), (0, -2, 98, 11, 9, 9), (0, -5, 106, 0, 0, 0)], straight=(0, 0, 1), flat=(True, False), detail=fur,
                    sides=(6, 36))),
    ]
    legs = [((32, -7, 19), (56, -19, 24), (40, -64, 41)), ((31, -7, 4), (56, -19, 4), (30, -64, 4)), ((32, -7, -13), (51, -19, -24), (24, -64, -38)),
            ((-34, -7, 17), (-55, -19, 22), (-39, -62, 37)), ((-31, -7, 4), (-55, -19, 4), (-35, -62, 4)), ((-31, -7, -12), (-49, -19, -27), (-28, -62, -39))]
    for i, joints in enumerate(legs):
        parts.append(leg(f"leg.{i}", *joints))
    tips = {1: ((58, 99, 186), (115, 142, 228)), -1: ((-54, 104, 178), (-102, 147, 221))}                      # the original's, not quite alike
    for i, x in enumerate((1, -1)):
        mid, tip = (np.array(p, float) for p in tips[x])
        root = np.array((x * 14, 14, 70.0))
        parts += [
            Blob(f"eye.{i}", (x * 30, 9, 65), (x * -4, -2, 18), (x * 5, 14, 2), (x * 13, -5, 3), skin="eye", sides=(5, 32), share=3),
            limb(f"feeler.{i}", [root, root + (mid - root) * 0.5, mid - (mid - root) * 0.06, mid + (tip - mid) * 0.12, mid + (tip - mid) * 0.62, mid + (tip - mid) * 0.82, mid + (tip - mid) * 0.95, tip], (3.4, 2.8, 2.8, 2.8, 3.0, 4.6, 4.6, 1.8),
                 "feeler", sides=(3, 10), share=3, detail=lambda s, t: 0.8 * np.abs(np.cos(s * np.pi * 30)) ** 0.6 - 0.6),
            limb(f"palp.{i}", [(x * 8, -8, 88), (x * 8, -8, 99), (x * 6, -3, 107), (x * 5, 3, 111)], (6, 6, 5, 1.6), "palp", least=1200, sides=(3, 12), share=2, up=(0, 1, 0.1)),
        ]
    return Butterfly(number, "butterfly", parts, ATLAS, {"wing": wing_skin, "thorax": thorax, "abdomen": abdomen, "head": head, "eye": eye, "leg": leg_skin, "feeler": feeler, "palp": palp},
                     handles=4, sheets=[wing(1), wing(-1)], dressed_by=dressed)


def dressed():
    return butterfly(0x32)


def make():
    return [butterfly(n) for n in SHINE]


views("bugs.butterfly", {f"{n:02X}": (lambda n=n: [butterfly(n)]) for n in SHINE})


# ------------------------------------------------------------------------------- the wing, in texels of the original's picture

SOOT, YELLOW, STRAW, OLIVE, MOSS, BLUE, SKY, RUST = (rgb(38, 48, 22), rgb(244, 234, 58), rgb(168, 188, 50), rgb(140, 152, 46), rgb(56, 92, 34), rgb(36, 104, 160), rgb(34, 164, 200), rgb(182, 44, 38))
OUTLINE = [(-3, 8.6), (4, 8.2), (8, 5.4), (15, 3.4), (22, 2.2), (34, 1.8), (46, 2.1), (51, 4.0), (54.6, 7.2), (55.0, 10.6)]
MARGIN = [(55.0, 10.6), (52.6, 14.6), (47.6, 19.0), (43.2, 22.6), (39.2, 25.6), (35.0, 28.8), (31.4, 30.4), (29.0, 31.4)]
HIND = [(29.0, 31.4), (29.2, 34.8), (28.0, 38.6), (25.2, 43.0), (22.2, 46.4), (19.8, 48.8)]
TAIL = [(19.8, 48.8), (18.5, 51.6), (17.9, 55.0), (17.6, 58.2), (16.9, 59.6), (16.1, 59.2), (15.4, 56.8), (14.2, 53.6), (12.4, 51.0), (9.0, 49.9), (5.2, 49.3), (3.0, 47.2), (1.4, 45.2), (-3, 44.6)]


def curve(points, count):
    from scipy.interpolate import PchipInterpolator
    points = np.array(points, float)
    at = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(points, axis=0).T))])
    return PchipInterpolator(at / at[-1], points, axis=0)(np.linspace(0, 1, count))


def scalloped(points, lobes, depth):
    p = curve(points, lobes * 10 + 1)
    d = np.gradient(p, axis=0)
    inwards = np.stack([-d[:, 1], d[:, 0]], -1) / np.linalg.norm(d, axis=1, keepdims=True)
    return p + inwards * (depth * (1 - np.abs(np.sin(np.linspace(0, lobes * np.pi, len(p)))) ** 0.7))[:, None]


def edge_distance(x, y):
    """How far inside the wing, in texels; negative outside."""
    ring = np.concatenate([curve(OUTLINE, 40), scalloped(MARGIN, 8, 0.75)[1:], scalloped(HIND, 4, 0.9)[1:], curve(TAIL, 60)[1:]])
    best, inside = np.full(x.shape, 1e9), np.zeros(x.shape, bool)
    for (ax, ay), (bx, by) in zip(ring, np.roll(ring, -1, 0)):
        dx, dy = bx - ax, by - ay
        f = np.clip(((x - ax) * dx + (y - ay) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
        best = np.minimum(best, np.hypot(x - ax - f * dx, y - ay - f * dy))
        if ay != by:
            inside ^= ((ay > y) != (by > y)) & (x < ax + (y - ay) / (by - ay) * dx)
    return np.where(inside, best, -best)


def streak(x, y, points, w0, w1=None):
    """Distance in half widths from a stroke whose half width goes from w0 to w1: below 1 is inside."""
    d, along = ink.stroke(x, y, points)
    return d / (w0 + ((w0 if w1 is None else w1) - w0) * along)


def oval(x, y, at, rx, ry, turn=0.0):
    c, s = np.cos(turn), np.sin(turn)
    u, v = x - at[0], y - at[1]
    return np.hypot((u * c + v * s) / rx, (v * c - u * s) / ry)


def wing_skin(s, a):
    """The original's markings, drawn again as shapes; s from the front edge to the rear, a from the root to the tip."""
    x = (4 + 51 * a) * (1 - s) + (1 + 20 * a) * s
    y = (1 + 3 * a) * (1 - s) + 60 * s
    p = np.stack([x, y, 0 * x], -1)
    rough = (noise(p, 0.55, 3) - 0.5) * 0.35 + (noise(p, 0.22, 4) - 0.5) * 0.25                               # the edge of a marking is made of scales
    dust = noise(p, 0.16, 7)
    colour = mix(SOOT, SOOT * 0.72, cloud(p, 5, 2))

    def lay(d, c, soft=0.22, strength=1.0):
        nonlocal colour
        colour = mix(colour, c, smooth(1 + soft, 1 - soft, d + rough) * strength)

    base = smooth(1.5, 0.3, np.minimum(oval(x, y, (12.5, 8.6), 6, 3.4, -0.25), oval(x, y, (9.0, 12.6), 4.6, 2.8)))
    colour = mix(colour, mix(MOSS, STRAW, dust * 0.55), base * 0.85)                                            # green dust near the body
    lay(streak(x, y, [(14, 3.9), (22, 2.9), (34, 2.5), (46, 2.9), (50, 4.6)], 0.62, 0.45), mix(OLIVE, STRAW, dust * 0.5))
    lay(streak(x, y, [(4.6, 9.2), (8.4, 6.7), (13, 4.9)], 0.4, 0.3), STRAW, strength=0.7)

    def yellow(d, strength=1.0):
        gold = mix(mix(YELLOW, rgb(255, 246, 120), smooth(0.7, 0.0, d) * 0.5), STRAW, smooth(0.62, 1.05, d + rough) * 0.8)
        lay(d, gold, strength=strength)
    block = lambda cx, cy, hx, hy, lean: np.maximum(np.abs(x - cx - lean * (y - cy)) / hx, np.abs(y - cy + 0.12 * (x - cx)) / hy)
    yellow(block(23.3, 7.3, 2.25, 3.3, -0.05))                                                                  # the two bars of the fore wing's cell
    yellow(block(31.4, 7.1, 1.55, 2.4, 0.10))
    yellow(oval(x, y, (38.9, 5.0), 1.5, 1.0, 0.3))
    yellow(streak(x, y, [(39.2, 8.0), (42.4, 9.5)], 0.75, 0.6))
    yellow(oval(x, y, (45.0, 7.6), 1.3, 0.75, 0.6))
    yellow(oval(x, y, (39.3, 11.3), 1.15, 1.0, 0.8))
    for ends, w0, w1 in (([(18.0, 14.6), (20.2, 18.6), (22.5, 22.9)], 1.95, 1.7), ([(23.2, 13.7), (25.2, 16.6), (27.8, 19.7)], 1.6, 1.4), ([(28.2, 12.7), (30.0, 14.6), (32.5, 16.7)], 1.4, 1.2),
                         ([(32.6, 11.4), (34.2, 13.0), (36.2, 14.7)], 1.3, 1.05)):                               # the band, one spot between two veins each
        yellow(streak(x, y, ends, w0, w1))
    yellow(streak(x, y, [(9.4, 17.4), (12.2, 21.5), (14.0, 26.0)], 1.8, 3.4))                                   # the hind wing's cell
    yellow(oval(x, y, (13.0, 24.0), 4.5, 6.2, -0.35))
    for ends, w0, w1 in (([(20.0, 24.6), (19.4, 30.6)], 1.25, 1.0), ([(17.6, 27.6), (17.1, 34.6)], 1.0, 1.15), ([(14.2, 30.6), (14.4, 37.4)], 1.35, 1.2), ([(10.4, 28.8), (10.3, 37.4)], 1.9, 2.25),
                         ([(6.6, 31.0), (4.9, 37.2)], 1.0, 1.7)):
        yellow(streak(x, y, ends, w0, w1))
    lay(streak(x, y, [(7.4, 16.0), (10.2, 24.0), (13.2, 30.6), (17.0, 29.0), (18.2, 24.4), (15.6, 18.0)], 0.20, 0.14), SOOT)     # the vein round it
    for ends in ([(12.2, 30.4), (12.3, 38.5)], [(15.6, 30.6), (15.6, 38.0)], [(8.4, 24.0), (7.8, 32.0), (7.4, 38.6)], [(18.4, 23.4), (21.6, 25.6), (24.6, 26.4)]):
        lay(streak(x, y, ends, 0.17, 0.12), SOOT, strength=0.9)
    lay(streak(x, y, [(2.2, 16.0), (3.4, 26.0), (3.2, 35.4)], 0.9, 0.7), mix(SOOT, OLIVE, dust * 0.8), strength=0.8)     # hair along the body's side

    slant = -0.70
    for at, rx, ry, turn in (((42.0, 13.6), 1.4, 0.95, slant), ((37.9, 17.0), 1.95, 1.55, slant), ((34.4, 19.7), 1.7, 1.25, slant), ((30.6, 22.4), 1.95, 1.55, slant), ((26.6, 25.4), 1.95, 1.4, -0.4),
                             ((23.3, 32.4), 1.1, 1.6, 0.5), ((20.9, 36.4), 1.4, 1.75, 0.6), ((17.9, 39.7), 1.75, 1.35, -0.5), ((13.5, 42.4), 1.55, 1.75, 0.0), ((9.5, 42.4), 1.5, 1.75, 0.0)):
        d = oval(x, y, at, rx * 1.12, ry * 1.12, turn)                                                                        # the blue band
        lay(d, mix(BLUE, SKY, smooth(0.95, 0.25, d) * (0.55 + 0.45 * dust)))
    d = oval(x, y, (3.6, 42.2), 2.35, 2.0)                                                                      # the red eye with its blue brow
    lay(oval(x, y, (3.6, 41.2), 2.7, 2.6), SOOT * 0.8)
    lay(d, mix(RUST, rgb(226, 78, 52), smooth(0.8, 0.1, d)))
    lay(streak(x, y, [(1.6, 40.0), (3.6, 39.2), (5.6, 40.0)], 0.55, 0.4), SKY)

    for at, turn in (((52.4, 8.6), 1.3), ((50.5, 12.3), -0.8), ((47.3, 15.6), -0.75), ((43.7, 18.7), -0.7), ((39.8, 21.8), -0.7), ((35.9, 24.8), -0.7), ((32.0, 27.3), -0.5)):
        yellow(oval(x, y, at, 1.35, 0.80, turn))                                                                # crescents along the margin
    for at, turn in (((27.0, 34.9), 1.35), ((24.9, 39.4), 1.0), ((21.8, 43.4), 0.8), ((18.4, 45.9), 0.55)):
        yellow(np.maximum(oval(x, y, at, 1.75, 1.05, -turn), 1.9 - oval(x, y, (at[0] - 1.1, at[1] - 1.0), 1.6, 1.0, -turn)))
    yellow(streak(x, y, [(5.6, 47.4), (9.5, 48.1), (13.2, 48.8), (15.2, 51.6), (16.4, 55.4), (16.9, 58.4)], 0.75, 0.32))
    yellow(oval(x, y, (3.4, 46.0), 1.0, 0.6, 0.6))
    lay(oval(x, y, (49.6, 7.4), 0.95, 1.25, 0.5), mix(BLUE, SKY, 0.5))
    for ends in ([(8, 9.6), (20, 11.6), (36, 10.4), (47, 9.0), (54, 9.6)], [(20, 11.6), (31.0, 17.8), (41.6, 21.4)], [(24, 11.7), (35.0, 15.6), (45.8, 17.9)], [(28.6, 11.3), (38.4, 13.8), (49.4, 14.9)], [(17, 11.8), (25.6, 21.0), (37.6, 24.8)],
                 [(16, 12.4), (22.6, 24.4), (33.4, 28.0)], [(27.0, 3.4), (27.0, 10.8)], [(35.5, 3.0), (36.4, 9.8)], [(36.4, 6.2), (47.0, 4.8)]):
        lay(streak(x, y, ends, 0.17, 0.11), SOOT * 0.7, strength=0.75)                                          # veins

    edge = edge_distance(x, y)
    colour = mix(colour, SOOT * 0.8, smooth(0.85, 0.25, edge + rough) * smooth(3.2, 5.0, y) * smooth(58, 50, y) * 0.9)
    colour = colour * (0.90 + 0.20 * dust)[..., None]
    return np.dstack([np.clip(colour, 0, 1), smooth(-0.10, 0.10, edge)])


# ------------------------------------------------------------------------------- the body

LIGHT = 0.62                # the round forms catch more light than the original's flat ones


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def hair(k, along, across, seed=3):
    return noise(np.stack([k.s * along, k.h * across, 0 * k.s], -1), 1.0, seed)


def thorax(k):
    colour = mix(rgb(176, 160, 36), rgb(222, 204, 58), hair(k, 8, 120))
    colour = mix(colour, rgb(178, 112, 34), bump(k.h, 0.52, 0.2) * 0.6)
    lines = np.maximum(bump(k.h, 1.0, 0.13), bump(k.h, 0.70, 0.07) * bump(k.s, 0.5, 0.4))
    colour = mix(colour, rgb(34, 38, 18), smooth(0.35, 0.65, lines + 0.4 * (hair(k, 8, 130, 8) - 0.5)) * 0.85)
    colour = mix(colour, colour * 0.45, smooth(0.42, 0.25, k.h))
    return finish(k, colour)


def abdomen(k):
    f = (k.s * RINGS + 0.15) % 1
    colour = mix(rgb(186, 134, 38), rgb(222, 196, 58), smooth(0.45, 0.85, k.h))
    colour = mix(colour, rgb(190, 100, 34), bump(k.h, 0.62, 0.14) * 0.5)
    ring = smooth(0.80, 0.90, f) + smooth(0.10, 0.02, f)
    colour = mix(colour, rgb(44, 40, 18), ring * smooth(0.25, 0.4, k.h) * (0.55 + 0.4 * smooth(0.2, 0.7, k.s)))
    colour = mix(colour, rgb(36, 36, 16), bump(k.h, 1.0, 0.10) * 0.85)
    colour = mix(colour, rgb(36, 36, 16), smooth(1.1, 0.7, np.hypot((f - 0.45) / 0.22, (k.h - 0.62) / 0.05)) * 0.7)
    colour = mix(colour, colour * 0.55, smooth(0.42, 0.25, k.h))
    return finish(k, colour * (0.9 + 0.2 * hair(k, 30, 60))[..., None])


def head(k):
    colour = mix(rgb(176, 190, 46), rgb(238, 226, 62), hair(k, 6, 110))
    marks = np.maximum.reduce([bump(k.h, 1.0, 0.12), 0.8 * bump(k.h, 0.74, 0.06) * bump(k.s, 0.45, 0.35), 0.8 * bump(k.s, 0.52, 0.05) * bump(k.h, 0.95, 0.2)])
    colour = mix(colour, rgb(36, 46, 20), smooth(0.35, 0.65, marks + 0.4 * (hair(k, 8, 120, 8) - 0.5)) * 0.85)
    colour = mix(colour, rgb(40, 118, 160), smooth(0.7, 0.85, hair(k, 14, 22, 11)) * smooth(0.6, 0.7, k.h) * 0.7)
    colour = mix(colour, colour * 0.5, smooth(0.42, 0.2, k.h))
    return finish(k, colour * 1.1)


def eye(k):
    near, second = cells(k.s * 16, k.h * 13, 4)
    facets = smooth(0.03, 0.4, second - near)
    colour = ramp(k.s, (0, rgb(24, 4, 6)), (0.35, rgb(96, 10, 10)), (0.6, rgb(150, 58, 36)), (0.85, rgb(224, 176, 120)), (1, rgb(240, 200, 146)))
    colour = colour * (0.70 + 0.34 * facets)[..., None]
    colour = mix(colour, rgb(255, 240, 220), bump(np.hypot((k.s - 0.52) * 1.1, (k.h - 0.80) * 0.9), 0, 0.15) * 0.9)
    return finish(k, mix(colour, colour * 0.5, smooth(0.4, 0.15, k.h)))


def leg_skin(k):
    colour = ramp(k.s, (0, rgb(70, 58, 40)), (0.35, rgb(176, 148, 118)), (0.5, rgb(184, 156, 126)), (0.75, rgb(110, 96, 76)), (1, rgb(40, 42, 34)))
    return finish(k, mix(colour, colour * 0.45, smooth(0.5, 0.15, k.h)))


def feeler(k):
    colour = ramp(k.s, (0, rgb(170, 164, 26)), (0.70, rgb(204, 188, 18)), (0.80, rgb(76, 66, 10)), (0.84, rgb(14, 12, 6)), (1, rgb(10, 8, 6)))
    return finish(k, colour * (0.6 + 0.4 * np.abs(np.cos(k.s * np.pi * 30)) ** 0.6)[..., None], 0.6)


def palp(k):
    return finish(k, mix(rgb(120, 128, 40), rgb(226, 214, 70), hair(k, 5, 20)) * (0.5 + 0.5 * k.h)[..., None])
