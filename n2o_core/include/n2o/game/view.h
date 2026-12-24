/* Module 6, view. Reads two states and the time between them; writes nothing in the game. */
#ifndef N2O_GAME_VIEW_H
#define N2O_GAME_VIEW_H

#include "n2o/game/state.h"
#include "n2o/platform.h"
#include "n2o/look.h"
#include "n2o/render.h"
#include "n2o/tube.h"

#define N2O_SCENE_DRAWS 1024
#define N2O_SCENE_FLAT 512

/* What a frame shows. The caller owns it, keeps it until rd_frame_end, and hands it to rd_draw_3d and rd_draw_2d. */
typedef struct n2o_scene {
    n2o_view view[2];
    n2o_draw world[N2O_SCENE_DRAWS];        /* view 0's draws, then view 1's */
    uint32_t world_count[2];
    n2o_draw flat[N2O_SCENE_FLAT];          /* HUD and menus: 320x240, y down */
    uint32_t flat_count;
    float clear[3];
} n2o_scene;

/* Meshes and textures by the numbers of the pack; module 6 loads and frees them. */
typedef struct n2o_art n2o_art;
bool n2o_art_load(const n2o_pack *pack);                    /* once */
bool n2o_art_level(const n2o_game *g);                      /* after n2o_level_load, between frames */
void n2o_art_free(void);
/* Changes the look, between frames; what it needs is loaded and the rest freed. Walls take effect with the next
 * n2o_art_level. True: that is needed now. Before n2o_art_load it only says what to load. */
bool n2o_art_look(const n2o_look *look);
/* What the pack does not have, so that the other set is shown whatever the player chose. */
enum { N2O_LOOK_NO_OLD_TEXTURES = 1, N2O_LOOK_NO_DETAILED_MODELS = 2 };
unsigned n2o_look_missing(void);

/* Effects live in the view, fed by each step's events, never in the game. */
void n2o_view_reset(void);                                  /* new level: forget them */
void n2o_view_events(const n2o_game *now);                  /* once after every step */

void n2o_scene_clear(n2o_scene *out);
void n2o_view_build(const n2o_game *before, const n2o_game *now, float t, int view, n2o_scene *out);
void n2o_hud_build(const n2o_game *now, n2o_scene *out);

/* A picture and its share of a texture. */
typedef struct { n2o_texture texture; float u0, v0, u1, v1; } art_part;
art_part n2o_art_image(int image);                          /* a whole picture, by number */
/* w x h texels at x, y of a picture that is iw x ih large on the disc. */
art_part n2o_art_part(int image, float iw, float ih, float x, float y, float w, float h);
void n2o_flat_part(n2o_scene *out, const art_part *part, float x, float y, float w, float h, const float color[4], int blend);

/* One rectangle of a picture of the pack ("images" by number) or, with image N2O_NO_TEXTURE, of plain colour. */
void n2o_flat_image(n2o_scene *out, int image, float x, float y, float w, float h, const float color[4], int blend);
/* Text in the game's letters; returns its width. module 7 uses it for every page. scale 1 = original size. */
float n2o_flat_text(n2o_scene *out, const char *text, float x, float y, float scale, const float color[4]);
/* The kind of 3D on the 3DS: view.c. */
void n2o_view_stereo(bool is_deep);
/* Whose signs ^ # @ % are drawn as from now on, and one of them; false: it is the PS1's, in the font. pill: for the end of a pill. */
void n2o_flat_signs(n2o_signs which);
bool n2o_flat_sign(char letter, bool pill, art_part *out);
float n2o_flat_text_width(const char *text, float scale);
/* A model in front of the menu, turned by `spin` radians: insects and ships. */
void n2o_flat_model(n2o_scene *out, int model, float x, float y, float size, float spin);

#endif
