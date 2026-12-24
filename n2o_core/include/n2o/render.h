/* The renderer seam. Each target links exactly one implementation (n2o_linux Vulkan, n2o_3ds
 * Citro3D). The core hands over meshes, matrices and materials; it never projects or lights a
 * vertex. All calls are made on the main thread.
 *
 * Shading, evaluated in the vertex shader on both targets:
 *   pos   = pos + weight[0] * handles[handle[0]] + weight[1] * handles[handle[1]]     (moving meshes; before the matrix)
 *   base  = vertex_color * draw.color          (vertex_color 128/255 means 1.0 when textured)
 *   lit   = base * (ambient + sum(light_color[i] * max(0, dot(light_dir[i], world_normal))))
 *                                              (only with N2O_DRAW_LIT)
 *   f     = clamp(fade_a + fade_b / max(eye_z, z_near), 0, 1)   (only with N2O_DRAW_FADE)
 *   d     = 127 * normal.x + 127 * 128 * normal.y + normal.z + draw.path   (N2O_DRAW_FADE_TUBE; normal
 *           as the -1..1 attribute) = rings from the camera along the tube to this vertex
 *   f     = clamp(max(tube_fade[0] + tube_fade[1] * d, tube_fade[2] + tube_fade[3] * d), 0, 1)
 *   color = clamp(mix(lit, far_color, f), 0, 1)
 * then per fragment: texel * color * 2 when textured, color alone when not.
 * Alpha follows the same rule as colour, then saturates, and weights every blended mode: a solid
 * vertex carries alpha 128 when textured and 255 when not. */
#ifndef N2O_RENDER_H
#define N2O_RENDER_H

#include "n2o/math.h"
#include "n2o/pack.h"

typedef uint16_t n2o_mesh;      /* 0 = none */
typedef uint16_t n2o_texture;   /* 0 = none (untextured) */

typedef enum {
    N2O_BLEND_OPAQUE,           /* depth write */
    N2O_BLEND_CUTOUT,           /* discard alpha < 0.5, depth write */
    N2O_BLEND_MIX,              /* PS1 mode 0: 0.5 B + 0.5 F  (alpha blend with alpha * 0.5) */
    N2O_BLEND_ADD,              /* PS1 mode 1: B + F */
    N2O_BLEND_SUB,              /* PS1 mode 2: B - F */
    N2O_BLEND_ADD_QUARTER,      /* PS1 mode 3: B + 0.25 F */
    N2O_BLEND_ALPHA,            /* ordinary alpha blend, for port-made UI */
    N2O_BLEND_COUNT
} n2o_blend;                    /* MIX and later: depth test, no depth write, drawn in list order */

typedef enum {
    N2O_DRAW_LIT = 1,
    N2O_DRAW_FADE = 2,
    N2O_DRAW_FADE_TUBE = 8,     /* instead of FADE and LIT: the vertex normal carries the ring number */
    N2O_DRAW_TWO_SIDED = 4,     /* otherwise back faces are culled; front = clockwise on screen */
} n2o_draw_flags;

typedef struct {
    n2o_mesh mesh;
    n2o_texture texture;
    uint32_t first_index, index_count;
    uint8_t blend, flags;
    float color[4];
    float path;                 /* FADE_TUBE only */
    n2o_mat34 model;            /* rotation and uniform scale only when LIT */
    const n2o_vec3 *handles;    /* rd_mesh_create_moving only: how far each handle has moved, in model space; NULL: none has */
    uint8_t handle_count;       /* at most N2O_MAX_HANDLES; the array must stay as `draws` must */
} n2o_draw;

typedef struct {
    n2o_mat34 view;             /* world -> eye; eye looks along +z */
    float tan_half_fov_y;       /* top/bottom at eye z = 1; horizontal follows the aspect ratio */
    float z_near, z_far;
    float light_dir[3][3], light_color[3][3], ambient[3];   /* dir points towards the light */
    float far_color[3], fade_a, fade_b, tube_fade[4];
    float convergence;          /* eye z of zero parallax on the 3DS */
    int viewport[4];            /* x, y, w, h in rd_size() pixels, y down; w = 0: whole screen */
} n2o_view;

bool rd_init(void);             /* logs the reason on failure */
void rd_shutdown(void);
void rd_size(int* width, int* height);   /* 3DS top screen: 400x240 */
/* The player's depth setting, a factor on the 3D slider: 1 = as designed, 0 = flat. No effect on Linux. */
void rd_stereo_depth(float factor);

n2o_mesh rd_mesh_create(const n2o_vertex* vertices, uint32_t vertex_count,
                        const uint16_t* indices, uint32_t index_count);
/* The same with parts that follow handles (pack.h): each draw brings its own n2o_draw.handles. */
n2o_mesh rd_mesh_create_moving(const n2o_hd_vertex* vertices, uint32_t vertex_count,
                               const uint16_t* indices, uint32_t index_count);
void rd_mesh_destroy(n2o_mesh mesh);
n2o_texture rd_texture_create(const void* blob, uint32_t size, bool repeat);
/* For old/NNN: every texel a hard square, only the largest level is used. */
n2o_texture rd_texture_create_plain(const void* blob, uint32_t size, bool repeat);
void rd_texture_destroy(n2o_texture texture);
/* Create and destroy only between frames. */

void rd_frame_begin(const float clear_color[3]);
/* Geometry rebuilt each frame; the handle dies at rd_frame_end. 0 when the budget is spent. */
n2o_mesh rd_mesh_dynamic(const n2o_vertex* vertices, uint32_t vertex_count,
                         const uint16_t* indices, uint32_t index_count);
/* A 3D list draws its opaque and cut-out entries first, then the blended ones in list order; a 2D
 * list keeps list order throughout. Both copy nothing: `draws` must stay valid until rd_frame_end (the 3DS draws it per eye). */
void rd_draw_3d(const n2o_view* view, const n2o_draw* draws, uint32_t count);
/* Screen space: pos.xy in a virtual 320x240 screen, y down, centred on wider screens; pos.z
 * ignored, no depth test, no light or fade, flat in stereo. */
void rd_draw_2d(const n2o_draw* draws, uint32_t count);
void rd_frame_end(void);

/* Write the last finished frame (left eye) as a binary PPM. Tests only; may be slow. */
bool rd_capture(const char* path);

#define N2O_MAX_DYNAMIC_VERTICES 8192u
#define N2O_MAX_DYNAMIC_INDICES 24576u

#endif
