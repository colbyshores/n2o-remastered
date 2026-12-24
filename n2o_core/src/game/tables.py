"""Tables of the player's own N2O.EXE that the game needs, as pack entries "table/NAME", bytes unchanged.

    entries(exe)        {"table/classes": b"...", ...} from the file N2O.EXE of the USA disc

A module that needs another large table adds a line here and a pointer in include/n2o/game/tables.h. Rule constants
of a few numbers are written in C instead.
"""
LOAD, HEADER = 0x80021500, 0x800
TABLES = {
    "classes": (0x8008EFC0, 30 * 16),       # insect classes, one byte each, 16 per stage
    "letters": (0x8008454C, 29 * 32),       # 64 letters of 8 x 14 dots, a byte a row; letter n at n, or n + 448 from 32 on; rows 32 apart
    "letter_of": (0x8007FB60, 256),         # for each character 1 + its letter, 0: none
    "ship_colours": (0x80083F20, 64 * 4),   # what a player can paint his ship with, 0x00BBGGRR (8006CF4C)
    "signs": (0x80083CE0, 48 * 4),          # pieces of picture 94: bits 0 x, 7 y, 14 width, 19 height, 24 drop (8005FA04)
    "digits": (0x80090324, 10 * 4),         # 0 to 9 of picture 102: as signs, and from bit 26 how far over the one before
    "sign_names": (0x800901FC, 0xBC),       # a name of signs for each tube, ended by a byte over 47; at 0x80 where each starts
}


def entries(exe):
    out = {}
    for name, (address, size) in TABLES.items():
        at = address - LOAD + HEADER
        out[f"table/{name}"] = exe[at:at + size]
    if out["table/classes"][:20] != bytes(16) + b"\1\0\0\1":
        raise ValueError("not the USA release of N2O.EXE")
    return out
