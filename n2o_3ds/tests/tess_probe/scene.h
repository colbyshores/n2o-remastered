/* What the probe draws, without any 3DS call, so that host_check.c runs the same code on a PC: three tunnels of the
 * game's own data, their meshes for every arm, the camera, the shader's uniforms and the walls the CPU rebuilds. */
#ifndef TESS_SCENE_H
#define TESS_SCENE_H

#include "n2o/game/path.h"
#include "n2o/tube.h"

/* The arms of the test. Every one draws the same rings from the same places. */
typedef enum {
    ARM_NONE,               /* clears and shows, draws nothing: the cost all arms share */
    ARM_A,                  /* original panels, 1x1 */
    ARM_B,                  /* load-time 2x2, as the game does now */
    ARM_C,                  /* load-time 4x4 */
    ARM_D,                  /* geometry shader, 2x2 from the 1x1 control mesh */
    ARM_E,                  /* geometry shader, 4x4 from the same mesh */
    ARM_F,                  /* moving: the CPU rebuilds the walls each frame, 2x2 (walls.c) */
    ARM_G,                  /* moving: a static 2x2 mesh, moved in the vertex shader */
    ARM_H,                  /* moving: the control mesh, moved in the vertex shader and cut by the geometry shader */
    ARM_COUNT,
    ARM_F_FINE = ARM_COUNT  /* not timed: F with the wave and the fade worked out at every vertex, which is what G does */
} tess_arm;

typedef enum { SCENE_ROUND, SCENE_SQUARE, SCENE_MOVING, SCENE_COUNT } tess_scene_id;

/* One corner of a panel for the geometry shader; four in a row make a panel: (near, left) (near, right) (far, left)
 * (far, right). `bulge`: how far the middle of one side of the panel lies off the straight line between its corners;
 * corner 0 has it for the near side, 1 for the right, 2 for the left, 3 for the far one. Both panels at a side get the
 * same numbers and do the same sums with them, so they meet to the bit. */
#define TESS_BULGE 128.0f                   /* steps in one unit */
typedef struct {
    float pos[3], uv[2];
    uint8_t color[4];
    int8_t ring[4];                         /* as n2o_vertex.normal; w: from this ring to a quarter past the near one, * 127 */
    int16_t bulge[4];                       /* w: from this ring to half way past the near one, * 127 */
} tess_corner;
_Static_assert(sizeof(tess_corner) == 36, "corner layout");

typedef struct {
    void* vertices;
    uint16_t* indices;                      /* NULL: corners for the geometry shader, drawn in order */
    uint32_t vertex_count, index_count, bytes;
} tess_mesh;

typedef struct {
    const char* name;
    int level, first_ring;
    n2o_data data;                          /* its tube only; the tables too, which the path code wants */
    n2o_game game;                          /* what n2o_path_at reads */
    const n2o_image_ref* walls;
    n2o_texture handle[512];                /* by texture number of the pack; 0: not used by this level */
    n2o_tube tube[3];                       /* detail 1, 2 and 4 */
    tess_mesh corners;
    float worst_bulge;
} tess_scene;

typedef struct { n2o_view view; n2o_vec3 origin, eye, right, up, fwd; int segment; float fraction, phase, h; } tess_camera;

/* All the arms' shaders are ONE binary, arms.shbin, in this order (the Makefile's ARMS). That is not for tidiness: once a
 * geometry shader has run, a console's GPU stops at the first draw of a plain program from another binary (ladder.c). */
enum { STAGE_GAME, STAGE_WAVE, STAGE_PATCH2, STAGE_PATCH4, STAGE_WAVE2, STAGE_PATCH2_CUT, STAGE_WAVE2_CUT, STAGE_PATCH4_CUT };

#define TESS_MAX_DRAWS 160
typedef struct { n2o_draw draw[TESS_MAX_DRAWS]; uint32_t count, vertices, indices; } tess_list;
/* tess_list.vertices: vertices the GPU has to shade at least once; indices: what is submitted. */

/* Everything the vertex shaders read, for one draw and one eye; the names are n2o.v.pica's. */
typedef struct {
    float mv[3][4], proj[4][4], origin[4], tint[4], tubefade[4], ring[4];
    float bulge[4], wavemul[4], waveadd[4], waveamp[4];
    bool in_tube;
} tess_uniforms;

/* The caller's: memory the GPU can read, and a texture's handle (0 on failure). */
void* tess_alloc(size_t bytes);
void tess_free(void* memory);
n2o_texture tess_texture(const n2o_pack* pack, int number);

bool tess_scene_load(tess_scene* s, tess_scene_id id, const n2o_pack* pack);
const tess_mesh* tess_mesh_of(n2o_mesh mesh);
/* Bytes of GPU memory an arm's mesh takes for the whole tunnel; for F, what a frame writes. */
uint32_t tess_arm_bytes(const tess_scene* s, tess_arm arm);

/* Frame `n` of the flight: the same for every arm. */
void tess_camera_at(const tess_scene* s, int n, tess_camera* out);
void tess_draws(const tess_scene* s, tess_arm arm, const tess_camera* c, tess_list* out);
void tess_uniforms_of(const tess_scene* s, const tess_camera* c, const n2o_draw* d, float disparity, tess_uniforms* out);

/* F. The game builds the walls into its own arrays first and copies them to the GPU's memory once the last frame is
 * drawn (view_shape.c, rd_mesh_dynamic); so does this. rebuild fills the list, copy moves the data to `vertices` and
 * `indices`, which have room for TESS_REBUILD_*. */
#define TESS_RINGS N2O_TUBE_VIEW
#define TESS_REBUILD_VERTICES (TESS_RINGS * 16 * 9)
#define TESS_REBUILD_INDICES (TESS_RINGS * 16 * 24)
void tess_rebuild(const tess_scene* s, const tess_camera* c, bool fine, tess_list* out);
void tess_rebuild_copy(n2o_vertex* vertices, uint16_t* indices);
#define TESS_REBUILT 0xFFFFu                /* the mesh of F's draws */

#endif
