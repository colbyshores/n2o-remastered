"""For insects the game draws as several models: one picture for all of them, and fur. Not an insect itself."""
from dataclasses import dataclass, field

import numpy as np

import insect
import kit
import source
from ink import _hash, bump, smooth

FUR = source.FADE | source.TWO_SIDED


@dataclass
class Kin(insect.Insect):
    """An insect that shares its picture with its relatives. family: a dict they all hold; the relatives' parts are painted
    once, each skin on the first of them that wears it, and all get the same bytes. poses: they are the same animal at
    different times, so none stands in another's light. light: for things that roll, whose painted light may not favour one
    side, and for very pale ones, which insect.painted would burn out: (unit normals) -> brightness, 1 = the picture's own; without it insect.painted lights them from above."""
    family: dict = field(default_factory=dict)
    poses: bool = True
    light: object = None

    def __post_init__(self):
        self.family.setdefault("all", []).append(self)
        if self.light:
            self.flags = source.FADE

    def tessellate(self, budget):
        whole, self.sheets = self.sheets, []
        furs = [f for f in whole if f.grid.get(budget)]
        strips = [kit.tessellate_sheet(f, budget, self.atlas) for f in furs]
        share, cost = self.share, sum(len(t) for _, t in strips)
        self.share = share - cost / budget
        mesh = insect.Insect.tessellate(self, budget)
        self.sheets, self.share = whole, share
        if self.light:
            n = mesh.v["normal"][:, :3].astype(float)
            level = np.clip(128 * self.light(n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1)), 0, 255)
            mesh.v["color"][:, :3] = np.rint(level)[:, None]
        if strips:                                      # fur is cut out of the picture: one draw, seen from both sides
            vs, ts, count, first = [mesh.v], [mesh.i], len(mesh.v), mesh.i.size
            for f, (v, t) in zip(furs, strips):
                n = v["normal"][:, :3] / 127.0
                light = np.clip(128 * (0.62 + 0.9 * np.maximum(n @ (0.0, 1.0, 0.5), 0)), 0, 255)    # as insect.painted, softer
                v["color"][:, :3] = np.rint(light)[:, None]
                vs.append(v)
                ts.append(t + count)
                count += len(v)
            size = sum(t.size for t in ts[1:])
            mesh = source.Mesh(np.concatenate(vs), np.concatenate(ts), [*mesh.ranges, (first, size, source.OWN_TEXTURE, source.CUTOUT, FUR)])
            self.levels[budget] = mesh
        return mesh

    def bake(self):
        if "picture" not in self.family:
            todo, whole = dict(self.paint), None
            for bug in self.family["all"]:
                own = {f.skin for f in bug.sheets} | {p.skin for p in bug.parts}
                mine = {skin: todo.pop(skin) for skin in list(todo) if skin in own}
                if not mine:
                    continue
                paint, near = bug.paint, bug.neighbours
                bug.paint, bug.neighbours = mine, [] if self.poses else near
                out = insect.Insect.bake(bug)
                bug.paint, bug.neighbours = paint, near
                whole = out.copy() if whole is None else whole
                for skin in mine:
                    x, y, w, h = self.atlas.plan[skin]
                    whole[y:y + h, x:x + w] = out[y:y + h, x:x + w]
            assert not todo, f"nobody wears {sorted(todo)}"
            used = np.zeros(whole.shape[:2], bool)
            for x, y, w, h in self.atlas.plan.values():
                used[y:y + h, x:x + w] = True
            fur = any(bug.sheets for bug in self.family["all"])
            whole[~used] = (*whole[used][:, :3].mean(0).astype(np.uint8), 0 if fur else 255)
            self.family["picture"] = whole
        self.texture = self.family["picture"]
        return self.texture


class Fur(kit.Sheet):
    """A strip of hair along a line on a part. place(u, v) -> points and their normals; grid: {level: (along, across)}, a level
    without an entry has none. stops: places along u that must get a corner."""

    def __init__(self, name, place, grid, skin, weights=None, knots=(0.0, 1.0)):
        super().__init__(name, lambda u, v: place(np.interp(u, np.linspace(0, 1, len(knots)), knots), v), grid, skin, weights)


def strands(along, across, length, count, seed=0, lean=0.5, wide=0.42, layers=3):
    """How surely a hair covers a place: across 0 at the roots .. 1 at the tips; `count` hairs per layer along the strip,
    length(place) of 0..1. Returns (cover, a random shade per hair)."""
    cover, shade = np.zeros(along.shape), np.zeros(along.shape)
    for layer in range(layers):
        x = (along - lean * across / count * 3) * count + layer * 0.37
        i = np.floor(x).astype(np.int64)
        for d in (-1, 0, 1):
            j = i + d
            a, b, c = (_hash(j, 0 * j + layer, 0 * j + k, seed) for k in range(3))
            reach = length((j + 0.5) / count) * (0.55 + 0.45 * a)
            centre = j + 0.5 + (b - 0.5) * 0.7 + (c - 0.5) * 1.2 * across
            half = wide * np.maximum(1 - across / np.maximum(reach, 1e-3), 0) ** 0.6
            on = smooth(half + 0.10, half - 0.10, np.abs(x - centre)) * (across < reach)
            shade = np.where(on > cover, 0.6 + 0.4 * c, shade)
            cover = np.maximum(cover, on)
    return cover, shade
