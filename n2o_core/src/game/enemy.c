/* Module 4, enemies: one step of any of its objects (the switch of 80033690), and what they throw or leave behind. */
#include "enemy_private.h"

n2o_object *n2o_enemy_new(n2o_game *g, int first, int count, int type, int model, int flags, const n2o_object *from)
{
    n2o_object *o = n2o_object_new(g, first, count);
    if (o)
        *o = (n2o_object){ .type = (uint8_t)type, .model = (int16_t)model, .flags = (uint16_t)flags,
                           .z = from->z, .lane = from->lane, .serial = o->serial };
    return o;
}

/* The choice of 8002D804 and 8002DB00. Ship 1 when it is nearer, or when nobody else plays. */
int n2o_enemy_target(const n2o_game *g, int lane)
{
    if (!g->players)
        return 0;
    if (g->tally[0].lives == 0)
        return 1;
    if (g->tally[1].lives == 0)
        return 0;
    const int one = n2o_lane_gap(g->objects[0].lane, lane), two = n2o_lane_gap(g->objects[1].lane, lane);
    return (one < 0 ? -one : one) >= (two < 0 ? -two : two);
}

/* 800353A4 and 8002F2A4. The original measures the distance to ship 2 from what it just worked out for ship 1, so in
 * two-player games the second window lies at a place that depends on both ships. Kept as it is. */
bool n2o_enemy_in_sights(const n2o_game *g, int lane)
{
    if (n2o_ship_there(g, 0)) {
        lane = (lane - g->objects[0].lane + 256) & 4095;
        if (lane < 512)
            return true;
    }
    return n2o_ship_there(g, 1) && ((lane - g->objects[1].lane + 1024) & 4095) < 2048;
}

/* 80030D40: straight at the player. */
static void shot_step(n2o_game *g, n2o_object *o)
{
    o->timer = (int16_t)(o->timer + 590);
    n2o_move_z(g, o, -53);
}

/* 80033690, cases 06 and 0E. */
static void falling_cocoon_step(n2o_game *g, n2o_object *o)
{
    o->timer = (int16_t)(o->timer - 40);
    n2o_move_z(g, o, -46);
}

/* 8002D714: a Colorado beetle's cloud spirals ahead of the ship for 51 steps. */
static void cloud_step(n2o_game *g, n2o_object *o)
{
    const int turned = o->timer + 40;
    const bool over = (uint32_t)turned > 2048;
    o->timer = (int16_t)turned;
    o->state = (uint16_t)(o->state + 40);
    if (over)
        o->sub = 1;                                 /* its last step always goes this way */
    n2o_move_lane(o, o->sub & 1 ? -40 : 40);
    n2o_move_z(g, o, (uint16_t)o->a10);
    if (over) {
        n2o_emit_effect(g, N2O_T_FX_WASP, o, N2O_BOTH, 1);
        n2o_object_free(o);
    }
}

/* 8002D7A0: waits ten steps in front of the boss, then spreads; `state` is lanes per step x 4. */
static void last_boss_shot_step(n2o_game *g, n2o_object *o)
{
    if ((uint32_t)(int32_t)o->timer <= 48) {
        o->timer = (int16_t)(o->timer + 5);
        return;
    }
    n2o_move_z(g, o, -20);
    n2o_move_lane(o, (int16_t)o->state >> 2);
}

/* 80033690, case 34. Swings on the spot for 51 steps, then comes. */
static void web_shot_step(n2o_game *g, n2o_object *o)
{
    n2o_move_lane(o, (int16_t)o->state >> 2);
    const int age = (uint16_t)o->timer + 5;
    o->timer = (int16_t)age;
    if (age > 256) {
        o->state = (uint16_t)o->a10;
        n2o_move_z(g, o, -75);
    }
}

/* 80033690, case 26. It leaves a puff every fifth step. */
static void larva_step(n2o_game *g, n2o_object *o)
{
    n2o_move_z(g, o, -50);
    const int age = o->timer + 5;
    const bool puff = (uint32_t)age > 20;
    if (puff)
        n2o_emit_effect(g, N2O_T_FX_MUZZLE, o, N2O_BOTH, 2);
    o->timer = (int16_t)(puff ? 0 : age);
}

/* 80033690, case 33. A widow's young wander, turning when `timer` runs out; `state` is the speed they are thrown out
 * with. */
static void offspring_step(n2o_game *g, n2o_object *o)
{
    n2o_move_lane(o, o->sub & 1 ? 5 : -5);
    int left = (uint16_t)o->timer - 5;
    if (left < 0) {
        const uint16_t r = n2o_rand(g);
        left = r & 511;
        o->sub = (uint8_t)(r >> 15);
    }
    o->timer = (int16_t)left;
    o->state = (uint16_t)(o->state < 5 ? 0 : o->state - 5);
    n2o_move_z(g, o, o->state);
}

/* 80033690, case 60. The original draws a time for the first turn and then stores the old, negative one over it, which
 * reads as 65,000: so none of them turns before it is caught or left behind. */
static void offspring_born_step(n2o_game *g, n2o_object *o)
{
    o->timer = (int16_t)(o->timer - 5);
    if (o->timer < 0) {
        o->type = N2O_T_OFFSPRING;
        o->flags = 0x810;
        o->model = 0x62;
        o->sub = (uint8_t)(n2o_rand(g) >> 15);
    }
}

/* 8002DC50. A dead termite bounces on ahead; `state` is its height, `timer` its climb. It ends when it is
 * out of sight, which is up to the rules. */
static void termite_dead_step(n2o_game *g, n2o_object *o)
{
    int climb = o->timer - 10, height = (int16_t)o->state + climb;
    if (height < 0) {
        height = 0;
        climb = -climb;
        o->sub = (uint8_t)(o->sub + 4);
        n2o_emit_effect(g, N2O_T_FX_HOMING_HIT, o, N2O_BOTH, 1);
        n2o_emit_sound_at(g, N2O_SND_TERMITE_BURST, N2O_HOW_AT, o);
    }
    o->timer = (int16_t)climb;
    o->state = (uint16_t)height;
    n2o_move_lane(o, o->sub & 4 ? -20 : 20);
    n2o_move_z(g, o, 50 + g->speed_target);
}

/* A mosquito holds its larva back when there were five after the last step, or five have been stepped in this one.
 * The rules clear g->larvae before the loop, so both numbers are kept here, told apart by the loop's tick. */
enum { LARVAE_TICK, LARVAE_NOW, LARVAE_BEFORE };
static int32_t *larvae(n2o_game *g)
{
    int32_t *k = g->spare[4];
    if (k[LARVAE_TICK] != g->ticks) {
        k[LARVAE_BEFORE] = (int16_t)(k[LARVAE_TICK] + 1) == g->ticks ? k[LARVAE_NOW] : 0;
        k[LARVAE_TICK] = g->ticks;
        k[LARVAE_NOW] = 0;
    }
    return k;
}

/* What does not count as alive: shots, webs, clouds, and the segments behind a caterpillar's head. */
static void uncounted_step(n2o_game *g, n2o_object *o)
{
    switch (o->type) {
    case N2O_T_ENEMY_SHOT: case N2O_T_WASP_SHOT: case N2O_T_ACID: shot_step(g, o); break;
    case N2O_T_CLOUD: cloud_step(g, o); break;
    case N2O_T_LAST_BOSS_SHOT: last_boss_shot_step(g, o); break;
    case N2O_T_CATERPILLAR_BODY:
        g->caterpillars++;
        n2o_caterpillar_step(g, o, 1);
        break;
    case N2O_T_WEB: o->state = (uint16_t)(o->state + 5); break;
    case N2O_T_OFFSPRING: offspring_step(g, o); break;
    case N2O_T_OFFSPRING_BORN: offspring_born_step(g, o); break;
    case N2O_T_WEB_SHOT: web_shot_step(g, o); break;
    default: break;                                 /* a mine or a mushroom does nothing */
    }
}

/* 80033690. The second and fourth ant return false, yet while one of them lives the original keeps g->alive at 1 or
 * more, as for eggs and coins: that is for the loop that adds up. */
bool n2o_enemy_step(n2o_game *g, n2o_object *o)
{
    switch (o->type) {
    case N2O_T_COCOON_LOOSE: case N2O_T_COCOON_FALLING: falling_cocoon_step(g, o); return true;
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: case N2O_T_BEETLE_BLUE: n2o_beetle_step(g, o); return true;
    case N2O_T_SCORPION: n2o_scorpion_step(g, o); return true;
    case N2O_T_COCOON: n2o_cocoon_step(g, o); return true;
    case N2O_T_BUTTERFLY: n2o_butterfly_wall_step(g, o); return true;
    case N2O_T_BUTTERFLY_FLYING: n2o_butterfly_fly_step(g, o); return true;
    case N2O_T_WASP: n2o_wasp_step(g, o); return true;
    case N2O_T_MOSQUITO: {
        const int32_t *k = larvae(g);
        n2o_mosquito_step(g, o, k[LARVAE_NOW], k[LARVAE_BEFORE]);
        return true;
    }
    case N2O_T_LARVA:
        larvae(g)[LARVAE_NOW]++;
        g->larvae++;
        larva_step(g, o);
        return true;
    case N2O_T_COLORADO: n2o_colorado_step(g, o); return true;
    case N2O_T_WIDOW: n2o_widow_step(g, o); return true;
    case N2O_T_LADYBUG: n2o_ladybug_step(g, o); return true;
    case N2O_T_TARANTULA: n2o_tarantula_step(g, o); return true;
    case N2O_T_ANT: return n2o_ant_step(g, o);
    case N2O_T_TERMITE: n2o_termite_step(g, o); return true;
    case N2O_T_TERMITE_DEAD: termite_dead_step(g, o); return true;
    case N2O_T_FLY: n2o_fly_step(g, o); return true;
    case N2O_T_LOUSE: n2o_louse_step(g, o); return true;
    case N2O_T_LOUSE_BALL: n2o_louse_ball_step(g, o); return true;
    case N2O_T_LAST_BOSS: n2o_last_boss_step(g, o); return true;
    case N2O_T_ENEMY_22: return true;
    case N2O_T_CATERPILLAR:
        g->caterpillars++;
        n2o_caterpillar_step(g, o, 1);
        return true;
    case N2O_T_CATERPILLAR_LOOSE:
        n2o_move_z(g, o, -46);
        o->state = (uint16_t)(o->state - 40);
        return true;
    case N2O_T_FIREFLY: n2o_firefly_wall_step(g, o); return true;
    case N2O_T_FIREFLY_FLYING: n2o_firefly_fly_step(g, o); return true;
    default: uncounted_step(g, o); return false;
    }
}
