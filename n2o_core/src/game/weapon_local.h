/* Module 3, private to weapon.c, shot.c and firewall.c. */
#ifndef N2O_GAME_WEAPON_LOCAL_H
#define N2O_GAME_WEAPON_LOCAL_H

#include "n2o/game/events.h"
#include "n2o/game/weapon.h"

/* `sub` of a shot: bit 0 its owner. Beam and firewall: bit 1, a boss stopped it. Homing: bits 1-2 its number, bit 3 it
 * has hit, bits 4-7 how long ago. Lightning counts its jumps by 2 above bit 0. */
enum { SHOT_OWNER = 1, SHOT_SPENT = 2, SHOT_NUMBER = 6, SHOT_HAS_HIT = 8 };

/* spare[3][0..3]: the slot each homing number flies at, 0 = none (@8008EEE8, four pointers). Two shots with the same
 * number share it, as in the original. */
static inline int32_t *n2o_homing_slot(n2o_game *g, const n2o_object *shot) { return &g->spare[3][(shot->sub & SHOT_NUMBER) >> 1]; }

void n2o_firewall_step(n2o_game *g, n2o_object *o);

#endif
