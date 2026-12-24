"""Expected values for test_weapon.c. N2O_DIFF_SCALE=20 python3 n2o_core/tests/game/gen_weapon.py makes a larger sample,
which run.sh then uses until something it depends on changes."""
import os
import sys

import diff

G, OBJ = diff.GAME, diff.OBJECTS
SCALE = int(os.environ.get("N2O_DIFF_SCALE", "1"))
SOUNDS = (0x8004C110, 0x8004C504, 0x8004DB58, 0x8004C6AC)
KILL, SPLIT = 0x8003CF7C, 0x8003CE00
STEPS = 0x8008B534                              # 80033690's jump table, type 1 first
SHOTS = (0x42, 0x43, 0x48, 0x4A, 0x51, 0x5A, 0x5E, 0x66, 0x6B, 0x74)
TARGETS = (0x05, 0x07, 0x09, 0x0B, 0x0C, 0x13, 0x17, 0x1B, 0x1C, 0x1D, 0x23, 0x24, 0x25, 0x27, 0x28, 0x2B, 0x2C, 0x31, 0x32, 0x33, 0x37, 0x3A)


def killed(m):
    """Stands for object_killed: a boss loses health, anything else is gone. The test does the same."""
    o = m.r[5]
    if m.u8(o + 14) and m.u8(o + 15) > 1:
        m.wr(o + 15, m.u8(o + 15) - 1, 1)
    else:
        m.wr(o + 6, 0, 2)
    return 0


def start(c):
    r = c.rng
    c.fresh(c.count // 9 * 7 % 30)              # a few cases in a row on each tube: their files stay small
    c.w32(0x8008E874, G)                        # set by main
    c.w32(0x8008E87C, G)
    c.w32(0x8008EED8, c.r32(0x1C8))             # set by the loop over all objects, like the three widths below
    c.stub(*SOUNDS, SPLIT)
    c.stub(KILL, value=killed)
    c.w32(0x78, r.choice((0, 35, 70, 128, r.randrange(200))))
    c.w32(0x7C, r.choice((0, 70, 128, r.randrange(140))))
    c.w16(0x194, r.getrandbits(16))
    c.w32(0x2CC, r.getrandbits(32))
    c.w16(0x8008EEC4, r.randrange(2))           # 32 bits in the original, only the low half ever changes
    c.w16(0x8008EEE4, r.getrandbits(8))
    c.w32(0x80091198, r.getrandbits(8))
    for i in range(4):
        c.w32(0x8008EEE8 + 4 * i, r.choice((0, OBJ + 32 * r.randrange(2, 150))))
    width = 990000 // c.r32(0x18C)              # as widths_update, which the loader does not call
    if r.random() < 0.15:
        width = r.choice((60, 255, 256, 400))
    c.w16(0x192, width)
    for at, v in ((0x8008EEDC, width), (0x8008EEDE, width + (width >> 1)), (0x8008EEE0, width << 2)):
        c.w16(at, v & 0xFFFF)


def fill(c, share):
    """Rubbish in the pool; not in the slots of sparks and laser flashes, which are never taken in the port, and no light of a
    firefly (30): the firewall frees one, but here it is an event."""
    c.pool(share, last=135, types=[t for t in range(1, 0x76) if t != 0x30])
    for i in range(2, 150):                     # in the game a free slot can never be hit
        flags = c.m.u16(OBJ + 32 * i + 6)
        if i >= 136 or not flags & 0x10:
            c.obj(i, flags=0 if i >= 136 else flags & ~0x60)


# How far behind and ahead of itself each kind looks, after its move in the step.
REACH = {3: (0, 700), 4: (0, 700), 0x42: (-250, 6500), 0x43: (-6000, 700), 0x48: (-600, 900), 0x4A: (-1600, 2500), 0x51: (-2400, 600),
         0x5A: (-1600, 600), 0x5E: (-1600, 600), 0x66: (-500, 500), 0x6B: (-50, 550), 0x74: (-50, 350)}


def near(c, z, lane, count, reach, aside=900):
    """Things to hit about a place."""
    r, lap = c.rng, c.r32(0x1C8)
    for _ in range(count):
        c.obj(r.randrange(22, 136), type=r.choice(TARGETS), z=(z + r.randint(*reach)) % lap, lane=(lane + r.randint(-aside, aside)) % 4096,
              flags=r.choice((0x830, 0x83B, 0x870, 0x850, 0x810, 0x810, 0x1013, 0)), boss=r.random() < 0.15, health=r.randrange(4),
              sub=r.choice((0, 0, 0xFF, r.getrandbits(8))))


def shot(c, kind):
    """The one shot of the case; returns its slot."""
    r, lap = c.rng, c.r32(0x1C8)
    slot = r.randrange(2, 22) if kind in (3, 4) else r.randrange(22, 136)
    z, lane = r.choice((r.randrange(lap), lap - 1, 0, r.randrange(300))), r.choice((r.randrange(4096), 0, 4095, r.randrange(65536)))
    timer, state, sub = r.randrange(200), 0, r.randrange(2)
    model = 0
    if kind in (3, 4):
        timer = r.choice((80, 1, 0, r.randrange(80)))
    elif kind == 0x42:
        timer, state, sub, model = r.randrange(7), r.randrange(8), sub + 2 * r.randrange(3), r.choice((60, 61, 64, 65, 65, 66))
    elif kind == 0x4A:
        timer, state = r.randrange(7), r.choice((64, -64))
    elif kind == 0x43:
        state = r.getrandbits(16)
    elif kind == 0x51:
        sub += 2 * (r.random() < 0.2)
    elif kind == 0x5A:
        timer = r.choice((r.randrange(24), r.randrange(180), 172, 173, 19, 20, 21))
        hit = r.random() < 0.3
        state = r.randrange(7) | (r.randrange(16) | 0x10 * hit) << 8
        sub += 2 * r.randrange(4) + (8 | 16 * r.randrange(16)) * hit
    elif kind == 0x6B:
        state = r.choice((0, -45, 45))
    elif kind == 0x74:
        timer, state = -145 * r.randrange(74), r.choice((60, -60))
    elif kind == 0x48:
        timer = r.choice((0, 110, 120, 130, r.randrange(3000)))
        sub += 2 * (r.random() < 0.2)
    if kind == 0x74:
        z = c.m.s32(OBJ + 32 * (sub & 1) + 20)  # it takes the place of its ship
    near(c, z, lane, r.choice((0, 3, 25, 60)), REACH[kind], r.choice((250, 900)))
    c.obj(slot, type=kind, z=z, lane=lane, timer=timer, state=state, sub=sub, model=model, boss=0,
          flags=r.choice((0x10, 0x13)) if kind == 0x5A else 0x1B if kind in (0x4A, 0x6B) else 0x11 if kind in (3, 4) else 0x10)
    if kind == 0x5A and r.random() < 0.6:       # a target it can follow
        prey = r.randrange(32, 136)
        if prey != slot:
            c.obj(prey, type=0x0C, flags=0x83B, z=(z + r.choice((r.randrange(13000), 12288, 12289))) % lap,
                  lane=(lane + r.choice((r.randrange(-60, 60), 2048, r.randrange(4096)))) % 4096)
            c.w32(0x8008EEE8 + 2 * (sub & 6), OBJ + 32 * prey)
    return slot


def one_step():
    steps = {3: 0x800311E4, 4: 0x800311E4, 0x42: 0x80031744, 0x43: 0x8003145C, 0x4A: 0x8003130C, 0x51: 0x800318D0, 0x5A: 0x80031BF8,
             0x5E: 0x80031A04, 0x66: 0x80031B38, 0x74: 0x80031118, 0x48: 0x80033690, 0x6B: 0x80033690}
    only = os.environ.get("N2O_DIFF_SHOT")      # one kind, in hexadecimal
    for kind, address in steps.items():
        if only and kind != int(only, 16):
            continue
        with diff.Cases(f"shot_{kind:02x}") as c:
            for i in range((40 if kind == 0x66 else 260) * SCALE):
                start(c)
                fill(c, c.rng.choice((0.0, 0.2, 0.7)))
                slot = shot(c, kind)
                o = OBJ + 32 * slot
                if address == 0x80033690:
                    c.stub(0x800333E4)
                    c.w16(0x278, 0)
                    for t in range(1, 0x76):    # everything else in the pool stands still
                        if t != kind:
                            c.m.wr(STEPS + 4 * (t - 1), 0x80034BB8, 4)
                    c.w32(0x328, 5000)
                    for n in range(150):        # and no second one of the kind
                        if n != slot and c.m.u8(OBJ + 32 * n + 4) == kind:
                            c.obj(n, type=0x23)
                    c.run(address, G, 0, extra=(slot,))
                elif kind in (3, 4):
                    c.run(address, o, G, 0, kind - 3, extra=(slot,))
                elif kind == 0x74:
                    c.run(address, o, G, c.m.u16(0x8008EEDE), extra=(slot,))
                elif kind == 0x66:
                    c.run(address, o, 0, extra=(slot,))
                else:
                    c.run(address, o, G, 0, extra=(slot,))


def firing():
    def no_muzzle_first(m):
        """object_alloc, but lightning's muzzle flash gets no slot: it would move the six pieces on by one."""
        if m.r[31] == 0x8002FED0:
            return 0
        for i in range(m.r[5]):
            if not m.u16(m.r[4] + 32 * i + 6) & 0x10:
                return m.r[4] + 32 * i
        return 0
    with diff.Cases("special_fire") as c:
        for i in range(270 * SCALE):
            start(c)
            c.stub(0x8002D4F0, value=no_muzzle_first)
            fill(c, c.rng.choice((0.0, 0.5, 0.9, 0.97, 1.0)))
            who = i // 9 % 2
            lap = c.r32(0x1C8)
            c.obj(who, type=who + 1, flags=0x10, z=c.rng.choice((c.rng.randrange(lap), lap - 1, lap - 300)), lane=c.rng.randrange(4096))
            c.w8(0x80 + 128 * who + 0x34, i % 9)
            c.w8(0x80 + 128 * who + 0x33, 50)
            c.w8(0x80 + 128 * who + 0x17, 0)
            c.run(0x8002FA80, G, i % 9, who, 3)
    with diff.Cases("laser_fire") as c:
        for i in range(60 * SCALE):
            start(c)
            fill(c, c.rng.choice((0.3, 0.9, 1.0)))
            who = i % 2
            c.obj(who, type=who + 1, flags=c.rng.choice((0x10, 0x10, 0x10, 0)))
            c.run((0x8002F968, 0x8002F9F4)[who], OBJ, 0, (1, 26)[who])


def hitting():
    for name, address in (("hit_laser", 0x80030E94), ("hit_special", 0x80030FB0)):
        with diff.Cases(name) as c:
            for i in range(400 * SCALE):
                r = c.rng
                start(c)
                fill(c, r.choice((0.0, 0.3)))
                z, lane = r.randrange(c.r32(0x1C8)), r.choice((r.randrange(4096), r.randrange(65536), 0, 40000))
                near(c, z, lane, 40, (-1200, 1200) if i % 2 else (-7000, 7000))
                c.obj(5, z=z, lane=lane)
                half, mask = r.choice((193, 290, 772, 1500, 0, 1)), r.choice((0x20, 0x60))
                if name == "hit_laser":         # no wall is so short that its half width could reach 2048
                    c.run(address, OBJ + 160, OBJ + 1024, 104, half, mask)
                else:
                    half = r.choice((half, 3088)) | r.choice((0, 0x320, 0x4B0, 0xC80)) << 16
                    c.run(address, OBJ + 160, OBJ + 1024, 104, half, mask, r.randrange(2))


def stock():
    with diff.Cases("weapon_give") as c:
        for i in range(400 * SCALE):
            r = c.rng
            c.fresh()
            c.stub(0x8004C3DC)
            who, weapon, disc = i % 2, r.randrange(9), i % 4 < 2
            at = 0x80 + 128 * who
            c.w8(at + 0x1E, r.randrange(5))
            for k, v in ((0x33, r.choice((0, 0, 1, r.randrange(100), 98))), (0x34, r.randrange(9)), (0x35, r.choice((0, 0, r.randrange(100)))),
                         (0x36, r.randrange(9))):
                c.w8(at + k, v)
            c.obj(40, type=0x66 if disc else 0x25, sub=weapon)
            if disc:
                c.run(0x80039D94, OBJ + 1280, G + at, extra=(who, 5, 1))
            else:
                c.run(0x8003B784, G, OBJ + 1280, who, extra=(who, weapon, 0))


for part in (one_step, firing, hitting, stock):
    if len(sys.argv) < 2 or part.__name__ in sys.argv[1:]:     # names of parts: only those
        part()
