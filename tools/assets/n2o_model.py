"""SHIP.TMD to pack models. Packet layouts: FORMATS.md, read off the game's own loader and drawer."""
import struct
from dataclasses import dataclass

import numpy as np

import n2o_pack as pack
import n2o_tim

TRIANGLE, LINE, SPRITE = "triangle", "line", "sprite"
MODE_KINDS = {1: TRIANGLE, 2: LINE, 4: TRIANGLE, 5: SPRITE}     # by mode >> 5
LINE_VERTICES = {0: 2, 8: 3, 12: 4}
# Untextured unlit triangles and quads, and G3/G4 lines, are the ones the game never fades.
UNFADED = {0x21, 0x29, 0x58, 0x5C}
LINE_HALF_WIDTH = 0.006                 # of the model's radius: a guess, the original draws 1 pixel
MODULATE_NEUTRAL = (128, 128, 128)


@dataclass
class Primitive:
    kind: str
    vertices: tuple                     # indices
    normals: tuple                      # one per vertex, or empty when unlit
    colours: tuple                      # (r, g, b) per vertex
    uvs: tuple                          # raw (u, v), or empty
    clut: int = 0
    tpage: int = 0
    semi: bool = False
    rate: int = 0                       # PS1 blend mode when semi
    two_sided: bool = False
    faded: bool = False
    size: tuple = (0, 0)                # sprite half extents

    @property
    def lit(self):
        return bool(self.normals)


def _rgb(word):
    return word & 255, word >> 8 & 255, word >> 16 & 255


def packet(mode, flag, body, has_normals):
    """One TMD packet (body = the words after its header) as a Primitive."""
    words = struct.unpack(f"<{len(body) // 4}I", body)
    kind = MODE_KINDS.get(mode >> 5)
    gouraud, textured, semi = mode & 0x10, mode & 4, bool(mode & 2)
    if kind == SPRITE:
        uvs = tuple((w & 255, w >> 8 & 255) for w in words[:2])
        colour = MODULATE_NEUTRAL if words[3] >> 24 & 1 else _rgb(words[3])         # bit 0 of the code: the picture as it is
        return Primitive(SPRITE, (words[4] & 0xFFFF,), (), (colour,), uvs, words[0] >> 16, words[1] >> 16,
                         True, words[1] >> 21 & 3, True, False, (words[2] & 0xFFFF, words[2] >> 16))
    if kind == LINE:
        n, uv_words, normals = LINE_VERTICES[mode & 12], 0, 0
        colours = n if gouraud else 1
    elif kind == TRIANGLE:
        n = 4 if mode & 8 else 3
        uv_words = n if textured else 0
        if mode >> 5 == 4:                              # lit, with its own colours
            colours = n if gouraud else 1
            normals = 1 if mode & 1 else n
        elif mode & 1:                                  # not lit
            colours, normals = n if gouraud else 1, 0
        else:
            colours = 0 if textured else n if flag & 4 else 1
            normals = n if gouraud else 1
    else:
        raise ValueError(f"packet mode {mode:#x}")
    halves = struct.unpack_from(f"<{2 * (len(words) - uv_words - colours)}H", body, 4 * (uv_words + colours))
    if len(halves) != (normals + n + 1) // 2 * 2:
        raise ValueError(f"packet mode {mode:#x} has {len(words)} words")
    if normals == n:                                    # n0 v0 n1 v1 ...
        normal_ids, vertex_ids = halves[0:2 * n:2], halves[1:2 * n:2]
    else:                                               # (n) v0 v1 v2 (v3)
        normal_ids, vertex_ids = halves[:normals] * n, halves[normals:normals + n]
    rgb = [_rgb(w) for w in words[uv_words:uv_words + colours]] or [MODULATE_NEUTRAL]
    uvs = tuple((w & 255, w >> 8 & 255) for w in words[:uv_words])
    tpage = words[1] >> 16 if uvs else 0
    return Primitive(kind, vertex_ids, normal_ids, tuple(rgb * n if len(rgb) == 1 else rgb), uvs,
                     words[0] >> 16 if uvs else 0, tpage, semi, tpage >> 5 & 3 if uvs else flag >> 5 & 3,
                     bool(flag & 2) or kind == LINE, not has_normals and mode & ~2 not in UNFADED)


def parse_tmd(data):
    """[(vertices [n, 3], normals [n, 3], [Primitive])] for every object; PS1 axes (y down)."""
    magic, _, count = struct.unpack_from("<III", data)
    if magic != 0x41:
        raise ValueError("not a TMD")
    objects = []
    for k in range(count):
        vt, nv, nt, nn, pt, np_, _ = struct.unpack_from("<6Ii", data, 12 + 28 * k)
        vertices = np.frombuffer(data, "<i2", 4 * nv, 12 + vt).reshape(-1, 4)[:, :3]
        normals = np.frombuffer(data, "<i2", 4 * nn, 12 + nt).reshape(-1, 4)[:, :3]
        primitives, at = [], 12 + pt
        for _ in range(np_):
            _, words, flag, mode = struct.unpack_from("<4B", data, at)
            p = packet(mode, flag, data[at + 4:at + 4 + 4 * words], nn > 0)
            if max(p.vertices) >= nv or p.normals and max(p.normals) >= nn:
                raise ValueError(f"object {k}: packet mode {mode:#x} points outside its tables")
            primitives.append(p)
            at += 4 + 4 * words
        objects.append((vertices, normals, primitives))
    return objects


def _ribbons(a, b, half):
    """Two crossed strips along the segment a-b, as quads in Z order."""
    along = b - a
    side = np.cross(along, (0, 1, 0) if abs(along[1]) < 0.9 * np.linalg.norm(along) else (1, 0, 0))
    side = side / (np.linalg.norm(side) or 1) * half
    up = np.cross(along, side)
    up = up / (np.linalg.norm(up) or 1) * half
    return [(a - s, a + s, b - s, b + s) for s in (side, up)]


def _faces(p, vertices, normals, half_line):
    """[(corners [(pos, normal, colour)], uv indices)] triangles for one primitive; y up."""
    zero = np.zeros(3)
    pos = [vertices[i] for i in p.vertices]
    nor = [normals[i] for i in p.normals] or [zero] * len(pos)
    if p.kind == LINE:
        quads = []
        for i in range(len(pos) - 1):
            c = (p.colours[i], p.colours[i], p.colours[i + 1], p.colours[i + 1])
            quads += [[(q, zero, k) for q, k in zip(strip, c)] for strip in _ribbons(pos[i], pos[i + 1], half_line)]
        return [[quad[i] + (None,) for i in tri] for quad in quads for tri in ((0, 1, 2), (1, 3, 2))]
    if p.kind == SPRITE:
        (w, h), c = p.size, pos[0]
        pos = [c + np.array(d) for d in ((-w, h, 0), (w, h, 0), (-w, -h, 0), (w, -h, 0))]
        corner = [(q, zero, p.colours[0], i) for i, q in enumerate(pos)]
    else:
        corner = [(pos[i], nor[i], p.colours[i], i if p.uvs else None) for i in range(len(pos))]
    order = ((0, 1, 2), (1, 3, 2)) if len(corner) == 4 else ((0, 1, 2),)
    faces = [[corner[i] for i in tri] for tri in order]
    if p.two_sided and p.lit:           # the game lights the back with the normal reversed
        faces += [[(q, -n, c, t) for q, n, c, t in reversed(face)] for face in faces]
    return faces


def _layers(p, tims, images, splits):
    """[(image, blend, texels per corner)] to draw for one primitive: two when its image mixes solid
    and semi-transparent texels, because the PS1 blends only the latter."""
    blend = pack.MIX + p.rate if p.semi else pack.OPAQUE
    if not p.uvs:
        return [(pack.NO_TEXTURE, blend, None)]
    number, texels = n2o_tim.find(tims, p.tpage, p.clut, p.uvs)
    if p.kind == SPRITE:
        (u0, v0), (u1, v1) = texels
        texels = [(u0, v0), (u1, v0), (u0, v1), (u1, v1)]
    if not p.semi:
        return [(number, pack.CUTOUT if images[number].alpha else pack.OPAQUE, texels)]
    if number in splits:
        solid, semi = splits[number]
        return [(solid, pack.CUTOUT, texels), (semi, blend, texels)]
    return [(number, blend, texels)]


def build(obj, tims, images, splits=None):
    """Pack bytes for one object. images: n2o_texture.Placed per picture. splits: for an image with
    both kinds of texel, the pictures of its solid and its semi-transparent part."""
    vertices, normals, primitives = obj
    flip = np.array((1, -1, 1))
    vertices, normals = vertices * flip, normals * flip / 4096
    radius = float(np.sqrt((vertices.astype(float) ** 2).sum(1).max())) if len(vertices) else 0.0
    half_line = max(radius * LINE_HALF_WIDTH, 0.1)
    groups = {}                         # material -> list of vertex records, three per triangle
    material_image = {}
    for p in primitives:
        flags = (pack.LIT if p.lit else 0) | (pack.FADE if p.faded else 0)
        flags |= pack.TWO_SIDED if p.two_sided and not p.lit else 0
        faces = _faces(p, vertices, normals, half_line)
        for image, blend, texels in _layers(p, tims, images, splits or {}):
            texture, uv, alpha = pack.NO_TEXTURE, [(0.0, 0.0)] * 4, 255
            if texels:
                texture, uv, alpha = images[image].texture, [images[image].map(x, y) for x, y in texels], 128
            key = (blend, texture, flags, p.kind == SPRITE)     # sprites keep a range of their own
            material_image[key] = min(image, material_image.get(key, image))
            out = groups.setdefault(key, [])
            for q, n, colour, i in (corner for face in faces for corner in face):
                radius = max(radius, float(np.linalg.norm(q)))
                length = float(np.linalg.norm(n)) or 1.0
                n8 = [int(round(c / length * 127)) for c in n]
                out.append(struct.pack("<5f4B4b", *q, *uv[i or 0], *colour, alpha, *n8, 0))
    pool, indices, ranges = {}, [], []
    for key in sorted(groups):
        blend, _, flags, _ = key
        ranges.append(pack.RANGE.pack(len(indices), len(groups[key]), material_image[key], blend, flags))
        indices += [pool.setdefault(record, len(pool)) for record in groups[key]]
    if len(pool) > 65535:
        raise ValueError("too many vertices")
    return (pack.MODEL_HEADER.pack(len(pool), len(indices), len(ranges), radius) + b"".join(ranges) +
            b"".join(pool) + struct.pack(f"<{len(indices)}H", *indices))
