/* Module 2, private to ship.c and camera.c: what the header has no field for, and the original's 4.12 matrices. */
#ifndef N2O_GAME_SHIP_LOCAL_H
#define N2O_GAME_SHIP_LOCAL_H

#include "n2o/game/level.h"

/* spare[2][who]: fire buttons pressed too early. The original takes such a button out of its pad word, so that it counts
 * as pressed anew in the next step: a press during the cooldown is not lost.
 * spare[2][2 + who]: steps the light of a crash still lasts (type 45's own clock, an effect in the original). */
static inline int32_t *n2o_early_buttons(n2o_game *g, int who) { return &g->spare[2][who]; }
static inline int32_t *n2o_blast_left(n2o_game *g, int who) { return &g->spare[2][2 + who]; }
enum { N2O_BLAST_STEPS = 100 };

/* 4096 = 1, y down. As on the console every product is cut to whole numbers and to 16 bits. */
typedef struct { int16_t m[3][3]; } n2o_axes;

static inline int16_t n2o_short(int32_t v) { return (int16_t)(v < -0x8000 ? -0x8000 : v > 0x7FFF ? 0x7FFF : v); }

static inline void n2o_axes_turn(const n2o_axes *t, const int16_t v[3], int16_t out[3])
{
    int16_t r[3];
    for (int i = 0; i < 3; i++)
        r[i] = n2o_short((t->m[i][0] * v[0] + t->m[i][1] * v[1] + t->m[i][2] * v[2]) >> 12);
    for (int i = 0; i < 3; i++)
        out[i] = r[i];
}

static inline n2o_axes n2o_axes_mul(const n2o_axes *a, const n2o_axes *b)
{
    n2o_axes out;
    for (int c = 0; c < 3; c++) {
        int16_t v[3] = { b->m[0][c], b->m[1][c], b->m[2][c] };
        n2o_axes_turn(a, v, v);
        for (int i = 0; i < 3; i++)
            out.m[i][c] = v[i];
    }
    return out;
}

static inline int n2o_part(int a, int b) { return (a * b) >> 12; }

/* 80075EFC: about x, then y, then z. The order of the roundings is the library's. */
static inline n2o_axes n2o_axes_xyz(const n2o_tables *t, int x, int y, int z)
{
    const int sx = n2o_sin(t, x), cx = n2o_cos(t, x), sy = n2o_sin(t, y), cy = n2o_cos(t, y), sz = n2o_sin(t, z), cz = n2o_cos(t, z);
    const int cxsy = n2o_part(cx, sy), sxsy = n2o_part(sx, sy);
    return (n2o_axes){ {
        { (int16_t)n2o_part(cz, cy), (int16_t)-n2o_part(sz, cy), (int16_t)sy },
        { (int16_t)(n2o_part(cz, sxsy) + n2o_part(cx, sz)), (int16_t)(n2o_part(cx, cz) - n2o_part(sz, sxsy)), (int16_t)-n2o_part(cy, sx) },
        { (int16_t)(n2o_part(sx, sz) - n2o_part(cz, cxsy)), (int16_t)(n2o_part(sx, cz) + n2o_part(sz, cxsy)), (int16_t)n2o_part(cy, cx) } } };
}

/* 80075CFC with x = 0: about y, then z. */
static inline n2o_axes n2o_axes_yz(const n2o_tables *t, int y, int z)
{
    const int sy = n2o_sin(t, y), cy = n2o_cos(t, y), sz = n2o_sin(t, z), cz = n2o_cos(t, z);
    return (n2o_axes){ {
        { (int16_t)n2o_part(cz, cy), (int16_t)-sz, (int16_t)n2o_part(cz, sy) },
        { (int16_t)n2o_part(sz, cy), (int16_t)cz, (int16_t)n2o_part(sz, sy) },
        { (int16_t)-sy, 0, (int16_t)cy } } };
}

#endif
