#include "n2o/game/events.h"

void n2o_events_clear(n2o_game *g) { g->event_count = g->events_lost = 0; }

void n2o_emit(n2o_game *g, n2o_event e)
{
    if (g->event_count < N2O_EVENTS_MAX)
        g->events[g->event_count++] = e;
    else
        g->events_lost++;
}

static n2o_event at_object(const n2o_game *g, int kind, int a, const n2o_object *o, int who, int32_t b)
{
    return (n2o_event){ .kind = (uint8_t)kind, .who = (uint8_t)who, .a = (uint8_t)a, .b = b,
                        .slot = o ? (uint8_t)n2o_object_slot(g, o) : N2O_NO_SLOT,
                        .z = o ? o->z : 0, .lane = o ? o->lane & 4095 : 0 };
}

void n2o_emit_effect(n2o_game *g, int type, const n2o_object *o, int who, int32_t number)
{
    n2o_emit(g, at_object(g, N2O_EV_EFFECT, type, o, who, number));
}

void n2o_emit_effect_at(n2o_game *g, int type, int32_t z, int lane, int who, int32_t number)
{
    n2o_emit(g, (n2o_event){ .kind = N2O_EV_EFFECT, .who = (uint8_t)who, .a = (uint8_t)type, .slot = N2O_NO_SLOT,
                             .b = number, .z = n2o_wrap(g, z), .lane = (uint16_t)(lane & 4095) });
}

void n2o_emit_sound(n2o_game *g, int sound, n2o_sound_how how, int who)
{
    n2o_emit(g, at_object(g, N2O_EV_SOUND, sound, NULL, who, (int32_t)how));
}

void n2o_emit_sound_at(n2o_game *g, int sound, n2o_sound_how how, const n2o_object *o)
{
    n2o_emit(g, at_object(g, N2O_EV_SOUND, sound, o, N2O_BOTH, (int32_t)how));
}

void n2o_emit_sound_stop(n2o_game *g, const n2o_object *o)
{
    n2o_emit(g, at_object(g, N2O_EV_SOUND_STOP, 0, o, N2O_BOTH, 0));
}

void n2o_emit_rumble(n2o_game *g, int who, int strength, int steps)
{
    n2o_emit(g, at_object(g, N2O_EV_RUMBLE, strength, NULL, who, steps));
}

void n2o_emit_popup(n2o_game *g, n2o_popup popup, int32_t number, int who, int32_t ahead)
{
    n2o_event e = at_object(g, N2O_EV_POPUP, (int)popup, NULL, who, number);
    e.z = ahead;
    n2o_emit(g, e);
}

void n2o_emit_stripe(n2o_game *g, int lane, int type, int who)
{
    n2o_event e = at_object(g, N2O_EV_STRIPE, type, NULL, who, 0);
    e.lane = (uint16_t)(lane & 4095);
    n2o_emit(g, e);
}
