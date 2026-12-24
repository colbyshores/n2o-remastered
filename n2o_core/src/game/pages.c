/* Module 7: the pages of 8006761C that are not options: the main menu, ships, levels, what follows a level, scores,
 * codes and credits. Each has what happens when it opens, a step, and its picture. */
#include "menu_local.h"
#include "view_local.h"

#include "n2o/game/rules.h"
#include "n2o/game/sound.h"
#include "n2o/game/weapon.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------- the wheel */

enum { WHEEL_MOVE = 10, WHEEL_CAUGHT = 0x45, WHEEL_GAP = 512, MAIN_LINES = 8, OPTION_LINES = 6 };
/* Main menu 800904E8 and options 800905E4, without the pages of the memory card and of the television's edges. The wheel
 * keeps the original's eight places; it turns past the empty ones. 0: the port's own page, of the network or of its options. */
static const uint16_t k_main[MAIN_LINES] = { 122, 123, 124, 126, 127, 340, 173, 0 };
static const uint16_t k_options[OPTION_LINES] = { 128, 133, 134, 130, 154, 0 };

int n2o_wheel_line(const n2o_menu *m, int which, int lines)
{
    for (int i = 0; i < lines; i++)
        if (((m->wheel[which] * 2 - i * WHEEL_GAP) & 4095) <= WHEEL_CAUGHT)
            return i;
    return -1;
}

/* Once pushed it turns by itself until another line comes to the right. */
void n2o_wheel_step(n2o_menu *m, int which, int lines, bool up, bool down)
{
    const int push = down ? WHEEL_MOVE : up ? -WHEEL_MOVE : 0;
    if (push) {
        if (push != m->wheel_move)
            n2o_sound_menu(SOUND_MOVE);
        m->wheel_move = (int16_t)push;
    }
    m->wheel[which] = (uint16_t)(m->wheel[which] + m->wheel_move);
    const int line = n2o_wheel_line(m, which, lines);
    if (line < 0) {
        m->wheel_last = -1;
        if (!m->wheel_move)
            m->wheel_move = WHEEL_MOVE;
    } else if (m->wheel_move) {
        if (line != m->wheel_last)
            m->wheel_move = 0;
        m->wheel_last = (int8_t)line;
    }
}

static float wheel_wave(int angle) { return sinf((float)(angle & 4095) * (N2O_TAU / 4096.0f)); }

static void wheel_build(const n2o_menu *m, const menu_ink *ink, int which, const uint16_t *line, int lines)
{
    const int chosen = n2o_wheel_line(m, which, lines);
    for (int pass = 0; pass < 2; pass++)                /* the chosen line lies over the others */
        for (int i = 0; i < lines; i++) {
            if ((i == chosen) != (pass == 1))
                continue;
            const int angle = m->wheel[which] * 2 - i * WHEEL_GAP;
            int light = (angle + 0x800) & 0xFFF;
            light = (light > 0x7FF ? 0xFFF - light : light) >> 4;       /* 0-127, brightest at the right */
            const uint32_t c = (uint32_t)(light / 2 + 28);
            const char *text = line[i] ? n2o_text(line[i]) : which ? "Port options" : "Network game";
            n2o_ink_box(ink, text, 64.0f * wheel_wave(angle + 1024), 112.0f - 64.0f * wheel_wave(angle), i == chosen ? 0x808080 : c * 2 | c << 8 | c << 16);
        }
    n2o_ink_arrow(ink, ARROW_UP, 64.0f, 98.0f);
    n2o_ink_arrow(ink, ARROW_DOWN, 64.0f, 142.0f);
}

static void main_step(n2o_menu *m, const menu_keys *k)
{
    n2o_wheel_step(m, 0, MAIN_LINES, (k->held[0] & KEY_UP) != 0, (k->held[0] & KEY_DOWN) != 0);
    m->row = (int16_t)n2o_wheel_line(m, 0, MAIN_LINES);
    if (keys_any(k) & KEY_BACK)
        n2o_menu_go(m, N2O_PAGE_TITLE, SOUND_BACK);
    if (!(keys_any(k) & KEY_YES))
        return;
    switch (m->row) {
    case 0:
        m->players = N2O_ONE_PLAYER;
        n2o_menu_go(m, N2O_PAGE_ONE_PLAYER, SOUND_YES);
        break;
    case 1: case 2:
        m->players = m->row == 1 ? N2O_TWO_SHARED : N2O_TWO_SPLIT;
        m->reading = 3;
        n2o_menu_go(m, N2O_PAGE_SHIP, SOUND_YES);
        break;
    case 3: n2o_menu_go(m, N2O_PAGE_HIGH_SCORES, SOUND_BACK); break;
    case 4: n2o_menu_go(m, N2O_PAGE_OPTIONS, SOUND_BACK); break;
    case 5: n2o_menu_go(m, N2O_PAGE_CREDITS, SOUND_BACK); break;
    case 6:
        m->players = N2O_ONE_PLAYER;
        n2o_menu_go(m, N2O_PAGE_NONE, SOUND_BACK);      /* from here that is the tutorial */
        break;
    case 7: n2o_menu_go(m, N2O_PAGE_NET, SOUND_YES); break;
    default: break;
    }
}

static void options_step(n2o_menu *m, const menu_keys *k)
{
    static const uint8_t k_to[OPTION_LINES] = { N2O_PAGE_MAIN, N2O_PAGE_SOUND, N2O_PAGE_FEATURES, N2O_PAGE_CONTROLS, N2O_PAGE_CODES, N2O_PAGE_PORT };
    n2o_wheel_step(m, 1, OPTION_LINES, (k->held[0] & KEY_UP) != 0, (k->held[0] & KEY_DOWN) != 0);
    m->row = (int16_t)n2o_wheel_line(m, 1, OPTION_LINES);
    if (keys_any(k) & KEY_BACK)
        n2o_menu_go(m, N2O_PAGE_MAIN, SOUND_BACK);
    else if ((keys_any(k) & KEY_YES) && m->row >= 0)
        n2o_menu_go(m, (n2o_page)k_to[m->row], SOUND_BACK);
}

/* 800901F0: the backdrop of ships and levels turns by 10 a step, the way of the last choice. menu.c has turned it by 3 already. */
void n2o_page_turn(n2o_menu *m, uint16_t pressed)
{
    if (pressed & KEY_LEFT)
        m->turn_right = 1;
    else if (pressed & KEY_RIGHT)
        m->turn_right = 0;
    m->turn = (uint16_t)((m->turn - 3 + (m->turn_right ? 10 : -10)) & 4095);
}

/* ---------------------------------------------------------------- levels, pages 4, 6 and 7 */

/* The generator of the codes: the same as the game's random numbers, from 10000. */
static uint16_t code_sixteen(uint16_t x) { return x & 0xC000 ? x : (uint16_t)(x + 0x8000); }

uint16_t n2o_code_of(int stage)
{
    uint16_t x = 10000;
    const int turns = stage + 1 > MENU_STAGES ? MENU_STAGES : stage + 1;
    for (int i = 0; i < turns; i++)
        x = n2o_random(x);
    return code_sixteen(x);
}

int n2o_code_find(uint16_t code)
{
    enum { CODES = 40 };
    uint16_t x = 10000;
    for (int i = 0; i < CODES; i++) {
        x = n2o_random(x);
        if (code == code_sixteen(x))
            return i;
    }
    return -1;
}

/* 8006ACE8: once agreed, the drawn tunnel comes nearer, from 4096 to 1280, and slows down from 195 to 70 a step; then the ship
 * flies in. The game is loaded first, where nothing moves yet, and waits. page_value: how far away, and the speed. */
enum { LAUNCH_FROM = 0x1000, LAUNCH_TO = 0x500, LAUNCH_SPEED = 0xC3, LAUNCH_SLOWEST = 70 };

static bool launch(n2o_menu *m, n2o_game *g, bool first)
{
    if (m->net.role != N2O_NET_ALONE)       /* the other player's machine follows the fade */
        return false;
    n2o_menu_play(m, g, m->next_stage, 0, first);
    if (m->page != N2O_PAGE_START_LEVEL && m->page != N2O_PAGE_START_LEVEL_2 && m->page != N2O_PAGE_NEXT_LEVEL)
        return true;                        /* it could not be loaded */
    n2o_pause_set(g, N2O_PAUSE_CENTRE | N2O_PAUSE_OPTIONS, true);
    m->page_value[0] = LAUNCH_FROM;
    m->page_value[1] = LAUNCH_SPEED;
    n2o_sound_menu(SOUND_YES);
    return true;
}

static void launch_step(n2o_menu *m, n2o_game *g)
{
    int32_t *away = &m->page_value[0], *speed = &m->page_value[1];
    if (*speed > LAUNCH_SLOWEST)
        *speed -= (*speed - LAUNCH_SLOWEST) >> 3 ? (*speed - LAUNCH_SLOWEST) >> 3 : 1;
    const int32_t nearer = (*away - 900) >> 4;
    *away -= nearer < 11 ? 10 : nearer;
    if (*away > LAUNCH_TO)
        return;
    n2o_pause_set(g, N2O_PAUSE_CENTRE | N2O_PAUSE_OPTIONS, false);
    m->previous = m->page;
    m->page = m->next = N2O_PAGE_NONE;
    m->bonus_for = 0;
}

static void level_step(n2o_menu *m, n2o_game *g, const menu_keys *k)
{
    const uint16_t pressed = keys_any(k);
    const int last = m->options.cheat_levels ? MENU_STAGES - 1 : m->best_stage - 1;
    int stage = m->start_stage;
    m->slide[0] = (uint8_t)(m->slide[0] < 25 ? m->slide[0] + 1 : 25);
    if (m->page_value[0]) {
        launch_step(m, g);
        return;
    }
    n2o_page_turn(m, pressed);
    stage += pressed & KEY_LEFT ? (stage > 0 ? -1 : 0) : pressed & KEY_RIGHT ? (stage < last ? 1 : 0) : 0;
    if (pressed & (KEY_LEFT | KEY_RIGHT))
        n2o_sound_menu(stage != m->start_stage ? SOUND_CHANGE : SOUND_MOVE);
    if (stage != m->start_stage)
        m->slide[0] = 0;
    m->start_stage = (int16_t)stage;
    if (pressed & KEY_MORE) {
        m->difficulty = (uint8_t)((m->difficulty + 1) % 3);
        n2o_sound_menu(SOUND_MOVE);
    }
    if (pressed & KEY_YES) {
        m->next_stage = (uint8_t)stage;
        m->bonus_for = 0;
        if (!launch(m, g, true))
            n2o_menu_go(m, N2O_PAGE_NONE, SOUND_YES);
    } else if (pressed & KEY_BACK) {
        m->reading = 3;
        n2o_menu_go(m, m->page == N2O_PAGE_START_LEVEL ? N2O_PAGE_ONE_PLAYER : N2O_PAGE_SHIP, SOUND_BACK);
    }
}

static void next_level_step(n2o_menu *m, n2o_game *g, const menu_keys *k)
{
    n2o_page_turn(m, 0);
    if (m->page_value[0])
        launch_step(m, g);
    else if (keys_any(k) & KEY_YES) {
        m->bonus_for = 0;
        if (!launch(m, g, false))
            n2o_menu_go(m, N2O_PAGE_NONE, SOUND_YES);
    }
}

void n2o_ink_level_name(const menu_ink *ink, int stage, float spread, float aside, int32_t spin)
{
    char number[12], name[40];
    /* The name with the sign of a mirrored tube, 80090B88. */
    snprintf(name, sizeof name, stage >= 15 ? "%s [" : "%s", n2o_text(701 + stage % 15));
    snprintf(number, sizeof number, "%d", stage + 1);
    n2o_ink_level(ink, name, number, stage % 15, spread, aside, 0.0f, spin);
}

/* The tunnel is far away while the page appears out of white, or goes (8006AD38). */
static float tunnel_away(const n2o_menu *m, float fading)
{
    return m->page_value[0] ? (float)m->page_value[0] : (float)LAUNCH_FROM + 64.0f * fading;
}

static void level_build(const n2o_menu *m, int page, const menu_ink *ink)
{
    static const uint16_t k_change[3] = { 152, 153, 482 }, k_difficulty[3] = { 174, 175, 483 };
    const bool next = page == N2O_PAGE_NEXT_LEVEL;
    const int stage = next ? m->next_stage : m->start_stage;
    const int32_t bonus = 5000 * stage;
    char text[64];
    const float away = tunnel_away(m, m->page == N2O_PAGE_FADE_IN || m->page == N2O_PAGE_FADE_OUT ? (float)m->fade : 0.0f);
    n2o_ink_tunnel(ink, stage, 0, m->difficulty, m->clock, away, m->page_value[0] ? (float)m->page_value[1] : (float)LAUNCH_SPEED);
    if (m->page_value[0])
        n2o_ink_insect(ink->out, stage % 15, away, 0.0f, m->spin);
    n2o_ink_level_name(ink, stage, m->slide[0] < 17 ? 31.0f * (1.0f - (float)m->slide[0] / 17.0f) : 0.0f, 0.0f, m->spin);
    if (m->page_value[0]) {                 /* 8006AF1C: only the words slide away */
        n2o_ink_footer(ink, next ? NULL : n2o_text(900), n2o_text(903));
        return;
    }
    n2o_ink_box(ink, n2o_text(next ? 327 : 320), 0.0f, 38.0f, 0x00A0A0);
    n2o_ink_box(ink, n2o_text((next ? k_difficulty : k_change)[m->difficulty % 3]), 0.0f, 56.0f, 0x20A0FF);
    if (next) {
        n2o_ink_footer(ink, NULL, n2o_text(903));
        if (stage > 1) {                    /* the code that opens the levels up to the one before */
            const uint16_t code = n2o_code_of(stage);
            char sign[9];
            for (int i = 0; i < 8; i++)
                sign[i] = "^#@%"[code >> (14 - 2 * i) & 3];
            sign[8] = '\0';
            n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(164), NULL, sign), -24.0f, 203.0f, 0x50A050);
        }
        return;
    }
    n2o_ink_footer(ink, n2o_text(900), n2o_text(903));
    if (bonus)
        n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(322), &bonus, NULL), 0.0f, 190.0f, 0x0050FF);
    const int last = m->options.cheat_levels ? MENU_STAGES - 1 : m->best_stage - 1;
    if (stage > 0)
        n2o_ink_arrow(ink, ARROW_LEFT, -144.0f, 118.0f);
    if (stage < last)
        n2o_ink_arrow(ink, ARROW_RIGHT, 144.0f, 118.0f);
}

/* ---------------------------------------------------------------- after a level: insects, 80063E58 */

enum { KINDS = 20, KILL_ROW = 32 };
static const uint8_t k_insect[KINDS + 1] = { 0, 44, 45, 46, 83, 71, 0, 108, 119, 25, 47, 104, 94, 53, 48, 90, 124, 95, 87, 110, 111 };   /* 80090A6C */

int32_t n2o_kill_bonus(const uint8_t kills[21][2])
{
    int32_t sum = 0;
    for (int i = 1; i <= KINDS; i++)
        if (kills[i][1] > 1)
            sum += kills[i][1];
    return sum * 500;
}

static int kinds_shot(const n2o_menu *m)
{
    int n = 0;
    for (int i = 1; i <= KINDS; i++)
        n += m->kills[0][i][0] || m->kills[1][i][0];
    return n;
}

static void kill_bonus_enter(n2o_menu *m, const n2o_game *g)
{
    memcpy(m->kills, g->insects, sizeof m->kills);
    m->reading = m->taking_part;
    m->scroll[0] = m->scroll[1] = 0;
    for (int who = 0; who < 2; who++) {
        m->kill_bonus[who] = m->taking_part >> who & 1 ? n2o_kill_bonus(g->insects[who]) : 0;
        m->skip_bonus[who] = g->skip_bonus[who];
        m->coins[who] = g->tally[who].coins;
        m->buy[who] = 0;
        m->count_timer[who] = 0;
    }
}

static void kill_bonus_step(n2o_menu *m, const menu_keys *k)
{
    const int kinds = kinds_shot(m), most = (kinds ? kinds - 1 : 0) * KILL_ROW + 8;
    for (int who = 0; who < 2; who++) {
        const uint8_t bit = (uint8_t)(1 << who);
        if (!(m->taking_part & bit))
            continue;
        int at = m->scroll[who] + (k->held[who] & KEY_UP ? -4 : 0) + (k->held[who] & KEY_DOWN ? 4 : 0);
        at = at < 0 ? 0 : at > most ? most : at;
        m->scroll[who] = (int16_t)at;
        if (k->pressed[who] & KEY_YES) {
            m->reading &= (uint8_t)~bit;
            n2o_sound_menu(SOUND_YES);
        } else if (k->pressed[who] & KEY_BACK) {
            m->reading |= bit;
            n2o_sound_menu(SOUND_BACK);
        }
    }
    if (!m->reading)
        n2o_menu_go(m, N2O_PAGE_LEVEL_BONUS, 0);
}

/* 48 to 180 is bright, beyond it the list fades. */
static float row_light(float y) { return n2o_clamp(1.0f - (y < 52.0f ? 52.0f - y : y > 176.0f ? y - 176.0f : 0.0f) / 24.0f, 0.0f, 1.0f); }

static void kill_column(const n2o_menu *m, const menu_ink *ink, int who, bool both)
{
    const float side = both ? (who ? 1.0f : -1.0f) : 0.0f;
    const float x_insect = both ? side * 34.0f : 52.0f, x_kills = both ? side * 80.0f : 0.0f, x_bonus = both ? side * 126.0f : -52.0f;
    float y = 102.0f - (float)m->scroll[who];
    const menu_ink head = { ink->out, ink->shown * row_light(y - 32.0f) };
    char text[32];
    n2o_ink_box(&head, "INSECT", x_insect, y - 32.0f, 0x20FF20);
    n2o_ink_box(&head, "KILLS", x_kills, y - 32.0f, 0x20FF20);
    n2o_ink_box(&head, "BONUS", x_bonus, y - 32.0f, 0x20FF20);
    int models = 0;
    for (int i = 1; i <= KINDS + 1; i++) {
        const bool sum = i > KINDS;
        if (!sum && !m->kills[0][i][0] && !m->kills[1][i][0])
            continue;
        const menu_ink row = { ink->out, ink->shown * row_light(y) };
        if (sum) {
            snprintf(text, sizeof text, "BONUS- %d", (int)m->kill_bonus[who]);
            n2o_ink_box(&row, text, x_kills, y, 0x80FFFF);
        } else if (row.shown > 0.0f) {
            snprintf(text, sizeof text, "%d", m->kills[who][i][0]);
            n2o_ink_box(&row, m->kills[who][i][0] ? text : "---", x_kills, y, 0x80C0C0);
            snprintf(text, sizeof text, "%d", m->kills[who][i][1]);
            n2o_ink_box(&row, m->kills[who][i][1] > 1 ? text : "---", x_bonus, y, 0x80C0C0);
            if (k_insect[i] && row.shown > 0.6f && models++ < 5)
                n2o_flat_model(ink->out, k_insect[i], 160.0f + x_insect, y + 7.0f, 15.0f, (float)((m->clock * 4 + (uint32_t)i * 80) & 1023) * (N2O_TAU / 1024.0f));
        }
        y += (float)KILL_ROW;
    }
}

static void kill_bonus_build(const n2o_menu *m, const menu_ink *ink)
{
    const bool both = m->taking_part == 3;
    for (int who = 0; who < 2; who++)
        if (m->taking_part >> who & 1)
            kill_column(m, ink, who, both);
    n2o_ink_footer(ink, NULL, n2o_text(901));
    if (kinds_shot(m) > 3)
        for (int side = -1; side <= 1; side += 2) {
            n2o_ink_arrow(ink, ARROW_UP, 150.0f * (float)side, 112.0f);
            n2o_ink_arrow(ink, ARROW_DOWN, 150.0f * (float)side, 130.0f);
        }
}

/* ---------------------------------------------------------------- after a level: the exchange, 80063218 */

enum { COINS_EACH = 30, COIN_WORTH = 800, PAY_WAIT = 0x3D, AGREED = 0x400, COUNTED = 0x800, COUNT = 0x1FF };

menu_pay n2o_bonus_count(n2o_menu *m, int who)
{
    menu_pay pay = { 0, 0, 0, 0 };
    if (!(m->buy[who] & AGREED) || (m->buy[who] & COUNTED))
        return pay;
    if (m->count_timer[who] < PAY_WAIT) {
        m->count_timer[who]++;
        return pay;
    }
    int32_t left;
    if (m->buy[who] & COUNT) {
        m->buy[who]--;
        m->coins[who] -= COINS_EACH;
        m->count_timer[who] = 0;
        return (menu_pay){ 1, -COINS_EACH, 0, SOUND_BUY };
    }
    if (m->coins[who]) {
        left = --m->coins[who];
        pay = (menu_pay){ 0, -1, COIN_WORTH, SOUND_PAY };
    } else if (m->skip_bonus[who]) {
        left = m->skip_bonus[who] -= 1000;
        pay = (menu_pay){ 0, 0, 1000, SOUND_PAY };
    } else if (m->kill_bonus[who]) {
        left = m->kill_bonus[who] -= 500;
        pay = (menu_pay){ 0, 0, 500, SOUND_PAY };
    } else {
        m->buy[who] |= COUNTED;
        return pay;
    }
    m->count_timer[who] = (int16_t)(left ? m->count_timer[who] - 1 : 0);
    return pay;
}

static void level_bonus_keys(n2o_menu *m, int who, uint16_t pressed)
{
    const int most = m->coins[who] / COINS_EACH;
    int buy = m->buy[who] & COUNT;
    if (m->buy[who] & AGREED)
        return;
    if (pressed & KEY_YES) {
        m->buy[who] |= AGREED;
        m->count_timer[who] = 0;
        n2o_sound_menu(SOUND_YES);
        return;
    }
    if (pressed & KEY_LEFT)
        buy = buy < most ? buy + 1 : 0;
    if (pressed & KEY_RIGHT)
        buy = buy ? buy - 1 : most;
    if (pressed & (KEY_LEFT | KEY_RIGHT))
        n2o_sound_menu(most ? SOUND_CHANGE : SOUND_MOVE);
    m->buy[who] = (uint16_t)buy;
}

static void level_bonus_step(n2o_menu *m, n2o_game *g, const menu_keys *k)
{
    bool all = true;
    for (int who = 0; who < 2; who++) {
        if (!(m->taking_part >> who & 1))
            continue;
        const menu_pay pay = n2o_bonus_count(m, who);
        level_bonus_keys(m, who, k->pressed[who]);
        if (pay.firewalls)
            n2o_stock_add(g, who, 0, pay.firewalls);
        if (pay.coins)
            n2o_coins_add(g, who, pay.coins);
        if (pay.score)
            n2o_score_add(g, who, pay.score);
        if (pay.sound)
            n2o_sound_full(pay.sound);
        all &= (m->buy[who] & COUNTED) != 0;
    }
    if (!all)
        return;
    g->skip_bonus[0] = g->skip_bonus[1] = 0;            /* paid once only */
    m->next_stage = (uint8_t)(g->stage + 1);
    const int best = m->next_stage > MENU_STAGES ? MENU_STAGES : m->next_stage;
    if (best > m->best_stage) {
        m->best_stage = (int16_t)best;
        n2o_save_write(m, g);
    }
    n2o_menu_go(m, m->next_stage >= MENU_STAGES ? N2O_PAGE_COMPLETE : N2O_PAGE_NEXT_LEVEL, 0);
}

static void exchange_text(const n2o_menu *m, int who, char *text, size_t size)
{
    const int32_t buy = m->buy[who] & COUNT, rest = (m->coins[who] - buy * COINS_EACH) * COIN_WORTH;
    int32_t number[2] = { buy, rest };
    int line;
    if (!m->coins[who])
        line = m->buy[who] & AGREED ? 0 : 115;
    else if (!rest)
        line = buy > 1 ? 147 : buy ? 165 : 145;
    else
        line = buy > 1 ? 148 : buy ? 166 : 146;
    if (buy < 2)
        number[0] = rest;
    n2o_text_fill(text, size, line ? n2o_text(line) : "", number, NULL);
}

static void level_bonus_build(const n2o_menu *m, const menu_ink *ink)
{
    const bool both = m->taking_part == 3;
    char text[80];
    n2o_ink_box(ink, n2o_text(142), 0.0f, both ? 14.0f : 38.0f, 0x00A0A0);
    for (int who = 0; who < 2; who++) {
        if (!(m->taking_part >> who & 1))
            continue;
        const uint32_t color = who ? 0xFF7070 : 0x5050FF;
        const float y = both ? (who ? 114.0f : 30.0f) : 58.0f;
        const float below = both ? 48.0f : 96.0f, line = both ? 16.0f : 15.0f;
        if (!(m->buy[who] & AGREED)) {
            n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(m->coins[who] < COINS_EACH ? 150 : 149), &m->coins[who], NULL), 0.0f, y, 0x90D0D0);
            if (m->coins[who] >= COINS_EACH) {
                n2o_ink_arrow(ink, ARROW_LEFT, -148.0f, y + below + 7.0f);
                n2o_ink_arrow(ink, ARROW_RIGHT, 148.0f, y + below + 7.0f);
            }
        }
        const int coins = m->coins[who], shown = coins > 7 * COINS_EACH ? 7 : coins / COINS_EACH;
        if (ink->shown > 0.6f)
            for (int i = 0; i < (m->buy[who] & COUNT) && i < shown; i++)       /* a firewall for every thirty coins */
                n2o_flat_model(ink->out, 0x65, 160.0f + 36.0f * ((float)i - (float)((m->buy[who] & COUNT) < shown ? (m->buy[who] & COUNT) - 1 : shown - 1) * 0.5f),
                               y + (both ? 32.0f : 60.0f), both ? 11.0f : 15.0f, (float)((m->clock * 4) & 1023) * (N2O_TAU / 1024.0f));
        exchange_text(m, who, text, sizeof text);
        n2o_ink_box(ink, text, 0.0f, y + below, color);
        if (m->skip_bonus[who])
            n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(144), &m->skip_bonus[who], NULL), both ? -76.0f : 0.0f, y + below + line, color);
        if (m->kill_bonus[who])
            n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(180), &m->kill_bonus[who], NULL), both ? 76.0f : 0.0f, y + below + (both ? line : 2.0f * line), color);
    }
    n2o_ink_footer(ink, NULL, n2o_text(902));
}

/* ---------------------------------------------------------------- into the bonus stage, page 16 */

static void enter_bonus_step(n2o_menu *m, n2o_game *g)
{
    enum { STAR_STEPS = 31 };
    const int who = m->bonus_for ? m->bonus_for - 1 : 0;
    if (++m->page_value[0] < STAR_STEPS)
        return;
    m->page_value[0] = 0;
    n2o_star_add(g, who, -1);
    n2o_sound_full(SOUND_STAR);
    m->page_value[1] = g->tally[who].stars;
    if (!g->tally[who].stars)
        n2o_menu_go(m, N2O_PAGE_NONE, 0);
}

static void enter_bonus_build(const n2o_menu *m, const menu_ink *ink)
{
    const float fading = m->page == N2O_PAGE_FADE_IN || m->page == N2O_PAGE_FADE_OUT ? (float)m->fade : 0.0f;
    n2o_ink_tunnel(ink, m->next_stage, 1, m->difficulty, m->clock, tunnel_away(m, fading), (float)LAUNCH_SPEED);
    n2o_ink_level(ink, n2o_text(487), NULL, m->next_stage % 15, fading / 4.0f, 0.0f, -40.0f, m->spin);       /* 8006B0AC */
    n2o_ink_box(ink, n2o_text(m->bonus_for == 2 ? 182 : 181), 0.0f, 40.0f, m->bonus_for == 2 ? 0xFF5050 : 0x5050FF);
    n2o_ink_box(ink, n2o_text(183), 0.0f, 60.0f, 0xA0A0A0);
    for (int i = 0; i < m->page_value[1]; i++)
        n2o_ink_picture(ink, 113, 128.0f, 128.0f, 120.0f, 29.0f, 7.0f, 8.0f, -4.0f + 12.0f * ((float)i - (float)(m->page_value[1] - 1) * 0.5f), 92.0f);
}

/* ---------------------------------------------------------------- high scores */

int n2o_score_insert(n2o_menu *m, int32_t score)
{
    int at = 0;
    while (at < MENU_SCORES && m->scores[at].score >= score)
        at++;
    if (at == MENU_SCORES)
        return 0;
    memmove(&m->scores[at + 1], &m->scores[at], (size_t)(MENU_SCORES - 1 - at) * sizeof m->scores[0]);
    m->scores[at] = (n2o_score_line){ .score = score };
    return at + 1;
}

int n2o_score_rank(int32_t score)
{
    static const int32_t k_rank[14] = { 0, 1000, 5000, 10000, 15000, 30000, 50000, 100000, 150000, 200000, 300000, 500000, 800000, 1000000 };   /* 80090568 */
    int best = 0;
    for (int i = 0; i < 14; i++)
        if (score >= k_rank[i])
            best = i;
    return 301 + best;
}

static void scores_step(n2o_menu *m, const menu_keys *k)
{
    const bool from_main = m->previous == N2O_PAGE_MAIN;
    if (keys_any(k) & (KEY_YES | KEY_BACK))
        n2o_menu_go(m, from_main ? N2O_PAGE_MAIN : N2O_PAGE_TITLE, from_main ? SOUND_BACK : SOUND_YES);
}

/* 800619B8: line by line. */
static void scores_build(const n2o_menu *m, const menu_ink *ink)
{
    const bool from_main = m->previous == N2O_PAGE_MAIN;
    n2o_ink_heading(ink, n2o_text(336));
    for (int i = 0; i < MENU_SCORES; i++) {
        const menu_ink line = { ink->out, ink->shown * n2o_clamp((float)(m->page_timer - 8 * i) / 16.0f, 0.0f, 1.0f) };
        const float y = 44.0f + 19.0f * (float)i;
        char text[16];
        snprintf(text, sizeof text, "%d", (int)m->scores[i].score);
        n2o_ink_right(&line, text, -28.0f, y, 0x60C0C0);
        n2o_ink_left(&line, m->scores[i].name, -14.0f, y, 0xC0C0C0);
        n2o_ink_left(&line, n2o_text(n2o_score_rank(m->scores[i].score)), 34.0f, y, 0xC08080);
    }
    n2o_ink_footer(ink, from_main ? n2o_text(900) : NULL, from_main ? NULL : n2o_text(901));
}

/* 80064A50. Columns 0-6 of four rows of eight, 80090B08. */
static const char k_letter[33] = "ABCDEFG.HIJKLMN.OPQRSTU.VWXYZ...";
enum { NAME_LETTERS = 3, KEY_DELETE = 0x1D, KEY_END = 0x1E };

static void name_done(n2o_menu *m, const n2o_game *g)
{
    n2o_sound_full(SOUND_YES);
    if (m->score_entry == 1 && m->name_rank[1]) {
        m->score_entry = 2;
        n2o_menu_go(m, N2O_PAGE_NAME, 0);
        return;
    }
    m->score_entry = 0;
    n2o_save_write(m, g);
    n2o_menu_go(m, N2O_PAGE_HIGH_SCORES, 0);
}

static int name_move(int at, uint16_t pressed)
{
    if (pressed & KEY_LEFT)
        at += at & 7 ? -1 : 6;
    if (pressed & KEY_RIGHT)
        at += (at & 7) == 6 ? -6 : 1;
    if (pressed & KEY_DOWN)
        at += at < 0x18 ? 8 : -0x18;
    if (pressed & KEY_UP)
        at += at < 8 ? 0x18 : -8;
    return at;
}

static void name_step(n2o_menu *m, const n2o_game *g, const menu_keys *k)
{
    const int who = m->score_entry == 2 ? 1 : 0;
    const uint16_t pressed = k->pressed[who];
    char *name = m->scores[m->name_rank[who] ? m->name_rank[who] - 1 : 0].name;
    uint8_t *length = &m->name_length[who], *at = &m->name_at[who];
    *at = (uint8_t)name_move(*at, pressed);
    if (pressed & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN))
        n2o_sound_full(SOUND_MOVE);
    else if (pressed & KEY_BACK)
        name_done(m, g);
    else if (!(pressed & KEY_YES))
        return;
    else if (*at == KEY_END)
        name_done(m, g);
    else if (*at == KEY_DELETE && *length) {
        name[--*length] = '\0';
        n2o_sound_full(SOUND_CHANGE);
    } else if (*at != KEY_DELETE && *length < NAME_LETTERS) {
        name[(*length)++] = k_letter[*at];
        name[*length] = '\0';
        n2o_sound_full(SOUND_CHANGE);
        if (*length == NAME_LETTERS)
            *at = KEY_END;
    } else {
        if (*at != KEY_DELETE)
            *at = KEY_DELETE;               /* full: only taking a letter away makes sense */
        n2o_sound_full(SOUND_BACK);
    }
}

/* 80064A50, 8009034C: glass letters out of picture 91, light on what is behind them, over a shadow three pixels off. */
static void glass_letters(const menu_ink *ink, int at)
{
    static const struct { uint8_t u, v, wide, high, down; } k_glass[28] = {
        { 0, 0, 18, 20, 6 }, { 0, 21, 18, 26, 0 }, { 0, 75, 16, 20, 6 }, { 20, 21, 17, 26, 0 }, { 16, 75, 18, 20, 6 }, { 38, 21, 12, 26, 0 }, { 0, 48, 18, 26, 6 },
        { 52, 21, 18, 26, 0 }, { 88, 21, 8, 26, 0 }, { 116, 0, 10, 33, 0 }, { 70, 21, 17, 26, 0 }, { 96, 21, 8, 26, 0 }, { 54, 0, 24, 20, 6 }, { 78, 0, 18, 20, 6 },
        { 32, 0, 20, 20, 6 }, { 20, 48, 18, 26, 6 }, { 40, 48, 18, 26, 6 }, { 20, 0, 11, 20, 6 }, { 104, 69, 12, 20, 6 }, { 104, 21, 12, 26, 0 }, { 96, 0, 18, 20, 6 },
        { 78, 48, 18, 20, 6 }, { 98, 48, 24, 20, 6 }, { 34, 75, 18, 20, 6 }, { 60, 48, 17, 26, 6 }, { 52, 75, 18, 20, 6 }, { 78, 68, 24, 12, 11 }, { 78, 81, 24, 12, 11 } };
    enum { GLASS = 91 };
    for (int light = 0; light < 2; light++)
        for (int i = 0; i < 28; i++) {
            const bool chosen = light && i / 7 * 8 + i % 7 == at;
            const float off = light ? 0.0f : 3.0f, x = 42.0f + 40.0f * (float)(i % 7) - (float)(k_glass[i].wide >> 1), one = 0.5f * ink->shown;
            const art_part part = n2o_art_part(GLASS, 128.0f, 96.0f, (float)k_glass[i].u, (float)k_glass[i].v, (float)k_glass[i].wide, (float)k_glass[i].high);
            n2o_flat_part(ink->out, &part, x + off, 50.0f + 28.0f * (float)(i / 7) + (float)k_glass[i].down + off, (float)k_glass[i].wide, (float)k_glass[i].high,
                          chosen ? (const float[4]){ 1.125f, 0.75f, 0.75f, 1.0f } : (const float[4]){ one, one, one, 1.0f }, light ? N2O_BLEND_ADD : N2O_BLEND_SUB);
        }
}

static void name_build(const n2o_menu *m, const menu_ink *ink)
{
    const int who = m->score_entry == 2 || (!m->score_entry && !m->name_rank[0]) ? 1 : 0, at = m->name_at[who];
    const int32_t rank = m->name_rank[who];
    char text[48];
    n2o_ink_box(ink, n2o_text(184), 0.0f, 32.0f, 0x509090);
    glass_letters(ink, at);
    const float x = 40.0f * (float)((at & 7) - 3) + 4.0f, y = 68.0f + 28.0f * (float)(at >> 3);
    const float out = 20.0f + (float)((m->spin >> 2 & 16 ? ~(m->spin >> 2) : m->spin >> 2) & 15);
    n2o_ink_arrow(ink, ARROW_LEFT, x - out, y);
    n2o_ink_arrow(ink, ARROW_RIGHT, x + out, y);
    n2o_ink_arrow(ink, ARROW_UP, x, y - out);
    n2o_ink_arrow(ink, ARROW_DOWN, x, y + out);
    n2o_ink_box(ink, n2o_text(who ? 182 : 181), 0.0f, 172.0f, who ? 0xFF5050 : 0x5050FF);
    n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(185), &rank, m->scores[rank ? rank - 1 : 0].name), 0.0f, 189.0f, 0x509090);
    n2o_ink_footer(ink, n2o_text(906), n2o_text(902));
}

/* ---------------------------------------------------------------- codes, page 15 */

enum { CODE_LETTERS = 8, CODE_FIREWALLS = 0x1F, CODE_WEAPONS, CODE_LIVES, CODE_LEVELS, CODE_SHIP, CODE_BONUS, CODE_WATER, CODE_NO_RESET, CODE_OFF };

static void code_use(n2o_menu *m, int code)
{
    n2o_options *o = &m->options;
    if (m->codes_off)
        code = -1;                          /* "Disable cheats" holds until the program ends */
    m->code_result = (int8_t)code;
    switch (code) {
    case CODE_FIREWALLS: o->cheat_firewalls ^= 1; break;
    case CODE_WEAPONS: o->cheat_weapons ^= 1; break;
    case CODE_LIVES: o->cheat_lives ^= 1; break;
    case CODE_LEVELS: o->cheat_levels ^= 1; break;
    case CODE_SHIP:
        m->ship_count = 5;
        m->ship[0] = N2O_SHIP_SPEEDCORE;
        break;
    case CODE_BONUS: o->cheat_bonus ^= 1; break;
    case CODE_WATER: o->cheat_water ^= 1; break;
    case CODE_NO_RESET: o->cheat_no_reset ^= 1; break;
    case CODE_OFF:
        m->codes_off = 1;
        o->cheat_water = o->cheat_firewalls = o->cheat_weapons = o->cheat_lives = o->cheat_levels = o->cheat_bonus = o->cheat_no_reset = 0;
        break;
    default:
        if (code > 1 && code < CODE_FIREWALLS && code > m->best_stage) {
            m->best_stage = (int16_t)code;
            m->start_stage = (int16_t)(code - 1);
        }
    }
    if (!o->cheat_levels && m->start_stage >= m->best_stage)
        m->start_stage = (int16_t)(m->best_stage - 1);
}

/* Triangle leaves the page, but once a code is begun it is the first of the four signs. */
static void codes_step(n2o_menu *m, const menu_keys *k)
{
    const uint16_t pressed = keys_any(k);
    const bool begun = m->code_length && m->code_length < CODE_LETTERS;
    const int sign = pressed & KEY_YES ? 3 : pressed & KEY_HELP ? 2 : pressed & KEY_MORE ? 1 : (pressed & KEY_BACK) && begun ? 0 : -1;
    if (sign < 0) {
        if (pressed & KEY_BACK)
            n2o_menu_go(m, N2O_PAGE_OPTIONS, SOUND_BACK);
        return;
    }
    n2o_sound_menu(SOUND_MOVE);
    if (!begun) {
        m->code_length = 0;
        m->code_result = 0;
    }
    m->code[m->code_length++] = (uint8_t)sign;
    if (m->code_length < CODE_LETTERS)
        return;
    uint16_t code = 0;
    for (int i = 0; i < CODE_LETTERS; i++)
        code = (uint16_t)(code << 2 | m->code[i]);
    code_use(m, n2o_code_find(code));
}

static void codes_build(const n2o_menu *m, const menu_ink *ink)
{
    static const uint16_t k_result[9] = { 158, 159, 160, 163, 177, 187, 188, 0, 161 };
    char text[64], sign[CODE_LETTERS + 1] = "";
    n2o_ink_heading(ink, n2o_text(331));
    n2o_ink_footer(ink, m->code_length && m->code_length < CODE_LETTERS ? NULL : n2o_text(900), NULL);
    n2o_ink_box(ink, n2o_text(155), 0.0f, 92.0f, 0xE08080);
    for (int i = 0; i < m->code_length && i < CODE_LETTERS; i++)
        sign[i] = "^#@%"[m->code[i] & 3];
    n2o_ink_box(ink, n2o_text_fill(text, sizeof text, n2o_text(156), NULL, sign), 0.0f, 132.0f, 0xE08080);
    const int32_t code = m->code_result;
    if (code == CODE_NO_RESET)
        snprintf(text, sizeof text, "no bonus reset on death");
    else
        n2o_text_fill(text, sizeof text, n2o_text(code >= CODE_FIREWALLS && code <= CODE_OFF ? k_result[code - CODE_FIREWALLS] : code > 1 ? 162 : 157), &code, NULL);
    if (code)
        n2o_ink_box(ink, text, 0.0f, 152.0f, 0xE080E0);
}

/* ---------------------------------------------------------------- credits, 80070D7C */

enum { CREDITS_LINE = 24, CREDITS_FROM = 240 };

/* The credits had letters of their own, with signs that the game's letters lack. */
static const char *credit_letter(char c)
{
    switch (c) {
    case ']': return "2";                   /* raised, in N2O */
    case '@': return "at ";
    case '%': return "TM";
    case '&': return "C";
    case '+': return "and";
    case '\\': return "-";
    default: return NULL;
    }
}

static const char *credit_part(const char *text, char *out, size_t size, int *kind, int *lines)
{
    size_t n = 0;
    while (*text) {
        if (text[0] == '/' && text[1] >= '0' && text[1] <= '9') {
            if (n)
                break;
            if (text[1] == '0')
                ++*lines;
            else
                *kind = text[1] - '0';
            text += 2;
        } else {
            const char c = *text++, plain[2] = { c, 0 };
            for (const char *add = credit_letter(c) ? credit_letter(c) : plain; *add && c != '\n' && n + 1 < size; add++)
                out[n++] = *add;
        }
    }
    out[n] = '\0';
    return text;
}

static int credits_height(void)
{
    char part[96];
    int lines = 0, kind = 5;
    for (const char *text = n2o_text(1001); *text;)
        text = credit_part(text, part, sizeof part, &kind, &lines);
    return lines * CREDITS_LINE;
}

static void credits_step(n2o_menu *m, const menu_keys *k)
{
    m->page_value[0] += k->held[0] & KEY_DOWN ? 2 : k->held[0] & KEY_UP ? -2 : 1;
    if (m->page_value[0] < 0)
        m->page_value[0] = 0;
    if ((keys_any(k) & (KEY_BACK | KEY_YES)) || m->page_value[0] > m->page_value[1] + CREDITS_FROM)
        n2o_menu_go(m, N2O_PAGE_MAIN, SOUND_CHANGE);
}

static void credits_build(const n2o_menu *m, const menu_ink *ink)
{
    char part[96];
    int lines = 0, kind = 5;
    for (const char *text = n2o_text(1001); *text;) {
        text = credit_part(text, part, sizeof part, &kind, &lines);
        const float y = (float)(CREDITS_FROM + lines * CREDITS_LINE - m->page_value[0]);
        if (!*part || y < 0.0f)
            continue;
        if (y > 224.0f)
            break;
        const menu_ink line = { ink->out, ink->shown * n2o_clamp((y < 120.0f ? y : 224.0f - y) / 24.0f, 0.0f, 1.0f) };
        if (kind == 1)
            n2o_ink_right(&line, part, -8.0f, y, 0xA09090);
        else if (kind == 2)
            n2o_ink_left(&line, part, 8.0f, y, 0xFFFFFF);
        else
            n2o_ink_box(&line, part, 0.0f, y, kind == 3 ? 0x60FFFF : kind == 4 ? 0xA09090 : 0xFFFFFF);
    }
}

/* ---------------------------------------------------------------- the end, page 1A */

static void complete_build(const menu_ink *ink)
{
    n2o_ink_box(ink, n2o_text(454), 0.0f, 62.0f, 0x00A0A0);
    n2o_ink_box(ink, n2o_text(455), 0.0f, 82.0f, 0x00A0A0);
    n2o_ink_footer(ink, NULL, n2o_text(901));
}

/* ---------------------------------------------------------------- which page */

void n2o_page_enter(n2o_menu *m, n2o_game *g, int page)
{
    n2o_art_page(page == N2O_PAGE_ENTER_BONUS ? m->next_stage : page);
    switch (page) {
    case N2O_PAGE_MAIN: m->players = N2O_ONE_PLAYER; break;
    case N2O_PAGE_ONE_PLAYER: case N2O_PAGE_SHIP: n2o_page_ship_enter(m); break;
    case N2O_PAGE_KILL_BONUS: kill_bonus_enter(m, g); break;
    case N2O_PAGE_ENTER_BONUS: m->page_value[1] = g->tally[m->bonus_for == 2 ? 1 : 0].stars; break;
    case N2O_PAGE_CREDITS: m->page_value[1] = credits_height(); break;
    case N2O_PAGE_CODES:
        m->code_length = 0;
        m->code_result = 0;
        break;
    case N2O_PAGE_CONTROLS: m->redefine[0] = m->redefine[1] = 0; break;
    default: break;
    }
}

void n2o_page_step(n2o_menu *m, n2o_game *g, int page, const menu_keys *k)
{
    switch (page) {
    case N2O_PAGE_MAIN: main_step(m, k); break;
    case N2O_PAGE_OPTIONS: options_step(m, k); break;
    case N2O_PAGE_ONE_PLAYER: case N2O_PAGE_SHIP: n2o_page_ship_step(m, k); break;
    case N2O_PAGE_START_LEVEL: case N2O_PAGE_START_LEVEL_2: level_step(m, g, k); break;
    case N2O_PAGE_NEXT_LEVEL: next_level_step(m, g, k); break;
    case N2O_PAGE_KILL_BONUS: kill_bonus_step(m, k); break;
    case N2O_PAGE_LEVEL_BONUS: level_bonus_step(m, g, k); break;
    case N2O_PAGE_ENTER_BONUS: enter_bonus_step(m, g); break;
    case N2O_PAGE_HIGH_SCORES: scores_step(m, k); break;
    case N2O_PAGE_NAME: name_step(m, g, k); break;
    case N2O_PAGE_CODES: codes_step(m, k); break;
    case N2O_PAGE_CREDITS: credits_step(m, k); break;
    case N2O_PAGE_COMPLETE:
        if (keys_any(k) & KEY_YES)
            n2o_menu_after_game(m, g);
        break;
    default: n2o_menu_go(m, N2O_PAGE_MAIN, SOUND_BACK);         /* a page of the original that the port does not have */
    }
}

void n2o_page_build(const n2o_menu *m, int page, n2o_scene *out)
{
    const menu_ink ink = { out, 1.0f };
    if (page == N2O_PAGE_KILL_BONUS || page == N2O_PAGE_NEXT_LEVEL || page == N2O_PAGE_NAME || page == N2O_PAGE_COMPLETE ||
        (page == N2O_PAGE_LEVEL_BONUS && m->taking_part != 3))
        n2o_ink_best(&ink, m->scores[0].score);
    switch (page) {
    case N2O_PAGE_MAIN:
        wheel_build(m, &ink, 0, k_main, MAIN_LINES);
        n2o_ink_heading(&ink, n2o_text(335));
        n2o_ink_footer(&ink, n2o_text(900), n2o_text(901));
        break;
    case N2O_PAGE_OPTIONS:
        wheel_build(m, &ink, 1, k_options, OPTION_LINES);
        n2o_ink_heading(&ink, n2o_text(334));
        n2o_ink_footer(&ink, n2o_text(900), n2o_text(901));
        break;
    case N2O_PAGE_ONE_PLAYER: case N2O_PAGE_SHIP: n2o_page_ship_build(m, page, &ink); break;
    case N2O_PAGE_START_LEVEL: case N2O_PAGE_START_LEVEL_2: case N2O_PAGE_NEXT_LEVEL: level_build(m, page, &ink); break;
    case N2O_PAGE_KILL_BONUS: kill_bonus_build(m, &ink); break;
    case N2O_PAGE_LEVEL_BONUS: level_bonus_build(m, &ink); break;
    case N2O_PAGE_ENTER_BONUS: enter_bonus_build(m, &ink); break;
    case N2O_PAGE_HIGH_SCORES: scores_build(m, &ink); break;
    case N2O_PAGE_NAME: name_build(m, &ink); break;
    case N2O_PAGE_CODES: codes_build(m, &ink); break;
    case N2O_PAGE_CREDITS: credits_build(m, &ink); break;
    case N2O_PAGE_COMPLETE: complete_build(&ink); break;
    default: break;
    }
}
