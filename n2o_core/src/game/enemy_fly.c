/* Module 4, enemies: the ones that fly, home on a ship, or move as a group. Distances per step. */
#include "enemy_private.h"

/* 8002EC84. `state` is its heading and is kept between "away" and "home"; which way it turns is sub bit 0. `timer` is
 * the height: from 0 it climbs, stays up for a random time, then comes down from -150 and lands at 0. */
enum { HEADING_HALF = 512, HOMEWARD = 50, AWAY = 300, UP = 150, LONG_ENOUGH = 2608 };

static void butterfly_turn(n2o_object *o, int by) { o->state = (uint16_t)(o->state + (o->sub & 1 ? by : -by)); }

static void butterfly_move(n2o_game *g, n2o_object *o, int away)
{
    const int full = g->speed_target + 23;
    int by = full;
    if (away < HOMEWARD)
        by = -23;
    else if (away <= AWAY)                          /* 16 bits, as in the original: at full speed it runs over, and
                                                       the insect drops back for a moment */
        by = (int16_t)((away - HOMEWARD) * full) / 256;
    n2o_move_z(g, o, by);
    const int side = away >= HEADING_HALF / 2 ? HEADING_HALF - away : away;
    if (o->timer >= 0)
        n2o_move_lane(o, (o->sub & 1 ? side : -side) >> 3);
}

void n2o_butterfly_fly_step(n2o_game *g, n2o_object *o)
{
    const int heading = o->state & 1023, away = heading >= HEADING_HALF ? 1024 - heading : heading;
    int up = o->timer;
    butterfly_move(g, o, away);
    if (up < 0) {
        up += 11;
        if (up >= 0) {
            o->type = N2O_T_BUTTERFLY;
            o->flags = 0x83B;
        }
        o->timer = (int16_t)up;
        return;
    }
    if (up >= UP && up <= UP + 10) {
        n2o_rand(g);                                /* it once chose a time here; the result is overwritten at once */
        up = UP + 11;
    }
    up += 11;
    if (up >= LONG_ENOUGH && away <= 32)
        up = -UP;
    else if (up >= LONG_ENOUGH)
        butterfly_turn(o, -10);
    else if (away < 490)
        butterfly_turn(o, 10);
    o->timer = (int16_t)up;
}

/* 8002EE94: creeps round the wall to its ship's lane, 11 lanes at most, wings beating, then waits there. */
void n2o_butterfly_wall_step(n2o_game *g, n2o_object *o)
{
    int who = g->players ? o->a12 & 1 : 0;
    if (g->players && !n2o_ship_there(g, who))
        who ^= 1;
    const int gap = ((o->lane - g->objects[who].lane) & 4095) >> 6;
    if (gap == 0) {
        o->timer = (int16_t)(o->timer - (o->timer >> 4));
        o->state = 0;
        return;
    }
    const int by = n2o_limit(gap - 32, 11);
    o->state = (uint16_t)(by * 4);
    n2o_move_lane(o, by);
    const int beat = (o->timer & 2047) + 34;
    o->timer = (int16_t)(beat > 256 ? beat - 512 : beat);
}

/* 8002F2A4. `sub` is one attack: 0 waits high above the wall, 1-17 comes down, 18 shoots, 37 is up and safe again, 54
 * ends it. The low byte of `state` is how many rings ahead it was seen (n2o_enemy_seen): it attacks from 6 to 20. */
static void wasp_shoot(n2o_game *g, n2o_object *o)
{
    n2o_object *shot = n2o_enemy_new(g, N2O_POOL_ENEMY_SHOT, N2O_T_WASP_SHOT, 0x51, 0x812, o);
    if (!shot)
        return;
    shot->timer = 80;
    n2o_emit_sound_at(g, N2O_SND_WASP_SHOT, N2O_HOW_FOLLOW | N2O_SOUND_SOFT, o);
    n2o_emit_effect(g, N2O_T_FX_SPRAY, o, N2O_BOTH, 0);
    o->state = (uint16_t)(o->state + 0x100);
}

void n2o_wasp_step(n2o_game *g, n2o_object *o)
{
    n2o_move_z(g, o, -40);
    o->timer = (int16_t)(o->timer + 5);
    const int seen = o->state & 0xFF;
    switch (o->sub) {
    case 0:
        if (seen < 6 || seen > 20 || !n2o_enemy_in_sights(g, o->lane))
            return;
        o->model = 77;
        o->flags = 0x830;                           /* low enough to be hit */
        break;
    case 18:
        o->model = 78;
        wasp_shoot(g, o);
        break;
    case 30: o->model = 77; break;
    case 36:
        o->model = 76;
        o->flags = 0x050;
        break;
    case 54: o->sub = 0; return;
    default: break;
    }
    o->sub++;
}

/* 8002E560. On the wall it sways until n2o_enemy_seen sets sub bit 7: near. Then it turns away and takes off. */
void n2o_firefly_wall_step(n2o_game *g, n2o_object *o)
{
    if (!(o->sub & 0x80)) {
        o->timer = (int16_t)(o->timer + 40);
        const int sway = n2o_cosine(g, o->timer) >> 6;
        o->state = (uint16_t)sway;
        n2o_move_lane(o, n2o_shift_in(sway, 2));
        return;
    }
    int heading = o->state & 1023;
    if (heading < 512) {
        n2o_move_lane(o, 20);
        heading = heading + 15 > 512 ? 512 : heading + 15;
    } else {
        n2o_move_lane(o, -20);
        heading = heading - 15 < 512 ? 512 : heading - 15;
    }
    o->state = (uint16_t)heading;
    if (heading == 512) {
        o->type = N2O_T_FIREFLY_FLYING;
        o->flags = 0x05B;
        o->timer = 0;
        o->link = 0;
        n2o_emit_sound(g, N2O_SND_FIREFLY, N2O_HOW_NOTE, N2O_BOTH);
    }
}

/* Far enough ahead (sub bit 6): down to the wall, turning back to the player, and settle. */
static void firefly_land(n2o_game *g, n2o_object *o)
{
    if (o->link)
        o->link = (uint16_t)(o->link < 20 ? 0 : o->link - 20);
    int heading = o->state & 1023;
    if (heading < 512) {
        n2o_move_lane(o, -20);
        heading = heading < 15 ? 0 : heading - 15;
    } else {
        n2o_move_lane(o, 20);
        heading = heading + 15 > 1024 ? 0 : heading + 15;
    }
    o->state = (uint16_t)heading;
    if (heading == 0) {
        o->type = N2O_T_FIREFLY;
        o->sub = 0;
        o->flags = 0x83B;
        o->timer = 0;
        n2o_emit_sound(g, N2O_SND_FIREFLY, N2O_HOW_PLAIN, N2O_BOTH);
    }
}

/* 8002E314. `link` is the height above the wall. In the middle distance (sub bit 5) it leaves a dazzling light behind
 * now and then; the original kept only one light at a time, which is for whoever shows it. */
void n2o_firefly_fly_step(n2o_game *g, n2o_object *o)
{
    if (o->sub & 0x40) {
        firefly_land(g, o);
        return;
    }
    if (o->sub & 0x20) {
        if (o->a12 < 17) {
            o->a12++;
        } else {
            o->a12 = 0;
            if (!(n2o_rand(g) & 0x801))
                n2o_emit_effect(g, N2O_T_FX_FIREFLY_LIGHT, o, N2O_BOTH, 0x50);
        }
    }
    if (o->link < 256)
        o->link = (uint16_t)(o->link + 20);
    n2o_move_z(g, o, g->speed_target + 40);
    o->timer = (int16_t)(o->timer + 35);
    const int sway = n2o_cosine(g, o->timer) >> 6;
    o->state = (uint16_t)(512 - sway);
    n2o_move_lane(o, n2o_shift_in(sway, 1));
}

/* 8002DB00. Comes 50 nearer per step and turns to the nearer ship, 120 lanes at most, smoothed by an eighth. More
 * than eight rings ahead it turns away instead, at half the rate. */
void n2o_ladybug_step(n2o_game *g, n2o_object *o)
{
    const n2o_object *ship = &g->objects[n2o_enemy_target(g, o->lane)];
    const int32_t half = g->tube_length >> 1;
    int32_t away = o->z - ship->z;
    int turn = 2 * n2o_limit(n2o_lane_gap(o->lane, ship->lane), 60);
    if (away > half)
        away -= g->tube_length;
    if (away < -half)
        away += g->tube_length;
    if (away > 8 * N2O_SEGMENT)
        turn = (-turn / 2) & ~1;
    const int lean = o->timer - n2o_shift_in(o->timer - turn, 3);
    o->timer = (int16_t)lean;
    o->state = (uint16_t)lean;
    n2o_move_z(g, o, -50);
    n2o_move_lane(o, lean >> 2);
}

/* 8002DF0C: keeps its place behind the leader, 30 units and 15 lanes per step at most. */
static void ant_follow(n2o_game *g, n2o_object *o)
{
    static const int16_t k_place[8][2] = {          /* 8008ED64: lanes to the side, units ahead */
        { 0, 0 }, { 300, 600 }, { -300, 600 }, { 600, 1200 }, { -600, 1200 }, { 0, 0 }, { 0, 0 }, { 0, 0 }
    };
    if (o->link == 0)
        return;
    const n2o_object *leader = &g->objects[o->link / 32u];
    const int16_t *place = k_place[o->timer >> 8 & 7];
    int32_t z = leader->z + place[1];
    if (2 * z < o->z)                               /* the leader has crossed the seam already */
        z += g->tube_length;
    const int lanes = n2o_lane_gap(0, leader->lane - place[0] - o->lane);
    o->state = leader->state;
    n2o_move_z(g, o, n2o_limit(z - o->z, 30));
    n2o_move_lane(o, n2o_limit(lanes == -2048 ? 2048 : lanes, 15));
}

/* 80033690, case 17. `timer` = place in the group << 8 | group. The group counts as three: leader, first and third. */
bool n2o_ant_step(n2o_game *g, n2o_object *o)
{
    const int place = o->timer >> 8 & 7;
    if (place) {
        ant_follow(g, o);
        return place & 1;
    }
    const int sway = n2o_cosine(g, o->a12++ * 16) >> 6;
    n2o_move_z(g, o, 5);
    o->state = (uint16_t)sway;
    n2o_move_lane(o, n2o_shift_in(sway, 2));
    return true;
}

/* 8002EB50. Head and segments run the same track one after the other: `timer` is phase << 12 | angle, `sub` the steps
 * left in a phase. 1 and 3 go straight round the wall, 2 and 0 are the half circles between them, 4 waits. */
static void caterpillar_curve(n2o_game *g, n2o_object *o, int angle)
{
    n2o_move_z(g, o, -(n2o_cosine(g, angle + 3072) >> 7));
    n2o_move_lane(o, -(n2o_sine(g, angle + 3072) >> 8));
}

static void caterpillar_once(n2o_game *g, n2o_object *o)
{
    int phase = o->timer >> 12, angle = o->timer & 4095;
    switch (phase) {
    case 4:
        if (--o->sub == 0) {
            phase = 1;
            o->sub = 64;
        }
        break;
    case 1:
        n2o_move_lane(o, 20);
        if (--o->sub == 0)
            phase = 2;
        break;
    case 3:
        n2o_move_lane(o, -20);
        if (--o->sub == 0)
            phase = 0;
        break;
    case 2:
    case 0:
        angle += phase ? 20 : -20;
        if (phase ? angle < 2048 : angle >= 0) {
            caterpillar_curve(g, o, angle);
            break;
        }
        angle = phase ? 2048 : 0;
        phase = phase ? 3 : 1;
        o->sub = 100;
        break;
    default: break;
    }
    o->timer = (int16_t)(phase * 4096 | angle);
}

void n2o_caterpillar_step(n2o_game *g, n2o_object *o, int steps)
{
    while (steps-- > 0)
        caterpillar_once(g, o);
}

/* 8002D568. Asleep while `timer` is 50; n2o_enemy_seen wakes it far ahead. Then it bursts as a ship comes to it. */
void n2o_colorado_step(n2o_game *g, n2o_object *o)
{
    if (o->timer == 50)
        return;
    int32_t near[2] = { g->tube_length, g->tube_length };
    for (int who = 0; who < 2; who++) {
        const int32_t d = o->z - g->objects[who].z + 256;
        if (n2o_ship_there(g, who))
            near[who] = d < 0 ? d + g->tube_length : d;
    }
    const int who = near[1] < near[0], rings = near[who] >> 9;
    if (rings >= 24)
        return;
    o->timer = (int16_t)(rings + 2);
    if (rings > 0)
        return;
    for (int side = 0; side < 2; side++) {
        n2o_object *cloud = n2o_enemy_new(g, N2O_POOL_HAZARD, N2O_T_CLOUD, 0x38, 0x881B, o);
        if (!cloud)
            continue;
        cloud->a10 = (int16_t)(g->split ? g->speed_target_split[who] : g->speed_target);
        cloud->sub = (uint8_t)side;
    }
    n2o_emit_sound_at(g, N2O_SND_COLORADO, N2O_HOW_AT, o);
    n2o_emit_effect(g, N2O_T_FX_COLORADO, o, N2O_BOTH, 0);
    n2o_object_free(o);
}

/* Five shots in a fan. */
static void last_boss_fire(n2o_game *g, n2o_object *o)
{
    int spread = -60;
    for (int i = 0; i < 5; i++) {
        n2o_object *shot = n2o_enemy_new(g, N2O_POOL_HAZARD, N2O_T_LAST_BOSS_SHOT, 0x91, 0x81B, o);
        if (!shot)
            continue;
        shot->state = (uint16_t)spread;
        shot->a10 = (int16_t)(32 * n2o_object_slot(g, o));      /* whose it is, for drawing */
        spread += 30;
    }
    n2o_emit_sound_at(g, N2O_SND_ACID, N2O_HOW_FOLLOW, o);
    o->timer = 1;
}

/* It hides when a player comes near (a12 = rings ahead, from n2o_enemy_seen) and flies on ahead until 20 rings lie
 * between. sub bit 1: hiding. a10 bit 0: whose view a12 follows, bits 6 and 7: has turned to the other, has hidden. */
static void last_boss_hide(n2o_game *g, n2o_object *o)
{
    if (o->sub & 2) {
        if (o->a12 >= 21) {
            o->sub &= 0xFD;
            o->a12 = 10;
            if (!(o->a10 & 64))
                o->a10 = (int16_t)((o->a10 ^ 1) | 64);
        }
        o->state = (uint16_t)(o->state + 10);
        n2o_move_z(g, o, 15 + g->speed_target);
        return;
    }
    if (o->a12 < 5 && (!g->split || !(o->a10 & 128))) {
        o->sub |= 2;
        o->a12 = 2;
        if (g->split)
            o->a10 |= 128;
    }
    o->state = (uint16_t)(o->state - 5);
}

/* 8002D804. `timer` runs from 1 to 416 after a volley, by 10; meanwhile it stays in its lane. */
void n2o_last_boss_step(n2o_game *g, n2o_object *o)
{
    if (o->timer) {
        const int after = o->timer + 10;
        o->timer = (int16_t)((uint32_t)after > 416 ? 0 : after);
    } else if (!(n2o_rand(g) & 0x2CA)) {
        last_boss_fire(g, o);
    } else {
        const int who = n2o_enemy_target(g, o->lane);
        n2o_move_lane(o, n2o_limit(n2o_lane_gap(o->lane, g->objects[who].lane), 30));
    }
    last_boss_hide(g, o);
}
