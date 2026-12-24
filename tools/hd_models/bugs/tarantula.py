"""The tarantula, model 4B: brown, hairy, eight red eyes. Its hair stands out from the legs and the body on cut-out strips,
as on the original's legs."""
import numpy as np

import ink
from bugs.family import Fur, Kin, strands
from ink import bump, cloud, mix, noise, ramp, rgb, smooth
from kit import Atlas, Blob, Loft, limb, unit

ATLAS = Atlas({"leg": (0, 0, 136, 512), "fringe": (136, 0, 56, 512), "tuft": (192, 0, 32, 512), "abdomen": (224, 0, 288, 248),
               "chest": (224, 248, 208, 264), "palp": (432, 248, 80, 144), "fang": (432, 392, 80, 72),
               "eye": (432, 464, 80, 48)})

# (knee, foot) in the game's order (k_tarantula), y up, and where the leg meets the body
LEGS = [((122, 44, -132), (180, -65, -290), (30, -46, -34)), ((117, 44, -50), (237, -71, -131), (35, -45, -14)), ((84, 46, 46), (226, -69, 138), (34, -45, 8)),
        ((72, 44, 146), (125, -72, 303), (26, -45, 27)), ((-127, 45, -122), (-200, -65, -276), (-30, -46, -34)), ((-125, 46, -40), (-272, -72, -110), (-35, -45, -14)),
        ((-88, 44, 44), (-225, -68, 133), (-34, -45, 8)), ((-72, 45, 147), (-116, -72, 302), (-26, -45, 27))]
LIMB = [(0.0, 8), (0.10, 11), (0.17, 8.5), (0.30, 10.5, 0, 1), (0.60, 11.5, 0, 2), (0.90, 10.5, 0, 2), (1.0, 11.5), (1.10, 10), (1.18, 9.5), (1.38, 10.5),
        (1.54, 8.5), (1.60, 8.5), (1.74, 9.8), (1.88, 9), (1.97, 9.5), (2.02, 7.5), (2.045, 4)]
EYES = (("eye", 0.225, 0.875, 4.8), ("eye2", 0.225, 0.62, 3.6), ("eye3", 0.155, 0.74, 3.2), ("eye4", 0.30, 0.75, 3.2))      # place on the chest, size
JOINTS = (0.085, 0.40, 0.50, 0.74, 0.92)


def leg_detail(s, t):
    out = sum(-1.8 * bump(s, at, 0.014) for at in JOINTS)
    return out + 1.1 * (noise(np.stack([s * 60, np.abs(2 * t - 1) * 14, 0 * s], -1), 1.0, 3) - 0.5)


def chest_shape(s, t, x, y):
    h = 2 * np.minimum(t, 1 - t)
    rays = np.maximum(0, np.cos((s - 0.53 + 0.16 * (h - 0.9)) * 2 * np.pi * 6.5)) ** 3 * bump(h, 0.74, 0.18) * bump(s, 0.50, 0.30)
    return x, y - 5 * bump(s, 0.55, 0.10) * bump(h, 1.0, 0.13) - 2.2 * rays


def chest_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.6 * bump(s - 0.18 * (1 - h), 0.40, 0.022) * smooth(0.55, 0.65, h) + 1.0 * (noise(np.stack([s * 34, h * 50, 0 * s], -1), 1.0, 5) - 0.5)


def abdomen_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    dents = sum(bump(np.hypot((s - a) * 1.6, h - 0.86), 0, 0.05) for a in (0.34, 0.47, 0.60))
    return -2.0 * dents + 1.6 * (noise(np.stack([s * 30, h * 60, 0 * s], -1), 1.0, 4) - 0.5)


def leg_fur(leg, i, turn, grid):
    """A strip through the whole leg, its hair on both sides of it."""
    knee = float(np.interp(1.0, [r[0] for r in LIMB], leg.at))

    def place(s, v):
        side, above = leg.frame(s)
        r = leg.curve(np.clip(s, 0, 1))
        way = side * np.cos(turn) + above * np.sin(turn)
        reach = 17.5 * smooth(0.0, 0.08, s) * (1 - 0.35 * smooth(0.96, 1.0, s)) + 0.5
        return r[..., :3] + way * (reach * (2 * v - 1))[..., None]
    return Fur(f"fringe.{i}.{turn:.1f}", place, grid, "fringe", lambda p, u, uv: leg.weights(p, np.interp(u, (0, 0.5, 1), (0.03, knee, 0.995)), uv),
               knots=(0.03, knee, 0.995))


def collar_fur(name, part, s0, h0, reach, grid, lean=0.0):
    """Hair standing on a line round the part, from h0 on one side over the back to the other."""
    def place(u, v):
        t = h0 / 2 + u * (1 - h0)
        p, n = part.surface(np.full(u.shape, s0), t)
        q, _ = part.surface(np.full(u.shape, s0 + 0.02), t)
        back = unit(q - p) * np.sign((q - p)[..., 2:3]) * -1
        return p + (n + back * lean) * ((reach + 3) * v - 3)[..., None]
    return Fur(name, place, grid, "tuft")


def rim_fur(name, part, t0, reach, grid):
    """Hair on a line along the part."""
    def place(u, v):
        p, n = part.surface(0.03 + 0.94 * u, np.full(u.shape, t0))
        return p + n * ((reach + 3) * v - 3)[..., None]
    return Fur(name, place, grid, "tuft")


def make():
    chest = Loft("chest", [(0, -47, 53, 0, 0, 0), (0, -47, 51, 17, 9, 7), (0, -45, 45, 27, 17, 9), (0, -44, 34, 35, 24, 11), (0, -44, 20, 41, 30, 14), (0, -44, 0, 46, 34, 19),
                           (0, -44, -24, 46, 34, 17), (0, -43, -42, 41, 26, 12), (0, -41, -58, 30, 16, 9)],
                 straight=(0, 0, 1), flat=(False, True), shape=chest_shape, detail=chest_detail, sides=(7, 48), share=1.4, belly=(13 / 32, 0.16))
    abdomen = Loft("abdomen", [(0, -32, -49, 0, 0, 0), (0, -32, -51, 20, 11, 9), (0, -32, -59, 40, 21, 13), (0, -33, -72, 52, 29, 17), (0, -34, -92, 59, 36, 21), (0, -35, -114, 58, 36, 24),
                               (0, -36, -134, 50, 31, 22), (0, -39, -151, 35, 21, 16), (0, -43, -163, 18, 11, 9), (0, -46, -169, 0, 0, 0)],
                   straight=(0, 0, -1), detail=abdomen_detail, sides=(8, 64), share=1.2, belly=(13 / 32, 0.16))
    parts, fur = [abdomen, chest], []
    for i, (knee, foot, body) in enumerate(LEGS):
        leg = limb(f"leg.{i}", body, knee, foot, LIMB, (2 * i, 2 * i + 1), skin="leg", detail=leg_detail, flat=(True, True), sides=(4, 16), share=2.2)
        parts.append(leg)
        fur += [leg_fur(leg, i, 0.0, {12000: (12, 2), 1200: (4, 1), 600: (4, 1), 300: (2, 1)}),
                leg_fur(leg, i, np.pi / 2, {12000: (12, 2), 1200: (4, 1), 600: (2, 1)}),
                leg_fur(leg, i, np.pi / 4, {12000: (12, 2)}), leg_fur(leg, i, 3 * np.pi / 4, {12000: (12, 2)})]
    for i, x in enumerate((1, -1)):
        parts += [
            Loft(f"palp.{i}", [(x * 18, -45, 38, 7, 7, 7), (x * 22, -38, 54, 8, 8, 8), (x * 29, -27, 78, 7.5, 7.5, 7.5), (x * 31, -29, 88, 8, 8, 8), (x * 32.5, -36, 106, 7.5, 7.5, 7.5),
                               (x * 33, -42, 122, 6.5, 6.5, 6.5), (x * 33, -45, 129, 0, 0, 0)],
                 skin="palp", up=(0, 0.8, 0.6), flat=(True, False), sides=(4, 14), share=2.2),
            Loft(f"fang.{i}", [(x * 9, -43, 40, 9, 8, 8), (x * 9.5, -40, 54, 9.5, 9, 9), (x * 9.5, -43, 65, 8.5, 8, 8), (x * 9, -51, 73, 6, 5.5, 5.5), (x * 8, -57, 74, 2.5, 2.5, 2.5), (x * 7.5, -60, 72, 0, 0, 0)],
                 skin="fang", up=(0, 0.6, 0.8), flat=(True, False), sides=(4, 14), share=2),
        ]
    for name, a, b, r in EYES:
        for i, side in enumerate((1, -1)):
            p, n = chest.surface(np.array(a), np.array(0.5 - side * (1 - b) / 2))
            along = unit(np.cross((0, 1, 0), n))
            parts.append(Blob(f"{name}.{i}", p + n * 0.6, along * r, np.cross(n, along) * r, n * r, skin="eye", least=1200, sides=(4, 12), share=2))
    fur += [collar_fur("ruff.0", abdomen, abdomen.s_of(2, -78), 0.5, 11, {12000: (28, 2), 1200: (10, 1), 600: (6, 1)}),
            collar_fur("ruff.1", abdomen, abdomen.s_of(2, -120), 0.5, 11, {12000: (28, 2), 1200: (8, 1)}),
            collar_fur("ruff.2", chest, chest.s_of(2, -20), 0.6, 8, {12000: (24, 2), 1200: (8, 1), 600: (4, 1)}),
            rim_fur("mane", abdomen, 0.5, 10, {12000: (20, 2), 1200: (6, 1), 600: (4, 1)}),
            *(rim_fur(f"rim.{k}", abdomen, t, 11, {12000: (20, 2), 1200: (6, 1), 600: (4, 1)}) for k, t in ((0, 0.24), (1, 0.76)))]
    return Kin(0x4B, "tarantula", parts, ATLAS, {"abdomen": abdomen_skin, "chest": chest_skin, "leg": leg_skin, "palp": palp, "fang": fang, "eye": eye, "fringe": fringe, "tuft": tuft},
               handles=16, sheets=fur)


# ------------------------------------------------------------------------------- colours, those of picture 237

SOIL, OLIVE, TAN, STRAW = rgb(26, 20, 8), rgb(62, 50, 24), rgb(121, 102, 65), rgb(196, 173, 126)


def hair(k, long, wide, seed=9):
    """Combed hair: streaks along the part, light and dark. 0..1"""
    a = noise(np.stack([k.s * long, k.h * wide, 0 * k.s], -1), 1.0, seed)
    b = noise(np.stack([k.s * long * 2.1 + k.h * 9, k.h * wide * 1.9, 0 * k.s], -1), 1.0, seed + 1)
    return smooth(0.15, 0.88, 0.6 * a + 0.4 * b)


def coat(shade):
    return ramp(shade, (0, SOIL), (0.35, OLIVE), (0.75, TAN), (1.05, STRAW))


def finish(k, colour, relief=1.2):
    return ink.finish(k, colour, relief, light=0.74)


def abdomen_skin(k):
    lumps = cloud(k.p, 20, 3)
    shade = 0.62 * hair(k, 24, 74) + 0.34 * lumps + 0.10 * bump(k.h, 1.0, 0.5)
    marks = sum(bump(np.hypot((k.s - a) * 1.5, (k.h - 0.84) * 1.0), 0, 0.085) for a in (0.30, 0.43, 0.56, 0.69))     # two rows of dark spots
    shade = shade - 0.34 * marks - 0.22 * bump(k.h, 1.0, 0.045) * bump(k.s, 0.40, 0.25)
    colour = coat(shade * smooth(0.18, 0.55, k.h) + 0.05)
    colour = mix(colour, rgb(58, 32, 8), smooth(0.36, 0.2, k.h) * 0.8)
    return finish(k, colour, 1.2)


def chest_skin(k):
    a, b = k.s - 0.53, (1 - k.h) * 0.62                      # hair combed out from the middle of the back
    r, turn = np.hypot(a, b), np.arctan2(b, a)
    comb = noise(np.stack([r * 26, turn * 13, 0 * r], -1), 1.0, 4) * 0.6 + noise(np.stack([r * 50, turn * 27, 0 * r], -1), 1.0, 5) * 0.4
    shade = 0.16 + 0.74 * smooth(0.25, 0.78, comb)
    rays = np.maximum(0, np.cos((k.s - 0.53 + 0.16 * (k.h - 0.9)) * 2 * np.pi * 6.5)) ** 3 * bump(k.h, 0.74, 0.18) * bump(k.s, 0.50, 0.30)
    shade = shade - 0.35 * rays - 0.5 * bump(r, 0, 0.07) + 0.12 * bump(k.s, 0.3, 0.2) * smooth(0.6, 0.9, k.h)
    colour = coat(shade * smooth(0.15, 0.55, k.h))
    colour = mix(colour, SOIL * 0.5, smooth(0.40, 0.22, k.h) * 0.9)
    for _, s, h, size in EYES:                                    # also painted, for the far levels
        r = size * 0.0095
        d = np.hypot((k.s - s) * 1.25, (k.h - h) * 0.62)
        colour = mix(colour, rgb(40, 4, 2), smooth(r * 1.5, r, d) * 0.9)
        colour = mix(colour, rgb(255, 20, 10), smooth(r, r * 0.6, d))
        colour = mix(colour, rgb(255, 190, 170), smooth(r * 0.4, r * 0.15, np.hypot((k.s - s - 0.008) * 1.25, (k.h - h - 0.01) * 0.62)))
    return finish(k, colour, 1.2)


def leg_skin(k):
    shade = 0.12 + 0.72 * hair(k, 30, 24) + 0.12 * bump(k.h, 0.75, 0.25)
    for at in JOINTS:
        shade = shade - 0.55 * bump(k.s, at, 0.014) + 0.28 * bump(k.s, at + 0.022, 0.016) * smooth(0.4, 0.7, k.h)       # pale edge at each joint
    colour = coat(shade * smooth(-0.1, 0.62, k.h))
    colour = mix(colour, SOIL, smooth(0.965, 0.99, k.s) * 0.8)
    return finish(k, colour, 1.2)


def palp(k):
    shade = 0.15 + 0.75 * hair(k, 14, 18, 3) - 0.6 * bump(k.s, 0.42, 0.03)
    return finish(k, coat(shade * smooth(-0.1, 0.6, k.h)), 1.2)


def fang(k):
    shade = 0.18 + 0.7 * hair(k, 10, 16, 6)
    colour = coat(shade * smooth(-0.1, 0.55, k.h))
    return finish(k, mix(colour, SOIL * 0.6, smooth(0.70, 0.80, k.s)), 1.2)


def eye(k):
    colour = mix(rgb(255, 14, 8), rgb(120, 0, 0), smooth(0.5, 0.2, k.h))
    return ink.finish(k, mix(colour, rgb(255, 214, 200), bump(np.hypot(k.s - 0.5, k.h - 0.80), 0, 0.2)), light=1.3)


def fringe(along, across):
    out = np.abs(2 * across - 1)
    root = 0.46
    cover, shade = strands(along, np.clip((out - root) / (1 - root), 0, 1), lambda a: 0.80 + 0.2 * np.sin(a * 40), 34, 3, lean=0.9, wide=0.30)
    cover = np.where(out < root, 1.0, cover)
    end = smooth(1.0, 0.975, along + 0.03 * np.maximum(out - 0.35, 0) ** 2)           # a round foot
    return np.dstack([coat(0.10 + 0.50 * shade * (0.55 + 0.45 * smooth(0.5, 1.0, out))), cover * end])


def tuft(along, across):
    cover, shade = strands(along, across, lambda a: 0.86 + 0 * a, 34, 8, lean=0.8, wide=0.32)
    return np.dstack([coat(0.08 + 0.52 * shade * (0.5 + 0.5 * across)), cover])
