#!/usr/bin/env python3
"""The release number in n2o_3ds/VERSION, `major.counter` with two digits, as in the tag v1.03.

usage: version.py --packed           the title version for makerom -ver
       version.py --header OUT       n2o_version.h
       version.py --check FILE.cia   fails unless the file has that title version

The title version and what the updater compares have to move together: the console refuses to install a version that is not
newer. makerom 0.19 cannot write the middle part of a title version (found by the sibling port ../t2k), so the counter is in the
lowest one, which has four bits: after 1.15 comes 2.00."""
import re
import struct
import sys
from pathlib import Path

FILE = Path(__file__).resolve().parents[1] / "VERSION"
UNIQUE_ID = 0xF2072                             # n2o.rsf


def version(text=None):
    found = re.fullmatch(r"(\d{1,2})\.(\d\d)", (FILE.read_text() if text is None else text).strip())
    if not found or not 1 <= int(found[1]) <= 63 or int(found[2]) > 15:
        raise ValueError(f"{FILE}: want 1.00 to 63.15 with a counter up to 15")
    return int(found[1]), int(found[2])


def packed(major, counter):
    return major << 10 | counter


def title_version(cia):
    """From the title metadata, which begins its own numbers with the title's id, 0x50 bytes before the version."""
    title = struct.pack(">II", 0x00040000, UNIQUE_ID << 8)
    header, _, _, certificates, ticket = struct.unpack_from("<IHHII", cia)
    at = sum(n + 63 & ~63 for n in (header, certificates, ticket))
    found = cia.find(title, at, at + 0x400)
    if found < 0:
        raise ValueError("no title metadata of N2O in it")
    return struct.unpack_from(">H", cia, found + 0x50)[0]


def main(args):
    major, counter = version()
    if args == ["--packed"]:
        print(packed(major, counter))
    elif len(args) == 2 and args[0] == "--header":
        text = f'/* From n2o_3ds/VERSION by tools/version.py. */\n#define N2O_VERSION "{major}.{counter:02d}"\n#define N2O_VERSION_MAJOR {major}\n#define N2O_VERSION_COUNTER {counter}\n'
        out = Path(args[1])
        if not out.exists() or out.read_text() != text:
            out.write_text(text)
    elif len(args) == 2 and args[0] == "--check":
        with open(args[1], "rb") as f:
            found = title_version(f.read(1 << 16))
        if found != packed(major, counter):
            raise ValueError(f"{args[1]} has title version {found}, n2o_3ds/VERSION says {packed(major, counter)}")
        print(f"{args[1]}: version {major}.{counter:02d}, title version {found}")
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except ValueError as error:
        sys.exit(f"version: {error}")
