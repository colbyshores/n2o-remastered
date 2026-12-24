#!/usr/bin/env python3
"""Cuts the probe's three levels out of the player's own 3ds-256/n2o.pak: levels, wall tables, tables and the textures
those walls use. The whole pack is 25 MB, too much to push to a console for each run.

    make_pack.py n2o.pak tess.pak 12 0 3
"""
import struct
import sys


def main():
    source, target, levels = sys.argv[1], sys.argv[2], [int(n) for n in sys.argv[3:]]
    data = open(source, "rb").read()
    magic, version, count, _ = struct.unpack_from("<4I", data)
    entries = {}
    for i in range(count):
        name, offset, size = struct.unpack_from("<24sII", data, 16 + 32 * i)
        entries[name.rstrip(b"\0").decode()] = data[offset:offset + size]
    keep = {name for name in entries if name.startswith("table/")}
    for level in levels:
        walls = entries[f"walls/{level:02d}"]
        keep |= {f"level/{level:02d}", f"walls/{level:02d}"}
        for tile in range(256):
            texture = struct.unpack_from("<H", walls, 20 * tile)[0]
            if f"tex/{texture:03d}" in entries:
                keep.add(f"tex/{texture:03d}")
    names = sorted(keep, key=str.encode)
    order = [n for n in names if not n.startswith("tex/")] + [n for n in names if n.startswith("tex/")]
    at, places, blob = 16 + 32 * len(names), {}, bytearray()
    start = at
    for name in order:
        pad = -(start + len(blob)) % 128
        blob += bytes(pad)
        places[name] = start + len(blob)
        blob += entries[name]
    head = struct.pack("<4I", magic, version, len(names), start + len(blob))
    table = b"".join(struct.pack("<24sII", n.encode(), places[n], len(entries[n])) for n in names)
    with open(target, "wb") as f:
        f.write(head + table + blob)
    print(f"{target}: {len(names)} entries, {(start + len(blob)) // 1024} KB")


main()
