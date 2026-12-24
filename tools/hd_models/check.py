#!/usr/bin/env python3
"""Checks finished insects against the original on the player's disc. Exit code 1 if one fails.

usage: check.py [NAME... or NAME.4C] [--dir build-assets/hd]     (none: all)"""
import argparse
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np                      # noqa: E402
from PIL import Image                   # noqa: E402
from scipy import ndimage               # noqa: E402

import insect                           # noqa: E402
import poses                            # noqa: E402
import source                           # noqa: E402
import view                             # noqa: E402
from build import INSECTS, shown        # noqa: E402

BUDGET = 0.05               # triangles, against the level's number
FLIPPED = 0.002             # share of the area whose face looks against the normals of all its corners
NEAR = 0.02                 # of the insect's length: how far apart two outlines may lie and still agree
OUTLINE = {12000: 0.97, 1200: 0.97, 600: 0.97, 300: 0.95}    # least agreement, mean of eight directions
OUTLINE_WORST = 0.93        # and in the worst of them
OPEN_BEHIND = {0x0E: 0.89}  # the original has no underside there, so from behind one sees through it; ours is closed
REACH = 14.0                # units between a handle's point in the original and the new part that carries it
FOLLOW = 0.9                # least weight there
STRETCH = 0.12              # how much an edge may grow, of the insect's length, beyond the original's own stretch
FLOOR = 6.0                 # units between the lowest points
COLOUR = 0.10               # difference of the mean colours, 0..1
PAD = 3.0                   # texels between a triangle's corner and the edge of its skin's area
DIRECTIONS = [(math.pi / 4 * k, 0.40) for k in range(8)]


def surface(mesh, bad):
    """Closed, facing outwards, nothing degenerate; for the solid range."""
    first, count = mesh.ranges[0][:2]
    tri = mesh.i[first // 3:(first + count) // 3]
    p, n = mesh.v["pos"].astype(float), mesh.v["normal"][:, :3].astype(float)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    edges = np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]])
    seen = {tuple(e) for e in edges}
    if len(seen) != len(edges) or any((b, a) not in seen for a, b in seen):
        bad.append("a surface is open or its triangles disagree")
    a, b, c = (p[tri[:, k]] for k in range(3))
    cross = np.cross(b - a, c - a)
    area = np.linalg.norm(cross, axis=1) / 2
    facing = np.einsum("ij,ikj->ik", cross, n[tri]).max(1)
    share = float(area[facing < 0].sum() / area.sum())
    if share > FLIPPED:
        bad.append(f"{share:.1%} of the surface is flipped")
    label = np.arange(len(p))                               # separate pieces, by joined corners
    while True:
        low = label[tri].min(1)
        new = label.copy()
        np.minimum.at(new, tri.ravel(), np.repeat(low, 3))
        if (new == label).all():
            break
        label = new
    for piece in np.unique(label[tri[:, 0]]):
        mine = label[tri[:, 0]] == piece
        centre = p[tri[mine]].mean((0, 1))
        if np.einsum("ij,ij->i", a[mine] - centre, np.cross(b[mine] - centre, c[mine] - centre)).sum() <= 0:
            bad.append(f"piece {piece} is inside out")
    thin = int((area < 1e-4).sum())
    if thin:
        bad.append(f"{thin} triangles without area")
    return share, len(np.unique(label[tri[:, 0]]))


def weights(mesh, handles, bad):
    h, w = mesh.v["handle"].astype(int), mesh.v["weight"].astype(int)
    if ((h != 255) & (h >= max(handles, 1))).any() or ((h == 255) & (w > 0)).any() or (w.sum(1) > 255).any():
        bad.append("bad handle or weight")
    if handles == 0 and w.any():
        bad.append("weights without handles")


def moving(number, mesh, original, handles, length, bad):
    """Every handle carries a part that stands where the original's did, and no edge is torn."""
    if not handles:
        return 0.0, 0.0
    group, old, new = poses.groups(number, original.v), original.v["pos"].astype(float), mesh.v["pos"].astype(float)
    h, w = mesh.v["handle"].astype(int), mesh.v["weight"].astype(int)
    worst = 0.0
    for k in range(handles):
        spots = old[group == k + 1]
        if not len(spots):                  # the Colorado beetle's seam: its points are those of the other side
            continue
        carried = np.where(h[:, 0] == k, w[:, 0], 0) + np.where(h[:, 1] == k, w[:, 1], 0) >= FOLLOW * 255
        if not carried.any():
            bad.append(f"handle {k} carries nothing")
            continue
        middle = spots.mean(0)
        box = np.maximum(np.maximum(spots.min(0) - new[carried], new[carried] - spots.max(0)), 0)
        away = min(float(np.linalg.norm(box, axis=1).min()), float(np.linalg.norm(new[carried] - middle, axis=1).min()))
        worst = max(worst, away)
        if away > REACH:
            bad.append(f"handle {k} is {away:.0f} units from its place")
    stretch = 0.0
    for clock in poses.extremes(number, handles, count=8):
        d = poses.moves(number, clock)

        def growth(m, rest, moved):
            e = np.concatenate([m.i[:, [0, 1]], m.i[:, [1, 2]], m.i[:, [2, 0]]])
            return np.linalg.norm(moved[e[:, 0]] - moved[e[:, 1]], axis=1) - np.linalg.norm(rest[e[:, 0]] - rest[e[:, 1]], axis=1)
        mine = growth(mesh, new, view.posed(mesh, d)).max()
        theirs = growth(original, old, poses.posed_original(number, original, d)).max()
        stretch = max(stretch, float(mine - max(theirs, 0)) / length)
    if stretch > STRETCH:
        bad.append(f"an edge grows by {stretch:.2f} of the length more than the original's")
    return worst, stretch


def picture(meshes, textures, rot, at, scale, size, flat=False):
    c = view.Canvas(size, size, 1)
    for mesh, own in zip(meshes, textures):
        c.add(mesh, own, rot, at, scale, plain=(1, 1, 1) if flat else None)
    return c


def outline(old, new, old_tex, new_tex, size=360):
    """(agreement per direction, plain overlap per direction, mean colours). Agreement: the share of both outlines that
    has the other within NEAR; plain overlap (intersection over union) punishes thin legs for half a pixel."""
    pos = np.concatenate([m.v["pos"] for m in old]).astype(float)
    length = float(np.ptp(pos, 0).max())
    agree, overlap, colours = [], [], [[], []]
    for yaw, pitch in DIRECTIONS:
        rot = view.turn(yaw, pitch)
        at, scale = view.fit(pos, rot, size, size, 0.8)
        a, b = (picture(m, t, rot, at, scale, size) for m, t in ((old, old_tex), (new, new_tex)))
        ma, mb = a.mask(), b.mask()
        reach = NEAR * length * scale
        da, db = ndimage.distance_transform_edt(~ma), ndimage.distance_transform_edt(~mb)
        agree.append(((db[ma] <= reach).sum() + (da[mb] <= reach).sum()) / (ma.sum() + mb.sum()))
        overlap.append((ma & mb).sum() / (ma | mb).sum())
        both = ma & mb
        colours[0].append(a.rgb[both].mean(0))
        colours[1].append(b.rgb[both].mean(0))
    return np.array(agree), np.array(overlap), np.mean(colours[0], 0), np.mean(colours[1], 0)


def padding(bug, meshes, bad):
    """Every corner of a triangle lies in one skin's area, inside its padding; areas do not overlap."""
    used = np.zeros((512, 512), int)
    for x, y, w, h in bug.atlas.plan.values():
        used[y:y + h, x:x + w] += 1
    if used.max() > 1:
        bad.append("texture areas overlap")
    for mesh in meshes:
        uv = mesh.v["uv"][mesh.i].astype(float) * 512
        ok = np.zeros(len(uv), bool)
        for x, y, w, h in bug.atlas.plan.values():
            lo, hi = np.array((x, y)) + PAD, np.array((x + w, y + h)) - PAD
            ok |= ((uv >= lo) & (uv <= hi)).all((1, 2))
        if not ok.all():
            bad.append(f"{int((~ok).sum())} triangles leave their texture area")


def check(bugs, folder):
    bad, report = [], {}
    worst = min([OUTLINE_WORST, *(OPEN_BEHIND[b.number] for b in bugs if b.number in OPEN_BEHIND)])
    loaded, textures = {n: [] for n in insect.LEVELS}, []
    old = [source.original(b.number) for b in bugs]
    for bug in bugs:
        rest, handles, _ = insect.read((folder / "models" / f"{bug.number:03d}.bin").read_bytes())
        top, also, _ = insect.read((folder / "models" / f"{bug.number:03d}.top.bin").read_bytes())
        if len(rest) != 3 or len(top) != 1 or handles != also or handles != bug.handles:
            bad.append("wrong number of levels or handles")
        for n, mesh in zip(insect.LEVELS, top + rest):
            loaded[n].append(mesh)
        rgba = np.asarray(Image.open(folder / "textures" / f"{bug.number:03d}.png"))
        if rgba.shape != (512, 512, 4):
            bad.append(f"texture is {rgba.shape}")
        textures.append({source.OWN_TEXTURE: view.Picture(rgba)})
        padding(bug, top + rest, bad)
    old_tex = [view.original_pictures(t) for _, t in old]
    old_pos = np.concatenate([m.v["pos"] for m, _ in old]).astype(float)
    length = float(np.ptp(old_pos, 0).max())
    for n in insect.LEVELS:
        here, row = [], {}
        meshes = loaded[n]
        row["triangles"] = sum(m.triangles for m in meshes)
        row["draws"] = sum(len(m.ranges) for m in meshes)
        row["vertices"] = sum(len(m.v) for m in meshes)
        if abs(row["triangles"] / n - 1) > BUDGET:
            here.append(f"{row['triangles']} triangles")
        flipped, reach, stretch, pieces = 0, 0, 0, 0
        for bug, mesh, (first, _) in zip(bugs, meshes, old):
            if any(r[2] != source.OWN_TEXTURE or r[3] > 5 or r[4] & ~7 or r[1] % 3 for r in mesh.ranges):
                here.append("bad range")
            if ((mesh.v["uv"] < 0) | (mesh.v["uv"] > 1)).any():
                here.append("texture coordinates outside the texture")
            f, k = surface(mesh, here)
            weights(mesh, bug.handles, here)
            r, s = moving(bug.number, mesh, first, bug.handles, length, here)
            flipped, reach, stretch, pieces = max(flipped, f), max(reach, r), max(stretch, s), pieces + k
        agree, overlap, was, now = outline([m for m, _ in old], meshes, old_tex, textures)
        if agree.mean() < OUTLINE[n] or agree.min() < worst:
            here.append(f"outline agrees {agree.mean():.2f}, worst {agree.min():.2f}")
        if np.abs(was - now).max() > COLOUR:
            here.append(f"mean colour {np.round(was, 2).tolist()} became {np.round(now, 2).tolist()}")
        low = float(min(m.v["pos"][:, 1].min() for m in meshes) - old_pos[:, 1].min())
        if abs(low) > FLOOR:
            here.append(f"stands {low:+.0f} units off the wall")
        was, now = [round(float(c), 3) for c in was], [round(float(c), 3) for c in now]
        row.update(pieces=pieces, flipped=round(flipped, 4), handle_distance=round(reach, 1), stretch=round(stretch, 3), outline_mean=round(float(agree.mean()), 3),
                   outline_worst=round(float(agree.min()), 3), overlap_mean=round(float(overlap.mean()), 3),
                   colour_before=was, colour_now=now, floor=round(low, 1), problems=here)
        report[n] = row
        bad += [f"{n}: {b}" for b in here]
    return bad, report


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", default=INSECTS)
    ap.add_argument("--dir", type=Path, default=source.OUT)
    ap.add_argument("--quiet", action="store_true", help="only the verdicts")
    a = ap.parse_args()
    failed, whole = False, {}
    for name, bugs in ((label, bugs) for asked in a.names for label, bugs in shown(asked).items()):
        bad, report = check(bugs, a.dir)
        whole[name] = report
        for n, r in () if a.quiet else report.items():
            print(f"{name} {n}: {r['triangles']} triangles, {r['draws']} draws, outline {r['outline_mean']}/{r['outline_worst']} (overlap {r['overlap_mean']}), "
                  f"handles within {r['handle_distance']}, stretch {r['stretch']}, flipped {r['flipped']:.2%}, colour {r['colour_before']} -> {r['colour_now']}, floor {r['floor']}")
        print(f"{name}: {'ok' if not bad else 'FAILED: ' + '; '.join(bad)}", flush=True)
        failed |= bool(bad)
    if not a.quiet:
        (a.dir / "check.json").write_text(json.dumps(whole, indent=1))
    return failed


if __name__ == "__main__":
    sys.exit(main())
