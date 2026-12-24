#!/usr/bin/env python3
"""n2o_structs.py v1.00 -- reads tools/re/structs.txt.

    n2o_structs.py            prints the C header n2o_ghidra.py gives to the decompiler
    n2o_structs.py --state    rewrites the tables of docs/port/STATE.md between its markers
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
BASE = {"u8": 1, "s8": 1, "u16": 2, "s16": 2, "u32": 4, "s32": 4}


def load():
    structs, name = {}, None
    for line in (HERE / "structs.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        if line.startswith("struct "):
            left, _, intro = line.partition("|")
            _, name, size = left.split()
            structs[name] = (int(size, 16), [], intro.strip())
            continue
        left, *notes = [p.strip() for p in line.split("|")]
        off, ctype, field = left.split()
        structs[name][1].append((int(off, 16), ctype, field, (notes + [""] * 4)[:4]))
    return structs


def size_of(structs, ctype):
    m = re.fullmatch(r"(\w+?)(\*?)(?:\[([0-9A-Fa-f]+)\])?", ctype)
    one = 4 if m[2] else BASE[m[1]] if m[1] in BASE else structs[m[1]][0]
    return one, int(m[3], 16) if m[3] and m[1] in BASE else int(m[3]) if m[3] else 1, m[1] + m[2], bool(m[3])


def header(structs):
    out = ["typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16;",
           "typedef short s16; typedef unsigned int u32; typedef int s32;"]
    for name, (size, fields, _) in structs.items():
        out.append(f"typedef struct {name} {{")
        at = 0
        for off, ctype, field, _ in sorted(fields):
            if off < at:
                raise SystemExit(f"{name}+{off:X} {field}: overlaps the field before it")
            if off > at:
                out.append(f"  u8 x{at:X}[{off - at}];")
            one, count, base, array = size_of(structs, ctype)
            base = f"struct {base}" if base.rstrip("*") not in BASE else base
            out.append(f"  {base} {field}{f'[{count}]' if array else ''};")
            at = off + one * count
        if at < size:
            out.append(f"  u8 x{at:X}[{size - at}];")
        elif at > size:
            raise SystemExit(f"{name}: fields reach {at:X}, past its size")
        out.append(f"}} {name};")
    return "\n".join(out) + "\n"


def tables(structs):
    out = []
    for name, (size, fields, intro) in structs.items():
        out += [f"## {name}: {size:#x} bytes", "", intro, "",
                "| Offset | Type | Name | Format | Meaning | Status | Evidence |", "|---|---|---|---|---|---|---|"]
        for off, ctype, field, (fmt, status, meaning, evidence) in sorted(fields):
            m = re.fullmatch(r"(\w+)\[([0-9A-F]+)\]", ctype)
            shown = f"{m[1]}[{int(m[2], 16) if m[1] in BASE else m[2]}]" if m else ctype.replace("*", " pointer")
            out.append(f"| +0x{off:X} | {shown} | `{field}` | {fmt} | {meaning} | {status} | {evidence} |")
        out.append("")
    return "\n".join(out)


if __name__ == "__main__":
    if sys.argv[1:] == ["--state"]:
        doc = HERE.parents[1] / "docs" / "port" / "STATE.md"
        head, _, rest = doc.read_text().partition("<!-- tables -->\n")
        tail = rest.partition("<!-- /tables -->")[2]
        doc.write_text(head + "<!-- tables -->\n" + tables(load()) + "<!-- /tables -->" + tail)
    else:
        print(header(load()))
