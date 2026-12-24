/* Shared by test_ship.c and test_weapon.c: compares the events of a step with what the original did instead, which was to
 * call the sound code and to put effect objects into the pool. */
#ifndef N2O_TEST_PLAY_CHECK_H
#define N2O_TEST_PLAY_CHECK_H

#include "diff.h"
#include "n2o/game/events.h"

#include <string.h>

static int play_differences;                /* added to the case by returning a wrong result: see play_result */

static uint32_t after_object(int slot, uint32_t at, int bytes) { return n2o_diff_after(0x252C + 32 * (uint32_t)slot + at, bytes); }

static void take_original(n2o_object *o, int slot)
{
    o->type = (uint8_t)after_object(slot, 4, 1);
    o->sub = (uint8_t)after_object(slot, 5, 1);
    o->timer = (int16_t)after_object(slot, 8, 2);
    o->state = (uint16_t)after_object(slot, 10, 2);
    o->model = (int16_t)after_object(slot, 12, 2);
    o->boss = (uint8_t)after_object(slot, 14, 1);
    o->health = (uint8_t)after_object(slot, 15, 1);
    o->a10 = (int16_t)after_object(slot, 16, 2);
    o->a12 = (uint8_t)after_object(slot, 18, 1);
    o->view = (uint8_t)after_object(slot, 19, 1);
    o->z = (int32_t)after_object(slot, 20, 4);
    o->lane = (uint16_t)after_object(slot, 24, 2);
    o->link = (uint16_t)after_object(slot, 26, 2);
}

static bool has_effect(const n2o_game *g, int type, int32_t z, int lane)
{
    for (int i = 0; i < g->event_count; i++)
        if (g->events[i].kind == N2O_EV_EFFECT && g->events[i].a == type && g->events[i].z == z && g->events[i].lane == (lane & 4095))
            return true;
    return false;
}

/* Where the original has an effect object, ours has an event and a free slot. What a free slot holds does not matter,
 * except its flags: they are compared as usual. */
static void check_effects(n2o_game *g)
{
    for (int i = 0; i < N2O_OBJECTS; i++) {
        n2o_object *o = &g->objects[i];
        const uint32_t flags = after_object(i, 6, 2);
        const int type = (int)after_object(i, 4, 1);
        if (n2o_object_active(o))
            continue;
        if ((flags & N2O_F_ACTIVE) && n2o_type_is_effect(type)) {
            if (!has_effect(g, type, (int32_t)after_object(i, 20, 4), (int)after_object(i, 24, 2))) {
                if (play_differences++ < 5)
                    printf("    no event for effect %02X in slot %d\n", type, i);
                continue;
            }
            o->flags = (uint16_t)flags;
        }
        take_original(o, i);
    }
}

/* One call into the original's sound code against one event; false: not a sound. */
static bool same_sound(const n2o_game *g, const n2o_diff_call *c, const n2o_event *e, bool *same)
{
    const int how = e->b & N2O_HOW_MASK;
    switch (c->address) {
    case 0x8004C110: *same = how == N2O_HOW_SHIP && e->a == c->arg[0]; return true;
    case 0x8004C504: *same = how == N2O_HOW_PLAIN && e->a == c->arg[0]; return true;
    case 0x8004C1B8: *same = how == (c->arg[2] > c->arg[3] ? N2O_HOW_LEFT : N2O_HOW_RIGHT) && e->a == c->arg[0]; return true;
    case 0x8004C6AC: *same = how == N2O_HOW_BANG && e->a == c->arg[1] && e->z == (int32_t)c->arg[2]; return true;
    case 0x8004DB58:
        *same = how == N2O_HOW_AT && e->a == c->arg[1] && n2o_diff_address(g, &g->objects[e->slot]) == (int32_t)c->arg[2] && !c->arg[3];
        return true;
    default: return false;
    }
}

static void check_sounds(const n2o_game *g, const n2o_diff_case *c)
{
    static const n2o_event none = { .slot = 0, .a = 0xFF };
    int at = 0;
    if (c->calls == 32)
        return;                             /* the list may have been cut */
    for (int i = 0; i < c->calls; i++) {
        bool same;
        if (!same_sound(g, &c->call[i], &none, &same))
            continue;
        while (at < g->event_count && g->events[at].kind != N2O_EV_SOUND)
            at++;
        same_sound(g, &c->call[i], at < g->event_count ? &g->events[at] : &none, &same);
        if (!same && play_differences++ < 5)
            printf("    sound %08X %u differs\n", c->call[i].address, c->call[i].arg[c->call[i].address == 0x8004DB58]);
        at++;
    }
    for (; at < g->event_count; at++)
        if (g->events[at].kind == N2O_EV_SOUND && play_differences++ < 5)
            printf("    sound %02X too many\n", g->events[at].a);
}

#endif
