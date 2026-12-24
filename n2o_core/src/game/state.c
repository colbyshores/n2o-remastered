/* The pool, the random streams and an empty game. */
#include "n2o/game/state.h"

#include <string.h>

void n2o_game_init(n2o_game *g, n2o_data *data, uint16_t rng)
{
    memset(g, 0, sizeof *g);
    g->data = data;
    g->rng = rng;
    g->help_slot = -1;
    g->ship_count = 4;
    g->swing_after = n2o_mat_identity();
}

uint16_t n2o_rand(n2o_game *g) { return g->rng = n2o_random(g->rng); }
uint16_t n2o_seed_next(n2o_game *g) { return g->seed = n2o_random(g->seed); }

n2o_object *n2o_object_new(n2o_game *g, int first, int count)
{
    for (int i = first; i < first + count && i < N2O_OBJECTS; i++) {
        if (!n2o_object_active(&g->objects[i])) {
            g->objects[i].serial++;
            return &g->objects[i];
        }
    }
    return NULL;
}

bool n2o_type_is_effect(int type)
{
    switch (type) {
    case N2O_T_TERMITE_BOLT: case N2O_T_FX_FIREFLY_LIGHT: case N2O_T_FX_LASER_HIT: case N2O_T_FX_CATERPILLAR:
    case N2O_T_FX_BEETLE: case N2O_T_FX_COCOON: case N2O_T_FX_SCORPION: case N2O_T_FX_MINE: case N2O_T_FX_WALL_SPARK:
    case N2O_T_FX_CRASH_BLAST: case N2O_T_FX_CRASH_GLOW: case N2O_T_FX_CRASH_DEBRIS: case N2O_T_FX_LETTER:
    case N2O_T_FX_CRASH_RING: case N2O_T_FX_COIN_TAKEN: case N2O_T_FX_BOSS_HIT: case N2O_T_FX_BUTTERFLY:
    case N2O_T_FX_BUTTERFLY_HURT: case N2O_T_FX_CHAIN_HIT: case N2O_T_FX_MOSQUITO: case N2O_T_FX_MOSQUITO_SPRAY:
    case N2O_T_FX_MUSHROOM: case N2O_T_FX_COLORADO: case N2O_T_FX_MUZZLE: case N2O_T_FX_WASP: case N2O_T_FX_TARANTULA:
    case N2O_T_FX_HOMING_HIT: case N2O_T_FX_BIG_BURST: case N2O_T_FX_SPRAY: case N2O_T_FX_WIDOW:
    case N2O_T_FX_OFFSPRING_RING: case N2O_T_FX_LADYBUG: case N2O_T_FX_OFFSPRING: case N2O_T_FX_ANT: case N2O_T_FX_CRATE:
    case N2O_T_FX_BEAM_HIT: case N2O_T_FX_DISC_HIT: case N2O_T_FX_ORBIT_HIT: case N2O_T_FX_FLY: case N2O_T_FX_LOUSE_DUST:
    case N2O_T_FX_LOUSE: case N2O_T_FX_WEB_OPEN: case N2O_T_FX_SHATTER: case N2O_T_FX_BONUS_END: case N2O_T_FX_EGG:
        return true;
    default:
        return false;
    }
}
