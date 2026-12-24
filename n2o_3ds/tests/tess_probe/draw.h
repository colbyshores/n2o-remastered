/* The probe's Citro3D side: n2o_3ds/src/render_c3d.c cut down to walls, with a program for each arm. */
#ifndef TESS_DRAW_H
#define TESS_DRAW_H

#include "scene.h"

#include <3ds.h>

#define DR_W 400
#define DR_H 240
#define DR_FAR_PIXELS 10.0f                 /* render_c3d.c, STEREO_FAR_PIXELS */

bool dr_init(void);
/* After a GPU that no longer answers, citro3d would wait for it for ever: then nothing of it may be called again. */
void dr_exit(bool gpu_alive);

/* Waits until the last frame is drawn and starts the next. False: the GPU did not finish within three seconds. */
bool dr_begin(void);
/* Records the arm's walls: one eye, or both with the 3D slider at `slider` (0..1). F's walls are copied first. */
void dr_walls(const tess_scene* s, tess_arm arm, const tess_camera* c, const tess_list* list, bool stereo, float slider, u32 clear);
void dr_end(void);
float dr_command_peak(void);                /* 0..1 of the command buffer */

/* The left eye's last frame as 400x240 RGB rows, top first. Between frames. */
bool dr_capture(int eye, u8* rgb);
#endif
