"""diff.py -- expected values for a module's differential tests, made by running the original code.

How to test module NAME (run.sh finds the two files by name and runs everything):
 1. gen_NAME.py writes cases. It runs only where the disc is; what it writes goes to build-test/game, never to git.
        import diff
        with diff.Cases("weapon_fire") as c:            # -> build-test/game/weapon_fire.bin
            for i in range(300):
                c.fresh(stage=i % 30, difficulty=i % 3)     # a clean game block with that tube, loaded by the original
                c.pool(0.3)                                 # random objects in slots 2-149
                c.w32(0x78, 90); c.obj(40, type=0x0C, flags=0x83B, z=5000, lane=700)   # offsets as in STATE.md
                c.run(0x8002F968, c.G + 0x252C, 0, 1, extra=[40])                       # one case: before, call, after
    `c.m` is the n2o_emu.Machine. Calls that leave the module: c.stub(0x8004C110) returns 0 and is written down in the
    case (up to 32, each with a0-a3), so events can be compared too.
 2. test_NAME.c includes "diff.h", feeds each case to the C function and compares:
        static int32_t fire(n2o_game *g, const n2o_diff_case *c) { return n2o_fire(g, 0, N2O_FIRE_LASER); }
        failures += n2o_diff_run("weapon_fire", fire, N2O_DIFF_NO_RESULT, "alive ticks");
    g holds the state before; afterwards EVERY field listed in diff.c is compared with the original's block, so a write
    too many is found as well. The last argument names fields not to compare. c->arg[] are the arguments, then `extra`.
 3. Things without a state (a table, a formula): diff.rows("name", list of equal int tuples) and n2o_diff_rows in C.
 4. n2o_diff_object(g, address) and n2o_diff_address(g, object) turn pointers around; n2o_diff_after(address, bytes)
    reads the original's memory after the call. A result that is a pointer: N2O_DIFF_OBJECT, return n2o_diff_address.
 Effects the port sends as events still take a slot in the original: test with room in the pool and ignore "object".
"""
import hashlib
import random
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT / "tools" / "re"), str(ROOT / "tools" / "trm"), str(ROOT / "n2o_core" / "src" / "game")]
import n2o_emu  # noqa: E402
import n2o_trm  # noqa: E402

OUT = ROOT / "build-test" / "game"
BIN = ROOT / "analysis" / "bin"
GAME, OBJECTS = 0x8011B160, 0x8011B160 + 0x252C
WINDOWS = ((GAME, 0x15FEC), (0x8008E800, 0x2C00))       # the block, and the values kept outside it
CHUNK = 64
OBJECT = {"type": (4, 1), "sub": (5, 1), "flags": (6, 2), "timer": (8, 2), "state": (10, 2), "model": (12, 2), "boss": (14, 1),
          "health": (15, 1), "a10": (16, 2), "a12": (18, 1), "view": (19, 1), "z": (20, 4), "lane": (24, 2), "link": (26, 2),
          "screen_x": (28, 2), "screen_y": (30, 2)}
_levels, _loaded = [], {}


def levels():
    if not _levels:
        trm = (BIN / "PSXMAP.TRM").read_bytes()
        _levels.extend(bytes(n2o_trm.decompress(trm, at)) for _, at, _ in n2o_trm.levels(trm))
    return _levels


def rows(name, table):
    OUT.mkdir(parents=True, exist_ok=True)
    table = [tuple(r) for r in table]
    with open(OUT / f"{name}.rows", "wb") as f:
        f.write(struct.pack("<2I", len(table), len(table[0])))
        for r in table:
            f.write(struct.pack(f"<{len(r)}i", *(n2o_emu.s32(v) for v in r)))


class Cases:
    G = GAME

    def __init__(self, name):
        self.name, self.count = name, 0
        self.rng = random.Random(name)
        self.m = n2o_emu.Machine("n2o")
        self.clean = bytes(self.m.ram)
        self.before = [bytes(size) for _, size in WINDOWS]
        self.calls = []

    def __enter__(self):
        OUT.mkdir(parents=True, exist_ok=True)
        self.path = OUT / f"{self.name}.cases"
        self.file = open(self.path.with_suffix(".tmp"), "wb")
        return self

    def __exit__(self, kind, *_):
        self.file.close()
        if kind is None:
            self.path.with_suffix(".tmp").replace(self.path)
            print(f"{self.name}: {self.count} cases")

    # state --------------------------------------------------------------------------------
    def w8(self, at, v): self.m.wr(at if at > 0xFFFFFF else GAME + at, v, 1)
    def w16(self, at, v): self.m.wr(at if at > 0xFFFFFF else GAME + at, v, 2)
    def w32(self, at, v): self.m.wr(at if at > 0xFFFFFF else GAME + at, v, 4)
    def r32(self, at): return self.m.s32(at if at > 0xFFFFFF else GAME + at)

    def obj(self, slot, **fields):
        for name, v in fields.items():
            at, size = OBJECT[name]
            self.m.wr(OBJECTS + 32 * slot + at, v, size)

    def pool(self, share, first=2, last=149, types=range(1, 0x76)):
        """Random objects in that share of the slots; the others keep random rubbish without the active flag."""
        r, lap = self.rng, max(self.r32(0x1C8), 512)
        for i in range(first, last + 1):
            self.m.poke(OBJECTS + 32 * i + 4, r.randbytes(24))
            flags = r.getrandbits(16)
            self.obj(i, type=r.choice(types), z=r.randrange(lap), lane=r.randrange(4096),
                     flags=flags | 0x10 if r.random() < share else flags & ~0x10)

    def stub(self, *addresses, value=0):
        def note(m, address):
            self.calls.append((address, *m.r[4:8]))
            return value(m) if callable(value) else value
        for a in addresses:
            self.m.stub[a] = lambda m, a=a: note(m, a)

    def load(self, stage, bonus=0, difficulty=0, water=0):
        """The original's level_load and tube_anim_reset on the block as it is now."""
        m = self.m
        number = stage % 15 + (15 if bonus else 0)
        quiet = {0x80072EE8: lambda m: 0, 0x800554C4: lambda m: 0,
                 0x8008DAEC: lambda m: m.poke(m.r[5], levels()[number])}
        saved, m.stub = m.stub, quiet
        self.w32(0x2F4, difficulty); self.w16(0x368, bonus); self.w8(0x312, water)
        self.w32(0x74, stage); self.w32(0x3C4, -1)
        self.w32(0x8008E880, 0x80010000)
        m.call(0x800234E8, GAME, stage, GAME + 0x15FEC, 1)
        m.call(0x80033608, GAME)
        m.stub = saved

    def fresh(self, stage=None, bonus=0, difficulty=0):
        self.m.ram[:], self.m.stub = self.clean, {}
        if stage is None:
            return
        key = stage, bonus, difficulty
        if key not in _loaded:
            self.load(*key)
            _loaded[key] = [bytes(self.m.ram[a - 0x80000000:a - 0x80000000 + n]) for a, n in WINDOWS]
        for (a, _), data in zip(WINDOWS, _loaded[key]):
            self.m.poke(a, data)

    # cases --------------------------------------------------------------------------------
    def _windows(self):
        return [bytes(self.m.ram[a - 0x80000000:a - 0x80000000 + n]) for a, n in WINDOWS]

    def _changes(self, old, new):
        out, n = [], 0
        for (base, size), a, b in zip(WINDOWS, old, new):
            if a != b:
                for at in range(0, size, CHUNK):
                    if a[at:at + CHUNK] != b[at:at + CHUNK]:
                        out.append(struct.pack("<I", base + at) + b[at:at + CHUNK].ljust(CHUNK, b"\0"))
                        n += 1
        return struct.pack("<I", n) + b"".join(out)

    def run(self, what, *args, extra=()):
        """`what`: an address, called with args; or a function of the machine that makes several calls."""
        before = self._windows()
        self.calls = []
        result = what(self.m) if callable(what) else self.m.call(what, *args)
        after = self._windows()
        numbers = [n2o_emu.s32(v) for v in (*args, *extra)]
        calls = self.calls[:32]
        self.file.write(struct.pack("<4I", 0x4E324F43, len(numbers), (result or 0) & 0xFFFFFFFF, len(calls)))
        self.file.write(struct.pack(f"<{len(numbers)}i", *numbers))
        for call in calls:
            self.file.write(struct.pack("<5I", *call))
        self.file.write(self._changes(self.before, before) + self._changes(before, after))
        self.before = before
        self.count += 1
        return result


def stamp(*names):
    """Changes when a generator, this file, the emulator or the disc's program does."""
    h = hashlib.sha1()
    for p in [Path(__file__), ROOT / "tools/re/n2o_emu.py", BIN / "N2O.EXE", BIN / "PSXMAP.TRM", *names]:
        h.update(Path(p).read_bytes())
    return h.hexdigest()


def write_pack():
    """disc.pak: the levels and the game's tables as the converter packs them, for n2o_diff_data."""
    import tables
    blobs = {f"level/{i:02d}": b for i, b in enumerate(levels())} | tables.entries((BIN / "N2O.EXE").read_bytes())
    OUT.mkdir(parents=True, exist_ok=True)
    head, body, start = b"", b"", 16 + 32 * len(blobs)
    start += -start % 128
    for name in sorted(blobs):
        body += b"\0" * (-len(body) % 128)
        head += struct.pack("<24s2I", name.encode(), start + len(body), len(blobs[name]))
        body += blobs[name]
    data = (struct.pack("<4I", 0x504F324E, 1, len(blobs), start + len(body)) + head).ljust(start, b"\0") + body
    (OUT / "disc.tmp").write_bytes(data)
    (OUT / "disc.tmp").replace(OUT / "disc.pak")


if __name__ == "__main__":
    write_pack()
