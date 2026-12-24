/* Module 4, enemies: the ones that walk on the wall. Distances per step; "ahead" is away from the player. */
#include "enemy_private.h"

#include <stdlib.h>

/* The move clock of beetles and scorpion: low byte of `state` counts 77 steps, high byte is the chosen move.
 * At `pause` a new move is chosen; before it nothing moves. Returns the clock, *move the move. */
enum { CLOCK_END = 77 };
static int move_clock(n2o_game *g, const n2o_object *o, int pause, int *move)
{
    int clock = (o->state & 0xFF) + 1;
    *move = o->state >> 8;
    if (clock == pause - 1) {
        clock = pause;
        *move = n2o_rand(g) >> 5 & 3;
    }
    return clock;
}

/* 8002EF98 yellow, 8002F844 red and blue. */
void n2o_beetle_step(n2o_game *g, n2o_object *o)
{
    const bool yellow = o->type == N2O_T_BEETLE_YELLOW;
    const int pause = yellow ? 20 : 9, turn = yellow ? 11 : 20;
    int move, clock = move_clock(g, o, pause, &move);
    if (clock >= pause) {
        if (move == 1)
            n2o_move_lane(o, turn);
        else if (move == 2)
            n2o_move_lane(o, -turn);
        if (move < 3)
            n2o_move_z(g, o, 23);
        else if (move == 3)
            n2o_move_z(g, o, yellow ? 46 : 10);
        if (clock >= CLOCK_END)
            clock = 0;
    }
    o->state = (uint16_t)(clock | move << 8);
}

/* Lays a mine, or as a boss a drill. True: it goes straight on to lay another. */
static bool lay(n2o_game *g, n2o_object *o)
{
    n2o_object *laid;
    if (o->sub >= 5 || (!o->boss && g->mines >= 50))
        return false;
    o->sub++;
    if (o->boss) {
        laid = n2o_enemy_new(g, N2O_POOL_ENEMY, N2O_T_DRILL, 0x7D, 0x83B, o);
    } else {
        laid = n2o_enemy_new(g, N2O_POOL_MINE, N2O_T_MINE, 0x07, 0x830, o);
        g->mines = (uint16_t)(g->mines + (laid != NULL));
    }
    return laid && (g->rng & 15) >= 5;
}

/* 8002E84C sideways: it stops only at the middle of a column of tiles (lane 0x80 of every 0x100), so it can run on. */
static int scorpion_sideways(n2o_object *o, int by, int clock)
{
    n2o_move_lane(o, by);
    o->sub = 0;
    if (((o->lane - 0x80) & 0xF0) != 0)
        return clock < CLOCK_END ? clock : CLOCK_END - 1;
    if (clock >= CLOCK_END)
        o->lane = (o->lane & 0xF00) | 0x80;
    return clock;
}

static int scorpion_lay(n2o_game *g, n2o_object *o, int clock)
{
    n2o_move_z(g, o, 31);
    if (clock < 75)
        o->model = 15;
    else if (o->sub < 5)
        o->model = 14;                              /* tail up */
    return clock >= CLOCK_END && lay(g, o) ? 42 : clock;
}

/* 8002E84C */
void n2o_scorpion_step(n2o_game *g, n2o_object *o)
{
    static const uint8_t k_legs[4] = { 11, 12, 11, 13 };        /* 8008EEB8 */
    int move, clock = move_clock(g, o, 20, &move);
    if (clock >= 20) {
        const int way = move & 3;
        if (way == 0) {
            clock = scorpion_lay(g, o, clock);
        } else if (way == 3) {
            o->model = k_legs[clock >> 1 & 3];
            n2o_move_z(g, o, 31);
        } else {
            o->model = k_legs[clock >> 2 & 3];
            clock = scorpion_sideways(o, way == 1 ? 13 : -13, clock);
        }
        if (clock >= CLOCK_END)
            clock = 0;
    }
    o->state = (uint16_t)(clock | move << 8);
}

/* Whether a larva would meet a ship. A boss does not aim. */
static bool larva_wanted(const n2o_game *g, const n2o_object *o)
{
    for (int who = 0; who < 2; who++)
        if (n2o_ship_there(g, who) && ((o->lane - g->objects[who].lane + 200) & 4095) < 400)
            return true;
    return o->boss != 0;
}

/* 8002F0BC. It darts sideways for 13 of every 52 steps, left or right by the bits of `state`, and may drop one larva
 * while it rests. sub bit 1: the player is near, bit 2: larva dropped (both cleared by n2o_enemy_seen). */
void n2o_mosquito_step(n2o_game *g, n2o_object *o, int larvae_now, int larvae_before)
{
    const int phase = o->timer >> 2 & 63;
    o->timer = (int16_t)(o->timer + 5);
    if (phase == 0) {
        int bits = (int16_t)o->state >> 1;
        if (bits == 0)
            bits = n2o_rand(g) & 31;
        o->sub = (uint8_t)((o->sub & ~1) | (bits & 1));
        o->state = (uint16_t)bits;
    }
    if (phase < 16) {
        n2o_move_lane(o, o->sub & 1 ? 40 : -40);
        return;
    }
    if ((o->sub & 6) || larvae_now >= 5 || larvae_before >= 5 || g->alive >= 7 || !(g->rng & 8) || !larva_wanted(g, o))
        return;
    if (n2o_enemy_new(g, N2O_POOL_HAZARD, N2O_T_LARVA, 0x44, 0x830, o))
        o->sub |= 4;
}

/* Turn per step that takes a web shot from the tarantula to the ship in the time it needs to get there. */
static int web_shot_turn(const n2o_game *g, const n2o_object *o)
{
    /* The nearer ship's lane, but always ship 1's distance: so it is in the original. */
    const int one = n2o_lane_gap(g->objects[0].lane, o->lane), two = n2o_lane_gap(g->objects[1].lane, o->lane);
    const int lanes = g->players && n2o_ship_there(g, 1) && abs(two) < abs(one) ? two : one;
    int32_t away = n2o_ahead(g, g->objects[0].z, o->z);
    if (away > g->tube_length >> 1)
        away = g->tube_length - away;
    const int32_t steps = away / (g->speed_target + 75);        /* a division, but only when it shoots */
    return n2o_limit(steps ? lanes / steps : lanes, 45);
}

/* 8002E00C */
static void tarantula_fire(n2o_game *g, n2o_object *o)
{
    n2o_object *shot = n2o_enemy_new(g, N2O_POOL_ENEMY, N2O_T_WEB_SHOT, 0x00, 0x81B, o);
    if (!shot)
        return;
    o->state = 0;
    shot->a10 = (int16_t)-web_shot_turn(g, o);
    n2o_emit_sound_at(g, N2O_SND_WEB_SHOT, N2O_HOW_AT, o);
}

/* 8002E1B0. The low two bits of `state` are the move, 0 = rest; the rest of it counts 20 per step.
 * `timer` is how many rings ahead it was seen, plus 12 (n2o_enemy_seen). */
void n2o_tarantula_step(n2o_game *g, n2o_object *o)
{
    const int move = o->state & 3;
    int state = (int16_t)o->state + 20;
    if (move == 0) {
        if ((uint32_t)state > 1200) {
            const int next = n2o_rand(g) & 3;
            state = next ? next : 1;
        }
        o->state = (uint16_t)state;
        return;
    }
    const uint16_t r = n2o_rand(g);
    if (move == 1)
        n2o_move_z(g, o, 40);
    else
        n2o_move_lane(o, move == 2 ? 40 : -40);
    if ((uint32_t)state > (move == 1 ? 2400u : 1200u))
        state = r & 3 ? r & 3 : 1;
    o->state = (uint16_t)state;
    if ((uint32_t)(int32_t)o->timer >= 11 && !(r & 0xF2))
        tarantula_fire(g, o);
}

/* 8002F4F8. Runs round the wall and may turn every 51 steps, left or right by the bits of `state`, dropping acid. sub
 * bit 1: the player is near; from bit 2 on the shots are counted, eight at most until n2o_enemy_seen clears them. */
void n2o_fly_step(n2o_game *g, n2o_object *o)
{
    unsigned tick = (uint16_t)o->timer + 5u;
    if ((tick >> 3 & 31) == 0) {
        int bits = (int16_t)o->state;
        if (bits == 0)
            bits = n2o_rand(g);
        o->sub = (uint8_t)((o->sub & ~1) | (bits & 1));
        o->state = (uint16_t)(bits >> 1);
    }
    n2o_move_lane(o, o->sub ? -20 : 20);
    if (!(o->sub & 2) && o->sub < 32 && tick > 128 && !(n2o_rand(g) & 32)) {
        n2o_object *acid = n2o_enemy_new(g, N2O_POOL_HAZARD, N2O_T_ACID, 0x00, 0x810, o);
        if (acid) {
            acid->timer = 80;
            tick &= 127;
            o->sub = (uint8_t)(o->sub + 4);
            n2o_emit_sound_at(g, N2O_SND_ACID, N2O_HOW_FOLLOW, o);
        }
    }
    o->timer = (int16_t)tick;
}

/* 8002DD7C. Walks sideways, the way bit 13 of `timer` says. While it is in the middle distance (sub bit 0, from
 * n2o_enemy_seen) it may charge: `state` grows and shrinks again, and reaches along the tube as lightning.
 * sub bit 2: charging, bit 3: letting go. */
void n2o_termite_step(n2o_game *g, n2o_object *o)
{
    if (o->sub & 4) {
        const bool letting_go = o->sub & 8;
        o->state = (uint16_t)(o->state + (letting_go ? -5 : 5));
        if (letting_go && o->state == 0) {
            o->sub &= 0xF3;
        } else if (!letting_go && (int16_t)o->state > 480) {
            o->sub |= 8;
            n2o_emit_sound_at(g, N2O_SND_TERMITE_BOLT, N2O_HOW_AT, o);
        }
        n2o_move_z(g, o, g->speed_target > 20 ? g->speed_target - 20 : g->speed_target);
        return;
    }
    n2o_move_lane(o, o->timer & 0x2000 ? -15 : 15);
    if (!(o->sub & 1))
        return;
    const uint16_t r = n2o_rand(g);
    if (r & 0x621)
        return;
    o->timer = (int16_t)r;
    o->sub |= 4;
    o->state = 0;
    n2o_emit_sound_at(g, N2O_SND_TERMITE_BOLT, N2O_HOW_AT, o);
}

/* 80033690, case 1B. Once awake (state bit 7, set by n2o_enemy_seen) it folds up, a model every 9 steps, into a ball. */
void n2o_louse_step(n2o_game *g, n2o_object *o)
{
    (void)g;
    if (o->state & 0x80) {
        o->sub++;
        if (o->sub >= 9 || o->sub == 0) {
            o->sub = 0;
            if (++o->model == 0x6B)
                o->type = N2O_T_LOUSE_BALL;
        }
    }
    n2o_move_lane(o, o->state & 2 ? 10 : -10);
}

/* 80033690, case 1C, and 80033518 for the dust. */
void n2o_louse_ball_step(n2o_game *g, n2o_object *o)
{
    const int dust = o->sub + 5;
    o->sub = (uint8_t)(dust < 55 ? dust : 0);
    if (dust >= 55)
        n2o_emit_effect(g, N2O_T_FX_LOUSE_DUST, o, N2O_BOTH, 0);
    o->timer = (int16_t)(o->timer - 30);
    n2o_move_z(g, o, -50);
    n2o_move_lane(o, o->state & 2 ? 6 : -6);
}

/* 8002F800 */
void n2o_cocoon_step(n2o_game *g, n2o_object *o)
{
    (void)g;
    const int way = o->timer & 1 ? 1 : -1;          /* never changes: `timer` moves by even steps */
    n2o_move_lane(o, -13 * way);
    o->timer = (int16_t)(o->timer + 40 * way);
}

/* 8002F678. Keeps ahead of the ship and closes the tube behind it with a web every 108 steps. `timer` is how many rings
 * ahead it was seen, plus 12 (n2o_enemy_seen); within eight rings it stops and may weave again further on. */
void n2o_widow_step(n2o_game *g, n2o_object *o)
{
    n2o_move_z(g, o, g->speed - 40 < 10 ? 10 : g->speed - 40);
    if ((o->timer & 0xFF) < 21) {
        o->timer = 0;
        o->sub = 0;
        return;
    }
    if (o->sub)
        return;
    o->state = (uint16_t)(o->state + 5);
    if ((uint32_t)(int32_t)(int16_t)o->state <= 540)
        return;
    o->state = 0;
    if (!n2o_enemy_new(g, N2O_POOL_ENEMY, N2O_T_WEB, 0x00, 0x830, o))
        return;
    o->sub = 1;
    o->timer = (int16_t)(o->timer + 0x100);
    n2o_emit_sound_at(g, N2O_SND_WEB, N2O_HOW_AT, o);
    n2o_emit_effect_at(g, N2O_T_FX_WEB_OPEN, o->z + 300, o->lane, N2O_BOTH, 0);
}
