"""How the game moves an insect: its own code (n2o_core/src/game/view_anim.c), compiled into a small library."""
import ctypes
import hashlib
import os
import subprocess
import tempfile
from functools import lru_cache
from pathlib import Path

import numpy as np

import source

CORE = source.ROOT / "n2o_core"
FILES = [CORE / "src" / "game" / "view_anim.c"]
WRAPPER = """#include "view_local.h"
int hd_groups(void) { return ART_GROUPS; }
float n2o_fast_sin(float angle) { return sinf(angle * (6.2831853f / 4096.0f)); }
"""


@lru_cache(None)
def _library():
    folder = Path(os.environ.get("HD_WORK", tempfile.gettempdir()))
    folder.mkdir(parents=True, exist_ok=True)
    code = b"".join(f.read_bytes() for f in [*FILES, CORE / "src" / "game" / "view_local.h"])
    lib = folder / f"poses-{hashlib.sha256(code).hexdigest()[:12]}.so"
    if not lib.exists():
        wrapper = folder / "poses-wrapper.c"
        wrapper.write_text(WRAPPER)
        subprocess.run(["gcc", "-O1", "-shared", "-fPIC", f"-I{CORE / 'include'}", f"-I{CORE / 'src' / 'game'}", wrapper, *FILES,
                        "-o", lib, "-lm"], check=True)
    made = ctypes.CDLL(str(lib))
    made.n2o_anim_pose.restype = ctypes.c_float
    made.n2o_anim_pose.argtypes = [ctypes.c_int, ctypes.c_float, ctypes.c_float, ctypes.c_void_p, ctypes.c_void_p]
    return made


def groups(number, vertices):
    """Per vertex of the original model: 0 = fixed, else 1 + the handle it belongs to."""
    out = np.zeros(len(vertices), np.uint8)
    v = np.ascontiguousarray(vertices)
    _library().n2o_anim_groups(number, v.ctypes.data_as(ctypes.c_void_p), len(v), out.ctypes.data_as(ctypes.c_void_p))
    return out


def moves(number, clock, timer=None):
    """Displacement of every handle [n, 3], y up, or None when the model does not move."""
    out, on = np.zeros((_library().hd_groups(), 3), np.float32), ctypes.c_bool(False)
    _library().n2o_anim_pose(number, clock, clock if timer is None else timer, out.ctypes.data_as(ctypes.c_void_p), ctypes.byref(on))
    return out.astype(float) if on.value else None


def extremes(number, handles, steps=240, count=6):
    """Clock values at which the handles are farthest from rest, or from each other; the first is an ordinary moment."""
    if not handles:
        return [0.0] * count
    clocks = np.arange(steps) * 0.5
    still = np.zeros((handles, 3))          # a shell that is shut now and then
    all_moves = np.array([(still if (d := moves(number, c)) is None else d[:handles]).ravel() for c in clocks])
    chosen = [int(np.linalg.norm(all_moves, axis=1).argmax())]
    while len(chosen) < count:
        gap = np.min([np.linalg.norm(all_moves - all_moves[c], axis=1) for c in chosen], 0)
        chosen.append(int(gap.argmax()))
    return [float(clocks[c]) for c in chosen]


def posed_original(number, mesh, displacement):
    """Vertex positions of the original model with its groups moved, as the game does it."""
    pos = mesh.v["pos"].astype(float)
    if displacement is None:
        return pos
    g = groups(number, mesh.v)
    return pos + np.vstack([np.zeros((1, 3)), displacement])[g]
