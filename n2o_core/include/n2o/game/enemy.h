/* Module 4, enemies. */
#ifndef N2O_GAME_ENEMY_H
#define N2O_GAME_ENEMY_H

#include "n2o/game/state.h"

/* Values of the table at 8008EFC0 (n2o_tables.classes). */
typedef enum {
    N2O_C_BEETLE = 0, N2O_C_COCOON = 1, N2O_C_SCORPION = 2, N2O_C_BUTTERFLY = 3, N2O_C_ANTS = 4, N2O_C_MOSQUITO = 5,
    N2O_C_WIDOW = 6, N2O_C_WASP = 7, N2O_C_TARANTULA = 8, N2O_C_FLY = 9, N2O_C_COLORADO = 11, N2O_C_TERMITE = 12,
    N2O_C_LADYBUG = 13, N2O_C_MUSHROOM = 15, N2O_C_CATERPILLAR = 16, N2O_C_LOUSE = 17, N2O_C_FIREFLY = 19, N2O_C_LAST_BOSS = 20
} n2o_class;

void n2o_enemy_spawn(n2o_game *g, n2o_object *egg);         /* 800321F0: fills the slot */
bool n2o_enemy_step(n2o_game *g, n2o_object *o);            /* true: counts as alive. Adds to larvae and caterpillars */
void n2o_enemy_seen(n2o_game *g, n2o_object *o, int ring);  /* shooting (80038288, 80038334, 8003841C); ring 0-24 */
void n2o_enemy_passed(n2o_game *g, n2o_object *o);          /* behind every camera: recycled, changed or freed */

/* 80039150: 26 rings ahead of the view that needs it; turn 0-3 as the original passes it. Writes spawn_view. */
int32_t n2o_spawn_ahead(n2o_game *g, int turn);
int32_t n2o_spawn_behind(const n2o_game *g, int turn);      /* 8003908C */
/* 8003CE00: the loose segments after a caterpillar's head `id` (its `state`) was shot. */
void n2o_caterpillar_split(n2o_game *g, int id);

#endif
