"""What the three beetles have in common beyond the red one (beetle.py): the bend of the dead ones, and variants that share a
picture. Not an insect itself: no make().

When a beetle is shot the game shows another model of it for 60 steps, tumbling away (kill.c, N2O_T_FX_BEETLE): 1D for the
yellow 04, 1E for the red 08, 1F for the blue 09. It is the same beetle with its head and tail bent up and stiff legs."""
from dataclasses import dataclass

import numpy as np
from scipy.interpolate import PchipInterpolator

import insect
from kit import Blob, Part, smooth, unit


class Bend:
    """Bends about the x axis. rows: (z, degrees, y, z of where that place goes), measured on the original pair of models."""

    def __init__(self, rows):
        rows = np.array(sorted(rows), float)
        self.low, self.high = rows[0, 0], rows[-1, 0]
        self.curve = PchipInterpolator(rows[:, 0], rows[:, 1:], axis=0)

    def __call__(self, p):
        z = np.clip(p[..., 2], self.low, self.high)
        r = self.curve(z)
        a, y, beyond = np.radians(r[..., 0]), p[..., 1], p[..., 2] - z
        return np.stack([p[..., 0], r[..., 1] + y * np.cos(a) - beyond * np.sin(a), r[..., 2] + y * np.sin(a) + beyond * np.cos(a)], -1)


class Bent(Part):
    """A part with the same texture, bent; it no longer follows any handle."""

    def __init__(self, part, bend):
        self.__dict__.update({k: v for k, v in part.__dict__.items() if k != "_outward"})
        self.straight_part, self.bend, self.weights = part, bend, None

    def form(self, s, t):
        return self.bend(self.straight_part.form(s, t))


def facing(name, centre, out, along, size, **more):
    """An eye: an egg that looks along `out`; its texture's s runs along `along`. size: half lengths (along, out, across)."""
    out = unit(np.array(out, float))
    along = np.array(along, float)
    along = unit(along - out * (along @ out))
    return Blob(name, centre, along * size[0], out * size[1], np.cross(out, along) * size[2], **more)


def lift(k, colour, by=0.9):
    """Sides and rear get little of the painted light, but the original insects are as bright there as on top: evens it out."""
    away = smooth(0.55, 0.0, k.n @ (0.0, 0.894, 0.447)) * smooth(0.40, 0.48, k.h)
    return np.clip(colour * (1 + by * away)[..., None], 0, 1)


@dataclass
class Variant(insect.Insect):
    """One of several models of one insect of which the game shows one at a time: the others cast no shadow on it, and it can
    use the picture of its twin, the same to the byte."""
    twin: insect.Insect = None

    def bake(self):
        self.neighbours = []
        if self.twin is None:
            return super().bake()
        if not hasattr(self.twin, "texture"):
            self.twin.tessellate(insect.LEVELS[0])
            self.twin.bake()
        self.texture = self.twin.texture
        return self.texture


def dead(number, name, alive, bend):
    return Variant(number, name, [Bent(p, bend) for p in alive.parts], alive.atlas, alive.paint, handles=0, flags=alive.flags, twin=alive)
