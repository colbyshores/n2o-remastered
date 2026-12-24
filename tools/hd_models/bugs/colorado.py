"""The Colorado beetle, model 54: striped shell, green forehead, black eyes, golden jaws. As the player comes near, the game
spreads its shell upwards like a fan to more than twice its height (view_anim.c, open_shell): 20 moving points, five rows from
the seam to the rim, each at z = 2 and z = -98, on either side. Every other place on the shell follows two of them, chosen and
weighted so that the fan stays one smooth surface; the nose and the tail of the shell stay where they are."""
import math

import numpy as np
from scipy.interpolate import PchipInterpolator

import ink
import kit
import source
from bugs.beetle_kin import facing, lift
from ink import bump, cells, cloud, mix, noise, pick, picture, ramp, rgb, smooth
from insect import Insect
from kit import Atlas, Loft, limb

ATLAS = Atlas({"shell": (0, 0, 288, 400), "neck": (0, 400, 200, 112), "head": (200, 400, 200, 112), "leg": (288, 0, 112, 400), "jaw": (400, 0, 112, 144),
               "eye": (400, 144, 112, 112), "feeler": (400, 256, 40, 144)})
BELLY = (0.5, 0.14)                        # the texture changes its scale at the rim, where corners are anyway
LOW = -17.0                                 # the shell's rim, and the middle from which it spreads

# ------------------------------------------------------------------------------- the fan

ROWS = [(0, 113, 2), (0, 98, -98), (48, 103, 2), (39, 89, -98), (82, 83, 2), (70, 69, -98), (118, 43, 2), (103, 36, -98), (136, -17, 2), (119, -16, -98)]    # k_shell, y up
AT = (0.5, 0.666, 0.794, 0.885, 1.0)        # where the rows lie round the section: 0 underneath, 1 the seam
FAN = PchipInterpolator((0.30, 0.42, 0.5, 21 / 32, 25 / 32, 28 / 32, 1.0), (0.0, 0.03, 0.2051, 0.41016, 0.65625, 0.875, 1.0))
ALONG = ((-200, 0), (-158, 0), (-150, 0.10), (-104, 0.985), (-98, 1), (2, 1), (8, 0.985), (96, 0.06), (104, 0), (130, 0))
ROW_OF = {0: 1.0, 1: 0.875, 2: 0.65625, 3: 0.41016, 4: 0.2051}
HANDLES = np.array([(x * side, y, z) for side in (1, -1) for x, y, z in ROWS], float)
MOVES = np.array([(p[0] * ROW_OF[k % 10 // 2], (p[1] - LOW) * ROW_OF[k % 10 // 2]) for k, p in enumerate(HANDLES)])
HOLD_RINGS, HOLD_SIDES = (102, 2, -98, -156), (16, 21, 25, 28)          # corners of every grid, so each moving point has one (kit.NT steps round)
TRUE = 0.10                                 # a corner this close to what its moving point does simply follows it


def fan(p, s, uv):
    """(two handles, two weights) per corner. All points move in proportion to one another, so any wish between two of them
    can be met exactly; of the pairs that do, the one that lies nearest."""
    h = 2 * SHELL.around(uv[:, 0])
    spread = FAN(np.clip(h, 0.30, 1)) * np.interp(p[:, 2], *zip(*ALONG))
    handles, weights = np.full((len(p), 2), 255), np.zeros((len(p), 2))
    for i, (x, y, z) in enumerate(p):
        wish = np.array((x, y - LOW)) * spread[i]
        if np.linalg.norm(wish) < 0.004 * 130:
            continue
        own = [k for k in range(20) if HANDLES[k, 0] * x >= 0 and k not in (10, 11)]
        far = np.linalg.norm((HANDLES - (x, y, z)) * (1, 1, 0.8), axis=1)
        near = min(own, key=lambda k: far[k])
        if far[near] < 14 and np.linalg.norm(wish - MOVES[near]) < TRUE * np.linalg.norm(wish):
            handles[i, 0], weights[i, 0] = near, 1
            continue
        best = math.inf
        for a in own:
            for b in own:
                if a >= b:
                    continue
                m = np.stack([MOVES[a], MOVES[b]], 1)
                if abs(np.linalg.det(m)) < 1e-3:
                    continue
                w = np.linalg.solve(m, wish)
                over = max(-w.min(), w.sum() - 1, 0)
                if over > 0.03:
                    continue
                w = np.clip(w, 0, 1)
                cost = w[0] * far[a] + w[1] * far[b] + 400 * over
                if cost < best:
                    best, handles[i], weights[i] = cost, (a, b), w
        if not math.isfinite(best):
            w = float(np.clip(wish @ MOVES[near] / (MOVES[near] @ MOVES[near]), 0, 1))
            handles[i, 0], weights[i, 0] = near, w
    return handles, weights


class Held(kit.Sampler):
    """A sampler whose every grid has corners at the shell's moving points."""

    def __init__(self, part, detailed):
        rings = [round(part.s_of(2, z) * kit.NS) for z in HOLD_RINGS]
        plain = kit._spans

        def spans(points, weight):
            cost = plain(points, weight)
            if len(points) == kit.NT + 1:                   # no section without a corner on the seam
                return np.full(cost.shape, np.inf)
            for k in rings if len(points) == kit.NS + 1 else HOLD_SIDES:
                cost[:k, k + 1:] = np.inf
            return cost
        kit._spans = spans
        try:
            super().__init__(part, detailed)
        finally:
            kit._spans = plain
        few = len(self.rings)                               # grids too coarse for that are so bad that the budget goes here first
        self.rings = [(1e10 * (few - i), c) if not math.isfinite(e) else (e, c) for i, (e, c) in enumerate(self.rings)]


class Colorado(Insect):
    def sampler(self, part, detailed):
        key = (part.name, detailed)
        if part.name == "shell" and key not in self.samplers:
            self.samplers[key] = Held(part, detailed)
        return super().sampler(part, detailed)


# ------------------------------------------------------------------------------- the body

def shell_shape(s, t, x, y):
    return x, y - 4 * np.maximum(0, 1 - np.abs(t - 0.5) / 0.04) ** 1.5 * smooth(0.03, 0.12, s) * smooth(1.0, 0.85, s)


def shell_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    pits = np.maximum(0, np.cos(s * 2 * np.pi * 44)) ** 2 * np.maximum(0, np.cos((h - 0.5) / 0.5 * 2 * np.pi * 10)) ** 4
    rim = bump(h, 0.50, 0.035) * 2.0 - bump(h, 0.55, 0.025) * 1.2
    return rim - 1.3 * pits * smooth(0.56, 0.6, h) * smooth(0.97, 0.94, h) * smooth(0.03, 0.08, s) * smooth(0.95, 0.85, s) - 1.8 * bump(h, 1.0, 0.02) \
        - 1.6 * smooth(0.45, 0.38, h) * np.maximum(0, np.cos(s * 2 * np.pi * 7)) ** 8


SHELL = Loft("shell", [(0, LOW, 127, 76, 78, 10), (0, LOW, 124, 87, 90, 14), (0, LOW, 114, 104, 109, 18), (0, LOW, 102, 116, 121, 20), (0, LOW, 60, 131, 129, 22), (0, LOW, 2, 137, 132, 23),
                       (0, LOW, -50, 131, 126, 23), (0, LOW, -98, 119, 116, 22), (0, LOW, -135, 101, 99, 20), (0, LOW, -158, 83, 82, 18), (0, LOW, -176, 58, 56, 14), (0, LOW, -187, 30, 28, 9),
                       (0, LOW, -191, 0, 0, 0)],
             straight=(0, 0, 1), shape=shell_shape, detail=shell_detail, flat=(True, False), sides=(10, 64), belly=BELLY, weights=fan, share=1.2)

# (knee, foot, where it leaves the body); the original's legs do not move
LEGS = [((96, -16, 156), (113, -78, 222), (42, -30, 92)), ((137, -14, 47), (184, -78, 45), (52, -30, 48)), ((121, -14, -101), (152, -78, -174), (50, -30, -56))]
LEGS += [((-102, -14, 147), (-129, -78, 215), (-42, -30, 90)), ((-138, -14, 46), (-199, -78, 46), (-52, -30, 47)), ((-121, -12, -104), (-141, -78, -174), (-50, -30, -58))]
LIMB = [(0.0, 11), (0.45, 13), (0.85, 11), (0.97, 9), (1.02, 9), (1.12, 8), (1.45, 11.5), (1.72, 10.5), (1.76, 6.5), (1.92, 6), (2.0, 3)]


def neck_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return bump(h, 0.50, 0.05) * 1.6 - bump(s, 0.80, 0.03) * 1.6 * smooth(0.5, 0.58, h) + bump(s, 0.89, 0.05) * 1.5


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -bump(s, 0.69, 0.03) * 2.0 * smooth(0.45, 0.55, h) + 1.2 * bump(h, 1.0, 0.07) * smooth(0.66, 0.55, s) - 1.4 * bump(np.abs(h - 1), 0.23, 0.04) * smooth(0.68, 0.6, s) \
        - 1.2 * bump(s, 0.86, 0.02) * smooth(0.5, 0.6, h)


def leg_detail(s, t):
    ring = -1.9 * bump(s, 0.45, 0.012) - 1.9 * bump(s, 0.52, 0.012) - 1.8 * bump(s, 0.86, 0.01) - 1.2 * bump(s, 0.93, 0.01)
    return ring + 1.6 * np.maximum(0, np.cos(s * 2 * np.pi * 30)) ** 4 * smooth(0.56, 0.6, s) * smooth(0.84, 0.8, s) * bump(np.minimum(t, 1 - t), 0.02, 0.13)


def make():
    parts = [
        SHELL,
        Loft("neck", [(0, LOW, 108, 85, 86, 10), (0, LOW, 124, 86, 88, 14), (0, LOW, 142, 79, 78, 16), (0, LOW, 158, 70, 67, 16), (0, LOW, 168, 62, 58, 14), (0, LOW, 172, 52, 47, 11)],
             straight=(0, 0, 1), flat=(True, True), sides=(6, 48), detail=neck_detail, belly=BELLY),
        Loft("head", [(0, -17, 158, 55, 53, 24), (0, -18, 171, 54, 52, 26), (0, -21, 184, 50, 43, 28), (0, -26, 198, 43, 32, 27), (0, -32, 210, 36, 21, 23), (0, -39, 220, 28, 13, 16), (0, -45, 230, 17, 7, 8), (0, -48, 234, 9, 3, 4)],
             straight=(0, 0, 1), flat=(True, True), sides=(6, 40), detail=head_detail, belly=BELLY),
    ]
    for i, (knee, foot, body) in enumerate(LEGS):
        parts.append(limb(f"leg.{i}", body, knee, foot, LIMB, skin="leg", detail=leg_detail, flat=(True, True), sides=(3, 14), share=1.6))
    for i, x in enumerate((1, -1)):
        parts += [
            facing(f"eye.{i}", (x * 41, 0, 183), (x * 0.70, 0.52, 0.48), (x * -0.35, -0.5, 0.75), (20, 10, 15), skin="eye", least=600, sides=(5, 24), share=2),
            Loft(f"jaw.{i}", [(x * 23, -46, 210, 17, 11, 10), (x * 27, -49, 224, 16, 10, 9), (x * 23, -52, 238, 12, 8, 7), (x * 14, -55, 249, 7, 5, 5), (x * 7, -57, 257, 1.8, 1.5, 1.5)],
                 skin="jaw", flat=(True, True), sides=(3, 16), share=4, detail=lambda s, t: -1.4 * bump(s, 0.2, 0.03)),
            Loft(f"feeler.{i}", [(x * 10, -14, 210, 4, 4, 4), (x * 24, 1, 228, 3.8, 3.8, 3.8), (x * 34, 8, 243, 4, 4, 4), (x * 43, 13, 268, 4.2, 4.2, 4.2), (x * 51, 18, 292, 5, 5, 5),
                                 (x * 53, 19, 299, 2.4, 2.4, 2.4)], skin="feeler", least=600, flat=(True, True), sides=(3, 10), share=3,
                 detail=lambda s, t: 1.2 * np.abs(np.cos(s * np.pi * 10)) ** 0.6 - 0.9),
        ]
    return Colorado(0x54, "Colorado beetle", parts, ATLAS, {"shell": shell, "neck": neck, "head": head, "leg": leg, "eye": eye, "jaw": jaw, "feeler": feeler},
                    handles=20, flags=source.LIT | source.FADE)


# ------------------------------------------------------------------------------- colours

LIGHT = 0.63
BLACK, SLATE, CREAM, GOLD, AMBER = rgb(16, 16, 18), rgb(72, 72, 76), rgb(255, 240, 146), rgb(226, 178, 66), rgb(150, 96, 40)


def done(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def shell(k):
    art, z = picture(145), k.p[..., 2]
    down = np.interp(k.h, AT, (0.5, 7, 15, 23, 31.4))
    across = np.interp(-z, (-124, -102, -2, 98, 158, 191), (9.5, 17, 30, 42, 50, 54))
    old = pick(art, (64, 32), across, down)[..., :3]
    rear = smooth(-60, -175, z)
    ink_here = pick(art, (64, 32), across, down, blur=4)[..., :3].mean(-1)                   # the original gets darker towards the tail
    dark = smooth(0.46 - 0.20 * rear, 0.30 - 0.17 * rear, ink_here) * smooth(0.52, 0.56, k.h)
    front = smooth(20, 108, z)
    ground = mix(mix(rgb(244, 210, 100), GOLD, cloud(k.p * (1, 1, 0.3), 12, 3)), AMBER, rear * 0.85)
    ground = mix(ground, CREAM, front * 0.5)
    ground = mix(ground, rgb(196, 146, 46), smooth(0.66, 0.54, k.h) * 0.6)
    stripe = mix(mix(BLACK, SLATE, bump(z, 45, 75) * 0.55), rgb(30, 14, 12), rear)
    colour = mix(mix(ground, old, 0.18), stripe, dark)
    colour = mix(colour, rgb(110, 58, 30), bump(k.h, 0.978, 0.016) * 0.7 * smooth(100, 80, z))
    colour = mix(colour, BLACK, bump(k.h, 1.0, 0.014))
    lip = smooth(0.52, 0.58, k.h) * bump(z, 116, 11)                                        # the bright edge behind the collar
    colour = mix(colour, rgb(255, 250, 208), lip * 0.45)
    colour = mix(colour, BLACK, smooth(121, 125, z) * smooth(0.45, 0.5, k.h))
    under = mix(rgb(150, 104, 40), rgb(44, 28, 16), np.abs(np.cos(k.s * 2 * np.pi * 3.5)) ** 0.7)
    return lift(k, done(k, mix(colour, under, smooth(0.475, 0.44, k.h))), 0.8)


def neck(k):
    x, z = np.abs(k.p[..., 0]), k.p[..., 2]
    colour = mix(rgb(250, 226, 124), rgb(214, 170, 74), cloud(k.p, 15, 3) * 0.8)
    colour = mix(colour, rgb(176, 136, 56), smooth(0.70, 0.58, k.h) * 0.8)
    edge = 2.0 * (noise(k.p, 6, 4) - 0.5)
    d, _ = ink.stroke(x + edge, z + edge, [(3, 128), (5, 136), (12, 145), (19, 154)])         # the black V in the middle
    colour = mix(colour, SLATE, smooth(7.5, 5.5, d) * 0.8)
    colour = mix(colour, BLACK, smooth(5.8, 4.2, d))
    colour = mix(colour, rgb(120, 86, 40), bump(x, 0, 2.4) * smooth(151, 145, z) * 0.7)
    for a, b, r in ((0.60, 146, 5.5), (0.655, 134, 4), (0.76, 138, 3.2)):                     # dots at the sides
        spot = np.hypot((k.h - a) * 210, z - b) + edge
        colour = mix(colour, BLACK, smooth(r + 1.2, r - 0.8, spot) * 0.92)
    upper = smooth(0.50, 0.56, k.h)
    colour = mix(colour, rgb(255, 252, 226), bump(k.s, 0.90, 0.09) * upper)
    colour = mix(colour, BLACK, bump(k.s, 0.79, 0.035) * upper * 0.95)
    colour = mix(colour, BLACK, smooth(127, 124, z) * upper)
    return lift(k, done(k, mix(colour, rgb(92, 64, 28), smooth(0.475, 0.42, k.h))), 0.8)


def head(k):
    green = mix(rgb(8, 176, 62), rgb(4, 112, 48), cloud(k.p, 9, 3) * 0.8)
    green = mix(green, rgb(96, 255, 150), bump(np.hypot((k.h - 0.96) / 0.16, (k.s - 0.42) / 0.26), 0, 1) * 0.75)
    colour = mix(green, rgb(2, 62, 40), bump(k.h, 0.765, 0.05) * 0.8 + 0.6 * smooth(0.18, 0.08, k.s))
    colour = mix(colour, rgb(116, 40, 72), smooth(0.62, 0.67, k.s) * smooth(0.45, 0.55, k.h))
    colour = mix(colour, rgb(196, 116, 122), bump(k.s, 0.72, 0.05) * smooth(0.6, 0.7, k.h) * 0.7)
    gold = mix(rgb(244, 190, 62), rgb(206, 132, 40), cloud(k.p, 6, 5))
    gold = mix(gold, CREAM, bump(k.h, 1.0, 0.14) * 0.6)
    colour = mix(colour, gold, smooth(0.76, 0.79, k.s) * smooth(0.40, 0.5, k.h))
    colour = mix(colour, rgb(60, 20, 22), smooth(0.96, 0.99, k.s) * smooth(0.75, 0.6, k.h))
    spot = np.hypot((k.p[..., 1] - 2) / 17, (k.p[..., 2] - 186) / 17)                        # the eye, also for the farthest level
    colour = mix(colour, rgb(14, 8, 12), smooth(1.05, 0.9, spot) * smooth(24, 30, np.abs(k.p[..., 0])))
    colour = mix(colour, rgb(226, 204, 150), smooth(0.38, 0.25, np.hypot((k.p[..., 1] - 8) / 17, (k.p[..., 2] - 190) / 17)) * smooth(24, 30, np.abs(k.p[..., 0])))
    return done(k, mix(colour, rgb(30, 40, 22), smooth(0.40, 0.30, k.h)))


def eye(k):
    near, second = cells(k.s * 15, k.h * 12, 4)
    colour = mix(rgb(10, 6, 9), rgb(66, 28, 40), smooth(0.05, 0.5, second - near) * 0.6)
    glint = np.hypot((k.s - 0.42) * 1.6, (k.h - 1.0) * 0.8)
    colour = mix(colour, rgb(150, 92, 74), bump(glint, 0.30, 0.10) * smooth(0.45, 0.6, k.h) * 0.5)
    colour = mix(colour, rgb(226, 204, 150), smooth(0.17, 0.10, glint) * 0.95)
    return done(k, colour)


def leg(k):
    colour = mix(rgb(226, 160, 52), rgb(120, 70, 26), smooth(0.55, 0.12, k.h))
    colour = mix(colour, rgb(255, 220, 140), bump(k.h, 0.82, 0.2) * (0.5 + 0.5 * bump(k.s, 0.70, 0.12)) * 0.8)
    for at, wide in ((0.455, 0.03), (0.52, 0.022), (0.86, 0.022), (0.93, 0.018), (0.12, 0.025)):
        colour = mix(colour, rgb(58, 28, 16), bump(k.s, at, wide) * 0.9)
    bands = smooth(0.30, 0.8, np.cos(k.s * 2 * np.pi * 14 + 2 * noise(k.p, 8, 2))) * smooth(0.56, 0.6, k.s) * smooth(0.85, 0.82, k.s)
    colour = mix(colour, rgb(96, 50, 24), bands * 0.6)
    return done(k, mix(colour, rgb(30, 16, 12), smooth(0.94, 0.99, k.s)))


def jaw(k):
    colour = mix(rgb(250, 196, 64), rgb(210, 134, 40), cloud(k.p, 7, 4))
    colour = mix(colour, rgb(255, 240, 170), bump(k.h, 0.84, 0.18) * smooth(0.95, 0.6, k.s) * 0.8)
    colour = mix(colour, rgb(120, 56, 60), bump(k.s, 0.2, 0.04) * 0.7)
    colour = mix(colour, rgb(26, 12, 12), smooth(0.72, 0.92, k.s))
    return done(k, mix(colour, rgb(70, 32, 26), smooth(0.45, 0.15, k.h) * 0.9))


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 10)) ** 0.6
    colour = ramp(k.s, (0, rgb(170, 100, 14)), (0.4, rgb(176, 150, 24)), (1, rgb(196, 190, 24)))
    return done(k, colour * ((0.55 + 0.45 * joint) * (0.6 + 0.4 * k.h))[..., None], 0.6)
