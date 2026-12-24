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
            const art_part part = n2o_art_part(FONT, FONT_SIZE, FONT_SIZE, (float)g->u, (float)g->v, w, 15.0f);
            n2o_flat_part(out, &part, x, y, w * scale, 15.0f * scale, color, N2O_BLEND_ALPHA);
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

void n2o_flat_model(n2o_scene *out, int model, float x, float y, float size, float spin)
{
    if (model <= 0 || model >= ART_MODELS || !n2o_the_art.model[model].mesh)
        return;
    const art_model *m = &n2o_the_art.model[model];
    if (!flat.models)
        flat.before_models = out->flat_count;
    const float z = MODEL_Z, scale = m->radius > 0.0f ? size * z / 320.0f / m->radius : 1.0f;
    n2o_frame f = { { (x - 160.0f) * z / 320.0f, (120.0f - y) * z / 320.0f, z }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    f = n2o_turn_x(n2o_turn_y_axis(f, spin * (4096.0f / N2O_TAU)), -150.0f);     /* seen a little from above: 8005F5E4 */
    const n2o_mat34 matrix = n2o_mat_basis(n2o_scale(f.right, scale), n2o_scale(f.up, scale), n2o_scale(f.fwd, scale), f.pos);
    int width, height;
    rd_size(&width, &height);
    const art_lod *lod = m->hd ? n2o_lod_mesh(m, n2o_lod_alone(false, 2.0f * size * (float)height / 240.0f)) : NULL;
    const n2o_model_range *ranges = lod ? lod->ranges : m->ranges;
    for (uint32_t r = 0; r < (lod ? lod->range_count : m->range_count) && flat.models < MODEL_DRAWS; r++) {
        const n2o_model_range *range = &ranges[r];
        flat.model[flat.models++] = (n2o_draw){ .mesh = lod ? lod->mesh : m->mesh, .texture = n2o_model_texture(m->hd, range->image),
            .first_index = range->first_index, .index_count = range->index_count, .blend = range->blend,
            .flags = (uint8_t)(range->flags & ~N2O_DRAW_FADE), .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = matrix };
    }
    /* The world's depths are still there and nothing of it may cover these. Depth here is about z_near / z, so a near
     * plane just before the models puts them in front of all that is more than a little past the world's own. */
    flat.reach = fmaxf(flat.reach, 1.25f * size * z / 320.0f);      /* a little more than the largest one's radius */
    flat.view = (n2o_view){ .view = n2o_mat_identity(), .tan_half_fov_y = 0.375f, .z_near = z - flat.reach, .z_far = 1.0e5f,
        .light_dir = { { 0.0f, 1.0f, -0.5f }, { 0.0f, -1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } },
        .light_color = { { 2.0f, 2.0f, 2.0f }, { 0.25f, 0.0f, 0.0f }, { 0.0f, 0.25f, 0.0f } }, .ambient = { 60.0f / 256.0f, 0.0f, 0.0f },
        .fade_a = 0.0f, .fade_b = 0.0f, .convergence = 600.0f };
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
