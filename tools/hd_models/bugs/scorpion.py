"""The scorpion: five models of one animal, of which the game shows one at a time (enemy_walk.c, n2o_scorpion_step). 0B, 0C and
0D are its steps: 0C lifts three legs and leans, 0D the other three. When it lays a mine its tail comes forward, 0F, and strikes
over its head, 0E, with a red flash. All five are made of the same parts, cut the same way at every level, and wear one picture,
so only the pose changes. The original has no moving points."""
import copy
from dataclasses import dataclass

import numpy as np
from scipy.interpolate import PchipInterpolator

import ink
import kit
import source
from bugs.beetle_kin import Variant, facing
from ink import bump, cells, cloud, mix, noise, pick, picture, ramp, rgb, smooth
from kit import Atlas, Blob, Loft, limb

ATLAS = Atlas({"body": (0, 0, 216, 512), "head": (216, 0, 168, 176), "eye": (216, 176, 104, 120), "bulb": (320, 176, 64, 80), "jaw": (320, 256, 64, 96), "leg": (384, 0, 96, 400),
               "feeler": (480, 0, 32, 256), "claw": (216, 296, 104, 216), "flash": (384, 400, 96, 112)})


# ------------------------------------------------------------------------------- the poses

# From the head backwards: y, z, half width, height above, depth below, powers. Then the tail: where its inner side and its
# outer side are (y, z), half width, and how far it leans to the side. All measured on the originals.
TRUNK = [(26, 138, 46, 46, 40, 1.0, 0.8), (26, 118, 56, 56, 45, 1.1, 0.75), (14, 85, 73, 50, 50, 1.2, 0.65), (0, 59, 88, 54, 46, 1.25, 0.6), (-5, 15, 98, 57, 45, 1.25, 0.55),
         (-8, -27, 102, 60, 43, 1.25, 0.55), (-8, -72, 102, 61, 43, 1.25, 0.55), (-2, -108, 92, 60, 47, 1.2, 0.6)]


@dataclass
class Pose:
    number: int
    name: str
    tail: list                      # ((inner y, z), (outer y, z), half width, x) at five places
    claw: tuple                     # x, y, z of where it sits, degrees it is turned down
    legs: list                      # (hip y, z), knee, foot; right and left from the front backwards
    trunk: tuple = ((0, 0, 0),)     # (z, how much higher, how much further forward) of trunk, hips and head
    sides: tuple = ()               # ((side, z, lift)): hips that are pulled up


STAND = [((-27, 59), (141, -7, 59), (189, -84, 58)), ((-24, 59), (-144, -4, 59), (-191, -84, 58)), ((-30, -27), (153, -17, -27), (189, -84, -27)),
         ((-30, -27), (-155, -17, -27), (-191, -84, -27)), ((-30, -99), (153, -17, -99), (220, -84, -99)), ((-30, -99), (-155, -17, -99), (-221, -87, -99))]


def step(**changed):
    """STAND with other legs: legs are numbered r1, l1, r2, l2, r3, l3."""
    legs = list(STAND)
    for name, leg in changed.items():
        legs[("r1", "l1", "r2", "l2", "r3", "l3").index(name)] = leg
    return legs


POSES = [
    Pose(0x0B, "scorpion", [((71, -130), (4, -198), 56, 0), ((123, -159), (101, -250), 36, 0), ((193, -159), (218, -250), 33, 0), ((251, -108), (333, -135), 33, 0), ((265, 36), (301, 33), 23, -1)],
         (0, 296, 65, 0), STAND),
    Pose(0x0C, "scorpion, step", [((71, -130), (4, -198), 56, 0), ((123, -159), (101, -250), 36, 0), ((195, -160), (215, -249), 32, 1), ((243, -104), (322, -129), 33, 5), ((257, 32), (292, 30), 23, 11)],
         (13, 287, 61, 0), step(l1=((-12, 59), (-143, 18, 59), (-188, -41, 58)), r2=((-14, -27), (153, 17, -27), (203, -31, -27)), l3=((-19, -99), (-153, 4, -99), (-219, -45, -99)),
                                l2=((-19, -27), (-155, -17, -27), (-191, -84, -27))), sides=((-1, 59, 12), (1, -27, 16.5), (-1, -27, 11), (-1, -99, 11))),
    Pose(0x0D, "scorpion, other step", [((71, -130), (4, -198), 56, 0), ((124, -160), (102, -250), 36, -3), ((193, -160), (217, -245), 32, -5), ((249, -108), (328, -134), 33, -7),
                                       ((263, 36), (299, 33), 23, -13)],
         (-14, 294, 65, 0), step(r1=((-16, 59), (142, 15, 59), (208, -42, 58)), l2=((-15, -27), (-154, 4, -27), (-207, -48, -27)), r3=((-19, -99), (155, 5, -98), (239, -42, -99)),
                                 r2=((-19, -27), (153, -17, -27), (189, -84, -27))), sides=((1, 59, 11), (1, -27, 11), (-1, -27, 14.5), (1, -99, 11))),
    Pose(0x0F, "scorpion, tail forward", [((75, -125), (3, -204), 55, 0), ((133, -150), (121, -243), 35, 0), ((190, -123), (253, -181), 32, 0), ((214, -5), (289, -5), 30, 0), ((182, 144), (219, 155), 23, -1)],
         (0, 203, 181, 9), STAND, trunk=((45, 0, 0), (103, -6, 0), (123, -6, 0), (183, -7, -1))),
    Pose(0x0E, "scorpion, striking", [((90, -87), (60, -168), 56, -1), ((132, -70), (176, -137), 34, 0), ((160, 34), (223, 11), 30, 0), ((140, 144), (194, 168), 30, 0), ((57, 258), (83, 268), 23, -1)],
         (-1, 71, 290, 41), step(r1=((-41, 60), (141, -7, 59), (189, -84, 58)), l1=((-38, 60), (-144, -4, 59), (-191, -84, 58)), r3=((-18, -83), (153, -5, -85), (220, -72, -83)),
                                 l3=((-18, -83), (-155, -5, -86), (-221, -76, -83))),
         trunk=((-108, 13, 16), (-90, 13, 15), (-27, 0, 0), (15, -5, 0), (59, -14, 1), (103, -27, -2), (183, -27, -2))),
]


class Body(Loft):
    """Trunk and tail in one: its sections stand upright to the spine even where that turns over. The place of each row in the
    texture is the first pose's, whatever the length of the tail."""

    def frame(self, s):
        e = 0.012
        along = kit.unit(self.curve(np.clip(s + e, 0, 1))[..., :3] - self.curve(np.clip(s - e, 0, 1))[..., :3])
        side = np.array((-1.0, 0.0, 0.0)) - along * -along[..., :1]
        side = kit.unit(side)
        return side, np.cross(along, side)


class Shifted(kit.Part):
    """A part pushed about by a function of its points."""

    def __init__(self, part, move):
        self.__dict__.update({k: v for k, v in part.__dict__.items() if k != "_outward"})
        self.still, self.move = part, move

    def form(self, s, t):
        p = self.still.form(s, t)
        return p + self.move(p)


def trunk_shift(pose, z):
    """(how much higher, how much further forward) the trunk is at z."""
    at = np.array(sorted(pose.trunk), float)
    return np.interp(z, at[:, 0], at[:, 1]), np.interp(z, at[:, 0], at[:, 2])


def spine(pose):
    rows = []
    for y, z, *size in TRUNK:
        up, on = trunk_shift(pose, z)
        rows.append((0, y + up, z + on, *size))
    for i, (inner, outer, wide, x) in enumerate(pose.tail):
        inner, outer = np.array(inner, float), np.array(outer, float)
        half = np.linalg.norm(outer - inner) / 2
        rows.append((x, *(inner + outer) / 2, wide, half, half, 1.0, 1.0 if i else 0.9))
    end = np.array(rows[-1][1:3]) + kit.unit(np.array(rows[-1][1:3]) - rows[-2][1:3]) * 10
    rows.append((rows[-1][0], *end, 20, 17, 17, 1.0, 1.0))
    return rows


def body_shape(s, t, across, high):
    tail = smooth(0.45, 0.52, s)
    ring = np.abs(np.cos((s - 0.45) / 0.55 * np.pi * 8)) ** 0.7                 # eight segments
    swell = 1 + tail * (0.075 * ring - 0.045) * smooth(1.0, 0.96, s)
    return across * swell, high * swell


def body_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    tail = smooth(0.45, 0.52, s)
    ring = np.abs(np.cos((s - 0.45) / 0.55 * np.pi * 8))
    plates = -1.8 * smooth(0.16, 0.0, np.abs(np.sin((s - 0.02) / 0.43 * np.pi * 7))) * (1 - tail) * smooth(0.04, 0.08, s)
    scales = smooth(0.55, 0.1, cells(s * 70, h * 13, 5)[0]) * smooth(0.3, 0.45, h) * smooth(0.95, 0.85, h)
    return -2.4 * tail * smooth(0.22, 0.0, ring) + plates + 1.1 * scales + 1.6 * bump(h, 0.42, 0.05) * (1 - tail)


def head_detail(s, t):
    h = 2 * np.minimum(t, 1 - t)
    return -1.6 * bump(np.abs(h - 1), 0.32, 0.05) * smooth(0.2, 0.35, s) * smooth(0.75, 0.65, s) - 1.2 * bump(h, 0.55, 0.05) * smooth(0.45, 0.55, s) * smooth(0.95, 0.85, s)


def leg_detail(s, t):
    ring = -2.0 * bump(s, 0.40, 0.012) - 1.8 * bump(s, 0.47, 0.012) - 1.5 * bump(s, 0.80, 0.01) - 1.2 * bump(s, 0.90, 0.01)
    return ring + 1.9 * np.maximum(0, np.cos(s * 2 * np.pi * 26)) ** 4 * smooth(0.5, 0.54, s) * smooth(0.8, 0.77, s) * bump(np.minimum(t, 1 - t), 0.03, 0.14)


LIMB = [(0.0, 11), (0.30, 19), (0.58, 18), (0.84, 9.5, 0, 2), (0.96, 7.5, 0, 1), (1.02, 7.5), (1.10, 6), (1.32, 7.6), (1.58, 5.8), (1.62, 4.3), (1.82, 4.4), (1.90, 3.2), (2.0, 1.6)]


def pose_parts(pose, first=None):
    body = Body("body", spine(pose), shape=body_shape, detail=body_detail, flat=(True, True), sides=(8, 48), share=4, belly=(0.40, 0.30))
    if first is not None:
        body.at = first.at
        body.curve = PchipInterpolator(body.at, body.rows, axis=0)

    def hips(p):
        up = 0
        for side, z, lift_by in pose.sides:
            up = up + lift_by * smooth(38, 84, side * p[..., 0]) * smooth(52, 0, np.abs(p[..., 2] - z)) * smooth(70, 40, p[..., 1])
        return np.stack([0 * p[..., 0], up + 0 * p[..., 0], 0 * p[..., 0]], -1)
    parts = [Shifted(body, hips) if pose.sides else body]

    y, z = trunk_shift(pose, 150)
    head = [Loft("head", [(0, 27, 104, 50, 54, 44), (0, 28, 120, 56, 57, 48), (0, 25, 145, 52, 58, 54), (0, 20, 168, 46, 55, 55, 0.9, 1.1), (0, 17, 186, 38, 52, 47, 0.85, 1.1), (0, 13, 205, 28, 35, 36),
                          (0, 10, 222, 18, 19, 22), (0, 10, 236, 8, 8, 9)],
                 straight=(0, 0, 1), flat=(True, True), sides=(6, 40), detail=head_detail, belly=(0.40, 0.30))]
    for i, x in enumerate((1, -1)):
        head += [
            facing(f"eye.{i}", (x * 38, 32, 163), (x * 0.76, 0.16, 0.63), (x * -0.12, -0.85, 0.40), (38, 21, 28), skin="eye", sides=(5, 28), share=3),
            Loft(f"jaw.{i}", [(x * 24, -14, 172, 10, 9, 9), (x * 25, -21, 187, 10, 9, 8), (x * 20, -24, 200, 8.5, 7.5, 7), (x * 11, -22, 212, 5.5, 5, 5), (x * 3, -18, 219, 1.6, 1.6, 1.6)],
                 skin="jaw", least=600, flat=(True, True), sides=(4, 14), share=4),
            Loft(f"feeler.{i}", [(x * 44, 66, 126, 5, 5, 5), (x * 60, 86, 132, 4.2, 4.2, 4.2), (x * 77, 106, 139, 4.6, 4.6, 4.6), (x * 100, 112, 149, 3.8, 3.8, 3.8), (x * 124, 116, 158, 2.4, 2.4, 2.4)],
                 skin="feeler", least=600, flat=(True, True), sides=(3, 10), share=3, detail=lambda s, t: 1.2 * np.abs(np.cos(s * np.pi * 9)) ** 0.6 - 0.9)]
    parts += [Shifted(p, lambda q: np.array((0.0, y, z))) for p in head] if y or z else head

    for i, ((hip_y, hip_z), knee, foot) in enumerate(pose.legs):
        parts.append(limb(f"leg.{i}", (np.sign(knee[0]) * 62, hip_y + 10, hip_z), knee, foot, LIMB, skin="leg", detail=leg_detail, flat=(True, True), sides=(3, 14), share=2.0))

    x, y0, z0, down = pose.claw
    a = np.radians(down)

    def sit(p):
        q = p - (0, 296, 65)
        turned = np.stack([q[..., 0] + x, y0 + q[..., 1] * np.cos(a) - q[..., 2] * np.sin(a), z0 + q[..., 1] * np.sin(a) + q[..., 2] * np.cos(a)], -1)
        return turned - p
    claw = [Blob("bulb", (0, 286, 45), (0, 3, 24), (0, 17, -2), (25, 0, 0), skin="bulb", least=600, sides=(6, 28), share=2)]
    for i, side in enumerate((1, -1)):
        claw.append(Loft(f"claw.{i}", [(side * 10, 288, 44, 13, 12, 12), (side * 33, 291, 51, 15, 12, 12), (side * 48, 287, 66, 15, 11, 11), (side * 51, 274, 88, 11.5, 9, 9), (side * 44, 260, 108, 6.5, 5.5, 5.5),
                                       (side * 34, 248, 124, 1.2, 1.2, 1.2)], skin="claw", flat=(True, True), sides=(3, 18), share=4))
    return parts + [Shifted(p, sit) for p in claw]


@dataclass
class Scorpion(Variant):
    flash: bool = False

    def sampler(self, part, detailed):
        """Every pose is cut into the same rings and sides as the first."""
        if self.twin is None:
            return super().sampler(part, detailed)
        key = (part.name, detailed)
        if key not in self.samplers:
            mine = copy.copy(self.twin.sampler(next(p for p in self.twin.parts if p.name == part.name), detailed))
            s, t = np.linspace(0, 1, kit.NS + 1), np.arange(kit.NT) / kit.NT
            mine.part, mine.p = part, part.surface(s[:, None], t[None], detailed)[0]
            self.samplers[key] = mine
        return self.samplers[key]

    def tessellate(self, budget):
        mesh = super().tessellate(budget)
        if self.flash:
            v, tris = strike(self.atlas)
            first = mesh.i.size
            mesh = source.Mesh(np.concatenate([mesh.v, v]), np.concatenate([mesh.i, tris + len(mesh.v)]),
                               [*mesh.ranges, (first, tris.size, source.OWN_TEXTURE, source.ADD, source.FADE | source.TWO_SIDED)])
            self.levels[budget] = mesh
        return mesh

    def bake(self):
        done = hasattr(self, "texture")
        super().bake()
        if self.twin is None and not done:
            x, y, w, h = self.atlas.plan["flash"]
            u, v = self.atlas.texels("flash", 1)
            across, along = np.clip(1 - np.abs(2 * np.clip(u, 0, 1) - 1), 0, 1), np.clip(v, 0, 1)
            glow = smooth(0, 1, across) * (1 - along) ** 1.2 + 0.7 * smooth(0.35, 1, across) * (1 - along) ** 3
            red = np.stack([glow * 1.15, glow ** 2 * 0.36, glow ** 3 * 0.06, 0 * glow + 1], -1)
            self.texture[y:y + h, x:x + w] = (np.clip(red, 0, 1) * 255 + 0.5).astype(np.uint8)
        return self.texture


def strike(atlas):
    """The red flash of 0E: two beams from below the claw up to either side, as in the original."""
    lower, upper = [(0, -86), (31, -64), (64, -26), (97, 14)], [(0, -46), (28, -23), (60, 2), (93, 21)]
    points, uvs, tris = [], [], []
    for side in (1, -1):
        at = len(points)
        for i, (a, b) in enumerate(zip(lower, upper)):
            points += [(side * a[0] - 1, a[1], 263), (side * b[0] - 1, b[1], 263)]
            uvs += [(0, i / 3), (1, i / 3)]
        for i in range(3):
            q = at + 2 * i
            tris += [(q, q + 2, q + 3), (q, q + 3, q + 1)]
    part = kit.Part("flash")
    v = kit.vertices(part, np.array(points, float), np.tile((0.0, 0.0, 1.0), (len(points), 1)), np.array(uvs, float), np.zeros(len(points)), atlas, (255, 255, 255, 128))
    return v, np.array(tris)


def make():
    paint = {"body": body, "head": head, "eye": eye, "leg": leg, "jaw": jaw, "feeler": feeler, "claw": claw, "bulb": bulb}
    made = []
    for pose in POSES:
        twin = made[0] if made else None
        parts = pose_parts(pose, twin.parts[0] if twin else None)
        made.append(Scorpion(pose.number, pose.name, parts, ATLAS, paint, handles=0, flags=source.LIT | source.FADE, twin=twin, flash=pose.number == 0x0E))
    return made


# ------------------------------------------------------------------------------- colours

LIGHT = 0.76
OLIVE, MOSS, LIME, KHAKI, BARK, RUST = rgb(138, 158, 40), rgb(86, 106, 20), rgb(200, 222, 62), rgb(158, 148, 84), rgb(50, 26, 6), rgb(120, 78, 34)


def done(k, colour, relief=1.0):
    return ink.finish(k, colour, relief, light=LIGHT)


def body(k):
    x = np.abs(k.p[..., 0])
    long = k.part.length
    a, b = k.s * long / 15, k.h * 17
    near, second = cells(a, b, 5)
    colour = mix(OLIVE, MOSS, smooth(0.35, 0.7, cloud(np.stack([k.s * long, k.h * 190, 0 * k.s], -1), 34, 3)))
    fleck = noise(np.stack([k.s * long / 11, k.h * 26, 0 * k.s], -1), 1.0, 12)                               # the original's blocks of light and dark green
    colour = mix(colour, LIME, smooth(0.62, 0.78, fleck) * 0.5)
    colour = mix(colour, KHAKI, smooth(0.36, 0.20, fleck) * 0.8)
    colour = mix(colour, MOSS * 0.55, smooth(0.10, 0.02, second - near) * 0.55 * smooth(0.25, 0.4, k.h))      # scales
    tail = smooth(0.45, 0.52, k.s)
    colour = mix(colour, RUST, tail * bump(k.h, 0.56, 0.16) * smooth(0.45, 0.65, cloud(k.p, 40, 6)) * 0.6)
    wobble = 7 * (noise(k.p, 9, 8) - 0.5)
    ridge = smooth(np.interp(k.s, (0, 0.5, 1), (27, 24, 14)), np.interp(k.s, (0, 0.5, 1), (21, 18, 9)), x + wobble) * smooth(0.55, 0.65, k.h)
    bars = smooth(-0.15, 0.35, np.cos(2 * np.pi * k.s * round(long / 20) + 2.2 * (noise(k.p, 14, 4) - 0.5) + x * 0.05))
    colour = mix(colour, mix(rgb(178, 178, 66), rgb(136, 126, 46), cloud(k.p, 8, 7)), ridge * 0.7)
    colour = mix(colour, BARK, ridge * bars * 0.95)
    colour = mix(colour, BARK, bump(k.p[..., 2], 112, 14) * bump(k.h, 0.62, 0.10) * (1 - tail) * 0.8)          # the dark patch behind each eye
    colour = mix(colour, rgb(228, 240, 120), bump(k.h, 0.70, 0.09) * (1 - ridge) * 0.22)
    ring = np.abs(np.cos((k.s - 0.45) / 0.55 * np.pi * 8))
    colour = mix(colour, rgb(40, 44, 10), tail * smooth(0.16, 0.0, ring) * 0.75)
    colour = mix(colour, rgb(70, 76, 22), smooth(0.40, 0.22, k.h) * 0.6)
    return np.clip(done(k, colour) * (1 + 0.45 * tail)[..., None], 0, 1)                              # much of the tail faces away from the painted light


def head(k):
    """The face of the original, seen from the front: a yellow shield, brown cheeks, two yellow crescents a side."""
    x, y, z = np.abs(k.p[..., 0]), k.p[..., 1], k.p[..., 2]
    before = smooth(140, 158, z)
    old = pick(picture(200), (64, 60), 31.5 + np.clip(0.33 * x + 0.17 * np.maximum(0, 176 - z), 0, 31), np.interp(-y, (-85, -72, -40, -12, 20, 36), (3, 8, 18, 27, 43, 55)), blur=8)[..., :3]
    colour = mix(mix(rgb(96, 50, 20), rgb(44, 24, 10), cloud(k.p, 13, 3)), old * 0.8, 0.35)
    half = np.interp(y, (16, 26, 44, 62, 74, 86), (4, 10, 17, 23, 22, 14)) + 3 * (noise(k.p, 9, 5) - 0.5)
    inside = smooth(1.5, -1.5, x - half) * smooth(16, 21, y)
    colour = mix(colour, rgb(26, 14, 6), bump(x - half, 0, 7) * smooth(8, 17, y) * 0.85)
    shield = ramp(y, (16, rgb(130, 72, 10)), (30, rgb(196, 138, 8)), (50, rgb(214, 172, 40)), (59, rgb(255, 238, 176)), (66, rgb(206, 176, 70)), (76, rgb(120, 92, 22)), (86, rgb(70, 46, 14)))
    colour = mix(colour, shield * (0.88 + 0.24 * cloud(k.p, 8, 9))[..., None], inside * smooth(110, 135, z))
    for a, wide, tint in (([(36, 12), (28, 3), (18, -3), (8, -4)], 7.5, rgb(255, 196, 40)), ([(38, -8), (28, -18), (17, -23), (5, -22)], 7.0, rgb(255, 184, 34))):
        d, along = ink.stroke(x, y, a)
        colour = mix(colour, rgb(24, 14, 8), smooth(wide + 5, wide, d) * before * 0.85)
        colour = mix(colour, mix(tint, rgb(255, 232, 140), smooth(2.2, 0.4, d) * 0.6), smooth(wide * 0.95, wide * 0.5, d) * before)
    colour = mix(colour, rgb(22, 14, 8), bump(np.hypot(x / 9, (y - 6) / 12), 0, 1) * smooth(200, 212, z) * 0.8)
    colour = done(k, mix(colour, rgb(60, 38, 14), smooth(0.20, 0.08, k.h) * 0.8))
    under = smooth(0.55, 0.0, k.n @ (0.0, 0.894, 0.447)) * before
    gain = np.minimum(1 + 2.2 * under, 1 / np.maximum(colour.max(-1), 1e-3))                         # no further than keeps the yellow yellow
    return np.clip(colour * gain[..., None], 0, 1)                                      # the cheeks lean forward, out of the painted light


def eye(k):
    near, second = cells(k.s * 30, k.h * 22, 4)
    colour = mix(rgb(100, 38, 24), rgb(138, 62, 40), smooth(0.05, 0.5, second - near) * 0.6)
    colour = mix(colour, rgb(196, 98, 70), bump(k.s, 0.20, 0.10) * smooth(0.5, 0.62, k.h) * 0.6 + bump(k.s, 0.82, 0.08) * smooth(0.5, 0.62, k.h) * 0.5)
    d = np.hypot((k.h - 0.86 - 0.05 * np.sin(k.s * 9)) / 0.055, (k.s - 0.46) / 0.27)              # two curved streaks of light down each eye
    colour = mix(colour, rgb(186, 96, 66), smooth(1.7, 0.95, d) * 0.7)
    colour = mix(colour, rgb(250, 196, 150), smooth(0.95, 0.45, d))
    colour = mix(colour, rgb(255, 244, 222), smooth(0.5, 0.15, d) * 0.7)
    return np.clip(done(k, mix(colour, rgb(44, 14, 10), smooth(0.38, 0.2, k.h) * 0.9)) * 1.15, 0, 1)


def leg(k):
    colour = mix(rgb(150, 186, 40), rgb(70, 92, 16), smooth(0.55, 0.12, k.h))
    thigh = smooth(0.42, 0.36, k.s)
    colour = mix(colour, rgb(206, 236, 74), thigh * smooth(0.4, 0.7, k.h) * 0.75)
    colour = mix(colour, rgb(236, 255, 226), bump(np.hypot((k.s - 0.23) / 0.11, (k.h - 0.80) / 0.20), 0, 1) * 0.95)     # the pale shine of the thigh
    colour = mix(colour, rgb(220, 240, 110), bump(k.h, 0.82, 0.2) * smooth(0.42, 0.5, k.s) * 0.5)
    for at in (0.40, 0.47, 0.80, 0.90):
        colour = mix(colour, rgb(44, 54, 10), bump(k.s, at, 0.02) * 0.85)
    hairs = smooth(0.60, 0.82, noise(np.stack([k.s * 130, k.h * 7, 0 * k.s], -1), 1.0, 9)) * smooth(0.48, 0.54, k.s)
    return done(k, mix(colour, rgb(48, 58, 10), hairs * 0.5))


def jaw(k):
    colour = mix(rgb(250, 206, 60), rgb(190, 130, 30), cloud(k.p, 7, 4) * 0.7)
    colour = mix(colour, rgb(255, 248, 200), bump(k.h, 0.80, 0.2) * bump(k.s, 0.4, 0.35) * 0.85)
    colour = mix(colour, rgb(66, 34, 10), bump(k.s, 0.16, 0.04) * 0.8 + 0.9 * smooth(0.78, 0.96, k.s))
    return done(k, mix(colour, rgb(80, 44, 12), smooth(0.45, 0.15, k.h) * 0.9))


def feeler(k):
    joint = np.abs(np.cos(k.s * np.pi * 9)) ** 0.6
    colour = ramp(k.s, (0, rgb(20, 92, 16)), (0.45, rgb(150, 176, 20)), (0.55, rgb(196, 184, 24)), (1, rgb(150, 116, 14)))
    return done(k, colour * ((0.55 + 0.45 * joint) * (0.65 + 0.35 * k.h))[..., None], 0.6)


def claw(k):
    colour = ramp(k.s, (0, rgb(232, 206, 0)), (0.42, rgb(255, 226, 0)), (0.62, rgb(255, 160, 0)), (0.82, rgb(255, 70, 0)), (1, rgb(236, 10, 0)))
    colour = mix(colour, rgb(255, 252, 170), bump(k.h, 0.82, 0.18) * smooth(0.75, 0.4, k.s) * 0.6)
    colour = mix(colour, colour * rgb(190, 120, 90), smooth(0.45, 0.1, k.h) * 0.8)
    return np.clip(done(k, colour, 0.6) * 1.25, 0, 1)                                                # the brightest thing on it, as in the original


def bulb(k):
    colour = mix(rgb(224, 200, 6), rgb(255, 236, 40), bump(k.h, 0.85, 0.35))
    colour = mix(colour, rgb(120, 104, 10), smooth(0.30, 0.12, k.s) * 0.7)
    return np.clip(done(k, mix(colour, rgb(150, 110, 0), smooth(0.45, 0.1, k.h) * 0.7)) * 1.2, 0, 1)
