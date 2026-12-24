/* The static mesh of one tube, and the rounded surface it is cut from (SPEC.md 5.6). The level itself, its bends and its
 * path are the game's (n2o/game/level.h, path.h). */
#ifndef N2O_TUBE_H
#define N2O_TUBE_H

#include "n2o/game/level.h"
#include "n2o/render.h"

#define N2O_TUBE_SIDES 16
#define N2O_TUBE_CHUNK 32                    /* segments that share an origin; the ranges are cut to the ring */
#define N2O_TUBE_STEP 512.0f                 /* distance between rings */
#define N2O_TUBE_MAX_RANGES 512
#define N2O_TUBE_MAX_MESHES 4                /* 4x4 needs two for 256 segments */
#define N2O_TUBE_TILES 256
#define N2O_TUBE_VIEW 25                     /* rings the original draws; black from ring 21 */
#define N2O_TUBE_MAX_DETAIL 4                /* a panel becomes detail x detail */

/* A cross-section with its smooth parts rounded. Edge i runs from point i to i + 1; along it x and y (DOWN, as in the
 * level) are cubics of u = 0 .. 1 that pass exactly through both points. Edges that meet at more than
 * N2O_OUTLINE_CORNER stay a corner. */
#define N2O_OUTLINE_CORNER 0.7071f           /* cosine of 45 degrees; the round tunnels turn 22.5 at each point */
typedef struct { float x[4], y[4]; } n2o_edge;
typedef struct { n2o_edge edge[16]; } n2o_outline;

void n2o_outline_make(n2o_outline* out, const float shape[16][2]);
static inline void n2o_outline_at(const n2o_outline* o, int edge, float u, float out[2])
{
    const n2o_edge* e = &o->edge[edge & 15];
    out[0] = e->x[0] + u * (e->x[1] + u * (e->x[2] + u * e->x[3]));
    out[1] = e->y[0] + u * (e->y[1] + u * (e->y[2] + u * e->y[3]));
}
static inline float n2o_ring_scale(const n2o_segment* s) { return s->scale ? (float)s->scale / 128.0f : 1.0f; }

typedef struct {
    uint32_t row[N2O_TUBE_CHUNK + 1];        /* first index of each segment's panels, and the end */
    uint16_t chunk;
    uint8_t mesh;
    bool bright;                             /* N2O_PANEL_BRIGHT: drawn without N2O_DRAW_FADE_TUBE */
    uint32_t count;                          /* all of it */
    n2o_texture texture[4];                  /* by tile_phase; all the same unless the tile is animated */
} n2o_tube_range;

typedef struct {
    const n2o_level* level;                  /* must stay as it was while the tube is in use */
    int detail;
    n2o_outline outline[16];                 /* of the shapes as loaded */
    n2o_mesh mesh[N2O_TUBE_MAX_MESHES];
    n2o_vec3 origin[N2O_SEGMENTS_MAX / N2O_TUBE_CHUNK];     /* vertices are relative to their chunk's */
    n2o_tube_range range[N2O_TUBE_MAX_RANGES];
    int range_count;
} n2o_tube;

/* walls[]: tile number -> texture and rectangle; handles[] are indexed by n2o_image_ref.texture. detail 1, 2 or 4; 1 is
 * the original's mesh. Segments with skip[k] != 0 are left out: they move and are drawn elsewhere (walls.c). */
bool n2o_tube_build_detail(n2o_tube* tube, const n2o_level* level, const n2o_image_ref walls[N2O_TUBE_TILES],
                           const n2o_texture* handles, int detail, const uint8_t* skip);
bool n2o_tube_build(n2o_tube* tube, const n2o_level* level, const n2o_image_ref walls[N2O_TUBE_TILES],
                    const n2o_texture* handles);
void n2o_tube_free(n2o_tube* tube);

/* Appends the draws for `ahead` segments, seen from `fraction` past ring `segment`; wraps into the next lap.
 * tile_phase 0-3: how far the animated tiles have turned (n2o_game.tile_phase). */
uint32_t n2o_tube_draws(const n2o_tube* tube, int segment, float fraction, int ahead, int tile_phase, n2o_draw* out, uint32_t max);
/* The same with everything moved by -origin (the view's), and an extra turn for the segments from `bent_from` on (the
 * swinging tube; NULL: none). */
typedef struct { n2o_vec3 origin; int bent_from; const n2o_mat34* bent; } n2o_tube_place;
uint32_t n2o_tube_draws_at(const n2o_tube* tube, const n2o_tube_place* place, int segment, float fraction, int ahead,
                           int tile_phase, n2o_draw* out, uint32_t max);

/* The four textures of an animated tile, by tile_phase. */
void n2o_tile_textures(n2o_texture out[4], const n2o_image_ref* walls, int tile, const n2o_texture* handles);

#endif
