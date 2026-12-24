/* The computer as a player of a network game, on either side: it flies as in the title and agrees to every page. For the
 * tests, and to try a connection with nobody at the other machine. */
#include "n2o/net.h"

#include "../game/rules_local.h"

static uint32_t buttons_for(const n2o_menu *own, uint16_t actions)
{
    uint32_t held = 0;
    for (int i = 0; i < 11; i++)
        if (actions >> i & 1)
            held |= own->buttons[0][i];
    return held;
}

n2o_pad n2o_net_pilot(const n2o_menu *shown, const n2o_menu *own, n2o_game *g, int who)
{
    enum { PAGE_WAIT = 40, BRAKE_EVERY = 2500, BRAKE_STEPS = 100 };
    n2o_pad pad = { 0 };
    if (n2o_menu_active(shown)) {
        const bool press = shown->clock % PAGE_WAIT == 0 && shown->page != N2O_PAGE_PAUSED;
        pad.held = !press ? 0 : shown->page == N2O_PAGE_NAME ? N2O_PAD_TRIANGLE : N2O_PAD_CROSS;
        return pad;
    }
    if (!n2o_object_active(&g->objects[who]) || (g->state != N2O_STATE_PLAY && g->state != N2O_STATE_FADE))
        return pad;
    uint16_t act = n2o_pilot(g, who);
    /* Two ships at one speed with every insect between them would fly like that for ever: test_play.c. */
    if (who == 0 && g->clock % BRAKE_EVERY > BRAKE_EVERY - BRAKE_STEPS)
        act |= N2O_ACT_BRAKE;
    pad.held = buttons_for(own, act);
    return pad;
}
