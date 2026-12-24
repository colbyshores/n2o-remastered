/* Module 5: messages in big letters, and when a help popup stops the game. */
#include "rules_local.h"

/* The original put one object per letter `ahead` units in front of the ship; here it is one event, measured from the
 * camera. */
static void popup(n2o_game *g, n2o_popup what, int32_t number, int who, int32_t ahead)
{
    const int view = g->split && who == 1 ? 1 : 0;
    n2o_emit_popup(g, what, number, who, ahead + g->camera[view].dist);
}

void n2o_popup_number(n2o_game *g, n2o_popup what, int32_t number, int who) { popup(g, what, number, who, 0x1E00); }
void n2o_popup_life(n2o_game *g, int who) { popup(g, N2O_POPUP_LIFE, who + 1, who, 0x3000); }
void n2o_popup_level(n2o_game *g) { popup(g, N2O_POPUP_LEVEL, g->stage + 1, N2O_BOTH, 0x1E00); }
void n2o_popup_boss(n2o_game *g) { popup(g, N2O_POPUP_BOSS, 0, N2O_BOTH, 0x1E00); }
void n2o_popup_crash(n2o_game *g, int who) { popup(g, N2O_POPUP_CRASH, 0, who, 0x1C00); }

/* ---------------------------------------------------------------- help */

/* help_code: -2 switched on but not in play, -1 switched off, 0 waiting for something to explain; above 0 the text's
 * number (9 bits) and, above it, how many steps to wait. A delay without a number only holds help back. */
enum { CODE_BITS = 9, CODE_MASK = (1 << CODE_BITS) - 1 };

void n2o_help_ask(n2o_game *g, int code, int slot)
{
    if (g->help_code != 0 || g->help_seen[code])
        return;
    g->help_code = code;
    g->help_slot = (int16_t)slot;
}

/* 8003B210, the table at 8007F83C. */
static int help_of(int type)
{
    switch (type) {
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: case N2O_T_BEETLE_BLUE: return 0x02;
    case N2O_T_SCORPION: return 0x05;
    case N2O_T_COCOON: case N2O_T_COCOON_FALLING: return 0x04;
    case N2O_T_BUTTERFLY: return 0x0E;
    case N2O_T_WASP: return 0x0D;
    case N2O_T_MOSQUITO: return 0x0F;
    case N2O_T_COLORADO: return 0x27;
    case N2O_T_WIDOW: return 0x10;
    case N2O_T_LADYBUG: return 0x24;
    case N2O_T_TARANTULA: return 0x26;
    case N2O_T_ANT: return 0x28;
    case N2O_T_TERMITE: return 0x25;
    case N2O_T_FLY: return 0x12;
    case N2O_T_LOUSE: return 0x13;
    case N2O_T_MUSHROOM: return 0x15;
    case N2O_T_LAST_BOSS: return 0x2B;
    case N2O_T_COIN: return 0x06;
    case N2O_T_CRATE: return 0x0C;
    case N2O_T_BONUS_EGG: return 0x2A;
    case N2O_T_CATERPILLAR: return 0x14;
    case N2O_T_FIREFLY: return 0x29;
    case N2O_T_DRILL: return 0x16;
    case N2O_T_EGG: return 0x01;
    default: return 0;
    }
}

void n2o_help_seen(n2o_game *g, const n2o_object *o, int type, int ring)
{
    if (g->help_code != 0 || ring < 6 || ring >= 20)
        return;
    const int code = help_of(type);
    if (code)
        n2o_help_ask(g, code, n2o_object_slot(g, o));
}

/* The start of 8002CA04, run at the end of a frame while a code waits. Module 7 shows the text and answers. */
void n2o_help_step(n2o_game *g)
{
    if (g->help_code <= 0 || (g->pause_flags & N2O_PAUSE_OPTIONS))
        return;
    if (g->help_code >> CODE_BITS) {
        g->help_code -= CODE_MASK + 1;
        return;
    }
    g->pause_flags |= N2O_PAUSE_HELP;
    if (g->help_code < (int)sizeof g->help_seen)
        g->help_seen[g->help_code] = 1;
}

void n2o_help_done(n2o_game *g)
{
    g->pause_flags &= (uint16_t)~N2O_PAUSE_HELP;
    g->help_slot = -1;
    if (g->help_code > 0)
        g->help_code = 0;
}

void n2o_pause_set(n2o_game *g, n2o_pause flags, bool on)
{
    g->pause_flags = (uint16_t)(on ? g->pause_flags | flags : g->pause_flags & ~flags);
}
