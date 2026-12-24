/* Module 1, base. Where a lane is on the wall. Whole numbers exactly as the original, for rules and the camera; floats
 * for whoever shows something. */
#ifndef N2O_GAME_LANE_H
#define N2O_GAME_LANE_H

#include "n2o/game/level.h"

/* The original's result. angle and facing are the turns about the tube's axis that bring "straight down" to this place
 * and to the wall's outward normal: 0 at the bottom, NEGATIVE to the right. So angle is minus n2o_ring.angle. */
typedef struct { int16_t angle, radius, facing; } n2o_lane;

n2o_lane n2o_lane_lookup(const n2o_ring *ring, int lane);                                    /* 8003F1BC, 8005A090 */
/* Between two cross-sections; to_next (0-512) is the share of `here`. */
n2o_lane n2o_lane_blend(const n2o_ring *here, const n2o_ring *next, int lane, int to_next);  /* 8003F3A0, 8005A274 */
/* At a place of the tube now, ring scale included, as 8003F87C and 8005AF88 combine them. */
n2o_lane n2o_lane_at(const n2o_game *g, int32_t z, int lane);
int n2o_lane_to_angle(const n2o_ring *ring, int lane);      /* 80032FDC: minus the true angle, for 16-bit use */
int n2o_lane_radius(const n2o_ring *ring, int lane);        /* 8005A36C */
/* Smallest i with lane <= lane[i]: the edge from point i - 1 to i holds the lane. 0-15. */
int n2o_lane_edge(const n2o_ring *ring, int lane);

/* The same place in floats, continuous along and around the tube. Seen flying forward, `angle` is 0 straight down and
 * grows to the RIGHT (+x), radians; the wall point is path + radius * (sin(angle) * right - cos(angle) * up).
 * `facing` in the same sense: the direction away from the wall is -sin(facing) * right + cos(facing) * up. */
typedef struct { float angle, radius, facing; } n2o_wall;
n2o_wall n2o_wall_at(const n2o_game *g, float z, float lane);

/* 80032AA8 and 80032D54, used by the loader and the moving tubes. */
int32_t n2o_ring_base(const n2o_tables *t, n2o_ring *out, const int16_t shape[16][2]);       /* returns the perimeter */
void n2o_ring_other(const n2o_tables *t, n2o_ring *out, const int16_t shape[16][2], const n2o_ring *base);
int32_t n2o_shape_length(const n2o_tables *t, const int16_t shape[16][2]);   /* 800329F4: half, and it skips the edge to point 9 */

#endif
