"""Expected values for test_rules.c: module 5 against N2O.EXE.

Most cases run one original function on a made-up state. `step_NN` runs the loop, the speed rules and one view of a whole
step (8003F758, 8003F87C, 80039E50 or 8003A528) on real games in progress; `trace` is one game of tube 0 step by step.

For a longer run:  N2O_RULES_CASES=10 python3 n2o_core/tests/game/gen_rules.py [PART...]  and then run.sh rules
A longer run of `games` is not clean: about 2 steps in 1000 differ where effects take slots in the original, so that a
new object lies in another slot and is stepped or hit in another order, or finds no room.
"""
import os
import random
import sys

import diff

R = random.Random(5)
G, OBJECTS = diff.GAME, diff.OBJECTS
MORE = max(1, int(os.environ.get("N2O_RULES_CASES", "1")))
CALM = [s for s in range(30) if s % 15 not in (6, 10, 11)]
SOUNDS = (0x8004DB58, 0x8004C6AC, 0x8004C5F8, 0x8004C594, 0x8004D72C, 0x8004D2EC, 0x8004C3DC, 0x8004C504, 0x8004C110, 0x8004D9D0, 0x8004C1B8)
SHOWN = (0x8003C4D0, 0x8003C7A0, 0x8003C390, 0x8003C544, 0x800357E4)
QUIET = (0x8006D488, 0x8006665C, 0x8006D4B0, 0x8004D1C0, 0x800603B8, 0x800333E4)       # ship models, music, screen
FLAGS = {0x05: 0x812, 0x06: 0x830, 0x07: 0x812, 0x08: 0x81B, 0x09: 0x83A, 0x0A: 0x83A, 0x0B: 0x83A, 0x0C: 0x839, 0x0D: 0x832,
         0x0E: 0x830, 0x0F: 0x83B, 0x10: 0x850, 0x11: 0x830, 0x12: 0x830, 0x13: 0x83A, 0x14: 0x83B, 0x16: 0x83A, 0x17: 0x83B,
         0x18: 0x830, 0x19: 0x830, 0x1B: 0x830, 0x1C: 0x830, 0x1D: 0x830, 0x20: 0x8830, 0x21: 0x81B, 0x22: 0x830, 0x23: 0x830,
         0x24: 0x830, 0x25: 0x830, 0x26: 0x830, 0x27: 0x810, 0x28: 0x883B, 0x2A: 0x8830, 0x2B: 0x830, 0x2C: 0x830, 0x2D: 0x830,
         0x2E: 0x83B, 0x2F: 0x5B, 0x31: 0x83B, 0x32: 0x830, 0x33: 0x810, 0x34: 0x81B, 0x37: 0x5B}
THINGS = list(FLAGS)
SHOTS = {0x66: 0x810, 0x48: 0x10, 0x5A: 0x12, 0x5E: 0x10, 0x42: 0x10, 0x43: 0x10, 0x4A: 0x10, 0x51: 0x10, 0x6B: 0x10, 0x74: 0x10, 0x6D: 0x18}


def pick(*values): return R.choice(values)


def quiet(c):
    c.stub(*SOUNDS, *SHOWN)
    for a in QUIET:
        c.m.stub[a] = lambda m: 0


def tally(c, who, **f):
    at = {"score": (0, 4), "coins": (4, 4), "lives": (0x14, 1), "shown": (0x15, 1), "stars": (0x16, 1)}
    for name, v in f.items():
        c.m.wr(G + 0x1E0 + 0x18 * who + at[name][0], v, at[name][1])


def situation(c, i, stages=CALM, calm_boss=False):
    """A block as it could be in the middle of a game."""
    stage = R.choice(stages)
    difficulty, players = R.randrange(3), R.choice((0, 0, 1, 2))
    c.fresh(stage, 0, difficulty)
    quiet(c)
    lap = c.r32(0x1C8)
    c.w32(0x308, players)
    c.w32(0x290, int(players == 2))
    c.w16(0x228, (0, 1, 1)[players])
    c.w8(0x288, 0)
    c.w16(0x194, R.getrandbits(16)); c.w16(0x3C0, R.getrandbits(16))
    c.w32(0x2B0, R.randrange(1 << 18)); c.w16(0x254, R.getrandbits(16))
    speed = R.randrange(70, 129)
    c.w32(0x78, speed); c.w32(0x7C, pick(speed, R.randrange(70, 129)))
    for at in (0x3DC, 0x3E0, 0x3D4, 0x3D8):
        c.w32(at, R.randrange(70, 140))
    c.w32(0x3E4, R.randint(-4, 4) if players == 2 else 0)
    population = R.randrange(38, 90)
    kills = pick(R.randrange(population), population - 2, population - 1, population - 3, population)
    c.w16(0x1A0, population); c.w16(0x19C, kills); c.w16(0x1A8, max(population - kills, 0)); c.w16(0x1A4, R.randrange(12))
    c.w16(0x1C0, R.randrange(1, 7)); c.w32(0x3FC, pick(3, 4, 6))
    c.w32(0x2BC, pick(9, 9, R.randint(-5, 9)))
    c.w32(0x3F8, R.randrange(1000)); c.w32(0x180, R.randrange(4))
    camera = R.randrange(lap)
    c.w32(0x1D0, camera); c.w32(0x298, (camera + R.randrange(-9000, 9000)) % lap)
    c.w32(0x3E8, 1280); c.w32(0x3EC, 1280); c.w32(0x3F0, 1280); c.w32(0x3F4, 1280)
    c.w32(0x414, 0 if calm_boss else pick(0, 0, 20)); c.w32(0x418, R.randrange(20)); c.w32(0x41C, R.randrange(2))
    c.w8(0x310, R.randrange(2)); c.w8(0x311, R.randrange(2)); c.w8(0x316, int(R.random() < 0.1))
    c.w32(0x4C, pick(0, 0, -1)); c.m.poke(G + 0x20, bytes(R.randrange(2) for _ in range(44)))
    c.w32(0x3C8, R.randrange(2)); c.w32(0x3CC, R.randrange(2)); c.w32(0x39C, pick(0, 5)); c.w32(0x40C, R.randrange(0, 0x3000))
    c.w32(0x33C, R.randrange(9400)); c.w32(0x328, pick(0, 0, 1, R.randrange(6000))); c.w32(0x334, pick(180, 80, 70, 90))
    c.w16(0x256, R.randrange(5)); c.w32(0x800911A8, R.getrandbits(16)); c.w32(0x800911B0, R.getrandbits(16))
    c.w32(0x37C, 4)
    for who in range(2):
        p = 0x80 + 0x80 * who
        tally(c, who, score=pick(R.randrange(200000), 14950, 49900, 99990, 9999900), coins=pick(R.randrange(1000), 998),
              lives=pick(1, 2, 3) if who == 0 or players else 0, shown=1, stars=pick(R.randrange(14), 13, 12, 0))
        c.w16(0x230 + 2 * who, R.choice(THINGS)); c.w16(0x234 + 2 * who, pick(R.randrange(8), 36, 0)); c.w16(0x238 + 2 * who, R.getrandbits(16))
        c.w32(p + 0x28, R.randrange(lap)); c.w8(p + 0x1E, R.randrange(5)); c.w32(p + 0x38, 4000)
        c.w16(p + 0x1C, pick(0, 0, R.randrange(4500)))
        for at in (0x31, 0x32, 0x33, 0x35):
            c.w8(p + at, pick(0, 1, R.randrange(99)))
        c.w8(p + 0x34, R.randrange(9)); c.w8(p + 0x36, R.randrange(9))
        for at in (0x6D, 0x6E, 0x6F, 0x74, 0x7E):
            c.w8(p + at, R.randrange(5))
        c.w8(p + 0x6C, R.randrange(3))
        now = c.r32(0x2B0)
        c.w16(p + 0x78, now - pick(R.randrange(299), 299, 300, 420)); c.w16(p + 0x7A, now - pick(R.randrange(299), 299, 300, 420))
        k = 0x258 + 14 * who
        c.w8(k, pick(R.randrange(8), 4)); c.w8(k + 1, R.randrange(4)); c.w16(k + 2, R.randrange(4))
        for n in range(5):
            c.w16(k + 4 + 2 * n, c.m.s16(G + 0x254) - pick(R.randrange(114), 114, 115, R.randrange(4000)))
        for n in range(21):
            c.m.wr(0x8008F5A0 + 42 * who + 2 * n, R.randrange(30), 1)
            c.m.wr(0x8008F5A1 + 42 * who + 2 * n, R.randrange(9), 1)
        c.obj(who, type=1 + who, flags=0x10 if who == 0 or players else 0, z=R.randrange(lap), lane=R.randrange(4096))
    return stage, lap


def clear_pool(c):
    for i in range(2, 150):
        c.obj(i, type=0, flags=0, boss=0, timer=0, state=0)


def thing(c, slot, t, z, lane, boss=0):
    """An object with the fields a hit or a contact looks at."""
    c.obj(slot, type=t, sub=0, flags=FLAGS[t], timer=0, state=0, model=0x20, boss=boss, health=0, a10=0, a12=0, view=0, z=z, lane=lane, link=0)
    if t in (0x0D, 0x0E, 0x0C):
        c.obj(slot, timer=R.randrange(200))
    elif t == 0x0F:
        c.obj(slot, model=pick(0x32, 0x33, 0x34, 0x34, 0x34), sub=R.randrange(3))
    elif t == 0x17:
        c.obj(slot, model=pick(0x75, 0x46), timer=5 | R.randrange(5) << 8)
    elif t == 0x1D:
        c.obj(slot, model=pick(0x52, 0x74, 0x7F, 0x92), timer=pick(0, 3, 4, 14, 15, 16, 34, 35, 36))
    elif t == 0x24:
        c.obj(slot, sub=R.randrange(8), model=pick(0x8C, 0x8D, 0x8E, 0x8F), state=R.randrange(180))
    elif t == 0x25:
        c.obj(slot, sub=R.randrange(8), timer=pick(0, 0, 3), state=R.randrange(250))
    elif t in (0x2B, 0x2C):
        c.obj(slot, state=7)
    elif t == 0x2D:
        c.obj(slot, timer=pick(7 - 0x8000, 0))
    elif t == 0x32:
        c.obj(slot, sub=pick(R.randrange(256), 0xFF, 0xFE, 0xFB))
    elif t == 0x18:
        c.obj(slot, state=R.randrange(20))


def companions(c, t, lap):
    """Others of the group, for ants and caterpillars."""
    if t == 0x17:
        for k in range(R.randrange(6)):
            thing(c, 60 + k, 0x17, R.randrange(lap), R.randrange(4096))
            c.obj(60 + k, timer=(5 if R.random() < 0.8 else 6) | k << 8)
    if t in (0x2B, 0x2C, 0x2D):
        for k in range(R.randrange(5)):
            thing(c, 60 + k, pick(0x2C, 0x2D, 0x2D), R.randrange(lap), R.randrange(4096))


def kills():
    with diff.Cases("kill") as c:
        for i in range(900 * MORE):
            stage, lap = situation(c, i)
            if i % 11 == 0:
                c.w16(0x368, 1); c.w32(0x290, 0)
            if i % 13 == 0:
                c.w32(0x28C, 1)
            if i % 17 == 0:                                 # the secret of the first stage
                c.w32(0x74, 0); c.w16(0x234, 36); c.w32(0x290, 0)
            clear_pool(c)
            t = THINGS[i % len(THINGS)]
            companions(c, t, lap)
            slot = R.randrange(40, 60)
            if t == 0x24:
                slot = R.randrange(130, 136)
            boss = R.random() < 0.3 and t not in (0x23, 0x24, 0x25, 0x1D, 0x31, 0x32, 0x28, 0x2A)
            thing(c, slot, t, R.randrange(lap), R.randrange(4096), int(boss))
            if boss:
                c.obj(slot, health=pick(0, 1, 2, 5, 6, 20))
            if i % 5 == 0 and t < 0x31:                     # the chain goes on
                c.w16(0x230, t); c.w16(0x232, t)
            if i % 7 == 0:                                  # few coins or none can be dropped
                for k in range(R.randrange(4, 7)):
                    if 130 + k != slot:
                        thing(c, 130 + k, 0x24, 0, 0)
            sector = R.randrange(12)
            c.w32(0x2CC, 1 << (8 - sector & 7) | sector << 16)
            how = R.randrange(2) | pick(0, 0, 4, 2)
            if t == 0x32 and how & 4:                       # its points go into the original's unused bytes: see kill.c
                how &= 1
            c.run(0x8003CF7C, G, OBJECTS + 32 * slot, how, extra=[slot])


def small():
    with diff.Cases("score") as c:
        for i in range(300):
            situation(c, i)
            who, now = R.randrange(2), pick(0, 14000, 14999, 15000, 49999, 50000, 149990, R.randrange(10000000), 9999999)
            tally(c, who, score=now)
            c.w32(0x28C, int(i % 9 == 0))
            c.run(0x80027C84, G, who, pick(0, 1, 100, 1000, 5000, 60000, 999999))
    with diff.Cases("coins") as c:
        for i in range(100):
            situation(c, i)
            c.w32(0x28C, int(i % 9 == 0))
            c.run(0x80027DF4, G, R.randrange(2), pick(0, 1, 4, 30, 999))
    with diff.Cases("coin_step") as c:
        for i in range(300):
            _, lap = situation(c, i)
            c.w16(0x368, i % 3)
            c.w32(0x36C, 800); c.w32(0x370, 2500)
            thing(c, 131, 0x24, pick(R.randrange(lap), lap - 20), pick(R.randrange(4096), R.randrange(800, 2500), 805, 2495))
            c.obj(131, state=pick(0, 1, 3, 4, R.randrange(181)), timer=R.getrandbits(16))
            c.run(0x80030D64, OBJECTS + 32 * 131, G, extra=[131])
    with diff.Cases("crate_step") as c:
        for i in range(120):
            _, lap = situation(c, i)
            thing(c, 70, 0x25, pick(R.randrange(lap), lap - 20), 77)
            c.obj(70, state=pick(0, 1, R.randrange(250)))
            c.run(0x80030E38, OBJECTS + 32 * 70, G, 0, extra=[70])
    for name, address, t in (("coin_collect", 0x8003BA04, 0x24), ("crate_collect", 0x8003B784, 0x25), ("mushroom_collect", 0x8003B8BC, 0x1D),
                             ("offspring_collect", 0x800354F8, 0x33)):
        with diff.Cases(name) as c:
            for i in range(120):
                _, lap = situation(c, i)
                clear_pool(c)
                c.w32(0x28C, int(i % 9 == 0))
                slot = 132 if t == 0x24 else 50
                thing(c, slot, t, R.randrange(lap), R.randrange(4096))
                if t == 0x24:
                    c.obj(slot, flags=0)
                c.run(address, G, OBJECTS + 32 * slot, R.randrange(2), extra=[slot])
    with diff.Cases("disc_collect") as c:
        for i in range(200):
            _, lap = situation(c, i)
            who = R.randrange(2)
            c.w8(0xB4 + 128 * who, pick(5, R.randrange(9))); c.w8(0xB6 + 128 * who, pick(5, R.randrange(9)))
            c.obj(50, type=0x66, flags=0x830, z=5, lane=6)
            c.run(0x80039D94, OBJECTS + 32 * 50, G + 0x80 + 0x80 * who, extra=[50, who])
    with diff.Cases("ship_hit") as c:
        for i in range(400):
            situation(c, i)
            clear_pool(c)
            c.w8(0x288, pick(0, 0, 0, 3, 6))
            c.w32(0x34C, int(i % 40 == 7))
            c.m.stub[0x80063D58] = lambda m: 0
            if i % 6 == 0:
                c.w16(0x368, 1); c.w32(0x290, 0)
            c.run(0x8003C8B8, G, R.randrange(2), pick(0x09, 0x20, 0x21, 0x31))
    with diff.Cases("fall") as c:
        for i in range(60):
            situation(c, i)
            c.w16(0x384, pick(1, 1, 2, 12)); c.w16(0x386, pick(0, 0x800, 0x280, 0x2F0, 0x2EF, 0x780))
            c.run(0x8004C528, G, c.m.u16(G + 0x386))
    with diff.Cases("play_begin") as c:
        for i in range(60):
            situation(c, i)
            c.w32(0x34C, pick(0, 0, 2)); c.w32(0x4C, pick(-2, -1, 0, 0x600)); c.w32(0x28C, R.randrange(2))
            c.w16(0x368, 0); c.w8(0x288, 1); c.w32(0x2F8, 406)
            c.w32(0x2560, c.r32(0x2540)); c.w32(0x128, c.r32(0xA8))         # level since the fly-in began
            c.m.wr(0x8008E87C, G, 4)
            c.run(0x80060208, G)
    with diff.Cases("help_delay") as c:
        for i in range(40):
            situation(c, i)
            c.w32(0x4C, R.randrange(1, 40) << 9 | R.randrange(44))
            c.run(0x8002CA04, 0x801F0000, 0x801E0000, G)


def pilot():
    with diff.Cases("pilot") as c:
        for i in range(500 * MORE):
            _, lap = situation(c, i)
            clear_pool(c)
            who = i % 2
            z, lane = R.randrange(lap), R.randrange(4096)
            c.obj(who, z=z, lane=lane)
            for k in range(pick(0, 1, 2, 4, 9, 30, 60)):
                t = R.choice(THINGS + [0x24, 0x25, 0x32, 0x0D, 0x05, 0x23])
                near = (z + pick(R.randrange(-1500, 11000), R.randrange(0, 4000), pick(0x800, 0xC00, 0x1000, 0x2400) + R.randint(-1, 1))) % lap
                thing(c, 22 + k, t, near, lane + pick(R.randrange(4096), R.randint(-700, 700), 0, R.randint(-90, 90),
                                                      128 * R.randrange(32) - 64 + R.randint(-1, 0), 128 * R.randrange(8, 25)))
                c.obj(22 + k, timer=R.randrange(500))
            c.w32(0x8008EB70, R.randrange(27)); c.w32(0xBC, pick(52, 41, 62))
            c.run(0x80027938, G, 0, OBJECTS + 32 * who, extra=[who])


def starts():
    """A new game (80063C14, 80060484) and the next level or a bonus stage (800608F4, 80060484, page 0x16 of 8006761C)."""
    for name, fresh in (("new_game", True), ("next_level", False)):
        with diff.Cases(name) as c:
            for i in range(30 if MORE == 1 else 90):
                stage, lap = situation(c, i, stages=(i % 30,))
                players = i % 3
                bonus = 0 if fresh or i % 4 < 2 else 1 + (R.randrange(2) if players else 0)
                difficulty = R.randrange(3)
                c.load(stage, bonus, difficulty)
                c.w32(0x308, players)
                c.w8(0x35F, R.randrange(3))
                c.w32(0x28C, 0)
                for who in range(2):
                    c.w8(0x80 + 128 * who + 0x75, 0); c.w16(0x80 + 128 * who + 0x76, 1280 if fresh else pick(256, 1024, 1280))
                    c.w32(0x80 + 128 * who + 0x38, (4000, 5000, 3500, 2500, 5000)[c.m.u8(G + 0x9E + 128 * who)])
                    tally(c, who, lives=pick(1, 3) if who == 0 or players else 0)
                    c.obj(who, type=1 + who, flags=0x10 if (bonus == who + 1 if bonus else c.m.u8(G + 0x1F4 + 24 * who)) else 0, timer=0)
                c.m.wr(0x8008E87C, G, 4)

                def begin(m):
                    for at in (0x1D0, 0x298, 0x2540, 0x2560, 0xA8, 0x128, 0x304, 0x290):
                        c.w32(at, 0)
                    if fresh:
                        c.w32(0x3E8, 1280); c.w32(0x3EC, 1280)
                        m.call(0x80063C14, G, stage)
                    elif bonus:
                        lane = c.r32(0x36C) + c.r32(0x370) >> 1
                        for at in (0x2544, 0x2564, 0xFC, 0x17C):
                            c.w16(at, lane)
                    else:
                        m.call(0x800608D4, G)
                    m.call(0x80060484, G)
                c.run(begin, extra=[stage, players, bonus])


def crowd(c, i, lap, types, count):
    """A pool as in play: things around the camera, some of them eggs."""
    clear_pool(c)
    camera = c.r32(0x1D0)
    for k in range(count):
        t = R.choice(types)
        slot = 32 + 2 * k if t != 0x24 else 130 + k % 6
        thing(c, slot, t, (camera + pick(R.randrange(0, 13500), R.randrange(-3000, 500))) % lap, R.randrange(4096))
    for k in range(R.randrange(8)):
        c.obj(80 + k, type=0x3A, sub=R.randrange(256), flags=0x113, timer=0, state=max(c.r32(0x33C) + pick(R.randint(-200, 200), 1, 2, 3), 0),
              model=3, boss=0, z=R.randrange(lap), lane=R.randrange(16) << 8, link=32)


def loops():
    """8003F758 and 8003F498 with what module 5 steps itself."""
    passive = [0x1D, 0x22, 0x23, 0x24, 0x25, 0x28, 0x31, 0x32, 0x2A]
    with diff.Cases("level_step") as c:
        for i in range(500 * MORE):
            _, lap = situation(c, i, calm_boss=True)
            crowd(c, i, lap, passive if i % 6 else [0x23, 0x25, 0x31], R.randrange(9))
            c.obj(0, flags=0); c.obj(1, flags=0)
            if i % 4 == 0:                                  # the end of a level
                clear_pool(c)
                c.w32(0x78, pick(0, 0, 1, 80)); c.w32(0x7C, pick(0, 90)); c.w16(0x23C, pick(0, 0, 0x20))
                c.w32(0x28C, pick(0, 0, 1))
            else:
                for k in range(R.randrange(4)):
                    c.obj(100 + k, type=0x3B, flags=0x113, state=pick(1, 2, 5), z=R.randrange(lap), lane=64 * k, boss=0)
                    c.obj(110 + k, type=0x3C, flags=0x210, state=pick(2, 9, 30), z=(c.r32(0x1D0) + pick(R.randrange(13312), 13312, 13311)) % lap,
                          lane=64 * k, view=pick(4, 8), boss=0)
            c.w8(0x3AD, R.randrange(2))
            c.run(0x8003F758, G, 0)
    with diff.Cases("bonus_step") as c:
        for i in range(200):
            _, lap = situation(c, i)
            crowd(c, i, lap, [0x24, 0x28, 0x2A], R.randrange(9))
            for k in range(8):
                c.obj(80 + k, flags=0)
            c.obj(0, flags=0); c.obj(1, flags=0)
            c.w16(0x368, 1); c.w32(0x290, 0)
            c.w32(0x36C, R.randrange(300)); c.w32(0x370, R.randrange(1500, 3000))
            c.w32(0x374, pick(0, 0, 1, 30)); c.w32(0x378, pick(240, 50, 49, 48, R.randrange(48, 241)))
            c.run(0x8003F758, G, 0)


def contacts():
    """The view functions, for contact, help and what ends behind. The enemies' part of them is module 4's test."""
    drawing = (0x8003996C, 0x8003573C, 0x80035978)
    for name, split in (("view_one", False), ("view_split", True)):
        with diff.Cases(name) as c:
            c.m.call(0x8003B210)                            # the tables of handlers and help numbers, made at start-up
            c.clean = bytes(c.m.ram)
            for i in range((450 if not split else 250) * MORE):
                _, lap = situation(c, i)
                c.w32(0x308, 2 if split else pick(0, 0, 1)); c.w32(0x290, int(split))
                for a in drawing:
                    c.m.stub[a] = lambda m: 0
                for k in range(2):
                    tally(c, k, lives=0 if split and R.random() < 0.15 else 2)
                clear_pool(c)
                width = 740000 // c.r32(0x18C)
                z = R.randrange(lap)
                cameras = [(z - 1280) % lap, (z - 1280 + pick(0, 700, -4000, 9000)) % lap]
                for k, (at, segment, to_next, ring) in enumerate(((0x1D0, 0x1AE, 0x1B0, 0x1B8), (0x298, 0x2AC, 0x29C, 0x2A0))):
                    c.w32(at, cameras[k])
                    c.w32(ring, (cameras[k] // 512 + 1) * 512 % lap)
                c.obj(0, flags=0x10, z=z, lane=R.randrange(4096))
                c.obj(1, flags=0x10 if split or c.r32(0x308) else 0, z=(cameras[1] + 1280) % lap, lane=R.randrange(4096))
                for k in range(2):
                    c.w32(0xAC + 128 * k, pick(0, 0, 0, 500))
                kinds = THINGS + list(SHOTS)
                for k in range(R.randrange(1, 7)):
                    t = kinds[(i * 7 + k) % len(kinds)]
                    who = R.randrange(2)
                    base = c.m.s32(OBJECTS + 32 * who + 0x14)
                    lane = c.m.u16(OBJECTS + 32 * who + 0x18) + pick(R.randint(-width, width), R.randint(-2 * width, 2 * width), R.randrange(4096))
                    slot = 40 + k if t != 0x24 else 130 + k
                    if t in SHOTS:
                        c.obj(slot, type=t, sub=R.randrange(2), flags=SHOTS[t], timer=0, state=0, model=0, boss=0, health=0, a10=0, a12=0, view=0, link=0)
                    else:
                        thing(c, slot, t, 0, 0, int(t < 0x20 and t != 0x1D and R.random() < 0.15))
                    c.obj(slot, z=(base + pick(R.randrange(60, 340), R.randrange(60, 340), R.randint(-6000, 14000),
                                                 11400 + 512 * R.randrange(-4, 5))) % lap, lane=lane & 0xFFFF)
                for k in range(3):                          # exactly where something begins or ends
                    t, edge = R.choice(kinds), c.r32(pick(0x1B8, 0x2A0)) + pick(-0xA00, -0x600, 0x3000, -512, 0x2A00, 0x2C00, 0x2E00) + R.randint(-1, 1)
                    if t == 0x24:
                        continue
                    if t in SHOTS:
                        c.obj(50 + k, type=t, sub=R.randrange(2), flags=SHOTS[t], timer=0, state=0, model=0, boss=0, health=0, a10=0, a12=0,
                              view=0, z=edge % lap, lane=1000 * k, link=0)
                    else:
                        thing(c, 50 + k, t, edge % lap, 1000 * k)
                c.w16(0x404, pick(0, 0, 120)); c.w16(0x406, 0)
                if split:
                    c.run(lambda m: (m.wr(G + 0x400, 1, 4), m.call(0x8003A528, G, 1),
                                     m.wr(G + 0x400, 2, 4), m.call(0x8003A528, G, 2)) and 0)
                else:
                    c.run(0x80039E50, G)


# ---- games in progress

KEYS = (0x68, 0x64, 0x60, 0x5C, 0x48, 0x54, 0x40, 0x58, 0x44, 0x4C, 0x50)       # n2o_action bit 0 .. 10 -> the player's key mask
LASER, SPECIAL, FIREWALL, SHIELD, SWAP, JUMP, BRAKE, ZOOM_IN, ZOOM_OUT, LEFT, RIGHT = (1 << i for i in range(11))


def steer(c, who, lap, step, r, wild):
    """Flies at the nearest thing that can be shot, and shoots. Now and then something else."""
    m, ship = c.m, OBJECTS + 32 * who
    if not m.u16(ship + 6) & 0x10:
        return 0
    z, lane, best, held = m.s32(ship + 0x14), m.u16(ship + 0x18), None, 0
    for i in range(22, 136):
        o = OBJECTS + 32 * i
        if m.u16(o + 6) & 0x30 == 0x30:
            ahead = (m.s32(o + 0x14) - z) % lap
            if 600 < ahead < 11000 and (best is None or ahead < best[0]):
                best = ahead, (m.u16(o + 0x18) - lane + 2048) % 4096 - 2048
    if best:
        held = LEFT if best[1] > 60 else RIGHT if best[1] < -60 else 0
        if step % 21 < 10:
            held |= LASER
    if wild and step % 40 == 20 * who:
        held |= r.choice((SPECIAL, SPECIAL, FIREWALL, SHIELD, SWAP, JUMP, BRAKE, ZOOM_IN, ZOOM_OUT))
    if step % 300 > 270:
        held |= BRAKE
    return held


def drawn(m, view_ring, lap):
    """What 8005AF88 changes in an object by drawing it, without running it: see `drawn` in recycle.c and `bank` in ship.c."""
    for i in range(150):
        o = OBJECTS + 32 * i
        flags = m.u16(o + 6)
        if not flags & 0x10 or not 1 <= ((m.s32(o + 0x14) - m.s32(G + view_ring) + 512) % lap) // 512 < 25:
            continue
        t, boss = m.u8(o + 4), m.u8(o + 14)
        if t in (1, 2):
            lean = m.s16(G + 0xA0 + 128 * (t - 1))
            m.wr(G + 0xA0 + 128 * (t - 1), max(-20, min(20, lean)), 2)
        elif flags & 15 in (9, 10) and t not in (0x3D, 0x3E, 0x3F):
            m.wr(o + 8, m.u16(o + 8) + 12, 2)
        if boss > 1 and t < 0x3B:
            parts = 2 if t in (0x13, 0x2E, 0x2F) else 1
            m.wr(o + 14, boss - parts if boss > parts else 1, 1)


def play(c, stage, players, difficulty, steps, clock, wild, seed):
    """One game from the end of the fly-in. extra: a new game?, then held and pressed of both players."""
    r = random.Random(seed)
    c.fresh()
    c.m.call(0x8003B210)
    c.load(stage, 0, difficulty)
    quiet(c)
    c.m.stub[0x8003996C] = lambda m: 0                  # fades the walls; the light it counts down is module 2's
    m = c.m
    m.wr(0x8008E874, G, 4); m.wr(0x8008E87C, G, 4)
    c.w32(0x4C, -1); c.w32(0x308, players); c.w16(0x194, seed)
    for i in range(2):
        c.w8(0x9E + 128 * i, r.randrange(5)); c.w8(0x1F5 + 24 * i, 1)
        c.w32(0xB8 + 128 * i, (4000, 5000, 3500, 2500, 5000)[m.u8(G + 0x9E + 128 * i)])
        for k, at in enumerate(KEYS):
            c.w32(0x80 + 128 * i + at, 1 << k)
        c.obj(i, type=1 + i)
    m.call(0x8003BD24, G, 0)
    m.call(0x800608D4, G)
    m.call(0x80060484, G)
    m.call(0x80060208, G)
    for i in range(2):
        for at in (0x78, 0x7C, 0x3DC, 0x3E0, 0x3D4, 0x3D8):
            c.w32(at, 70)
        c.w32(0xB1 + 128 * i & ~3, m.u32(G + 0xB0 + 128 * i) | 0x0A050500)
        c.w32(0xB4 + 128 * i, seed % 9 | 9 << 8 | (seed + 4) % 9 << 16)
    c.w32(0x33C, clock)
    lap, old, first = c.r32(0x1C8), 0, 1
    split = c.r32(0x290)
    before = [0, 0]
    for step in range(steps):
        held = [steer(c, who, lap, step, r, wild) for who in range(2)]
        c.w32(0x14, old); c.w32(0x10, held[0] | held[1] << 16)
        c.w8(0x18, 127); c.w8(0x1C, 127)

        def one(m):
            c.w32(0x2B0, c.r32(0x2B0) + 1)
            m.call(0x8003F758, G, 0)
            if c.r32(0x2D0):
                c.w32(0x2D0, c.r32(0x2D0) - 1)
            for view in ((1, 2) if split else (0,)):
                c.w32(0x400, view)
                m.poke(G + 0x23B4, bytes(128))
                m.call(0x8003F87C, G, 0, 0x801F0000, view)
                if view:
                    m.call(0x8003A528, G, view)
                else:
                    m.call(0x80039E50, G)
                drawn(m, 0x2A0 if view == 2 else 0x1B8, lap)
        c.run(one, extra=[first, *(v for w in range(2) for v in (held[w], held[w] & ~before[w]))])
        first, old, before = 0, m.u32(G + 0x10), held
        if m.u8(G + 0x288):
            break


def games():
    with diff.Cases("games") as c:
        k = 0
        for stage in (0, 1, 4, 7, 8, 12, 13, 14, 17, 20, 22, 24, 28, 29) * MORE:
            play(c, stage, k % 3, k // 3 % 3, 40 if MORE == 1 else 500, 1500 + 700 * (k % 11), k % 2 == 0, 100 + k)
            k += 1


def trace():
    with diff.Cases("trace") as c:
        play(c, 0, 0, 0, 600 * MORE, 0, False, 7)


def live():
    """Not part of the usual run: pairs of samples that tools/re/n2o_live.py took from the recompiled game while it played
    tube 0, one step apart. N2O_LIVE=samples.jsonl python3 gen_rules.py live, then run.sh rules. The plan must read
    0x8011B160 (1536 bytes) and 0x8011D68C (4800) in every frame. Here the original also drew its picture."""
    import json
    with diff.Cases("live") as c:
        last = None
        number = lambda b, at, size: int.from_bytes(b[0][at:at + size], "little")
        rows = [json.loads(line) for line in open(os.environ["N2O_LIVE"])]
        rows = [[bytes.fromhex(row[k]) for k in ("0x8011B160", "0x8011D68C")] for row in rows]

        # The two reads of a row may come from different steps. The last egg's `sub` grows by 3 with every tick, and its
        # model follows the wave clock: that tells which objects belong to which block.
        egg = 32 * 70
        sub = lambda objects: objects[egg + 5]
        beats = {(sub(o) - 3 * number([b], 0x254, 2)) % 256 for b, o in rows}
        fits = lambda k: sum((sub(o) - 3 * number([b], 0x254, 2)) % 256 == k and o[egg + 4] == 0x3A and
                             (o[egg + 12] == 3) == bool(number([b], 0x33C, 4) & 4) for b, o in rows)
        k = max(beats, key=lambda k: fits(k) / sum((sub(o) - 3 * number([b], 0x254, 2)) % 256 == k for b, o in rows))
        pairs, c_lap = [], number(rows[-1][:1], 0x1C8, 4)
        for i, (b, _) in enumerate(rows):
            for near in rows[max(i - 3, 0):i + 4]:
                if (sub(near[1]) - 3 * number([b], 0x254, 2)) % 256 == k:
                    pairs.append([b, near[1]])
                    break
        # A sample taken in the middle of a step has some counters moved on and others not.
        beats = [((number(b, 0x254, 2) - number(b, 0x2B0, 4)) % 65536, (number(b, 0x254, 2) + number(b, 0x328, 4)) % 65536,
                  (int.from_bytes(b[1][20:24], "little") - number(b, 0x3E8, 4) - number(b, 0x1D0, 4)) % c_lap < 40) for b in pairs]
        usual = max(set(beats), key=beats.count)
        for now in (b for b, k in zip(pairs, beats) if k == usual):
            if last and number(last, 0x288, 1) == 0 and not number(last, 0x23C, 2) & 0x2DB and number(now, 0x2B0, 4) == number(last, 0x2B0, 4) + 1:
                c.fresh(number(last, 0x74, 4), 0, number(last, 0x2F4, 4))

                def put(b):
                    c.m.poke(G, b[0]); c.m.poke(OBJECTS, b[1])
                put(last)
                keys = [number(now, 0x80 + at, 4) for at in KEYS]
                held, old = (sum(bool(number(now, at, 2) & k) << i for i, k in enumerate(keys)) for at in (0x10, 0x14))
                c.run(lambda m: put(now), extra=[int(c.count == 0), held, held & ~old, 0, 0])
            last = now


PARTS = {f.__name__: f for f in (kills, small, pilot, starts, loops, contacts, games, trace)}
if __name__ == "__main__":
    for name in sys.argv[1:] or PARTS:
        (live if name == "live" else PARTS[name])()
