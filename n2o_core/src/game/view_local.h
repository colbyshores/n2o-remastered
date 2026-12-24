/* Module 6, private to view*.c, place.c, walls.c, effects.c, hud.c and app.c. */
#ifndef N2O_GAME_VIEW_LOCAL_H
#define N2O_GAME_VIEW_LOCAL_H

#include "n2o/game/events.h"
#include "n2o/game/path.h"
#include "n2o/game/view.h"
#include "n2o/look.h"

/* ---------------------------------------------------------------- art: view_art.c */

#define ART_MODELS 147
#define ART_SHIPS ART_MODELS                /* and after the disc's: the ships as the players painted them, view_paint.c */
#define ART_ALL (ART_SHIPS + 2 * N2O_SHIPS)
#define ART_IMAGES 384
#define ART_TEXTURES 512
#define ART_GROUPS N2O_MAX_HANDLES          /* parts of a model that move by themselves, view_anim.c */
#define ART_OWN_IMAGE 0xFFFEu               /* of a range of hd/NNN: the insect's own picture, `images` entry number hdtex/NNN */

typedef struct art_line { n2o_vec3 a, b; uint32_t ca, cb; uint8_t group_a, group_b, blend; bool fades; } art_line;

typedef struct art_lod { n2o_mesh mesh; uint32_t index_count; uint16_t range_count; const n2o_model_range *ranges; } art_lod;
typedef struct art_hd { art_lod lod[N2O_MAX_LODS]; int lods; int own_image; } art_hd;      /* own_image -1: none */

typedef struct art_model {
    n2o_mesh mesh;                          /* made by rd_mesh_create_moving if group is there: handle = group - 1 */
    art_hd *hd;                             /* detailed versions (view_lod.c); NULL: none, or not wanted */
    uint16_t vertex_count, range_count;
    uint32_t index_count;
    const n2o_model_range *ranges;          /* in the pack */
    const n2o_vertex *vertices;
    const uint16_t *indices;
    uint32_t sprites;                       /* bit r: range r is pictures that face the camera */
    float radius;
    struct art_line *lines;                 /* its one-pixel lines, which the mesh holds as ribbons too thin to be seen far away */
    int line_count;
    const uint8_t *group;                   /* per vertex: 0 = fixed, else 1 + number of the moving part; NULL: none move */
    uint8_t groups;                         /* how many parts */
} art_model;

struct n2o_art {
    const n2o_pack *pack;
    art_model model[ART_ALL];
    const n2o_image_ref *image;
    int image_count;
    n2o_texture texture[ART_TEXTURES];
    uint8_t texture_use[ART_TEXTURES];      /* ART_FOR_*: who it is loaded for; freed with the last of them */
    n2o_look look;                          /* what is loaded */
    uint8_t missing;                        /* N2O_LOOK_NO_* */
    const uint8_t *letters, *letter_of;     /* 8008454C, 8007FB60: letters made of dots (hud.c); NULL in packs without them */
    const uint32_t *signs, *digits;         /* 80083CE0, 80090324: pieces of pictures 94 and 102 (menu_level.c) */
    const uint8_t *sign_names;              /* 800901FC; all three are there, or NULL */
    int buttons;                            /* image of the signs that n2o_signs.py drew; -1 in packs without them */
    int logo;                               /* image of the title's logo from art/logo.png; -1 in packs without it */
    const uint16_t *backdrops;              /* [16]: image of the backdrop in the palette of page n & 15; NULL: only its own */
    const uint32_t *ship_colors;            /* 80083F20 [64]; NULL in packs without them: ships keep the marks' colours */
    const n2o_image_ref *wall;              /* of the level, [256] */
    n2o_tube tube;                          /* tube.motion: which segments move, and who moves them */
    bool level_ready;
};
extern n2o_art n2o_the_art;
enum { ART_FOR_IMAGES = 1, ART_FOR_LEVEL = 2, ART_FOR_MODELS = 4, ART_FOR_PAGE = 8 };

/* One of the 15 other backdrops is in memory at a time: loaded between two frames, when a page opens. */
void n2o_art_page(int page);
art_part n2o_art_backdrop(int number);      /* what is there of it: else the picture in its own colours */

/* 0: by the size of the screen. 1, 2 or 4: how finely walls are cut (SPEC.md 5.6). For app.c and tests. */
extern int n2o_wall_detail;
/* Tests: all walls are made anew by the CPU each frame, light included, as the original does. The picture to compare with;
 * from the next n2o_art_level on. 1: a wobble is worked out at the original's points and shared between them. 2: at every
 * vertex, as the vertex shader does. */
extern int n2o_walls_by_cpu;

/* ---------------------------------------------------------------- moving parts of models: view_anim.c */

typedef n2o_vec3 anim_move;                         /* model axes, y up */
/* Which vertex belongs to which part; called once per model after loading. `out` has vertex_count bytes. False: nothing
 * of this model moves. */
bool n2o_anim_groups(int model, const n2o_vertex *vertices, uint32_t count, uint8_t *out);
/* Where the parts are now. `clock`: steps of the game, `timer`: the object's own. Returns how much the body bobs (units
 * down), and false in *moves when the model stands as it was made. */
void n2o_anim_beam(int model, const float length[3], anim_move out[3]);           /* models 3 and 0x14, an egg */
float n2o_anim_pose(int model, float clock, float timer, anim_move out[ART_GROUPS], bool *moves);

/* ---------------------------------------------------------------- the flames of the engines, 8004EB48: place.c */

#define ENGINE_PUFFS 24
typedef struct { n2o_vec3 at; float size; uint32_t color; } engine_puff;         /* relative to the ship: x, y down, z ahead; pixels at distance 256 */
int n2o_engine_puffs(int who, int ship, float beat, float step, float roll, engine_puff out[ENGINE_PUFFS]);

/* ---------------------------------------------------------------- the ships' paint: view_paint.c */

int n2o_ship_model(int who, int ship);              /* the number of his painted ship, for every call that takes a model */
const uint8_t *n2o_paint_of(int who);               /* [4]: three colours 0-63, as the paint shop counts them, and a pattern 0-15 */
void n2o_paint_choose(int who, const uint8_t colors[4]);    /* what n2o_paint_of says from now on */
void n2o_paint_ship(int who, int ship);              /* makes it if it is not there in this paint; between frames */
void n2o_paint_free(void);
uint32_t n2o_paint_color(int number);               /* 0xBBGGRR */
int n2o_paint_pattern(int number);                  /* its picture */

/* ---------------------------------------------------------------- near, middle, far: view_lod.c */

enum { LOD_NEAR, LOD_MIDDLE, LOD_FAR, LOD_NEAR_KEPT };
#define LOD_CODE(boss, level) ((uint8_t)(1 + (level) + ((boss) ? 3 : 0)))       /* 0: not decided */
typedef struct { uint8_t slot, serial; bool boss; float pixels; } lod_wish;
/* Once for each view: what the objects are drawn with, given from the nearest to the farthest. */
void n2o_lod_choose(int view, const lod_wish *wanted, int count, uint8_t *code);
uint8_t n2o_lod_alone(bool boss, float pixels);                                 /* for things that are no objects: no memory, no limit */
const art_lod *n2o_lod_mesh(const art_model *m, uint8_t code);                  /* NULL: the original mesh */
const n2o_lods *n2o_lod_now(void);
void n2o_lod_start(bool small_screen);                                          /* the target's own, unless n2o_lod_set came first */
void n2o_lod_forget(void);                                                      /* a new level */

/* ---------------------------------------------------------------- one view being built: view.c */

#define VIEW_VERTICES 6800                  /* of N2O_MAX_DYNAMIC_VERTICES; the rest is for the flat list */
#define SPLIT_VERTICES 5400                 /* the same for each half of a split screen: both show the same messages */
#define VIEW_INDICES 21000
#define VIEW_SHAPES 4096
#define VIEW_KEYS 48
#define VIEW_BEHIND 4                       /* rings drawn behind the camera's own, at most */
#define VIEW_FAR 14080.0f                   /* 0x3700: the original draws nothing beyond it */

typedef struct view_ctx {
    const n2o_game *before, *now;
    float t;
    int view;
    n2o_scene *out;
    uint32_t first;                         /* this view's first entry of out->world */
    float clock;                            /* steps, between the two states */
    float h;                                /* projection: pixels of 240 at distance 1 */
    float lower;                            /* pixels of 240: how far below the middle of the screen the horizon is */
    float cam_z;                            /* along the tube, near now's camera */
    int segment;                            /* the ring at or behind the camera, and how far past it */
    float fraction;
    int behind;                             /* rings to draw before that one: the eye stands behind the camera's place */
    n2o_vec3 origin;                        /* everything handed to the renderer is relative to this point */
    n2o_vec3 eye, right, up, fwd;           /* of the camera, relative to origin */
    float fade[4];                          /* of the tube, as n2o_view.tube_fade */
    n2o_outline moving_outline[16];         /* cross-sections now, when they move */
    bool shapes_move;
} view_ctx;

/* The two states, seen from the camera's lap. */
n2o_frame n2o_ctx_path(const view_ctx *c, float z);                             /* relative to c->origin */
/* On the rounded wall at (z, lane), `height` units towards the axis. up: away from the wall. */
n2o_frame n2o_ctx_place(const view_ctx *c, float z, float lane, float height);
/* The outline of shape s now. */
const n2o_outline *n2o_ctx_outline(const view_ctx *c, int s);
static inline float n2o_ctx_depth(const view_ctx *c, n2o_vec3 p) { return n2o_dot(n2o_sub(p, c->eye), c->fwd); }

static inline float n2o_wrap_lane(float lane) { return lane < 0.0f ? lane + 4096.0f : lane >= 4096.0f ? lane - 4096.0f : lane; }

/* A value of 16 bits between two steps, the short way; now's when it jumped. */
float n2o_mix16(int before, int now, float t, int most);

/* sin and cos from a table; angles in turns / 4096, any size. */
float n2o_fast_sin(float angle);
static inline float n2o_fast_cos(float angle) { return n2o_fast_sin(angle + 1024.0f); }

/* Local axes as the original's effects have them: x and z turned half round against the tube, y down. */
static inline n2o_vec3 n2o_local(const n2o_frame *f, float x, float y, float z)
{
    return n2o_v3(f->pos.x + f->right.x * x - f->up.x * y + f->fwd.x * z, f->pos.y + f->right.y * x - f->up.y * y + f->fwd.y * z,
                  f->pos.z + f->right.z * x - f->up.z * y + f->fwd.z * z);
}
/* The original's rotations of a frame, angles in 4096ths, as if multiplied from the right. */
n2o_frame n2o_turn_x(n2o_frame f, float angle);
n2o_frame n2o_turn_y_axis(n2o_frame f, float angle);
n2o_frame n2o_turn_z(n2o_frame f, float angle);

/* ---- shapes made each frame: view_shape.c. Colours are the original's words, 0xBBGGRR, 0x80 = unchanged picture. */
void n2o_draw_quad(view_ctx *c, const n2o_vec3 p[4], const art_part *part, const uint32_t color[4], n2o_blend blend);  /* Z order */
n2o_vertex *n2o_shape_grid(int n, n2o_texture texture, n2o_blend blend);     /* (n + 1)^2 vertices for the caller to fill */
n2o_vertex *n2o_shape_quads(int n, n2o_texture texture, n2o_blend blend);    /* n x 4 vertices, each four in Z order; n up to 255 */
void n2o_draw_quad_uv(view_ctx *c, const n2o_vec3 p[4], n2o_texture texture, const float u[4], const float v[4], uint32_t color, n2o_blend blend);
void n2o_draw_triangle(view_ctx *c, const n2o_vec3 p[3], const uint32_t color[3], n2o_blend blend);
void n2o_draw_line(view_ctx *c, n2o_vec3 a, n2o_vec3 b, uint32_t ca, uint32_t cb);      /* one pixel wide, added */
void n2o_draw_line_as(view_ctx *c, n2o_vec3 a, n2o_vec3 b, uint32_t ca, uint32_t cb, n2o_blend blend);
/* A picture facing the camera; half sizes in units. */
void n2o_draw_sprite(view_ctx *c, n2o_vec3 at, float half_w, float half_h, const art_part *part, uint32_t color, n2o_blend blend);
/* The original's sprites are `size / depth` pixels large, `most` at the most (0: no limit). */
void n2o_draw_spark(view_ctx *c, n2o_vec3 at, float size, float most, int image, uint32_t color);
uint32_t n2o_gray(float v);                 /* 0-255 -> 0xVVVVVV */
uint32_t n2o_rgb(float r, float g, float b);

void n2o_shapes_begin(const view_ctx *c);
void n2o_shapes_walls(void);                /* from here on the part of the budget kept for the walls may be used */
void n2o_shapes_clear(void);                /* a new frame */
void n2o_shapes_rest(void);                 /* after the walls */
int n2o_shapes_end(view_ctx *c);            /* hands them over and adds their draws; so many of them, the first ones, are walls */
float n2o_model_pixels(const view_ctx *c, n2o_vec3 at, float radius);           /* how large on the screen */
n2o_texture n2o_model_texture(const art_hd *hd, int image);                     /* of a range; hd NULL: of the original */
uint32_t n2o_shapes_sent(void);             /* vertices given to the renderer since n2o_scene_clear */

/* ---- models */
typedef struct {
    float scale[3];                         /* x, y (up), z of the model; 0: 1 */
    const float *color;                     /* NULL: unchanged */
    const anim_move *move;                  /* parts that moved, `groups` of the model */
    uint8_t part;                           /* MODEL_* */
    uint8_t lod;                            /* LOD_CODE; 0: by its own size */
} model_look;
enum { MODEL_ALL, MODEL_SOLID, MODEL_BLENDED };
void n2o_draw_model(view_ctx *c, int model, const n2o_frame *f, const model_look *look);
/* 80056CEC: its triangles vanish one after another; triangle n is gone when start + n * step reaches 128. */
void n2o_draw_exploding(view_ctx *c, int model, const n2o_frame *f, const model_look *look, uint32_t color, float step, float start);
/* 80058B1C: it rises out of the ground: nothing of it is higher than `high` yet, and its pictures stand on that. */
void n2o_draw_rising(view_ctx *c, int model, const n2o_frame *f, float size, float high, uint32_t color);
/* Its surfaces fly apart; `apart` 1: each is twice as far from the middle as it was. */
void n2o_draw_shattered(view_ctx *c, int model, const n2o_frame *f, const anim_move *move, float apart, float strength);

/* ---- parts of a view */
void n2o_draw_objects(view_ctx *c);                                             /* place.c */
void n2o_draw_ship(view_ctx *c, int who);
/* A frame at (z, lane), `height` above the wall, turned as objects with these flags are (place.c). */
n2o_frame n2o_stand(view_ctx *c, float z, float lane, float height, uint16_t flags, float timer, float state);
void n2o_draw_glow(view_ctx *c, n2o_vec3 at, float fade, bool cold);            /* 800527B4, a lens flare; fade 0-4096 */
void n2o_draw_effects(view_ctx *c);                                             /* effects.c */
void n2o_draw_shot(view_ctx *c, const n2o_object *o, const n2o_frame *f, const n2o_frame *centre, float timer, float state, float z);
void n2o_walls_prepare(view_ctx *c);                                            /* walls.c: the outlines now */
void n2o_trails_reset(void);                                                    /* view_shots.c: where the homing shots were */
void n2o_trails_step(const n2o_game *g);
/* A curtain of fire along edges `first` .. first + count - 1 of the outline at z: from the wall inwards to inside[] of the
 * way back to `from`; `grown` below 1 is still opening. strength: 0-255. Both count + 1 long; outer: gets the points on the wall. */
void n2o_draw_curtain(view_ctx *c, const n2o_frame *path, n2o_vec3 from, float z, float grown, const float *inside, int first, int count,
                      const float *strength, float scroll, n2o_vec3 outer[17]);
void n2o_walls_level(void);                                                     /* once for each tube */
void n2o_draw_walls(view_ctx *c);                                               /* walls.c: moving panels, light, tube */
void n2o_draw_stars(view_ctx *c);                                               /* sky.c */
void n2o_stars_step(const n2o_game *g);
void n2o_stars_reset(void);

/* ---- light on the wall, 25 rings x 16 points. ring: along the tube in segments (z / 512), like the original's
 * segments; a point there gets r, g, b (0-255) more. Fractions are shared out. */
void n2o_light_begin(view_ctx *c);
void n2o_light_add(float ring, float column, float r, float g, float b);
void n2o_light_ring(float ring, float r, float g, float b);
void n2o_light_shade(float ring, float column, float r, float g, float b);      /* multiplies: 1 = as it was */
float n2o_light_column(const view_ctx *c, float lane);
void n2o_light_object(view_ctx *c, const n2o_object *o, float z, float lane, float timer, float state);          /* light.c */
void n2o_light_effects(view_ctx *c);
void n2o_stripe_begin(int lane, int type, int who);
void n2o_stripes_step(void);
void n2o_stripes_reset(void);

/* ---- messages flown as big letters, and the white of a firefly: hud.c, effects.c */
void n2o_popup_begin(const n2o_game *g, const n2o_event *e);
void n2o_popups_step(void);
void n2o_popups_reset(void);
void n2o_chain_seen(const n2o_game *g);
void n2o_draw_popups(view_ctx *c);
float n2o_glare(float t);

/* ---- the drawing of a tunnel, menu_level.c: 12 vertices a panel at most, each four in Z order; returns how many */
int n2o_wire_ring(n2o_vertex *v, const n2o_vec3 a[16], const n2o_vec3 b[16], const n2o_panel *panel, int ring, bool second, float tone, n2o_vec3 eye, float pixel);
float n2o_wire_tone(float distance, float ring);

/* ---- the flat list */
/* In front of what is in the list so far, seen by the original's eye (320 pixels at distance 1) from the middle of the screen: a mesh as it
 * is, and a model at its own size; angles are 4096 to a turn. */
void n2o_flat_space(n2o_scene *out, n2o_mesh mesh, n2o_texture texture, uint32_t indices, n2o_blend blend);
void n2o_flat_ship(n2o_scene *out, int who, int ship, float x, float y, float turn, uint32_t clock);     /* 80065394: with its flames */
void n2o_flat_tumbling(n2o_scene *out, int model, float x, float y, float clock);        /* on the dial */
void n2o_flat_model_as(n2o_scene *out, int model, const n2o_frame *f, float scale, float timer);           /* where the frame says; the eye is at 0 */
void n2o_flat_model_at(n2o_scene *out, int model, n2o_vec3 at, float turn, float pitch, float clock);
art_part n2o_letter(char letter, float *width);      /* the letter's picture, and its width with the gap */
void n2o_flat_draw(const n2o_scene *out);
void n2o_flat_ring(n2o_scene *out, float x, float y, float in, float outer, uint32_t color_in, uint32_t color_out);
void n2o_flat_line(n2o_scene *out, float x0, float y0, float x1, float y1, const float color[4]);
void n2o_flat_begin(void);
/* Hands this frame's made-up vertices to the renderer: after building, before rd_draw_2d. */
void n2o_scene_flush(n2o_scene *out);
/* Draws both lists. The ships' solid parts come first in each view's, because they have lights of their own. */
void n2o_scene_draw(const n2o_scene *out);
/* Everything added to the world list since the last call is lit for ship `who`, whose frame is `f`. */
void n2o_ship_lit(view_ctx *c, int who, const n2o_frame *f, float z, float step);

#endif
