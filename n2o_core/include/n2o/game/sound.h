/* Module 7, sound: turns events into the audio engine's calls (n2o/audio.h).
 *
 * For app.c (the order of calls is at the top of menu.h): n2o_sound_step once after every n2o_step, with g->events and
 * g->event_count, on pages and in pauses as well: it also runs the music, which goes on from track to track and knows
 * nothing of stages. n2o_sound_reset after a level was loaded. n2o_sound_options once at the start; the
 * option pages call it themselves. Audio must be open (au_init); if that failed everything here stays silent and safe.
 * Rumble: platform.h has no call for it, so hand n2o_sound_rumble(who) to the target after each step. */
#ifndef N2O_GAME_SOUND_H
#define N2O_GAME_SOUND_H

#include "n2o/game/events.h"

typedef struct n2o_menu n2o_menu;

/* 8004D384: once after every step, with that step's events, and also while menus run (count 0). Moves the sounds that
 * follow an object, starts music, sends rumble to the platform. */
void n2o_sound_step(const n2o_game *g, const n2o_event *events, int count);
void n2o_sound_reset(void);                                 /* new level or back to the title: silence what follows */
void n2o_sound_menu(int sound);                             /* 8004C4E0 */
void n2o_sound_options(const n2o_menu *m);                  /* volumes, mono, rumble on or off, which music */
void n2o_sound_listen(int who);                             /* the ship whose engine is heard: 0, or 1 as a network game's second player */
int n2o_sound_rumble(int who);                              /* now: 0 nothing, 1 light, 2 strong */

#endif
