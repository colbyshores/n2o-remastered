/* Private to module 7: menu.c, pages.c, options.c, save.c, text.c, menu_draw.c, sound_events.c.
 * Positions are the original's on its picture of 368 x 240, with x counted from the middle. */
#ifndef N2O_GAME_MENU_LOCAL_H
#define N2O_GAME_MENU_LOCAL_H

#include "n2o/game/level.h"
#include "n2o/game/menu.h"
#include "n2o/game/view.h"

enum { MENU_SCORES = 8, MENU_VOLUME_MAX = 31, MENU_DEPTH_MAX = 10, MENU_MUSIC = MENU_VOLUME_MAX, MENU_EFFECTS = 25, MENU_STAGES = 30, MENU_FADE = 10, MENU_SETUPS = 6 };

/* What the pages hear and play. */
enum { SOUND_YES = 0x29, SOUND_CHANGE = 0x1B, SOUND_MOVE = 0x2C, SOUND_BACK = 0x3C, SOUND_STAR = 0x1C, SOUND_PAY = 0x22, SOUND_BUY = 0x3A };

/* The buttons of a page, as n2o_menu_input gives them. */
typedef enum {
    KEY_YES = N2O_ACT_LASER, KEY_BACK = N2O_ACT_SPECIAL, KEY_MORE = N2O_ACT_FIREWALL, KEY_HELP = N2O_ACT_SHIELD,
    KEY_UP = N2O_ACT_JUMP, KEY_DOWN = N2O_ACT_BRAKE, KEY_LEFT = N2O_ACT_LEFT, KEY_RIGHT = N2O_ACT_RIGHT,
    KEY_START = N2O_ACT_SWAP, KEY_SELECT = N2O_ACT_ZOOM_OUT
} menu_key;

/* ---------------------------------------------------------------- menu.c */

typedef struct { uint16_t held[2], pressed[2]; } menu_keys;                      /* menu_key */
static inline uint16_t keys_any(const menu_keys *k) { return k->pressed[0] | k->pressed[1]; }

void n2o_menu_go(n2o_menu *m, n2o_page to, int sound);                           /* fades to another page */
void n2o_menu_show(n2o_menu *m, n2o_page page);                                  /* appears out of white */
void n2o_menu_play(n2o_menu *m, n2o_game *g, int stage, int bonus, bool first);  /* loads and flies in; first: a new game */
void n2o_menu_title(n2o_menu *m, n2o_game *g);                                   /* 8006C30C */
void n2o_menu_after_game(n2o_menu *m, n2o_game *g);                              /* 800647E8 */
void n2o_menu_level_ended(n2o_menu *m, n2o_game *g);                             /* 80065090 */

/* ---------------------------------------------------------------- pages.c and options.c */

void n2o_page_enter(n2o_menu *m, n2o_game *g, int page);
void n2o_page_step(n2o_menu *m, n2o_game *g, int page, const menu_keys *k);
void n2o_page_build(const n2o_menu *m, int page, n2o_scene *out);
/* True: the page was one of options.c. */
bool n2o_option_step(n2o_menu *m, int page, const menu_keys *k);
bool n2o_option_build(const n2o_menu *m, int page, n2o_scene *out);
void n2o_pause_step(n2o_menu *m, n2o_game *g, const menu_keys *k);
void n2o_pause_build(const n2o_menu *m, n2o_scene *out);
void n2o_pause_end(n2o_menu *m, n2o_game *g);                                    /* play goes on */
n2o_signs n2o_signs_shown(const n2o_menu *m);                                  /* the player's choice, or the controller's own */
void n2o_ships_count(n2o_menu *m);                                              /* how many there are to choose from */
void n2o_setup_apply(n2o_menu *m, int who);                                      /* 800607C4: the set-up's buttons */

/* 80064590: the place 1-8 that `score` takes in the table, 0 if none; the lines below move down. */
int n2o_score_insert(n2o_menu *m, int32_t score);
int n2o_score_rank(int32_t score);                                               /* 800618BC: number of its label */
int32_t n2o_kill_bonus(const uint8_t kills[21][2]);                              /* 80063E58 */
/* 80063218, one step after agreeing: what is to be paid now. */
typedef struct { int firewalls, coins; int32_t score; int sound; } menu_pay;
menu_pay n2o_bonus_count(n2o_menu *m, int who);
/* The wheel of the main menu and the options, 8006761C from 8006B8B8 on. -1: between two lines. */
void n2o_wheel_step(n2o_menu *m, int which, int lines, bool up, bool down);
int n2o_wheel_lines(int which);     /* how many lines wheel `which` shows here */
int n2o_wheel_line(const n2o_menu *m, int which, int lines);

/* ---------------------------------------------------------------- net_page.c */

void n2o_net_page_step(n2o_menu *m, const menu_keys *k);
void n2o_net_page_build(const n2o_menu *m, n2o_scene *out);
void n2o_net_note_build(const n2o_menu *m, n2o_scene *out);                      /* a line over the game */

/* ---------------------------------------------------------------- text.c */

void n2o_text_open(const n2o_pack *pack);
/* `form` with every %d replaced by the next number and %s by `word`; a lone % stays: it is the cross button. */
char *n2o_text_fill(char *out, size_t size, const char *form, const int32_t *numbers, const char *word);
/* Lines of a help text, 8002C774. `narrow`: the text switched its margins. */
typedef struct { char text[64]; bool narrow; } menu_line;
int n2o_text_wrap(const char *text, float width, menu_line *out, int most);
/* As n2o_flat_text_width, without the [ ] marks. */
float n2o_text_measure(const char *text, float scale);

/* ---------------------------------------------------------------- menu_draw.c */

typedef struct { n2o_scene *out; float shown; } menu_ink;                        /* shown: 0 gone .. 1 there */
/* 80062A28: centred at x, in 0xBBGGRR; what does not fit is made smaller, never cut. */
void n2o_ink_box(const menu_ink *i, const char *text, float x, float y, uint32_t color);
void n2o_ink_left(const menu_ink *i, const char *text, float x, float y, uint32_t color);
void n2o_ink_right(const menu_ink *i, const char *text, float x, float y, uint32_t color);
void n2o_ink_big(const menu_ink *i, const char *text, float x, float y, int palette);    /* the pointed letters of the levels */
void n2o_ink_fill(const menu_ink *i, float x, float y, float w, float h, uint32_t color, float alpha);
void n2o_ink_picture(const menu_ink *i, int image, float iw, float ih, float u, float v, float w, float h, float x, float y);
typedef enum { ARROW_LEFT, ARROW_RIGHT, ARROW_UP, ARROW_DOWN } menu_arrow;
float n2o_ink_fit(void);                    /* by how much places near the sides move in on a display that is not wide */
void n2o_ink_arrow(const menu_ink *i, menu_arrow which, float x, float y);
void n2o_ink_bar(const menu_ink *i, float x, float y, int value, int most, bool chosen);
void n2o_ink_heading(const menu_ink *i, const char *text);
void n2o_ink_footer(const menu_ink *i, const char *left, const char *right);     /* what triangle and cross do */
void n2o_ink_message(n2o_scene *out, const char *text, bool can_disable, bool tutorial);
void n2o_ink_backdrop(const n2o_menu *m, int page, n2o_scene *out);
void n2o_ink_logo(const menu_ink *i, float aside);
void n2o_ink_window(const n2o_menu *m, n2o_scene *out);                          /* the title: all but the demo's window */
void n2o_ink_best(const menu_ink *i, int32_t score);
void n2o_ink_white(n2o_scene *out, float strength);
/* From x on, the letters `spread` further apart than they are; palette -1: any, for shadows. */
void n2o_ink_big_at(const menu_ink *i, const char *text, float x, float y, float spread, int palette, const float color[4]);
float n2o_ink_big_width(const char *text, float spread);

/* ---------------------------------------------------------------- update_note.c */

bool n2o_update_step(n2o_menu *m, uint16_t pressed);                             /* true: the title page is locked */
const char *n2o_update_words(const n2o_menu *m);
void n2o_update_build(const n2o_menu *m, const menu_ink *ink);

/* ---------------------------------------------------------------- menu_ship.c */

void n2o_page_ship_enter(n2o_menu *m);
void n2o_page_ship_paint(const n2o_menu *m);
void n2o_page_ship_step(n2o_menu *m, const menu_keys *k);
void n2o_page_ship_build(const n2o_menu *m, int page, const menu_ink *i);
void n2o_page_turn(n2o_menu *m, uint16_t pressed);                               /* pages.c: the backdrop goes round, left and right change the way */

/* ---------------------------------------------------------------- menu_level.c */

void n2o_ink_tunnel(const menu_ink *i, int stage, int bonus, int difficulty, uint32_t clock, float distance, float speed);
void n2o_ink_level(const menu_ink *i, const char *name, const char *number, int tube, float spread, float aside, float down, int32_t spin);
void n2o_ink_level_name(const menu_ink *i, int stage, float spread, float aside, int32_t spin);    /* pages.c: 1 to 30, and its name */
void n2o_ink_insect(n2o_scene *out, int tube, float launch, float entry, int32_t spin);

/* ---------------------------------------------------------------- sound_events.c */

void n2o_sound_full(int sound);                                                  /* 8004C504: twice n2o_sound_menu */
/* The original's volume registers, 0 to 3FFF each, before the options. pan 0: from the middle. */
typedef struct { int left, right; } sound_level;
sound_level n2o_sound_sides(int level, int from_centre, int option, int limit_option);   /* 8004DB58, 8004D72C */
int n2o_sound_near(int32_t ahead, bool never_out);                               /* loudness by distance, 0: silent */
/* What n2o_sound_step would play for an event; false: silent, or no sound event. */
typedef struct { int sfx; float volume, pan, pitch; bool follows; } sound_call;
bool n2o_sound_of(const n2o_game *g, const n2o_event *e, sound_call *out);

/* ---------------------------------------------------------------- saved.c, save_old.c */

void n2o_saved_keep(n2o_menu *m, const n2o_game *g, int slot);                   /* a game before m->next_stage; 0: the game's own */
void n2o_saved_enter(n2o_menu *m);
void n2o_saved_step(n2o_menu *m, n2o_game *g, int page, const menu_keys *k);
void n2o_saved_build(const n2o_menu *m, int page, const menu_ink *ink);
void n2o_menu_resume(n2o_menu *m, n2o_game *g, const n2o_saved_game *from);      /* menu.c: to the page of its next level */
bool n2o_save_read_old(n2o_menu *m);

#endif
