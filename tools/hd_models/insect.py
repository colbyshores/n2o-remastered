"""One insect: its parts, its texture plan and painters, and how all of it becomes hd/NNN blobs."""
import struct
from dataclasses import dataclass, field

import numpy as np

import ink
import kit
import source

LEVELS = (12000, 1200, 600, 300)
OCCLUSION = 0.55            # how dark a fully hidden place gets: baked in gently


@dataclass
class Insect:
    number: int
    name: str
    parts: list
    atlas: kit.Atlas
    paint: dict                         # {skin: function(Skin) -> rgb or rgba, 0..1}
    handles: int
    flags: int = source.LIT
    sheets: list = field(default_factory=list)          # wings
    share: float = 1.0                  # of the budget, when an insect is drawn as two models
    neighbours: list = field(default_factory=list)      # meshes that stand around it when shadows are baked
    levels: dict = field(default_factory=dict)
    samplers: dict = field(default_factory=dict)

    def sampler(self, part, detailed):
        key = (part.name, detailed)
        if key not in self.samplers:
            self.samplers[key] = kit.Sampler(part, detailed)
        return self.samplers[key]

    def tessellate(self, budget):
        parts = [p for p in self.parts if p.least <= budget]
        samplers = [self.sampler(p, budget == LEVELS[0]) for p in parts]
        wings = [kit.tessellate_sheet(w, budget, self.atlas) for w in self.sheets]
        wing_cost = sum(2 * len(t) for _, t in wings)   # drawn twice: solid veins, then the skin between them
        solid = [kit.tessellate_part(k, r, m, self.atlas)
                 for k, (r, m) in zip(samplers, kit.allot(samplers, budget * self.share - wing_cost))]
        ranges, vs, ts, count, first = [], [], [], 0, 0
        for group, kinds in ((solid, ((source.OPAQUE, self.flags),)),
                             (wings, ((source.CUTOUT, source.FADE | source.TWO_SIDED), (source.MIX, source.FADE | source.TWO_SIDED)))):
            if not group:
                continue
            tris = []
            for v, t in group:
                vs.append(v)
                tris.append(t + count)
                count += len(v)
            tris = np.concatenate(tris)
            for blend, flags in kinds:
                ts.append(tris)
                ranges.append((first, tris.size, source.OWN_TEXTURE, blend, flags))
                first += tris.size
        mesh = source.Mesh(np.concatenate(vs), np.concatenate(ts), ranges)
        self.levels[budget] = mesh
        return mesh

    def bake(self):
        """The texture, 512 x 512 RGBA, from the painters; the most detailed level casts the soft shadows."""
        size, over = self.atlas.SIZE, ink.OVER
        out = np.zeros((size * over, size * over, 4))
        out[..., 3] = 1
        used = np.zeros((size, size), bool)
        top = self.levels[LEVELS[0]]
        solid = source.Mesh(top.v, top.i[:top.ranges[0][1] // 3], [top.ranges[0]])
        for mesh in self.neighbours:
            solid = join(solid, mesh)
        sky = ink.Sky(solid)
        for skin, painter in self.paint.items():
            x, y, w, h = self.atlas.plan[skin]
            assert not used[y:y + h, x:x + w].any(), f"{skin} overlaps another skin"
            used[y:y + h, x:x + w] = True
            place = np.s_[y * over:(y + h) * over, x * over:(x + w) * over]
            wing = [s for s in self.sheets if s.skin == skin]
            if wing:
                u, v = self.atlas.texels(skin, over)
                out[place] = painter(np.clip(v, 0, 1), np.clip(u, 0, 1))
                continue
            wearers = [p for p in self.parts if p.skin == skin]
            k = ink.Skin(wearers[0], self.atlas)
            colour = painter(k)
            s, t = np.linspace(0.004, 0.996, 56), np.linspace(0, 0.5, 28)
            light = 0
            for p in wearers:
                for side in (1, -1):
                    points, normals = p.surface(s[:, None], side * t[None])
                    light = light + sky.seen(points, normals)
            light = light / (2 * len(wearers))
            light = np.clip(light * 1.15, 0, 1)
            gentle = ink.pick(light[..., None], (28, 56), k.t * 2 * 28 - 0.5, k.s * 56 - 0.5)[..., 0]
            out[place][..., :3] = colour * (1 - OCCLUSION * (1 - gentle))[..., None]
        small = out.reshape(size, over, size, over, 4).mean((1, 3))
        clear = ~used
        small[clear] = (*small[used][:, :3].mean(0), 1 if not self.sheets else 0)
        self.texture = (np.clip(small, 0, 1) * 255 + 0.5).astype(np.uint8)
        return self.texture


def join(a, b):
    b_v = np.zeros(len(b.v), a.v.dtype)
    for name in ("pos", "uv", "color", "normal"):
        b_v[name] = b.v[name]
    first, count, *rest = a.ranges[0]
    return source.Mesh(np.concatenate([a.v, b_v]), np.concatenate([a.i, b.i + len(a.v)]), [(0, count + b.i.size, *rest)])


def painted(mesh):
    """The same level without the game's lights, as the original insects are: the light it has on the floor, facing the
    player, goes into its vertex colours, so it looks the same wherever it sits. No red in it: that is the camera's."""
    v = mesh.v.copy()
    n = v["normal"][:, :3] / 127.0
    solid = np.zeros(len(v), bool)
    ranges = []
    for first, count, image, blend, flags in mesh.ranges:
        if flags & source.LIT:
            solid[mesh.i[first // 3:(first + count) // 3]] = True
            flags = flags & ~source.LIT | source.FADE
        ranges.append((first, count, image, blend, flags))
    light = 0.30 + 2.0 * np.maximum(n @ (0.0, 1.0, 0.5), 0) + 0.12 * np.maximum(-n[:, 1], 0)
    v["color"][:, :3] = np.where(solid[:, None], np.rint(np.clip(128 * light, 0, 255))[:, None], v["color"][:, :3])
    return source.Mesh(v, mesh.i, ranges)


def level_blob(mesh):
    """n2o_model_header, ranges, n2o_hd_vertex[], u16 indices; no vertex twice, each range in a cache-friendly order."""
    order, new = {}, []
    for q in mesh.i.ravel():
        if q not in order:
            order[q] = len(new)
            new.append(q)
    v, idx = mesh.v[new], np.array([order[q] for q in mesh.i.ravel()])
    if len(v) > 65535:
        raise ValueError("too many vertices")
    radius = float(np.linalg.norm(v["pos"], axis=1).max()) * 1.00001
    out = struct.pack("<IIIf", len(v), idx.size, len(mesh.ranges), radius)
    out += b"".join(struct.pack("<IIHBB", *r) for r in mesh.ranges)
    out += v.tobytes() + idx.astype("<u2").tobytes()
    return out + bytes(-len(out) % 4), radius


def blob(meshes, handles):
    parts = [level_blob(m) for m in meshes]
    at, offsets = 28, []
    for data, _ in parts:
        offsets.append(at)
        at += len(data)
    head = struct.pack("<IIf4I", len(parts), handles, max(r for _, r in parts), *(offsets + [0] * 4)[:4])
    return head + b"".join(d for d, _ in parts)


def read(data):
    """([Mesh per level], handle count, radius) of a blob; raises ValueError when it breaks the contract of pack.h."""
    lods, handles, radius, *offsets = struct.unpack_from("<IIf4I", data)
    if not 1 <= lods <= 4 or handles > 20:
        raise ValueError("bad header")
    meshes = []
    for at in offsets[:lods]:
        if at % 4 or at < 28:
            raise ValueError("bad offset")
        nv, ni, nr, own = struct.unpack_from("<IIIf", data, at)
        ranges = [struct.unpack_from("<IIHBB", data, at + 16 + 12 * k) for k in range(nr)]
        v = np.frombuffer(data, source.HD_VERTEX, nv, at + 16 + 12 * nr)
        i = np.frombuffer(data, "<u2", ni, at + 16 + 12 * nr + 32 * nv).astype(int)
        if i.max() >= nv or own > radius * 1.0001 or [r[0] for r in ranges] != list(np.cumsum([0] + [r[1] for r in ranges])[:-1]):
            raise ValueError("bad level")
        meshes.append(source.Mesh(v, i, ranges))
    return meshes, handles, radius
