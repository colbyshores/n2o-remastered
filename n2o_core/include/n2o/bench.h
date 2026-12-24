/* The experiment that finds how detailed insects may be on a console (SPEC.md 5.7): the same busy pictures again and
 * again with different chains of versions, in shuffled order. The core chooses and draws the pictures and does the sums;
 * the target measures. In every frame:
 *
 *     draw in stereo or not as n2o_bench_stereo() says, call n2o_bench_frame(), then n2o_bench_add() what it took. */
#ifndef N2O_BENCH_H
#define N2O_BENCH_H

#include "n2o/game/state.h"

typedef struct { uint32_t cpu_us, gpu_us, frame_us, linear_kb, dropped; } n2o_bench_sample;

/* `now` is the caller's to lend. frames: pictures measured of each scene, 0: 24. */
bool n2o_bench_start(n2o_game* now, int frames);
bool n2o_bench_stereo(void);
bool n2o_bench_frame(void);                     /* false: finished, nothing was drawn */
void n2o_bench_add(const n2o_bench_sample* sample);
/* One call of `line` for each line of the result. False: not every arm was measured at least once. */
bool n2o_bench_report(void (*line)(const char* text));

#endif
