/* Module 3: the firewall. */
#include "n2o/game/enemy.h"
#include "n2o/game/rules.h"
#include "weapon_local.h"

enum { NEAR_STEPS = 128, FAST = 256, REACH = 450 };

/* From the jump table at 8008B3D4: the matched C has only the first and the last. */
static bool just_vanishes(int type)
{
    return type == N2O_T_ENEMY_SHOT || type == N2O_T_COCOON_LOOSE || type == N2O_T_WASP_SHOT || type == N2O_T_ACID ||
           type == N2O_T_BUTTERFLY_FLYING;
}

/* 8002E69C: everything within REACH of it, at any lane. */
static void sweep(n2o_game *g, n2o_object *wall)
{
    const int32_t half = g->tube_length >> 1, from = wall->z - REACH;
    for (n2o_object *o = &g->objects[2]; o < &g->objects[N2O_OBJECTS]; o++) {
        if (!n2o_object_active(o))
            continue;
        int32_t ahead = o->z - from;
        if (ahead > half)
            ahead -= g->tube_length;
        if (ahead < -half)
            ahead += g->tube_length;
        if ((uint32_t)ahead >= 2 * REACH)
            continue;
        const int type = o->type;
        if (!(o->flags & (N2O_F_LASER | N2O_F_SPECIAL))) {
            if (just_vanishes(type))
                n2o_object_free(o);
            continue;
        }
        if (type == N2O_T_COIN)
            continue;
        if (type == N2O_T_WEB)
            o->sub = 0xFF;                  /* all sectors at once */
        if (type == N2O_T_LOUSE_BALL)
            o->type = N2O_T_LOUSE;          /* which can be killed */
        if (type == N2O_T_CATERPILLAR_BODY)
            n2o_caterpillar_split(g, o->state);
        if (o->boss)
            wall->sub |= SHOT_SPENT;        /* flies on, but harms nothing after this step */
        n2o_kill_wall(g, o, wall->sub & SHOT_OWNER);
    }
}

/* 80033690, case 0x48: stays with the ship for 12 steps, then leaves it. */
void n2o_firewall_step(n2o_game *g, n2o_object *o)
{
    o->timer = (int16_t)(o->timer + 10);
    o->z = n2o_wrap(g, o->z + ((uint32_t)o->timer <= NEAR_STEPS ? g->speed_target : FAST));
    if (!(o->sub & SHOT_SPENT))
        sweep(g, o);
}
