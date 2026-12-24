/* Module 5: the computer's pilot, behind the title and in the demonstration. It looks at what lies up to 20 rings
 * ahead in 32 columns of 128 lanes, column 0 its own and the numbers growing to the left (greater lanes). */
#include "n2o/game/ship.h"
#include "rules_local.h"

enum {
    SEEN_MAX = 40,
    LOOK_BACK = 0x400, LOOK_AHEAD = 0x2800,
    CLOSE = 0xC00, NEAR = 0x1000, AIM = 0x1400,      /* distances from two rings behind the ship */
    LASER_READY = 13, SPECIAL_READY = 7, IDLE_SHOT = 25     /* steps since the last shot, in attract_memory */
};
typedef struct { const n2o_object *o; uint32_t distance; } sighting;

static uint32_t column(uint32_t c) { return 1u << (c & 31); }
static uint32_t three(uint32_t c) { return column(c) | column(c + 1) | column(c - 1); }
static uint32_t five(uint32_t c) { return three(c) | column(c + 2) | column(c - 2); }

/* 80027938: nearest first. A crate counts as twice as far. */
static int look(const n2o_game *g, const n2o_object *ship, sighting seen[SEEN_MAX])
{
    int n = 0;
    const int32_t base = ship->z - LOOK_BACK;
    for (int i = 22; i < N2O_OBJECTS && n < SEEN_MAX - 1; i++) {
        const n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o) || o->type >= N2O_T_FX_LASER_HIT)
            continue;
        int32_t d = o->z - base;
        if (d < -(g->tube_length >> 1))
            d += g->tube_length;
        if (o->type == N2O_T_CRATE)
            d *= 2;
        if ((uint32_t)d >= LOOK_AHEAD)
            continue;
        int at = n++;
        for (; at > 0 && (uint32_t)d < seen[at - 1].distance; at--)
            seen[at] = seen[at - 1];
        seen[at] = (sighting){ o, (uint32_t)d };
    }
    return n;
}

static bool worth_taking(const n2o_object *o)
{
    return o->type == N2O_T_COIN || o->type == N2O_T_CRATE || o->type == N2O_T_OFFSPRING;
}

/* The columns a web's closed sectors fill. */
static uint32_t web_columns(const n2o_object *o, uint32_t c, bool wide)
{
    uint32_t closed = 0;
    for (int i = 0; i < 8; i++, c += 4)
        if (!(o->sub >> i & 1))
            closed |= wide ? five(c) : three(c);
    return closed;
}

static uint32_t column_of(const n2o_object *o, int lane) { return ((uint32_t)(o->lane - lane + 64) & 4095) >> 7; }

/* The first half of 8002726C: which way out of danger is shorter, N2O_ACT_LEFT, RIGHT or 0. Shoots at what is in line. */
static uint16_t dodge(n2o_game *g, const sighting *seen, int n, int lane, uint16_t *act)
{
    uint32_t danger = 0;
    if (seen[0].distance >= CLOSE)
        return 0;
    for (int i = 0; i < n && seen[i].distance <= NEAR; i++) {
        const n2o_object *o = seen[i].o;
        const uint32_t c = column_of(o, lane);
        if (worth_taking(o) || o->type == N2O_T_MUSHROOM)
            continue;
        if (c == 0 && g->attract_memory >= LASER_READY && o->type != N2O_T_ENEMY_SHOT && o->type != N2O_T_WASP_SHOT &&
            o->type != N2O_T_COCOON) {
            *act |= N2O_ACT_LASER;
            g->attract_memory = o->type == N2O_T_MINE ? 6 : 0;
        }
        const bool wide = seen[i].distance < CLOSE;
        if (o->type == N2O_T_WEB) {
            /* A closed sector straight ahead: shoot, whichever sector the web's own column is. */
            for (uint32_t s = 0; s < 8; s++)
                if (!(o->sub >> s & 1) && ((c + 4 * s) & 31) == 0 && g->attract_memory >= LASER_READY) {
                    *act |= N2O_ACT_LASER;
                    g->attract_memory = 0;
                }
            danger |= web_columns(o, c, wide);
        } else {
            danger |= wide ? five(c) : three(c);
        }
    }
    if (!(danger & 1))
        return 0;
    /* Walk outwards from column 0 both ways until one side is free. */
    uint32_t left = danger >> 1 & 0xFFFF, right = danger & 0xFFFF0000u;
    while (left & 1) {
        if (!(right & 0x80000000u))
            return N2O_ACT_RIGHT;
        left >>= 1;
        right <<= 1;
    }
    return N2O_ACT_LEFT;
}

/* Which way to a wanted column without passing a danger, or 0. Already there, or on both sides of it: 0. */
static uint16_t way_to(uint32_t wanted, uint32_t danger)
{
    if ((wanted & 0x80000003u) == 0x80000003u)
        return 0;
    uint32_t left = wanted >> 1, left_danger = danger >> 1, right = wanted, right_danger = danger;
    if (!left)
        return 0;
    while (left || right) {
        if (left_danger)
            left = 0;
        else if (left & 1)
            return N2O_ACT_LEFT;
        if (right_danger & 0xC0000000u)
            right = 0;
        else if (right & 0x80000000u)
            return N2O_ACT_RIGHT;
        left >>= 1;
        left_danger >>= 1;
        right <<= 1;
        right_danger <<= 1;
    }
    return 0;
}

/* The second half: from the farthest to the nearest, so the nearest target it can reach wins. */
static uint16_t approach(n2o_game *g, const sighting *seen, int n, int lane, uint16_t *act)
{
    uint16_t way = 0;
    for (int i = n - 1; i >= 0; i--) {
        const n2o_object *o = seen[i].o;
        const uint32_t distance = seen[i].distance;
        uint32_t offset = (uint32_t)(o->lane - lane + 64), wanted = 0, danger = 0;
        const uint32_t c = (offset & 4095) >> 7;
        if (worth_taking(o) || (o->type == N2O_T_MUSHROOM && o->model == 0x74)) {
            if (distance < NEAR)
                wanted = three(c);
        } else {
            if (distance < NEAR)
                danger = o->type == N2O_T_WEB ? web_columns(o, c, true) : five(c);
            if (o->type == N2O_T_COCOON) {          /* it circles: aim where it will be */
                const uint32_t lead = (distance >> 5) - 64;
                offset += o->timer & 1 ? 0u - lead : lead;
            }
            const uint32_t aim = (offset & 4095) >> 7;
            if (aim == 0 && g->attract_memory >= LASER_READY) {
                g->attract_memory = 0;
                *act |= N2O_ACT_LASER;
            } else if (aim == 0 && g->attract_memory >= SPECIAL_READY) {
                *act |= N2O_ACT_SPECIAL;
            }
            const bool behind = aim >= 9 && aim < 24;       /* on the far side of the tube: only from afar */
            if ((!behind || distance >= AIM) && o->type != N2O_T_ENEMY_SHOT && o->type != N2O_T_WASP_SHOT)
                wanted = three(aim);
            if (distance < NEAR)
                danger |= five(aim);
        }
        const uint16_t found = way_to(wanted, danger);
        if (found)
            way = found;
    }
    return way;
}

static uint16_t decide(n2o_game *g, const sighting *seen, int n, int lane, uint16_t act)
{
    const uint16_t sides = N2O_ACT_LEFT | N2O_ACT_RIGHT;
    uint16_t way = dodge(g, seen, n, lane, &act);
    if (g->player[0].shield_time > 180)     /* always the first ship's, also when the second is flown */
        way = 0;
    if (!way)
        way = approach(g, seen, n, lane, &act);
    if (g->attract_memory >= IDLE_SHOT) {
        act |= N2O_ACT_LASER;
        g->attract_memory = LASER_READY;
    }
    act |= way;
    return (act & sides) == sides ? (uint16_t)(act & ~sides) : act;
}

uint16_t n2o_pilot(n2o_game *g, int who)
{
    sighting seen[SEEN_MAX];
    const n2o_object *ship = &g->objects[who];
    g->attract_memory++;
    const int n = look(g, ship, seen);
    if (!n)
        return 0;
    uint16_t act = decide(g, seen, n, ship->lane, 0);
    if (act & (N2O_ACT_LEFT | N2O_ACT_RIGHT)) {     /* once more from where that would bring it */
        const int turn = g->player[0].turn;
        const int lane = ship->lane + (act & N2O_ACT_LEFT ? turn : 0) - (act & N2O_ACT_RIGHT ? turn : 0);
        act = decide(g, seen, n, lane, act);
    }
    return act;
}
