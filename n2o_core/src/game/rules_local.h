/* Module 5's own calls between its files. Nobody else includes this. */
#ifndef N2O_GAME_RULES_LOCAL_H
#define N2O_GAME_RULES_LOCAL_H

#include "n2o/game/events.h"
#include "n2o/game/level.h"
#include "n2o/game/rules.h"
#include "n2o/game/tables.h"

enum { N2O_STARS_MAX = 13, N2O_STARS_BONUS = 5, N2O_SPEED_MIN = 70 };

/* ---- pickup.c */
void n2o_coin_step(n2o_game *g, n2o_object *o);                         /* 80030D64 */
void n2o_crate_step(n2o_game *g, n2o_object *o);                        /* 80030E38 */
void n2o_coin_collect(n2o_game *g, n2o_object *o, int who);             /* 8003BA04 */
void n2o_crate_collect(n2o_game *g, n2o_object *o, int who);            /* 8003B784 */
void n2o_mushroom_collect(n2o_game *g, n2o_object *o, int who);         /* 8003B8BC */
void n2o_offspring_collect(n2o_game *g, n2o_object *o, int who);        /* 800354F8 */
void n2o_disc_collect(n2o_game *g, n2o_object *o, int who);             /* 80039D94 */
/* The rules of 80039E50 (one view) or 8003A528 (split screen, view 0 then 1): contact, shooting, recycling, help. */
void n2o_view_rules(n2o_game *g, int view);

/* ---- kill.c */
/* 8003C800: after a crash in split screen the other player leads. */
void n2o_lead_reset(n2o_game *g, int who);
/* One more award, unless the player has 13. True: `*count`, the player's awards of this kind, went up. */
bool n2o_award(n2o_game *g, int who, uint8_t *count);
/* An object that became an effect: the event, then the slot is free and its type forgotten, as the original's changed. */
void n2o_burst(n2o_game *g, n2o_object *o, int effect, int who, int32_t number);
/* The two speed targets of a split screen from the common one and `lead`. */
void n2o_split_targets(n2o_game *g, int32_t target);

/* ---- bonus.c */
void n2o_bonus_step(n2o_game *g);                                       /* the part of 8003F498 after the objects */
void n2o_fall_step(n2o_game *g);                                        /* 8004C528 */

/* ---- attract.c */
/* 80027B50, 80027938, 8002726C: what the computer presses for ship `who`, as n2o_action bits. */
uint16_t n2o_pilot(n2o_game *g, int who);

/* ---- popup.c */
void n2o_popup_number(n2o_game *g, n2o_popup popup, int32_t number, int who);   /* 8003C4D0 */
void n2o_popup_life(n2o_game *g, int who);                              /* 8003C7A0 */
void n2o_popup_level(n2o_game *g);                                      /* 8003C544 */
void n2o_popup_boss(n2o_game *g);                                       /* in 80033690, case 3A */
void n2o_popup_crash(n2o_game *g, int who);                             /* in 8003C8B8 */
void n2o_help_ask(n2o_game *g, int code, int slot);
/* The help of an object `ring` rings ahead (1 = the first seen), if it was not explained yet. */
void n2o_help_seen(n2o_game *g, const n2o_object *o, int type, int ring);
void n2o_help_step(n2o_game *g);                                        /* the timing in 8002CA04 */

/* ---- step.c */
void n2o_objects_step(n2o_game *g, const n2o_input in[2]);              /* 80033690 */
void n2o_level_step(n2o_game *g, const n2o_input in[2]);                /* 8003F758 and 8003F498 */
void n2o_play_begin(n2o_game *g);                                       /* 80060208 */
void n2o_speeds_step(n2o_game *g);                                      /* the speeds' part of n2o_level_step */
/* spare[5][0]: which events of this step the second ship's own step made, first << 16 | end. A network client makes
 * them itself. Nothing in the game reads it. */
static inline int32_t *n2o_ship2_events(n2o_game *g) { return &g->spare[5][0]; }

#endif
