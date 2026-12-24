/* Module 1, base. Whole-number maths exactly as the original's library did it, and the tables that come
 * from the player's disc. Angles: 4096 = one turn. */
#ifndef N2O_GAME_TABLES_H
#define N2O_GAME_TABLES_H

#include "n2o/pack.h"

typedef struct n2o_tables {
    int16_t sine[4096];                     /* 80085D9C: 4096 = 1.0. Computed, equal to the original's */
    uint16_t atan[1024];                    /* 800834E0: angle of i / 1024 */
    int16_t root[192];                      /* 80085C1C: square roots of 64/64 to 255/64 */
    const uint8_t (*classes)[16];           /* pack "table/classes", 8008EFC0: insect classes, [30 stages][16]; NULL without a pack */
} n2o_tables;

/* The computed tables always; the disc's only when `pack` holds them. False if one is missing. */
bool n2o_tables_init(n2o_tables *t, const n2o_pack *pack);

static inline int n2o_sin(const n2o_tables *t, int angle) { return t->sine[angle & 4095]; }               /* 800566D4 */
static inline int n2o_cos(const n2o_tables *t, int angle) { return t->sine[(angle + 1024) & 4095]; }
int n2o_atan2(const n2o_tables *t, int32_t x, int32_t y);   /* 8005670C: 0 .. 4096, 0 = towards +y, 1024 = towards +x */
int32_t n2o_sqrt(const n2o_tables *t, int32_t v);           /* 80075B9C: v >= 0; about 1% low at worst */

#endif
