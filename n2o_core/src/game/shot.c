/* Module 3: one step of each kind of shot. A shot has no limit of its own unless one is named here: what leaves the
 * 25 rings in view is freed with the rest of the objects there (80039E50, 8003A528), by the rules. */
#include "n2o/game/enemy.h"
#include "n2o/game/rules.h"
#include "weapon_local.h"

/* Every hit is looked for from `behind` units behind the shot to 300 ahead; lasers and lightning from 200 to 500. */
enum { AHEAD = 300, SPECIAL_SPEED = 120, DISC_SPIN = 355 };

static int wide(const n2o_game *g) { return g->hit_width + (g->hit_width >> 1); }

static n2o_object *hit_by(n2o_game *g, const n2o_object *o, int behind, int half_lanes, uint16_t mask)
{
    return n2o_hit_test(g, o, behind, behind + AHEAD, half_lanes, mask, true);
}

static void advance(const n2o_game *g, n2o_object *o, int32_t by) { o->z = n2o_wrap(g, o->z + by); }

/* The original turned the shot into its effect; here the effect is an event and the slot is free. */
static void burst(n2o_game *g, n2o_object *o, int effect)
{
    n2o_emit_effect(g, effect, o, o->sub & SHOT_OWNER, 0);
    n2o_object_free(o);
}

static void flash(n2o_game *g, const n2o_object *at, int who) { n2o_emit_effect(g, N2O_T_FX_LASER_HIT, at, who, 16); }    /* 800355AC */

static void laser(n2o_game *g, n2o_object *o, int who)                  /* 800311E4, 8002E664 */
{
    if (--o->timer < 0) {
        o->flags = (uint16_t)(o->flags & ~N2O_F_ACTIVE);
        return;
    }
    advance(g, o, 125 + g->speed);
    n2o_object *hit = n2o_hit_test(g, o, 200, 700, g->hit_width, N2O_F_LASER, false);
    if (!hit)
        return;
    n2o_kill(g, hit, who, false);
    o->z = hit->z;
    flash(g, o, who);
    n2o_object_free(o);
}

/* Six pieces take turns to jump; each jumps three times. `model` counts to 65 and names the picture. */
static void lightning(n2o_game *g, n2o_object *o)                       /* 80031744 */
{
    if (o->timer < 5)
        o->timer++;
    else {
        if (++o->model >= 66) {
            if (o->sub + 2 >= 6) {
                n2o_object_free(o);
                return;
            }
            o->sub = (uint8_t)(o->sub + 2);
            n2o_emit_sound_at(g, N2O_SND_LIGHTNING, N2O_HOW_AT, o);
            o->model = 60;
            o->state++;
            o->lane = (uint16_t)(o->lane + ((o->state & 3) < 2 ? 120 : -120));
            advance(g, o, 2000 + g->speed * 30);
        }
        o->timer = 0;
    }
    n2o_object *hit = n2o_hit_test(g, o, 200, 700, 4 * g->hit_width, N2O_F_LASER | N2O_F_SPECIAL, false);
    if (!hit)
        return;
    if (hit->type != N2O_T_COIN)
        flash(g, hit, o->sub & SHOT_OWNER);
    if (hit->boss)
        n2o_object_free(o);
    n2o_kill(g, hit, o->sub & SHOT_OWNER, true);
}

/* Jumps every 6 steps and changes sides, and goes through whatever is no boss and no mine. */
static void zigzag(n2o_game *g, n2o_object *o)                          /* 8003130C */
{
    if ((uint16_t)++o->timer >= 6) {
        o->timer = 0;
        if (!(g->zigzag_step++ & 3))
            n2o_emit_sound_at(g, N2O_SND_ZIGZAG, N2O_HOW_AT, o);
        advance(g, o, 2000);
        o->state = (uint16_t)-o->state;
    }
    n2o_object *hit = n2o_hit_test(g, o, 1600, 1600 + AHEAD, wide(g), N2O_F_LASER | N2O_F_SPECIAL, false);
    if (!hit)
        return;
    const int type = hit->type, boss = hit->boss;
    n2o_kill(g, hit, o->sub & SHOT_OWNER, true);
    if (type == N2O_T_COIN)
        flash(g, hit, o->sub);
    else if (boss || type == N2O_T_MINE)
        n2o_object_free(o);
}

/* The chain has reached a web: every closed sector goes. */
static void burst_web(n2o_game *g, n2o_object *web, int who)
{
    for (int i = 0; i < 8; i++)
        if (!(web->sub >> i & 1))
            n2o_emit_effect_at(g, N2O_T_FX_CHAIN_HIT, web->z, web->lane + i * 512, who, 0);
    web->sub = 0xFF;
}

/* After its first hit it jumps to everything from 12 rings BEHIND that place to 300 units ahead, until a boss stops it. */
static void chain_on(n2o_game *g, n2o_object *o, bool boss)
{
    const int who = o->sub & SHOT_OWNER;
    for (int left = N2O_OBJECTS; left && !boss; left--) {   /* the limit is ours: the original trusts each kill to remove something */
        n2o_object *hit = hit_by(g, o, 6400, (uint16_t)(g->hit_width << 4), N2O_F_LASER | N2O_F_SPECIAL);
        if (!hit)
            break;
        boss = hit->boss;
        if (hit->type == N2O_T_WEB)
            hit->sub = 0xFF;
        else if (hit->type == N2O_T_LOUSE_BALL)
            hit->type = N2O_T_LOUSE;
        else if (hit->type == N2O_T_CATERPILLAR_BODY && !boss)
            n2o_caterpillar_split(g, (int16_t)hit->state);
        n2o_emit_effect(g, N2O_T_FX_CHAIN_HIT, hit, who, 0);
        n2o_kill(g, hit, who, true);
    }
}

static void chain(n2o_game *g, n2o_object *o)                           /* 8003145C */
{
    static const int16_t k_move[16] = { 58, 114, 166, 212, 249, 277, 294, 300, 294, 277, 249, 212, 166, 114, 58, 0 };  /* 8008ED94 */
    o->timer = (int16_t)(o->timer + 1);
    const int move = k_move[o->timer & 15];
    if (!move)
        n2o_emit_sound_at(g, N2O_SND_CHAIN, N2O_HOW_AT, o);
    o->state = (uint16_t)(o->state + 32);
    advance(g, o, move);
    n2o_object *hit = hit_by(g, o, 0, g->hit_width, N2O_F_LASER | N2O_F_SPECIAL);
    if (!hit)
        return;
    const int type = hit->type, who = o->sub & SHOT_OWNER;
    const bool boss = hit->boss;
    o->z = hit->z;
    o->lane = hit->lane;
    n2o_kill(g, hit, who, true);
    if (type == N2O_T_WEB)
        burst_web(g, hit, who);
    chain_on(g, o, boss);
    n2o_emit_sound_at(g, N2O_SND_CHAIN_HIT, N2O_HOW_BANG, o);
    burst(g, o, N2O_T_FX_CHAIN_HIT);
}

/* Goes through everything but a boss, which leaves it harmless. */
static void beam(n2o_game *g, n2o_object *o)                            /* 800318D0 */
{
    o->timer = (int16_t)(o->timer + 1);
    advance(g, o, g->speed + SPECIAL_SPEED);
    if (o->sub & SHOT_SPENT)
        return;
    n2o_object *hit = hit_by(g, o, 2400, g->hit_width, N2O_F_LASER);
    if (!hit)
        return;
    if (hit->boss)
        o->sub |= SHOT_SPENT;
    n2o_kill(g, hit, o->sub & SHOT_OWNER, true);
    n2o_emit_effect(g, N2O_T_FX_BEAM_HIT, o, o->sub & SHOT_OWNER, 0);
}

/* ---- the homing shot */

enum { CURL_STEPS = 20, HOMING_STEPS = 174, HOMING_TURN = 40, HOMING_REACH = 24 * 512, HOMING_LOOK = 22 * 512, TRAIL = 6, TRAIL_STOPS = 0x10 };

/* 80031B50: the target with the smallest lane number, not the nearest one. Lanes above half way count as the distance of
 * the shot's own lane from 4096. That is the original's slip, and how the weapon behaves. */
static int homing_target(const n2o_game *g, const n2o_object *o)
{
    int found = 0, best = 4096;
    for (int i = 2; i < N2O_OBJECTS; i++) {
        const n2o_object *t = &g->objects[i];
        if ((t->flags & (N2O_F_ACTIVE | N2O_F_LASER)) != (N2O_F_ACTIVE | N2O_F_LASER) || t->type == N2O_T_COIN)
            continue;
        int across = t->lane & 0xFFF;
        if (across > 2048)
            across = 4096 - o->lane;
        int32_t ahead = t->z - o->z;
        if (ahead < 0)
            ahead += g->tube_length;
        if (across < best && (uint32_t)ahead < HOMING_LOOK) {
            best = across;
            found = i;
        }
    }
    return found;
}

/* False: the target is gone or too far ahead. */
static bool turn_towards(const n2o_game *g, n2o_object *o, const n2o_object *target)
{
    if (!n2o_object_active(target))
        return false;
    const int across = n2o_lane_gap(o->lane, target->lane);
    o->lane = (uint16_t)(o->lane + (across > HOMING_TURN ? HOMING_TURN : across < -HOMING_TURN ? -HOMING_TURN : across));
    int32_t ahead = target->z - o->z;
    if (ahead < 0)
        ahead += g->tube_length;
    return (uint32_t)ahead <= HOMING_REACH;
}

/* `state`: the low byte counts to 6, then the trail behind the shot gets a new piece, whose number is the high byte;
 * each time a new target is looked for. After a hit the trail runs out, and the shot with it. */
static void homing(n2o_game *g, n2o_object *o)                          /* 80031BF8 */
{
    int32_t *slot = n2o_homing_slot(g, o);
    const int32_t target = *slot;
    const uint32_t steps = (uint32_t)(o->timer + 1);
    const bool has_hit = o->sub & SHOT_HAS_HIT;
    uint32_t count = (o->state & 0xFFu) + 1, piece = (uint32_t)(int16_t)o->state >> 8;
    int32_t speed = g->speed;
    if (!target)
        *slot = homing_target(g, o);        /* followed from the next step on */
    if (steps <= CURL_STEPS)
        o->lane = (uint16_t)(o->lane + ((o->flags & N2O_F_GROUPS) == 3 ? -10 : 10));
    else if (!has_hit) {
        speed += SPECIAL_SPEED;
        if (target && !turn_towards(g, o, &g->objects[target]))
            *slot = 0;
    } else if (piece & TRAIL_STOPS)
        speed = 0;
    if (steps >= HOMING_STEPS) {
        n2o_object_free(o);
        return;
    }
    if (has_hit) {
        if (count >= TRAIL) {
            count -= TRAIL;
            if (o->sub + 16 > 255)
                n2o_object_free(o);
            o->sub = (uint8_t)(o->sub + 16);
        }
    } else {
        if (count >= TRAIL) {
            count -= TRAIL;
            piece = (piece + 1) & 15;
            *slot = 0;
        }
        n2o_object *hit = hit_by(g, o, 1600, wide(g), N2O_F_LASER);
        if (hit) {
            const int32_t z = hit->z;
            n2o_emit_sound_at(g, N2O_SND_HOMING_HIT, N2O_HOW_AT, hit);
            piece |= TRAIL_STOPS;
            n2o_kill(g, hit, o->sub & SHOT_OWNER, true);
            o->sub |= SHOT_HAS_HIT;
            n2o_emit_effect_at(g, N2O_T_FX_HOMING_HIT, z, o->lane, o->sub & SHOT_OWNER, 0);
        }
    }
    o->state = (uint16_t)(count | piece << 8);
    advance(g, o, speed);
    o->timer = (int16_t)steps;
}

/* ---- the others */

/* Stays where it hit until a ship flies into it. */
static void disc(n2o_game *g, n2o_object *o)                            /* 80031A04 */
{
    o->timer = (int16_t)(o->timer + DISC_SPIN);
    advance(g, o, g->speed + SPECIAL_SPEED);
    n2o_object *hit = hit_by(g, o, 1600, wide(g), N2O_F_LASER);
    if (!hit)
        return;
    /* The original takes the owner from what was HIT, not from the disc. Drills and spinners do not feel a disc. */
    const bool special = hit->type != N2O_T_DRILL && hit->type != N2O_T_SPINNER;
    n2o_kill(g, hit, hit->sub & SHOT_OWNER, special);
    o->type = N2O_T_DISC_RESTING;
    o->flags |= N2O_F_TOUCH;
    n2o_emit_effect(g, N2O_T_FX_DISC_HIT, o, o->sub & SHOT_OWNER, 0);
}

static void hit_and_burst(n2o_game *g, n2o_object *o)
{
    n2o_object *hit = hit_by(g, o, 0, wide(g), N2O_F_LASER);
    if (!hit)
        return;
    n2o_kill(g, hit, o->sub & SHOT_OWNER, true);
    if (n2o_object_active(o))
        burst(g, o, N2O_T_FX_ORBIT_HIT);
}

static void fan(n2o_game *g, n2o_object *o)                             /* 80033690, case 6B */
{
    advance(g, o, g->speed_target + 90);
    o->lane = (uint16_t)(o->lane - o->state);
    hit_and_burst(g, o);
}

/* Round the wall beside its ship for 72 steps; it can still hit in the step it ends. */
static void orbit(n2o_game *g, n2o_object *o)                           /* 80031118 */
{
    o->z = g->objects[o->sub & SHOT_OWNER].z;
    o->lane = (uint16_t)(o->lane - o->state);
    o->timer = (int16_t)(o->timer - 145);
    if (o->timer < -10440)
        n2o_object_free(o);
    hit_and_burst(g, o);
}

bool n2o_shot_step(n2o_game *g, n2o_object *o)
{
    switch (o->type) {
    case N2O_T_LASER1: laser(g, o, 0); return true;
    case N2O_T_LASER2: laser(g, o, 1); return true;
    case N2O_T_LIGHTNING: lightning(g, o); return true;
    case N2O_T_CHAIN_SHOT: chain(g, o); return true;
    case N2O_T_FIREWALL: n2o_firewall_step(g, o); return true;
    case N2O_T_ZIGZAG_SHOT: zigzag(g, o); return true;
    case N2O_T_BEAM_SHOT: beam(g, o); return true;
    case N2O_T_HOMING_SHOT: homing(g, o); return true;
    case N2O_T_DISC_SHOT: disc(g, o); return true;
    case N2O_T_DISC_RESTING: o->timer = (int16_t)(o->timer + DISC_SPIN); return true;     /* 80031B38 */
    case N2O_T_FAN_SHOT: fan(g, o); return true;
    case N2O_T_ORBIT_SHOT: orbit(g, o); return true;
    default: return false;
    }
}
