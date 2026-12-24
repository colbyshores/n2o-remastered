"""The red beetle after a hit, model 1E: beetle.py's own parts and picture, bent."""
from bugs import beetle
from bugs.beetle_kin import Bend, dead

BEND = Bend([(-300, 14, 134, -278), (-247, 14, 83, -228), (-107, 11, 15, -115), (0, 0, -1, -2), (92, -7, 13, 90), (114, -11, 28, 112), (204, -20, 66, 193),
             (240, -25, 86, 224), (304, -32, 113, 288)])


def make():
    return dead(0x1E, "red beetle, dead", beetle.make(), BEND)
