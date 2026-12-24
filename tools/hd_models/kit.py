"""The modelling kit: every part of an insect is one closed, smooth surface described by curves, not by triangles.

A Part maps (s along it, t around it) to a point. t = 0 is underneath, 0.5 on top; both sides share one half of the
texture. The levels of detail are samplings of the same surface: `tessellate` spends a triangle budget over all parts
where it lowers the visible error most, so every level has the same outline and the same texture coordinates.

Axes are the pack's: x right, y up, z towards the insect's head. A front face's cross product points outwards."""
import math

import numpy as np
from scipy.interpolate import PchipInterpolator

import source

NS, NT = 160, 64            # the dense grid that stands for the exact surface: steps along, steps around (both halves)
UNDERSIDE = 0.35            # how much an error there counts


def smooth(a, b, x):
    """0 below a, 1 above b (or the reverse when a > b), smooth between."""
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(x, centre, width):
    """A soft bump: 1 at centre, 0 beyond width."""
    return smooth(1, 0, np.abs(np.asarray(x, float) - centre) / width)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Part:
    """skin: the texture area it uses. share: weight of its error. least: the smallest level that still shows it.
    flat: which ends are hidden inside another part and closed with a flat lid. detail(s, t): height in units along the
    normal, modelled in the highest level only and shaded into the texture for the others. belly: (how far up the underside
    reaches, its share of the texture's width), for big parts: nobody looks at it for long, so it gets fewer texels."""

    def __init__(self, name, skin=None, share=1.0, least=300, flat=(False, False), detail=None, weights=None, sides=(3, 64),
                 belly=None):
        self.name, self.skin, self.share, self.least, self.flat = name, skin or name, share, least, flat
        self.detail, self.weights, self.sides = detail, weights, sides
        self.belly = belly or (0.5, 0.5)

    def across(self, t):
        """Texture u for t: 0 underneath, 1 on top."""
        return np.interp(1 - np.abs(2 * (np.asarray(t) % 1) - 1), (0, self.belly[0], 1), (0, self.belly[1], 1))

    def around(self, u):
        """The reverse, for u from a little below 0 to a little above 1; beyond the edges the other side begins."""
        u = np.abs(u)
        u = np.where(u > 1, 2 - u, u)
        return np.interp(u, (0, self.belly[1], 1), (0, self.belly[0], 1)) / 2

    def form(self, s, t):
        raise NotImplementedError

    def surface(self, s, t, detailed=False):
        """(points, unit normals) at broadcast s, t."""
        s, t = np.broadcast_arrays(np.asarray(s, float), np.asarray(t, float))
        p, n = self.form(s, t), self.normal(self.form, s, t)
        if detailed and self.detail:
            def rough(a, b):
                return self.form(a, b) + self.normal(self.form, a, b) * self.detail(np.clip(a, 0, 1), b % 1)[..., None]
            return rough(s, t), self.normal(rough, s, t, 0.0015)
        return p, n

    def normal(self, f, s, t, e=0.004):
        a = np.clip(s, 2 * e, 1 - 2 * e)                # at a pole the normal is that of its rim
        ds, dt = f(a + e, t) - f(a - e, t), f(a, t + e) - f(a, t - e)
        n = unit(np.cross(ds, dt)) * self.outward
        pole = np.minimum(s, 1 - s) < 1e-6
        if pole.any():                                  # straight along the axis
            around = f(np.clip(s, 0.02, 0.98), t) + f(np.clip(s, 0.02, 0.98), t + 0.5)
            axis = unit(f(np.clip(s, 0, 1), t) - around / 2)
            n = np.where(pole[..., None], axis, n)
        return n

    @property
    def outward(self):
        if not hasattr(self, "_outward"):
            s, t = np.meshgrid(np.linspace(0.02, 0.98, 24), np.arange(16) / 16, indexing="ij")
            p = self.form(s, t)
            q, r = np.roll(p, -1, 1), np.roll(p, -1, 0)
            centre = p.mean((0, 1))
            volume = np.einsum("ijk,ijk->ij", p - centre, np.cross(r - p, q - p))[:-1].sum()
            self._outward = 1.0 if volume > 0 else -1.0
        return self._outward


class Loft(Part):
    """Cross-sections along a spine. rows: (x, y, z, half width, height above, depth below[, power above, power below]);
    power 1 = ellipse, less = squarer. Rows lie on the spine; ends whose size is 0 are round poles.
    up: which way 'above' points; the section stands square to the spine. shape(s, t, across, high): bends sections."""

    def __init__(self, name, rows, up=(0, 1, 0), shape=None, straight=None, **more):
        super().__init__(name, **more)
        rows = np.array([list(r) + [1.0] * (8 - len(r)) for r in rows], float)
        size = rows[:, 3:6] @ (0.5, 0.25, 0.25)
        step = np.sqrt((np.diff(rows[:, :3], axis=0) ** 2).sum(1) + np.diff(size) ** 2)
        self.length = float(step.sum())
        self.at = np.concatenate([[0], np.cumsum(step)]) / step.sum()
        self.curve = PchipInterpolator(self.at, rows, axis=0)
        self.rows, self.up, self.shape = rows, np.array(up, float), shape
        self.straight = straight                        # sections stand square to this direction instead of the spine

    def row(self, k):
        """s of row k."""
        return float(self.at[k])

    def s_of(self, axis, value):
        """s where the spine reaches a coordinate; for lofts that run one way."""
        s = np.linspace(0, 1, 2001)
        return float(s[np.abs(self.curve(s)[:, axis] - value).argmin()])

    def frame(self, s):
        if self.straight is not None:
            along = np.broadcast_to(unit(np.array(self.straight, float)), (*s.shape, 3))
        else:
            e = 0.02                                    # a wide step rounds the joints
            along = unit(self.curve(np.clip(s + e, 0, 1))[..., :3] - self.curve(np.clip(s - e, 0, 1))[..., :3])
        side = unit(np.cross(self.up, along))
        return side, np.cross(along, side)

    def form(self, s, t):
        r = self.curve(np.clip(s, 0, 1))
        a = 2 * np.pi * t
        sn, cs = np.sin(a), -np.cos(a)
        high = cs > 0
        power = np.where(high, r[..., 6], r[..., 7])
        across = np.sign(sn) * np.abs(sn) ** power
        up = np.sign(cs) * np.abs(cs) ** power * np.where(high, r[..., 4], r[..., 5])
        across = across * r[..., 3]
        if self.shape:
            across, up = self.shape(np.clip(s, 0, 1), t % 1, across, up)
        side, above = self.frame(s)
        return r[..., :3] + side * across[..., None] + above * up[..., None]


class Blob(Part):
    """An egg: centre, three axis vectors (its s runs along the first)."""

    def __init__(self, name, centre, along, up, side, **more):
        super().__init__(name, **more)
        self.c, self.a, self.u, self.w = (np.array(v, float) for v in (centre, along, up, side))
        self.length = 2.2 * float(np.linalg.norm(self.a))

    def form(self, s, t):
        b, a = np.pi * np.clip(s, 0, 1), 2 * np.pi * t
        r = np.sin(b)
        return (self.c + self.a * -np.cos(b)[..., None] + self.w * (r * np.sin(a))[..., None]
                + self.u * (r * -np.cos(a))[..., None])


class Sheet:
    """A wing: a thin surface seen from both sides, (u along it, v across) in 0..1. grid: {level: (along, across)}."""

    def __init__(self, name, form, grid, skin=None, weights=None):
        self.name, self.form, self.grid, self.skin, self.weights = name, form, grid, skin or name, weights


# ---------------------------------------------------------------------------------------------- choosing rings and sides

def _spans(points, weight):
    """cost[i, j]: what a straight step from sample i to j misses (squared), summed over the samples between and the other
    direction; points [n, m, c], weight [m]. Running sums make it cheap."""
    n = len(points)
    q = (points - points.mean((0, 1))) * np.sqrt(weight)[None, :, None]
    q = q.reshape(n, -1)
    k = np.arange(n, dtype=float)

    def running(x):
        return np.concatenate([np.zeros((1, *x.shape[1:])), np.cumsum(x, 0)])
    plain, by_k, square = running(q), running(q * k[:, None]), running((q * q).sum(1))
    own = q @ q.T
    i, j = np.triu_indices(n, 2)
    span = (j - i).astype(float)
    # over the samples i+1 .. j-1: sum of f p, of (1 - f) p, with f = (k - i) / span
    total = np.empty(len(i))
    for at in range(0, len(i), 4096):
        x, y, w = i[at:at + 4096], j[at:at + 4096], span[at:at + 4096]
        sum_p = plain[y] - plain[x + 1]
        sum_fp = (by_k[y] - by_k[x + 1] - x[:, None] * sum_p) / w[:, None]
        ff = (w - 1) * (2 * w - 1) / (6 * w)                # sums of f^2, and of f (1 - f)
        fg = (w - 1) / 2 - ff
        total[at:at + 4096] = (square[y] - square[x + 1] - 2 * (q[y] * sum_fp).sum(1) - 2 * (q[x] * (sum_p - sum_fp)).sum(1)
                               + ff * (own[x, x] + own[y, y]) + 2 * fg * own[x, y])
    cost = np.zeros((n, n))
    cost[i, j] = np.maximum(total, 0)
    return cost


def _best(cost, start, end, most):
    """[(error, chosen samples)] for 1, 2, ... steps. start, end: cost of beginning or stopping at each sample."""
    n, best, back, out = len(cost), start.copy(), [], []
    upper = np.where(np.arange(n)[None] > np.arange(n)[:, None], cost, np.inf)
    for _ in range(most):
        total = best[:, None] + upper
        back.append(total.argmin(0))
        best = total.min(0)
        k = int((best + end).argmin())
        chain, error = [k], float(best[k] + end[k])
        for b in reversed(back):
            chain.append(int(b[chain[-1]]))
        out.append((error, chain[::-1]))
    return out


class Sampler:
    """Error of a part for each number of rings and sides, and the samples that reach it."""

    def __init__(self, part, detailed):
        self.part, self.detailed = part, detailed
        s, t = np.linspace(0, 1, NS + 1), np.arange(NT) / NT
        p, n = part.surface(s[:, None], t[None], detailed)
        self.s, self.p = s, p
        size = math.sqrt(((p - p.mean((0, 1))) ** 2).sum(-1).mean()) * 0.25
        q = np.concatenate([p, n * size * 0.35], -1)            # bent light counts a little, not only bent outline
        weight = np.where(np.abs(t - 0.5) > 0.3, UNDERSIDE, 1.0)
        step = np.linalg.norm(np.diff(p, axis=0), axis=-1).mean(1).sum() / NS
        ring_cost = _spans(q, weight) * step * np.linalg.norm(p[:, 0] - p[:, NT // 2], axis=-1).mean() / NT
        ends = np.full(NS + 1, np.inf)
        first, last = ends.copy(), ends.copy()
        first[0], last[NS] = 0, 0
        self.rings = [(math.inf, [0, NS])] + _best(ring_cost, first, last, 90)[1:]
        half = q[:, :NT // 2 + 1].transpose(1, 0, 2)
        around = np.linalg.norm(np.diff(p, axis=1), axis=-1).mean()
        scale = step * around
        w = np.ones(NS + 1)
        cost = _spans(half, w) * scale
        if part.belly[0] != part.belly[1]:              # no triangle may cross the line where the texture changes its scale
            line = round(part.belly[0] * NT / 2)
            cost[:line, line + 1:] = np.inf
        wide = _spans(np.concatenate([half[::-1], half[1:]]), w) * scale / 2     # the lid from -a to a, seen at the bottom
        middle = NT // 2
        low = np.array([wide[middle - k, middle + k] for k in range(NT // 2 + 1)]) * UNDERSIDE
        other = half[::-1]
        wide = _spans(np.concatenate([other[::-1], other[1:]]), w) * scale / 2
        high = np.array([wide[middle - k, middle + k] for k in range(NT // 2 + 1)])[::-1]
        if part.belly[0] != part.belly[1]:
            low[line + 1:] = np.inf
        self.sides = {}
        for open_low in (False, True):
            for open_high in (False, True):
                a, b = np.full(NT // 2 + 1, np.inf), np.full(NT // 2 + 1, np.inf)
                if open_low:
                    a[1:] = low[1:]
                else:
                    a[0] = 0
                if open_high:
                    b[:-1] = high[:-1]
                else:
                    b[-1] = 0
                for error, chain in _best(cost, a, b, NT // 2):
                    if not math.isfinite(error):
                        continue
                    count = 2 * len(chain) - (not open_low) - (not open_high)
                    if count >= 3 and error < self.sides.get(count, (math.inf,))[0]:
                        whole = sorted(set(chain) | {(NT - c) % NT for c in chain})
                        self.sides[count] = (error, whole)

    def triangles(self, rings, sides):
        lids = sum(sides - 2 if f else sides for f in self.part.flat)
        between = rings - 1 - sum(not f for f in self.part.flat)
        return 2 * sides * between + lids

    def least_rings(self):
        return 2 + sum(not f for f in self.part.flat)

    def error(self, rings, sides):
        return self.part.share * (self.rings[rings - 2][0] + self.sides[sides][0])


def allot(samplers, budget):
    """[(rings, sides)] per sampler with about `budget` triangles: the greatest gain per triangle first."""
    now = []
    for k in samplers:
        now.append([max(k.least_rings(), 3), max(k.part.sides[0], 3)])
    spent = sum(k.triangles(*n) for k, n in zip(samplers, now))
    groups = {}                                         # parts with the same skin (legs) keep the same grid
    for i, k in enumerate(samplers):
        groups.setdefault((k.part.skin, k.part.name.split(".")[0]), []).append(i)
    while True:
        best = (0, None, None)
        for members in groups.values():
            for add in ((1, 0), (2, 0), (0, 1), (0, 2), (1, 1), (3, 0)):
                gain = extra = 0
                for i in members:
                    k, (r, m) = samplers[i], now[i]
                    r2, m2 = r + add[0], m + add[1]
                    if r2 > 90 or m2 not in k.sides or m2 > k.part.sides[1]:
                        extra = math.inf
                        break
                    gain += k.error(r, m) - k.error(r2, m2) if math.isfinite(k.error(r, m)) else 1e12
                    extra += k.triangles(r2, m2) - k.triangles(r, m)
                if math.isfinite(extra) and spent + extra <= budget * 1.004 and gain / extra > best[0]:
                    best = (gain / extra, members, (add, extra))
        if best[1] is None:
            return now
        for i in best[1]:
            now[i][0] += best[2][0][0]
            now[i][1] += best[2][0][1]
        spent += best[2][1]


# ---------------------------------------------------------------------------------------------- triangles

def grow(p, n, around):
    """Moves the corners of a coarse grid out by half of what its straight edges cut off, so the outline keeps its size."""
    return p + n * around[..., None]


def tessellate_part(k, rings, sides, atlas):
    """(vertices as HD_VERTEX, triangles) of one closed part."""
    part, s_at, t_at = k.part, k.rings[rings - 2][1], k.sides[sides][1]
    s, t = k.s[s_at], np.array(t_at) / NT
    p, n = part.surface(s[:, None], t[None], k.detailed)
    lost = np.zeros(p.shape[:2])
    dense, m, r = k.p, len(t_at), len(s_at)
    for j in range(m):                                  # between neighbours round the section
        a, b = t_at[j], t_at[(j + 1) % m]
        mid = (a + ((b - a) % NT) // 2) % NT
        chord = (dense[s_at, a] + dense[s_at, b]) / 2
        cut = np.einsum("ij,ij->i", dense[s_at, mid] - chord, unit(n[:, j] + n[:, (j + 1) % m]))
        lost[:, j] += cut / 4
        lost[:, (j + 1) % m] += cut / 4
    for i in range(r - 1):                              # and along the part
        mid = (s_at[i] + s_at[i + 1]) // 2
        chord = (dense[s_at[i]][t_at] + dense[s_at[i + 1]][t_at]) / 2
        cut = np.einsum("ij,ij->i", dense[mid][t_at] - chord, unit(n[i] + n[i + 1]))
        lost[i] += cut / 4
        lost[i + 1] += cut / 4
    reach = np.linalg.norm(p - p.mean(1, keepdims=True), axis=-1)
    p = grow(p, n, np.clip(lost, -0.2 * reach, 0.35 * reach))
    first, last = (0 if part.flat[0] else 1), (r if part.flat[1] else r - 1)
    u, v = part.across(t), s
    points, normals, uvs, ss = [], [], [], []
    for i in range(first, last):
        points += list(p[i])
        normals += list(n[i])
        uvs += [(u[j], v[i]) for j in range(m)]
        ss += [s[i]] * m
    tris, count = [], last - first
    for i in range(count - 1):
        for j in range(m):
            a, b, c, d = i * m + j, i * m + (j + 1) % m, (i + 1) * m + j, (i + 1) * m + (j + 1) % m
            # the shorter diagonal
            if ((points[a] - points[d]) ** 2).sum() <= ((points[b] - points[c]) ** 2).sum():
                tris += [(a, b, d), (a, d, c)]
            else:
                tris += [(a, b, c), (b, d, c)]
    for end, row in ((0, 0), (1, count - 1)):
        ring = [row * m + j for j in range(m)]
        if end == 0:
            ring = ring[::-1]
        if part.flat[end]:
            tris += [(ring[0], ring[j], ring[j + 1]) for j in range(1, m - 1)]
        else:
            i = 0 if end == 0 else r - 1
            points.append(p[i].mean(0))
            normals.append(unit(n[i].mean(0)))
            uvs.append((0.5, float(end)))
            ss.append(float(end))
            tris += [(len(points) - 1, ring[j], ring[(j + 1) % m]) for j in range(m)]
    points, tris = np.array(points), np.array(tris)
    centre = points.mean(0)
    a, b, c = (points[tris[:, q]] - centre for q in range(3))
    if np.einsum("ij,ij->i", a, np.cross(b, c)).sum() < 0:
        tris = tris[:, ::-1]
    normals = np.array(normals)
    if m <= 4:                                          # so few sides are far from round: lean towards the real faces
        flat = np.zeros(points.shape)
        face = np.cross(points[tris[:, 1]] - points[tris[:, 0]], points[tris[:, 2]] - points[tris[:, 0]])
        for q in range(3):
            np.add.at(flat, tris[:, q], unit(face))
        normals = unit(normals + unit(flat) * (1.0 if m == 3 else 0.5))
    return vertices(part, points, normals, np.array(uvs), np.array(ss), atlas), tris


def vertices(part, points, normals, uvs, ss, atlas, colour=(128, 128, 128, 128)):
    out = np.zeros(len(points), source.HD_VERTEX)
    out["pos"], out["color"] = points, colour
    out["normal"][:, :3] = np.rint(unit(normals) * 127)
    out["uv"] = atlas.place(part.skin, uvs)
    out["handle"] = 255
    if part.weights:
        handle, weight = part.weights(points, ss, uvs)
        weight = np.rint(np.clip(weight, 0, 1) * 255).astype(int)
        over = np.maximum(weight.sum(1) - 255, 0)
        weight[:, 1] -= over
        out["weight"] = weight
        out["handle"] = np.where(weight > 0, handle, 255)
    return out


def tessellate_sheet(sheet, level, atlas):
    a, b = sheet.grid[level]
    u, v = np.meshgrid(np.linspace(0, 1, a + 1), np.linspace(0, 1, b + 1), indexing="ij")
    p = sheet.form(u.ravel(), v.ravel())
    tris = []
    for i in range(a):
        for j in range(b):
            q = i * (b + 1) + j
            tris += [(q, q + 1, q + b + 2), (q, q + b + 2, q + b + 1)]
    n = np.tile((0.0, 1.0, 0.0), (len(p), 1))
    return vertices(sheet, p, n, np.stack([v.ravel(), u.ravel()], -1), u.ravel(), atlas), np.array(tris)


# ---------------------------------------------------------------------------------------------- the texture's plan

class Atlas:
    """Where each skin lies in the square texture. plan: {skin: (x, y, width, height)} in texels of 512; the area includes
    PAD texels on every side that repeat what is beyond the edge."""
    SIZE, PAD = 512, 4

    def __init__(self, plan):
        self.plan = plan

    def place(self, skin, uv):
        x, y, w, h = self.plan[skin]
        uv, pad = np.asarray(uv, float), self.PAD
        return np.stack([(x + pad + uv[..., 0] * (w - 2 * pad)) / self.SIZE,
                         (y + pad + uv[..., 1] * (h - 2 * pad)) / self.SIZE], -1)

    def texels(self, skin, over=2):
        """(u, v) of every texel of the skin's area at `over` times the size; outside 0..1 in the padding."""
        x, y, w, h = self.plan[skin]
        pad = self.PAD
        u = ((np.arange(w * over) + 0.5) / over - pad) / (w - 2 * pad)
        v = ((np.arange(h * over) + 0.5) / over - pad) / (h - 2 * pad)
        return np.meshgrid(u, v)


# ---------------------------------------------------------------------------------------------- limbs

def limb(name, body, knee, foot, rows, handles=None, up=(0, 1, 0), **more):
    """A leg from the body over the knee to the foot. rows: (q, radius[, sideways, up]): q runs 0..1 from body to knee and
    1..2 from knee to foot (beyond 2 past it); the last two push the row off the straight line. handles: (knee, foot).
    The leg bends only at the knee, so each half stays straight when the game moves the two points, as in the original."""
    body, knee, foot = (np.array(p, float) for p in (body, knee, foot))
    out = np.sign(knee[0] - body[0]) or 1.0
    spine, qs = [], []
    for q, r, *off in rows:
        p = body + (knee - body) * q if q <= 1 else knee + (foot - knee) * (q - 1)
        off = (list(off) + [0, 0])[:2]
        spine.append((*(p + np.array((out * off[0], off[1], 0))), r, r, r))
        qs.append(q)
    part = Loft(name, spine, up=up, **more)
    along = PchipInterpolator(part.at, qs)
    if handles:
        def weights(p, s, uv):
            q = along(np.clip(s, 0, 1))
            to_knee = np.where(q <= 1, smooth(0.12, 1.0, q) * 0.35 + np.clip((q - 0.12) / 0.88, 0, 1) * 0.65, np.clip(2 - q, 0, 1))
            return np.tile(handles, (len(p), 1)), np.stack([to_knee, np.clip(q - 1, 0, 1)], 1)
        part.weights = weights
    return part
