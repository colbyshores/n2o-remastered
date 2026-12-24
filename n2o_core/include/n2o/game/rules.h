/* Module 5, rules: the only module that calls all the others. */
#ifndef N2O_GAME_RULES_H
#define N2O_GAME_RULES_H

#include "n2o/game/ship.h"
#include "n2o/game/state.h"

/* The whole of play, one 1/60 s: clears the events, then attract pilot, n2o_level_animate, ship 1, ship 2, objects by
 * slot, wave clock and drills, speed, cameras, contact and recycling. Does nothing while pause_flags freeze the game. */
void n2o_step(n2o_game *g, const n2o_input in[2]);

/* 8003CF7C: something was shot or rammed. Boss hits, score, chain, awards, drops, speed target. The slot is freed or
 * becomes what the insect turns into. `special`: a special weapon, which uses the chain but does not lengthen it. */
void n2o_kill(n2o_game *g, n2o_object *o, int who, bool special);
/* The same for the firewall (8002E69C passes who | 2): a boss loses one hit and the chain does not count. */
void n2o_kill_wall(n2o_game *g, n2o_object *o, int who);
void n2o_life_lost(n2o_game *g, int who);                   /* the bookkeeping of 8003C8B8: chains, awards, lives, game over */
void n2o_population_add(n2o_game *g, int count);            /* something was born: population and enemies_left */
void n2o_score_add(n2o_game *g, int who, int32_t points);   /* 80027C84: extra lives, wrap; nothing while autopilot */
void n2o_coins_add(n2o_game *g, int who, int32_t coins);    /* 80027DF4: 0-999, may be negative */
void n2o_life_add(n2o_game *g, int who);                    /* 80027C04 */
void n2o_star_add(n2o_game *g, int who, int stars);         /* 0-13, may be negative */

/* A new game: scores, lives and stock (8003BD24, 800666C8), then the level. Options and ships are in place already.
 * False: the level could not be loaded. */
bool n2o_play_start(n2o_game *g, int stage, n2o_players players);
/* The next level or a bonus stage with everything kept (80060484). bonus 1 or 2: who flies it. */
bool n2o_play_next(n2o_game *g, int stage, int bonus);
typedef enum { N2O_GOING, N2O_LEVEL_DONE, N2O_BONUS_DONE, N2O_GAME_OVER } n2o_result;
n2o_result n2o_play_result(const n2o_game *g);              /* done only after the fade */

/* For the menus. */
void n2o_pause_set(n2o_game *g, n2o_pause flags, bool on);
void n2o_help_done(n2o_game *g);
void n2o_attract_set(n2o_game *g, bool on);

#endif
