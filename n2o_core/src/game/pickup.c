/* Module 5: points, coins and lives; what lies in the tube to be taken; and everything the original did to objects
 * only while drawing them: contact with the ships, enemies shooting, recycling of what fell behind. */
#include "n2o/game/camera.h"
#include "n2o/game/enemy.h"
#include "n2o/game/weapon.h"
#include "rules_local.h"
#include "weapon_local.h"

/* ---------------------------------------------------------------- points */

/* 80027C04 */
void n2o_life_add(n2o_game *g, int who)
{
    g->tally[who].lives++;
    if (!(g->tally[who].lives_shown & 1))
        return;
    n2o_emit_sound(g, N2O_SND_EXTRA_LIFE, N2O_HOW_AWARD, who);
    g->life_flash[g->split ? who & 1 : 0] = 120;
}

/* 80027C84. An extra life at 15,000 and at every multiple of 50,000; one at most, however many are passed. */
void n2o_score_add(n2o_game *g, int who, int32_t points)
{
    if (g->autopilot || who < 0 || who > 1)
        return;
    n2o_tally *t = &g->tally[who];
    const int32_t before = t->score;
    int32_t after = before + points;
    const bool life = before < 15000 ? after >= 15000 : before / 50000 != after / 50000;
    if (points && life && t->lives) {
        n2o_life_add(g, who);
        n2o_popup_life(g, who);
    }
    if (after > 9999999)
        after -= 10000000;
    t->score = after;
}

/* 80027DF4 */
void n2o_coins_add(n2o_game *g, int who, int32_t coins)
{
    if (g->autopilot || who < 0 || who > 1)
        return;
    const uint32_t sum = (uint32_t)(g->tally[who].coins + coins);
    g->tally[who].coins = sum >= 1000 ? 999 : (int32_t)sum;     /* below 0 becomes 999 there too: spend what is there */
}

void n2o_star_add(n2o_game *g, int who, int stars)
{
    const int sum = g->tally[who].stars + stars;
    g->tally[who].stars = (uint8_t)(sum < 0 ? 0 : sum > N2O_STARS_MAX ? N2O_STARS_MAX : sum);
}

/* ---------------------------------------------------------------- steps */

/* 80030D64: spins, runs ahead ever slower and sideways, and turns round at the edges of a bonus tube. */
void n2o_coin_step(n2o_game *g, n2o_object *o)
{
    o->timer = (int16_t)(o->timer + (o->sub & 0xFE ? ((o->sub >> 1) << 6) + 0xA1 : 0x61));
    if (!o->state)
        return;
    const int sideways = o->state >> 2;
    if (sideways) {
        uint32_t lane = (uint32_t)(o->lane + (o->sub & 1 ? -sideways : sideways));
        if (g->bonus) {
            lane &= 4095;
            const uint32_t low = (uint32_t)g->range_min, high = (uint32_t)g->range_max;
            if (lane < low || lane > high) {
                o->sub ^= 1;
                lane = lane < low ? low : high;
            }
        }
        o->lane = (uint16_t)lane;
    }
    o->z = n2o_wrap(g, o->z + 2 * o->state);
    o->state--;
}

/* 80030E38: flies ahead ever slower; `timer` is the pause before it can be changed again. */
void n2o_crate_step(n2o_game *g, n2o_object *o)
{
    if (o->timer)
        o->timer--;
    if (!o->state)
        return;
    o->z = n2o_wrap(g, o->z + o->state);
    o->state--;
}

/* ---------------------------------------------------------------- taking */

/* 8003BA04 */
void n2o_coin_collect(n2o_game *g, n2o_object *o, int who)
{
    const int worth = (o->sub >> 1) + 1;
    n2o_emit_rumble(g, who, 1, 1);
    n2o_emit_effect(g, N2O_T_FX_COIN_TAKEN, o, who, o->sub);
    n2o_emit_sound(g, N2O_SND_COIN, N2O_HOW_PLAIN, who);
    n2o_object_free(o);
    o->type = N2O_T_NONE;
    n2o_score_add(g, who, 100);
    n2o_coins_add(g, who, worth);
}

/* 8003B784. The effect's look comes from the main stream, read but not advanced. */
void n2o_crate_collect(n2o_game *g, n2o_object *o, int who)
{
    n2o_emit_rumble(g, who, 1, 1);
    g->flash = 2;
    n2o_weapon_give(g, who, o->sub, n2o_weapon_shots(g->player[who].ship, o->sub));
    n2o_emit_sound(g, N2O_SND_CRATE, N2O_HOW_NOTE, who);
    n2o_burst(g, o, N2O_T_FX_CRATE, who, g->rng);
}

/* 8003B8BC: a star, and what the hits made of it: a shield, three shields or a life. */
void n2o_mushroom_collect(n2o_game *g, n2o_object *o, int who)
{
    n2o_emit_rumble(g, who, 1, 6);
    if (!g->autopilot && g->tally[who].stars < N2O_STARS_MAX)
        g->tally[who].stars++;
    if (o->model == 0x74)
        n2o_stock_add(g, who, 1, 0);
    else if (o->model == 0x7F)
        n2o_stock_add(g, who, 3, 0);
    else if (o->model == 0x92 && g->tally[who].lives)
        n2o_life_add(g, who);
    n2o_emit_sound_at(g, N2O_SND_MUSHROOM, N2O_HOW_AT, o);
    n2o_burst(g, o, N2O_T_FX_MUSHROOM, who, o->model);
}

/* 800354F8, and the ring the contact switch adds. */
void n2o_offspring_collect(n2o_game *g, n2o_object *o, int who)
{
    n2o_emit_effect(g, N2O_T_FX_OFFSPRING, o, who, 0);
    if (g->tally[who].stars < N2O_STARS_MAX) {
        if (!g->autopilot)
            g->tally[who].stars++;
        n2o_score_add(g, who, 1000);
        n2o_popup_number(g, N2O_POPUP_OFFSPRING, 1000, who);
    }
    n2o_emit_sound(g, N2O_SND_OFFSPRING, N2O_HOW_NOTE, who);
    n2o_burst(g, o, N2O_T_FX_OFFSPRING_RING, who, 0x20);
}

/* 80039D94: one disc back into the weapon that holds discs, or into an empty place; lost when both are taken. */
void n2o_disc_collect(n2o_game *g, n2o_object *o, int who)
{
    n2o_weapon_give(g, who, N2O_W_DISC, 1);
    n2o_emit_sound(g, N2O_SND_DISC_TAKEN, N2O_HOW_NOTE, who);
    n2o_burst(g, o, N2O_T_FX_DISC_HIT, who, 1);
}

/* ---------------------------------------------------------------- contact */

/* What a ship flies through. True: it is hit. */
static bool ran_into(n2o_game *g, n2o_object *o, int who)
{
    switch (o->type) {
    case N2O_T_COIN: n2o_coin_collect(g, o, who); return false;
    case N2O_T_CRATE: n2o_crate_collect(g, o, who); return false;
    case N2O_T_MUSHROOM: n2o_mushroom_collect(g, o, who); return false;
    case N2O_T_OFFSPRING: n2o_offspring_collect(g, o, who); return false;
    case N2O_T_DISC_RESTING: n2o_disc_collect(g, o, who); return false;
    case N2O_T_ENEMY_SHOT: case N2O_T_COCOON_LOOSE: case N2O_T_WASP_SHOT: case N2O_T_ACID: n2o_object_free(o); break;
    case N2O_T_TERMITE: break;              /* it survives */
    default:
        if (!o->boss)
            n2o_kill(g, o, who, false);     /* counts as a laser hit: it even lengthens the chain, which then ends */
    }
    return true;
}

/* The contact switch of 80039E50 and 8003A528. The first ship that touches it settles the matter. */
static void contact(n2o_game *g, n2o_object *o)
{
    for (int who = 0; who < 2; who++) {
        const n2o_touch touch = n2o_ship_touch(g, who, o);
        if (touch == N2O_MISS)
            continue;
        if (touch == N2O_DIRECT) {
            const n2o_object was = *o;      /* a kill changes the type, by which the ship knows the last boss and its shots */
            if (ran_into(g, o, who)) {
                n2o_emit_effect(g, N2O_T_FX_LASER_HIT, o, who, who);
                n2o_ship_hit(g, who, &was);
            }
        } else if (o->type == N2O_T_CRATE || o->type == N2O_T_COIN || o->type == N2O_T_DISC_RESTING) {
            ran_into(g, o, who);
        } else {
            n2o_ship_grazed(g, who, o);
            if (o->boss)
                n2o_ship_hit(g, who, o);
        }
        return;
    }
}

/* ---------------------------------------------------------------- behind */

/* Module 4 decides what becomes of these: most fly ahead again. */
static bool comes_back(int type)
{
    switch (type) {
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: case N2O_T_BEETLE_BLUE: case N2O_T_SCORPION: case N2O_T_COCOON:
    case N2O_T_COCOON_FALLING: case N2O_T_BUTTERFLY: case N2O_T_WASP: case N2O_T_MOSQUITO: case N2O_T_COLORADO:
    case N2O_T_WIDOW: case N2O_T_LADYBUG: case N2O_T_TARANTULA: case N2O_T_ANT: case N2O_T_TERMITE: case N2O_T_FLY:
    case N2O_T_LOUSE: case N2O_T_LOUSE_BALL: case N2O_T_LAST_BOSS: case N2O_T_ENEMY_22: case N2O_T_LARVA:
    case N2O_T_CATERPILLAR: case N2O_T_CATERPILLAR_BODY: case N2O_T_CATERPILLAR_LOOSE: case N2O_T_FIREFLY:
        return true;
    default:
        return false;
    }
}

/* Gone once they are three to five segments behind the ring ahead of the camera. What is in neither list, such as mines,
 * eggs, crates and clouds, stays where it is until the tube comes round again. */
static bool ends_behind(int type)
{
    switch (type) {
    case N2O_T_ENEMY_SHOT: case N2O_T_COCOON_LOOSE: case N2O_T_WASP_SHOT: case N2O_T_ACID:
    case N2O_T_LAST_BOSS_SHOT: case N2O_T_COIN: case N2O_T_SPINNER: case N2O_T_BONUS_EGG: case N2O_T_DRILL: case N2O_T_WEB:
    case N2O_T_OFFSPRING: case N2O_T_WEB_SHOT: case N2O_T_LIGHTNING: case N2O_T_CHAIN_SHOT: case N2O_T_FIREWALL:
    case N2O_T_ZIGZAG_SHOT: case N2O_T_BEAM_SHOT: case N2O_T_HOMING_SHOT: case N2O_T_DISC_SHOT: case N2O_T_DISC_RESTING:
    case N2O_T_FAN_SHOT:
        return true;
    default:
        return false;
    }
}

/* Gone as soon as they leave the 25 rings in sight. */
static bool ends_out_of_sight(int type)
{
    switch (type) {
    case N2O_T_LIGHTNING: case N2O_T_CHAIN_SHOT: case N2O_T_FIREWALL: case N2O_T_ZIGZAG_SHOT: case N2O_T_BEAM_SHOT:
    case N2O_T_DISC_SHOT: case N2O_T_DISC_RESTING: case N2O_T_TERMITE_DEAD:
        return true;
    default:
        return false;
    }
}

static bool sounds(int type)
{
    return type == N2O_T_ENEMY_SHOT || type == N2O_T_COCOON_LOOSE || type == N2O_T_WASP_SHOT || type == N2O_T_ACID;
}

static void remove_passed(n2o_game *g, n2o_object *o)
{
    if (sounds(o->type))
        n2o_emit_sound_stop(g, o);
    n2o_object_free(o);
    o->boss = 0;
}

/* Both views have been looked at. An object goes only when it is behind one and seen by none; a dead player's view
 * does not count as seeing. */
static void settle_split(n2o_game *g, n2o_object *o)
{
    if (!(o->view & (N2O_BEHIND1 | N2O_BEHIND2)))
        return;
    if ((o->view & N2O_SEEN1 && g->tally[0].lives) || (o->view & N2O_SEEN2 && g->tally[1].lives))
        return;
    if (o->view & N2O_RECYCLE)
        n2o_enemy_passed(g, o);
    else
        remove_passed(g, o);
}

/* ---------------------------------------------------------------- one view */

enum { IN_SIGHT = 25 * N2O_SEGMENT, BEHIND_FIRST = 0x800, BEHIND_LAST = 0x400 };

/* 8003AD58, the light around an egg: while it is in sight an egg that waits creeps round the wall, 1 to 64 lanes a step
 * for 78 steps, then rests for 8. Speed and direction are bits of the place where it was laid. */
static void egg_creeps(n2o_object *o, int ring)
{
    o->a12 = (uint8_t)(ring + 1);
    if (o->sub >= 0xE9)
        return;
    const int by = 1 + (o->timer & 0x3F);
    o->lane = (uint16_t)(o->lane + (o->timer & 0x80 ? -by : by));
}

/* The light handlers of three weapons (80038010, 800370EC, 80036584) end them at the far edge of their owner's view: the
 * firewall goes out, a disc stops and waits to be collected, a homing shot stops hunting and burns out. */
static void shot_at_edge(const n2o_game *g, n2o_object *o, int ring, int view)
{
    if (ring < 22 || (g->split && (o->sub & SHOT_OWNER) != view))
        return;
    if (o->type == N2O_T_HOMING_SHOT) {
        o->sub |= SHOT_HAS_HIT;
    } else if (o->type == N2O_T_FIREWALL && ring >= 23) {
        n2o_object_free(o);
    } else if ((o->type == N2O_T_DISC_SHOT || o->type == N2O_T_DISC_RESTING) && ring == 24) {
        o->type = N2O_T_DISC_RESTING;
        o->flags |= N2O_F_TOUCH;
    }
}

static void in_sight(n2o_game *g, n2o_object *o, int ring, int view)
{
    if (o->flags & (N2O_F_CRASHED | N2O_F_HIDDEN))
        return;
    const int type = o->type;
    if (o->flags & N2O_F_TOUCH)
        contact(g, o);
    n2o_help_seen(g, o, type, ring + 1);
    if (!n2o_object_active(o) || o->type != type)       /* what a cocoon became is noticed from the next step on */
        return;
    if (o->type == N2O_T_EGG)
        egg_creeps(o, ring);
    else
        n2o_enemy_seen(g, o, ring);
    shot_at_edge(g, o, ring, view);
}

/* `d` is how far the object lies ahead of a segment behind the next ring, 0 .. tube_length - 1. */
static void out_of_sight(n2o_game *g, n2o_object *o, int32_t d, int view)
{
    const int32_t from_end = g->tube_length - d;
    const bool passed = from_end <= BEHIND_FIRST && from_end > BEHIND_LAST;
    const bool gone = passed ? ends_behind(o->type) : from_end > BEHIND_FIRST && ends_out_of_sight(o->type);
    const bool back = passed && comes_back(o->type);
    if (!gone && !back)
        return;
    if (g->split) {
        if (back)
            o->view |= N2O_RECYCLE;
        else if (sounds(o->type))
            o->view |= N2O_SOUND_OFF;
        o->view |= (uint8_t)(N2O_BEHIND1 << view);
    } else if (back) {
        n2o_enemy_passed(g, o);
    } else {
        remove_passed(g, o);
    }
}

void n2o_view_rules(n2o_game *g, int view)
{
    if (g->life_flash[view])                /* 800355F0 */
        g->life_flash[view]--;
    const int32_t start = g->camera[view].next_z - N2O_SEGMENT;
    for (int i = 0; i < N2O_OBJECTS; i++) {
        n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        if (g->split && view == 0)
            o->view = 0;
        int32_t d = o->z - start;
        if (d < 0)
            d += g->tube_length;
        if (d < 0)
            d = 0;
        if (d < IN_SIGHT) {
            in_sight(g, o, d >> 9, view);
            if (g->split && n2o_object_active(o) && !(o->flags & (N2O_F_CRASHED | N2O_F_HIDDEN)))
                o->view |= (uint8_t)(N2O_SEEN1 << view);
        } else {
            out_of_sight(g, o, d, view);
        }
        if (g->split && view == 1 && n2o_object_active(o))
            settle_split(g, o);
    }
}
