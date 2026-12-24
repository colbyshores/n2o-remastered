/* Module 6: the flat list: pictures, text and models in front of everything. Vertices are collected here and handed to
 * the renderer once a frame by n2o_scene_flush; pictures of one texture that follow each other become one draw. */
#include "n2o/game/menu.h"
#include "view_local.h"

#include <math.h>
#include <string.h>

enum { VERTICES = 4096, INDICES = VERTICES / 4 * 6, MODEL_DRAWS = 24, FLAT_MESH = 0 };
#define MODEL_Z 600.0f

static struct {
    n2o_vertex vertex[VERTICES];
    uint16_t index[INDICES];
    uint32_t vertices, indices;
    n2o_draw model[MODEL_DRAWS];
    uint32_t models, before_models;         /* how much of the flat list lies under them */
    n2o_view view;
    float reach;                            /* how far they come towards the eye from MODEL_Z */
} flat;

void n2o_flat_begin(void)
{
    flat.vertices = flat.indices = flat.models = flat.before_models = 0;
    flat.reach = 0.0f;
}

static uint8_t byte_of(float v) { return (uint8_t)n2o_clamp(v, 0.0f, 255.0f); }

/* Four corners in Z order. */
static void add_quad(n2o_scene *out, const float p[4][2], const art_part *part, const float color[4], int blend)
{
    if (flat.vertices + 4 > VERTICES)
        return;
    n2o_draw *d = out->flat_count ? &out->flat[out->flat_count - 1] : NULL;
    const bool under = flat.models && out->flat_count == flat.before_models;
    if (!d || under || d->texture != part->texture || d->blend != blend || d->mesh != FLAT_MESH ||
        d->first_index + d->index_count != flat.indices) {
        if (out->flat_count == N2O_SCENE_FLAT)
            return;
        d = &out->flat[out->flat_count++];
        *d = (n2o_draw){ .mesh = FLAT_MESH, .texture = part->texture, .first_index = flat.indices, .blend = (uint8_t)blend,
                         .flags = N2O_DRAW_TWO_SIDED, .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = n2o_mat_identity() };
    }
    const float one = part->texture ? 128.0f : 255.0f;
    const uint8_t c[4] = { byte_of(color[0] * one), byte_of(color[1] * one), byte_of(color[2] * one), byte_of(color[3] * one) };
    n2o_vertex *v = &flat.vertex[flat.vertices];
    for (int i = 0; i < 4; i++)
        v[i] = (n2o_vertex){ { p[i][0], p[i][1], 0.0f }, { i & 1 ? part->u1 : part->u0, i & 2 ? part->v1 : part->v0 }, { c[0], c[1], c[2], c[3] }, { 0, 0, 0, 0 } };
    static const uint8_t order[6] = { 0, 1, 3, 0, 3, 2 };
    for (int i = 0; i < 6; i++)
        flat.index[flat.indices++] = (uint16_t)(flat.vertices + order[i]);
    flat.vertices += 4;
    d->index_count += 6;
}

void n2o_flat_part(n2o_scene *out, const art_part *part, float x, float y, float w, float h, const float color[4], int blend)
{
    const float p[4][2] = { { x, y }, { x + w, y }, { x, y + h }, { x + w, y + h } };
    add_quad(out, p, part, color, blend);
}

void n2o_flat_line(n2o_scene *out, float x0, float y0, float x1, float y1, const float color[4])
{
    const float dx = x1 - x0, dy = y1 - y0, length = sqrtf(dx * dx + dy * dy), k = length > 0.0f ? 0.6f / length : 0.0f;
    const float nx = -dy * k, ny = dx * k;
    const float p[4][2] = { { x0 - nx, y0 - ny }, { x0 + nx, y0 + ny }, { x1 - nx, y1 - ny }, { x1 + nx, y1 + ny } };
    add_quad(out, p, &(art_part){ 0 }, color, N2O_BLEND_ADD);
}

/* From one colour at radius `in` to another at `outer`; 16 pieces. Radii across, a little less up and down. */
void n2o_flat_ring(n2o_scene *out, float x, float y, float in, float outer, uint32_t color_in, uint32_t color_out)
{
    const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    for (int i = 0; i < 16; i++) {
        float p[4][2];
        for (int k = 0; k < 4; k++) {
            const float a = 256.0f * (float)(i + (k & 1)), r = k & 2 ? outer : in;
            p[k][0] = x + n2o_fast_sin(a) * r;
            p[k][1] = y + n2o_fast_cos(a) * r * 0.96f;
        }
        const uint32_t from = flat.vertices;
        add_quad(out, (const float (*)[2])p, &(art_part){ 0 }, white, N2O_BLEND_ADD);
        for (uint32_t k = 0; k < 4 && flat.vertices > from; k++) {
            const uint32_t c = k & 2 ? color_out : color_in;
            memcpy(flat.vertex[from + k].color, (const uint8_t[3]){ (uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16) }, 3);
        }
    }
}

void n2o_flat_image(n2o_scene *out, int image, float x, float y, float w, float h, const float color[4], int blend)
{
    const art_part part = image == N2O_NO_TEXTURE ? (art_part){ 0 } : n2o_art_image(image);
    n2o_flat_part(out, &part, x, y, w, h, color, blend);
}

/* ---------------------------------------------------------------- letters: picture 113, tables 8008AB10 to 8008AF78 */

enum { FONT = 113, FIRST = ' ', LAST = 'z' };
#define FONT_SIZE 128.0f
typedef struct { uint8_t u, v, width; } glyph;                                   /* width: with the gap; the letter is one less */
static const glyph k_glyph[] = {
    { 40, 32, 4 }, { 17, 96, 4 }, { 0, 0, 0 }, { 32, 112, 16 }, { 0, 0, 0 }, { 0, 112, 16 }, { 0, 0, 0 }, { 87, 96, 4 },          /* space - ' */
    { 0, 0, 0 }, { 0, 0, 0 }, { 44, 32, 11 }, { 0, 0, 0 }, { 90, 96, 4 }, { 95, 96, 6 }, { 93, 96, 3 }, { 0, 0, 0 },              /* ( - / */
    { 64, 112, 9 }, { 72, 112, 9 }, { 80, 112, 9 }, { 88, 112, 9 }, { 96, 112, 9 }, { 104, 112, 9 }, { 112, 112, 9 }, { 120, 112, 9 }, /* 0 - 7 */
    { 0, 16, 9 }, { 8, 16, 9 }, { 0, 64, 5 }, { 4, 64, 5 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 96, 9 },                 /* 8 - ? */
    { 16, 112, 16 }, { 16, 16, 9 }, { 24, 16, 9 }, { 32, 16, 8 }, { 40, 16, 9 }, { 48, 16, 9 }, { 56, 16, 6 }, { 0, 32, 9 },     /* @ - G */
    { 8, 32, 9 }, { 16, 32, 4 }, { 64, 32, 5 }, { 32, 32, 9 }, { 40, 32, 4 }, { 48, 96, 12 }, { 56, 32, 9 }, { 20, 32, 10 },     /* H - O */
    { 8, 48, 9 }, { 64, 16, 9 }, { 24, 48, 6 }, { 32, 48, 6 }, { 40, 48, 6 }, { 48, 48, 9 }, { 56, 48, 9 }, { 60, 96, 12 },      /* P - W */
    { 118, 96, 9 }, { 16, 48, 9 }, { 72, 32, 9 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 48, 112, 16 }, { 0, 0, 0 }, { 87, 96, 4 } };  /* X - ` */

/* ^ # @ % are triangle, square, circle and cross. The PS1's own signs are in the font; those of other controllers in a picture
 * of 4 x 4 cells (tools/assets/n2o_signs.py), where a sign fills 15/16 of its cell, from the corner. */
static n2o_signs signs = N2O_SIGNS_PLAYSTATION;
void n2o_flat_signs(n2o_signs which) { signs = which; }

bool n2o_flat_sign(char letter, bool pill, art_part *out)
{
    static const char k_sign[] = "^#@%";
    const char *at = letter ? strchr(k_sign, letter) : NULL;
    if (!at || (signs != N2O_SIGNS_3DS && signs != N2O_SIGNS_XBOX) || !n2o_the_art.pack || n2o_the_art.buttons < 0)
        return false;
    const float row = (signs == N2O_SIGNS_XBOX ? 2.0f : 0.0f) + (pill ? 1.0f : 0.0f);
    *out = n2o_art_part(n2o_the_art.buttons, 4.0f, 4.0f, (float)(at - k_sign), row, 15.0f / 16.0f, 15.0f / 16.0f);
    return out->texture != 0;
}

static const glyph *glyph_of(char letter)
{
    static const glyph none = { 0, 0, 0 };
    if (letter >= 'a' && letter <= 'z')     /* the letters are all of one height; small ones share their pictures */
        letter = (char)(letter - 'a' + 'A');
    const int i = letter - FIRST;
    return i >= 0 && i < (int)(sizeof k_glyph / sizeof *k_glyph) ? &k_glyph[i] : &none;
}

float n2o_flat_text_width(const char *text, float scale)
{
    float width = 0.0f;
    for (; *text; text++)
        width += (float)glyph_of(*text)->width;
    return width * scale;
}

float n2o_flat_text(n2o_scene *out, const char *text, float x, float y, float scale, const float color[4])
{
    const float from = x;
    for (; *text; text++) {
        const glyph *g = glyph_of(*text);
        if (g->width && *text != ' ') {
            const float w = (float)g->width - 1.0f;
            art_part part;
            const bool own = n2o_flat_sign(*text, false, &part);
            if (!own)
                part = n2o_art_part(FONT, FONT_SIZE, FONT_SIZE, (float)g->u, (float)g->v, w, 15.0f);
            /* Signs have the colours of the real buttons, whatever the text's; only its shadow stays black. */
            const bool plain = own && color[0] + color[1] + color[2] > 0.0f;
            n2o_flat_part(out, &part, x, y, w * scale, 15.0f * scale, plain ? (const float[4]){ 1.0f, 1.0f, 1.0f, color[3] } : color, N2O_BLEND_ALPHA);
        }
        x += (float)g->width * scale;
    }
    return x - from;
}

art_part n2o_letter(char letter, float *width)
{
    const glyph *g = glyph_of(letter);
    *width = (float)g->width;
    if (letter >= '0' && letter <= '9')     /* the score's: the others have a dark box behind them */
        return n2o_art_part(FONT, FONT_SIZE, FONT_SIZE, (float)(letter - '0') * 8.0f, 0.0f, 8.0f, 15.0f);
    return g->width && letter != ' ' ? n2o_art_part(FONT, FONT_SIZE, FONT_SIZE, (float)g->u, (float)g->v, (float)g->width - 1.0f, 15.0f) : (art_part){ 0 };
}

/* ---------------------------------------------------------------- models */

static n2o_draw *new_model(n2o_scene *out)
{
    if (!flat.models)
        flat.before_models = out->flat_count;
    return flat.models < MODEL_DRAWS ? &flat.model[flat.models++] : NULL;
}

static void set_view(void)
{
    flat.view = (n2o_view){ .view = n2o_mat_identity(), .tan_half_fov_y = 0.375f, .z_near = MODEL_Z - flat.reach, .z_far = 1.0e5f,
        .light_dir = { { 0.0f, 1.0f, -0.5f }, { 0.0f, -1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } },
        .light_color = { { 2.0f, 2.0f, 2.0f }, { 0.25f, 0.0f, 0.0f }, { 0.0f, 0.25f, 0.0f } }, .ambient = { 60.0f / 256.0f, 0.0f, 0.0f },
        .fade_a = 0.0f, .fade_b = 0.0f, .convergence = 600.0f };
}

static void add_model(n2o_scene *out, const art_model *m, const n2o_mat34 *matrix, float pixels, const n2o_vec3 *moved)
{
    const art_lod *lod = m->hd ? n2o_lod_mesh(m, n2o_lod_alone(false, pixels)) : NULL;
    const n2o_model_range *ranges = lod ? lod->ranges : m->ranges;
    for (uint32_t r = 0; r < (lod ? lod->range_count : m->range_count); r++) {
        const n2o_model_range *range = &ranges[r];
        n2o_draw *d = new_model(out);
        if (!d)
            return;
        *d = (n2o_draw){ .mesh = lod ? lod->mesh : m->mesh, .texture = n2o_model_texture(m->hd, range->image),
            .first_index = range->first_index, .index_count = range->index_count, .blend = range->blend,
            .flags = (uint8_t)(range->flags & ~N2O_DRAW_FADE), .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = *matrix,
            .handles = moved, .handle_count = moved ? m->groups : 0 };
    }
}

static float screen_height(void)
{
    int width, height;
    rd_size(&width, &height);
    return (float)height;
}

void n2o_flat_model(n2o_scene *out, int model, float x, float y, float size, float spin)
{
    if (model <= 0 || model >= ART_ALL || !n2o_the_art.model[model].mesh)
        return;
    const art_model *m = &n2o_the_art.model[model];
    const float z = MODEL_Z, scale = m->radius > 0.0f ? size * z / 320.0f / m->radius : 1.0f;
    n2o_frame f = { { (x - 160.0f) * z / 320.0f, (120.0f - y) * z / 320.0f, z }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    f = n2o_turn_x(n2o_turn_y_axis(f, spin * (4096.0f / N2O_TAU)), -150.0f);     /* seen a little from above: 8005F5E4 */
    const n2o_mat34 matrix = n2o_mat_basis(n2o_scale(f.right, scale), n2o_scale(f.up, scale), n2o_scale(f.fwd, scale), f.pos);
    add_model(out, m, &matrix, 2.0f * size * screen_height() / 240.0f, NULL);
    /* The world's depths are still there and nothing of it may cover these. Depth here is about z_near / z, so a near
     * plane just before the models puts them in front of all that is more than a little past the world's own. */
    flat.reach = fmaxf(flat.reach, 1.25f * size * z / 320.0f);      /* a little more than the largest one's radius */
    set_view();
}

/* 8002C5C8: the insect on the dial tumbles about all three axes, 455 away; here it hangs where flat models do, as large as that. */
void n2o_flat_tumbling(n2o_scene *out, int model, float x, float y, float clock)
{
    if (model <= 0 || model >= ART_ALL || !n2o_the_art.model[model].mesh)
        return;
    const art_model *m = &n2o_the_art.model[model];
    const float z = MODEL_Z, scale = z / 455.0f, size = m->radius * 320.0f / 455.0f;
    n2o_frame f = { { (x - 160.0f) * z / 320.0f, (120.0f - y) * z / 320.0f, z }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    f = n2o_turn_z(n2o_turn_y_axis(n2o_turn_x(f, clock * 40.0f), clock * 2.0f), clock * 13.0f);
    const n2o_mat34 matrix = n2o_mat_basis(n2o_scale(f.right, scale), n2o_scale(f.up, scale), n2o_scale(f.fwd, scale), f.pos);
    add_model(out, m, &matrix, 2.0f * size * screen_height() / 240.0f, NULL);
    flat.reach = fmaxf(flat.reach, 1.25f * m->radius * scale);
    set_view();
}

void n2o_flat_model_as(n2o_scene *out, int model, const n2o_frame *f, float scale, float timer)
{
    static anim_move moves[2][ART_GROUPS];  /* read until the end of the frame; a widow and a firefly are two models */
    static int next;
    if (model <= 0 || model >= ART_ALL || !n2o_the_art.model[model].mesh)
        return;
    const art_model *m = &n2o_the_art.model[model];
    const n2o_mat34 matrix = n2o_mat_basis(n2o_scale(f->right, scale), n2o_scale(f->up, scale), n2o_scale(f->fwd, scale), f->pos);
    bool moving = false;
    next ^= 1;
    if (m->group)
        n2o_anim_pose(model, timer, timer, moves[next], &moving);
    add_model(out, m, &matrix, 640.0f * m->radius * scale / f->pos.z * screen_height() / 240.0f, moving ? moves[next] : NULL);
    set_view();
}

void n2o_flat_model_at(n2o_scene *out, int model, n2o_vec3 at, float turn, float pitch, float clock)
{
    n2o_frame f = { at, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    f = n2o_turn_x(n2o_turn_y_axis(f, turn), pitch);
    n2o_flat_model_as(out, model, &f, 1.0f, clock);
}

void n2o_flat_space(n2o_scene *out, n2o_mesh mesh, n2o_texture texture, uint32_t indices, n2o_blend blend)
{
    n2o_draw *d = mesh ? new_model(out) : NULL;
    if (d)
        *d = (n2o_draw){ .mesh = mesh, .texture = texture, .index_count = indices, .blend = (uint8_t)blend, .flags = N2O_DRAW_TWO_SIDED, .color = { 1.0f, 1.0f, 1.0f, 1.0f },
                         .model = n2o_mat_identity() };
    set_view();
}

/* A ship of the pages, 1000 away as large as it is. The flames are pictures that face the eye, one draw for all. */
void n2o_flat_ship(n2o_scene *out, int who, int ship, float x, float y, float turn, uint32_t clock)
{
    enum { STEP = 150, BEAT = 0xE0, PUFF = 74 };                                /* 80065904: its speed while the page is there */
    n2o_frame f = { { x, 120.0f - y, 1000.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    f.pos.y *= 1000.0f / 320.0f;
    f = n2o_turn_z(n2o_turn_x(n2o_turn_y_axis(f, turn), -80.0f), 60.0f);         /* 8009129C */
    const int model = n2o_ship_model(who, ship);
    const art_model *m = &n2o_the_art.model[model];
    if (!m->mesh)
        return;
    const n2o_mat34 matrix = n2o_mat_basis(f.right, f.up, f.fwd, f.pos);
    add_model(out, m, &matrix, 640.0f * m->radius / 1000.0f * screen_height() / 240.0f, NULL);
    engine_puff puff[ENGINE_PUFFS];
    n2o_vertex v[ENGINE_PUFFS * 4];
    uint16_t index[ENGINE_PUFFS * 6];
    const art_part part = n2o_art_image(PUFF);
    const int count = n2o_engine_puffs(who, ship, (float)(clock * BEAT & 2047), (float)STEP, 0.0f, puff);
    for (int i = 0; i < count; i++) {
        const n2o_vec3 at = n2o_local(&f, puff[i].at.x, puff[i].at.y, puff[i].at.z);
        const float half = puff[i].size * (128.0f / 320.0f);
        for (int k = 0; k < 4; k++)
            v[4 * i + k] = (n2o_vertex){ { at.x + (k & 1 ? half : -half), at.y + (k & 2 ? -half : half), at.z - half }, { k & 1 ? part.u1 : part.u0, k & 2 ? part.v1 : part.v0 },
                { (uint8_t)puff[i].color, (uint8_t)(puff[i].color >> 8), (uint8_t)(puff[i].color >> 16), 128 }, { 0, 0, 0, 0 } };
        static const uint8_t order[6] = { 0, 1, 3, 0, 3, 2 };
        for (int k = 0; k < 6; k++)
            index[6 * i + k] = (uint16_t)(4 * i + order[k]);
    }
    n2o_flat_space(out, count ? rd_mesh_dynamic(v, (uint32_t)count * 4, index, (uint32_t)count * 6) : 0, part.texture, (uint32_t)count * 6, N2O_BLEND_ADD);
}

/* ---------------------------------------------------------------- to the renderer */

void n2o_scene_flush(n2o_scene *out)
{
    if (!flat.vertices)
        return;
    const uint32_t left = N2O_MAX_DYNAMIC_VERTICES - n2o_shapes_sent();
    const uint32_t vertices = flat.vertices < left ? flat.vertices : left & ~3u, indices = vertices / 4 * 6;
    const n2o_mesh mesh = vertices ? rd_mesh_dynamic(flat.vertex, vertices, flat.index, indices) : 0;
    for (uint32_t i = 0; i < out->flat_count; i++) {
        n2o_draw *d = &out->flat[i];
        if (d->mesh != FLAT_MESH)
            continue;
        d->mesh = mesh;                     /* what did not fit is cut off, the last first */
        if (d->first_index >= indices)
            d->index_count = 0;
        else if (d->first_index + d->index_count > indices)
            d->index_count = indices - d->first_index;
    }
    flat.vertices = flat.indices = 0;
}

void n2o_flat_draw(const n2o_scene *out)
{
    const uint32_t under = flat.models ? flat.before_models : out->flat_count;
    if (under)
        rd_draw_2d(out->flat, under);
    if (flat.models)
        rd_draw_3d(&flat.view, flat.model, flat.models);
    if (out->flat_count > under)
        rd_draw_2d(out->flat + under, out->flat_count - under);
}
