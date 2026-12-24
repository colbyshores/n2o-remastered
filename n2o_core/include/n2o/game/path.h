/* Module 1, base. The one curve everything flies along (SPEC.md 5.6): smooth, and exactly on every ring of the
 * original. World axes: +x right, +y up, +z forward at ring 0. Floats, for whoever shows something. */
#ifndef N2O_GAME_PATH_H
#define N2O_GAME_PATH_H

#include "n2o/game/lane.h"

/* The path `fraction` of the way from ring `segment` (0 to 2 * segments - 1; beyond one lap it runs on through the
 * lap matrix) to the next. The tube as loaded: does not see the swinging rings of tube mode 5. */
n2o_frame n2o_level_frame(const n2o_level *l, int segment, float fraction);

/* The path of the game now, swinging rings included. z may be up to one lap outside 0 .. tube_length: beyond the end
 * it runs on through the lap matrix, and below 0 it comes from the lap before, so a view near the seam can place
 * everything near its own z (n2o_near) without a break. */
n2o_frame n2o_path_at(const n2o_game *g, float z);

/* A thing on the wall at (z, lane), `height` units towards the tube's axis: up points away from the wall, fwd along the
 * path. A ship hovers at 100, most insects at 90 (docs/port/FLOW.md section 10). */
n2o_frame n2o_place_at(const n2o_game *g, float z, float lane, float height);

/* z moved by whole laps to the copy nearest to `to`. */
static inline float n2o_near(const n2o_game *g, float z, float to)
{
    const float lap = (float)g->tube_length, d = z - to;
    return d >= lap * 0.5f ? z - lap : d < lap * -0.5f ? z + lap : z;
}
/* Between two steps, the short way over the seam. The result may lie up to half a lap outside; every call here takes it. */
static inline float n2o_z_lerp(const n2o_game *g, int32_t before, int32_t now, float t)
{
    return n2o_lerp(n2o_near(g, (float)before, (float)now), (float)now, t);
}
static inline float n2o_lane_lerp(int before, int now, float t)
{
    return (float)(now & 4095) + (float)n2o_lane_gap(now, before) * (1.0f - n2o_clamp(t, 0.0f, 1.0f));
}

/* The turn about y of ring k now (tube mode 5 replaces it in rings 115 to 146). */
int n2o_turn_y(const n2o_game *g, int ring);

/* level.c only. The first fills frame[] and lap from segment[]; the second bends rings 115 to 146 by g->swing. */
void n2o_path_trace(n2o_level *l);
void n2o_path_swing(n2o_game *g);

#endif
