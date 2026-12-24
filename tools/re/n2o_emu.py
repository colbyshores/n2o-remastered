#!/usr/bin/env python3
"""n2o_emu.py v1.00 -- runs single functions of N2O.EXE in a small R3000 + GTE interpreter.

    import n2o_emu
    m = n2o_emu.Machine("n2o")
    m.call(0x80021950, m.game)                 # returns v0; m.game is a zeroed game block
    m.u16(m.game + 0x198)

It answers "what does this function do to this state" without the whole game, and can produce
expected values for the port's differential tests. No hardware: a load or store outside RAM and
scratchpad raises. Calls into Sony's library run as they are when they are pure code (rotation
matrices, square root, atan2); replace anything else with m.stub[address] = lambda m: value.
GTE division is exact, not the console's table, so a projected coordinate may differ by one.
"""
import struct

import n2o_re

RAM, SPAD = 0x80000000, 0x1F800000
RETURN = 0xDEAD0000


def s32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v & 0x80000000 else v


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


class Machine:
    def __init__(self, section="n2o"):
        self.img = n2o_re.Image(section)
        self.ram, self.spad = bytearray(0x200000), bytearray(0x400)
        body = self.img.raw[0x800:0x800 + self.img.size]
        self.ram[self.img.load & 0x1FFFFF:(self.img.load & 0x1FFFFF) + len(body)] = body
        self.r, self.hi, self.lo = [0] * 32, 0, 0
        self.d, self.c = [0] * 32, [0] * 32              # GTE data and control registers
        self.stub, self.steps = {}, 0
        self.game = 0x8011B160
        self.r[28] = n2o_re.GP[section]

    # memory -------------------------------------------------------------------------------
    def at(self, a):
        a &= 0xFFFFFFFF
        if RAM <= a < RAM + 0x200000:
            return self.ram, a - RAM
        if SPAD <= a < SPAD + 0x400:
            return self.spad, a - SPAD
        raise MemoryError(f"{a:08X} at pc {self.pc:08X}")

    def rd(self, a, n):
        m, o = self.at(a)
        return int.from_bytes(m[o:o + n], "little")

    def wr(self, a, v, n):
        m, o = self.at(a)
        m[o:o + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, "little")

    def u8(self, a): return self.rd(a, 1)
    def u16(self, a): return self.rd(a, 2)
    def s16(self, a): return s16(self.rd(a, 2))
    def u32(self, a): return self.rd(a, 4)
    def s32(self, a): return s32(self.rd(a, 4))
    def poke(self, a, data): m, o = self.at(a); m[o:o + len(data)] = data

    # GTE ----------------------------------------------------------------------------------
    def matrix(self, base):
        v = [s16(self.c[base + i // 2] >> 16 * (i & 1)) for i in range(9)]
        return v[0:3], v[3:6], v[6:9]

    def vector(self, n):
        if n == 3:
            return [s16(self.d[9 + i]) for i in range(3)]
        return [s16(self.d[2 * n]), s16(self.d[2 * n] >> 16), s16(self.d[2 * n + 1])]

    def set_ir(self, mac, sf, lm):
        for i in range(3):
            v = mac[i] >> (12 * sf)
            self.d[25 + i] = v & 0xFFFFFFFF
            self.d[9 + i] = clamp(v, 0 if lm else -0x8000, 0x7FFF) & 0xFFFFFFFF

    def push_colour(self):
        self.d[20], self.d[21] = self.d[21], self.d[22]
        self.d[22] = sum(clamp(s32(self.d[25 + i]) >> 4, 0, 255) << 8 * i for i in range(3)) | self.d[6] & 0xFF000000

    def project(self, n, last):
        tr = [s32(self.c[5 + i]) for i in range(3)]
        v = self.vector(n)
        mac = [(tr[i] << 12) + sum(m * x for m, x in zip(row, v)) for i, row in enumerate(self.matrix(0))]
        self.set_ir(mac, 1, 0)
        z = clamp(mac[2] >> 12, 0, 0xFFFF)
        self.d[16], self.d[17], self.d[18], self.d[19] = self.d[17], self.d[18], self.d[19], z
        h = self.c[26] & 0xFFFF
        q = 0x1FFFF if h >= z * 2 else min(((h * 0x20000 // z) + 1) // 2, 0x1FFFF)
        x = (s32(self.c[24]) + s16(self.d[9]) * q) >> 16
        y = (s32(self.c[25]) + s16(self.d[10]) * q) >> 16
        self.d[12], self.d[13] = self.d[13], self.d[14]
        self.d[14] = clamp(x, -1024, 1023) & 0xFFFF | (clamp(y, -1024, 1023) & 0xFFFF) << 16
        if last:
            m0 = s32(self.c[28]) + s16(self.c[27]) * q
            self.d[24], self.d[8] = m0 & 0xFFFFFFFF, clamp(m0 >> 12, 0, 0x1000)

    def gte(self, w):
        op, sf, lm = w & 63, w >> 19 & 1, w >> 10 & 1
        ir0 = s16(self.d[8])
        if op in (0x01, 0x30):
            for n in range(1 if op == 1 else 3):
                self.project(n, n == (0 if op == 1 else 2))
        elif op == 0x12:
            m = self.matrix((0, 8, 16)[w >> 17 & 3])
            v = self.vector(w >> 15 & 3)
            cv = w >> 13 & 3
            t = [0, 0, 0] if cv == 3 else [s32(self.c[(5, 13, 21)[cv] + i]) for i in range(3)]
            self.set_ir([(t[i] << 12) + sum(a * b for a, b in zip(m[i], v)) for i in range(3)], sf, lm)
        elif op == 0x06:
            p = [(s16(self.d[12 + i]), s16(self.d[12 + i] >> 16)) for i in range(3)]
            self.d[24] = (p[0][0] * (p[1][1] - p[2][1]) + p[1][0] * (p[2][1] - p[0][1]) +
                          p[2][0] * (p[0][1] - p[1][1])) & 0xFFFFFFFF
        elif op in (0x2D, 0x2E):
            z = sum(self.d[17 if op == 0x2D else 16:20])
            m0 = z * s16(self.c[29 if op == 0x2D else 30])
            self.d[24], self.d[7] = m0 & 0xFFFFFFFF, clamp(m0 >> 12, 0, 0xFFFF)
        elif op == 0x3D:
            self.set_ir([ir0 * s16(self.d[9 + i]) for i in range(3)], sf, lm)
            self.push_colour()
        elif op == 0x3E:
            self.set_ir([(s32(self.d[25 + i]) << 12 * sf) + ir0 * s16(self.d[9 + i]) for i in range(3)], sf, lm)
            self.push_colour()
        elif op == 0x28:
            self.set_ir([s16(self.d[9 + i]) ** 2 for i in range(3)], sf, lm)
        elif op in (0x10, 0x11, 0x29):
            c = self.d[6]
            src = [(c >> 8 * i & 255) << 16 for i in range(3)] if op == 0x10 else \
                [s16(self.d[9 + i]) << 12 for i in range(3)] if op == 0x11 else \
                [(c >> 8 * i & 255) * s16(self.d[9 + i]) << 4 for i in range(3)]
            far = [s32(self.c[21 + i]) << 12 for i in range(3)]
            d = [clamp((far[i] - src[i]) >> 12, -0x8000, 0x7FFF) for i in range(3)]
            self.set_ir([src[i] + d[i] * ir0 for i in range(3)], sf, lm)
            self.push_colour()
        else:
            raise NotImplementedError(f"GTE {op:#x} at {self.pc:08X}")

    def mfc2(self, n):
        v = self.d[n]
        if n in (1, 3, 5, 8, 9, 10, 11):
            v = s16(v) & 0xFFFFFFFF
        elif n == 15:
            v = self.d[14]
        elif n in (28, 29):
            v = sum(clamp(s16(self.d[9 + i]) >> 7, 0, 31) << 5 * i for i in range(3))
        return v

    def mtc2(self, n, v):
        if n == 15:
            self.d[12], self.d[13], self.d[14] = self.d[13], self.d[14], v
        elif n == 30:
            x = v ^ (0xFFFFFFFF if v & 0x80000000 else 0)
            self.d[30], self.d[31] = v, 32 - x.bit_length()
        else:
            self.d[n] = v

    # CPU ----------------------------------------------------------------------------------
    def call(self, address, *args, limit=5_000_000):
        r = self.r
        r[29] = 0x801FFF00
        for i, v in enumerate(args):
            if i < 4:
                r[4 + i] = v & 0xFFFFFFFF
            else:
                self.wr(r[29] + 4 * i, v, 4)
        r[31], self.pc, nxt = RETURN, address, address + 4
        while self.pc != RETURN:
            if self.pc in self.stub:
                r[2] = (self.stub[self.pc](self) or 0) & 0xFFFFFFFF
                self.pc, nxt = r[31], r[31] + 4
                continue
            limit -= 1
            if limit < 0:
                raise TimeoutError(f"still running at {self.pc:08X}")
            w = self.rd(self.pc, 4)
            after = self.step(w, nxt)
            r[0] = 0
            self.pc, nxt = nxt, after
        return r[2]

    def step(self, w, nxt):
        """Executes w (nxt = address of the delay slot); returns the address after nxt."""
        r = self.r
        op, rs, rt, rd, sa, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31, w & 63
        imm, a, b = s16(w), r[rs], r[rt]
        flow = nxt + 4
        if op == 0:
            if fn == 0: r[rd] = b << sa & 0xFFFFFFFF
            elif fn == 2: r[rd] = b >> sa
            elif fn == 3: r[rd] = s32(b) >> sa & 0xFFFFFFFF
            elif fn == 4: r[rd] = b << (a & 31) & 0xFFFFFFFF
            elif fn == 6: r[rd] = b >> (a & 31)
            elif fn == 7: r[rd] = s32(b) >> (a & 31) & 0xFFFFFFFF
            elif fn == 8: flow = a
            elif fn == 9: r[rd], flow = nxt + 4, a
            elif fn == 16: r[rd] = self.hi
            elif fn == 17: self.hi = a
            elif fn == 18: r[rd] = self.lo
            elif fn == 19: self.lo = a
            elif fn in (24, 25):
                p = s32(a) * s32(b) if fn == 24 else a * b
                self.lo, self.hi = p & 0xFFFFFFFF, p >> 32 & 0xFFFFFFFF
            elif fn in (26, 27):
                x, y = (s32(a), s32(b)) if fn == 26 else (a, b)
                q = 0xFFFFFFFF if y == 0 else abs(x) // abs(y) * (1 if (x < 0) == (y < 0) else -1)
                self.lo, self.hi = q & 0xFFFFFFFF, (x if y == 0 else x - q * y) & 0xFFFFFFFF
            elif fn in (32, 33): r[rd] = a + b & 0xFFFFFFFF
            elif fn in (34, 35): r[rd] = a - b & 0xFFFFFFFF
            elif fn == 36: r[rd] = a & b
            elif fn == 37: r[rd] = a | b
            elif fn == 38: r[rd] = a ^ b
            elif fn == 39: r[rd] = ~(a | b) & 0xFFFFFFFF
            elif fn == 42: r[rd] = int(s32(a) < s32(b))
            elif fn == 43: r[rd] = int(a < b)
            else: raise NotImplementedError(f"special {fn} at {self.pc:08X}")
        elif op == 1:
            taken = s32(a) >= 0 if rt & 1 else s32(a) < 0
            if rt & 16: r[31] = nxt + 4
            if taken: flow = nxt + 4 * imm
        elif op in (2, 3):
            if op == 3: r[31] = nxt + 4
            flow = nxt & 0xF0000000 | (w & 0x3FFFFFF) << 2
        elif op in (4, 5, 6, 7):
            if (a == b, a != b, s32(a) <= 0, s32(a) > 0)[op - 4]: flow = nxt + 4 * imm
        elif op in (8, 9): r[rt] = a + imm & 0xFFFFFFFF
        elif op == 10: r[rt] = int(s32(a) < imm)
        elif op == 11: r[rt] = int(a < (imm & 0xFFFFFFFF))
        elif op == 12: r[rt] = a & w & 0xFFFF
        elif op == 13: r[rt] = a | w & 0xFFFF
        elif op == 14: r[rt] = a ^ w & 0xFFFF
        elif op == 15: r[rt] = (w & 0xFFFF) << 16
        elif op == 0x12:
            if rs == 0: r[rt] = self.mfc2(rd)
            elif rs == 2: r[rt] = self.c[rd]
            elif rs == 4: self.mtc2(rd, b)
            elif rs == 6: self.c[rd] = b
            else: self.gte(w)
        else:
            m = a + imm & 0xFFFFFFFF
            if op == 0x20: r[rt] = (self.rd(m, 1) ^ 0x80) - 0x80 & 0xFFFFFFFF
            elif op == 0x21: r[rt] = s16(self.rd(m, 2)) & 0xFFFFFFFF
            elif op == 0x23: r[rt] = self.rd(m, 4)
            elif op == 0x24: r[rt] = self.rd(m, 1)
            elif op == 0x25: r[rt] = self.rd(m, 2)
            elif op == 0x28: self.wr(m, b, 1)
            elif op == 0x29: self.wr(m, b, 2)
            elif op == 0x2B: self.wr(m, b, 4)
            elif op == 0x32: self.mtc2(rt, self.rd(m, 4))
            elif op == 0x3A: self.wr(m, self.mfc2(rt), 4)
            elif op in (0x22, 0x26, 0x2A, 0x2E):
                base, k = m & ~3, m & 3
                word = self.rd(base, 4)
                if op == 0x22: r[rt] = (word << 8 * (3 - k) | b & (1 << 8 * (3 - k)) - 1) & 0xFFFFFFFF
                elif op == 0x26: r[rt] = word >> 8 * k | b & ~(0xFFFFFFFF >> 8 * k) & 0xFFFFFFFF
                elif op == 0x2A: self.wr(base, word & ~((1 << 8 * (k + 1)) - 1) | b >> 8 * (3 - k), 4)
                else: self.wr(base, word & (1 << 8 * k) - 1 | b << 8 * k, 4)
            else:
                raise NotImplementedError(f"op {op:#x} at {self.pc:08X}")
        return flow


if __name__ == "__main__":                       # self-check: the game's random generator
    m = Machine()
    m.wr(m.game + 0x198, 1, 2)
    m.call(0x80021950, m.game)
    assert m.u16(m.game + 0x198) == 1509 + 41
    m.poke(0x80010000, struct.pack("<4h", 0, 0, 0, 0))
    m.call(0x80075EFC, 0x80010000, 0x80010010)
    assert [m.s16(0x80010010 + 2 * i) for i in range(9)] == [4096, 0, 0, 0, 4096, 0, 0, 0, 4096]
    print("ok")
