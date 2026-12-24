"""Expected values for test_ship.c. N2O_DIFF_SCALE=20 python3 n2o_core/tests/game/gen_ship.py makes a larger sample,
which run.sh then uses until something it depends on changes."""
import os
import sys

import diff

G, OBJ = diff.GAME, diff.OBJECTS
SCALE = int(os.environ.get("N2O_DIFF_SCALE", "1"))
SOUNDS = (0x8004C110, 0x8004C504, 0x8004C1B8)
LIMITS, TURNS = (4000, 5000, 3500, 2500, 5000), (266666, 213333, 293333, 320000, 320000)
# The eleven button masks of a player in their order; here simply bit 0, bit 1, ...
BRAKE, ZOOM_OUT, SWAP, LEFT, RIGHT, JUMP, ZOOM_IN, SHIELD, FIREWALL, SPECIAL, LASER = (1 << i for i in range(11))
OT, PACKETS = G + 0x15FEC, G + 0x40000    # places in the drawing buffers of the block


def alloc(m):
    """object_alloc, but a muzzle flash gets no slot: it would move lightning, or a firewall of the same step, on by one."""
    if m.r[31] in (0x8002FED0, 0x8002FC8C):
        return 0
    for i in range(m.r[5]):
        if not m.u16(m.r[4] + 32 * i + 6) & 0x10:
            return m.r[4] + 32 * i
    return 0


def start(c, stage=None, bonus=0):
    r = c.rng
    c.fresh(c.count // 9 * 7 % 30 if stage is None else stage, bonus)      # a few in a row on each tube: small files
    c.w32(0x8008E874, G)
    c.w32(0x8008E87C, G)
    c.w16(0x194, r.getrandbits(16))
    c.w32(0x78, r.choice((0, 35, 70, 71, 128, r.randrange(200))))
    c.w32(0x7C, r.choice((70, 128)))
    c.w32(0x3DC, r.randrange(150))
    c.w32(0x3E0, r.randrange(150))
    c.w16(0x22A, 1)
    c.w16(0x192, 990000 // c.r32(0x18C))        # as widths_update, which the loader does not call
    c.w16(0x1AC, 740000 // c.r32(0x18C))


def ship(c, who, z=None):
    """A player in any state play can reach, and some beyond."""
    r, lap, at = c.rng, c.r32(0x1C8), 0x80 + 128 * who
    kind = r.randrange(5)
    limit, few = LIMITS[kind], lambda *v: r.choice(v)
    words = {0x04: few(0, 0, 1, 40, limit - 1, limit, limit + 50, r.randrange(limit)), 0x08: few(0, 4, -10, -60, r.randint(-260, 130)),
             0x0C: few(0, 0, 1), 0x10: few(0, 0, 1, 3, 400, 1750, r.randrange(2500)), 0x18: few(0, 16, -16, -15, 15, r.randint(-16, 16)),
             0x28: few(lap - 1, lap - 70, 0, r.randrange(lap), r.randrange(lap)), 0x2C: few(0, 0, 0, 1, 1000, 1024, 1990, 2048, r.randrange(2049)),
             0x38: limit, 0x3C: TURNS[kind] // max(c.r32(0x18C), 1), 0x70: few(0, 0, 24, 100, -100, 4096, 2048, 2049, r.randrange(4096))}
    for k, v in words.items():
        c.w32(at + k, v)
    for i in range(4):
        c.w8(at + 0x14 + i, few(0, 0, 1, r.randrange(110)))
    c.w16(at + 0x1C, few(0, 0, 1, 5, 6, 750, 4500, r.randrange(4501)))
    c.w8(at + 0x1E, kind)
    c.w8(at + 0x1F, r.getrandbits(8))
    c.w16(at + 0x20, r.randint(-20, 20))
    c.w8(at + 0x31, few(0, 1, 3))
    c.w8(at + 0x32, few(0, 1, 3))
    c.w8(at + 0x33, few(0, 1, 2, 50))
    c.w8(at + 0x34, r.randrange(9))
    c.w8(at + 0x35, few(0, 0, 7))
    c.w8(at + 0x36, r.randrange(9))
    for i in range(11):
        c.w32(at + 0x40 + 4 * i, 1 << i)
    c.w8(at + 0x75, few(0, 0, 1))
    c.w16(at + 0x76, few(256, 512, 768, 1280, 1808))
    lane = r.randrange(4096)
    c.w16(at + 0x7C, lane)
    c.w16(0x8008EEC0 + 2 * who, few(0, 17, 18, 19, r.randrange(20)))
    c.obj(who, type=who + 1, flags=0x10 | few(0, 0, 0x400) | few(0, 0, 0, 0x4000), timer=few(0, 0, 0, 0, 0, 1, 2, 25),
          z=r.randrange(lap) if z is None else z, lane=lane)


def buttons(c, who):
    r = c.rng
    now, old, stick = 0, 0, 127
    for bit in range(11):
        now |= (r.random() < 0.3) << bit
        old |= (r.random() < 0.3) << bit
    if r.random() < 0.4:
        stick = r.choice((0, 255, 126, 128, 191, 192, 62, 63, r.randrange(256)))
    shift = 16 * who
    c.w32(0x10, now << shift | r.getrandbits(16) << (16 - shift))
    c.w32(0x14, old << shift | r.getrandbits(16) << (16 - shift))
    c.w8((0x1C if who else 0x18), stick)


def stepping():
    with diff.Cases("ship_step") as c:
        for i in range(1500 * SCALE):
            r = c.rng
            who, bonus = i % 2, 1 + i % 2 if i % 7 == 0 else 0
            start(c, r.choice((10, 25)) if i % 5 == 1 else None, bonus)
            c.stub(*SOUNDS)
            c.stub(0x8002D4F0, value=alloc)
            ship(c, 0)
            ship(c, 1)
            at = 0x80 + 128 * who
            c.w32(0x308, r.choice((0, 1, 2)) if not bonus else r.randrange(3))
            c.w32(0x290, r.random() < 0.3 and not bonus)
            c.w32(0x28C, r.random() < 0.1)
            c.w16(0x228, r.choice((0, 0, 1, 2)))
            c.w32(0x3F0 + 4 * who, r.choice((256, 512, 528, 768, 1024, 1040, 1280, 1792, 1793, 1808, 16 * r.randrange(16, 114))))
            c.w8(0x314, r.random() < 0.1)
            c.w8(0x315, r.random() < 0.1)
            c.w32(0x0C, r.random() < 0.05)
            if i % 3 == 0:                      # two ships side by side
                c.w16(0x22A, 2)
                c.w16(at + 0x7C, r.randrange(4096))
                lane = c.m.u16(G + at + 0x7C)
                c.obj(who, lane=lane)
                c.obj(1 - who, lane=(lane + r.randint(-260, 260)) % 4096)
                c.w32(0x80 + 128 * (1 - who) + 0x2C, r.choice((0, 0, 0, 500)))
            if bonus or c.m.s16(G + 0x278) == 1:
                if c.m.u8(G + at + 0x34) == 4:  # the original's spark moves the random stream on before a homing shot is fired
                    c.w8(at + 0x34, 3)
                edge = r.choice((c.r32(0x36C), c.r32(0x370)) if bonus else (0x7F9, 0x8CD, 0x850, 0x3E9))
                c.w16(at + 0x7C, edge + r.randint(-70, 70) & 0xFFFF)
                c.w16(0x8008EED4, r.randrange(5))
            for n in range(2, 136):
                c.obj(n, flags=0x10 if r.random() < 0.3 else 0)
            buttons(c, who)
            c.run(0x80030108, OBJ + 32 * who, G, 0, who)
    # A flight: 300 steps in a row of each player, buttons held for a while each, so that the states are real ones.
    with diff.Cases("ship_flight") as c:
        for flight in range(4 * SCALE):
            r, who = c.rng, flight % 2
            start(c, flight * 7 % 30)
            for i in range(2):
                ship(c, i)
                for k in (0x04, 0x08, 0x0C, 0x10, 0x2C):
                    c.w32(0x80 + 128 * i + k, 0)
                c.obj(i, timer=25 if flight == 3 else 0, flags=0x2410)
            c.w32(0x308, 0)
            c.w32(0x3F0 + 4 * who, 1280)
            old = now = 0
            for t in range(300):
                c.stub(*SOUNDS)
                c.stub(0x8002D4F0, value=alloc)
                for bit in range(11):
                    if r.random() < 0.06:
                        now ^= 1 << bit
                c.w32(0x10, now << 16 * who)
                c.w32(0x14, old)
                c.run(0x80030108, OBJ + 32 * who, G, 0, who)
                old = c.r32(0x10) & 0xFFFFFFFF
                for n in range(2, 150):
                    c.obj(n, flags=0)


def contact():
    types = [*range(3, 0x35), 0x37, 0x60, 0x66, 5, 7, 8, 8, 0x18, 0x18, 0x32, 0x32, 0x32]
    with diff.Cases("ship_touch") as c:
        for i in range(2500 * SCALE):
            r = c.rng
            start(c)
            lap, z, lane = c.r32(0x1C8), r.choice((0, 1, r.randrange(c.r32(0x1C8)))), r.randrange(4096)
            for who in (0, 1):
                ship(c, who)
                c.obj(who, z=(z + who * r.randint(-300, 300)) % lap, lane=(lane + who * r.randint(-300, 300)) % 65536,
                      flags=r.choice((0x10, 0x10, 0x10, 0x2010, 0)))
            width, kind = c.m.u16(G + 0x1AC), r.choice(types)
            state = r.randrange(40) if kind == 0x18 else r.getrandbits(16)
            ahead = r.choice((71, 72, 327, 328, 200, r.randint(-400, 900), r.randint(-400, 900)))
            across = r.choice((0, width, -width, 2 * width, -2 * width, 2 * width - 1, r.randint(-500, 500), r.randrange(4096)))
            c.obj(40, type=kind, z=(z + ahead) % lap, lane=(lane + across) % 65536, sub=r.getrandbits(8), state=state, flags=0x830)
            c.w16(0x8008F4CE, r.getrandbits(16))
            c.w32(0x2CC, r.getrandbits(32))
            c.run(0x80039BC0, G, OBJ + 1280, 2 * width)
    with diff.Cases("ship_grazed") as c:
        for i in range(120 * SCALE):
            r = c.rng
            start(c)
            c.stub(*SOUNDS)
            ship(c, i % 2)
            c.obj(40, lane=r.randrange(65536))
            c.w16(0x8008F4CE, r.randint(-400, 400))
            c.run(0x800397EC, G, OBJ + 1280, i % 2)


def crashing():
    """The part of 8003C8B8 that is module 5's is stubbed or left out of the comparison."""
    with diff.Cases("ship_crash") as c:
        for i in range(300 * SCALE):
            r = c.rng
            start(c)
            c.stub(*SOUNDS, 0x8003C800, 0x8003C390, 0x80063D58, 0x8003C5B8)
            who, split = i % 2, r.random() < 0.4
            ship(c, 0)
            ship(c, 1)
            c.w32(0x290, split)
            c.w16(0x228, r.choice((0, 1, 2)) if who == 0 else 1)
            c.w16(0x368, r.choice((0, 0, 0, 0, 1)))
            c.w32(0x3E8, 1280)
            c.w32(0x3EC, 1280)
            for p in (0, 1):
                c.w8(0x1F4 + 24 * p, r.choice((1, 2, 3)))
            c.pool(0.2)
            c.run(0x8003C8B8, G, who, r.choice((5, 0x20, 0x21, 0x0C)))


def picture(m, view):
    """view_draw_1p: camera, list of rings, tube, objects, with what only draws left out."""
    m.c[26] = m.u32(G + 0x3A4)
    m.call(0x80040D44, G, OT, PACKETS, 0, view)


def quiet(c):
    """Everything view_draw_1p calls that only draws; it returns the free packet, which is its first or second argument."""
    c.m.stub.update({a: lambda m: 0 for a in (0x800407E8, 0x8003573C, 0x80035978, 0x80059F20, 0x80075C5C, 0x8005AD2C)})
    for a, reg in ((0x8003E9B8, 5), (0x8003E4FC, 5), (0x80045214, 6), (0x8005AD68, 5), (0x8004EB48, 5), (0x80040CA0, 5), (0x800624FC, 4)):
        c.m.stub[a] = lambda m, reg=reg: m.r[reg]


def filming():
    with diff.Cases("camera_step") as c:
        for i in range(300 * SCALE):
            r = c.rng
            bonus = r.choice((1, 2)) if i % 6 == 0 else 0
            start(c, None, bonus)
            quiet(c)
            split = i % 6 in (1, 2)
            lap = c.r32(0x1C8)
            z = r.choice((r.randrange(lap), r.randrange(1500), r.randrange(lap)))
            for who in (0, 1):
                ship(c, who, (z + who * r.choice((0, r.randint(-1200, 1200)))) % lap)
                c.w32(0x3E8 + 4 * who, r.choice((256, 512, 1280, 1808, r.randrange(256, 3600))))
                c.w32(0x3F0 + 4 * who, r.choice((256, 512, 1280, 1808, r.randrange(256, 3600))))
                c.obj(who, screen_x=r.randint(-40, 400), screen_y=r.randint(-60, 300))
                if r.random() < 0.15:
                    c.obj(who, flags=0)
            mode = 1 if split else i % 6 % 3
            if mode == 0 or bonus:
                c.obj(1 - (bonus == 2), flags=0)
            c.w16(0x228, mode)
            c.w8(0x35E, r.random() < 0.1)
            c.w32(0x290, split)
            c.w32(0x308, 2 if split else mode == 1)
            c.w16(0x252, r.choice((130, 180, 120)))
            c.w32(0x3A4, r.choice((320, 320, 381, 256)))
            c.w32(0x3A0, r.choice((320, 384, 256)))
            c.w32(0x28C, r.random() < 0.1)
            for at in (0x190, 0x294):
                c.w16(at, r.choice((0, 2048, r.randrange(4096), r.randint(-9000, 9000))) & 0xFFFF)
            for at in (0x24C, 0x24E, 0x2AA):
                c.w16(at, r.randint(-500, 500) & 0xFFFF)
            c.w16(0x280, r.choice((0, 0, 100, 31, 1, r.randrange(101))))
            c.w16(0x282, r.getrandbits(16))
            c.w32(0x284, r.choice((0, 0, 5, 1)))
            c.w32(0x32C, r.choice((0, 5)))
            c.w32(0x800911A4, r.randrange(1 << 20) if c.m.s16(G + 0x278) == 5 else 0)
            c.w16(0x8008F688, c.m.u16(OBJ + 30))        # what each half of a split screen saw last
            c.w16(0x8008F68A, c.m.u16(OBJ + 32 + 30))

            def film(m):
                for view in ((1, 2) if split else (0,)):
                    picture(m, view)
                if split:                       # the other half's picture of a ship does not count
                    for who in (0, 1):
                        m.wr(OBJ + 32 * who + 30, m.u16(0x8008F688 + 2 * who), 2)
            c.run(film)


def light():
    """80031FA8: the light of a crash in each of its steps."""
    c = diff.Cases("scratch")
    c.fresh(0)
    c.stub(0x8002D4F0)
    c.obj(30, type=0x45, flags=0x10, timer=0, state=70, sub=0, z=1000)
    table = []
    for _ in range(100):
        c.m.call(0x80031FA8, OBJ + 960, G, 0)
        table.append((c.r32(0x284),))
    diff.rows("blast_light", table)


def beginning():
    """80060484 and 800608D4: what they leave of the fields of ships and cameras."""
    with diff.Cases("ships_place") as c:
        for _ in range(20):
            start(c)
            c.run(0x800608D4, G)
    with diff.Cases("ship_level_init") as c:
        for i in range(90 * SCALE):
            r = c.rng
            bonus = r.choice((0, 0, 0, 1, 2))
            start(c, i % 30, bonus)
            c.stub(0x80021980, 0x80027C84, 0x8006665C, 0x80071BFC, 0x8004D1C0, 0x800603B8)
            players = i % 3
            c.w32(0x308, players)
            c.w8(0x35F, r.randrange(3))
            for who in (0, 1):
                ship(c, who)
                c.obj(who, flags=r.choice((0x10, 0x410, 0x2410, 0x6010)))
                c.w8(0x1F4 + 24 * who, 3)
            c.run(0x80060484, G)


for part in (stepping, contact, crashing, filming, light, beginning):
    if len(sys.argv) < 2 or part.__name__ in sys.argv[1:]:     # names of parts: only those
        part()
