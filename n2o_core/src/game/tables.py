"""Tables of the player's own N2O.EXE that the game needs, as pack entries "table/NAME", bytes unchanged.

    entries(exe)        {"table/classes": b"...", ...} from the file N2O.EXE of the USA disc

A module that needs another large table adds a line here and a pointer in include/n2o/game/tables.h. Rule constants
of a few numbers are written in C instead.
"""
LOAD, HEADER = 0x80021500, 0x800
TABLES = {
    "classes": (0x8008EFC0, 30 * 16),       # insect classes, one byte each, 16 per stage
}


def entries(exe):
    out = {}
    for name, (address, size) in TABLES.items():
        at = address - LOAD + HEADER
        out[f"table/{name}"] = exe[at:at + size]
    if out["table/classes"][:20] != bytes(16) + b"\1\0\0\1":
        raise ValueError("not the USA release of N2O.EXE")
    return out
