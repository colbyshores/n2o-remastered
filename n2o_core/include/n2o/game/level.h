/* Module 1, base. A tube as the game uses it: parsed once here, meshed by tube.c, flown by everybody.
 * Everything in n2o_level is fixed after loading. What moves during play is in n2o_game. */
#ifndef N2O_GAME_LEVEL_H
#define N2O_GAME_LEVEL_H

#include "n2o/game/state.h"
#include "n2o/game/tables.h"
#include "n2o/math.h"

#define N2O_SEGMENTS_MAX 256
#define N2O_SEGMENT 512                     /* length of a segment */
#define N2O_LEVELS 30                       /* blocks in the archive: tubes 0-14, their bonus versions 15-29 */

typedef struct {
    int8_t turn_x, turn_y;                  /* 1/4096 turn; positive bends up, right. Already divided by difficulty */
    int8_t roll;                            /* doubled when used */
    uint8_t scale;                          /* 128 = 1; 0 also means 1 */
    uint8_t shapes;                         /* low 4 bits: this ring's cross-section; high 4 bits: the next ring's */
    uint8_t unused[3];
} n2o_segment;

typedef enum { N2O_PANEL_BRIGHT = 0x01, N2O_PANEL_OPEN = 0x80 } n2o_panel_flags;
typedef struct {
    uint8_t color[3];                       /* of ring k at point i, not of the panel */
    uint8_t flags;                          /* n2o_panel_flags; BRIGHT: never faded */
    uint8_t tile;                           /* 224-255 are animated, see n2o_tile_now */
    uint8_t flip;                           /* bit 0 left-right, bit 1 near-far */
    uint8_t unused[2];
} n2o_panel;

typedef struct n2o_level {
    int number;                             /* block in the archive, 0-29 */
    bool reversed;
    n2o_difficulty difficulty;
    int segments;                           /* 192 or 256 */
    int32_t perimeter;                      /* length of shape 0 as loaded */
    int32_t floor_lane;                     /* lowest point of shape 0: where ship 1 starts */
    n2o_segment segment[N2O_SEGMENTS_MAX];
    n2o_panel panel[N2O_SEGMENTS_MAX][16];  /* [k][i] lies between rings k and k + 1, points i and i + 1 */
    int16_t shape[16][16][2];               /* cross-sections as loaded: x right, y DOWN */
    n2o_ring ring[16];
    n2o_frame frame[N2O_SEGMENTS_MAX + 2];  /* ring frames, then the next lap's first two; world axes, y up */
    n2o_mat34 lap;                          /* carries a whole lap onto the next one */
} n2o_level;

/* What outlives a step and is shared by every copy of a game: the disc's tables and the tube. About 60 KB;
 * keep it in static memory. Only n2o_data_init and n2o_level_load write it. */
typedef struct n2o_data {
    const n2o_pack *pack;
    n2o_tables tables;
    n2o_level level;
} n2o_data;

/* `pack` may be NULL (tests). False when the pack lacks a table; what was found is usable. */
bool n2o_data_init(n2o_data *d, const n2o_pack *pack);

/* 80022E68. `block` is a decompressed level block (pack "level/NN"), `number` its place in the archive.
 * False if it is malformed. */
bool n2o_level_parse(n2o_level *l, const n2o_tables *t, const uint8_t *block, uint32_t size, int number, bool reversed,
                     n2o_difficulty difficulty);
/* 80023678 and 80023684: ask for a stage, load it between steps. n2o_level_run_request returns true when a level
 * was loaded and reset. Bonus and difficulty are those in the game. */
void n2o_level_request(n2o_game *g, int stage);
bool n2o_level_run_request(n2o_game *g);
/* 800234E8 and 80033608. Sets stage, bonus and difficulty, loads tube `stage % 15` (reversed for odd laps, the bonus
 * version when bonus is 1 or 2) and puts ships and cameras at z 0. Always loads again, unlike the original, so a
 * new difficulty takes effect and a moving tube starts afresh. False: the pack has no such level. */
bool n2o_level_load(n2o_game *g, int stage, int bonus, n2o_difficulty difficulty);
/* 80021980. Clears slots 2-149, lays the eggs, seeds the level's random stream, resets speeds and counts. */
void n2o_level_reset(n2o_game *g);
/* 8006011C, called by the above and again when play begins (80060208): drill clock, wave clock, bonus-stage timers. */
void n2o_wave_reset(n2o_game *g);
/* The start of 80033690: moving tubes and animated tiles, one step. The rules call it first in each step. */
void n2o_level_animate(n2o_game *g);
/* 80033608: the animations at their start. */
void n2o_level_animate_reset(n2o_game *g);
/* 8003BB4C: ship_width, hit_width and both ships' `turn`, from the perimeter. Also after a change of ship. */
void n2o_widths_update(n2o_game *g);

/* The tile whose picture an animated panel shows now; `phase` is g->tile_phase. */
static inline int n2o_tile_now(int tile, int phase) { return tile < 224 ? tile : (tile & ~3) | ((tile + phase) & 3); }

#endif
