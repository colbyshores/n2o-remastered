/* The probe's Citro3D side: n2o_3ds/src/render_c3d.c cut down to walls, with a program for each arm. */
#ifndef TESS_DRAW_H
#define TESS_DRAW_H

#include "scene.h"

#include <3ds.h>

#define DR_W 400
#define DR_H 240
#define DR_FAR_PIXELS 10.0f                 /* render_c3d.c, STEREO_FAR_PIXELS */

bool dr_init(void);
void dr_exit(void);
/* The only way out once the GPU no longer answers: close every file first, then this. citro3d and the exit of a normal
 * program wait for the GPU for ever, and so would the loader that comes after. */
void dr_abandon(void) __attribute__((noreturn));

/* Waits until the last frame is drawn and starts the next. False: the GPU did not finish within three seconds. */
bool dr_begin(void);
/* Records the arm's walls: one eye, or both with the 3D slider at `slider` (0..1). F's walls are copied first. */
void dr_walls(const tess_scene* s, tess_arm arm, const tess_camera* c, const tess_list* list, bool stereo, float slider, u32 clear);
#ifdef TESS_LADDER
/* What is done when a program without a geometry shader follows one with it (draw.c, draw_with). */
enum {
    DR_LEAVE_SETTLE = 1,                    /* first a command list of its own that only turns the geometry stage off */
    DR_LEAVE_PRIMITIVE = 2,                 /* two empty writes to PRIMITIVE_CONFIG after each geometry draw, as citro3d's
                                             * DrawElements does and its DrawArrays does not */
    DR_LEAVE_CODE = 4                       /* first a list that sends the plain program's code through the geometry unit's port */
};
void dr_ladder_leave(int how);
/* ladder.c: arm D's corners through other programs, at most `corner_limit` corners a draw (0: all). */
DVLB_s* dr_ladder_arms(void);
bool dr_ladder_load(int at, DVLB_s* dvlb, int vertex, int geometry, int registers, const char* name);
void dr_ladder_walls(int at, int corner_limit, const tess_scene* s, const tess_camera* c, const tess_list* list);
#endif
void dr_end(void);
float dr_command_peak(void);                /* 0..1 of the command buffer */

/* The left eye's last frame as 400x240 RGB rows, top first. Between frames. */
bool dr_capture(int eye, u8* rgb);
#endif
