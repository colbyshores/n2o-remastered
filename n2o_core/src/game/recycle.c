/* Module 4, enemies: what the original did only while it drew a view. It passed every visible object to a "wall light"
 * handler, and most insects read back what that handler left in their fields; see FLOW.md section 1. The rules call,
 * after the cameras have moved and for each view:
 *
 *   ring = (n2o_wrap(g, z - camera.next_z + 512)) / 512, which is n2o_ring_ahead() + 1
 *   0 to 24: n2o_enemy_seen(g, o, ring). Ring 0 is between the camera and the next ring.
 *   in the last 2048 to 1025 units of a lap (n2o_ring_ahead -5 and -4): behind this view.
 *   Behind the only view, or as 8003A528 decides behind both: n2o_enemy_passed(g, o).
 *
 * In split screen n2o_enemy_passed chooses the new place by the N2O_BEHIND bits of o->view, so set them first.
 * An N2O_T_TERMITE_DEAD also ends as soon as it is neither seen nor behind, which is up to the caller. */
#include "enemy_private.h"

/* ---------------------------------------------------------------- seen */

/* 800353A4. The random stream moves on even when no slot is free. */
static void shoot(n2o_game *g, n2o_object *o, bool pause)
{
    if (!o->boss && !n2o_enemy_in_sights(g, o->lane))
        return;
    n2o_rand(g);
    n2o_object *shot = n2o_enemy_new(g, N2O_POOL_ENEMY_SHOT, N2O_T_ENEMY_SHOT, 0x0A, 0x812, o);
    if (!shot)
        return;
    shot->view = N2O_SEEN1 | N2O_SEEN2;
    shot->timer = 80;
    if (pause)
        o->sub = 20;
    n2o_emit_sound_at(g, N2O_SND_ENEMY_SHOT, N2O_HOW_SHOT, o);
}

/* The hum as an insect comes within three rings, once. It uses the top two bits of `sub`. */
static void hum(n2o_game *g, n2o_object *o, int ring)
{
    if (ring >= 2) {
        o->sub &= 0x3F;
    } else if (!(o->sub & 0x40)) {
        o->sub |= 0xC0;
        n2o_emit_sound_at(g, N2O_SND_NEAR, N2O_HOW_AT_WIDE, o);
    }
}

/* 80038334 blue beetle, 80038288 butterfly: `sub` counts the pause after a shot. */
static void shoot_or_wait(n2o_game *g, n2o_object *o, bool always)
{
    if (o->sub)
        o->sub--;
    else if (always || (g->rng & 6) == 6)
        shoot(g, o, true);
}

/* 8003841C. No pause: nothing sets the bits of `timer` it looks for. Only the leader hums. */
static void ant_seen(n2o_game *g, n2o_object *o, int ring)
{
    const int before = o->timer;
    if (before & 0xF000)
        o->timer = (int16_t)(before + 0x1000);
    else if ((g->rng & 6) == 6)
        shoot(g, o, false);
    if ((before & 0x700) == 0)
        hum(g, o, ring);
}

/* 80038B44. The random number only changed the pitch of the sound, but it came from the stream of play. */
static void wasp_seen(n2o_game *g, n2o_object *o, int row)
{
    int shots = o->state & 0xFF00;
    if (row == 6 && (int16_t)o->state != row) {
        n2o_rand(g);
        n2o_emit_sound(g, N2O_SND_OFFSPRING_NEAR, N2O_HOW_NOTE, N2O_BOTH);
        shots = 0;
    }
    o->state = (uint16_t)(shots | row);
}

/* 80038924, 80038A54: near, in the middle, or far. */
static void firefly_seen(n2o_object *o, int row)
{
    if (row < 8)
        o->sub = (uint8_t)((o->sub & 0x9F) | 0x80);
    else if (row >= 21)
        o->sub = (uint8_t)((o->sub & 0x5F) | 0x40);
    else
        o->sub |= 0x20;
}

/* 80036E18: a Colorado beetle wakes when it is seen far away. One that appears nearer sleeps until it comes round. */
static void colorado_seen(n2o_object *o, int row)
{
    if (o->timer == 50) {
        if (row < 22)
            return;
        o->timer = 22;
    }
    o->state++;
}

/* 80038850. In split screen a10 bit 0 picks the view the last boss watches; seen from both alike, either will do. */
static void last_boss_seen(const n2o_game *g, n2o_object *o, int ring)
{
    if (g->split) {
        const int32_t from = g->camera[o->a10 & 1 ? 0 : 1].next_z;
        if (n2o_wrap(g, n2o_ahead(g, from, o->z) + N2O_SEGMENT) / N2O_SEGMENT != ring)
            return;
    }
    o->a12 = (uint8_t)(ring + 1);
}

/* 8005AF88: drawing an object of these two groups moved its swing on by 12. It matters: widow and tarantula read it as
 * their distance. (The other thing drawing did, ending a boss's red flash, is in the rules, with the hit itself.) */
static void drawn(n2o_object *o)
{
    const int swing = o->flags & N2O_F_GROUPS;
    if (swing == 9 || swing == 10)
        o->timer = (int16_t)(o->timer + 12);
}

void n2o_enemy_seen(n2o_game *g, n2o_object *o, int ring)
{
    const int row = ring + 1;                       /* what the original's handlers were given */
    switch (o->type) {
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: case N2O_T_LADYBUG: hum(g, o, ring); break;
    case N2O_T_BEETLE_BLUE:
        shoot_or_wait(g, o, false);
        hum(g, o, ring);
        break;
    case N2O_T_BUTTERFLY: shoot_or_wait(g, o, o->boss != 0); break;
    case N2O_T_ANT: ant_seen(g, o, ring); break;
    case N2O_T_WASP: wasp_seen(g, o, row); break;
    case N2O_T_MOSQUITO: case N2O_T_FLY:            /* 8003851C: near, hold fire and forget the shots so far */
        o->sub = (uint8_t)(row >= 7 ? o->sub & 0xFD : (o->sub & 1) | 2);
        break;
    case N2O_T_COLORADO: colorado_seen(o, row); break;
    case N2O_T_WIDOW: case N2O_T_TARANTULA:         /* 800387A8 */
        hum(g, o, ring);
        o->timer = (int16_t)row;
        break;
    case N2O_T_TERMITE:                             /* 80035C00: it charges only in the middle distance */
        o->sub = (uint8_t)(row >= 6 && row < 21 ? o->sub | 1 : o->sub & 0xFC);
        hum(g, o, ring);
        break;
    case N2O_T_LOUSE:                               /* 800379C4: `state` is the ring at which it starts to roll up */
        if (!(o->state & 0x80) && row < o->state) {
            o->state |= 0x80;
            o->sub = 0;
        }
        break;
    case N2O_T_LAST_BOSS:
        hum(g, o, ring);
        last_boss_seen(g, o, ring);
        break;
    case N2O_T_FIREFLY: case N2O_T_FIREFLY_FLYING: firefly_seen(o, row); break;
    case N2O_T_MINE: o->timer++; break;             /* 80037388: its sparkle */
    default: break;
    }
    if (ring > 0)
        drawn(o);
}

/* ---------------------------------------------------------------- passed */

/* 80038EF8. One of 32 columns, not within two of any laser; the original asks only shots in the lasers' slots. */
static uint16_t free_lane(n2o_game *g)
{
    uint32_t taken = 0;
    for (int i = 2; i < 22; i++) {
        const n2o_object *laser = &g->objects[i];
        if (!n2o_object_active(laser))
            continue;
        const unsigned column = (laser->lane + 64u) >> 7;
        taken |= 0x1Fu << ((column - 2) & 31) | 0x1Fu >> ((column - 30) & 31);
    }
    const uint16_t lane = n2o_rand(g);
    unsigned column = (lane + 64u) >> 7;
    if (taken == 0xFFFFFFFFu || !(taken >> (column & 31) & 1))
        return lane;
    do
        column++;
    while (taken >> (column & 31) & 1);
    return (uint16_t)(column << 7);
}

/* 80038EF8, and 80039258 in split screen: 36 rings on, or 26 rings ahead of the view that needs it. */
static void come_round(n2o_game *g, n2o_object *o)
{
    int who = N2O_BOTH;
    if (g->split) {
        o->z = n2o_spawn_ahead(g, o->view >> 2 & 3);
        who = g->spawn_view < 2 ? g->spawn_view : N2O_BOTH;
    } else {
        n2o_move_z(g, o, 36 * N2O_SEGMENT);
    }
    o->lane = free_lane(g);
    n2o_emit_stripe(g, o->lane, o->type, who);
    n2o_object_jumped(o);
}

/* One more segment, up to 17 in the whole tube. The head goes on as far as ten segments' steps, so that the new one
 * lies where the head was. A slot after the head's is still to be stepped, hence nine. */
static void caterpillar_grow(n2o_game *g, n2o_object *head)
{
    if (g->caterpillars >= 17)
        return;
    n2o_object *body = n2o_object_new(g, N2O_POOL_ENEMY);
    if (!body)
        return;
    const uint8_t serial = body->serial;
    *body = *head;
    body->serial = serial;
    body->type = N2O_T_CATERPILLAR_BODY;
    body->model = 0x1C;
    body->health = 2;
    n2o_caterpillar_step(g, head, body > head ? 9 : 10);
    if (head->boss)
        g->boss_health += 2;
}

static void segment_moves(n2o_game *g, n2o_object *o, int32_t by)
{
    n2o_emit_stripe(g, o->lane, o->type, N2O_BOTH);
    n2o_move_z(g, o, by);
    n2o_object_jumped(o);
}

/* 80039408, 800395A8. Segments keep their lanes. In split screen the head takes all of its own along. */
static void caterpillar_passed(n2o_game *g, n2o_object *o)
{
    const bool head = o->type == N2O_T_CATERPILLAR;
    if (!g->split) {
        segment_moves(g, o, 36 * N2O_SEGMENT);
    } else if (head) {
        const int32_t by = n2o_ahead(g, o->z, n2o_spawn_ahead(g, o->view >> 2 & 3));
        for (int i = 32; i < 136; i++) {
            n2o_object *s = &g->objects[i];
            if (n2o_object_active(s) && s->state == o->state &&
                (s->type == N2O_T_CATERPILLAR || s->type == N2O_T_CATERPILLAR_BODY)) {
                segment_moves(g, s, by);
                s->view = 0;
            }
        }
    }
    if (head)
        caterpillar_grow(g, o);
}

/* 80039E50 and 8003A528, the switch for things behind. A butterfly or firefly in flight, a mine, a mushroom and an
 * offspring still being born are not in it: they stay and are met again a lap later. */
static bool dropped_behind(int type)
{
    switch (type) {
    case N2O_T_LAST_BOSS_SHOT: case N2O_T_COIN: case N2O_T_SPINNER: case N2O_T_BONUS_EGG: case N2O_T_DRILL:
    case N2O_T_WEB: case N2O_T_OFFSPRING: case N2O_T_WEB_SHOT: case N2O_T_LIGHTNING: case N2O_T_CHAIN_SHOT:
    case N2O_T_FIREWALL: case N2O_T_ZIGZAG_SHOT: case N2O_T_BEAM_SHOT: case N2O_T_HOMING_SHOT: case N2O_T_DISC_SHOT:
    case N2O_T_DISC_RESTING: case N2O_T_FAN_SHOT:
        return true;
    default:
        return false;
    }
}

static void beetle_passed(n2o_game *g, n2o_object *o)
{
    const bool yellow = o->type == N2O_T_BEETLE_YELLOW;
    if (yellow)
        o->sub = 0;
    come_round(g, o);
    o->type = yellow ? N2O_T_BEETLE_RED : N2O_T_BEETLE_BLUE;
    o->model = yellow ? 8 : 9;
}

/* A larva that was missed is a new insect. */
static void larva_passed(n2o_game *g, n2o_object *o)
{
    come_round(g, o);
    o->type = N2O_T_MOSQUITO;
    o->model = 0x49;
    n2o_population_add(g, 1);
}

static void louse_passed(n2o_game *g, n2o_object *o)
{
    const uint16_t r = n2o_rand(g);
    o->timer = (int16_t)r;
    o->state = (uint16_t)((r & 15) + 7);
    o->type = N2O_T_LOUSE;
    o->model = 0x69;
    come_round(g, o);
}

void n2o_enemy_passed(n2o_game *g, n2o_object *o)
{
    switch (o->type) {
    case N2O_T_ENEMY_SHOT: case N2O_T_COCOON_LOOSE: case N2O_T_WASP_SHOT: case N2O_T_ACID:
        n2o_emit_sound_stop(g, o);
        o->boss = 0;
        n2o_object_free(o);
        break;
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: beetle_passed(g, o); break;
    case N2O_T_LARVA: larva_passed(g, o); break;
    case N2O_T_LOUSE: case N2O_T_LOUSE_BALL: louse_passed(g, o); break;
    case N2O_T_CATERPILLAR: case N2O_T_CATERPILLAR_BODY: caterpillar_passed(g, o); break;
    case N2O_T_LAST_BOSS:
        o->a12 = 23;
        o->a10 &= ~0xC0;
        come_round(g, o);
        break;
    case N2O_T_CATERPILLAR_LOOSE:
        o->timer = 0;
        come_round(g, o);
        break;
    case N2O_T_FIREFLY:
        o->sub = 0;
        come_round(g, o);
        break;
    case N2O_T_BEETLE_BLUE: case N2O_T_SCORPION: case N2O_T_COCOON: case N2O_T_COCOON_FALLING: case N2O_T_BUTTERFLY:
    case N2O_T_WASP: case N2O_T_MOSQUITO: case N2O_T_COLORADO: case N2O_T_WIDOW: case N2O_T_LADYBUG:
    case N2O_T_TARANTULA: case N2O_T_ANT: case N2O_T_TERMITE: case N2O_T_FLY: case N2O_T_ENEMY_22:
        come_round(g, o);
        break;
    default:
        if (dropped_behind(o->type)) {
            o->boss = 0;
            n2o_object_free(o);
        }
        break;
    }
}

/* 8003CE00. The segments of caterpillar `id` come loose and count from now on; so does its head, if it is there. */
void n2o_caterpillar_split(n2o_game *g, int id)
{
    int loose = 0;
    for (int i = 32; i < 136; i++) {
        n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o) || o->state != (uint16_t)id)
            continue;
        if (o->type == N2O_T_CATERPILLAR_BODY) {
            o->timer = (int16_t)(id | 0x8000);
            loose++;
        } else if (o->type != N2O_T_CATERPILLAR) {
            continue;
        }
        o->type = N2O_T_CATERPILLAR_LOOSE;
    }
    n2o_population_add(g, loose);
}
