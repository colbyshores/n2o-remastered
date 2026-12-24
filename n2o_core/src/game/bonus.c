/* Module 5: the bonus stage. */
#include "rules_local.h"

/* 8003F498: eggs and spinners by turns, 26 rings ahead, inside the edges of the open tube, ever faster. The objects
 * were stepped just before. A full pool: tried again in the next step. */
void n2o_bonus_step(n2o_game *g)
{
    if (g->pickup_timer) {
        g->pickup_timer--;
        return;
    }
    n2o_object *o = n2o_object_new(g, N2O_POOL_ENEMY);
    if (!o)
        return;
    const bool egg = g->bonus_turn & 1;
    const uint32_t margin = egg ? 100 : 50, width = (uint32_t)(g->range_max - g->range_min) - 2 * margin;
    const uint32_t place = (width * n2o_rand(g)) >> 16;
    o->type = egg ? N2O_T_BONUS_EGG : N2O_T_SPINNER;
    o->flags = egg ? 0x8830 : 0x883B;
    o->model = egg ? 0x80 : 0x84;
    o->state = 0;
    o->boss = 0;
    o->z = n2o_wrap(g, g->camera[0].z + 26 * N2O_SEGMENT);
    o->lane = (uint16_t)(place + margin + (uint32_t)g->range_min);
    g->bonus_turn++;
    const int32_t gap = g->pickup_gap - 1;
    g->pickup_timer = (gap >> 2) - (gap >> 5);
    if (gap >= 49)
        g->pickup_gap = gap;
}

/* 8004C528: the falling tone after a bonus stage, lower every 12 steps until 0x270. The pitch goes in the event's b,
 * above 16 bits. */
void n2o_fall_step(n2o_game *g)
{
    if (!g->fall_note)
        return;
    if (--g->fall_timer)
        return;
    const int note = g->fall_note - 0x80;
    g->fall_note = (uint16_t)(note >= 0x270 ? note : 0);
    if (g->fall_note)
        n2o_emit(g, (n2o_event){ .kind = N2O_EV_SOUND, .who = N2O_BOTH, .a = N2O_SND_FALL, .slot = N2O_NO_SLOT,
                                 .b = N2O_HOW_PLAIN | note << 16 });
    g->fall_timer = 12;
}
