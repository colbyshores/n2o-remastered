/* Module 2, camera. */
#ifndef N2O_GAME_CAMERA_H
#define N2O_GAME_CAMERA_H

#include "n2o/game/state.h"

/* 8003F87C for view 0 or 1, after the ships and objects. Writes g->camera[view], ships_in_view, focus, shake and the
 * ships' screen_x and screen_y, which it projects from the state (H 320, centre 130 or 120), never from the renderer. */
void n2o_camera_step(n2o_game *g, int view);
/* For the renderer, in the frame `f` of the path at camera z: the eye stands at f.pos + eye[0] * f.right + eye[1] * f.up +
 * eye[2] * f.fwd. Its right side is cos(turn) * f.right + sin(turn) * f.up, and it then looks down by `pitch`. The lens is
 * g->focus; the picture's centre is (184, centre_y) of 368 x 240, in split screen (128, 120) of 256 x 240 for each half. */
/* 8003BC10 and the view part of 80060484: mode, centre, distances for the number of players; marks a cut. */
void n2o_camera_reset(n2o_game *g);
/* The view the original drew ring `n` ahead of: 0 = the ring just ahead of the camera, 24 the last. Any z on the tube;
 * negative or above 24 when not in the window. */
static inline int n2o_ring_ahead(const n2o_game *g, int view, int32_t z)
{
    const int32_t d = n2o_gap(g, g->camera[view].next_z, z);
    return d >= 0 ? d / 512 : -1 - (-1 - d) / 512;
}

#endif
