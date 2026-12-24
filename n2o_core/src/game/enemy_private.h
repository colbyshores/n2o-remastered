/* Module 4, enemies: what its own files share. Everybody else uses n2o/game/enemy.h.
 *
 *  spawn.c          what an egg becomes, and where things appear
 *  enemy.c          one step of every type: the list, then shots, hazards and what is left of the dead
 *  enemy_walk.c     beetles, scorpion, mosquito, tarantula, fly, termite, wood louse, cocoon, widow
 *  enemy_fly.c      butterfly, wasp, firefly, ladybug, ants, caterpillar, Colorado beetle, last boss
 *  recycle.c        what the original did only while drawing: shooting, waking up, coming round again
 *
 * Differences from the original that hold everywhere here:
 *  - A step is single; every `<< step` of the original is gone.
 *  - Things that only show something are events and take no slot, so they never fail for want of one.
 *  - A new object starts with every field clear. The original left old values in the fields it did not set. */
#ifndef N2O_GAME_ENEMY_PRIVATE_H
#define N2O_GAME_ENEMY_PRIVATE_H

#include "n2o/game/enemy.h"
#include "n2o/game/events.h"
#include "n2o/game/level.h"
#include "n2o/game/rules.h"

/* A cleared object of `type` at `from`'s place, or NULL when the pool is full. Write the pool as N2O_POOL_... */
n2o_object *n2o_enemy_new(n2o_game *g, int first, int count, int type, int model, int flags, const n2o_object *from);

/* 0 or 1: the ship nearer around the wall, as the homing insects choose. */
int n2o_enemy_target(const n2o_game *g, int lane);
/* The test before a shot: a ship close enough around the wall. */
bool n2o_enemy_in_sights(const n2o_game *g, int lane);

/* The step of one type. Those that return a value count as alive only when it is true. */
void n2o_beetle_step(n2o_game *g, n2o_object *o);
void n2o_scorpion_step(n2o_game *g, n2o_object *o);
void n2o_mosquito_step(n2o_game *g, n2o_object *o, int larvae_now, int larvae_before);
void n2o_tarantula_step(n2o_game *g, n2o_object *o);
void n2o_fly_step(n2o_game *g, n2o_object *o);
void n2o_termite_step(n2o_game *g, n2o_object *o);
void n2o_louse_step(n2o_game *g, n2o_object *o);
void n2o_louse_ball_step(n2o_game *g, n2o_object *o);
void n2o_cocoon_step(n2o_game *g, n2o_object *o);
void n2o_widow_step(n2o_game *g, n2o_object *o);

void n2o_butterfly_fly_step(n2o_game *g, n2o_object *o);
void n2o_butterfly_wall_step(n2o_game *g, n2o_object *o);
void n2o_wasp_step(n2o_game *g, n2o_object *o);
void n2o_firefly_wall_step(n2o_game *g, n2o_object *o);
void n2o_firefly_fly_step(n2o_game *g, n2o_object *o);
void n2o_ladybug_step(n2o_game *g, n2o_object *o);
bool n2o_ant_step(n2o_game *g, n2o_object *o);
void n2o_caterpillar_step(n2o_game *g, n2o_object *o, int steps);
void n2o_colorado_step(n2o_game *g, n2o_object *o);
void n2o_last_boss_step(n2o_game *g, n2o_object *o);

static inline void n2o_move_z(const n2o_game *g, n2o_object *o, int32_t by) { o->z = n2o_wrap(g, o->z + by); }
static inline void n2o_move_lane(n2o_object *o, int by) { o->lane = (uint16_t)(o->lane + by); }
static inline int n2o_limit(int v, int most) { return v < -most ? -most : v > most ? most : v; }
/* The original's shift of a signed sine: rounds down, then moves a negative result up by one. */
static inline int n2o_shift_in(int v, int by)
{
    v >>= by;
    return v < 0 ? v + 1 : v;
}
static inline int n2o_sine(const n2o_game *g, int angle) { return n2o_sin(&g->data->tables, angle); }
static inline int n2o_cosine(const n2o_game *g, int angle) { return n2o_cos(&g->data->tables, angle); }
static inline bool n2o_ship_there(const n2o_game *g, int who) { return n2o_object_active(&g->objects[who]); }

#endif
