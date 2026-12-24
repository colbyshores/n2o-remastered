/* The library tables are mathematics, so they are worked out here in whole numbers (the same on every processor) and
 * checked against the disc by the differential tests. Only the game's own tables come from the pack. */
#include "n2o/game/tables.h"

#include <string.h>

#define ONE 31                              /* fraction bits of the sines below */

/* Sine and cosine of h / 8192 of a turn, h <= 1024. */
static void sin_cos(int h, int64_t *s, int64_t *c)
{
    const int64_t x = ((int64_t)h * 0x3243F6A8885A3) >> 29;         /* pi * 2^48 */
    const int64_t x2 = (x * x) >> ONE;
    int64_t term = x;
    *s = x;
    for (int k = 2; k <= 14; k += 2)
        *s += term = -((term * x2) >> ONE) / (k * (k + 1));
    term = *c = (int64_t)1 << ONE;
    for (int k = 1; k <= 13; k += 2)
        *c += term = -((term * x2) >> ONE) / (k * (k + 1));
}

static int16_t rounded(int64_t v) { return (int16_t)((v * 4096 + ((int64_t)1 << (ONE - 1))) >> ONE); }

static uint32_t whole_root(uint32_t v)
{
    uint32_t r = 0;
    for (uint32_t bit = 1u << 15; bit; bit >>= 1)
        if ((r | bit) * (r | bit) <= v)
            r |= bit;
    return r;
}

bool n2o_tables_init(n2o_tables *t, const n2o_pack *pack)
{
    int64_t s, c;
    memset(t, 0, sizeof *t);
    for (int i = 0; i <= 512; i++) {
        sin_cos(2 * i, &s, &c);
        t->sine[i] = rounded(s);
        t->sine[1024 - i] = rounded(c);
    }
    for (int i = 0; i <= 1024; i++) {
        t->sine[2048 - i] = t->sine[i];
        t->sine[2048 + i] = t->sine[(4096 - i) & 4095] = (int16_t)-t->sine[i];
    }
    /* The original's arctangents are those of (i + 3/8) / 1024, rounded. */
    int n = 0;
    sin_cos(1, &s, &c);
    for (int i = 0; i < 1024; i++) {
        while (s * 8192 <= c * (8 * i + 3)) {
            n++;
            sin_cos(2 * n + 1, &s, &c);
        }
        t->atan[i] = (uint16_t)n;
    }
    for (uint32_t i = 0; i < 192; i++)
        t->root[i] = (int16_t)whole_root((i + 64) << 18);

    uint32_t size = 0;
    const void *classes = pack ? n2o_pack_find(pack, "table/classes", &size) : NULL;
    t->classes = classes && size == 30 * 16 ? classes : NULL;
    return t->classes != NULL;
}

int n2o_atan2(const n2o_tables *t, int32_t x, int32_t y)
{
    const uint32_t ax = x < 0 ? 0u - (uint32_t)x : (uint32_t)x, ay = y < 0 ? 0u - (uint32_t)y : (uint32_t)y;
    int r = 512;
    if (ay < ax)
        r = 1024 - t->atan[(ay << 10) / ax];
    else if (ax < ay)
        r = t->atan[(ax << 10) / ay];
    if (y < 0)
        r = 2048 - r;
    return x < 0 ? 4096 - r : r;
}

int32_t n2o_sqrt(const n2o_tables *t, int32_t v)
{
    if (v <= 0)
        return 0;
    const int zeros = __builtin_clz((uint32_t)v) & ~1;
    const int32_t top = zeros >= 24 ? v << (zeros - 24) : v >> (24 - zeros);     /* 64 .. 255 */
    return (int32_t)(((uint32_t)t->root[top - 64] << ((31 - zeros) >> 1)) >> 12);
}
