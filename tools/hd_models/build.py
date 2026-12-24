#!/usr/bin/env python3
"""Builds the detailed insects of SPEC.md 5.7 from the player's disc: build-assets/hd/models/NNN.bin (hd/NNN of
n2o_core/include/n2o/pack.h: 1200, 600 and 300 triangles), NNN.top.bin (12,000) and textures/NNN.png. Their light is in the
vertex colours, as in the original insects (owner, 2026-12-23). lit/NNN.bin is the same lit by the game, for comparison only.

usage: build.py [beetle ant widow mosquito] [--out build-assets/hd]"""
import argparse
import importlib
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from PIL import Image                   # noqa: E402

import insect                           # noqa: E402
import source                           # noqa: E402

PILOT = ("beetle", "ant", "widow", "mosquito")


def models(name):
    """An insect module makes one Insect, or a list when the game draws it as several models."""
    made = importlib.import_module(f"bugs.{name}").make()
    return made if isinstance(made, list) else [made]


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    part = path.with_name(path.name + ".part")
    part.write_bytes(data)
    os.replace(part, path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", default=PILOT)
    ap.add_argument("--out", type=Path, default=source.OUT)
    a = ap.parse_args()
    os.nice(max(0, 15 - os.nice(0)))
    for name in a.names:
        started = time.time()
        together = models(name)
        for bug in together:
            for level in insect.LEVELS:
                bug.tessellate(level)
        for bug in together:
            bug.neighbours += [other.levels[insect.LEVELS[0]] for other in together if other is not bug]
            texture = bug.bake()
            top, *rest = (bug.levels[n] for n in insect.LEVELS)
            write(a.out / "models" / f"{bug.number:03d}.bin", insect.blob([insect.painted(m) for m in rest], bug.handles))
            write(a.out / "models" / f"{bug.number:03d}.top.bin", insect.blob([insect.painted(top)], bug.handles))
            write(a.out / "lit" / f"{bug.number:03d}.bin", insect.blob(rest, bug.handles))
            path = a.out / "textures" / f"{bug.number:03d}.png"
            path.parent.mkdir(parents=True, exist_ok=True)
            Image.fromarray(texture).save(path)
            print(f"{bug.number:03d} {bug.name}: " + ", ".join(f"{bug.levels[n].triangles}" for n in insect.LEVELS) + " triangles")
        print(f"{name}: {time.time() - started:.0f} s", flush=True)


if __name__ == "__main__":
    main()
