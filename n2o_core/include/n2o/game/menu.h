/* Module 7, menus and saves.
 *
 * What app.c does with it. Once, after n2o_game_init: n2o_menu_init(m, pack); n2o_menu_open(m, N2O_PAGE_TITLE);
 * n2o_sound_options(m). Then in every step of 1/60 s, in this order:
 *
 *     n2o_menu_input(m, pads, n2o_menu_active(m), in);
 *     n2o_menu_step(m, g, in);                      loads levels: up to a few hundred ms on a 3DS
 *     if (m->level_serial != serial) { serial = m->level_serial; n2o_art_level(g); n2o_view_reset(); n2o_sound_reset(); }
 *     n2o_step(g, in);                              always; it stands still by itself under a page or a pause
 *     n2o_view_events(g);
 *     n2o_sound_step(g, g->events, g->event_count);
 *
 * and in every picture, between rd_frame_begin and rd_frame_end:
 *
 *     n2o_scene_clear(s);
 *     if (n2o_menu_world(g)) { n2o_view_build(...); n2o_hud_build(g, s); }
 *     n2o_menu_build(m, s);  last: pages, pause, help and the white of a page change lie over everything.
 *
 * The program ends when n2o_menu_running(m) is false. The 3DS reads m->depth (0 flat .. 10, 5 as designed) as a
 * factor of its slider. Saves are written by the menus themselves; app.c never calls n2o_save_*. */
#ifndef N2O_GAME_MENU_H
#define N2O_GAME_MENU_H

#include "n2o/game/ship.h"
#include "n2o/game/state.h"
#include "n2o/pack.h"
#include "n2o/platform.h"

typedef struct n2o_scene n2o_scene;

typedef enum {                              /* 80090624, numbers of 8006761C */
    N2O_PAGE_MAIN = 0x00, N2O_PAGE_OPTIONS = 0x01, N2O_PAGE_CREDITS = 0x02, N2O_PAGE_ONE_PLAYER = 0x03,
    N2O_PAGE_START_LEVEL = 0x04, N2O_PAGE_SHIP = 0x05, N2O_PAGE_START_LEVEL_2 = 0x06, N2O_PAGE_NEXT_LEVEL = 0x07,
    N2O_PAGE_CONTROLS = 0x08, N2O_PAGE_CENTRE = 0x09, N2O_PAGE_SAVE_SETUP = 0x0A, N2O_PAGE_LEVEL_BONUS = 0x0B,
    N2O_PAGE_LEVEL_BONUS_2 = 0x0C, N2O_PAGE_SHIP_2 = 0x0D, N2O_PAGE_CHEATS = 0x0F, N2O_PAGE_SAVE = 0x10, N2O_PAGE_LOAD = 0x11,
    N2O_PAGE_LOAD_SETUP = 0x12, N2O_PAGE_SOUND = 0x13, N2O_PAGE_FEATURES = 0x14, N2O_PAGE_KILL_BONUS = 0x15,
    N2O_PAGE_ENTER_BONUS = 0x16, N2O_PAGE_NAME = 0x17, N2O_PAGE_HIGH_SCORES = 0x18, N2O_PAGE_TO_MAIN = 0x19,
    N2O_PAGE_COMPLETE = 0x1A, N2O_PAGE_SAVE_SCORES = 0x1B, N2O_PAGE_FADE_OUT = 0x1D, N2O_PAGE_FADE_IN = 0x1E,
    N2O_PAGE_TITLE = 0x40, N2O_PAGE_PAUSED = 0x41, N2O_PAGE_PORT = 0x42, N2O_PAGE_LOOK = 0x43, N2O_PAGE_NET = 0x44, N2O_PAGE_NONE = 0xFF      /* new: outside the original's page switch */
} n2o_page;

typedef struct n2o_score_line { char name[12]; int32_t score; uint8_t stage, ship, unused[2]; } n2o_score_line;
#define N2O_SCORE_LINES 10

/* A game between two levels, as the original's memory card had it (8006E0F0). The first is written by the game itself after
 * each level, the others by the player. */
typedef struct n2o_saved_player { int32_t score; uint16_t coins; uint8_t lives, stars, ship, shields, firewalls, ammo, weapon, ammo2, weapon2; } n2o_saved_player;
typedef struct n2o_saved_game { uint8_t used, level, players, difficulty; n2o_saved_player player[2]; } n2o_saved_game;      /* level: the next one, from 1 */
#define N2O_SAVED_GAMES 9

/* The network page (net_page.c) and src/net know each other only through this: the page writes `want` and `address`, the
 * network the rest. Without a network game `role` is 0 and nothing else in the menus looks at it. */
typedef enum { N2O_NET_WANT_NOTHING, N2O_NET_WANT_HOST, N2O_NET_WANT_SEARCH, N2O_NET_WANT_JOIN } n2o_net_want;
typedef enum { N2O_NET_OFF, N2O_NET_HOSTING, N2O_NET_SEARCHING, N2O_NET_CONNECTING, N2O_NET_PLAYING } n2o_net_state;
typedef enum { N2O_NET_ALONE, N2O_NET_IS_HOST, N2O_NET_IS_CLIENT } n2o_net_role;
/* Why it ended, or did not begin. Part of the protocol. */
typedef enum {
    N2O_NET_FINE, N2O_NET_NO_SOCKET, N2O_NET_NO_ANSWER, N2O_NET_OTHER_VERSION, N2O_NET_OTHER_DATA, N2O_NET_FULL, N2O_NET_LEFT, N2O_NET_YOU_LEFT,
    N2O_NET_CUT, N2O_NET_NO_LEVEL, N2O_NET_WHYS
} n2o_net_why;
typedef enum { N2O_NOTE_NONE, N2O_NOTE_WAIT, N2O_NOTE_WEAK, N2O_NOTE_LEFT, N2O_NOTE_CUT } n2o_net_note;       /* over the game */
typedef enum { N2O_NET_STAY, N2O_NET_LEAVE_OURS, N2O_NET_LEAVE_HIS, N2O_NET_LEAVE_PAGE } n2o_net_leave;           /* who ended it; by a page's triangle */
typedef struct n2o_net_found { uint8_t ip[4]; uint16_t port, age; uint8_t open, same; } n2o_net_found;
#define N2O_NET_FOUND 4
typedef struct n2o_net_menu {
    uint8_t want, state, role, why, note;
    uint8_t leave;                          /* n2o_net_leave: the host's pages have ended the network game */
    uint8_t screen, digit;                  /* net_page.c's own */
    uint8_t address[4];                     /* to join; saved */
    uint16_t port;                          /* 0: the usual one */
    uint8_t own[4], own_known;              /* this machine's on its network */
    uint8_t found_count;
    n2o_net_found found[N2O_NET_FOUND];
} n2o_net_menu;

/* Everything the front end remembers, saves included. Module 7 may add fields at the end; the others only use what is
 * here, and only through the calls below. */
typedef struct n2o_menu {
    uint8_t page, next, previous;           /* n2o_page */
    int16_t fade;                           /* 0-255 */
    int16_t row, column;                    /* what is selected */
    int32_t spin;                           /* 2C0 menu clock, 1/5 step */
    n2o_options options;                    /* what the next game starts with */
    uint8_t difficulty, players, ship[2];
    uint8_t music_volume, effect_volume, mono, rumble;
    int16_t start_stage, best_stage;
    uint16_t buttons[2][11];                /* 80030108 key masks: N2O_PAD_* bits for n2o_action bit 0 .. 10 */
    n2o_score_line scores[N2O_SCORE_LINES];
    int32_t page_timer, page_value[4];      /* a page's own counters */
    uint16_t pad_before[2];

    /* ---- added by module 7. Others read level_serial and depth. */
    uint8_t level_serial;                   /* changes when the menus have loaded a level */
    uint8_t depth;                          /* 0-10, strength of the 3DS's third dimension, at first the most; 5 = as designed */
    uint8_t ambient_volume;                 /* 8008E888 0-31 like the other two: engine and wind */
    uint8_t music_choice;                   /* 8008E88E 0 in order, 1 random, 2-11 that CD track */
    uint8_t help;                           /* 1: help popups in play */
    uint8_t ship_count;                     /* 4, or 5 with the secret found or its cheat on: n2o_ships_count */
    uint8_t save_problem;                   /* n2o_save_state of the last reading, for the title */
    uint8_t ended;                          /* the player asked to leave the program */
    uint8_t reading;                        /* 80090634 bit per player who has not finished with this page */
    uint8_t taking_part;                    /* 80090636 bit per player in the game */
    uint8_t next_stage, bonus_for;          /* where the level pages lead; 1 or 2: into this player's bonus stage */
    uint8_t pause_mode, pause_owner, pause_yes;         /* n2o_pause_mode; who paused; what is selected */
    uint8_t pause_menu;                     /* n2o_pause_menu: the port's own, over "Paused"; not told to a network game's other player */
    uint8_t message;                        /* help text on a page or in play, 0 none: number of 8007EB68 */
    uint8_t score_entry;                    /* 394 player who writes his name, 0 none */
    uint8_t name_rank[2], name_length[2], name_at[2];   /* 8009137C 80091384 8009138C */
    int8_t wheel_last;                      /* 80090B68 */
    uint8_t setup[2], redefine[2];          /* 80090C1C controller set-up 0-5; 80090C28 action being asked for, 0 none */
    uint8_t own_setup[2][12], old_setup[2][12];         /* 80090404 800912A4: the sixth is the player's own */
    int16_t wheel_move;                     /* 800912FC */
    uint16_t wheel[2], turn;                /* 80091300 angle of the two wheels; of the backdrop */
    uint16_t buy[2];                        /* 80091340 firewalls; 0x400 agreed, 0x800 all counted */
    int16_t count_timer[2], scroll[2];      /* 80091348; 80091370 */
    int32_t coins[2], skip_bonus[2], kill_bonus[2];     /* what the bonus page still has to pay out */
    uint8_t kills[2][21][2];                /* of the level that just ended, for the kill page */
    uint8_t slide[2];                       /* steps since the ship or level was changed, up to 25 */
    uint8_t message_age, repeat, play_message;          /* play_message: the message stops play */
    uint16_t hold;                          /* 420 steps Select and Start have been held */
    uint16_t pad_held[2], pad_pressed[2];   /* the raw controller, for START and SELECT */
    uint32_t clock;                         /* steps since the program began */
    uint8_t flat_3d;                        /* 0: deep, 1: classic; how much of it is `depth` */
    uint8_t signs;                          /* n2o_signs: which buttons are shown; N2O_SIGNS_AUTO: those of the controller in use */
    uint8_t old_textures, old_models, old_walls, old_motion;    /* 1: the original's look, SPEC.md 5.8; app.c follows them */
    n2o_net_menu net;
    uint8_t turn_right;                     /* 800901F0 the backdrop's way round */
    uint8_t paint[2][4];                    /* 800909EC three colours 0-63 and a pattern 0-15, bit 7 of that: chosen, else the disc's */
    n2o_saved_game saved[N2O_SAVED_GAMES];
    uint8_t asking;                         /* the pages of saved games: 0 choosing, 1 "no" and 2 "yes" to the question, 3 done */
    n2o_update update;                      /* what the title says about a newer version of the program */
    uint16_t update_told;                   /* steps to go on saying that it failed; 1: said */
    uint8_t fifth_found, cheat_ship;        /* the first level's secret, kept; and the switch that does without it. The other cheats are in `options` */
    uint8_t wide_800;                       /* 1: the 3DS's 800px mode when the 3D slider is down; the row is hidden where plat_has_wide_mode() says no */
    uint8_t aa_2x;                          /* 1: the 3DS's 2x1 supersampling through the display transfer; the row is hidden where plat_has_aa_2x() says no */
    uint8_t paint_take[2], paint_row[2], paint_held[2];         /* 80091394 80090D84 80091230 what is being chosen on the page of ships */
} n2o_menu;

typedef enum { N2O_PAUSE_PLAIN, N2O_PAUSE_QUIT_ASK, N2O_PAUSE_QUIT_SURE, N2O_PAUSE_PANEL } n2o_pause_mode;
typedef enum { N2O_PAUSE_MENU_NONE, N2O_PAUSE_MENU_LIST, N2O_PAUSE_MENU_PORT, N2O_PAUSE_MENU_LOOK } n2o_pause_menu;
typedef enum { N2O_SAVE_GOOD, N2O_SAVE_NONE, N2O_SAVE_DAMAGED } n2o_save_state;

/* The page being shown, also while it fades. */
static inline int n2o_menu_shown(const n2o_menu *m)
{
    return m->page == N2O_PAGE_FADE_OUT ? m->previous : m->page == N2O_PAGE_FADE_IN ? m->next : m->page;
}
/* True: the buttons are for a page. False: they fly the ship. */
static inline bool n2o_menu_active(const n2o_menu *m) { return n2o_menu_shown(m) != N2O_PAGE_NONE; }
/* The tube is visible: title, play, the fly-in and the fade after a level. Not while the fly-in waits for the page of the level
 * (pages.c, launch). */
static inline bool n2o_menu_world(const n2o_game *g)
{
    return g->state == N2O_STATE_TITLE || g->state == N2O_STATE_PLAY || g->state == N2O_STATE_FADE || (g->state == N2O_STATE_MENU && g->entry && !(g->pause_flags & N2O_PAUSE_CENTRE));
}

void n2o_menu_init(n2o_menu *m, const n2o_pack *pack);      /* defaults, then the saved set-up if there is one */
void n2o_menu_open(n2o_menu *m, n2o_page page);
/* One step. Starts, pauses and continues play through rules.h. */
void n2o_menu_step(n2o_menu *m, n2o_game *g, const n2o_input in[2]);
void n2o_menu_build(const n2o_menu *m, n2o_scene *out);
/* False: the program should end. */
bool n2o_menu_running(const n2o_menu *m);

/* The player's controller as actions; `pressed` is worked out from pad_before. For menus: LEFT, RIGHT steer the
 * columns, JUMP and BRAKE are up and down, LASER accepts, SPECIAL goes back. */
void n2o_menu_input(n2o_menu *m, const n2o_pad pads[2], bool in_menu, n2o_input out[2]);

bool n2o_save_write(const n2o_menu *m, const n2o_game *g);
bool n2o_save_read(n2o_menu *m, n2o_game *g);
/* Line of LANG\ELANG.TXT by the original's number (pack "text/english"); "" when missing. */
const char *n2o_text(int number);

#endif
