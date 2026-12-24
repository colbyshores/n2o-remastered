"""Expected values for test_menu.c: the original's menu function (8006761C) run page by page with everything that draws
taken out, the score table, and the volume registers of its placed sounds."""
import random
import struct

import diff

PAGE, NEXT, BACK, FADE, READING, TAKING = 0x80090624, 0x80090628, 0x8009062C, 0x80090630, 0x80090634, 0x80090636
OT, PACKETS = 0x80140000, 0x80150000
# What draws, and which argument (a0-a3) it hands back as the place for the next packet.
DRAWS = {0x80062A28: 1, 0x80029744: 0, 0x800282E8: 3, 0x80061EC0: 0, 0x800624FC: 0, 0x8005FA04: 1, 0x80045214: 2, 0x800527B4: 1,
         0x8006CAB0: 2, 0x800619B8: 0, 0x80029694: 0}
QUIET = (0x8004C4E0, 0x8004C504, 0x800567AC, 0x80075CCC, 0x80075CFC, 0x80059DBC, 0x8004DE38, 0x800608F4, 0x80023678, 0x8006665C, 0x8006C30C)
SIGNS = {ord("^"): 0, ord("#"): 1, ord("@"): 2, ord("%"): 3}
UP, RIGHT, DOWN, LEFT, TRIANGLE, CIRCLE, CROSS, SQUARE = (1 << n for n in (4, 5, 6, 7, 12, 13, 14, 15))


class Menu:
    """One original with a cleared game block."""
    def __init__(self):
        self.m = m = diff.n2o_emu.Machine("n2o")
        self.g = m.game
        for address, argument in DRAWS.items():
            m.stub[address] = lambda m, a=argument: m.r[4 + a]
        for address in QUIET:
            m.stub[address] = lambda m: 0
        m.wr(0x8008E87C, self.g, 4)
        m.wr(0x8008E874, self.g, 4)
        self.before = 0

    def word(self, address, value=None):
        if value is not None:
            self.m.wr(address, value, 4)
        return self.m.s32(address)

    def step(self, page, pad):
        """One step of `page`, which stays open."""
        m = self.m
        m.wr(PAGE, page, 4)
        m.wr(self.g + 0x10, pad, 4)
        m.wr(self.g + 0x14, self.before, 4)
        m.call(0x8006761C, self.g, OT, PACKETS, 0)
        self.before = pad


def wheel():
    r, out = random.Random(3), []
    menu = Menu()
    held = 0
    for i in range(700):
        if r.random() < 0.04:
            held = r.choice((0, 0, UP, DOWN))
        menu.step(0, held)
        out.append((held, menu.m.u16(0x80091300), menu.word(0x800912FC), menu.word(0x8009123C)))
    return out


def fades():
    menu, out = Menu(), []
    menu.word(PAGE, 0x1D)
    menu.word(BACK, 2)
    menu.word(NEXT, 0x18)
    for _ in range(60):
        menu.m.call(0x8006761C, menu.g, OT, PACKETS, 0)
        out.append((menu.word(PAGE), menu.word(FADE)))
    return out


def codes():
    """(code, what it means, which switches it turned: bits of 311-317, levels opened)."""
    x, known = 10000, []
    for _ in range(42):
        x = x * 1509 + 41 & 0xFFFF
        known.append(x if x & 0xC000 else x + 0x8000)
    r, out = random.Random(4), []
    for code in known + [r.randrange(65536) for _ in range(20)]:
        menu = Menu()
        menu.word(0x800903C0, 1)
        menu.word(0x80091268, 1)            # as the page is left by the code before: a triangle counts
        for i in range(8):
            menu.step(0xF, (TRIANGLE, SQUARE, CIRCLE, CROSS)[code >> (14 - 2 * i) & 3])
            menu.step(0xF, 0)
        cheats = sum(menu.m.u8(menu.g + 0x311 + i) << i for i in range(7))
        out.append((code, menu.word(0x800913A8), cheats, menu.word(0x800903C0)))
    return out


def shown_codes():
    out = []
    for stage in range(2, 30):
        menu = Menu()
        menu.word(menu.g + 0x74, stage)
        menu.word(0x80091254, stage)
        menu.word(0x80091250, stage)
        menu.word(menu.g + 0x2FC, 0)
        menu.step(7, 0)
        text = [menu.m.u8(menu.g + 0x434 + 0x80 + i) for i in range(8)]
        out.append((stage, sum(SIGNS[c] << (14 - 2 * i) for i, c in enumerate(text))))
    return out


def exchange():
    """Counting out one level's bonus: a row per case, then a row per step with what the original now has."""
    r, out = random.Random(5), []
    for case in range(24):
        menu = Menu()
        g = menu.g
        coins, skip, kill = r.choice((0, 5, 30, 31, 64, 95)), 5000 * r.choice((0, 0, 1)), 500 * r.choice((0, 1, 5))
        buy = r.randrange(coins // 30 + 1)
        menu.word(g + 0x1E4, coins)
        menu.word(g + 0x2EC, skip)
        menu.word(g + 0x388, kill)
        menu.m.wr(g + 0x1F4, 3, 1)
        menu.m.wr(READING, 1, 2)
        menu.m.wr(TAKING, 1, 2)
        menu.word(0x80091340, buy | 0x400)
        menu.word(0x80091348, 0)
        menu.m.stub[0x80027C04] = lambda m: 0           # extra lives
        out.append((-1, coins, skip, kill, buy, 0))
        for _ in range(900):
            menu.step(0xB, 0)
            state = menu.word(0x80091340)
            out.append((state & 0x1FF, menu.word(g + 0x1E4), menu.word(g + 0x2EC), menu.word(g + 0x388),
                        menu.m.u8(g + 0x80 + 0x32), menu.word(g + 0x1E0)))
            if state & 0x800:
                break
        else:
            raise SystemExit("the exchange did not end")
    return out


def scores():
    """The table 80090528 after each of a run of scores: score, place, then the eight scores."""
    menu, r, out = Menu(), random.Random(6), []
    for _ in range(60):
        score = r.choice((r.randrange(12000), r.randrange(300000), 1000, 5000, 0))
        menu.m.call(0x80064590, 0, score)
        place = menu.m.u16(0x8009137E)
        out.append((score, place, *(menu.word(0x80090528 + 8 * i) for i in range(8))))
    return out


def ranks():
    menu, out = Menu(), []
    seen = []
    menu.m.stub[0x800567AC] = lambda m: seen.append((m.r[6], m.rd(m.r[29] + 16, 4))) or 0
    names = {}
    for i in range(14):                                 # the labels' pointers stand in for the texts, 301 to 314
        menu.word(0x80090568 + 8 * i + 4, 301 + i)
        names[i] = menu.word(0x80090568 + 8 * i)
    for base in range(0, 14, 4):
        for i in range(8):
            menu.word(0x80090528 + 8 * i, max(0, names[min(13, base + i // 2)] - (i & 1)))
        menu.m.call(0x800618BC, menu.g)
    return seen


def kills():
    r, out = random.Random(7), []
    for _ in range(30):
        menu = Menu()
        menu.m.wr(READING, 1, 2)
        menu.m.wr(TAKING, 1, 2)
        menu.word(0x80090D94, 9)
        row = []
        for i in range(21):
            shot = r.choice((0, 0, r.randrange(60)))
            chain = min(shot, r.randrange(12))
            menu.m.wr(0x8008F5A0 + 2 * i, shot, 1)
            menu.m.wr(0x8008F5A1 + 2 * i, chain, 1)
            row += [shot | chain << 8]
        menu.step(0x15, 0)
        out.append((*row, menu.word(menu.g + 0x388)))
    return out


def names():
    """Writing a name: pad, then cursor, letters and the name as a word."""
    r, out = random.Random(8), []
    menu = Menu()
    g, m = menu.g, menu.m
    for i in range(500):
        if i % 100 == 0:
            m.wr(0x8009137C, 0, 2)
            m.wr(0x8009137E, 2, 2)
            m.wr(0x80091380, 0, 4)
            menu.word(0x8009138C, 0)
        menu.word(g + 0x394, 1)
        pad = r.choice((UP, DOWN, LEFT, RIGHT, UP, DOWN, LEFT, RIGHT, CROSS, CROSS))
        m.wr(PAGE, 0x17, 4)
        m.call(0x80064A50, g, PACKETS, OT, 0, pad)
        out.append((i % 100 == 0, pad, menu.word(0x8009138C), m.u16(0x8009137C), menu.word(0x80091380), menu.word(PAGE) == 0x1D))
    return out


def sounds():
    """Registers of placed sounds: how, option, z ahead, screen x, soft, then left and right."""
    r, out = random.Random(9), []
    menu = Menu()
    g, m = menu.g, menu.m
    for address in (0x8004BFD4, 0x8007BC7C, 0x8007B7DC, 0x8007BE3C, 0x8007C40C):
        m.stub[address] = lambda m: 0
    m.wr(g + 0x1C8, 256 * 512, 4)
    m.wr(g + 0x1CC, -256 * 256, 4)
    m.wr(g + 0x3D0, 368, 4)
    thing = g + 0x252C + 32 * 40
    for i in range(400):
        option, x = r.randrange(32), r.randrange(-60, 430)
        camera, ahead = r.randrange(256 * 512), r.choice((r.randrange(-3000, 16000), r.randrange(14000, 14600)))
        z, soft = (camera + ahead) % (256 * 512), 0x200 * (r.random() < 0.3)
        m.wr(0x8008E886, option, 2)
        m.wr(0x8008F78C, option * 0x3FFF >> 5, 4)
        m.wr(0x8008F6B0, 1, 4)              # Dolby, which turns no phase in these
        m.wr(g + 0x1D0, camera, 4)
        m.wr(thing + 0x14, z, 4)
        m.wr(thing + 0x1C, x & 0xFFFF, 2)
        m.wr(0x8008F968, 0, 4)
        how = i % 4
        if how < 2:
            m.call(0x8004DB58, g, 0x20 | soft, thing, how)
        elif how == 2:
            m.call(0x8004C6AC, g, 0x20 | soft, z)
        else:
            m.call(0x8004D9D0, g, 5, thing)
        out.append((how, option, camera, z, x, soft, m.s16(0x8008F968), m.s16(0x8008F96A)))
    return out


def main():
    for name in ("wheel", "fades", "codes", "shown_codes", "exchange", "scores", "ranks", "kills", "names", "sounds"):
        diff.rows(f"menu_{name}", globals()[name]())
        print(f"menu_{name} done", flush=True)
    import sys
    sys.path[:0] = [str(diff.ROOT / "tools" / "assets"), str(diff.ROOT / "tools" / "trm")]
    import n2o_text
    (diff.OUT / "menu_text.bin").write_bytes(n2o_text.build((diff.BIN / "ELANG.TXT").read_bytes()))


if __name__ == "__main__":
    main()
