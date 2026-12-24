"""Expected values for test_enemy.c: module 4 against N2O.EXE.

Each case runs a whole original function on one block: objects_step (80033690) with players, sounds and drawing stubbed,
the view functions (80039E50, 8003A528) for shooting and recycling, the drawing of one object (8005AF88) for what it
changes, the spawner, and the small ones. Free slots hold
random rubbish, so a field the original leaves alone is seen as well.

For a longer run:  N2O_ENEMY_CASES=10 python3 n2o_core/tests/game/gen_enemy.py [PART...]  and then run.sh enemy
"""
import os
import random
import sys

import diff

R = random.Random(4)
G, OBJECTS = diff.GAME, diff.OBJECTS
MORE = max(1, int(os.environ.get("N2O_ENEMY_CASES", "1")))
SOUNDS = (0x8004DB58, 0x8004D72C, 0x8004D9D0, 0x8004C504, 0x8004C3DC, 0x8004D2EC, 0x800357E4)
CALM = [s for s in range(30) if s % 15 not in (6, 10, 11)]      # tubes that do not move: module 1 tests those
FILLER = 0x1D                                                    # a mushroom: takes a slot and does nothing

# Flags as the spawner sets them; the states a type goes through in play, used for half of the cases.
WALK = {0x06: 0x830, 0x09: 0x83A, 0x0A: 0x83A, 0x0B: 0x83A, 0x0C: 0x839, 0x0D: 0x832, 0x0E: 0x830, 0x0F: 0x83B, 0x10: 0x50,
        0x11: 0x830, 0x12: 0x830, 0x13: 0x83A, 0x14: 0x83B, 0x16: 0x83A, 0x17: 0x83B, 0x18: 0x830, 0x19: 0x830, 0x1B: 0x830,
        0x1C: 0x830, 0x20: 0x8830, 0x22: 0x830, 0x26: 0x830, 0x2B: 0x830, 0x2C: 0x830, 0x2D: 0x830, 0x2E: 0x83B, 0x2F: 0x5B,
        0x37: 0x5B, 0x6D: 0x10}
REST = {0x05: 0x812, 0x07: 0x812, 0x08: 0x881B, 0x21: 0x81B, 0x23: 0x830, 0x27: 0x810, 0x32: 0x830, 0x33: 0x810, 0x34: 0x81B,
        0x60: 0x10}
FLAGS = WALK | REST
PLAIN = {0x06, 0x0D, 0x0E, 0x22, 0x26, 0x2D, *REST}                       # little can go wrong here: fewer cases
LUCK = {0x16: 0xF2, 0x18: 0x621, 0x19: 0x20, 0x20: 0x2CA, 0x2F: 0x801}  # these random bits must be 0 for something to happen


def pick(*values): return R.choice(values)
def near(v, by=2): return v + R.randint(-by, by)


def usual(t):
    """Fields as they are in play, with the values where something happens drawn often."""
    f = {}
    if t in (0x09, 0x0A, 0x0B, 0x0C):
        clock = pick(R.randrange(77), near(18), near(8), near(75), 76, 74, 41)
        f = dict(state=max(clock, 0) | R.randrange(4) << 8, sub=pick(0, R.randrange(6), 5), timer=R.randrange(4096))
        if t == 0x0C:
            f["lane"] = pick(R.randrange(4096), 0x80 + 256 * R.randrange(16) + R.randint(-30, 30)) & 4095
            if R.random() < 0.4:                    # about to lay
                f |= dict(state=pick(74, 75, 76, 76, 76), sub=R.randrange(6))
    elif t == 0x0F:
        f = dict(timer=pick(R.randint(-256, 256), 0, 15, 16, 222, 223), sub=R.randrange(22), a12=R.randrange(256))
    elif t == 0x10:
        f = dict(sub=pick(0, 0, 17, 18, 29, 30, 35, 36, 53, 54, R.randrange(55)),
                 state=pick(R.randrange(27), 256 + R.randrange(27)))
    elif t == 0x11:
        f = dict(timer=pick(R.randrange(256), 0, R.randrange(64, 256), R.randrange(1 << 16)),
                 state=pick(0, 1, R.randrange(32), R.getrandbits(16)),
                 sub=pick(0, 0, 1, 2, 4, 5, 6))
    elif t == 0x12:
        f = dict(timer=pick(50, 22, R.randrange(2, 26)), state=R.randrange(64))
    elif t == 0x13:
        f = dict(timer=pick(R.randrange(13, 38), R.randrange(64), 0x100 + R.randrange(38), 21, 20),
                 state=pick(R.randrange(0, 545, 5), 535, 536, 540), sub=pick(0, 0, 0, 1))
    elif t == 0x14:
        f = dict(timer=R.randint(-120, 120))
    elif t == 0x16:
        f = dict(state=20 * R.randrange(122) + R.randrange(4), timer=pick(R.randrange(13, 38), R.randrange(40), 10, 11))
        if R.random() < 0.3:
            f["state"] = pick(1180, 1200, 2380, 2400) + R.randrange(4)
    elif t == 0x17:
        f = dict(timer=R.randrange(256) | R.randrange(5) << 8, state=R.randint(-64, 64), sub=0)
    elif t == 0x18:
        f = dict(sub=pick(0, 1, 5, 13, 4, 12, 0xC5), state=pick(R.randrange(0, 490, 5), 5, 475, 480),
                 timer=R.getrandbits(16))
    elif t == 0x19:
        f = dict(timer=pick(R.randrange(256), 251, 0, 129, 124), state=pick(0, 1, R.getrandbits(16)),
                 sub=pick(0, 1, 4, 28, 29, 32, 2, 3))
    elif t in (0x1B, 0x1C):
        f = dict(sub=pick(R.randrange(9), 7, 8) if t == 0x1B else pick(5 * R.randrange(11), 50, 45),
                 state=pick(R.randrange(7, 23), 0x80 | R.randrange(7, 23)), model=pick(0x69, 0x6A))
    elif t == 0x20:
        f = dict(sub=pick(0, 2, 0xC0), timer=pick(0, 0, 0, 1 + 10 * R.randrange(42), 406, 407, 411),
                 a12=pick(R.randrange(1, 26), 4, 5, 20, 21),
                 a10=pick(0, 1, 64, 65, 128, 193), state=R.getrandbits(10))
    elif t == 0x26:
        f = dict(timer=pick(0, 5, 10, 15, 20))
    elif t in (0x2B, 0x2C):
        phase = R.randrange(5)
        angle = {0: R.randrange(0, 2049, 4), 1: 0, 2: R.randrange(0, 2049, 4), 3: 2048, 4: 0}[phase]
        f = dict(timer=phase << 12 | angle, sub=pick(R.randrange(1, 101), 1, 2), a10=0)
    elif t == 0x2E:
        f = dict(sub=pick(0, 0x20, 0x80, 0xA0), state=pick(R.randint(-64, 64), R.randrange(1025), 495, 500, 520, 512),
                 timer=R.getrandbits(12))
    elif t == 0x2F:
        f = dict(sub=pick(0, 0x20, 0x20, 0x40, 0x80), state=pick(R.randrange(1025), 10, 15, 1010, 1023),
                 link=pick(R.randrange(0, 270), 0, 255, 256, 19), a12=pick(R.randrange(18), 16, 17, 17, 17), timer=R.getrandbits(12))
    elif t == 0x37:
        f = dict(timer=pick(R.randint(-150, 2700), R.randint(145, 175), 149, 150, 160, 161, R.randint(2590, 2640), R.randint(-15, 5)),
                 sub=R.randrange(256), state=pick(R.randrange(1024), near(0, 40) & 1023, near(50) & 1023, near(300), near(512, 30)))
    elif t == 0x6D:
        f = dict(timer=pick(R.randint(-90, 90), -40), state=pick(R.randrange(300), 0, 20), sub=pick(0, 4, 8, 12))
    elif t == 0x08:
        f = dict(timer=pick(R.randrange(0, 2050, 40), 1960, 2000, 2040), a10=R.randrange(70, 129), sub=R.randrange(2))
    elif t == 0x21:
        f = dict(timer=pick(R.randrange(0, 55, 5), 48, 49), state=pick(-60, -30, 0, 30, 60))
    elif t == 0x33:
        f = dict(timer=pick(R.randrange(512), 0, 4, 5), state=pick(R.randrange(300), 0, 4, 5), sub=R.randrange(2))
    elif t == 0x34:
        f = dict(timer=pick(R.randrange(0, 300, 5), 250, 255), state=R.randint(-45, 45), a10=R.randint(-45, 45))
    elif t == 0x60:
        f = dict(timer=pick(R.randrange(200), 0, 4, 5))
    return f


class Enemies(diff.Cases):
    def __init__(self, name):
        super().__init__(name)
        self.m.call(0x8003B210, G)                  # the table of handlers for things seen
        self.clean = bytes(self.m.ram)
        self.tube = None

    def quiet(self, *addresses):
        """Replaced, and not written down."""
        for a in addresses:
            self.m.stub[a] = lambda m: 0

    def world(self, stage=None):
        if stage is None:                           # a new tube now and then: each is 90 KB in the file
            if self.count % 16 == 0 or self.tube is None:
                self.tube = R.choice(CALM)
            stage = self.tube
        self.fresh(stage)
        self.stub(*SOUNDS)
        self.quiet(0x800333E4, 0x80030D20, 0x80030D00, 0x8003996C, 0x8003573C, 0x80035978)
        self.lap = lap = self.r32(0x1C8)
        for i in range(2, 150):
            self.m.poke(OBJECTS + 32 * i + 4, R.randbytes(24))
            self.obj(i, flags=R.getrandbits(16) & ~0x10, type=pick(FILLER, 0x3D, 0x09), boss=0)
        players = R.randrange(3)
        self.split = players == 2
        for at, size, v in ((0x194, 2, R.getrandbits(16)), (0x3C0, 2, R.getrandbits(16)), (0x254, 2, R.getrandbits(16)),
                            (0x308, 4, players), (0x290, 4, players == 2), (0x1F4, 1, pick(0, 3, 3, 3)), (0x20C, 1, pick(0, 3, 3)),
                            (0x78, 4, pick(R.randrange(35, 140), 45, 50, 70)), (0x7C, 4, pick(R.randrange(70, 129), 70, 128, 0)),
                            (0x3D4, 4, R.randrange(70, 140)), (0x3D8, 4, R.randrange(70, 140)),
                            (0x1C0, 2, pick(1, 3, 6, 7, R.randrange(1, 12))), (0x2E8, 4, pick(0, 0, 4, 5, 6)), (0x324, 4, pick(0, 6, 16, 17)),
                            (0x1A4, 2, pick(0, 0, 3, 49, 50)), (0x1A0, 2, R.randrange(40, 60)), (0x1A8, 2, R.randrange(1, 60)),
                            (0x328, 4, 5000), (0x33C, 4, R.randrange(9000)), (0x414, 4, R.randrange(30)), (0x418, 4, R.randrange(9)),
                            (0x41C, 4, 0), (0x27E, 2, pick(0, 255, R.randrange(256))), (0x8009119C, 4, R.randrange(1, 90)),
                            (0x39C, 4, R.randrange(1, 40)), (0x31C, 4, R.randrange(1, 40)), (0x184, 4, R.randrange(1, 40)),
                            (0x330, 2, R.randrange(1, 40)), (0x3CC, 4, stage >= 3), (0x4C, 4, 1), (0x180, 4, R.randrange(4)),
                            (0x3F8, 4, R.randrange(9)), (0x23C, 2, 0)):
            self.m.wr(at if at > 0xFFFFFF else G + at, v, size)
        first = R.randrange(lap)
        for i in range(2):
            z = (first + pick(0, R.randint(-3000, 3000), R.randrange(lap))) % lap
            self.obj(i, type=i + 1, z=z, lane=R.randrange(4096), flags=pick(0x10, 0x10, 0x10, 0))
            camera = (z - 1280) % lap
            self.w32(0x1D0 if i == 0 else 0x298, camera)
            self.w32(0x1B8 if i == 0 else 0x2A0, (camera // 512 * 512 + 512) % lap)

    def lucky(self, mask):
        """The next random number will have none of these bits."""
        while self.m.u16(G + 0x194) * 1509 + 41 & mask:
            self.w16(0x194, R.getrandbits(16))

    def crowd(self, share=None):
        share = pick(0, 0, 0.3, 0.9, 1) if share is None else share
        for i in range(22, 136):
            if R.random() < share:
                self.obj(i, type=FILLER, flags=0x830)

    def enemy(self, slot, t, wild=False, **fields):
        """One of type `t`: near a ship half of the time, with usual or entirely random fields."""
        ship = R.randrange(2)
        z = self.m.s32(OBJECTS + 32 * ship + 20) + R.randint(-4000, 14000) if R.random() < 0.7 else R.randrange(self.lap)
        lane = self.m.u16(OBJECTS + 32 * ship + 24) + R.randint(-500, 500) if R.random() < 0.5 else R.randrange(4096)
        f = dict(type=t, flags=FLAGS[t], z=pick(z, z, z, 0, 20, self.lap - 1, self.lap - 20) % self.lap, lane=lane & 4095, link=0,
                 boss=pick(0, 0, 0, 1), health=R.randrange(1, 20), view=0, a12=R.randrange(26), a10=0)
        if R.random() < 0.05:
            f["lane"] |= R.randrange(16) << 12      # the original lets it run over
        f |= dict(sub=R.getrandbits(8), timer=R.getrandbits(16), state=R.getrandbits(16), model=R.getrandbits(7))
        if not wild:
            f |= usual(t)
        if t in (0x2B, 0x2C):
            f |= dict(a10=0, state=R.randrange(1, 300))     # always so; and the loop for split screen reads it signed
        if t not in WALK or t == 0x06:
            f["boss"] = 0
        self.obj(slot, **(f | fields))
        if t == 0x17 and self.m.s16(OBJECTS + 32 * slot + 8) & 0x700:
            self.leader(slot, z)

    def leader(self, slot, z):
        """The ant that this one follows, usually close by."""
        at, me = pick(*[i for i in range(32, 60) if i != slot]), OBJECTS + 32 * slot
        self.enemy(at, 0x17, timer=R.randrange(256), z=(z + R.randint(-900, 200)) % self.lap)
        self.obj(slot, link=32 * at)
        if R.random() < 0.6:                        # the follower almost in its place
            side, ahead = (self.m.s16(0x8008ED64 + 2 * i + (self.m.u16(me + 8) >> 6 & 28)) for i in range(2))
            self.obj(at, z=(self.m.s32(me + 20) - ahead + R.randint(-34, 34)) % self.lap,
                     lane=self.m.u16(me + 24) + side + R.randint(-18, 18) & 4095)

    def new_effects(self, before):
        """Whether the last run made an object that is only an effect in the port."""
        return any(self.m.u16(OBJECTS + 32 * i + 6) & 16 and self.m.u8(OBJECTS + 32 * i + 4) in EFFECTS and
                   not (before[i] & 16) for i in range(22, 136))


EFFECTS = {0x1E, 0x30, 0x36, 0x38, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x45, 0x46, 0x47, 0x49, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, *range(0x52, 0x5A),
           0x5B, 0x5C, 0x5D, 0x5F, 0x61, *range(0x63, 0x66), 0x67, 0x68, 0x69, 0x6C, *range(0x6E, 0x74), 0x75}


def steps():
    """One object of a type, in a tube with mushrooms and a few larvae. extra: its slot and type."""
    with Enemies("enemy_step") as c:
        for t in FLAGS:
            for i in range((24 if t in PLAIN else 90) * MORE):
                c.world()
                c.crowd()
                slot = R.randrange(32, 136)
                for k in range(pick(0, 0, 4, 5)):   # larvae before and after it in the pool
                    c.enemy(pick(*[j for j in range(32, 100) if j != slot]), 0x26, timer=5)
                c.enemy(slot, t, wild=i % 4 == 3)
                if i % 2 and t in LUCK:
                    c.lucky(LUCK[t])
                if t in (0x14, 0x16, 0x20) and i % 6 == 0:      # both ships equally near
                    lane, by = c.m.u16(OBJECTS + 32 * slot + 24), R.randrange(1, 900)
                    c.obj(0, lane=lane + by & 4095)
                    c.obj(1, lane=lane - by & 4095)
                if t == 0x12 and i % 4 == 0:        # the edges of the half ring in which it bursts
                    c.obj(i // 4 % 2, flags=0x10)
                    c.obj(slot, timer=22, z=(c.m.s32(OBJECTS + 32 * (i // 4 % 2) + 20) + pick(-257, -256, -255, 255, 256)) % c.lap)
                c.run(0x80033690, G, 0, extra=(slot, t))


def crowds():
    """Many at once. States that would make an effect object are left out: it would shift the slots of what follows."""
    with Enemies("enemy_crowd") as c:
        done = 0
        while done < 60 * MORE:
            c.world()
            for slot in R.sample(range(32, 136), pick(10, 30, 60)):
                c.enemy(slot, pick(*FLAGS))
            flags = [c.m.u16(OBJECTS + 32 * i + 6) for i in range(150)]
            kept = bytes(c.m.ram)
            c.m.call(0x80033690, G, 0)
            made = c.new_effects(flags) or any(c.m.u8(OBJECTS + 32 * i + 4) in (0x56, 0x58) for i in range(32, 136))
            c.m.ram[:] = kept
            if made:
                continue
            c.run(0x80033690, G, 0, extra=(0, 0))
            done += 1


def spawns():
    """Every class of the table at 8008EFC0, plain and as the boss, on both laps. The row is written over; the test
    reads it back. extra: slot, class, boss."""
    with Enemies("enemy_spawn") as c:
        for kind in (*range(10), 11, 12, 13, 15, 16, 17, 19, 10, 14, 18):
            for i in range(16 * MORE):
                stage = pick(*range(3, 15)) + 15 * (i & 1)
                c.world(stage if stage in CALM else 0 + 15 * (i & 1))
                stage = c.r32(0x74)
                if i % 8 == 7:                      # too early for bosses, or beyond the last stage
                    stage = pick(0, 1, 2, 30, 44)
                    c.w32(0x74, stage)
                c.crowd()
                boss = i // 2 % 2
                c.w32(0x3CC, stage >= 3)
                c.w32(0x39C, 0 if boss else R.randrange(1, 40))
                if i % 8 == 4:
                    c.w32(pick(0x31C, 0x184), 0)
                if kind == 1 and i % 3 == 0:
                    c.w16(0x1A8, pick(47, 48, 49))
                row = 0x8008EFC0 + 16 * (stage if stage < 30 else 15 + (stage - 15) % 15)
                c.m.poke(row, bytes([kind] * 16))
                slot = R.randrange(32, 80)
                c.obj(slot, type=0x3C, flags=0x210, z=R.randrange(c.lap), lane=R.randrange(4096), timer=0x4C, state=0, sub=3, health=0,
                      a12=0, a10=0)
                c.run(0x800321F0, G, stage, OBJECTS + 32 * slot, extra=(slot, kind, boss))
        for i in range(120 * MORE):                 # the table as it is on the disc
            c.world(i % 30 if i % 30 in CALM else 3)
            slot = R.randrange(32, 80)
            c.obj(slot, type=0x3C, flags=0x210, z=R.randrange(c.lap), timer=0x4C, state=0, health=0, a12=0, a10=0)
            c.w32(0x39C, R.randrange(3))
            c.run(0x800321F0, G, c.r32(0x74), OBJECTS + 32 * slot, extra=(slot, -1, 0))


def places():
    for name, address, turns in (("spawn_ahead", 0x80039150, 4), ("spawn_behind", 0x8003908C, 2)):
        with Enemies(name) as c:
            c.world()
            for i in range(200 * MORE):
                lap, one = c.lap, pick(R.randrange(c.lap), R.randrange(c.lap), c.lap - 13312)
                two = (one + pick(0, 1, -1, R.randint(-14000, 14000), 13311, 13312, 13313, lap // 2, R.randrange(lap))) % lap
                c.w32(0x1D0, one)
                c.w32(0x298, two)
                c.w8(0x1F4, pick(0, 1, 3))
                c.w8(0x20C, pick(0, 1, 3))
                c.run(address, G, i % turns)


def views():
    """What a view does to everything in it: 80039E50, or 8003A528 for both views in turn. No object can touch a ship
    here; that is for the rules' tests."""
    with Enemies("enemy_seen") as c:
        done = {t: 0 for t in FLAGS}
        for i in range(330 * MORE):
            c.world()
            split = i % 3 == 2
            c.w32(0x308, 2 if split else R.randrange(2))
            c.w32(0x290, split)
            for k in range(2, 22):                  # lasers, for the new lane; now and then too many
                if R.random() < pick(0.1, 0.1, 0.9):
                    c.obj(k, type=3, flags=0x10, z=0, lane=R.randrange(4096))
            starts = [c.r32(0x1B8) - 512, c.r32(0x2A0) - 512]
            for k in range(22, 32):
                if R.random() < 0.3:
                    c.obj(k, type=0x05, flags=0x12, z=(starts[0] + 3000) % c.lap)
            for slot in R.sample(range(32, 136), 6):
                t = min((t for t in done if R.random() < 0.7), key=done.get, default=0x09)
                done[t] += 1
                ring = pick(R.randrange(25), R.randrange(8), near(6, 1), near(21, 1), -4, -4, -3, -2,
                            R.randrange(-8, 40))
                c.enemy(slot, t, wild=R.random() < 0.15, z=(R.choice(starts) + 512 * ring + R.randrange(512)) % c.lap,
                        view=R.getrandbits(8), sub=pick(0, 0, usual(t).get("sub", 0), R.getrandbits(8)))
                c.obj(slot, flags=FLAGS[t] & ~0x800)
                if t == 0x1B and R.random() < 0.7:
                    c.obj(slot, state=pick(R.randrange(7, 23), 0x80 | R.randrange(7, 23)))
            if i % 5 == 0:                          # a whole caterpillar behind, and a segment of another
                for k in R.sample(range(32, 136), 5):
                    c.enemy(k, pick(0x2B, 0x2C, 0x2C), state=pick(400, 400, 400, 401), view=0,
                            z=(starts[0] - 1600 - R.randrange(200)) % c.lap)
            for k in range(2):                      # lanes in front of a ship, or not
                if R.random() < 0.5:
                    c.obj(k, lane=c.m.u16(OBJECTS + 32 * slot + 24) + R.randint(-300, 300) & 4095)
            if split:
                def both(m):
                    for view in (1, 2):
                        m.wr(G + 0x400, view, 4)
                        m.call(0x8003A528, G, view)
                c.run(both, extra=(1,))
            else:
                c.run(lambda m: m.call(0x80039E50, G), extra=(0,))
    print("enemy_seen:", " ".join(f"{t:02X}:{n}" for t, n in done.items()))


def drawn():
    """One insect seen in ring `ring` and then drawn: its handler, then objects_draw (8005AF88) with the models stubbed.
    extra: slot, ring, type."""
    models = (0x80045214, 0x80057E90, 0x80023948, 0x800527B4, 0x8005A8A4, 0x8005A404, 0x8005A540, 0x8005A674, 0x8005A788, 0x8005A9A8,
              0x80035050, 0x800351B8, 0x800352B0, 0x8005AEA8, 0x80056CEC, 0x80053FF8, 0x80053414, 0x8005AB20)
    matrix, packets = 0x801E0000, 0x801C0000
    with Enemies("enemy_drawn") as c:
        for t in FLAGS:
            if t in (0x05, 0x07):
                continue
            for i in range((30 if t in WALK else 6) * MORE):
                c.world()
                for a in models:
                    c.m.stub[a] = lambda m: m.r[4]
                c.crowd()
                view, ring = R.randrange(2) if c.split else 0, i % 30 if i % 30 < 25 else R.randrange(25)
                ahead = [(c.r32(at) + 512 * (ring - 1) + R.randrange(512)) % c.lap for at in (0x1B8, 0x2A0)]
                if c.split and (c.r32(0x1B8) - c.r32(0x2A0)) % c.lap == 0:
                    c.w32(0x2A0, (c.r32(0x2A0) + 5120) % c.lap)     # both alike would not tell which view it was
                    ahead[1] = (ahead[1] + 5120) % c.lap
                slot, z = R.randrange(32, 136), ahead[view]
                c.enemy(slot, t, wild=i % 6 == 5, z=z)
                at = OBJECTS + 32 * slot
                if t == 0x1B:                       # the ring at which it wakes
                    c.obj(slot, state=ring + 1 + R.randint(-1, 2))
                c.m.wr(at, 0, 4)
                c.w32(0x400, view + 1)
                c.w32(0x800911AC, 0x80091640)       # where a termite's lightning is put
                c.m.poke(matrix, b"".join(v.to_bytes(2, "little") for v in (4096, 0, 0, 0, 4096, 0, 0, 0, 4096, 0)) + bytes(12))

                def see(m):
                    handler = m.u32(0x8007F664 + 4 * t)
                    if handler:
                        m.call(handler, G, at, ring + 1, 5)
                    if ring:
                        m.call(0x8005AF88, packets, at, matrix, packets, z // 512 * 512, G + 0x4FEC + z // 512 * 8, G)
                c.run(see, extra=(slot, ring, t))


def splits():
    with Enemies("caterpillar_split") as c:
        for i in range(60 * MORE):
            c.world()
            c.crowd()
            wanted = R.randrange(1, 5)
            for slot in R.sample(range(32, 136), 20):
                c.enemy(slot, pick(0x2B, 0x2C, 0x2C, 0x2C, 0x2D, 0x09), state=R.randrange(1, 5))
            c.run(0x8003CE00, G, wanted)


if __name__ == "__main__":
    for part in (steps, crowds, spawns, places, views, drawn, splits):
        if len(sys.argv) < 2 or part.__name__ in sys.argv[1:]:
            part()
