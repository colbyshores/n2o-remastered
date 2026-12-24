"""The original insects, read from the player's disc with the converter's own code."""
import struct
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools" / "trm"), str(ROOT / "tools" / "assets")]
DISC = ROOT / "disc" / "n2o.cue"
OUT = ROOT / "build-assets" / "hd"

VERTEX = np.dtype([("pos", "<f4", 3), ("uv", "<f4", 2), ("color", "u1", 4), ("normal", "i1", 4)])
HD_VERTEX = np.dtype([*VERTEX.descr, ("handle", "u1", 2), ("weight", "u1", 2)])
OPAQUE, CUTOUT, MIX, ADD = 0, 1, 2, 3
LIT, FADE, TWO_SIDED = 1, 2, 4
OWN_TEXTURE, NO_TEXTURE = 0xFFFE, 0xFFFF


@lru_cache(None)
def _disc():
    import n2o_convert
    import n2o_model
    import n2o_tim
    import n2o_tubes
    tims = n2o_tim.parse_tims(n2o_tubes.read_disc_file(DISC, "SHIP.TIM"))
    objects = n2o_model.parse_tmd(n2o_tubes.read_disc_file(DISC, "SHIP.TMD"))
    pictures, splits = n2o_convert.picture_list(tims, objects)
    return tims, objects, pictures, splits


class Mesh:
    """What one level holds: vertices, triangles, and ranges (first index, count, texture key, blend, flags)."""

    def __init__(self, vertices, indices, ranges):
        self.v, self.i, self.ranges = vertices, indices.reshape(-1, 3), ranges

    @property
    def triangles(self):
        return len(self.i)


@lru_cache(None)
def original(number):
    """(Mesh, {texture key: RGBA}) of model `number`: each picture at its own size, one texture per picture."""
    import n2o_model
    import n2o_texture
    tims, objects, pictures, splits = _disc()
    placed = [n2o_texture.NOWHERE if p is None else
              n2o_texture.Placed(i, bool((p[1] < 255).any()), (0.0, 0.0, 1.0, 1.0), p[0].shape[1], p[0].shape[0])
              for i, p in enumerate(pictures)]
    blob = n2o_model.build(objects[number], tims, placed, splits)
    nv, ni, nr, _ = struct.unpack_from("<IIIf", blob)
    ranges = [struct.unpack_from("<IIHBB", blob, 16 + 12 * k) for k in range(nr)]
    at = 16 + 12 * nr
    v = np.frombuffer(blob, VERTEX, nv, at)
    mesh = Mesh(v, np.frombuffer(blob, "<u2", ni, at + nv * VERTEX.itemsize).astype(int), ranges)
    return mesh, {r[2]: np.dstack(pictures[r[2]]) for r in ranges if r[2] != NO_TEXTURE}
