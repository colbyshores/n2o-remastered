#!/usr/bin/env python3
"""n2o_re.py v1.00 -- look inside N2O's own programs, from the owner's own disc.

    n2o_re.py extract                    disc/n2o.cue -> analysis/bin/{N2O.EXE,NEW.EXE,BOOT.EXE,...}
    n2o_re.py dis SECTION ADDRESS...     disassembly with names, data addresses, callers, callees
    n2o_re.py info SECTION ADDRESS...    only the header: name, size, callers, callees
    n2o_re.py data SECTION ADDRESS N [b|h|w]   N values of data (signed)
    n2o_re.py refs SECTION ADDRESS       every instruction that reaches ADDRESS (lui pair or $gp)
    n2o_re.py field SECTION OFFSET       every load/store/addiu with that displacement
    n2o_re.py list SECTION [MINSIZE]     csv: address, size, name, callers
    n2o_re.py map                        rewrites the tables of docs/port/GAME_MAP.md

SECTION is n2o (N2O.EXE, gameplay), new (NEW.EXE, front end) or boot. An address inside a
function selects that function. Both overlays load at 0x80021500 with code from file offset
0x800; `extract` checks known instruction words first, so a European disc is refused.
Everything written goes to analysis/, which git ignores.
"""
import csv
import signal
import re
import struct
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "trm"))
BIN = ROOT / "analysis" / "bin"
DISC = ROOT / "disc" / "n2o.cue"
SECTIONS = {
    "n2o": ("N2O.EXE", 0x80021500, "ovl_n2o", {0x80021500: 0x3C028009, 0x8003BD94: 0x34020003,
                                               0x80033E70: 0x24840100}),
    "new": ("NEW.EXE", 0x80021500, "ovl_new", {}),
    "boot": ("SLUS_006.37", 0x80010000, "boot", {}),
}
signal.signal(signal.SIGPIPE, signal.SIG_DFL)
GTE = {0x01: "RTPS", 0x06: "NCLIP", 0x0C: "OP", 0x10: "DPCS", 0x11: "INTPL", 0x12: "MVMVA", 0x13: "NCDS",
       0x14: "CDP", 0x16: "NCDT", 0x1B: "NCCS", 0x1C: "CC", 0x1E: "NCS", 0x20: "NCT", 0x28: "SQR",
       0x29: "DCPL", 0x2A: "DPCT", 0x2D: "AVSZ3", 0x2E: "AVSZ4", 0x30: "RTPT", 0x3D: "GPF", 0x3E: "GPL",
       0x3F: "NCCT"}
CTRL = ("R11R12 R13R21 R22R23 R31R32 R33 TRX TRY TRZ L11L12 L13L21 L22L23 L31L32 L33 RBK GBK BBK "
        "LR1LR2 LR3LG1 LG2LG3 LB1LB2 LB3 RFC GFC BFC OFX OFY H DQA DQB ZSF3 ZSF4 FLAG").split()
DATA = ("VXY0 VZ0 VXY1 VZ1 VXY2 VZ2 RGBC OTZ IR0 IR1 IR2 IR3 SXY0 SXY1 SXY2 SXYP SZ0 SZ1 SZ2 SZ3 RGB0 "
        "RGB1 RGB2 RES1 MAC0 MAC1 MAC2 MAC3 IRGB ORGB LZCS LZCR").split()
REG = ("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp s8 "
       "ra").split()


GP = {"n2o": 0x8008E5A4, "new": 0x800728A8}             # set by each program's entry code
# Functions that are missing from decomp/names/functions.csv.
EXTRA = {"n2o": ((0x80021534, 0x8002153C), (0x8002153C, 0x8002176C), (0x8007E8CC, 0x8007E93C)),
         "new": ((0x80026E80, 0x80026EA4), (0x8002F030, 0x8002F058), (0x8002F058, 0x8002F080)), "boot": ()}


def sx(v):
    return v - 0x10000 if v & 0x8000 else v


class Image:
    def __init__(self, section):
        name, _, self.csv_name, known = SECTIONS[section]
        self.section = section
        self.raw = (BIN / name).read_bytes()
        self.load, self.size = struct.unpack_from("<II", self.raw, 0x18)
        self.entry = struct.unpack_from("<I", self.raw, 0x10)[0]
        self.end = self.load + self.size
        for a, w in known.items():
            if self.word(a) != w:
                raise SystemExit(f"{name}: word at {a:#x} is {self.word(a):#010x}, expected {w:#010x}")
        self.funcs = {}
        with open(ROOT / "decomp" / "names" / "functions.csv") as f:
            for r in csv.DictReader(f):
                if r["section"] == self.csv_name:
                    if int(r["end"], 16) > int(r["address"], 16):
                        self.funcs[int(r["address"], 16)] = (int(r["end"], 16), r["name"], r["in_decomp"] == "yes")
        for f, end in EXTRA[section]:
            self.funcs.setdefault(f, (end, f"func_{f:08X}", False))
        extra = ROOT / "tools" / "re" / "names.csv"       # our own proposals: section,address,name
        self.proposed, self.kind, self.note = {}, {}, {}
        if extra.exists():
            for r in csv.DictReader(l for l in extra.open() if not l.startswith("#")):
                if r["section"] == section:
                    a = int(r["address"], 16)
                    self.proposed[a], self.kind[a], self.note[a] = r["name"], r["kind"], r["note"]
        self.callers, self.callees = defaultdict(list), defaultdict(list)
        for f, (end, _, _) in self.funcs.items():
            for a in range(f, end, 4):
                w = self.word(a)
                if w >> 26 in (2, 3):
                    t = 0x80000000 | (w & 0x3FFFFFF) << 2
                    if w >> 26 == 3 or t in self.funcs and t != f:
                        self.callers[t].append(a)
                        self.callees[f].append(t)
        self.pointers = defaultdict(list)                 # function addresses stored in data
        for a in range(self.load, self.end, 4):
            if self.word(a) in self.funcs:
                self.pointers[self.word(a)].append(a)

        self._taken = None

    def taken(self, f):
        """Instructions that load the address of a function (handlers passed as pointers)."""
        if self._taken is None:
            self._taken = defaultdict(list)
            for g, (end, _, _) in self.funcs.items():
                for a, w, _, target in annotate(self, g, end):
                    if target in self.funcs and w >> 26 in (8, 9, 13):
                        self._taken[target].append(a)
        return self._taken[f]

    def off(self, a):
        return a - self.load + 0x800

    def word(self, a):
        return struct.unpack_from("<I", self.raw, self.off(a))[0]

    def func_of(self, a):
        best = max((f for f in self.funcs if f <= a), default=None)
        return best if best is not None and a < self.funcs[best][0] else None

    def name(self, a):
        n = self.proposed.get(a) or (self.funcs[a][1] if a in self.funcs else None)
        return n if n and n.startswith("func_") else f"{n}@{a:08X}" if n else f"{a:08X}"


def annotate(img, f, end):
    """(address, word, note, data address) for one function, following lui/ori/addiu constants per register."""
    regs, out = {28: GP[img.section]} if img.section in GP else {}, []
    for a in range(f, end, 4):
        w = img.word(a)
        op, rs, rt, rd, imm = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 0xFFFF
        note, target = "", None
        if op in (2, 3):
            t = 0x80000000 | (w & 0x3FFFFFF) << 2
            note = img.name(t) if op == 3 or t in img.funcs else ""
        elif op == 0x0F:
            regs[rt] = imm << 16
        elif op in (0x09, 0x08, 0x0D):
            if rs == 0:
                regs.pop(rt, None)
            elif rs in regs:
                target = (regs[rs] + sx(imm)) & 0xFFFFFFFF if op != 0x0D else regs[rs] | imm
                regs[rt] = target
            else:
                regs.pop(rt, None)
        elif 0x20 <= op <= 0x2B or op in (0x32, 0x3A):
            if rs in regs:
                target = (regs[rs] + sx(imm)) & 0xFFFFFFFF
            if op < 0x28:
                regs.pop(rt, None)
        elif op == 0:
            fn = w & 63
            if fn == 0x21 and (rs in regs) != (rt in regs):         # base + index
                regs[rd] = regs[rs] if rs in regs else regs[rt]
            elif fn not in (0x08, 0x18, 0x19, 0x1A, 0x1B):
                regs.pop(rd, None)
        elif op < 0x20 and op not in (1, 4, 5, 6, 7):
            regs.pop(rt, None)
        if op == 0x12:
            if rs == 0:
                note = f"{REG[rt]} = GTE.{DATA[rd]}"
            elif rs == 2:
                note = f"{REG[rt]} = GTE.ctrl.{CTRL[rd]}"
            elif rs == 4:
                note = f"GTE.{DATA[rd]} = {REG[rt]}"
            elif rs == 6:
                note = f"GTE.ctrl.{CTRL[rd]} = {REG[rt]}"
            elif rs & 16:
                note = f"GTE {GTE.get(w & 63, hex(w & 63))} sf={w >> 19 & 1} mx={w >> 17 & 3} v={w >> 15 & 3} cv={w >> 13 & 3} lm={w >> 10 & 1}"
        elif op in (0x32, 0x3A):
            note = f"GTE.{DATA[rt]}" + (f"  {target:08X}" if target else "")
        elif target is not None:
            note = img.name(target) if target in img.funcs else f"{target:08X}"
            if img.load <= target < img.end and op in (0x23, 0x21, 0x25, 0x20, 0x24):
                n = {0x23: 4, 0x21: 2, 0x25: 2, 0x20: 1, 0x24: 1}[op]
                note += " ={:#x}".format(int.from_bytes(img.raw[img.off(target):img.off(target) + n], "little"))
        out.append((a, w, note, target))
    return out


def objdump(img, f, end):
    r = subprocess.run(["mips-linux-gnu-objdump", "-D", "-z", "-b", "binary", "-m", "mips:3000", "-EL",
                        f"--adjust-vma={img.load - 0x800:#x}", f"--start-address={f:#x}",
                        f"--stop-address={end:#x}", str(BIN / SECTIONS[img.section][0])],
                       capture_output=True, text=True, check=True)
    text = {}
    for line in r.stdout.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\t[0-9a-f]+ \t(.*)", line)
        if m:
            text[int(m.group(1), 16)] = m.group(2).replace("\t", " ")
    return text


def header(img, f):
    end, name, done = img.funcs[f]
    seen = []
    for a in img.callers[f]:
        g = img.func_of(a)
        if g is not None:
            seen.append(f"{img.name(g)}+{a - g:X}")
    print(f"; {img.name(f)}  {f:08X}-{end:08X}  {end - f} bytes  matched C: {'yes' if done else 'no'}")
    print("; callers: " + (", ".join(seen) or "none") +
          "".join(f"; address taken in {img.name(img.func_of(t))}+{t - img.func_of(t):X}" for t in img.taken(f)) +
          ("; pointer at " + ", ".join(f"{p:08X}" for p in img.pointers[f]) if img.pointers[f] else ""))
    print("; callees: " + (", ".join(img.name(c) for c in dict.fromkeys(img.callees[f])) or "none"))


def disassemble(img, f):
    header(img, f)
    end = img.funcs[f][0]
    text = objdump(img, f, end)
    labels = {int(m.group(1), 16) for t in text.values() for m in [re.search(r"0x([0-9a-f]{8})$", t)] if m}
    for a, _, note, _ in annotate(img, f, end):
        t = text.get(a, "?")
        print(f"{'>' if a in labels else ' '}{a:08X}  {t:<34}{'; ' + note if note else ''}")


def extract():
    import n2o_tubes
    BIN.mkdir(parents=True, exist_ok=True)
    for name in ("N2O.EXE", "NEW.EXE", "SLUS_006.37", "PSXMAP.TRM", "SHIP.TMD", "SHIP.TIM"):
        (BIN / name).write_bytes(n2o_tubes.read_disc_file(DISC, name))
    for s in SECTIONS:
        img = Image(s)
        print(f"{SECTIONS[s][0]}: load {img.load:#x} end {img.end:#x} entry {img.entry:#x}, "
              f"{len(img.funcs)} functions")


def refs(img, want):
    for f, (end, _, _) in sorted(img.funcs.items()):
        for a, _, note, _ in annotate(img, f, end):
            if re.search(rf"\b{want:08X}\b", note):
                print(f"{a:08X} in {img.name(f)}  {objdump(img, a, a + 4).get(a)}")
    for a in range(img.load, img.end, 4):
        if img.word(a) == want:
            print(f"{a:08X} holds the address (data)")


def field(img, want):
    for f, (end, _, _) in sorted(img.funcs.items()):
        for a in range(f, end, 4):
            w = img.word(a)
            if (0x20 <= w >> 26 <= 0x2B or w >> 26 == 9) and sx(w & 0xFFFF) == want and w >> 21 & 31 not in (0, 29):
                print(f"{a:08X} {img.name(f):<40} {objdump(img, a, a + 4).get(a)}")


def game_map():
    """Every function of 200 bytes or more, plus the smaller ones we have named."""
    kinds = {"G": "gameplay", "D": "drawing", "F": "front end", "S": "sound", "O": "loading", "V": "save",
             "L": "Sony library"}
    out = []
    for section, title, library in (("n2o", "N2O.EXE", 0x80071C2C), ("new", "NEW.EXE", 0x80023550)):
        img = Image(section)
        out += [f"## {title}", "", "| Address | Bytes | Kind | Name | What it does | Called by | C |", "|---|---|---|---|---|---|---|"]
        for f, (end, name, done) in sorted(img.funcs.items()):
            if end - f < 200 and f not in img.proposed:
                continue
            kind = img.kind.get(f) or ("O" if f == 0x8008DAEC and section == "n2o" else "L" if f >= library else "D")
            who = list(dict.fromkeys(img.func_of(c) for c in img.callers[f] + img.taken(f)))
            called = ", ".join(img.proposed.get(g) or f"{g:08X}" for g in who[:4] if g is not None)
            called += f" and {len(who) - 4} more" if len(who) > 4 else ""
            shown = img.proposed.get(f) or (name if not name.startswith("func_") else "")
            note = img.note.get(f, "unpacks a tube block" if f == 0x8008DAEC else "")
            out.append(f"| {f:08X} | {end - f} | {kinds[kind]} | {f'`{shown}`' if shown else ''} | {note} | "
                       f"{called or 'pointer or none'} | {'yes' if done else ''} |")
        out.append("")
    doc = ROOT / "docs" / "port" / "GAME_MAP.md"
    head, _, rest = doc.read_text().partition("<!-- tables -->\n")
    doc.write_text(head + "<!-- tables -->\n" + "\n".join(out) + "<!-- /tables -->" + rest.partition("<!-- /tables -->")[2])


def main():
    a = sys.argv[1:]
    if not a or a[0] in ("-h", "--help"):
        raise SystemExit(__doc__)
    if a[0] in ("extract", "map"):
        return extract() if a[0] == "extract" else game_map()
    img = Image(a[1])
    if a[0] in ("dis", "info"):
        for v in a[2:]:
            f = img.func_of(int(v, 16))
            if f is None:
                raise SystemExit(f"{v}: not inside a known function")
            (disassemble if a[0] == "dis" else header)(img, f)
            print()
    elif a[0] == "data":
        kind = a[4] if len(a) > 4 else "w"
        size, base = {"b": 1, "h": 2, "w": 4}[kind], int(a[2], 16)
        v = [int.from_bytes(img.raw[img.off(base) + size * i:img.off(base) + size * (i + 1)], "little", signed=True)
             for i in range(int(a[3], 0))]
        for i in range(0, len(v), 16):
            print(f"{base + i * size:08X}  " + " ".join(str(x) for x in v[i:i + 16]))
    elif a[0] == "refs":
        refs(img, int(a[2], 16))
    elif a[0] == "field":
        field(img, int(a[2], 0))
    elif a[0] == "list":
        low = int(a[2]) if len(a) > 2 else 0
        for f, (end, name, done) in sorted(img.funcs.items()):
            if end - f >= low:
                who = dict.fromkeys(img.name(g) for c in img.callers[f] + img.taken(f) if (g := img.func_of(c)) is not None)
                print(f"{f:08X},{end - f},{img.name(f)},{'C' if done else '-'},{' '.join(who)}"
                      + (" ptr" if img.pointers[f] else ""))
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
