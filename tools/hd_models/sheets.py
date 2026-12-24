#!/usr/bin/env python3
"""One picture per insect in build-assets/hd/sheets: the original beside every level, drawn as the game shades them.

usage: sheets.py [NAME... or NAME.4C] [--dir build-assets/hd] [--short]     (none: all)
--short: only the original beside 1200 triangles, in build-assets/compare"""
import argparse
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np                      # noqa: E402
from PIL import Image, ImageDraw, ImageFont     # noqa: E402

import insect                           # noqa: E402
import poses                            # noqa: E402
import source                           # noqa: E402
import view                             # noqa: E402
from build import INSECTS, shown        # noqa: E402

WIDTH = 2560
FACING = math.pi                        # the insects run towards the player
FOCAL = 320                             # of the 3DS picture, 240 lines high (tan of half the view = 120 / 320)


class Bug:
    """An insect as loaded back from its finished files, all its models together."""

    def __init__(self, bugs, folder):
        self.bugs = bugs
        self.title = f"{bugs[0].name[0].upper()}{bugs[0].name[1:]} (model{'s' * (len(bugs) > 1)} {', '.join(f'{b.number:02X}' for b in bugs)})"
        self.old = [source.original(b.number) for b in self.bugs]
        self.old_tex = [view.original_pictures(t) for _, t in self.old]
        self.levels, self.tex = {n: [] for n in insect.LEVELS}, []
        for b in self.bugs:
            rest = insect.read((folder / "models" / f"{b.number:03d}.bin").read_bytes())[0]
            top = insect.read((folder / "models" / f"{b.number:03d}.top.bin").read_bytes())[0]
            for n, m in zip(insect.LEVELS, top + rest):
                self.levels[n].append(m)
            for n, m in zip(insect.LEVELS[1:], insect.read((folder / "lit" / f"{b.number:03d}.bin").read_bytes())[0]):
                self.levels.setdefault(-n, []).append(m)
            self.tex.append({source.OWN_TEXTURE: view.Picture(np.asarray(Image.open(folder / "textures" / f"{b.number:03d}.png")))})
        self.pos = np.concatenate([m.v["pos"] for m, _ in self.old]).astype(float)

    def draw(self, canvas, level, rot, at, scale=1.0, clock=None, **more):
        """level None = the original; negative = the version the game would light."""
        meshes = [m for m, _ in self.old] if level is None else self.levels[level]
        for b, mesh, tex in zip(self.bugs, meshes, self.old_tex if level is None else self.tex):
            d = None if clock is None or not b.handles else poses.moves(b.number, clock)
            pos = poses.posed_original(b.number, mesh, d) if level is None else view.posed(mesh, d)
            canvas.add(mesh, tex, rot, at, scale, pos=pos, **more)

    def count(self, level):
        return sum(m.triangles for m in ([m for m, _ in self.old] if level is None else self.levels[level]))


def font(size):
    try:
        return ImageFont.truetype("DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default(size)


def cell(bug, level, w, h, yaw, pitch, title, fill=0.9, clock=None, over=3, zoom=None, light=None):
    rot = view.turn(yaw, pitch)
    if zoom:                                    # (point, pixels per unit)
        p = rot @ np.array(zoom[0], float)
        at, scale = (w / 2 - p[0] * zoom[1], h / 2 + p[1] * zoom[1]), zoom[1]
    else:
        at, scale = view.fit(bug.pos, rot, w, h, fill)
    c = view.Canvas(w, h, over)
    bug.draw(c, level, rot, at, scale, clock, light=light)
    image = c.image()
    ImageDraw.Draw(image).text((8, 5), title, fill=(235, 235, 235), font=font(16))
    return image


def heading(text, note=""):
    im = Image.new("RGB", (WIDTH, 40), (14, 14, 18))
    d = ImageDraw.Draw(im)
    d.text((8, 6), text, fill=(255, 220, 140), font=font(24))
    d.text((24 + d.textlength(text, font=font(24)), 13), note, fill=(170, 170, 180), font=font(16))
    return im


def screen(bug, levels, wanted=40):
    """A 400 x 240 picture, the insects at their true size on the console, on the floor of a dark tunnel."""
    w, h = 400, 240
    c = view.Canvas(w, h, 2)
    H, W = c.depth.shape
    y = (np.arange(H) + 0.5) / H
    glow = np.exp(-((y - 0.42) / 0.16) ** 2)[:, None, None]
    c.rgb[:] = np.array((0.05, 0.06, 0.10)) + (np.maximum(y - 0.42, 0) * 0.42)[:, None, None] * np.array((0.55, 0.6, 0.85)) + glow * 0.02
    size = float(np.ptp(bug.pos[:, 0]))
    for i, level in enumerate(levels):
        away = size * FOCAL / wanted
        x = (i - (len(levels) - 1) / 2) * away * w / FOCAL / (len(levels) + 0.4)
        pitch = math.atan2(700.0, away) + 0.05
        bug.draw(c, level, view.turn(FACING + x / away, pitch), (x, -away * 0.10, away), 1.0, clock=3.0, focal=FOCAL)
    return c.image()


def difference(bug, size, yaw, pitch):
    """Mean and share of clearly different pixels between 12,000 and 1200 triangles with the insect `size` pixels wide."""
    out = []
    for level in (12000, 1200):
        rot = view.turn(yaw, pitch)
        s = size / float(np.ptp(bug.pos[:, 0]))
        c = view.Canvas(size + 40, size + 40, 4)
        lo, hi = (bug.pos @ rot.T).min(0), (bug.pos @ rot.T).max(0)
        bug.draw(c, level, rot, ((size + 40) / 2 - s * (lo[0] + hi[0]) / 2, (size + 40) / 2 + s * (lo[1] + hi[1]) / 2), s)
        out.append((np.asarray(c.image()).astype(float), c.mask().any()))
    gap = np.abs(out[0][0] - out[1][0]).max(-1)
    inside = (np.abs(out[0][0] - np.array(view.BACK) * 255).max(-1) > 3)
    return float(gap[inside].mean()), float((gap[inside] > 32).mean())


def short(name, bugs, folder):
    bug = Bug(bugs, folder)
    rows = [heading(f"{bug.title}: before (left), after (right)")]
    for yaw, pitch in ((FACING, 0.5), (FACING + 0.85, 0.42)):
        rows.append(view.grid([cell(bug, n, 700, 480, yaw, pitch, f"{'original' if n is None else 'new'}, {bug.count(n):,} triangles") for n in (None, 1200)], 2))
    out = Image.new("RGB", (rows[1].width, sum(r.height for r in rows)), (14, 14, 18))
    y = 0
    for r in rows:
        out.paste(r, (0, y))
        y += r.height
    path = folder.parent / "compare" / f"insect-{name}.png"
    path.parent.mkdir(parents=True, exist_ok=True)
    out.save(path)
    print(path, flush=True)


def sheet(name, bugs, folder):
    bug = Bug(bugs, folder)
    rows = [heading(bug.title, "drawn with the game's own lights and movement; original art above or left")]

    def title(level):
        return f"original, {bug.count(None)} triangles" if level is None else f"{bug.count(level):,} triangles"
    rows.append(heading("All round", "original above, 1200 triangles below"))
    for level in (None, 1200):
        rows.append(view.grid([cell(bug, level, 316, 250, FACING + k * math.pi / 4, 0.45, title(level) if k == 0 else "") for k in range(8)], 8))
    rows.append(heading("The levels", "from in front, as the player meets it, and from the side"))
    order = (None, 300, 600, 1200, 12000)
    for yaw, pitch in ((FACING, 0.5), (FACING + 0.85, 0.42), (0.6, 0.6)):
        rows.append(view.grid([cell(bug, n, 507, 430, yaw, pitch, title(n)) for n in order], 5))
    zoom = 430 / {"beetle": 210, "ant": 190, "widow": 260, "mosquito": 190}.get(name, 200)
    aim = {"beetle": (0, -30, 210), "ant": (0, 10, 110), "widow": (0, -25, -10), "mosquito": (0, 8, 45)}.get(name, (0, 0, 60))
    rows.append(view.grid([cell(bug, n, 507, 430, FACING + 0.55, 0.35, title(n), zoom=(aim, zoom)) for n in order], 5))
    rows.append(heading("Movement", "the game's own poses, the extremes first; original, 1200, 600"))
    clocks = poses.extremes(bug.bugs[0].number, bug.bugs[0].handles)
    for level in (None, 1200, 600):
        rows.append(view.grid([cell(bug, level, 422, 330, FACING + 0.45, 0.35, f"{title(level)}, step {c:g}", clock=c, fill=0.8) for c in clocks], 6))
    rows.append(heading("Light", "the lights hang on the camera: on the ceiling a lit insect is dark and red. The original insects are not lit at all. Floor above, ceiling below"))
    for up in (1, -1):
        turned = np.diag((up, up, 1.0))
        rows.append(view.grid([placed(bug, n, 846, 330, turned, note) for n, note in
                               ((None, "original"), (-1200, "1200, lit by the game (lit/, not used)"), (1200, "1200, light painted in (models/)"))], 3))
    rows.append(heading("True size on the 3DS", "a 400 x 240 screen, insects 40 and 80 pixels wide: original, 300, 600, 1200; then the same pixels enlarged"))
    small, near = screen(bug, (None, 300, 600, 1200)), screen(bug, (None, 600, 1200), 80)
    strip = Image.new("RGB", (WIDTH, 496), (14, 14, 18))
    strip.paste(small, (4, 4))
    strip.paste(near, (4, 250))
    strip.paste(small.crop((20, 100, 380, 200)).resize((1080, 300), Image.Resampling.NEAREST), (412, 4))
    strip.paste(near.crop((30, 70, 370, 228)).resize((1020, 474), Image.Resampling.NEAREST), (1500, 4))
    rows.append(strip)
    rows.append(heading("On a PC", "180 pixels wide (1080 lines, the same distance) and 420 pixels wide (close); original, 600, 1200, 12,000"))
    cells = []
    for size in (180, 420):
        for n in (None, 600, 1200, 12000):
            cells.append(cell(bug, n, int(size * 1.25), int(size * 1.0), FACING + 0.35, 0.38, "", clock=3.0, over=4))
    strip = Image.new("RGB", (WIDTH, 432), (14, 14, 18))
    for i, c in enumerate(cells):
        if i < 4:
            strip.paste(c, (4 + (i % 2) * 229, 4 + (i // 2) * 184))
        else:
            strip.paste(c.crop((0, 0, 519, 420)), (466 + (i - 4) * 523, 4))
    rows.append(strip)
    out = Image.new("RGB", (WIDTH, sum(r.height for r in rows)), (14, 14, 18))
    y = 0
    for r in rows:
        out.paste(r, (0, y))
        y += r.height
    path = folder / "sheets" / f"{name}.png"
    path.parent.mkdir(parents=True, exist_ok=True)
    out.save(path)
    gaps = {size: difference(bug, size, FACING + 0.35, 0.38) for size in (180, 420, 800)}
    print(f"{path}; 12,000 against 1200 triangles, mean difference of 255 and share of clearly different pixels: "
          + ", ".join(f"{s} px wide {m:.1f} / {q:.1%}" for s, (m, q) in gaps.items()), flush=True)


def placed(bug, level, w, h, turned, text):
    rot = turned @ view.turn(FACING, 0.35)
    at, scale = view.fit(bug.pos, rot, w, h, 0.85)
    c = view.Canvas(w, h, 3)
    bug.draw(c, level, rot, at, scale)
    image = c.image()
    ImageDraw.Draw(image).text((8, 5), text, fill=(235, 235, 235), font=font(16))
    return image


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", default=INSECTS)
    ap.add_argument("--dir", type=Path, default=source.OUT)
    ap.add_argument("--short", action="store_true")
    a = ap.parse_args()
    for asked in a.names:
        for name, bugs in shown(asked).items():
            (short if a.short else sheet)(name, bugs, a.dir)


if __name__ == "__main__":
    main()
