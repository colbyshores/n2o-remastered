/* What the player may choose about the picture (SPEC.md 5.8), and which version of a detailed model is drawn when (5.7).
 * Nothing here is known to the rules of the game. */
#ifndef N2O_LOOK_H
#define N2O_LOOK_H

#include <stdbool.h>
#include <stdint.h>

/* 0: the new look, 1: the original's. */
typedef struct { uint8_t textures, models, walls, motion; } n2o_look;

typedef struct {
    uint16_t triangles[3];      /* near, middle, far: the version with about that many; 0: the original mesh */
    uint16_t pixels[2];         /* how large it must be on the screen for near, and for middle */
    uint8_t most_near;          /* no more than these are near at once; the others get middle */
} n2o_lod_chain;
typedef struct { n2o_lod_chain normal, boss; } n2o_lods;

n2o_lods n2o_lod_default(bool small_screen);    /* the 3DS's, else Linux's */
/* "600/300/0:48/20x8,1200/600/300:0/0x4": near/middle/far, then the sizes and the most at once, for insects and after the
 * comma for bosses. "600" is 600 at every distance. What is left out keeps its value. False: not understood, *lods as it was. */
bool n2o_lod_parse(const char* text, n2o_lods* lods);
void n2o_lod_set(const n2o_lods* lods);         /* at any time between frames */

#endif
