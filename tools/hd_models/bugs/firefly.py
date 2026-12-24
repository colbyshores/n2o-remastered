"""The firefly. The game draws it as several models: 79 (wing cases closed) or 7A (flying, cases raised, wings beating), with
78, its six legs, in both, and 7B, the lamp, in flight; the game makes the lamp brighter and darker. All four wear one picture,
to the byte. check.py and sheets.py take one of the two as the game shows them: firefly.79 = 79 + 78, firefly.7A = 7A + 78 + 7B."""
import numpy as np

import ink
import insect
from bugs.wasp import Ridged, ridged, views
from ink import bump, cells, cloud, mix, noise, ramp, rgb, smooth, stroke
from insect import Insect
from kit import Atlas, Blob, Loft, Sheet

ATLAS = Atlas({"wing": (0, 0, 136, 320), "case": (136, 0, 160, 320), "shell": (296, 0, 104, 320), "leg": (400, 0, 48, 320), "feeler": (448, 0, 32, 160), "jaw": (480, 0, 32, 160), "nose": (448, 160, 64, 64),
               "eye": (448, 224, 64, 96), "head": (0, 320, 144, 192), "thorax": (144, 320, 128, 192), "abdomen": (272, 320, 120, 192), "lamp": (392, 320, 120, 192)})

LEGS = [((-31, 17, 35), (-98, 30, 89), (-155, -78, 143)), ((-30, 17, 10), (-114, 30, -12), (-187, -78, -56)), ((-29, 17, -20), (-97, 30, -72), (-150, -78, -142)),
        ((31, 17, 40), (95, 30, 94), (152, -78, 152)), ((28, 17, 17), (112, 30, -5), (184, -78, -49)), ((32, 17, -12), (98, 30, -70), (145, -78, -143))]
# Wing corners: front root, front tip (outer handle), rear root, rear tip (inner handle); right, left.
WINGS = {1: ((30, 43, 32), (182, 249, -46), (6, 61, -36), (167, 238, -141)), -1: ((-30, 43, 32), (-203, 249, -61), (-6, 61, -36), (-170, 238, -132))}
# The feelers of the two poses: elbow and tip, right and left.
FEELERS = {0x7A: {1: ((59, 25, 222), (111, 7, 295)), -1: ((-53, 27, 219), (-100, 12, 299))}, 0x79: {1: ((59, -41, 220), (110, -68, 291)), -1: ((-52, -38, 218), (-100, -63, 295))}}


class Firefly(Ridged):
    """The lamp shines by itself: no painted light on it."""

    def tessellate(self, budget):
        mesh = insect.painted(super().tessellate(budget))
        x, y, w, h = self.atlas.plan["lamp"]
        uv = mesh.v["uv"] * self.atlas.SIZE
        mesh.v["color"][((uv >= (x, y)) & (uv <= (x + w, y + h))).all(1)] = 128
        self.levels[budget] = mesh
        return mesh

    def bake(self):
        self.texture = picture()
        return self.texture


PICTURE = []


def picture():
    """Painted on the flying insect with everything it has; the closed wing cases come from the other one."""
    if not PICTURE:
        baked = []
        for parts, sheets, skins in ((flying() + legs() + lamp(), [wing(1), wing(-1)], set(PAINT) - {"case"}), (landed() + legs(), [], {"case"})):
            whole = Ridged(0x7A, "firefly", parts, ATLAS, {k: v for k, v in PAINT.items() if k in skins}, 0, sheets=sheets)
            whole.tessellate(insect.LEVELS[0])
            baked.append(Insect.bake(whole).copy())
        x, y, w, h = ATLAS.plan["case"]
        baked[0][y:y + h, x:x + w] = baked[1][y:y + h, x:x + w]
        PICTURE.append(baked[0])
    return PICTURE[0]


# ------------------------------------------------------------------------------- shapes

def bow(p):
    """The head of the flying insect, turned down and set lower for the one on the wall."""
    a = np.radians(-22.5)
    y, z = p[1] - 50, p[2] - 131
    return np.array((p[0], 24 + y * np.cos(a) + z * np.sin(a), 131 - y * np.sin(a) + z * np.cos(a)))


def turned(p):
    return bow(np.array(p, float)) - bow(np.zeros(3))


def stay(p):
    return np.array(p, float)


def head(pose):
    at, way = (bow, turned) if pose == 0x79 else (stay, stay)
    rows = [(24, 112, 30, 22, 19), (23, 124, 40, 29, 24), (22, 137, 43, 31, 26), (20, 152, 40, 30, 27), (16, 166, 36, 27, 26), (10, 179, 30, 21, 22), (4, 189, 24, 14, 16), (1, 195, 16, 9, 10), (0, 199, 0, 0, 0)]
    parts = [ridged(Loft("head", [(*at((0, y, z)), *size) for y, z, *size in rows], straight=way((0, -0.2, 0.98)), up=way((0, 0.98, 0.2)), flat=(True, False), detail=head_detail, sides=(6, 44), belly=(13 / 32, 0.24), share=1.2)),
             Blob("nose", at((0, 10, 189)), way((0, -18, 5)), way((0, 4, 13)), (17, 0, 0), skin="nose", least=600, sides=(8, 32), share=14)]
    for i, x in enumerate((1, -1)):
        elbow, tip = (np.array(p, float) for p in FEELERS[pose][x])
        root = at((x * 25, 13, 184))
        parts += [
            Blob(f"eye.{i}", at((x * 28, 26, 167)), way((x * -9, -9, 14)), way((x * 7, 9, 8)), way((x * 7, -8, 0)), skin="eye", least=600, sides=(5, 32), share=6),
            Loft(f"jaw.{i}", [(*at((x * a, y, z)), r, r * 0.8, r * 0.8) for a, y, z, r in ((13, -9, 180, 6), (15, -14, 189, 6), (12, -17, 196, 5), (4, -18, 200, 1.6))], skin="jaw", least=1200, flat=(True, True), sides=(3, 12), share=2),
            Loft(f"feeler.{i}", [(*p, r, r, r) for p, r in ((root - (elbow - root) * 0.15, 4.4), (root + (elbow - root) * 0.12, 4.8), (root + (elbow - root) * 0.3, 3.6), (elbow, 4.0), (elbow + (tip - elbow) * 0.5, 3.4), (tip, 1.6))],
                 skin="feeler", flat=(True, True), sides=(3, 10), share=3, detail=lambda s, t: 1.4 * np.abs(np.cos(s * np.pi * 13)) ** 0.6 - 1.0),
        ]
    return parts


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -2.0 * bump(h, 1.0, 0.05) * smooth(0.62, 0.55, s) - 2.0 * bump(s - 0.05 * (h - 0.7), 0.33, 0.03) * smooth(0.35, 0.5, h) + 1.6 * bump(np.abs(h - 0.80), 0, 0.06) * bump(s, 0.50, 0.14)


def case_shape(s, t, x, y):
    seam = np.maximum(0, 1 - np.abs(t - 0.5) / 0.05) ** 1.5 * smooth(0.04, 0.12, s)
    return x, y - 5 * seam * smooth(1.0, 0.85, s)


def case_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    on = smooth(0.46, 0.54, h) * smooth(0.985, 0.95, h) * smooth(0.06, 0.16, s) * smooth(0.97, 0.88, s)
    return 1.6 * on * np.cos((h - 0.46) / 0.54 * 2 * np.pi * 5) + 2.0 * bump(h, 0.44, 0.035) * smooth(0.05, 0.12, s) - 1.4 * smooth(0.40, 0.3, h) * np.maximum(0, np.cos(s * 2 * np.pi * 8)) ** 8


def shell_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return smooth(0.5, 0.6, h) * smooth(0.04, 0.14, s) * smooth(0.98, 0.88, s) * 1.6 * np.cos((h - 0.5) * 2 * np.pi * 5) + 1.4 * bump(h, 0.50, 0.05)


def landed():
    """79: the wing cases closed over everything but the lamp's end."""
    parts = head(0x79) + [
        ridged(Loft("case", [(0, 0, 122, 27, 16, 14), (0, 4, 108, 37, 25, 21), (0, 11, 82, 44, 33, 27), (0, 17, 49, 50, 38, 32), (0, 27, 0, 58, 45, 40), (0, 37, -50, 64, 50, 45, 0.93, 0.95), (0, 42, -95, 65, 51, 45, 0.93, 0.95),
                             (0, 48, -145, 60, 47, 40, 0.93, 0.95), (0, 53, -185, 53, 42, 36), (0, 57, -212, 44, 34, 29), (0, 59, -231, 33, 23, 20), (0, 59, -243, 18, 12, 11), (0, 59, -248, 0, 0, 0)],
                    straight=(0, 0, -1), flat=(True, False), shape=case_shape, detail=case_detail, sides=(6, 56), belly=(13 / 32, 0.2), share=0.9)),
        Loft("lamp", [(0, 36, -150, 30, 22, 19), (0, 37, -190, 36, 25, 22), (0, 41, -222, 35, 25, 21), (0, 45, -242, 30, 20, 17), (0, 47, -254, 17, 12, 10), (0, 48, -260, 0, 0, 0)], straight=(0, 0, -1), flat=(True, False),
             sides=(5, 30), share=0.6, detail=lamp_detail),
    ]
    return parts


def elytron(side):
    """A raised wing case: a thin, arched blade."""
    rows = [(22, 33, 98, 13, 5, 5), (45, 46, 84, 30, 10, 6), (85, 70, 61, 36, 14, 5), (140, 101, 24, 38, 15, 5), (190, 127, -17, 38, 15, 5), (235, 148, -60, 36, 13, 4), (267, 163, -92, 31, 10, 4), (284, 171, -110, 26, 8, 3),
            (293, 175, -121, 20, 6, 3), (296, 177, -125, 15, 4, 2)]            # cut off square, as in the original
    return Loft(f"shell.{side}", [(side * x, *r) for x, *r in rows], skin="shell", up=(side * 0.2, 0.47, 0.86), flat=(True, True), detail=shell_detail, sides=(4, 28), share=5)


def flying():
    """7A: the wing cases raised, the back bare; the lamp is 7B."""
    return head(0x7A) + [
        Loft("thorax", [(0, 23, 124, 30, 22, 20), (0, 25, 112, 40, 28, 26), (0, 28, 88, 45, 33, 30), (0, 29, 45, 46, 34, 31), (0, 29, 8, 43, 33, 31), (0, 27, -12, 36, 28, 27), (0, 26, -22, 28, 22, 21)], straight=(0, 0, -1),
             flat=(True, True), detail=thorax_detail, sides=(6, 44), belly=(13 / 32, 0.24)),
        Loft("abdomen", [(0, 26, -2, 34, 26, 26), (0, 24, -20, 44, 34, 33), (0, 21, -58, 51, 39, 39), (0, 19, -98, 54, 41, 40), (0, 19, -134, 53, 39, 38), (0, 19, -150, 50, 37, 36), (0, 19, -160, 42, 31, 30)], straight=(0, 0, -1),
             flat=(True, True), detail=abdomen_detail, sides=(6, 48), belly=(13 / 32, 0.24)),
        elytron(1), elytron(-1),
    ]


def thorax_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.6 * bump(h, 1.0, 0.05) - 2.0 * bump(s, 0.60, 0.03) * smooth(0.4, 0.5, h) - 1.6 * bump(h, 0.45, 0.05)


PLATES = (0.30, 0.56, 0.80)


def abdomen_detail(s, t):
    out = 0.0
    for e in PLATES:
        out = out + 2.6 * np.where(s < e, smooth(e - 0.18, e - 0.01, s), smooth(e + 0.02, e, s))
    return out


def lamp_detail(s, t):
    return 2.4 * np.where(s < 0.55, smooth(0.25, 0.54, s), smooth(0.58, 0.55, s)) - 1.0 * bump(2 * np.minimum(t, 1 - t), 0.42, 0.05)


def lamp():
    return [Loft("lamp", [(0, 19, -142, 47, 34, 34), (0, 19, -152, 53, 38, 38), (0, 18, -178, 53, 38, 37), (0, 16, -206, 47, 34, 31), (0, 14, -230, 38, 27, 23), (0, 11, -247, 27, 19, 15), (0, 8, -257, 14, 10, 8), (0, 7, -262, 0, 0, 0)],
                 straight=(0, 0, -1), flat=(True, False), detail=lamp_detail, sides=(6, 44))]


def leg(name, hip, knee, foot):
    j = [np.array(p, float) for p in (hip, knee, foot)]
    out = np.array((np.sign(hip[0]), 0, 0.0))
    rows = []
    for a, q, r, off in ((0, 0.0, 9, 0), (0, 0.14, 11, 0), (0, 0.26, 9, 0), (0, 0.55, 13, 0), (0, 0.82, 13, 0), (0, 0.97, 10, 0), (1, 0.06, 9, 0), (1, 0.28, 11, 1), (1, 0.50, 10.5, 1), (1, 0.565, 6.5, 0), (1, 0.72, 7.5, 0),
                         (1, 0.92, 6.2, 0), (1, 0.97, 5.0, 4), (1, 0.985, 2.0, 13)):
        rows.append((*(j[a] + (j[a + 1] - j[a]) * q + out * off), r, r, r))
    return Loft(name, rows, skin="leg", flat=(True, True), detail=leg_detail, sides=(3, 16), share=1)


TOES = (0.775, 0.825, 0.875, 0.92)


def leg_detail(s, t):
    spines = np.maximum(0, np.cos(s * 2 * np.pi * 30)) ** 4 * smooth(0.46, 0.5, s) * smooth(0.96, 0.93, s) * bump(np.abs(np.minimum(t, 1 - t) - 0.12), 0.0, 0.09)
    return 4.0 * spines - 2.0 * sum(bump(s, at, 0.013) for at in TOES) - 1.6 * bump(s, 0.145, 0.016) - 2.0 * bump(s, 0.425, 0.016)


def legs():
    return [leg(f"leg.{i}", *joints) for i, joints in enumerate(LEGS)]


def wing_edge(u):
    """(rear, front) edge at u, 0..1 along the sheet: a long blade with a round tip and a notch, as folded wings have."""
    u = np.asarray(u, float)
    tip = np.clip((u - 0.70) / 0.288, 0, 1)
    ro = 1 - np.sqrt(np.maximum(1 - tip ** 2.2, 0))
    rear = np.interp(u, (0, 0.04, 0.10, 0.20, 0.34, 0.56, 0.605, 0.64, 0.70, 1), (0.52, 0.30, 0.16, 0.055, 0.012, 0.010, 0.03, 0.10, 0.12, 0.13)) + 0.40 * ro
    return rear, 0.80 + 0.175 * smooth(0.0, 0.16, u) - 0.43 * ro


def wing(side):
    """A sheet between the original's four corners, a little arched; its texture holds the outline."""
    front_root, front_tip, rear_root, rear_tip = (np.array(p, float) for p in WINGS[side])

    def form(u, v):
        a, b = np.asarray(u, float)[..., None], np.asarray(v, float)[..., None]
        p = (rear_root * (1 - a) + rear_tip * a) * (1 - b) + (front_root * (1 - a) + front_tip * a) * b
        return p + np.array((-0.8 * side, 0.6, 0.0)) * (8 * np.sin(np.pi * b) * np.sin(np.pi * np.clip(a, 0, 1)))

    def weights(p, s, uv):
        u, v = uv[:, 1], uv[:, 0]
        return np.tile((0, 2) if side > 0 else (1, 3), (len(p), 1)), np.stack([u * v, u * (1 - v)], 1)
    return Sheet(f"wing.{side}", form, {12000: (24, 10), 1200: (6, 3), 600: (4, 2), 300: (2, 1)}, skin="wing", weights=weights)


SHARE = {0x78: 0.32, 0x7B: 0.10, 0x79: 0.70, 0x7A: 0.60}     # of the triangles of the whole; the legs' steps are coarse


def model(number):
    parts = {0x79: landed, 0x7A: flying, 0x78: legs, 0x7B: lamp}[number]()
    return Firefly(number, "firefly", parts, ATLAS, PAINT, handles=4 if number == 0x7A else 0, sheets=[wing(1), wing(-1)] if number == 0x7A else [], share=SHARE[number])


def make():
    return [model(n) for n in (0x79, 0x7A, 0x78, 0x7B)]


views("bugs.firefly", {"79": lambda: [model(0x79), model(0x78)], "7A": lambda: [model(0x7A), model(0x78), model(0x7B)]})


# ------------------------------------------------------------------------------- colours: the original's own

LIGHT = 0.58                # the round forms catch more light than the original's flat ones
BARK, UMBER, BRONZE, TAN, SAND, CREAM = rgb(34, 21, 2), rgb(58, 42, 4), rgb(98, 72, 6), rgb(138, 114, 74), rgb(178, 154, 134), rgb(230, 220, 202)


def finish(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def spot(k, along, up, long, wide):
    d = np.hypot((k.s - along) / long, (k.h - up) / wide)
    return smooth(1.0, 0.0, d)


def lacquer(x):
    return ramp(x, (0, BARK), (0.22, UMBER), (0.45, BRONZE), (0.64, TAN), (0.82, SAND), (1, CREAM))


def stripes(across, s, k):
    """Polished ribs, dark between: a long shine near the shoulders that breaks up along the ribs."""
    rib = 0.5 + 0.5 * np.cos(across * 2 * np.pi * 5)
    grain = noise(np.stack([s * 9, across * 60, 0 * s], -1), 1.0, 4)
    reach = 0.16 + 0.30 * grain                             # how far the shine runs down each rib
    shine = smooth(0.02, 0.10, s) * smooth(reach + 0.22, 0.10, s)
    fine = noise(np.stack([s * 60, across * 90, 0 * s], -1), 1.0, 9)
    return np.clip(0.16 + 0.20 * rib * smooth(0.99, 0.8, s) + 0.10 * (grain - 0.5) + 0.06 * (fine - 0.5) + shine * (0.08 + 0.56 * rib) - 0.10 * smooth(0.5, 1.0, s), 0, 1)


def case(k):
    x = stripes((k.h - 0.46) / 0.54, k.s, k) * smooth(0.40, 0.50, k.h)
    x = x + 0.20 * bump(k.h, 0.62, 0.12) * bump(k.s, 0.30, 0.3) + 0.34 * bump(k.s, 0.17, 0.17) * smooth(0.55, 0.85, k.h)      # the pale shoulders
    colour = lacquer(np.clip(x, 0, 1))
    colour = mix(colour, BARK * 0.5, bump(k.h, 1.0, 0.030) * 0.9)
    colour = mix(colour, BRONZE, bump(k.h, 0.44, 0.03) * 0.8 * smooth(0.05, 0.12, k.s))
    under = mix(BLACK, rgb(112, 112, 118), bump((k.s * 8) % 1, 0.5, 0.16) * (0.35 + 0.65 * smooth(0.25, 0.05, k.h)) * smooth(0.30, 0.36, k.s))
    under = mix(BRONZE * 0.7, under, smooth(0.24, 0.30, k.s))
    colour = mix(colour, under, smooth(0.42, 0.37, k.h))
    return finish(k, colour)


def shell(k):
    x = stripes(k.h, k.s * 0.92, k) + 0.19 * smooth(0.02, 0.12, k.s) * smooth(0.55, 0.15, k.s) * smooth(0.55, 0.7, k.h) * smooth(1.0, 0.86, k.h)
    colour = lacquer(np.clip(x, 0, 1))
    colour = mix(colour, BRONZE, bump(k.h, 0.52, 0.05) * 0.7)
    lit = mix(UMBER, rgb(64, 78, 14), 0.6) * (0.8 + 0.4 * noise(k.p, 9, 6))[..., None]                          # the inside catches the lamp's green
    colour = mix(colour, lit, smooth(0.48, 0.40, k.h))
    return finish(k, colour)


def thorax(k):
    x = 0.25 + 0.75 * spot(k, 0.26, 0.90, 0.22, 0.40) + 0.25 * spot(k, 0.50, 0.70, 0.30, 0.35) + 0.12 * (cloud(k.p, 12, 5) - 0.5)
    colour = lacquer(np.clip(x, 0, 1))
    colour = mix(colour, BARK * 0.6, bump(k.s, 0.60, 0.035) * smooth(0.38, 0.5, k.h) * 0.9)
    colour = mix(colour, BARK, bump(k.h, 1.0, 0.04) * 0.6)
    return finish(k, mix(colour, colour * 0.45, smooth(0.42, 0.28, k.h)))


BLACK = rgb(8, 8, 14)


def abdomen(k):
    colour = mix(BLACK, rgb(26, 26, 34), cloud(k.p, 14, 3) * 0.6)
    for a in (0.0, *PLATES):                                                    # a white hem and a soft shine on every plate
        q = k.s - a
        colour = mix(colour, mix(rgb(70, 70, 76), rgb(216, 216, 222), smooth(0.65, 0.95, k.h)), bump(q, 0.050, 0.020) * smooth(0.36, 0.5, k.h) * 0.95)
        shine = np.hypot((q - 0.135) / 0.060, (k.h - 0.96) / 0.30)
        colour = mix(colour, mix(rgb(96, 96, 102), rgb(214, 214, 220), smooth(0.6, 0.1, shine)), smooth(1.0, 0.55, shine) * 0.95)
        colour = mix(colour, rgb(110, 110, 118), smooth(1.0, 0.4, np.hypot((q - 0.135) / 0.055, (k.h - 0.52) / 0.09)) * 0.7)
    return finish(k, mix(colour, colour * 0.5, smooth(0.42, 0.28, k.h)))


def lamp_skin(k):
    """Not lit by anything: what is painted here is what shines."""
    glow = 0.5 + 0.5 * smooth(0.2, 0.9, k.h)
    colour = mix(rgb(0, 176, 6), rgb(16, 250, 20), glow)
    inner = np.maximum(bump(k.s, 0.36, 0.17), bump(k.s, 0.72, 0.14)) * bump(k.h, 0.9, 0.42)
    colour = mix(colour, rgb(176, 255, 130), inner * 0.75)
    colour = mix(colour, rgb(0, 92, 8), bump(k.s, 0.565, 0.026) * 0.95)
    colour = mix(colour, rgb(0, 30, 6), smooth(0.16, 0.09, k.s) * 0.95)
    mottled = cells(k.s * 26, k.h * 22, 5)[0]
    return np.clip(colour * (0.93 + 0.10 * smooth(0.6, 0.1, mottled))[..., None] * (1 + 0.5 * np.clip(k.emboss, -0.4, 0.4))[..., None], 0, 1)


def head_skin(k):
    y = k.s
    x = 0.20 + 0.10 * (cloud(k.p, 8, 5) - 0.5) + 0.75 * bump(k.h, 0.87, 0.06) * bump(y, 0.40, 0.24) + 0.55 * bump(k.h, 1.0, 0.035) * bump(y, 0.22, 0.12) + 0.35 * spot(k, 0.55, 0.62, 0.2, 0.18) + 0.25 * spot(k, 0.18, 0.7, 0.12, 0.3)
    colour = lacquer(np.clip(x, 0, 1))
    around = np.hypot((y - 0.62) * 1.0, (k.h - 0.72) * 1.0)
    colour = mix(colour, BLACK, bump(around, 0.0, 0.20) * 0.95)                                                # dark round the eye
    slit = np.hypot((y - 0.62) * 0.8 + (k.h - 0.72) * 0.4, (k.h - 0.72) * 1.3 - (y - 0.62) * 0.6)
    colour = mix(colour, rgb(200, 200, 210), smooth(0.075, 0.03, slit) * 0.9)                                    # eye and nose themselves, for the far level
    colour = mix(colour, SAND, smooth(0.13, 0.05, np.hypot((y - 0.88) * 0.9, (k.h - 1.0) * 0.4)))
    colour = mix(colour, BLACK, bump(y - 0.05 * (k.h - 0.7), 0.33, 0.035) * smooth(0.35, 0.5, k.h) * smooth(0.95, 0.75, k.h) * 0.9)
    colour = mix(colour, BLACK, bump(np.hypot((y - 0.83) * 1.6, (k.h - 1.0) * 0.8), 0.30, 0.06) * 0.7)            # and round the nose
    colour = mix(colour, rgb(42, 12, 8), smooth(0.44, 0.34, k.h) * 0.85)
    pits = cells(k.s * 34, k.h * 30, 8)[0]
    return finish(k, colour * (0.88 + 0.16 * smooth(0.1, 0.4, pits))[..., None])


def nose(k):
    d = np.hypot((k.s - 0.40) * 1.3, (k.h - 0.92) * 0.7)
    colour = lacquer(np.clip(0.92 - 1.35 * d + 0.08 * (cloud(k.p, 4, 2) - 0.5), 0.12, 1))
    small = np.hypot((k.s - 0.86) / 0.10, (k.h - 1.0) / 0.34)
    colour = mix(colour, BLACK, bump(small, 1.1, 0.35) * 0.8)
    colour = mix(colour, SAND, smooth(0.9, 0.3, small))
    return finish(k, colour)


def eye(k):
    near, second = cells(k.s * 13, k.h * 11, 4)
    facets = smooth(0.03, 0.4, second - near)
    colour = mix(BLACK, rgb(62, 62, 72), facets * smooth(0.3, 0.8, k.h) * 0.6)
    colour = mix(colour, rgb(240, 240, 246), bump(np.hypot((k.s - 0.46) * 0.55 + (k.h - 0.80) * 0.5, (k.h - 0.80) * 1.5 - (k.s - 0.46) * 0.9), 0, 0.19) * 0.95)
    colour = mix(colour, rgb(150, 150, 162), bump(np.hypot(k.s - 0.66, k.h - 0.72), 0, 0.12) * 0.7)
    return finish(k, colour)


def jaw(k):
    colour = ramp(k.s, (0, UMBER), (0.4, rgb(120, 78, 24)), (0.7, rgb(70, 34, 14)), (1, BLACK))
    return finish(k, mix(colour, colour * 0.4, smooth(0.45, 0.1, k.h)))


def leg_skin(k):
    s, up = k.s, bump(k.h, 0.86, 0.36)
    x = 0.20 + 0.14 * up + up * (0.78 * bump(s, 0.355, 0.075) + 0.34 * bump(s, 0.24, 0.14) + 0.74 * bump(s, 0.60, 0.07) + 0.34 * bump(s, 0.51, 0.10)) + 0.55 * up * sum(bump(s, a, 0.022) for a in (0.75, 0.80, 0.85, 0.90, 0.945))
    colour = lacquer(np.clip(x + 0.08 * (cloud(k.p, 6, 5) - 0.5), 0, 1))
    for at in (0.145, 0.425, 0.695, *TOES):
        colour = mix(colour, BLACK, bump(s, at, 0.017) * 0.92)
    colour = mix(colour, BLACK, smooth(0.95, 0.99, s) * 0.7)
    return finish(k, mix(colour, colour * 0.35, smooth(0.5, 0.2, k.h)))


def feeler(k):
    colour = ramp(k.s, (0, rgb(80, 36, 26)), (0.35, rgb(108, 64, 28)), (0.6, rgb(150, 110, 28)), (1, rgb(186, 146, 34)))
    return finish(k, colour * (0.6 + 0.45 * np.abs(np.cos(k.s * np.pi * 13)) ** 0.6 * (0.4 + 0.6 * k.h))[..., None], 0.6)


# Veins as curves in (u along, v from the rear edge 0 to the front edge 1 of the blade), width at the root and at the tip.
VEINS = [([(0, 0.92), (0.4, 0.97), (0.8, 0.965), (0.98, 0.70)], 0.048, 0.018), ([(0, 0.84), (0.25, 0.86), (0.55, 0.88), (0.80, 0.90)], 0.028, 0.012), ([(0, 0.76), (0.25, 0.74), (0.52, 0.76), (0.60, 0.62), (0.50, 0.55), (0.36, 0.60)], 0.022, 0.010),
         ([(0.60, 0.62), (0.78, 0.58), (0.97, 0.52)], 0.015, 0.008), ([(0, 0.68), (0.20, 0.52), (0.42, 0.40), (0.62, 0.38), (0.92, 0.28)], 0.022, 0.009), ([(0, 0.60), (0.16, 0.38), (0.34, 0.24), (0.56, 0.14)], 0.018, 0.009),
         ([(0.42, 0.40), (0.50, 0.55)], 0.011, 0.010), ([(0.70, 0.60), (0.70, 0.89)], 0.011, 0.009), ([(0.30, 0.47), (0.34, 0.24)], 0.010, 0.009), ([(0.02, 0.54), (0.10, 0.28), (0.22, 0.10)], 0.013, 0.007)]
ASPECT = 2.6


def wing_skin(u, v):
    rear, front = wing_edge(u)
    veins, warm = np.zeros(u.shape), np.zeros(u.shape)
    for points, root, tip in VEINS:
        at = [wing_edge(a) for a, _ in points]
        d, along = stroke(u * ASPECT, v, [(a * ASPECT, r + (f - r) * b) for (a, b), (r, f) in zip(points, at)])
        w = 0.78 * (root + (tip - root) * along)
        veins = np.maximum(veins, smooth(w * 1.3, w * 0.5, d) * (1 - 0.2 * along))
        warm = np.maximum(warm, smooth(w * 4, w, d))
    slope = np.minimum(np.minimum(v - rear, front - v), (0.997 - u) * 1.8)
    fringe = noise(np.stack([u * 210, v * 80, 0 * u], -1), 1.0, 3)
    inside = smooth(-0.006, 0.006, slope - 0.005 * fringe)
    rim = bump(slope, 0.012, 0.014) * (0.6 + 0.4 * fringe)
    line = mix(rgb(120, 236, 104), rgb(206, 255, 132), smooth(0.55, 0.0, u))
    veil = mix(rgb(108, 216, 122), rgb(158, 250, 156), cloud(np.stack([u * 9, v * 4, 0 * u], -1), 1.0, 2))
    veil = veil * (0.80 + 0.20 * smooth(0.0, 0.10, slope))[..., None]
    colour = mix(mix(veil, line * 0.6, warm * 0.6), line, np.maximum(veins, rim * 0.85))
    return np.dstack([colour, inside * np.maximum(0.46, np.maximum(veins, rim * 0.9))])                         # below a half: not drawn solid


PAINT = {"wing": wing_skin, "case": case, "shell": shell, "leg": leg_skin, "feeler": feeler, "jaw": jaw, "nose": nose, "eye": eye, "head": head_skin, "thorax": thorax, "abdomen": abdomen, "lamp": lamp_skin}
