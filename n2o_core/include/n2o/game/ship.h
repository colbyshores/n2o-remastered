/* Module 2, ship. */
#ifndef N2O_GAME_SHIP_H
#define N2O_GAME_SHIP_H

#include "n2o/game/state.h"

typedef enum {                              /* actions, not buttons; module 7 maps the controller */
    N2O_ACT_LASER = 1 << 0, N2O_ACT_SPECIAL = 1 << 1, N2O_ACT_FIREWALL = 1 << 2, N2O_ACT_SHIELD = 1 << 3,
    N2O_ACT_SWAP = 1 << 4, N2O_ACT_JUMP = 1 << 5, N2O_ACT_BRAKE = 1 << 6, N2O_ACT_ZOOM_IN = 1 << 7,
    N2O_ACT_ZOOM_OUT = 1 << 8, N2O_ACT_LEFT = 1 << 9, N2O_ACT_RIGHT = 1 << 10
} n2o_action;
typedef struct n2o_input {
    int16_t steer;                          /* the original's stick x - 127: -127 left .. 128 right; 0 leaves it to LEFT and
                                               RIGHT, which turn at exactly `turn` lanes per step */
    uint16_t held, pressed;                 /* n2o_action; pressed: held now and not in the step before */
} n2o_input;

/* 80030108 for one step: zoom, speed, steering, jump, brake, position; fires through n2o_fire. */
void n2o_ship_step(n2o_game *g, int who, const n2o_input *in);

typedef enum { N2O_MISS, N2O_GRAZE, N2O_DIRECT } n2o_touch;
/* 80039BC0 for one ship. Writes only web_hit and graze_side. */
n2o_touch n2o_ship_touch(n2o_game *g, int who, const n2o_object *o);
/* 8003C8B8: crash, or nothing when shielded. `o` may be NULL. Takes the life through n2o_life_lost. */
void n2o_ship_hit(n2o_game *g, int who, const n2o_object *o);
void n2o_ship_grazed(n2o_game *g, int who, const n2o_object *o);                /* 800397EC */
void n2o_ship_wall(n2o_game *g, int who, bool right);                           /* 8002FFD8 */

/* 800608D4: both ships to the floor, ship 2 opposite, z 0. */
void n2o_ships_place(n2o_game *g);
/* 8003BD24, 80060484: lags, jump, timers and flags for a new level; `fly` bit 0 and 1: who takes part. */
/* With N2O_FLY_KEEP added, only what 80060484 resets between two levels: a shield in use and the lags stay. */
#define N2O_FLY_KEEP 4
void n2o_ships_reset(n2o_game *g, int fly);
int n2o_ship_brake_limit(int ship);         /* 80090448 */

#endif
