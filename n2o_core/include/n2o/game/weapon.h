/* Module 3, weapons. */
#ifndef N2O_GAME_WEAPON_H
#define N2O_GAME_WEAPON_H

#include "n2o/game/state.h"

typedef enum {
    N2O_W_LIGHTNING, N2O_W_ZIGZAG, N2O_W_CHAIN, N2O_W_BEAM, N2O_W_HOMING, N2O_W_DISC, N2O_W_FAN, N2O_W_ORBIT, N2O_W_ORBIT_RARE,
    N2O_WEAPONS
} n2o_weapon;

typedef enum { N2O_FIRE_LASER, N2O_FIRE_SPECIAL, N2O_FIRE_WALL, N2O_FIRE_SHIELD, N2O_FIRE_SWAP } n2o_trigger;
/* 8002F968, 8002F9F4, 8002FA80 and the firing parts of 80030108: stock, cooldown, shots, sounds. The ship has already
 * decided that the button counts (press, or the laser's repeat). True: it fired. */
bool n2o_fire(n2o_game *g, int who, n2o_trigger t);
/* One step of a weapon's object; false: not a weapon type. */
bool n2o_shot_step(n2o_game *g, n2o_object *o);
/* The stock part of 8003B784: a crate or a disc. */
void n2o_weapon_give(n2o_game *g, int who, int weapon, int shots);
int n2o_weapon_shots(int ship, int weapon);             /* 8008F4AC, half as much again for the Speedcore */
/* 8003C8B8, 8003BD24: stock back to nothing. */
void n2o_weapon_reset(n2o_game *g, int who);
/* Changes a stock from outside: shields and firewalls bought or found. */
void n2o_stock_add(n2o_game *g, int who, int shields, int firewalls);

/* 80030E94, 80030FB0: the first object in N2O_POOL_ENEMY whose flags meet `mask`, from `behind` units behind `o` over
 * `length` units, within half_lanes. An egg never counts; an open web sector lets it through, a closed one is left in
 * web_hit. skip_pickups: ignore coins, crates and mushrooms. NULL: none. */
n2o_object *n2o_hit_test(n2o_game *g, const n2o_object *o, int behind, int length, int half_lanes, uint16_t mask, bool skip_pickups);

#endif
