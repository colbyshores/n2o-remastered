"""Expected values for test_base.c: loader, reset, moving tubes, lanes, path, pool, random streams, whole-number maths."""
import random

import diff

R = random.Random(1998)
G = diff.GAME


def maths():
    c = diff.Cases("scratch")
    m = c.m
    diff.rows("sine", ([m.s16(0x80085D9C + 4 * i), m.s16(0x80085D9E + 4 * i)] for i in range(4096)))
    diff.rows("atan", ([m.u16(0x800834E0 + 2 * i)] for i in range(1024)))
    diff.rows("root", ([m.s16(0x80085C1C + 2 * i)] for i in range(192)))
    table = []
    for i in range(1500):
        big = R.choice((3, 1100, 40000))
        x, y = R.randint(-big, big), R.randint(-big, big)
        if i < 9:
            x, y = i // 3 - 1, i % 3 - 1
        v = R.randrange(1 << R.randrange(1, 31)) if i else 0
        table.append((x, y, m.call(0x8005670C, x, y), v, m.call(0x80075B9C, v), m.call(0x800566D4, x) & 0xFFFF))
    diff.rows("maths", table)
    table = []
    for i in range(200):
        r2, seed = R.getrandbits(16), R.getrandbits(16)
        m.wr(G + 0x198, r2, 2)
        m.wr(G + 0x3C0, seed, 2)
        table.append((r2, m.call(0x80021950, G) & 0xFFFF, seed, m.call(0x8002D534, G) & 0xFFFF, m.u16(G + 0x3C0)))
    diff.rows("random", table)


def unpacker():
    """8008DAEC against the unpacker the converter uses, on the two shortest blocks."""
    import n2o_trm
    trm = (diff.BIN / "PSXMAP.TRM").read_bytes()
    m = diff.Cases("scratch").m
    for number, at, size in sorted(n2o_trm.levels(trm), key=lambda e: e[2])[:2]:
        m.poke(0x80100000 - 0x60000, trm[at:at + size + 64])
        n = m.call(0x8008DAEC, 0x80100000 - 0x60000, 0x80100000, limit=50_000_000)
        want = diff.levels()[number]
        got = bytes(m.ram[0x100000:0x100000 + n])
        assert got == want[:n] and n >= len(want), f"level {number}: the unpackers disagree"
    print("unpacker: 2 levels agree")


def loading():
    with diff.Cases("level_load") as c:
        for bonus in (0, 1):
            for stage in range(30):
                for difficulty in range(3):
                    c.fresh()
                    water = R.random() < 0.3
                    c.w32(0x1D0, 777)
                    c.w32(0x298, 888)
                    c.obj(0, z=999)
                    c.obj(1, z=111)
                    c.w16(0x256, R.randrange(5))
                    c.w32(0x800911A4, R.randrange(1 << 20))
                    c.w8(0x312, water)
                    c.w8(0x9E, R.randrange(5))
                    who = bonus * R.choice((1, 2))
                    c.run(lambda m: c.load(stage, who, difficulty, water), extra=(stage, who, difficulty))


def scramble(c):
    """The fields the start of a level must or must not touch, as the last level could have left them."""
    for at, size in ((0x2BC, 4), (0x258, 28), (0x40C, 4), (0x334, 8), (0x1A8, 2), (0x19C, 2), (0x1A0, 2), (0x1A4, 2), (0x328, 4),
                     (0x39C, 4), (0x330, 4), (0x78, 8), (0x3D4, 16), (0x31C, 4), (0x184, 4), (0x33C, 4), (0x374, 8), (0x3C8, 8),
                     (0x1C0, 2), (0x80, 0x1C), (0xA0, 0x5C), (0x100, 0x1C), (0x230, 12), (0x3C0, 2), (0x194, 2), (0x2E8, 4)):
        c.m.poke(G + at, R.randbytes(size))


def resetting():
    with diff.Cases("level_reset") as c:
        for i in range(360):
            stage = i % 30
            c.fresh()
            scramble(c)
            c.w32(0x1C8, 0)
            c.pool(0.5, first=0)
            c.w32(0x74, stage)
            c.w32(0x188, R.choice((192, 256)))
            c.w32(0x18C, R.randrange(2500, 9000))
            c.w32(0x2F4, i % 3)
            c.w32(0x308, i // 3 % 3)
            c.w16(0x368, R.choice((0, 0, 0, 1, 2)))
            c.w8(0x3AD, R.random() < 0.4)
            c.w8(0x9E, R.randrange(5))
            c.w8(0x11E, R.randrange(5))
            c.run(0x80021980, G, stage)
    with diff.Cases("wave_reset") as c:
        for i in range(90):
            c.fresh()
            scramble(c)
            c.w32(0x74, i % 30)
            c.w32(0x2F4, i % 3)
            c.w32(0x308, R.randrange(3))
            c.w16(0x368, R.choice((0, 1, 2)))
            c.run(0x8006011C, G)


def moving():
    """The head of objects_step on an empty pool: `extra` is how far the tiles had turned."""
    with diff.Cases("level_animate") as c:
        c.stub(0x800333E4)
        for stage, count in ((10, 90), (25, 20), (6, 25), (21, 10), (11, 40), (26, 20), (0, 25), (9, 15), (4, 10)):
            for i in range(count):
                c.fresh(stage, 0, R.randrange(3))
                c.stub(0x800333E4)
                phase = R.randrange(1 << 19)
                if i % 3 == 0:
                    phase = (phase & ~15) - 75 & 0x7FFFF        # the steps that measure the wall again
                if i % 10 == 9:
                    phase = R.choice((0x1FFFF, 0x20000, 0x1E000, 0x3FFFF, 0, 0x1FFF)) - 75
                c.w32(0x8008EFB8, phase)
                c.w32(0x800911A4, R.randrange(1 << 20))
                c.w8(0x9E, R.randrange(5))
                c.w8(0x11E, R.randrange(5))
                c.w16(0x256, R.randrange(5))
                c.w32(0x328, 5000)
                c.run(0x80033690, G, 0)


def pool():
    with diff.Cases("object_new") as c:
        c.fresh(0)
        for i in range(120):
            c.pool(R.choice((0.0, 0.5, 0.9, 0.97, 1.0)))
            first, count = R.choice(((2, 10), (12, 10), (22, 10), (22, 58), (22, 114), (32, 48), (32, 98), (32, 104), (80, 50), (130, 6)))
            c.run(R.choice((0x8002D4F0, 0x8003BBCC)), diff.OBJECTS + 32 * first, count, extra=(first, count))
    with diff.Cases("widths") as c:
        for i in range(60):
            c.fresh()
            c.w32(0x18C, R.randrange(1500, 12000))
            c.w8(0x9E, R.randrange(5))
            c.w8(0x11E, R.randrange(5))
            c.run(0x8003BB4C, G)


def lanes():
    table, out = [], 0x801F0000
    c = diff.Cases("scratch")
    m = c.m

    def three(at):
        return [m.s16(at + 2 * i) for i in range(3)]
    for stage in range(30):
        for bonus in (0, 1):
            c.fresh()
            c.load(stage, bonus)
            shapes = sorted({m.u8(G + 0x4FEC + 8 * k + 4) & 15 for k in range(192)})
            for i in range(24):
                a, b, t = R.choice(shapes), R.choice(shapes), R.randrange(1, 513)
                lane = R.randrange(4096)
                if i < 6:           # on and beside a corner, and the seam
                    lane = R.choice((0, 4095, m.u16(G + 0x5F4 + 2 * R.randrange(16)) + R.randrange(-1, 2) & 4095))
                ring, other = G + 0x534 + 256 * a, G + 0x534 + 256 * b
                m.call(0x8003F1BC, lane, out, ring)
                single = three(out)
                m.call(0x8003F3A0, lane, out, ring, other, t)
                mixed = three(out)
                if i % 6 == 0:      # the drawing code's own copies
                    m.call(0x8005A090, lane, out, ring)
                    assert three(out) == single
                    m.call(0x8005A274, lane, out, ring, other, t)
                    assert three(out) == mixed
                table.append((stage, bonus, a, b, lane, t, *single, *mixed, m.call(0x80032FDC, lane, ring), m.call(0x8005A36C, lane, ring) & 0xFFFF))
    diff.rows("lanes", table)


def places():
    """camera_step's own use of the lanes: the wall's distance under ship 1, ring scale included."""
    table, c = [], diff.Cases("scratch")
    for i in range(200):
        stage, bonus = R.randrange(30), R.choice((0, 0, 1))
        c.fresh(stage, bonus, 1)
        c.w32(0x3E8, 1280)
        c.w32(0x3F0, 1280)
        lane = R.randrange(4096)
        c.obj(0, z=R.randrange(c.r32(0x1C8)), lane=lane, flags=0x10)
        c.m.call(0x8003F87C, G, 0, 0x801F0000, 0)
        table.append((stage, bonus, c.r32(0x1D0), lane, c.m.s16(G + 0x1B2)))
    diff.rows("places", table)


def paths():
    """25 rings of 80040AEC from many starts: 3x3 matrix and centre, seen from the ring before the first; y down."""
    table, at = [], 0x801F0000
    c = diff.Cases("scratch")
    m = c.m
    for stage in range(30):
        for bonus in (0, 1):
            c.fresh()
            difficulty = stage % 3
            c.load(stage, bonus, difficulty)
            n = m.s32(G + 0x188)
            starts = [R.randrange(1, n - 26) for _ in range(2)] + ([100, 121] if stage % 15 == 11 and not bonus else [])
            for start in starts:
                m.poke(at, b"".join(v.to_bytes(2, "little") for v in (4096, 0, 0, 0, 4096, 0, 0, 0, 4096, 0)) + bytes(12))
                for ring in range(start, start + 25):
                    x, y, z = (s8(m.u8(G + 0x4FEC + 8 * ring + i)) for i in range(3))
                    m.call(0x80040AEC, z, y, x, at)
                    table.append((stage, bonus, difficulty, start, ring, *(m.s16(at + 2 * i) for i in range(9)),
                                  *(m.s32(at + 20 + 4 * i) for i in range(3))))
    diff.rows("paths", table)


def s8(v):
    return v - 256 if v > 127 else v


for part in (maths, unpacker, pool, resetting, lanes, places, paths, moving, loading):
    part()
