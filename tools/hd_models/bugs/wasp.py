"""The wasp: black and gold, slate eyes, a velvet collar, two pairs of wings hooked together. Three poses the game switches
between: 4C cruising, 4D coming down with the tail lowered, 4E stinging. They differ in the tail, the legs and the height of
the head; everything else, and the picture to the byte, is the same. check.py and sheets.py take one pose at a time: wasp.4C,
wasp.4D, wasp.4E."""
import sys
from types import SimpleNamespace

import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator

import ink
import insect
import kit
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth, stroke
from insect import Insect
from kit import Atlas, Blob, Loft, Sheet

ATLAS = Atlas({"wing": (0, 0, 168, 384), "abdomen": (168, 0, 152, 384), "head": (320, 0, 144, 248), "chest": (320, 248, 144, 264), "leg": (464, 0, 48, 400),
               "sting": (464, 400, 48, 112), "eye": (0, 384, 112, 128), "jaw": (112, 384, 56, 128), "feeler": (168, 384, 48, 128), "ruff": (216, 384, 104, 128)})

# Per pose: how much higher the head is, the tail's spine (y, z) from waist to tip, and the legs, left then right, front to
# back: body, knee, foot.
POSES = {
    0x4C: (0.0, [(77, -112), (80, -127), (84, -140), (87, -157), (88, -179), (86, -211), (82, -250), (74, -297), (60, -346), (38, -395), (25, -420), (16, -433)],
           [((-125, 48, 9), (-92, -71, -78)), ((-140, 48, -60), (-103, -52, -186)), ((-118, 48, -120), (-77, -42, -254)),
            ((114, 48, 4), (68, -70, -85)), ((137, 48, -70), (92, -54, -190)), ((123, 48, -129), (65, -44, -263))]),
    0x4D: (6.0, [(74, -112), (71, -129), (70, -142), (68, -160), (62, -190), (48, -224), (22, -257), (-14, -285), (-56, -304), (-103, -319), (-130, -325), (-146, -328)],
           [((-125, 71, 26), (-92, -50, -4)), ((-140, 49, -38), (-103, -68, -111)), ((-118, 29, -103), (-77, -84, -177)),
            ((114, 71, 20), (68, -50, -11)), ((137, 49, -49), (92, -69, -116)), ((123, 29, -111), (65, -86, -186))]),
    0x4E: (12.5, [(62, -106), (46, -126), (31, -140), (4, -154), (-28, -162), (-66, -161), (-101, -147), (-135, -120), (-163, -85), (-191, -46), (-205, -21), (-213, -8)],
           [((-125, 89, 37), (-92, -23, 84)), ((-140, 56, -41), (-103, -45, -19)), ((-118, 22, -79), (-77, -67, -67)),
            ((114, 89, 31), (68, -23, 77)), ((137, 56, -52), (92, -46, -24)), ((123, 22, -87), (65, -68, -76))])}
HIPS = [(-40, 63, 10), (-50, 63, -9), (-40, 63, -41), (40, 63, 2), (49, 63, -17), (44, 63, -44)]
# The tail: where along the picture each row lies, half width, height above, depth below.
TAIL_AT = (0, 0.05, 0.12, 0.21, 0.31, 0.43, 0.55, 0.69, 0.80, 0.91, 0.97, 1)
TAIL = [(9, 9, 9), (12, 12, 12), (40, 39, 34), (66, 57, 48), (80, 66, 60), (84, 67, 63), (81, 66, 57), (69, 61, 46), (50, 44, 33), (26, 23, 17), (11, 10, 8), (0, 0, 0)]
# Wing corners: front root, front tip (outer handle), rear root, rear tip (inner handle); right, left.
WINGS = {1: ((40, 118, 16), (413, 229, 99), (22, 118, -108), (285, 192, -140)), -1: ((-40, 118, 16), (-406, 223, 105), (-22, 118, -108), (-290, 193, -123))}


class Ridged(Insect):
    """An insect some of whose parts are `ridged`."""

    def sampler(self, part, detailed):
        k = super().sampler(part, detailed)
        if getattr(part, "ridge", False) and not hasattr(k, "ridge"):
            keep_ridge(k)
        return k


class Variant(Ridged):
    """One of several models that are never seen together: the others cast no shadow on it, and all wear one picture."""

    def __init__(self, *a, dressed_by=None, **more):
        super().__init__(*a, **more)
        self.dressed_by = dressed_by                    # function that makes the insect whose picture this one wears

    def bake(self):
        if self.dressed_by not in PICTURES:
            whole = self.dressed_by()
            whole.tessellate(insect.LEVELS[0])
            PICTURES[self.dressed_by] = Insect.bake(whole)
        self.texture = PICTURES[self.dressed_by]
        return self.texture


PICTURES = {}


def keep_ridge(k):
    """Every level of this part keeps a corner on top and one underneath, so that a line painted along its middle shows."""
    p, n = k.part.surface(k.s[:, None], np.arange(kit.NT)[None] / kit.NT, k.detailed)
    size = np.sqrt(((p - p.mean((0, 1))) ** 2).sum(-1).mean()) * 0.25
    half = np.concatenate([p, n * size * 0.35], -1)[:, :kit.NT // 2 + 1].transpose(1, 0, 2)
    scale = np.linalg.norm(np.diff(p, axis=0), axis=-1).mean() * np.linalg.norm(np.diff(p, axis=1), axis=-1).mean()
    cost, first, last = kit._spans(half, np.ones(kit.NS + 1)) * scale, np.full(kit.NT // 2 + 1, np.inf), np.full(kit.NT // 2 + 1, np.inf)
    line = round(k.part.belly[0] * kit.NT / 2)
    cost[:line, line + 1:] = np.inf
    first[0] = last[-1] = 0
    k.sides = {2 * len(chain) - 2: (error, sorted(set(chain) | {(kit.NT - c) % kit.NT for c in chain}))
               for error, chain in kit._best(cost, first, last, kit.NT // 2) if np.isfinite(error) and len(chain) > 2}
    k.ridge = True


def ridged(part):
    part.ridge = True
    return part


def views(module, groups):
    """Makes `check.py NAME.VIEW` and `sheets.py NAME.VIEW` work: groups = {view: function that makes its models}."""
    for view, made in groups.items():
        sys.modules[f"{module}.{view}"] = SimpleNamespace(make=made)


# ------------------------------------------------------------------------------- shapes

def leg(name, hip, knee, foot):
    j = [np.array(p, float) for p in (hip, knee, foot)]
    j.append(j[2] + (j[2] - j[1]) * 0.02)
    out = np.sign(hip[0])
    rows = []
    for a, q, r, off in ((0, 0.0, 8, 0), (0, 0.12, 10, 0), (0, 0.24, 6.5, 0), (0, 0.5, 9.5, 2), (0, 0.8, 9.5, 2), (0, 0.97, 7.5, 0), (1, 0.06, 6.5, 1), (1, 0.28, 8.5, 2), (1, 0.52, 7.5, 1),
                         (1, 0.57, 5, 0), (1, 0.72, 5.6, 0), (1, 0.90, 4.6, 1), (1, 0.98, 4.2, 3), (1, 1.02, 1.5, 6)):
        rows.append((*(j[a] + (j[a + 1] - j[a]) * q + (out * off, 0, 0)), r, r, r))
    return Loft(name, rows, skin="leg", up=(0, 0.9, 0.45), flat=(True, True), sides=(3, 14), share=3, detail=leg_detail)


def leg_detail(s, t):
    spines = np.maximum(0, np.cos(s * 2 * np.pi * 34)) ** 4 * smooth(0.50, 0.55, s) * smooth(0.80, 0.77, s) * bump(np.minimum(t, 1 - t), 0.0, 0.14)
    rings = sum(bump(s, at, 0.012) for at in (0.785, 0.85, 0.905, 0.955))
    return 3.0 * spines - 1.4 * rings - 1.4 * bump(s, 0.125, 0.014) - 1.6 * bump(s, 0.455, 0.014)


ENDS = (0.335, 0.525, 0.70, 0.845)                        # where the tail's plates end


def tail_detail(s, t):
    h, out = 2 * np.minimum(t, 1 - t), 0.0
    for e in ENDS:
        out = out + 2.6 * np.where(s < e, smooth(e - 0.12, e - 0.006, s), smooth(e + 0.014, e, s))
    return out - 1.4 * bump(h, 0.40, 0.05) * smooth(0.12, 0.3, s) * smooth(0.95, 0.85, s)


def tail(pose):
    part = Loft("abdomen", [(0, y, z, *size, 0.90, 0.88) for (y, z), size in zip(POSES[pose][1], TAIL)], up=(0, 1, 0) if pose == 0x4C else (0, 0.7, -0.7) if pose == 0x4D else (0, 0, -1), flat=(True, False), detail=tail_detail, share=1.5, sides=(6, 56),
                belly=(13 / 32, 0.24))
    part.at = np.array(TAIL_AT)                         # the same place in the picture in every pose
    spine, sizes = CubicSpline(part.at, part.rows[:, :3]), PchipInterpolator(part.at, part.rows[:, 3:])     # an even bend
    part.curve = lambda s: np.concatenate([spine(s), sizes(s)], -1)
    return part


def chest_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return (-2.4 * bump(s + 0.07 * (1 - h), 0.555, 0.02) * smooth(0.45, 0.55, h) - 2.2 * bump(s, 0.735, 0.018) * smooth(0.45, 0.55, h) - 1.6 * bump(h, 1.0, 0.03) * smooth(0.5, 0.45, s)
            - 1.6 * bump(h, 0.52, 0.04) * bump(s, 0.45, 0.35))


def ruff_detail(s, t):
    return 4.0 * np.maximum(0, np.cos(t * 2 * np.pi * 34)) ** 2 * smooth(0.25, 0.6, s) - 1.0


def wing_edge(u):
    """(rear, front, seam) of fore and hind wing together at u, 0..1 along the sheet. The hind wing ends in a notch."""
    u = np.asarray(u, float)
    tip = np.clip((u - 0.66) / 0.330, 0, 1)
    ro = 1 - np.sqrt(np.maximum(1 - tip ** 2.0, 0))
    front = 0.80 + 0.180 * smooth(0.0, 0.16, u) - 0.24 * ro ** 1.5
    seam = np.interp(u, (0, 0.15, 0.35, 0.62, 0.75, 1), (0.60, 0.40, 0.22, 0.135, 0.125, 0.125)) + 0.61 * ro
    hind = np.interp(u, (0, 0.04, 0.10, 0.20, 0.34, 0.50, 0.58, 0.625, 0.64), (0.52, 0.30, 0.16, 0.055, 0.012, 0.012, 0.035, 0.09, 0.14))
    return np.where(u < 0.64, np.minimum(hind, seam), seam), front, seam


def wing(side):
    """A sheet between the original's four corners, a little arched; its texture holds the outline."""
    front_root, front_tip, rear_root, rear_tip = (np.array(p, float) for p in WINGS[side])

    def form(u, v):
        a, b = np.asarray(u, float)[..., None], np.asarray(v, float)[..., None]
        p = (rear_root * (1 - a) + rear_tip * a) * (1 - b) + (front_root * (1 - a) + front_tip * a) * b
        return p + np.array((-0.25 * side, 0.95, 0.0)) * (13 * np.sin(np.pi * b) * np.sin(np.pi * np.clip(a, 0, 1)))

    def weights(p, s, uv):
        u, v = uv[:, 1], uv[:, 0]
        return np.tile((0, 2) if side > 0 else (1, 3), (len(p), 1)), np.stack([u * v, u * (1 - v)], 1)
    return Sheet(f"wing.{side}", form, {12000: (24, 10), 1200: (6, 3), 600: (4, 2), 300: (2, 1)}, skin="wing", weights=weights)


def sting(pose):
    (y0, z0), (y, z) = POSES[pose][1][-3], POSES[pose][1][-1]
    d = np.array((y - y0, z - z0), float) / np.hypot(y - y0, z - z0)
    far = np.array((-30.0, 102.0)) if pose == 0x4E else d * 106
    at = [np.array((y, z)) - d * 12, np.array((y, z)) + far * 0.02, np.array((y, z)) + far * 0.4, np.array((y, z)) + far * 0.75, np.array((y, z)) + far]
    return Loft("sting", [(0, *p, r, r, r) for p, r in zip(at, (6, 6, 5, 4.2, 1.0))], up=(0, 1, 0) if pose == 0x4E else (0, 0, -1), flat=(True, True), sides=(3, 12), share=5)


def wasp(pose, armed=None):
    """armed: with the sting out, as only 4E is."""
    lift, _, legs = POSES[pose]
    parts = [
        tail(pose),
        ridged(Loft("chest", [(0, 96, 98, 16, 16, 16), (0, 98, 88, 28, 28, 25), (0, 98, 74, 42, 41, 36), (0, 96, 54, 53, 48, 46, 0.95, 0.95), (0, 92, 23, 60, 56, 56, 0.92, 0.9), (0, 88, -20, 58, 51, 53, 0.92, 0.9),
                       (0, 82, -58, 52, 44, 48), (0, 77, -86, 41, 37, 42), (0, 75, -106, 26, 25, 30), (0, 75, -120, 14, 14, 17), (0, 75, -128, 9, 9, 9)],
             straight=(0, 0, -1), flat=(True, True), detail=chest_detail, sides=(6, 52), belly=(13 / 32, 0.2))),
        Loft("ruff", [(0, 100, 102, 20, 20, 20), (0, 100, 97, 38, 33, 30), (0, 100, 91, 53, 44, 36), (0, 101, 83, 61, 49, 38), (0, 99, 74, 54, 45, 37), (0, 98, 65, 40, 38, 34)], straight=(0, 0, -1), flat=(True, True),
             sides=(6, 68), detail=ruff_detail, share=1.5),
        ridged(Loft("head", [(0, y + lift, z, w, f, b, *p) for y, z, w, f, b, *p in (
            (130, 126, 0, 0, 0), (127, 127, 16, 14, 12), (118, 131, 38, 32, 25), (102, 135, 54, 42, 34), (82, 138, 60, 47, 44, 0.92, 1), (58, 139, 59, 47, 52, 0.92, 1), (30, 141, 54, 44, 44, 0.92, 1),
            (2, 142, 43, 36, 32), (-20, 142, 32, 24, 20), (-38, 139, 19, 13, 12), (-46, 137, 8, 5, 5), (-48, 137, 0, 0, 0))],
             straight=(0, -1, 0), up=(0, 0, 1), detail=head_detail, sides=(6, 48), share=1.3, belly=(12 / 32, 0.2))),
    ]
    if armed or pose == 0x4E:
        parts.append(sting(pose))
    for i, (knee, foot) in enumerate(legs):
        parts.append(leg(f"leg.{i}", HIPS[i], knee, foot))
    elbows = {1: ((26, 83, 224), (34, 15, 323)), -1: ((-23, 97, 224), (-38, 74, 333))}         # the original's, not alike
    for i, x in enumerate((1, -1)):
        (ex, ey, ez), (tx, ty, tz) = elbows[x]
        parts += [
            Blob(f"eye.{i}", (x * 40, 64 + lift, 154), (x * 3, -47, -6), (x * 9, 3, 25), (x * 20, 1, -11), skin="eye", sides=(6, 36), share=5),
            Loft(f"jaw.{i}", [(x * 22, 8 + lift, 156, 0, 0, 0), (x * 23, 2 + lift, 158, 8, 8, 7), (x * 24, -9 + lift, 160, 11, 11, 9), (x * 23, -22 + lift, 163, 11, 9, 8), (x * 17, -36 + lift, 162, 8, 7, 6), (x * 8, -44 + lift, 158, 5, 4, 4), (x * 1, -47 + lift, 155, 1.5, 1.5, 1.5)],
                 skin="jaw", least=600, up=(0, 0.3, 1), flat=(False, True), sides=(4, 16), share=3),
            Loft(f"feeler.{i}", [(x * 12, 72 + lift, 178, 4.5, 4.5, 4.5), (x * 15, 74 + lift, 186, 4.6, 4.6, 4.6), (ex, ey + lift, ez, 3.9, 3.9, 3.9), (ex + (tx - ex) * 0.12, ey + (ty - ey) * 0.12 + lift, ez + (tz - ez) * 0.12, 3.8, 3.8, 3.8),
                                 (ex + (tx - ex) * 0.6, ey + (ty - ey) * 0.6 + lift, ez + (tz - ez) * 0.6, 4.6, 4.6, 4.6), (tx, ty + lift, tz, 2.2, 2.2, 2.2)], skin="feeler", flat=(True, True), sides=(3, 10), share=3,
                 detail=lambda s, t: (1.3 * np.abs(np.cos(s * np.pi * 14)) ** 0.6 - 1) * smooth(0.36, 0.42, s)),
        ]
    return Variant(pose, "wasp", parts, ATLAS, {"wing": wing_skin, "abdomen": abdomen, "chest": chest, "ruff": ruff, "head": head, "eye": eye, "jaw": jaw, "leg": leg_skin, "feeler": feeler, "sting": sting_skin},
                   handles=4, sheets=[wing(1), wing(-1)], dressed_by=dressed)


def dressed():
    return wasp(0x4D, armed=True)


def make():
    return [wasp(pose) for pose in POSES]


views("bugs.wasp", {f"{pose:02X}": (lambda pose=pose: [wasp(pose)]) for pose in POSES})


# ------------------------------------------------------------------------------- colours: the original's own

LIGHT = 0.66                # the round forms catch more light than the original's flat ones
BLACK, SOOT, GOLD, YELLOW, OCHRE, SLATE = rgb(10, 8, 12), rgb(46, 36, 42), rgb(222, 164, 44), rgb(255, 226, 84), rgb(176, 112, 48), rgb(116, 120, 156)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.8 * bump(h, 1.0, 0.035) * smooth(0.12, 0.2, s) * smooth(0.52, 0.48, s)


# Veins as curves in (u along, v across from the rear edge 0 to the front edge 1 of the sheet), width at the root and at the tip.
VEINS = [([(0, 0.80), (0.16, 0.935), (0.5, 0.955), (0.72, 0.955), (0.90, 0.93)], 0.050, 0.022), ([(0, 0.74), (0.18, 0.86), (0.45, 0.90), (0.62, 0.950)], 0.024, 0.014),
         ([(0, 0.70), (0.20, 0.70), (0.42, 0.66), (0.56, 0.62)], 0.022, 0.012), ([(0, 0.64), (0.18, 0.52), (0.36, 0.36), (0.55, 0.23)], 0.020, 0.010),
         ([(0.44, 0.90), (0.45, 0.78), (0.42, 0.66)], 0.013, 0.012), ([(0.64, 0.95), (0.70, 0.84), (0.80, 0.80), (0.90, 0.80)], 0.015, 0.009),
         ([(0.45, 0.78), (0.58, 0.76), (0.72, 0.70), (0.86, 0.66)], 0.012, 0.009), ([(0.56, 0.62), (0.57, 0.76)], 0.011, 0.010), ([(0.70, 0.84), (0.68, 0.72)], 0.010, 0.010),
         ([(0.56, 0.62), (0.68, 0.56), (0.80, 0.50), (0.93, 0.56)], 0.011, 0.007), ([(0.34, 0.68), (0.34, 0.38)], 0.012, 0.010), ([(0.50, 0.64), (0.53, 0.46), (0.50, 0.27)], 0.010, 0.009),
         ([(0.53, 0.46), (0.66, 0.38), (0.78, 0.33)], 0.010, 0.007), ([(0.02, 0.56), (0.18, 0.34), (0.34, 0.17), (0.50, 0.08)], 0.018, 0.009), ([(0.18, 0.34), (0.24, 0.16), (0.30, 0.04)], 0.011, 0.007),
         ([(0.04, 0.48), (0.10, 0.28), (0.16, 0.12)], 0.011, 0.007), ([(0.34, 0.17), (0.42, 0.06)], 0.009, 0.007)]
ASPECT = 2.6


def wing_skin(u, v):
    rear, front, seam = wing_edge(u)
    veins, warm = np.zeros(u.shape), np.zeros(u.shape)
    for points, root, tip in VEINS:
        d, along = stroke(u * ASPECT, v, [(a * ASPECT, b) for a, b in points])
        w = 0.78 * (root + (tip - root) * along)
        veins = np.maximum(veins, smooth(w * 1.3, w * 0.5, d) * (1 - 0.25 * along))
        warm = np.maximum(warm, smooth(w * 4, w, d))
    hooks = bump(v - seam, 0, 0.011) * smooth(0.63, 0.60, u)                    # where the hind wing hooks on
    veins = np.maximum(veins, hooks * 0.85)
    slope = np.minimum(np.minimum(v - rear, front - v), (0.997 - u) * 1.8)
    fringe = noise(np.stack([u * 240, v * 80, 0 * u], -1), 1.0, 3)
    inside = smooth(-0.006, 0.006, slope - 0.004 * fringe)
    rim = bump(slope, 0.011, 0.013) * (0.6 + 0.4 * fringe)
    line = mix(rgb(158, 158, 104), rgb(238, 230, 146), smooth(0.65, 0.0, u))
    line = mix(line, rgb(226, 170, 66), bump(np.hypot((u - 0.64) * ASPECT, v - 0.935), 0, 0.10) * 0.9)          # the amber spot
    veil = mix(rgb(132, 136, 120), rgb(168, 162, 178), cloud(np.stack([u * 9, v * 4, 0 * u], -1), 1.0, 2))
    veil = mix(veil, rgb(170, 160, 104), smooth(0.70, 0.95, v) * 0.45)
    veil = veil * (0.78 + 0.22 * smooth(0.0, 0.10, slope))[..., None]
    colour = mix(mix(veil, line * 0.55, warm * 0.55), line, np.maximum(veins, rim * 0.8))
    cover = inside * np.maximum(0.46, np.maximum(veins, rim * 0.9))             # below a half: not drawn solid
    return np.dstack([colour, cover])


def gloss(k, along, up, long, wide):
    d = np.hypot((k.s - along) / long, (k.h - up) / wide)
    return smooth(1.0, 0.45, d) * 0.75 + 0.25 * smooth(1.9, 0.5, d)


def abdomen(k):
    s, h = k.s, k.h
    side = smooth(0.95, 0.45, h)                                                # the bands widen and darken down the sides
    base = mix(BLACK, SOOT, cloud(k.p, 16, 3) * 0.55 * smooth(0.3, 0.7, h))
    colour = mix(base, rgb(112, 112, 146), (gloss(k, 0.265, 0.90, 0.055, 0.24) + 0.65 * gloss(k, 0.455, 0.88, 0.05, 0.2) + 0.5 * gloss(k, 0.63, 0.86, 0.045, 0.2)) * 0.62)
    waves = 0.012 * np.cos(h * 2 * np.pi * 2.5) + 0.008 * (noise(k.p, 7, 2) - 0.5)
    middle = bump(h, 1.0, 0.13)
    bands = ((0.130, 0.187, 0.0), (0.395, 0.482, 0.012), (0.630, 0.735, 0.024), (0.845, 1.15, 0.040))            # front and rear edge, notch on the ridge
    for a, b, notch in bands:
        a = a + waves + notch * middle - 0.030 * side * (a > 0.2)
        b = b + 0.5 * waves + 0.010 * side
        on = smooth(a - 0.007, a + 0.007, s) * smooth(b + 0.006, b - 0.006, s)
        q = np.clip((s - a) / np.maximum(b - a, 1e-3), 0, 1)
        gold = ramp(q, (0, OCHRE), (0.16, GOLD), (0.42, YELLOW), (1, mix(GOLD, YELLOW, 0.5)))
        gold = mix(gold, mix(OCHRE, GOLD, 0.55), smooth(0.72, 0.42, h) * 0.75)
        colour = mix(colour, gold, on)
    for a, wide in ((0.605, 0.030), (0.825, 0.022)):                            # black drops in front of a band, beside the ridge
        d = np.hypot((s - a - 0.03) / wide, (h - 0.80) / 0.075)
        colour = mix(colour, BLACK, smooth(1.1, 0.8, d))
    for e in ENDS:
        colour = mix(colour, colour * 0.25, bump(s, e + 0.010, 0.013))
    colour = mix(colour, colour * rgb(140, 118, 112), smooth(0.44, 0.34, h))
    hairs = smooth(0.70, 0.9, noise(np.stack([s * 70, h * 90, 0 * s], -1) * (0.5, 1, 1), 1.0, 5))
    colour = mix(colour, mix(GOLD, colour, 0.4), hairs * 0.22)
    return finish(k, colour * (1 + 0.35 * smooth(0.6, 0.9, s))[..., None])      # the tip faces away from the light


def chest(k):
    s, h, x, z = k.s, k.h, k.p[..., 0], k.p[..., 2]
    velvet = noise(np.stack([s * 60, h * 70, 0 * s], -1), 1.0, 6)
    colour = mix(BLACK, SOOT, velvet * 0.8 * smooth(0.35, 0.7, h))
    shield = smooth(0.60, 0.70, h + 0.10 * bump(s, 0.40, 0.2)) * smooth(0.13, 0.20, s) * smooth(0.555, 0.52, s + 0.07 * (1 - h))
    slate = mix(rgb(76, 78, 108), rgb(158, 162, 200), gloss(k, 0.37, 0.86, 0.10, 0.14))
    colour = mix(colour, slate * (0.86 + 0.24 * velvet)[..., None], shield * 0.92)
    edge = s + 0.30 * (1 - h)                                                   # the gold chevron on the shoulders
    gold = mix(GOLD, YELLOW, bump(edge, 0.30, 0.05))
    colour = mix(colour, gold, smooth(0.235, 0.255, edge) * smooth(0.345, 0.32, edge) * smooth(0.34, 0.46, h) * smooth(1.0, 0.94, h))
    colour = mix(colour, OCHRE, smooth(0.36, 0.375, edge) * smooth(0.41, 0.395, edge) * smooth(0.40, 0.5, h) * smooth(0.80, 0.74, h) * 0.8)
    colour = mix(colour, BLACK, bump(h, 1.0, 0.045) * smooth(0.56, 0.5, s))
    spot = np.maximum(np.abs(z + 62) / 13, np.abs(np.abs(x) - 20) / 14)         # the two gold plates behind the wings
    colour = mix(colour, mix(GOLD, YELLOW, bump(np.abs(x), 18, 14)), smooth(1.05, 0.85, spot) * smooth(0.5, 0.6, h))
    colour = mix(colour, OCHRE, smooth(1.0, 0.7, np.hypot((s - 0.50) / 0.05, (h - 0.52) / 0.07)) * 0.75)        # and one under each wing
    colour = mix(colour, BLACK, bump(s, 0.735, 0.022) * 0.8)
    return finish(k, colour)


def ruff(k):
    hair = noise(np.stack([k.h * 58, k.s * 3, 0 * k.s], -1), 1.0, 3)
    colour = mix(rgb(120, 66, 20), rgb(246, 178, 62), smooth(0.38, 0.62, hair))
    colour = mix(colour, rgb(26, 16, 12), smooth(0.40, 0.24, hair) * 0.85)
    colour = mix(colour, YELLOW, smooth(0.72, 0.95, hair) * 0.6)
    colour = mix(colour, rgb(30, 18, 12), smooth(0.35, 0.1, k.s) * 0.8 + smooth(0.75, 0.98, k.s) * 0.7)
    return finish(k, mix(colour, colour * 0.35, smooth(0.55, 0.2, k.h)))


def head(k):
    x, y = np.abs(k.p[..., 0]), k.p[..., 1] - POSES[0x4D][0]
    front = smooth(0.55, 0.66, k.h)
    colour = mix(BLACK, rgb(54, 42, 44), cloud(k.p, 10, 4) * 0.6)
    d, along = stroke(x, y, [(14, 104), (12, 90), (9, 72), (6, 58)])             # a gold blaze down the forehead, split in the middle
    colour = mix(colour, mix(OCHRE, YELLOW, bump(y, 90, 24)), smooth(1.15, 0.8, d / (6.5 - 3.5 * along)) * front)
    d = np.hypot((x - 13) / 5.5, (y - 45) / 4.5)                                 # two gold drops under it
    colour = mix(colour, YELLOW, smooth(1.15, 0.8, d) * front)
    d, along = stroke(x, y, [(20, 100), (24, 84), (22, 66), (24, 46)])           # a line along each eye
    colour = mix(colour, mix(OCHRE, GOLD, bump(y, 76, 40)), smooth(3.4, 2.0, d) * front)
    shield = np.maximum((x - np.interp(y, (-18, 2, 30, 42), (17, 25, 21, 9))) / 3, np.abs(y - 13) / 31 * 6 - 5)
    colour = mix(colour, mix(GOLD, YELLOW, bump(np.hypot((x - 11) / 12, (y - 20) / 20), 0, 1.0)), smooth(0.6, -0.4, shield) * front)
    colour = mix(colour, rgb(60, 36, 16), smooth(2.0, 0.8, x) * front * bump(y, 14, 40))                         # its dark middle line
    lip = smooth(-18, -21, y) * front
    colour = mix(colour, mix(GOLD, YELLOW, 0.4), lip * smooth(24, 18, x) * smooth(1, 3, x))
    cheek = bump(k.h, 0.47, 0.075) * smooth(112, 96, y) * smooth(-24, -8, y)                                    # the band behind the eye
    colour = mix(colour, mix(OCHRE, GOLD, 0.7) * (0.9 + 0.5 * noise(k.p, 8, 9))[..., None], cheek)
    pits = cells(k.s * 40, k.h * 34, 8)[0]
    return finish(k, colour * ((0.94 + 0.09 * smooth(0.1, 0.4, pits)) * (1.15 + 0.35 * smooth(40, -20, y)))[..., None])     # the face looks down


def eye(k):
    near, second = cells(k.s * 19, k.h * 13, 4)
    facets = smooth(0.03, 0.4, second - near)
    colour = ramp(k.h, (0, rgb(24, 22, 36)), (0.4, rgb(62, 64, 92)), (0.72, SLATE), (1, rgb(150, 154, 190)))
    colour = colour * (0.66 + 0.38 * facets)[..., None]
    colour = mix(colour, rgb(26, 22, 34), smooth(0.13, 0.05, k.s) + smooth(0.88, 0.95, k.s))
    colour = mix(colour, rgb(244, 246, 255), bump(np.hypot((k.s - 0.33) * 1.3, (k.h - 0.76) * 0.9), 0, 0.17) * 0.95)
    colour = mix(colour, rgb(206, 210, 236), bump(np.hypot((k.s - 0.62) * 1.2, (k.h - 0.72) * 1.0), 0, 0.12) * 0.55)
    return finish(k, colour)


def jaw(k):
    colour = ramp(k.s, (0, OCHRE), (0.15, GOLD), (0.4, YELLOW * 1.2), (0.62, GOLD), (0.74, rgb(70, 36, 14)), (1, rgb(20, 10, 8)))
    return finish(k, mix(colour, colour * 0.35, smooth(0.45, 0.1, k.h)))


def leg_skin(k):
    colour = ramp(k.s, (0, BLACK), (0.13, SOOT), (0.17, rgb(150, 112, 34)), (0.36, rgb(186, 146, 46)), (0.44, rgb(120, 84, 24)), (0.50, rgb(196, 160, 56)), (0.72, rgb(176, 138, 44)), (0.95, rgb(120, 88, 34)), (1, BLACK))
    stripe = np.maximum(bump(k.h, 0.66, 0.10), smooth(0.36, 0.16, k.h)) * smooth(0.14, 0.2, k.s) * smooth(0.80, 0.74, k.s)
    colour = mix(colour, rgb(34, 24, 14), stripe * (0.55 + 0.45 * noise(np.stack([k.s * 46, k.h * 6, 0 * k.s], -1), 1.0, 4)))   # dark streaks along
    colour = mix(colour, rgb(250, 220, 120), bump(k.h, 0.88, 0.14) * (bump(k.s, 0.31, 0.12) + 0.8 * bump(k.s, 0.60, 0.1)) * 0.55)
    for at in (0.125, 0.455, 0.785, 0.85, 0.905, 0.955):
        colour = mix(colour, rgb(24, 16, 10), bump(k.s, at, 0.016) * 0.9)
    return finish(k, colour)


def feeler(k):
    colour = ramp(k.s, (0, rgb(150, 124, 40)), (0.30, rgb(120, 108, 34)), (0.42, rgb(140, 134, 24)), (1, rgb(176, 172, 24)))
    return finish(k, colour * (0.55 + 0.5 * np.abs(np.cos(k.s * np.pi * 14)) ** 0.6 * (0.5 + 0.5 * k.h))[..., None], 0.6)


def sting_skin(k):
    return finish(k, ramp(k.s, (0, rgb(20, 12, 8)), (0.25, rgb(90, 64, 24)), (0.6, rgb(220, 206, 104)), (1, rgb(255, 252, 170))))
