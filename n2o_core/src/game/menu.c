/* Module 7: which page is open, how one leads to the next, and the way between the menus and play.
 * The original is 8006761C and the functions named below; those of the memory card are in saved.c. */
#include "menu_local.h"

#include "n2o/game/level.h"
#include "n2o/game/rules.h"
#include "n2o/game/sound.h"

#include <string.h>

enum { ENTER = -1, HOLD_TO_QUIT = 100, MESSAGE_WAIT = 25, TUTORIAL_STAGE = 4 };

/* ---------------------------------------------------------------- set-up */

static const struct { int32_t score; const char *name; } k_scores[MENU_SCORES] = {     /* 80090528 */
    { 10000, "RAT" }, { 7000, "PD" }, { 6000, "IRA" }, { 5000, "NIK" }, { 4000, "PAT" }, { 3000, "" }, { 2000, "" }, { 1000, "" },
};

static void defaults(n2o_menu *m)
{
    memset(m, 0, sizeof *m);
    m->page = m->next = m->previous = N2O_PAGE_NONE;
    m->music_volume = MENU_MUSIC;           /* 15 each in the original; see the volumes in sound_events.c */
    m->effect_volume = MENU_EFFECTS;
    m->ambient_volume = 22;
    m->rumble = 1;
    m->best_stage = 1;                      /* 800903C0 */
    m->depth = MENU_DEPTH_MAX;
    m->help = 1;
    m->ship_count = 4;
    m->wheel_last = -1;
    for (int i = 0; i < MENU_SCORES; i++) {
        m->scores[i].score = k_scores[i].score;
        strcpy(m->scores[i].name, k_scores[i].name);
    }
    for (int who = 0; who < 2; who++)
        n2o_setup_apply(m, who);
}

void n2o_menu_init(n2o_menu *m, const n2o_pack *pack)
{
    defaults(m);
    n2o_text_open(pack);
    n2o_save_read(m, NULL);
    for (int who = 0; who < 2; who++)
        n2o_setup_apply(m, who);
}

bool n2o_menu_running(const n2o_menu *m) { return !m->ended; }

/* ---------------------------------------------------------------- from page to page */

/* In a network game the pages of one player's menus are not for two. After a game comes the next one, from the ships on;
 * the main menu ends the connection, and so does the title when someone asked to quit. */
static n2o_page net_way(n2o_menu *m, n2o_page to)
{
    if (m->net.role != N2O_NET_IS_HOST || (to != N2O_PAGE_TITLE && to != N2O_PAGE_MAIN))
        return to;
    if (to == N2O_PAGE_TITLE && m->net.state == N2O_NET_PLAYING && !m->net.leave) {
        m->players = N2O_TWO_SPLIT;
        m->reading = 3;
        return N2O_PAGE_SHIP;
    }
    if (!m->net.leave)
        m->net.leave = N2O_NET_LEAVE_PAGE;
    return to;
}

void n2o_menu_go(n2o_menu *m, n2o_page to, int sound)
{
    to = net_way(m, to);
    m->previous = m->page;
    m->next = (uint8_t)to;
    m->page = N2O_PAGE_FADE_OUT;
    if (sound)
        n2o_sound_menu(sound);
}

/* page_timer ENTER: the page's own values are still to be set, which needs the game. */
void n2o_menu_show(n2o_menu *m, n2o_page page)
{
    page = net_way(m, page);
    m->previous = m->page;
    m->next = (uint8_t)page;
    m->page = N2O_PAGE_FADE_IN;
    m->fade = 255;
    m->page_timer = ENTER;
    m->message = 0;
}

void n2o_menu_open(n2o_menu *m, n2o_page page) { n2o_menu_show(m, page); }

/* Ten a step, 26 steps each way. */
static void fade_step(n2o_menu *m)
{
    if (m->page == N2O_PAGE_FADE_OUT) {
        m->fade += MENU_FADE;
        if (m->fade > 255) {
            const uint8_t from = m->previous;
            n2o_menu_show(m, (n2o_page)m->next);
            m->previous = from;
        }
    } else if (m->page == N2O_PAGE_FADE_IN) {
        m->fade -= MENU_FADE;
        if (m->fade < 1) {
            m->fade = 0;
            m->page = m->next;
        }
    }
}

/* ---------------------------------------------------------------- the ways into and out of play */

/* What the player chose, for a new game (80063C14, 800666C8). */
static void apply_choices(const n2o_menu *m, n2o_game *g)
{
    g->options = m->options;
    g->difficulty = m->difficulty;
    g->hi_score = m->scores[0].score;
    g->ship_count = m->fifth_found ? 5 : 4; /* without the cheat, so that the secret is still noticed */
    g->help_code = m->help && !m->net.role ? 0 : -1;    /* help stops the game, which is not for one of two to do */
    for (int who = 0; who < 2; who++)
        g->player[who].ship = m->ship[who];
}

static bool loaded(n2o_menu *m, bool good)
{
    if (good)
        m->level_serial++;
    else
        plat_log("menus: the level could not be loaded");
    return good;
}

void n2o_menu_play(n2o_menu *m, n2o_game *g, int stage, int bonus, bool first)
{
    plat_update_do(N2O_UPDATE_DROP);
    if (first)
        apply_choices(m, g);
    if (!loaded(m, first ? n2o_play_start(g, stage, (n2o_players)m->players) : n2o_play_next(g, stage, bonus)))
        n2o_menu_show(m, N2O_PAGE_TITLE);
}

/* 8006E500. The level itself is loaded once more when the player agrees to it on its page. */
void n2o_menu_resume(n2o_menu *m, n2o_game *g, const n2o_saved_game *from)
{
    plat_update_do(N2O_UPDATE_DROP);
    m->players = from->players;
    m->difficulty = from->difficulty;
    apply_choices(m, g);
    for (int who = 0; who < 2; who++)
        g->player[who].ship = from->player[who].ship;
    if (!loaded(m, n2o_play_start(g, from->level - 1, (n2o_players)m->players))) {
        n2o_menu_show(m, N2O_PAGE_TITLE);
        return;
    }
    n2o_attract_set(g, false);
    for (int who = 0; who < 2; who++) {
        const n2o_saved_player *s = &from->player[who];
        n2o_player *p = &g->player[who];
        n2o_tally *t = &g->tally[who];
        t->score = s->score;
        t->coins = s->coins;
        t->lives = who && m->players == N2O_ONE_PLAYER ? 0 : s->lives;
        t->stars = s->stars;
        p->shields = s->shields;
        p->firewalls = s->firewalls;
        p->ammo = s->ammo;
        p->weapon = s->weapon;
        p->ammo2 = s->ammo2;
        p->weapon2 = s->weapon2;
        g->skip_bonus[who] = 0;             /* only for who begins there */
    }
    m->taking_part = (uint8_t)((g->tally[0].lives ? 1 : 0) | (g->tally[1].lives ? 2 : 0));
    m->reading = m->taking_part;
    m->next_stage = (uint8_t)(from->level - 1);
    m->bonus_for = 0;
    n2o_menu_show(m, N2O_PAGE_NEXT_LEVEL);
}

/* 8006761C, page 7 with `tutorial` 1: the computer flies the fifth tube and explains. */
static void tutorial_start(n2o_menu *m, n2o_game *g)
{
    plat_update_do(N2O_UPDATE_DROP);
    apply_choices(m, g);
    memset(g->help_seen, 0, sizeof g->help_seen);
    g->options.tutorial = 2;
    g->difficulty = N2O_NORMAL;
    g->help_code = 0;
    if (!loaded(m, n2o_play_start(g, TUTORIAL_STAGE, N2O_ONE_PLAYER)))
        n2o_menu_show(m, N2O_PAGE_TITLE);
}

static void to_main(n2o_menu *m, n2o_game *g)
{
    g->options.tutorial = 0;
    n2o_attract_set(g, false);
    n2o_menu_show(m, N2O_PAGE_MAIN);
}

/* 8006C30C: the tube of the last game, flown by the computer. */
void n2o_menu_title(n2o_menu *m, n2o_game *g)
{
    const int stage = g->stage >= 0 && g->stage < MENU_STAGES ? g->stage : 0;
    apply_choices(m, g);
    memset(&g->options, 0, sizeof g->options);
    g->difficulty = N2O_NORMAL;
    if (loaded(m, n2o_play_start(g, stage, N2O_ONE_PLAYER)))
        n2o_attract_set(g, true);
}

/* 800647E8, 8006464C: the better score first, so that the other cannot push it down. */
void n2o_menu_after_game(n2o_menu *m, n2o_game *g)
{
    const int first = g->tally[1].score >= g->tally[0].score ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        const int who = first ^ i;
        m->name_length[who] = m->name_at[who] = 0;
        m->name_rank[who] = (uint8_t)n2o_score_insert(m, g->tally[who].score);
        if (m->name_rank[who]) {
            m->scores[m->name_rank[who] - 1].stage = (uint8_t)g->stage;
            m->scores[m->name_rank[who] - 1].ship = g->player[who].ship;
        }
    }
    m->score_entry = m->name_rank[0] ? 1 : m->name_rank[1] ? 2 : 0;
    n2o_menu_show(m, m->score_entry ? N2O_PAGE_NAME : N2O_PAGE_TITLE);
}

/* 80065090: five awards open the bonus stage, player 1 first; it uses them up, so afterwards the other one or nobody
 * has five. */
void n2o_menu_level_ended(n2o_menu *m, n2o_game *g)
{
    if (g->options.tutorial) {
        to_main(m, g);
        return;
    }
    m->taking_part = (uint8_t)(m->players == N2O_ONE_PLAYER ? 1 : (g->tally[0].lives ? 1 : 0) | (g->tally[1].lives ? 2 : 0));
    m->reading = m->taking_part;
    m->next_stage = (uint8_t)g->stage;
    m->bonus_for = 0;
    for (int who = 0; who < 2 && !m->bonus_for; who++) {
        const int stars = g->tally[who].lives ? g->tally[who].stars : 0;
        if (g->options.cheat_bonus && stars && stars < 5)
            n2o_star_add(g, who, 5 - stars);
        if (stars >= 5 || (g->options.cheat_bonus && stars))
            m->bonus_for = (uint8_t)(who + 1);
    }
    n2o_menu_show(m, m->bonus_for ? N2O_PAGE_ENTER_BONUS : N2O_PAGE_KILL_BONUS);
}

/* A page has gone white: what lies behind it is made now. */
static void enter(n2o_menu *m, n2o_game *g)
{
    m->page_timer = 0;
    memset(m->page_value, 0, sizeof m->page_value);
    m->slide[0] = m->slide[1] = 25;
    if (m->next == N2O_PAGE_TITLE)
        n2o_menu_title(m, g);
    else if (m->next != N2O_PAGE_NONE) {
        if (m->next == N2O_PAGE_SHIP && m->net.role)
            n2o_attract_set(g, false);      /* perhaps from a network game that has just ended */
        n2o_page_enter(m, g, m->next);
    } else if (m->previous == N2O_PAGE_MAIN)
        tutorial_start(m, g);
    else
        n2o_menu_play(m, g, m->next_stage, m->bonus_for, m->previous == N2O_PAGE_START_LEVEL || m->previous == N2O_PAGE_START_LEVEL_2);
}

/* ---------------------------------------------------------------- play */

/* 80067574: Select and Start held for 100 steps end the game anywhere. */
static bool quit_held(n2o_menu *m)
{
    const uint16_t both = N2O_PAD_SELECT | N2O_PAD_START;
    if ((m->pad_held[0] & both) != both)
        m->hold = 0;
    else if (++m->hold > HOLD_TO_QUIT) {
        m->hold = 0;
        return true;
    }
    return false;
}

static void pause_open(n2o_menu *m, n2o_game *g, int who, n2o_pause_mode mode)
{
    m->pause_owner = (uint8_t)who;
    m->pause_mode = (uint8_t)mode;
    m->pause_yes = 0;
    m->pause_menu = mode == N2O_PAUSE_PLAIN && !(who && m->net.role) ? N2O_PAUSE_MENU_LIST : N2O_PAUSE_MENU_NONE;    /* the options are this machine's */
    m->row = 0;
    m->page = N2O_PAGE_PAUSED;
    n2o_pause_set(g, mode == N2O_PAUSE_PANEL ? N2O_PAUSE_OPTIONS : N2O_PAUSE_PAUSED, true);
}

/* 8002CA04: a help popup has stopped the game; cross goes on, triangle switches help off for good. */
static void popup_step(n2o_menu *m, n2o_game *g, uint16_t pressed)
{
    const int code = g->help_code & 0xFF;
    if (m->play_message != code) {
        m->play_message = (uint8_t)code;
        m->message_age = 0;
    }
    if (m->message_age < MESSAGE_WAIT) {
        m->message_age++;
        return;
    }
    if (!(pressed & (N2O_PAD_CROSS | N2O_PAD_TRIANGLE)))
        return;
    n2o_help_done(g);
    m->play_message = 0;
    if (pressed & N2O_PAD_CROSS) {
        n2o_sound_menu(SOUND_BACK);
        return;
    }
    n2o_sound_menu(SOUND_CHANGE);
    if (g->options.tutorial)
        to_main(m, g);
    else {
        m->help = 0;
        g->help_code = -1;
    }
}

/* 800647E8: a game whose score has no place in the table goes to the title at once; the fade is for the page of names. */
static bool over_without_place(const n2o_menu *m, const n2o_game *g)
{
    const int32_t best = g->tally[0].score > g->tally[1].score ? g->tally[0].score : g->tally[1].score;
    return (g->pause_flags & N2O_PAUSE_GAME_OVER) && g->state == N2O_STATE_FADE && best <= m->scores[MENU_SCORES - 1].score;
}

/* 8003BF58 */
static void play_step(n2o_menu *m, n2o_game *g)
{
    const uint16_t pressed = m->pad_pressed[0] | m->pad_pressed[1];
    if (g->ship_count == 5 && !m->fifth_found) {        /* the first level's secret */
        m->fifth_found = 1;
        n2o_ships_count(m);
    }
    const n2o_result result = n2o_play_result(g);
    if (!g->options.tutorial && (result == N2O_GAME_OVER || over_without_place(m, g)))
        n2o_menu_after_game(m, g);
    else if (result != N2O_GOING)
        n2o_menu_level_ended(m, g);
    else if (quit_held(m)) {
        m->net.leave = m->net.role ? N2O_NET_LEAVE_OURS : N2O_NET_STAY;
        n2o_menu_show(m, N2O_PAGE_TITLE);
    } else if (g->options.tutorial && (pressed & N2O_PAD_TRIANGLE)) {
        n2o_help_done(g);
        to_main(m, g);
    } else if (g->pause_flags & N2O_PAUSE_HELP)
        popup_step(m, g, pressed);
    else if (g->state == N2O_STATE_PLAY)
        for (int who = 0; who < (m->players == N2O_ONE_PLAYER ? 1 : 2); who++) {
            if ((m->pad_pressed[who] & N2O_PAD_START) && (g->pause_flags & N2O_PAUSE_GAME_OVER)) {
                if (g->over_time > 1)
                    g->over_time = 1;       /* no need to watch the empty tube for 200 steps */
            } else if (m->pad_pressed[who] & N2O_PAD_START)
                pause_open(m, g, who, N2O_PAUSE_PLAIN);
            else if ((m->pad_pressed[who] & N2O_PAD_SELECT) && !g->options.tutorial)
                pause_open(m, g, who, who && m->net.role ? N2O_PAUSE_PLAIN : N2O_PAUSE_PANEL);     /* the panel is this machine's */
            if (m->page == N2O_PAGE_PAUSED)
                return;
        }
}

/* ---------------------------------------------------------------- a step */

/* 8006B598: circle explains the page. */
static int help_of(const n2o_menu *m, int page)
{
    switch (page) {
    case N2O_PAGE_MAIN: case N2O_PAGE_OPTIONS: return 0x07;
    case N2O_PAGE_ONE_PLAYER: case N2O_PAGE_SHIP: return 0x08;
    case N2O_PAGE_START_LEVEL: case N2O_PAGE_START_LEVEL_2: return 0x09;
    case N2O_PAGE_CONTROLS: return m->redefine[0] || m->redefine[1] ? 0 : 0x0A;
    case N2O_PAGE_LEVEL_BONUS: return 0x11;
    case N2O_PAGE_SOUND: return 0x1C;
    case N2O_PAGE_FEATURES: return 0x1D;
    case N2O_PAGE_KILL_BONUS: return 0x22;
    default: return 0;
    }
}

static bool may_quit(int page)
{
    return page == N2O_PAGE_NEXT_LEVEL || page == N2O_PAGE_LEVEL_BONUS || page == N2O_PAGE_KILL_BONUS || page == N2O_PAGE_ENTER_BONUS;
}

/* The message over a page takes all buttons until it is put away. */
static bool page_message(n2o_menu *m, int page, uint16_t pressed)
{
    if (m->message) {
        if (pressed & (KEY_YES | KEY_HELP | KEY_BACK)) {
            m->message = 0;
            n2o_sound_menu(SOUND_BACK);
        }
        return true;
    }
    if ((pressed & KEY_HELP) && help_of(m, page)) {
        m->message = (uint8_t)help_of(m, page);
        return true;
    }
    return false;
}

void n2o_menu_step(n2o_menu *m, n2o_game *g, const n2o_input in[2])
{
    m->clock++;
    m->spin += 5;
    m->turn = (uint16_t)((m->turn + 3) & 4095);
    fade_step(m);
    if (m->page == N2O_PAGE_FADE_IN && m->page_timer == ENTER)
        enter(m, g);
    if (m->page == N2O_PAGE_FADE_OUT || m->page == N2O_PAGE_FADE_IN)
        return;
    if (m->page == N2O_PAGE_NONE) {
        play_step(m, g);
        return;
    }
    const menu_keys k = { { in[0].held, in[1].held }, { in[0].pressed, in[1].pressed } };
    if (m->page == N2O_PAGE_PAUSED) {
        n2o_pause_step(m, g, &k);
        return;
    }
    if (may_quit(m->page) && quit_held(m)) {
        m->net.leave = m->net.role ? N2O_NET_LEAVE_OURS : N2O_NET_STAY;
        n2o_menu_go(m, N2O_PAGE_TITLE, SOUND_YES);
        return;
    }
    if (page_message(m, m->page, keys_any(&k)))
        return;
    m->page_timer++;
    if (m->page == N2O_PAGE_TITLE) {
        if (n2o_update_step(m, keys_any(&k)))
            return;
        if (keys_any(&k) & (KEY_YES | KEY_START)) {     /* 80063CD8 */
            n2o_sound_menu(SOUND_YES);
            to_main(m, g);
        }
        return;
    }
    if (m->page == N2O_PAGE_NET)
        n2o_net_page_step(m, &k);
    else if (!n2o_option_step(m, m->page, &k))
        n2o_page_step(m, g, m->page, &k);
}

/* ---------------------------------------------------------------- the controller */

static uint16_t menu_buttons(uint16_t pad)
{
    static const struct { uint16_t pad, key; } k_map[] = {
        { N2O_PAD_CROSS, KEY_YES }, { N2O_PAD_TRIANGLE, KEY_BACK }, { N2O_PAD_SQUARE, KEY_MORE }, { N2O_PAD_CIRCLE, KEY_HELP },
        { N2O_PAD_UP, KEY_UP }, { N2O_PAD_DOWN, KEY_DOWN }, { N2O_PAD_LEFT, KEY_LEFT }, { N2O_PAD_RIGHT, KEY_RIGHT },
        { N2O_PAD_START, KEY_START }, { N2O_PAD_SELECT, KEY_SELECT },
    };
    uint16_t out = 0;
    for (size_t i = 0; i < sizeof k_map / sizeof k_map[0]; i++)
        if (pad & k_map[i].pad)
            out |= k_map[i].key;
    return out;
}

static uint16_t play_buttons(const n2o_menu *m, int who, uint16_t pad)
{
    uint16_t out = 0;
    for (int i = 0; i < 11; i++)
        if (pad & m->buttons[who][i])
            out |= (uint16_t)(1u << i);
    return out;
}

void n2o_menu_input(n2o_menu *m, const n2o_pad pads[2], bool in_menu, n2o_input out[2])
{
    for (int who = 0; who < 2; who++) {
        uint16_t pad = (uint16_t)pads[who].held;
        const float x = n2o_clamp(pads[who].stick_x, -1.0f, 1.0f), y = n2o_clamp(pads[who].stick_y, -1.0f, 1.0f);
        if (in_menu)                        /* the stick moves through pages like the d-pad */
            pad |= (uint16_t)((x < -0.6f ? N2O_PAD_LEFT : x > 0.6f ? N2O_PAD_RIGHT : 0) | (y < -0.6f ? N2O_PAD_DOWN : y > 0.6f ? N2O_PAD_UP : 0));
        const uint16_t before = m->pad_before[who];
        const uint16_t held = in_menu ? menu_buttons(pad) : play_buttons(m, who, pad);
        const uint16_t old = in_menu ? menu_buttons(before) : play_buttons(m, who, before);
        out[who] = (n2o_input){ .steer = (int16_t)(in_menu || (x > -0.12f && x < 0.12f) ? 0 : (int)(x * 127.0f)), .held = held,
                                .pressed = (uint16_t)(held & ~old) };
        m->pad_held[who] = pad;
        m->pad_pressed[who] = (uint16_t)(pad & ~before);
        m->pad_before[who] = pad;
    }
}

/* ---------------------------------------------------------------- pictures */

/* 80063114, 8002378C: the logo slides in, stays four seconds and leaves; then the tube has the screen to itself. */
static void title_build(const n2o_menu *m, n2o_scene *out)
{
    enum { LOGO_STEPS = 250, SLIDE = 10 };
    const menu_ink ink = { out, 1.0f };
    const int t = m->page_timer;
    n2o_ink_window(m, out);
    n2o_ink_best(&ink, m->scores[0].score);
    if (t < LOGO_STEPS) {
        const int away = t < SLIDE ? SLIDE - t : t > LOGO_STEPS - SLIDE ? t - (LOGO_STEPS - SLIDE) : 0;
        n2o_ink_logo(&ink, 32.0f * (float)away);
    }
    if (m->save_problem == N2O_SAVE_DAMAGED)
        n2o_ink_box(&ink, "Saved data was damaged and has been replaced", 0.0f, 28.0f, 0x80C0FF);
    const char *words = n2o_update_words(m);
    n2o_ink_box(&ink, words ? words : n2o_text(101), 0.0f, 206.0f, 0x0000F0);
    n2o_update_build(m, &ink);
}

void n2o_menu_build(const n2o_menu *m, n2o_scene *out)
{
    const int page = n2o_menu_shown(m);
    n2o_flat_signs(n2o_signs_shown(m));
    if (page == N2O_PAGE_TITLE)
        title_build(m, out);
    else if (page == N2O_PAGE_PAUSED)
        n2o_pause_build(m, out);
    else if (page != N2O_PAGE_NONE) {
        n2o_ink_backdrop(m, page, out);
        if (page == N2O_PAGE_NET)
            n2o_net_page_build(m, out);
        else if (!n2o_option_build(m, page, out))
            n2o_page_build(m, page, out);
    }
    const bool tutorial = page == N2O_PAGE_NONE && m->previous == N2O_PAGE_MAIN;        /* only that way leads there */
    if (tutorial && !m->play_message)
        n2o_ink_box(&(menu_ink){ out, 1.0f }, n2o_text(178), 0.0f, 206.0f, 0x0000F0);   /* 80063188 */
    if (m->message || (page == N2O_PAGE_NONE && m->play_message)) {
        static const uint16_t k_help[44] = {        /* 8007EB68 */
            0, 601, 602, 605, 608, 609, 610, 611, 612, 613, 614, 615, 616, 617, 618, 619, 620, 621, 624, 622, 623, 625,
            626, 627, 628, 629, 630, 631, 632, 633, 634, 635, 636, 637, 638, 639, 640, 641, 642, 643, 644, 645, 646, 647,
        };
        const int code = m->message ? m->message : m->play_message;
        n2o_ink_message(out, code < 44 ? n2o_text(k_help[code]) : "", !m->message, tutorial);
    }
    if (m->page == N2O_PAGE_FADE_OUT || m->page == N2O_PAGE_FADE_IN)
        n2o_ink_white(out, (float)m->fade / 255.0f);
    if (m->net.note)
        n2o_net_note_build(m, out);
}
