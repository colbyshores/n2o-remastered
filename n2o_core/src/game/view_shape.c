/* Module 6: what a view is put together from. Pictures, lines and triangles made each frame are collected here and go
 * to the renderer as one mesh, a draw for each picture and blend; models are drawn from their own meshes. */
#include "view_local.h"

#include <string.h>

/* ---------------------------------------------------------------- small maths */

float n2o_fast_sin(float angle)
{
    float x = angle * (1.0f / 4096.0f);
    x -= floorf(x + 0.5f);                  /* -0.5 .. 0.5 turns */
    const float y = 8.0f * x - 16.0f * x * fabsf(x);
    return y + 0.225f * (y * fabsf(y) - y); /* within 0.0011 */
}

float n2o_mix16(int before, int now, float t, int most)
{
    const int d = (int16_t)(now - before);
    return t >= 1.0f || d > most || d < -most ? (float)now : (float)now - (float)d * (1.0f - t);
}

n2o_frame n2o_turn_x(n2o_frame f, float angle)
{
    const float s = n2o_fast_sin(angle), c = n2o_fast_cos(angle);
    const n2o_vec3 up = f.up, fwd = f.fwd;
    f.up = n2o_sub(n2o_scale(up, c), n2o_scale(fwd, s));
    f.fwd = n2o_add(n2o_scale(fwd, c), n2o_scale(up, s));
    return f;
}
n2o_frame n2o_turn_y_axis(n2o_frame f, float angle)
{
    const float s = n2o_fast_sin(angle), c = n2o_fast_cos(angle);
    const n2o_vec3 right = f.right, fwd = f.fwd;
    f.right = n2o_sub(n2o_scale(right, c), n2o_scale(fwd, s));
    f.fwd = n2o_add(n2o_scale(fwd, c), n2o_scale(right, s));
    return f;
}
n2o_frame n2o_turn_z(n2o_frame f, float angle)
{
    const float s = n2o_fast_sin(angle), c = n2o_fast_cos(angle);
    const n2o_vec3 right = f.right, up = f.up;
    f.right = n2o_sub(n2o_scale(right, c), n2o_scale(up, s));
    f.up = n2o_add(n2o_scale(up, c), n2o_scale(right, s));
    return f;
}

static uint32_t channel(float v) { return v <= 0.0f ? 0u : v >= 255.0f ? 255u : (uint32_t)v; }
uint32_t n2o_rgb(float r, float g, float b) { return channel(r) | channel(g) << 8 | channel(b) << 16; }
uint32_t n2o_gray(float v) { return channel(v) * 0x010101u; }

/* ---------------------------------------------------------------- the collection */

typedef struct { uint16_t first; uint8_t corners, key, times; } shape;   /* 3, 4, or (n + 1)^2 for a grid; so many one after another */
typedef struct { n2o_texture texture; uint8_t blend; uint32_t indices; } shape_key;

static struct {
    n2o_vertex vertex[VIEW_VERTICES];
    uint16_t index[VIEW_INDICES];
    shape shapes[VIEW_SHAPES];
    shape_key key[VIEW_KEYS];
    uint32_t vertices, shape_count, key_count, shape_indices, most_vertices;
    uint32_t wall_key[2], key_from;         /* the keys of walls that the CPU makes: they are drawn before the rest (view.c) */
    uint32_t kept_vertices, kept_draws;     /* of the budget: for the walls, which come last and must not be missing; vertices only when the CPU makes them */
} made;

static uint32_t sent;                       /* vertices of this frame, both views */

/* How far the parts of each model have moved, for the renderer to read until the end of the frame. */
#define VIEW_HANDLES (2 * N2O_OBJECTS * ART_GROUPS)
static struct { n2o_vec3 at[VIEW_HANDLES]; uint32_t count; } handles;

void n2o_shapes_begin(const view_ctx *c)
{
    made.vertices = made.shape_count = made.key_count = made.shape_indices = 0;
    made.wall_key[0] = made.wall_key[1] = made.key_from = 0;
    made.most_vertices = c->now->split ? SPLIT_VERTICES : VIEW_VERTICES;
    const int cut = n2o_the_art.tube.detail > 2 ? 2 : n2o_the_art.tube.detail;
    int moving = 0;
    for (int r = 0; r < N2O_TUBE_VIEW + c->behind; r++)
        moving += n2o_the_art.tube.motion.skip && n2o_the_art.tube.motion.moves[(c->segment - c->behind + r) % c->now->segments];
    made.kept_vertices = (uint32_t)(moving * N2O_TUBE_SIDES * (cut + 1) * (cut + 1));
    made.kept_draws = N2O_SCENE_DRAWS / 8;
}
void n2o_shapes_walls(void)
{
    made.kept_vertices = made.kept_draws = 0;
    made.wall_key[0] = made.key_from = made.key_count;
}
void n2o_shapes_rest(void)
{
    made.wall_key[1] = made.key_count;
    made.key_from = made.wall_key[1] > made.wall_key[0] ? made.key_count : 0;
}
static uint32_t most_indices(void) { return made.most_vertices * 3 < VIEW_INDICES ? made.most_vertices * 3 : VIEW_INDICES; }
#define KEPT_INDICES (made.kept_vertices * 24 / 9)

static bool room(uint32_t vertices, uint32_t indices)
{
    return made.vertices + made.kept_vertices + vertices <= made.most_vertices &&
           made.shape_indices + KEPT_INDICES + indices <= most_indices();
}

static int key_of(n2o_texture texture, n2o_blend blend)
{
    for (uint32_t i = made.key_from; i < made.key_count; i++)
        if (made.key[i].texture == texture && made.key[i].blend == blend)
            return (int)i;
    if (made.key_count == VIEW_KEYS)
        return -1;
    made.key[made.key_count] = (shape_key){ .texture = texture, .blend = (uint8_t)blend };
    return (int)made.key_count++;
}

static n2o_vertex *new_shapes(uint32_t corners, uint32_t times, n2o_texture texture, n2o_blend blend)
{
    const uint32_t indices = times * (corners == 3 ? 3 : corners == 4 ? 6 : 24);
    if (made.shape_count == VIEW_SHAPES || !room(times * corners, indices))
        return NULL;
    const int key = key_of(texture, blend);
    if (key < 0)
        return NULL;
    made.shapes[made.shape_count++] = (shape){ (uint16_t)made.vertices, (uint8_t)corners, (uint8_t)key, (uint8_t)times };
    made.key[key].indices += indices;
    made.shape_indices += indices;
    n2o_vertex *v = &made.vertex[made.vertices];
    made.vertices += times * corners;
    return v;
}
static n2o_vertex *new_shape(uint32_t corners, n2o_texture texture, n2o_blend blend) { return new_shapes(corners, 1, texture, blend); }

n2o_vertex *n2o_shape_quads(int n, n2o_texture texture, n2o_blend blend) { return new_shapes(4, (uint32_t)n, texture, blend); }

/* n x n four-cornered pieces, n = 1 or 2; the caller fills the (n + 1)^2 vertices row by row. */
n2o_vertex *n2o_shape_grid(int n, n2o_texture texture, n2o_blend blend)
{
    return new_shape((uint32_t)((n + 1) * (n + 1)), texture, blend);
}

static void corner(n2o_vertex *v, n2o_vec3 p, float u, float w, uint32_t color, uint8_t alpha)
{
    *v = (n2o_vertex){ { p.x, p.y, p.z }, { u, w }, { (uint8_t)color, (uint8_t)(color >> 8), (uint8_t)(color >> 16), alpha }, { 0, 0, 0, 0 } };
}

void n2o_draw_quad(view_ctx *c, const n2o_vec3 p[4], const art_part *part, const uint32_t color[4], n2o_blend blend)
{
    (void)c;
    const n2o_texture texture = part ? part->texture : 0;
    n2o_vertex *v = new_shape(4, texture, blend);
    if (!v)
        return;
    const uint8_t alpha = texture ? 128 : 255;
    for (int i = 0; i < 4; i++)
        corner(&v[i], p[i], part ? (i & 1 ? part->u1 : part->u0) : 0.0f, part ? (i & 2 ? part->v1 : part->v0) : 0.0f, color[i], alpha);
}

void n2o_draw_quad_uv(view_ctx *c, const n2o_vec3 p[4], n2o_texture texture, const float u[4], const float v[4], uint32_t color, n2o_blend blend)
{
    (void)c;
    n2o_vertex *w = new_shape(4, texture, blend);
    for (int i = 0; w && i < 4; i++)
        corner(&w[i], p[i], u[i], v[i], color, texture ? 128 : 255);
}

void n2o_draw_triangle(view_ctx *c, const n2o_vec3 p[3], const uint32_t color[3], n2o_blend blend)
{
    (void)c;
    n2o_vertex *v = new_shape(3, 0, blend);
    for (int i = 0; v && i < 3; i++)
        corner(&v[i], p[i], 0.0f, 0.0f, color[i], 255);
}

void n2o_draw_line(view_ctx *c, n2o_vec3 a, n2o_vec3 b, uint32_t ca, uint32_t cb) { n2o_draw_line_as(c, a, b, ca, cb, N2O_BLEND_ADD); }

void n2o_draw_line_as(view_ctx *c, n2o_vec3 a, n2o_vec3 b, uint32_t ca, uint32_t cb, n2o_blend blend)
{
    const float za = n2o_ctx_depth(c, a), zb = n2o_ctx_depth(c, b);
    if (za < 48.0f || zb < 48.0f || za > VIEW_FAR)
        return;
    const n2o_vec3 side = n2o_normalize(n2o_cross(n2o_sub(b, a), n2o_sub(c->eye, a)));
    const n2o_vec3 sa = n2o_scale(side, za * 0.7f / c->h), sb = n2o_scale(side, zb * 0.7f / c->h);
    const n2o_vec3 p[4] = { n2o_sub(a, sa), n2o_add(a, sa), n2o_sub(b, sb), n2o_add(b, sb) };
    n2o_draw_quad(c, p, NULL, (const uint32_t[4]){ ca, ca, cb, cb }, blend);
}

void n2o_draw_sprite(view_ctx *c, n2o_vec3 at, float half_w, float half_h, const art_part *part, uint32_t color, n2o_blend blend)
{
    const float z = n2o_ctx_depth(c, at);
    if (z < 64.0f || z > VIEW_FAR || !color)
        return;
    /* The original sorted a picture by its middle, so the floor never cut it. Here it comes nearer by about its own size
     * and shrinks to match, which looks the same but passes the depth test. */
    const float most = half_w > half_h ? half_w : half_h, pull = most * 1.5f < z * 0.4f ? most * 1.5f / z : 0.4f;
    at = n2o_add(at, n2o_scale(n2o_sub(c->eye, at), pull));
    half_w *= 1.0f - pull;
    half_h *= 1.0f - pull;
    const n2o_vec3 x = n2o_scale(c->right, half_w), y = n2o_scale(c->up, half_h);
    const n2o_vec3 top = n2o_add(at, y), low = n2o_sub(at, y);
    const n2o_vec3 p[4] = { n2o_sub(top, x), n2o_add(top, x), n2o_sub(low, x), n2o_add(low, x) };
    n2o_draw_quad(c, p, part, (const uint32_t[4]){ color, color, color, color }, blend);
}

void n2o_draw_spark(view_ctx *c, n2o_vec3 at, float size, float most, int image, uint32_t color)
{
    float half = size * (0.5f / 320.0f);
    const float limit = most * n2o_ctx_depth(c, at) * (0.5f / 320.0f);
    if (most > 0.0f && half > limit)
        half = limit;
    const art_part part = n2o_art_image(image);
    n2o_draw_sprite(c, at, half, half, &part, color, N2O_BLEND_ADD);
}

/* ---------------------------------------------------------------- models */

static n2o_draw *new_draw(view_ctx *c)
{
    n2o_scene *s = c->out;
    const uint32_t used = c->first + s->world_count[c->view];
    const uint32_t most = c->now->split && !c->view ? N2O_SCENE_DRAWS / 2 : N2O_SCENE_DRAWS;
    if (used + made.kept_draws >= most)
        return NULL;
    s->world_count[c->view]++;
    return &s->world[used];
}

static n2o_mat34 model_matrix(const n2o_frame *f, const model_look *look)
{
    const float x = look && look->scale[0] != 0.0f ? look->scale[0] : 1.0f, y = look && look->scale[1] != 0.0f ? look->scale[1] : 1.0f;
    const float z = look && look->scale[2] != 0.0f ? look->scale[2] : 1.0f;
    return n2o_mat_basis(n2o_scale(f->right, x), n2o_scale(f->up, y), n2o_scale(f->fwd, z), f->pos);
}

/* A copy that lasts as long as the frame; NULL when nothing moves, or when there is no room and the model stands still. */
static const n2o_vec3 *keep_handles(const art_model *m, const anim_move *move)
{
    if (!move || !m->groups || m->groups > VIEW_HANDLES - handles.count)
        return NULL;
    n2o_vec3 *out = &handles.at[handles.count];
    memcpy(out, move, m->groups * sizeof *out);
    handles.count += m->groups;
    return out;
}

float n2o_model_pixels(const view_ctx *c, n2o_vec3 at, float radius)
{
    int width, height;
    rd_size(&width, &height);
    const float z = n2o_ctx_depth(c, at);
    return 2.0f * radius * c->h * (float)height / (240.0f * (z > 32.0f ? z : 32.0f));
}

n2o_texture n2o_model_texture(const art_hd *hd, int image)
{
    if (image == ART_OWN_IMAGE)
        image = hd ? hd->own_image : -1;
    const int id = image >= 0 && image < n2o_the_art.image_count ? n2o_the_art.image[image].texture : N2O_NO_TEXTURE;
    return id < ART_TEXTURES ? n2o_the_art.texture[id] : 0;
}

/* A range of sprites, each at its own place but not turned or scaled with the model. */
static void draw_sprites(view_ctx *c, const art_model *m, const n2o_model_range *r, const n2o_mat34 *matrix, const n2o_vertex *vertices)
{
    const n2o_image_ref *ref = &n2o_the_art.image[r->image];
    const n2o_texture texture = ref->texture < ART_TEXTURES ? n2o_the_art.texture[ref->texture] : 0;
    for (uint32_t i = 0; i + 6 <= r->index_count; i += 6) {
        const n2o_vertex *q = &vertices[m->indices[r->first_index + i]];
        float low[3] = { q->pos[0], q->pos[1], q->pos[2] }, high[2] = { q->pos[0], q->pos[1] };
        float u0 = q->uv[0], v0 = q->uv[1], u1 = u0, v1 = v0;
        for (uint32_t k = 1; k < 6; k++) {
            const n2o_vertex *w = &vertices[m->indices[r->first_index + i + k]];
            if (w->pos[0] < low[0]) { low[0] = w->pos[0]; u0 = w->uv[0]; }
            if (w->pos[0] > high[0]) { high[0] = w->pos[0]; u1 = w->uv[0]; }
            if (w->pos[1] < low[1]) { low[1] = w->pos[1]; v1 = w->uv[1]; }
            if (w->pos[1] > high[1]) { high[1] = w->pos[1]; v0 = w->uv[1]; }
        }
        const n2o_vec3 middle = n2o_mat_point(matrix, n2o_v3((low[0] + high[0]) * 0.5f, (low[1] + high[1]) * 0.5f, low[2]));
        const art_part part = { texture, u0, v0, u1, v1 };
        n2o_draw_sprite(c, middle, (high[0] - low[0]) * 0.5f, (high[1] - low[1]) * 0.5f, &part,
                        n2o_rgb((float)q->color[0], (float)q->color[1], (float)q->color[2]), (n2o_blend)r->blend);
    }
}

static uint32_t faded(uint32_t color, float by)
{
    return n2o_rgb((float)(color & 255) * by, (float)(color >> 8 & 255) * by, (float)(color >> 16 & 255) * by);
}

/* Where the ribbons would be thinner than a pixel, as wide as one. */
static void draw_lines(view_ctx *c, const art_model *m, const n2o_mat34 *matrix, const n2o_vec3 *middle, const model_look *look, float scale)
{
    const float z = n2o_ctx_depth(c, *middle);
    if (!m->line_count || z < 64.0f || z > VIEW_FAR || m->radius * 0.012f * scale * c->h / z > 1.2f)
        return;
    for (int i = 0; i < m->line_count; i++) {
        const art_line *l = &m->lines[i];
        if (look && ((look->part == MODEL_SOLID && l->blend >= N2O_BLEND_MIX) || (look->part == MODEL_BLENDED && l->blend < N2O_BLEND_MIX)))
            continue;
        n2o_vec3 a = l->a, b = l->b;
        if (look && look->move) {
            if (l->group_a)
                a = n2o_add(a, n2o_v3(look->move[l->group_a - 1].x, look->move[l->group_a - 1].y, look->move[l->group_a - 1].z));
            if (l->group_b)
                b = n2o_add(b, n2o_v3(look->move[l->group_b - 1].x, look->move[l->group_b - 1].y, look->move[l->group_b - 1].z));
        }
        const float by = l->fades && z > 24.0f * c->h ? 24.0f * c->h / z : 1.0f;
        n2o_draw_line_as(c, n2o_mat_point(matrix, a), n2o_mat_point(matrix, b), faded(l->ca, by), faded(l->cb, by), (n2o_blend)l->blend);
    }
}

void n2o_draw_model(view_ctx *c, int model, const n2o_frame *f, const model_look *look)
{
    if (model <= 0 || model >= ART_ALL)
        return;
    const art_model *m = &n2o_the_art.model[model];
    if (!m->mesh)
        return;
    const n2o_mat34 matrix = model_matrix(f, look);
    static const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    const float *color = look && look->color ? look->color : white;
    const int part = look ? look->part : MODEL_ALL;
    const float scale = look && look->scale[0] != 0.0f ? look->scale[0] : 1.0f;
    draw_lines(c, m, &matrix, &f->pos, look, scale);
    for (uint32_t r = 0; m->sprites && r < m->range_count; r++)
        if ((m->sprites >> r & 1) && part != MODEL_SOLID)                       /* all of them are blended */
            draw_sprites(c, m, &m->ranges[r], &matrix, m->vertices);

    const art_lod *lod = !m->hd ? NULL : n2o_lod_mesh(m, look && look->lod ? look->lod : n2o_lod_alone(false, n2o_model_pixels(c, f->pos, m->radius * scale)));
    const n2o_vec3 *moved = keep_handles(m, look ? look->move : NULL);
    const n2o_model_range *ranges = lod ? lod->ranges : m->ranges;
    const uint32_t count = lod ? lod->range_count : m->range_count;
    for (uint32_t r = 0; r < count; r++) {
        const n2o_model_range *range = &ranges[r];
        const bool blended = range->blend >= N2O_BLEND_MIX;
        if ((part == MODEL_SOLID && blended) || (part == MODEL_BLENDED && !blended) || (!lod && (m->sprites >> r & 1)))
            continue;
        n2o_draw *d = new_draw(c);
        if (!d)
            return;
        *d = (n2o_draw){ .mesh = lod ? lod->mesh : m->mesh, .texture = n2o_model_texture(m->hd, range->image),
                         .first_index = range->first_index, .index_count = range->index_count,
                         .blend = range->blend, .flags = range->flags, .model = matrix,
                         .handles = moved, .handle_count = moved ? m->groups : 0 };
        memcpy(d->color, color, sizeof d->color);
    }
}

/* ---------------------------------------------------------------- models that fall to pieces */

static bool triangle_at(const art_model *m, const n2o_mat34 *matrix, uint32_t t, n2o_vec3 p[3], uint32_t color[3])
{
    for (int k = 0; k < 3; k++) {
        const n2o_vertex *v = &m->vertices[m->indices[t * 3 + (uint32_t)k]];
        p[k] = n2o_mat_point(matrix, n2o_v3(v->pos[0], v->pos[1], v->pos[2]));
        color[k] = (uint32_t)v->color[0] | (uint32_t)v->color[1] << 8 | (uint32_t)v->color[2] << 16;
    }
    return true;
}

void n2o_draw_exploding(view_ctx *c, int model, const n2o_frame *f, const model_look *look, uint32_t color, float step, float start)
{
    const art_model *m = &n2o_the_art.model[model];
    if (!m->mesh)
        return;
    /* Those still whole are drawn from the model's mesh as long as all of them are. */
    const uint32_t triangles = m->index_count / 3;
    if (start + step * (float)triangles < 1.0f) {
        n2o_draw_model(c, model, f, look);
        return;
    }
    const n2o_mat34 matrix = model_matrix(f, look);
    for (uint32_t r = 0; r < m->range_count; r++) {
        const n2o_model_range *range = &m->ranges[r];
        const int id = range->image < n2o_the_art.image_count ? n2o_the_art.image[range->image].texture : N2O_NO_TEXTURE;
        const n2o_texture texture = id < ART_TEXTURES ? n2o_the_art.texture[id] : 0;
        for (uint32_t t = range->first_index / 3; t < (range->first_index + range->index_count) / 3; t++) {
            const float gone = start + step * (float)t;
            n2o_vec3 p[4];
            uint32_t own[3];
            float u[4], v[4];
            if (gone >= 128.0f)
                return;
            triangle_at(m, &matrix, t, p, own);
            const uint32_t glow = faded(color, gone < 1.0f ? 0.6f : 1.0f - gone / 128.0f);
            n2o_draw_triangle(c, p, (const uint32_t[3]){ glow, glow, glow }, N2O_BLEND_ADD);
            if (gone >= 32.0f)
                continue;
            for (int k = 0; k < 4; k++) {
                const n2o_vertex *w = &m->vertices[m->indices[t * 3 + (uint32_t)(k < 3 ? k : 2)]];
                u[k] = w->uv[0];
                v[k] = w->uv[1];
            }
            p[3] = p[2];
            n2o_draw_quad_uv(c, p, texture, u, v, texture ? 0x606060 : own[0], (n2o_blend)range->blend);
        }
    }
}

void n2o_draw_rising(view_ctx *c, int model, const n2o_frame *f, float size, float high, uint32_t color)
{
    const art_model *m = &n2o_the_art.model[model];
    const n2o_mat34 matrix = model_matrix(f, &(model_look){ .scale = { size, size, size } });
    if (!m->mesh)
        return;
    for (uint32_t r = 0; r < m->range_count; r++) {
        const n2o_model_range *range = &m->ranges[r];
        const n2o_texture texture = n2o_model_texture(NULL, range->image);
        const bool picture = m->sprites >> r & 1;
        for (uint32_t t = range->first_index; t + 3 <= range->first_index + range->index_count; t += 3) {
            const n2o_vertex *v[3] = { &m->vertices[m->indices[t]], &m->vertices[m->indices[t + 1]], &m->vertices[m->indices[t + 2]] };
            n2o_vec3 p[4];
            float u[4], w[4];
            if (picture && (t - range->first_index) % 6 == 0 && t + 6 <= range->first_index + range->index_count) {
                float low[3] = { v[0]->pos[0], v[0]->pos[1], v[0]->pos[2] }, top[2] = { v[0]->pos[0], v[0]->pos[1] };
                for (uint32_t k = 1; k < 6; k++) {
                    const float *q = m->vertices[m->indices[t + k]].pos;
                    low[0] = q[0] < low[0] ? q[0] : low[0], low[1] = q[1] < low[1] ? q[1] : low[1];
                    top[0] = q[0] > top[0] ? q[0] : top[0], top[1] = q[1] > top[1] ? q[1] : top[1];
                }
                const art_part part = n2o_art_image(range->image);
                n2o_draw_sprite(c, n2o_mat_point(&matrix, n2o_v3((low[0] + top[0]) * 0.5f, (low[1] + top[1]) * 0.5f + high, low[2])),
                                (top[0] - low[0]) * 0.5f, (top[1] - low[1]) * 0.5f, &part, n2o_gray((float)v[0]->color[0]), (n2o_blend)range->blend);
            }
            if (picture)
                continue;
            for (int k = 0; k < 4; k++) {
                const n2o_vertex *q = v[k < 3 ? k : 2];
                p[k] = n2o_mat_point(&matrix, n2o_v3(q->pos[0], q->pos[1] < high ? q->pos[1] : high, q->pos[2]));
                u[k] = q->uv[0];
                w[k] = q->uv[1];
            }
            /* lit from above, as models are; the original's light on it is much the same all round */
            const n2o_vec3 normal = n2o_normalize(n2o_sub(n2o_mat_point(&matrix, n2o_v3((float)v[0]->normal[0], (float)v[0]->normal[1], (float)v[0]->normal[2])), f->pos));
            const float light = 0.25f + 2.0f * n2o_clamp(n2o_dot(normal, n2o_sub(c->up, n2o_scale(c->fwd, 0.5f))), 0.0f, 1.0f);
            n2o_draw_quad_uv(c, p, texture, u, w, faded(color, light), (n2o_blend)range->blend);
        }
    }
}

/* 80023948 and 80026C30: every surface goes away from the middle of the thing on the screen, without turning or shrinking, `apart`
 * times as far as it is from there. A surface of four corners is two triangles here that stay together. */
void n2o_draw_shattered(view_ctx *c, int model, const n2o_frame *f, const anim_move *move, float apart, float strength)
{
    if (model <= 0 || model >= ART_ALL || strength <= 0.0f)
        return;
    const art_model *m = &n2o_the_art.model[model];
    const n2o_mat34 matrix = model_matrix(f, NULL);
    const float zc = n2o_ctx_depth(c, f->pos);
    if (!m->mesh || zc < 64.0f)
        return;
    const n2o_vec3 centre = n2o_scale(n2o_sub(f->pos, c->eye), 1.0f / zc);
    for (uint32_t r = 0; r < m->range_count; r++) {
        const n2o_model_range *range = &m->ranges[r];
        const int id = range->image < n2o_the_art.image_count ? n2o_the_art.image[range->image].texture : N2O_NO_TEXTURE;
        const n2o_texture texture = id < ART_TEXTURES ? n2o_the_art.texture[id] : 0;
        if (m->sprites >> r & 1)
            continue;
        const uint32_t end = (range->first_index + range->index_count) / 3;
        for (uint32_t t = range->first_index / 3; t < end; t++) {
            const uint16_t *i = &m->indices[3 * t];
            n2o_vec3 p[4];
            uint32_t own[3];
            float u[4], v[4];
            triangle_at(m, &matrix, t, p, own);
            const bool four = t + 1 < end && i[3] == i[1] && i[5] == i[2];
            const uint16_t corner_of[4] = { i[0], i[1], i[2], four ? i[4] : i[2] };
            for (int k = 0; k < 4; k++) {
                const n2o_vertex *w = &m->vertices[corner_of[k]];
                const int part = move && m->group ? m->group[corner_of[k]] : 0;
                p[k] = n2o_mat_point(&matrix, n2o_add(n2o_v3(w->pos[0], w->pos[1], w->pos[2]), part ? move[part - 1] : n2o_v3(0.0f, 0.0f, 0.0f)));
            }
            t += four;
            const n2o_vec3 middle = n2o_sub(n2o_scale(n2o_add(n2o_add(p[0], p[1]), p[2]), 1.0f / 3.0f), c->eye);
            const float z = n2o_dot(middle, c->fwd);
            if (z < 64.0f)
                continue;
            const n2o_vec3 away = n2o_scale(n2o_sub(middle, n2o_scale(centre, z)), apart);
            for (int k = 0; k < 4; k++) {
                p[k] = n2o_add(p[k], away);
                u[k] = m->vertices[corner_of[k]].uv[0];
                v[k] = m->vertices[corner_of[k]].uv[1];
            }
            n2o_draw_quad_uv(c, p, texture, u, v, faded(texture ? 0x808080 : own[0], strength), (n2o_blend)range->blend);
        }
    }
}

/* ---------------------------------------------------------------- to the renderer */

static uint32_t shape_corners(const shape *s, uint16_t *out)
{
    uint16_t a = s->first;
    if (s->corners == 9) {
        static const uint8_t k_grid[24] = { 0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4, 3, 4, 7, 3, 7, 6, 4, 5, 8, 4, 8, 7 };
        for (int i = 0; i < 24; i++)
            out[i] = (uint16_t)(a + k_grid[i]);
        return 24;
    }
    if (s->corners == 3) {
        out[0] = a;
        out[1] = (uint16_t)(a + 1);
        out[2] = (uint16_t)(a + 2);
        return 3;
    }
    for (int i = 0; i < s->times; i++, a = (uint16_t)(a + 4), out += 6) {
        out[0] = a;
        out[1] = out[3] = (uint16_t)(a + 1);
        out[2] = out[5] = (uint16_t)(a + 2);
        out[4] = (uint16_t)(a + 3);
    }
    return 6u * s->times;
}

int n2o_shapes_end(view_ctx *c)
{
    uint32_t next[VIEW_KEYS], at = 0;
    for (uint32_t k = 0; k < made.key_count; k++) {
        next[k] = at;
        at += made.key[k].indices;
    }
    for (uint32_t i = 0; i < made.shape_count; i++) {
        const shape *s = &made.shapes[i];
        next[s->key] += shape_corners(s, &made.index[next[s->key]]);
    }
    const n2o_mesh mesh = at ? rd_mesh_dynamic(made.vertex, made.vertices, made.index, at) : 0;
    sent += made.vertices;
    const uint32_t from = made.wall_key[0], walls = made.wall_key[1] > from ? made.wall_key[1] - from : 0;
    for (uint32_t i = 0; i < made.key_count; i++) {
        const uint32_t k = i < walls ? from + i : i < walls + from ? i - walls : i;       /* walls, what was made before them, the rest */
        n2o_draw *d = new_draw(c);
        if (!d)
            return (int)(i < walls ? i : walls);
        *d = (n2o_draw){ .mesh = mesh, .texture = made.key[k].texture, .first_index = next[k] - made.key[k].indices,
                         .index_count = made.key[k].indices, .blend = made.key[k].blend, .flags = N2O_DRAW_TWO_SIDED,
                         .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = n2o_mat_identity() };
    }
    return (int)walls;
}

uint32_t n2o_shapes_sent(void) { return sent; }
void n2o_shapes_clear(void) { sent = handles.count = 0; }
