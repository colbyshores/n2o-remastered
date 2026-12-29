/* Module 7: the option pages, the port's own page, the controller, and what lies over a stopped game. */
#include "menu_local.h"

#include "n2o/game/rules.h"
#include "n2o/game/sound.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------- values */

enum { REPEAT_FIRST = 15, REPEAT_NEXT = 2, TRACK_FIRST = 2, TRACK_LAST = 11 };

/* -1, 0 or 1. Held left or right repeats after a quarter of a second (80066B58). */
static int turned(n2o_menu *m, const menu_keys *k, bool repeats)
{
    const uint16_t held = k->held[0] | k->held[1], pressed = keys_any(k);
    if (!(held & (KEY_LEFT | KEY_RIGHT)))
        return 0;
    if (pressed & (KEY_LEFT | KEY_RIGHT))
        m->repeat = REPEAT_FIRST;
    else if (!repeats || --m->repeat)
        return 0;
    else
        m->repeat = REPEAT_NEXT;
    return held & KEY_LEFT ? -1 : 1;
}

static bool volume(uint8_t *v, int by, int most)
{
    const int now = *v + by;
    if (!by || now < 0 || now > most)
        return false;
    *v = (uint8_t)now;
    return true;
}

static void cycle(uint8_t *v, int by, int count) { *v = (uint8_t)((*v + by + count) % count); }

static void heard(n2o_menu *m, int sound)
{
    n2o_sound_options(m);                   /* before the sound, so that it already has the new loudness */
    n2o_sound_menu(sound);
}

static void row_step(n2o_menu *m, uint16_t pressed, int rows)
{
    if (!(pressed & (KEY_UP | KEY_DOWN)))
        return;
    m->row = (int16_t)((m->row + (pressed & KEY_DOWN ? 1 : rows - 1)) % rows);
    n2o_sound_menu(SOUND_MOVE);
}

/* The rows of the port's own page, those that make sense here: no rumble without a motor, no 800px without the
 * screen for it, no 2x AA without the display transfer for it, no end of the program out of a game. */
typedef enum { PORT_MUSIC, PORT_EFFECTS, PORT_STYLE, PORT_DEPTH, PORT_WIDE, PORT_AA, PORT_RUMBLE, PORT_SIGNS, PORT_LOOK, PORT_QUIT, PORT_ROWS } port_row;

static int port_rows(const n2o_menu *m, port_row out[PORT_ROWS])
{
    int n = 0;
    for (int row = 0; row < PORT_ROWS; row++)
        if ((row != PORT_RUMBLE || plat_has_rumble()) && (row != PORT_WIDE || plat_has_wide_mode()) &&
            (row != PORT_AA || plat_has_aa_2x()) && (row != PORT_QUIT || m->page != N2O_PAGE_PAUSED))
            out[n++] = (port_row)row;
    return n;
}

static int port_place(const n2o_menu *m, port_row wanted)
{
    port_row rows[PORT_ROWS];
    const int n = port_rows(m, rows);
    for (int i = 0; i < n; i++)
        if (rows[i] == wanted)
            return i;
    return 0;
}

/* What the players set is kept as soon as they leave the page. */
static bool leave(n2o_menu *m, uint16_t pressed)
{
    if (!(pressed & KEY_BACK))
        return false;
    n2o_save_write(m, NULL);
    if (m->page == N2O_PAGE_PAUSED) {       /* over the game nothing fades */
        m->row = (int16_t)(m->pause_menu == N2O_PAUSE_MENU_LOOK ? port_place(m, PORT_LOOK) : 1);
        m->pause_menu--;
        n2o_sound_menu(SOUND_BACK);
        return true;
    }
    n2o_menu_go(m, m->page == N2O_PAGE_LOOK ? N2O_PAGE_PORT : N2O_PAGE_OPTIONS, SOUND_BACK);
    return true;
}

static const char *track_words(const n2o_menu *m, char *out, size_t size)
{
    const int32_t track = m->music_choice - 1;
    return m->music_choice >= TRACK_FIRST ? n2o_text_fill(out, size, n2o_text(135), &track, NULL) : n2o_text(m->music_choice ? 136 : 137);
}

/* ---------------------------------------------------------------- sound, 80066B58 */

/* The rows of the page. Dolby Pro Logic and "All Surround" turned the phase of one side round, which the port's audio
 * cannot do, so only stereo and mono are left. */
typedef enum { ROW_STEREO, ROW_EFFECTS, ROW_AMBIENT, ROW_MUSIC, ROW_TRACK, SOUND_ROWS } sound_row;

static uint8_t *volume_of(n2o_menu *m, int row)
{
    return row == ROW_EFFECTS ? &m->effect_volume : row == ROW_AMBIENT ? &m->ambient_volume : row == ROW_MUSIC ? &m->music_volume : NULL;
}

static void sound_value(n2o_menu *m, int row, int by)
{
    uint8_t *bar = volume_of(m, row);
    if (!by)
        return;
    if (bar) {
        if (volume(bar, by, MENU_VOLUME_MAX))
            heard(m, SOUND_MOVE);
        return;
    }
    if (row == ROW_STEREO)
        m->mono ^= 1;
    else
        cycle(&m->music_choice, by, TRACK_LAST + 1);
    heard(m, SOUND_CHANGE);
}

static void sound_step(n2o_menu *m, const menu_keys *k)
{
    row_step(m, keys_any(k), SOUND_ROWS);
    sound_value(m, m->row, turned(m, k, volume_of(m, m->row) != NULL));
}

static uint32_t name_color(bool chosen) { return chosen ? 0xA0A0A0 : 0x605050; }

static void sound_build(const n2o_menu *m, const menu_ink *ink)
{
    static const uint16_t k_name[4] = { 0, 103, 107, 108 };
    char text[40];
    n2o_ink_heading(ink, n2o_text(337));
    for (int row = 0; row < SOUND_ROWS; row++) {
        const float y = 90.0f + 20.0f * (float)row;
        const bool chosen = row == m->row;
        const char *name = row == ROW_STEREO ? n2o_text(m->mono ? 106 : 104) : row == ROW_TRACK ? track_words(m, text, sizeof text) : n2o_text(k_name[row]);
        n2o_ink_right(ink, name, -36.0f, y, name_color(chosen));
        const uint8_t *bar = volume_of((n2o_menu *)(uintptr_t)m, row);
        if (bar)
            n2o_ink_bar(ink, -24.0f, y + 3.0f, *bar, MENU_VOLUME_MAX, chosen);
        else if (row == ROW_TRACK && m->music_choice >= TRACK_FIRST) {
            n2o_ink_left(ink, n2o_text(920 + m->music_choice - TRACK_FIRST), -24.0f, y, 0x4040C0);
            n2o_ink_left(ink, n2o_text(940 + m->music_choice - TRACK_FIRST), -24.0f, y + 16.0f, 0x4040A0);
        }
    }
    n2o_ink_arrow(ink, ARROW_UP, -52.0f, 78.0f);
    n2o_ink_arrow(ink, ARROW_DOWN, -52.0f, 196.0f);
    n2o_ink_footer(ink, n2o_text(900), NULL);
}

/* ---------------------------------------------------------------- features, 800667E0; its lens flare is not in the port */

enum { FEATURE_ROWS = 4 };

static uint8_t *feature_of(n2o_menu *m, int row)
{
    return row == 0 ? &m->options.lens : row == 1 ? &m->options.roll_locked : row == 2 ? &m->options.random_eggs : &m->options.selectable;
}

static void features_step(n2o_menu *m, const menu_keys *k)
{
    row_step(m, keys_any(k), FEATURE_ROWS);
    const int by = turned(m, k, false);
    if (!by)
        return;
    cycle(feature_of(m, m->row), by, m->row ? 2 : 3);
    n2o_sound_menu(SOUND_CHANGE);
}

static void features_build(const n2o_menu *m, const menu_ink *ink)
{
    static const uint16_t k_text[FEATURE_ROWS][4] = { { 463, 464, 465, 466 }, { 467, 468, 469 }, { 479, 481, 480 }, { 484, 485, 486 } };
    n2o_ink_heading(ink, n2o_text(338));
    for (int row = 0; row < FEATURE_ROWS; row++) {
        const float y = 95.0f + 20.0f * (float)row;
        const int value = *feature_of((n2o_menu *)(uintptr_t)m, row);
        n2o_ink_right(ink, n2o_text(k_text[row][0]), -36.0f, y, row == m->row ? 0xFFE0E0 : 0x606060);
        n2o_ink_left(ink, n2o_text(k_text[row][1 + value % 3]), 28.0f, y, 0x4040FF);
    }
    n2o_ink_arrow(ink, ARROW_UP, -52.0f, 84.0f);
    n2o_ink_arrow(ink, ARROW_DOWN, -52.0f, 184.0f);
    n2o_ink_footer(ink, n2o_text(900), NULL);
}

/* ---------------------------------------------------------------- the port's own page: words made for it */

n2o_signs n2o_signs_shown(const n2o_menu *m) { return m->signs > N2O_SIGNS_AUTO && m->signs < N2O_SIGNS_COUNT ? (n2o_signs)m->signs : plat_signs(); }

static void port_step(n2o_menu *m, const menu_keys *k)
{
    port_row rows[PORT_ROWS];
    row_step(m, keys_any(k), port_rows(m, rows));
    const port_row row = rows[m->row];
    const int by = turned(m, k, row == PORT_MUSIC || row == PORT_EFFECTS || row == PORT_DEPTH);
    if (row == PORT_MUSIC || row == PORT_EFFECTS)
        sound_value(m, row == PORT_MUSIC ? ROW_MUSIC : ROW_EFFECTS, by);
    else if (row == PORT_DEPTH && volume(&m->depth, by, MENU_DEPTH_MAX))
        n2o_sound_menu(SOUND_MOVE);
    else if (row == PORT_STYLE && by) {
        m->flat_3d ^= 1;
        n2o_sound_menu(SOUND_CHANGE);
    } else if (row == PORT_WIDE && by) {
        m->wide_800 ^= 1;
        n2o_sound_menu(SOUND_CHANGE);
    } else if (row == PORT_AA && by) {
        m->aa_2x ^= 1;
        n2o_sound_menu(SOUND_CHANGE);
    } else if (row == PORT_RUMBLE && by) {
        m->rumble ^= 1;
        heard(m, SOUND_CHANGE);
    } else if (row == PORT_SIGNS && by) {
        cycle(&m->signs, by, N2O_SIGNS_COUNT);
        n2o_sound_menu(SOUND_CHANGE);
    } else if (row == PORT_LOOK && (keys_any(k) & KEY_YES) && m->page == N2O_PAGE_PAUSED) {
        m->pause_menu = N2O_PAUSE_MENU_LOOK;
        m->row = 0;
        n2o_sound_menu(SOUND_YES);
    } else if (row == PORT_LOOK && (keys_any(k) & KEY_YES))
        n2o_menu_go(m, N2O_PAGE_LOOK, SOUND_YES);
    else if (row == PORT_QUIT && (keys_any(k) & KEY_YES)) {
        n2o_save_write(m, NULL);
        m->ended = 1;
    }
}

static void port_build(const n2o_menu *m, const menu_ink *ink)
{
    static const char *const k_name[PORT_ROWS] = { "Music", "Effects", "3D style", "3D depth", "800px mode", "2x AA", "Rumble", "Buttons", "Look", "Close N2O" };
    static const char *const k_signs[N2O_SIGNS_COUNT] = { "automatic  ^#@%", "PlayStation  ^#@%", "3DS  ^#@%", "Xbox  ^#@%" };
    port_row rows[PORT_ROWS];
    const int count = port_rows(m, rows);
    n2o_ink_heading(ink, "Port options");
    for (int i = 0; i < count; i++) {
        const port_row row = rows[i];
        const float y = 56.0f + 17.5f * (float)i;
        const bool chosen = i == m->row;
        n2o_ink_right(ink, k_name[row], -36.0f, y, name_color(chosen));
        if (row == PORT_MUSIC || row == PORT_EFFECTS)
            n2o_ink_bar(ink, -24.0f, y + 3.0f, row == PORT_MUSIC ? m->music_volume : m->effect_volume, MENU_VOLUME_MAX, chosen);
        else if (row == PORT_DEPTH)
            n2o_ink_bar(ink, -24.0f, y + 3.0f, m->depth, MENU_DEPTH_MAX, chosen);
        else
            n2o_ink_left(ink, row == PORT_RUMBLE || row == PORT_WIDE || row == PORT_AA
                       ? ((row == PORT_RUMBLE ? m->rumble : row == PORT_WIDE ? m->wide_800 : m->aa_2x) ? "on" : "off")
                       : row == PORT_STYLE ? (m->flat_3d ? "classic" : "deep") : row == PORT_SIGNS ? k_signs[m->signs % N2O_SIGNS_COUNT] : "press %", -24.0f, y, 0x4040C0);
    }
    n2o_ink_footer(ink, n2o_text(900), m->row >= port_place(m, PORT_LOOK) ? n2o_text(902) : NULL);
}

/* ---------------------------------------------------------------- cheats: what the original's codes did (8006761C, page 0xF), as switches */

typedef enum { CHEAT_LIVES, CHEAT_WEAPONS, CHEAT_FIREWALLS, CHEAT_CHAIN, CHEAT_LEVELS, CHEAT_BONUS, CHEAT_WATER, CHEAT_SHIP, CHEAT_NONE, CHEAT_ROWS } cheat_row;

static uint8_t *cheat_of(n2o_menu *m, int row)
{
    n2o_options *o = &m->options;
    uint8_t *const at[CHEAT_NONE] = { &o->cheat_lives, &o->cheat_weapons, &o->cheat_firewalls, &o->cheat_no_reset, &o->cheat_levels, &o->cheat_bonus, &o->cheat_water, &m->cheat_ship };
    return at[row];
}

void n2o_ships_count(n2o_menu *m)
{
    m->ship_count = m->fifth_found || m->cheat_ship ? 5 : 4;
    for (int who = 0; who < 2; who++)
        if (m->ship[who] >= m->ship_count)
            m->ship[who] = 0;
}

static void cheats_step(n2o_menu *m, const menu_keys *k)
{
    row_step(m, keys_any(k), CHEAT_ROWS);
    const int by = turned(m, k, false);
    if (m->row == CHEAT_NONE ? !(keys_any(k) & KEY_YES) : !by)
        return;
    if (m->row == CHEAT_NONE)
        for (int row = 0; row < CHEAT_NONE; row++)
            *cheat_of(m, row) = 0;
    else
        *cheat_of(m, m->row) ^= 1;
    n2o_ships_count(m);
    if (m->start_stage >= m->best_stage && !m->options.cheat_levels)
        m->start_stage = (int16_t)(m->best_stage - 1);
    n2o_sound_menu(SOUND_CHANGE);
}

static void cheats_build(const n2o_menu *m, const menu_ink *ink)
{
    static const char *const k_name[CHEAT_ROWS] = { "Infinite lives", "Infinite weapons", "Infinite firewalls", "Keep chain", "All levels", "Bonus levels", "Underwater", "Speedcore", "Disable cheats" };
    n2o_ink_heading(ink, "Cheats");
    for (int row = 0; row < CHEAT_ROWS; row++) {
        const float y = 48.0f + 17.0f * (float)row;
        const bool on = row != CHEAT_NONE && *cheat_of((n2o_menu *)(uintptr_t)m, row);
        n2o_ink_right(ink, k_name[row], -12.0f, y, name_color(row == m->row));
        n2o_ink_left(ink, row == CHEAT_NONE ? "press %" : on ? "on" : "off", 0.0f, y, row == CHEAT_NONE || on ? 0x4040C0 : 0x606070);
    }
    n2o_ink_footer(ink, n2o_text(900), m->row == CHEAT_NONE ? n2o_text(902) : NULL);
}

/* ---------------------------------------------------------------- the look: new, or as the original (SPEC.md 5.8) */

typedef enum { LOOK_ALL, LOOK_TEXTURES, LOOK_MODELS, LOOK_WALLS, LOOK_MOTION, LOOK_ROWS } look_row;

static uint8_t *look_of(n2o_menu *m, int row)
{
    return row == LOOK_TEXTURES ? &m->old_textures : row == LOOK_MODELS ? &m->old_models : row == LOOK_WALLS ? &m->old_walls : &m->old_motion;
}

/* 0: all four are new, 1: all are the original's, 2: some of each. */
static int whole_look(const n2o_menu *m)
{
    const int old = m->old_textures + m->old_models + m->old_walls + m->old_motion;
    return old == 0 ? 0 : old == LOOK_ROWS - 1 ? 1 : 2;
}

static void look_step(n2o_menu *m, const menu_keys *k)
{
    row_step(m, keys_any(k), LOOK_ROWS);
    const int by = turned(m, k, false);
    if (!by)
        return;
    if (m->row != LOOK_ALL)
        *look_of(m, m->row) ^= 1;
    else {
        const uint8_t old = whole_look(m) == 0;     /* from a mixture to the new look */
        for (int row = LOOK_TEXTURES; row < LOOK_ROWS; row++)
            *look_of(m, row) = old;
    }
    n2o_sound_menu(SOUND_CHANGE);
}

/* What the row says when the pack is without the set that is chosen and the other is shown; NULL: it is there. */
static const char *look_missing(const n2o_menu *m, int row)
{
    const unsigned missing = n2o_look_missing();
    if (row == LOOK_TEXTURES && m->old_textures && (missing & N2O_LOOK_NO_OLD_TEXTURES))
        return "new only";
    if (row == LOOK_MODELS && !m->old_models && (missing & N2O_LOOK_NO_DETAILED_MODELS))
        return "original only";
    return NULL;
}

static void look_build(const n2o_menu *m, const menu_ink *ink)
{
    static const char *const k_name[LOOK_ROWS] = { "Look", "Textures", "Enemy models", "Tunnel walls", "Motion" };
    static const char *const k_value[LOOK_ROWS][3] = { { "new", "original", "custom" }, { "new", "original" }, { "detailed", "original" },
                                                       { "rounded", "flat panels" }, { "smooth", "original steps" } };
    n2o_ink_heading(ink, "Look");
    for (int row = 0; row < LOOK_ROWS; row++) {
        const float y = 66.0f + 26.0f * (float)row;
        const int value = row == LOOK_ALL ? whole_look(m) : *look_of((n2o_menu *)(uintptr_t)m, row);
        const char *missing = look_missing(m, row);
        n2o_ink_right(ink, k_name[row], -36.0f, y, name_color(row == m->row));
        n2o_ink_left(ink, missing ? missing : k_value[row][value], -24.0f, y, missing ? 0x606070 : 0x4040C0);
    }
    n2o_ink_footer(ink, n2o_text(900), NULL);
}

/* ---------------------------------------------------------------- the controller, page 8 */

enum { PAD_BUTTONS = 12, ACTIONS = 11, OWN_SETUP = 5 };
/* 80090428: L2, L1, Up, Left, Right, Down, R2, R1, Triangle, Square, Circle, Cross. */
static const uint16_t k_button[PAD_BUTTONS] = { N2O_PAD_L2, N2O_PAD_L1, N2O_PAD_UP, N2O_PAD_LEFT, N2O_PAD_RIGHT, N2O_PAD_DOWN,
    N2O_PAD_R2, N2O_PAD_R1, N2O_PAD_TRIANGLE, N2O_PAD_SQUARE, N2O_PAD_CIRCLE, N2O_PAD_CROSS };
/* 800903C8: for each of those the number of the action, as texts 401 to 411; 0 nothing. The last is where the player's
 * own starts from. */
static const uint8_t k_setup[MENU_SETUPS][PAD_BUTTONS] = {
    { 7, 1, 3, 4, 5, 0, 2, 6, 8, 9, 10, 11 }, { 1, 1, 3, 4, 5, 0, 6, 6, 8, 9, 10, 11 }, { 7, 1, 3, 4, 5, 0, 2, 6, 11, 9, 10, 8 },
    { 7, 8, 3, 4, 5, 0, 2, 9, 11, 1, 10, 6 }, { 7, 1, 3, 4, 5, 0, 2, 8, 9, 10, 6, 11 }, { 1, 2, 3, 4, 5, 0, 6, 7, 8, 9, 10, 11 },
};
/* Which bit of n2o_action each of them is. */
static const uint8_t k_action[ACTIONS] = { 6, 8, 4, 9, 10, 5, 7, 3, 2, 1, 0 };
/* 800908B8: in this order the player is asked for his own; the last two may be left out. */
static const uint8_t k_asked[ACTIONS + 1] = { 0, 4, 5, 11, 10, 9, 8, 3, 1, 6, 2, 7 };

static bool empty(const uint8_t setup[PAD_BUTTONS])
{
    for (int i = 0; i < PAD_BUTTONS; i++)
        if (setup[i])
            return false;
    return true;
}

static const uint8_t *setup_of(const n2o_menu *m, int who)
{
    if (m->setup[who] == OWN_SETUP && (m->redefine[who] || !empty(m->own_setup[who])))
        return m->own_setup[who];
    return k_setup[m->setup[who] < MENU_SETUPS ? m->setup[who] : 0];
}

void n2o_setup_apply(n2o_menu *m, int who)
{
    const uint8_t *setup = setup_of(m, who);
    memset(m->buttons[who], 0, sizeof m->buttons[who]);
    for (int i = 0; i < PAD_BUTTONS; i++)
        if (setup[i] >= 1 && setup[i] <= ACTIONS)
            m->buttons[who][k_action[setup[i] - 1]] |= k_button[i];
}

/* One action after the other; a button counts only while no other is held and if it is still free. */
static void redefine_step(n2o_menu *m, int who)
{
    const uint16_t held = m->pad_held[who], pressed = m->pad_pressed[who];
    if (pressed & N2O_PAD_SELECT) {
        memcpy(m->own_setup[who], m->old_setup[who], sizeof m->own_setup[who]);
        m->redefine[who] = 0;
        n2o_sound_menu(SOUND_CHANGE);
        return;
    }
    if (pressed & N2O_PAD_START) {
        if (m->redefine[who] >= 10) {
            m->redefine[who] = 0;
            n2o_sound_menu(SOUND_BACK);
        }
        return;
    }
    for (int i = 0; i < PAD_BUTTONS; i++)
        if (held == k_button[i] && pressed && !m->own_setup[who][i]) {
            m->own_setup[who][i] = k_asked[m->redefine[who]];
            m->redefine[who] = (uint8_t)(m->redefine[who] < ACTIONS ? m->redefine[who] + 1 : 0);
            n2o_sound_menu(SOUND_BACK);
            return;
        }
}

static void redefine_start(n2o_menu *m, int who)
{
    if (empty(m->own_setup[who]))
        memcpy(m->own_setup[who], k_setup[OWN_SETUP], sizeof m->own_setup[who]);
    memcpy(m->old_setup[who], m->own_setup[who], sizeof m->old_setup[who]);
    memset(m->own_setup[who], 0, sizeof m->own_setup[who]);
    m->redefine[who] = 1;
    n2o_sound_menu(SOUND_YES);
}

/* column: the player whose controller is shown; cross on the other controller changes to that one. */
static void controls_step(n2o_menu *m, const menu_keys *k)
{
    const int who = m->column & 1;
    if (m->redefine[who]) {
        redefine_step(m, who);
        return;
    }
    if (k->pressed[who ^ 1] & KEY_YES) {
        m->column ^= 1;
        n2o_sound_menu(SOUND_YES);
        return;
    }
    const uint16_t pressed = k->pressed[who];
    if ((pressed & KEY_START) && m->setup[who] == OWN_SETUP)
        redefine_start(m, who);
    else if (pressed & (KEY_LEFT | KEY_RIGHT)) {
        cycle(&m->setup[who], pressed & KEY_LEFT ? -1 : 1, MENU_SETUPS);
        n2o_sound_menu(SOUND_MOVE);
    } else if (keys_any(k) & (KEY_BACK | KEY_YES)) {
        n2o_setup_apply(m, 0);
        n2o_setup_apply(m, 1);
        leave(m, KEY_BACK);
    }
}

static void button_build(const menu_ink *ink, n2o_signs signs, int button, float x, float y)
{
    static const char *const k_name[N2O_SIGNS_COUNT - 1][PAD_BUTTONS] = { { "L2", "L1", "", "", "", "", "R2", "R1", "^", "#", "@", "%" },
        { "ZL", "L", "", "", "", "", "ZR", "R", "^", "#", "@", "%" }, { "LT", "LB", "", "", "", "", "RT", "RB", "^", "#", "@", "%" } };
    static const uint8_t k_way[4] = { ARROW_UP, ARROW_LEFT, ARROW_RIGHT, ARROW_DOWN };
    if (button >= 2 && button <= 5)
        n2o_ink_arrow(ink, (menu_arrow)k_way[button - 2], x, y + 7.0f);
    else
        n2o_ink_box(ink, k_name[signs - 1][button], x, y, 0xA0A0A0);
}

static void controls_build(const n2o_menu *m, const menu_ink *ink)
{
    const int who = m->column & 1;
    const uint8_t *setup = setup_of(m, who);
    const uint32_t color = who ? 0xFF5050 : 0x5050FF;
    const int32_t number = m->setup[who] + 1;
    char text[64];
    n2o_ink_box(ink, n2o_text(who ? 182 : 181), 0.0f, 12.0f, 0x909090);
    if (m->redefine[who])
        n2o_text_fill(text, sizeof text, n2o_text(415), NULL, n2o_text(400 + k_asked[m->redefine[who]]));
    else
        n2o_text_fill(text, sizeof text, n2o_text(412), &number, NULL);
    n2o_ink_box(ink, text, 0.0f, 30.0f, color);
    /* The left hand's buttons at the left, the right hand's at the right, as on the controller. */
    for (int i = 0; i < PAD_BUTTONS; i++) {
        const float x = i < 6 ? -138.0f : 14.0f, y = 58.0f + 19.0f * (float)(i % 6);
        button_build(ink, n2o_signs_shown(m), i, x, y);
        n2o_ink_left(ink, setup[i] ? n2o_text(400 + setup[i]) : "-", x + 14.0f, y, setup[i] ? 0xC0C0C0 : 0x505050);
    }
    if (m->redefine[who])
        n2o_ink_box(ink, n2o_text(m->redefine[who] >= 10 ? 414 : 453), 0.0f, 184.0f, color);
    else {
        n2o_ink_arrow(ink, ARROW_LEFT, -100.0f, 37.0f);
        n2o_ink_arrow(ink, ARROW_RIGHT, 100.0f, 37.0f);
        n2o_ink_box(ink, n2o_text(m->setup[who] == OWN_SETUP ? 413 : who ? 488 : 489), 0.0f, 180.0f, color);
        n2o_ink_footer(ink, n2o_text(900), n2o_text(902));
    }
}

/* ---------------------------------------------------------------- which page */

bool n2o_option_step(n2o_menu *m, int page, const menu_keys *k)
{
    if (page == N2O_PAGE_CONTROLS) {
        controls_step(m, k);
        return true;
    }
    if (page != N2O_PAGE_SOUND && page != N2O_PAGE_FEATURES && page != N2O_PAGE_PORT && page != N2O_PAGE_LOOK && page != N2O_PAGE_CHEATS)
        return false;
    if (m->page_timer == 1)
        m->row = 0;
    if (leave(m, keys_any(k)))
        return true;
    if (page == N2O_PAGE_SOUND)
        sound_step(m, k);
    else if (page == N2O_PAGE_FEATURES)
        features_step(m, k);
    else if (page == N2O_PAGE_LOOK)
        look_step(m, k);
    else if (page == N2O_PAGE_CHEATS)
        cheats_step(m, k);
    else
        port_step(m, k);
    return true;
}

bool n2o_option_build(const n2o_menu *m, int page, n2o_scene *out)
{
    const menu_ink ink = { out, 1.0f };
    switch (page) {
    case N2O_PAGE_SOUND: sound_build(m, &ink); return true;
    case N2O_PAGE_FEATURES: features_build(m, &ink); return true;
    case N2O_PAGE_PORT: port_build(m, &ink); return true;
    case N2O_PAGE_LOOK: look_build(m, &ink); return true;
    case N2O_PAGE_CHEATS: cheats_build(m, &ink); return true;
    case N2O_PAGE_CONTROLS: controls_build(m, &ink); return true;
    default: return false;
    }
}

/* ---------------------------------------------------------------- over a stopped game: 8003BF58, 8002A7C4, 80028BF0 */

enum { PANEL_HELP, PANEL_EFFECTS, PANEL_AMBIENT, PANEL_MUSIC, PANEL_STEREO, PANEL_TRACK, PANEL_QUIT, PANEL_ROWS };

static void resume(n2o_menu *m, n2o_game *g)
{
    n2o_pause_set(g, (n2o_pause)(N2O_PAUSE_PAUSED | N2O_PAUSE_OPTIONS | N2O_PAUSE_QUIT), false);
    m->page = N2O_PAGE_NONE;
    n2o_sound_menu(SOUND_YES);
}

void n2o_pause_end(n2o_menu *m, n2o_game *g) { resume(m, g); }

static void quit(n2o_menu *m, n2o_game *g)
{
    resume(m, g);
    if (m->net.role && m->pause_owner) {
        m->net.leave = N2O_NET_LEAVE_HIS;   /* only he goes: src/net/host.c */
        return;
    }
    if (m->net.role)
        m->net.leave = N2O_NET_LEAVE_OURS;
    n2o_menu_show(m, N2O_PAGE_TITLE);
}

/* "continue, quit", then "ok to quit? no, yes". */
static void quit_step(n2o_menu *m, n2o_game *g, uint16_t pressed)
{
    if (pressed & KEY_SELECT)
        resume(m, g);
    else if (((pressed & KEY_UP) && m->pause_yes) || ((pressed & KEY_DOWN) && !m->pause_yes)) {
        m->pause_yes ^= 1;
        n2o_sound_menu(SOUND_MOVE);
    } else if (pressed & KEY_YES) {
        n2o_sound_menu(SOUND_CHANGE);
        if (!m->pause_yes)
            resume(m, g);
        else if (m->pause_mode == N2O_PAUSE_QUIT_SURE)
            quit(m, g);
        else {
            m->pause_mode = N2O_PAUSE_QUIT_SURE;
            m->pause_yes = 0;
        }
    }
}

static void panel_value(n2o_menu *m, n2o_game *g, int by)
{
    static const uint8_t k_row[PANEL_ROWS] = { 0, ROW_EFFECTS, ROW_AMBIENT, ROW_MUSIC, ROW_STEREO, ROW_TRACK, 0 };
    if (m->row == PANEL_HELP && by && m->net.role)
        return;                             /* help would stop the other player too */
    if (m->row == PANEL_HELP && by) {
        m->help ^= 1;
        n2o_help_done(g);
        g->help_code = m->help ? 0 : -1;
        n2o_sound_menu(SOUND_BACK);
    } else if (m->row != PANEL_QUIT)
        sound_value(m, k_row[m->row], by);
}

static void panel_step(n2o_menu *m, n2o_game *g, const menu_keys *k, uint16_t pressed)
{
    if (pressed & (KEY_SELECT | KEY_START | KEY_BACK)) {
        n2o_save_write(m, g);
        resume(m, g);
    } else if (m->row == PANEL_QUIT && (pressed & KEY_YES)) {
        m->pause_mode = N2O_PAUSE_QUIT_SURE;
        m->pause_yes = 0;
        n2o_sound_menu(SOUND_CHANGE);
    } else {
        row_step(m, pressed, PANEL_ROWS);
        const menu_keys own = { { k->held[m->pause_owner & 1], 0 }, { pressed, 0 } };
        panel_value(m, g, turned(m, &own, m->row >= PANEL_EFFECTS && m->row <= PANEL_MUSIC));
    }
}

/* The port's own: "continue", its options, "quit". The options lie over the game, so that the depth and the look can be seen at once. */
enum { PAUSED_CONTINUE, PAUSED_PORT, PAUSED_QUIT, PAUSED_ROWS };

static void paused_step(n2o_menu *m, n2o_game *g, const menu_keys *k, uint16_t pressed)
{
    const menu_keys own = { { k->held[m->pause_owner & 1], 0 }, { pressed, 0 } };
    if (m->pause_menu != N2O_PAUSE_MENU_LIST) {
        if (leave(m, pressed))
            return;
        if (m->pause_menu == N2O_PAUSE_MENU_LOOK)
            look_step(m, &own);
        else
            port_step(m, &own);
        return;
    }
    row_step(m, pressed, PAUSED_ROWS);
    if (!(pressed & KEY_YES))
        return;
    if (m->row == PAUSED_CONTINUE)
        resume(m, g);
    else if (m->row == PAUSED_PORT) {
        m->pause_menu = N2O_PAUSE_MENU_PORT;
        m->row = 0;
        n2o_sound_menu(SOUND_YES);
    } else {
        m->pause_mode = N2O_PAUSE_QUIT_SURE;
        m->pause_yes = 0;
        n2o_sound_menu(SOUND_CHANGE);
    }
}

/* Only the player who stopped the game may go on. */
void n2o_pause_step(n2o_menu *m, n2o_game *g, const menu_keys *k)
{
    const uint16_t pressed = k->pressed[m->pause_owner & 1];
    if (m->pause_mode == N2O_PAUSE_PANEL)
        panel_step(m, g, k, pressed);
    else if (pressed & KEY_START) {
        if (m->pause_menu > N2O_PAUSE_MENU_LIST)
            n2o_save_write(m, g);
        resume(m, g);
    } else if (m->pause_mode == N2O_PAUSE_PLAIN && m->pause_menu && !(m->pause_menu == N2O_PAUSE_MENU_LIST && (pressed & KEY_SELECT))) {
        paused_step(m, g, k, pressed);
        if (m->page == N2O_PAGE_PAUSED)     /* no "Paused" of the display under the options */
            n2o_pause_set(g, N2O_PAUSE_OPTIONS, m->pause_menu > N2O_PAUSE_MENU_LIST);
    } else if (m->pause_mode != N2O_PAUSE_PLAIN)
        quit_step(m, g, pressed);
    else if (pressed & KEY_SELECT) {        /* 8003BF18 */
        m->pause_mode = N2O_PAUSE_QUIT_ASK;
        m->pause_yes = 0;
        n2o_sound_menu(SOUND_CHANGE);
    }
}

static void panel_build(const n2o_menu *m, const menu_ink *ink)
{
    char text[40];
    n2o_ink_fill(ink, -146.0f, 44.0f, 292.0f, 144.0f, 0x000000, 0.72f);
    for (int row = 0; row < PANEL_ROWS; row++) {
        const float y = 52.0f + 18.0f * (float)row;
        const bool chosen = row == m->row;
        const uint32_t color = chosen ? 0xF0F0F0 : 0x20A020;
        const uint8_t *bar = row >= PANEL_EFFECTS && row <= PANEL_MUSIC ? volume_of((n2o_menu *)(uintptr_t)m, ROW_EFFECTS + row - PANEL_EFFECTS) : NULL;
        if (bar) {
            static const uint16_t k_name[3] = { 103, 107, 108 };
            n2o_ink_right(ink, n2o_text(k_name[row - PANEL_EFFECTS]), -12.0f, y, color);
            n2o_ink_bar(ink, -4.0f, y + 3.0f, *bar, MENU_VOLUME_MAX, chosen);
            continue;
        }
        const char *words = row == PANEL_HELP ? n2o_text(m->help ? 138 : 139) : row == PANEL_STEREO ? n2o_text(m->mono ? 106 : 104)
                          : row == PANEL_TRACK ? track_words(m, text, sizeof text) : n2o_text(chosen ? 119 : 118);
        n2o_ink_box(ink, words, 0.0f, y, color);
    }
}

void n2o_pause_build(const n2o_menu *m, n2o_scene *out)
{
    const menu_ink ink = { out, 1.0f };
    if (m->pause_mode == N2O_PAUSE_PANEL) {
        panel_build(m, &ink);
        return;
    }
    if (m->pause_mode == N2O_PAUSE_PLAIN && m->pause_menu > N2O_PAUSE_MENU_LIST) {
        n2o_ink_fill(&ink, -156.0f, 10.0f, 312.0f, 218.0f, 0x000000, 0.6f);
        if (m->pause_menu == N2O_PAUSE_MENU_LOOK)
            look_build(m, &ink);
        else
            port_build(m, &ink);
        return;
    }
    if (m->clock & 0x30)
        n2o_ink_box(&ink, n2o_text(102), 0.0f, 48.0f, 0x8010F0);
    if (m->pause_mode == N2O_PAUSE_PLAIN) {
        for (int row = 0; m->pause_menu && row < PAUSED_ROWS; row++)
            n2o_ink_box(&ink, row == PAUSED_PORT ? "Port options" : n2o_text(row ? 495 : 494), 0.0f, 84.0f + 18.0f * (float)row, row == m->row ? 0xF0F0F0 : 0x00F000);
        return;
    }
    const bool sure = m->pause_mode == N2O_PAUSE_QUIT_SURE;
    if (sure)
        n2o_ink_box(&ink, n2o_text(498), 0.0f, 84.0f, 0x00F000);
    n2o_ink_box(&ink, n2o_text(sure ? 497 : 494), 0.0f, 100.0f, m->pause_yes ? 0x00F000 : 0xF0F0F0);
    n2o_ink_box(&ink, n2o_text(sure ? 496 : 495), 0.0f, 116.0f, m->pause_yes ? 0xF0F0F0 : 0x00F000);
}
