#!/usr/bin/env python3
"""Writes patch4.g.pica: one panel into 4x4 by the geometry shader (arm E). It is one long line of code without a loop,
because a loop would cost instructions and there are no registers for 25 vertices: two rows of the panel are kept at a
time, and every vertex between their ends is worked out as it is emitted.

A side of the panel is the parabola through its two corners and the middle the control mesh gives. Rows r = 0 (near) to 4,
columns c = 0 (left) to 4. Inputs as in patch2.g.pica, but how much of the colour is left comes for each row: near corners
have rows 0 (colour.w), 1 and 2 (texture coordinates' z, w), far ones rows 4 and 3."""
import sys

LANE = "xyzw"
# Registers of the two rows being worked on: left and right ends, right - left, bulge across, colour left, right - left.
ROW = [dict(L=0, R=1, RL=2, B=3, C=4, CL=5), dict(L=6, R=7, RL=8, B=9, C=10, CL=11)]
U, V, T, S = 12, 13, 14, 15        # u of columns 1-3 and v of rows 1-3 in xyz; two to work with
out = []


def op(text):
    out.append("\t" + text)


def part(n):                       # n / 4 as a broadcast uniform
    return "quarter." + LANE[n - 1] * 4


def swell(n):                      # 4 t (1 - t) at t = n / 4: 0.75, 1, 0.75
    return "quarter.wwww" if n == 2 else "quarter.zzzz"


def left_over(r):
    return ["v2.wwww", "v3.zzzz", "v3.wwww", "v11.zzzz", "v10.wwww"][r]


def make_row(r):
    q = ROW[r & 1]
    L, R, RL, B, C, CL = (f"r{q[n]}" for n in ("L", "R", "RL", "B", "C", "CL"))
    op(f"; row {r}")
    if r in (0, 4):
        a, b, side, ca, cb = ("v0", "v4", "v1", "v2", "v6") if r == 0 else ("v8", "v12", "v13", "v10", "v14")
        op(f"mov {L}, {a}")
        op(f"mov {R}, {b}")
        op(f"mov {B}, {side}")
        op(f"mul {C}, {ca}, {ca}.wwww")
        op(f"mul r{T}, {cb}, {cb}.wwww")
    else:
        for reg, near, far, side in ((L, "v0", "v8", "v9"), (R, "v4", "v12", "v5")):
            op(f"mul {reg}, {part(4 - r)}, {near}")
            op(f"mad {reg}, {far}, {part(r)}, {reg}")
            op(f"mad {reg}, {side}, {swell(r)}, {reg}")
        op(f"mul {B}, {part(4 - r)}, v1")
        op(f"mad {B}, v13, {part(r)}, {B}")
        for reg, near, far in ((C, "v2", "v10"), (f"r{T}", "v6", "v14")):
            op(f"mul {reg}, {part(4 - r)}, {near}")
            op(f"mad {reg}, {far}, {part(r)}, {reg}")
            op(f"mul {reg}, {left_over(r)}, {reg}")
    op(f"add {RL}, {R}, -{L}")
    op(f"add {CL}, r{T}, -{C}")


def vertex(r, c, slot, last):
    q = ROW[r & 1]
    op(f"setemit {slot}" + (", prim" if last else "") + f"    ; {r} {c}")
    if c in (0, 4):
        op(f"mov o_pos, r{q['L'] if c == 0 else q['R']}")
        op(f"mov o_col, r{q['C']}" if c == 0 else f"add o_col, r{q['C']}, r{q['CL']}")
    else:
        op(f"mad r{T}, r{q['RL']}, {part(c)}, r{q['L']}")
        op(f"mad o_pos, r{q['B']}, {swell(c)}, r{T}")
        op(f"mad o_col, r{q['CL']}, {part(c)}, r{q['C']}")
    op("mov o_uv.x, " + ("v3.x" if c == 0 else "v7.x" if c == 4 else f"r{U}.{LANE[c - 1]}"))
    op("mov o_uv.yzw, " + ("v3.yyyy" if r == 0 else "v11.yyyy" if r == 4 else f"r{V}.{LANE[r - 1] * 4}"))
    op("emit")


def main():
    op(f"mul r{U}, quarter.zyxx, v3.xxxx")
    op(f"mad r{U}, v7.xxxx, quarter.xyzz, r{U}")
    op(f"mul r{V}, quarter.zyxx, v3.yyyy")
    op(f"mad r{V}, v11.yyyy, quarter.xyzz, r{V}")
    # The mesh's triangles, each square split from near left to far right, walked to and fro so that each shares a side
    # with the one before; from row to row it shares at least a corner.
    rows = []
    for r in range(4):
        row = []
        for c in range(4):
            across = ((r, c), (r + 1, c), (r + 1, c + 1)), ((r, c), (r, c + 1), (r + 1, c + 1))
            row += [(r, t) for t in across]
        rows += row if r % 2 == 0 else row[::-1]
    make_row(0)
    ready, slots, emits = 0, [None] * 3, 0
    for n, (r, corners) in enumerate(rows):
        if ready < r + 1:
            ready = r + 1
            make_row(ready)
        missing = [p for p in corners if p not in slots]
        for m, p in enumerate(missing):
            later = [t for _, t in rows[n + 1:n + 3]]
            free = [i for i in range(3) if slots[i] not in corners]
            slot = min(free, key=lambda i: sum(slots[i] in t for t in later))
            slots[slot] = p
            vertex(*p, slot, m == len(missing) - 1)
            emits += 1
    op("end")
    count = sum(1 for line in out if not line.strip().startswith(";"))
    print(f"""; Written by make_patch4.py; do not edit. {count} instructions, {emits} vertices, {len(rows)} triangles.
.gsh point c0
.constf quarter(0.25, 0.5, 0.75, 1.0)
.out o_pos position
.out o_col color
.out o_uv texcoord0
.entry cut
.proc cut""")
    print("\n".join(out))
    print(".end")


sys.exit(main())
