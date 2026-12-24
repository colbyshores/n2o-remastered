#include "scene.h"

#include "n2o/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIDES = N2O_TUBE_SIDES, PLACES = 32, RINGS = TESS_RINGS + 1 };

/* ---- the renderer's side of n2o_tube_build_detail ---- */

#define MAX_MESHES 24
static tess_mesh meshes[MAX_MESHES];        /* [0] unused */

n2o_mesh rd_mesh_create(const n2o_vertex* vertices, uint32_t vertex_count, const uint16_t* indices, uint32_t index_count)
{
    int slot = 1;
    while (slot < MAX_MESHES && meshes[slot].vertices)
        slot++;
    if (slot == MAX_MESHES)
        return 0;
    tess_mesh* m = &meshes[slot];
    const size_t vertex_bytes = vertex_count * sizeof *vertices, index_bytes = index_count * sizeof *indices;
    m->vertices = tess_alloc(vertex_bytes);
    m->indices = tess_alloc(index_bytes);
    if (!m->vertices || !m->indices) {
        tess_free(m->vertices);
        tess_free(m->indices);
        *m = (tess_mesh){ 0 };
        return 0;
    }
    memcpy(m->vertices, vertices, vertex_bytes);
    memcpy(m->indices, indices, index_bytes);
    m->vertex_count = vertex_count;
    m->index_count = index_count;
    m->bytes = (uint32_t)(vertex_bytes + index_bytes);
    return (n2o_mesh)slot;
}

/* Only tubes that stand still are measured with a mesh. */
n2o_mesh rd_mesh_create_walls(const n2o_wall_vertex* vertices, uint32_t vertex_count, const uint16_t* indices, uint32_t index_count)
{
    (void)vertices; (void)vertex_count; (void)indices; (void)index_count;
    return 0;
}

void rd_mesh_destroy(n2o_mesh mesh)
{
    if (!mesh || mesh >= MAX_MESHES)
        return;
    tess_free(meshes[mesh].vertices);
    tess_free(meshes[mesh].indices);
    meshes[mesh] = (tess_mesh){ 0 };
}

const tess_mesh* tess_mesh_of(n2o_mesh mesh) { return mesh && mesh < MAX_MESHES && meshes[mesh].vertices ? &meshes[mesh] : NULL; }

/* ---- the control mesh of the geometry shader ---- */

static int16_t bulge_step(tess_scene* s, float v)
{
    const float size = fabsf(v);
    if (size > s->worst_bulge)
        s->worst_bulge = size;
    return (int16_t)lrintf(n2o_clamp(v * TESS_BULGE, -32767.0f, 32767.0f));
}

/* Taken from the 2x2 mesh itself: its nine vertices a panel are rows from near to far, each from left to right. So the
 * shader's surface is that mesh's, and nothing here repeats how it is made. */
static bool make_corners(tess_scene* s)
{
    const tess_mesh* fine = tess_mesh_of(s->tube[1].mesh[0]);
    if (!fine || s->tube[1].mesh[1] || fine->vertex_count % 9 || fine->index_count != fine->vertex_count / 9 * 24)
        return false;
    static const uint8_t k_corner[4] = { 0, 2, 6, 8 };
    static const uint8_t k_side[4][3] = { { 0, 1, 2 }, { 2, 5, 8 }, { 0, 3, 6 }, { 6, 7, 8 } };      /* end, middle, end */
    const uint32_t panels = fine->vertex_count / 9;
    tess_corner* out = tess_alloc(panels * 4 * sizeof *out);
    if (!out)
        return false;
    for (uint32_t p = 0; p < panels; p++) {
        const n2o_vertex* v = (const n2o_vertex*)fine->vertices + p * 9;
        if (fine->indices[p * 24] != p * 9)
            return false;
        for (int c = 0; c < 4; c++, out++) {
            const n2o_vertex* at = &v[k_corner[c]];
            const uint8_t* side = k_side[c];
            memcpy(out->pos, at->pos, sizeof out->pos);
            memcpy(out->uv, at->uv, sizeof out->uv);
            memcpy(out->color, at->color, sizeof out->color);
            memcpy(out->ring, at->normal, sizeof out->ring);
            for (int n = 0; n < 3; n++)
                out->bulge[n] = bulge_step(s, v[side[1]].pos[n] - (v[side[0]].pos[n] + v[side[2]].pos[n]) * 0.5f);
            out->ring[3] = c < 2 ? 31 : 95 - 127;       /* the fractions of the 4x4 mesh, tube.c */
            out->bulge[3] = c < 2 ? 63 : 0;
        }
    }
    s->corners = (tess_mesh){ out - panels * 4, NULL, panels * 4, 0, (uint32_t)(panels * 4 * sizeof *out) };
    return s->worst_bulge < 32767.0f / TESS_BULGE;
}

/* ---- loading ---- */

bool tess_scene_load(tess_scene* s, tess_scene_id id, const n2o_pack* pack)
{
    static const struct { const char* name; int level, first_ring; int16_t mode; } k_scene[SCENE_COUNT] = {
        { "round", 12, 6, N2O_TUBE_STILL },     /* outline 0, a circle of about 1040 units */
        { "square", 0, 40, N2O_TUBE_STILL },    /* the squarest of the game: five hard corners, a flat floor */
        { "moving", 3, 40, N2O_TUBE_WATER },    /* round; every wall wobbles like a reflection in water */
    };
    memset(s, 0, sizeof *s);
    s->name = k_scene[id].name;
    s->level = k_scene[id].level;
    s->first_ring = k_scene[id].first_ring;
    char name[24];
    uint32_t size = 0, wall_size = 0;
    snprintf(name, sizeof name, "level/%02d", s->level);
    const uint8_t* block = n2o_pack_find(pack, name, &size);
    snprintf(name, sizeof name, "walls/%02d", s->level);
    s->walls = n2o_pack_find(pack, name, &wall_size);
    if (!n2o_data_init(&s->data, pack) || !block || !s->walls || wall_size != N2O_TUBE_TILES * sizeof *s->walls ||
        !n2o_level_parse(&s->data.level, &s->data.tables, block, size, s->level, false, N2O_NORMAL)) {
        plat_log("scene %s: level %d is not in the pack", s->name, s->level);
        return false;
    }
    const n2o_level* l = &s->data.level;
    s->game.data = &s->data;
    s->game.segments = l->segments;
    s->game.tube_length = l->segments * N2O_SEGMENT;
    s->game.tube_mode = k_scene[id].mode;
    for (int k = 0; k < l->segments; k++)
        for (int i = 0; i < SIDES; i++) {
            const int texture = s->walls[l->panel[k][i].tile].texture;
            if (texture < 512 && !s->handle[texture] && !(s->handle[texture] = tess_texture(pack, texture)))
                return false;
        }
    static const int k_detail[3] = { 1, 2, 4 };
    for (int d = 0; d < 3; d++)
        if (!n2o_tube_build_detail(&s->tube[d], l, s->walls, s->handle, k_detail[d], NULL)) {
            plat_log("scene %s: the %dx%d mesh did not build", s->name, k_detail[d], k_detail[d]);
            return false;
        }
    if (!make_corners(s)) {
        plat_log("scene %s: no control mesh", s->name);
        return false;
    }
    return true;
}

static int detail_of(tess_arm arm) { return arm == ARM_A ? 0 : arm == ARM_C ? 2 : 1; }

uint32_t tess_arm_bytes(const tess_scene* s, tess_arm arm)
{
    if (arm == ARM_NONE)
        return 0;
    if (arm == ARM_D || arm == ARM_E || arm == ARM_H)
        return s->corners.bytes;
    if (arm == ARM_F || arm == ARM_F_FINE)
        return TESS_REBUILD_VERTICES * sizeof(n2o_vertex) + TESS_REBUILD_INDICES * sizeof(uint16_t);
    uint32_t bytes = 0;
    for (int m = 0; m < N2O_TUBE_MAX_MESHES; m++) {
        const tess_mesh* mesh = tess_mesh_of(s->tube[detail_of(arm)].mesh[m]);
        bytes += mesh ? mesh->bytes : 0;
    }
    return bytes;
}

/* ---- the camera and the uniforms ---- */

/* view.c's numbers: 320 pixels at distance 1, the horizon ten lines low, the fade counted in rings. The eye sits on the
 * path, a little off the axis, so that the 25 rings from its own on fill the picture. */
void tess_camera_at(const tess_scene* s, int n, tess_camera* c)
{
    memset(c, 0, sizeof *c);
    const float place = (float)s->first_ring + 0.3f + 0.21f * (float)n, h = 320.0f;
    c->segment = (int)place;
    c->fraction = place - (float)c->segment;
    c->phase = (float)n;
    c->h = h;
    const n2o_frame p = n2o_path_at(&s->game, place * (float)N2O_SEGMENT);
    c->origin = p.pos;
    c->right = p.right;
    c->up = p.up;
    c->fwd = p.fwd;
    c->eye = n2o_add(n2o_scale(p.right, 70.0f), n2o_scale(p.up, -110.0f));
    c->view = (n2o_view){
        .view = n2o_mat_view(c->right, c->up, c->fwd, c->eye), .tan_half_fov_y = 120.0f / h, .z_near = 32.0f, .z_far = 16384.0f,
        .tube_fade = { 2140.0f / 4096.0f, -670.0f / 4096.0f, (130.0f - 660.0f) / 4096.0f, 220.0f / 4096.0f }, .convergence = 1536.0f,
    };
    for (int i = 0; i < 4; i++)
        c->view.view.m[1][i] -= 10.0f / h * c->view.view.m[2][i];
}

static float faded_by(const tess_camera* c, float rings)
{
    const float* f = c->view.tube_fade;
    const float a = f[0] + f[1] * rings, b = f[2] + f[3] * rings;
    return 1.0f - n2o_clamp(a > b ? a : b, 0.0f, 1.0f);
}

void tess_draws(const tess_scene* s, tess_arm arm, const tess_camera* c, tess_list* out)
{
    out->count = out->vertices = out->indices = 0;
    if (arm == ARM_NONE)
        return;
    const n2o_tube_place place = { .origin = c->origin };
    const int d = detail_of(arm), n = 1 << d, corners = (n + 1) * (n + 1);
    out->count = n2o_tube_draws_at(&s->tube[d], &place, c->segment, c->fraction, N2O_TUBE_VIEW, 0, out->draw, TESS_MAX_DRAWS);
    const bool cut_on_gpu = arm == ARM_D || arm == ARM_E || arm == ARM_H;
    for (uint32_t i = 0; i < out->count; i++) {
        n2o_draw* draw = &out->draw[i];
        const uint32_t panels = draw->index_count / (uint32_t)(n * n * 6);
        if (cut_on_gpu) {                   /* the same panels, four corners each instead of 24 indices */
            draw->first_index = draw->first_index / 24 * 4;
            draw->index_count = panels * 4;
        }
        out->vertices += panels * (uint32_t)(cut_on_gpu ? 4 : corners);
        out->indices += draw->index_count;
    }
}

static float snap16(float v) { const float big = 201326592.0f; return (v + big) - big; }
static void put(float out[4], float x, float y, float z, float w) { out[0] = x; out[1] = y; out[2] = z; out[3] = w; }

/* render_c3d.c, set_view and set_model. */
void tess_uniforms_of(const tess_scene* s, const tess_camera* c, const n2o_draw* d, float disparity, tess_uniforms* u)
{
    (void)s;
    const n2o_view* v = &c->view;
    const float sy = 1.0f / v->tan_half_fov_y, sx = sy * 240.0f / 400.0f;
    const float near = v->z_near, far = v->z_far, deep = 1.0f / (far - near);
    put(u->proj[0], 0.0f, sy, 0.0f, 0.0f);
    put(u->proj[1], -sx, 0.0f, -disparity, disparity * v->convergence);
    put(u->proj[2], 0.0f, 0.0f, near * deep, -near * far * deep);
    put(u->proj[3], 0.0f, 0.0f, 1.0f, 0.0f);

    n2o_mat34 mv = n2o_mat_mul(&v->view, &d->model);
    const float (*m)[4] = mv.m;
    const float k = -1.0f / (m[0][0] * m[0][0] + m[0][1] * m[0][1] + m[0][2] * m[0][2]);
    const n2o_vec3 origin = n2o_v3(snap16((m[0][0] * m[0][3] + m[1][0] * m[1][3] + m[2][0] * m[2][3]) * k),
                                   snap16((m[0][1] * m[0][3] + m[1][1] * m[1][3] + m[2][1] * m[2][3]) * k),
                                   snap16((m[0][2] * m[0][3] + m[1][2] * m[1][3] + m[2][2] * m[2][3]) * k));
    const n2o_vec3 t = n2o_mat_point(&mv, origin);
    mv.m[0][3] = t.x; mv.m[1][3] = t.y; mv.m[2][3] = t.z;
    memcpy(u->mv, mv.m, sizeof u->mv);
    put(u->origin, origin.x, origin.y, origin.z, 0.0f);
    memcpy(u->tint, d->color, sizeof u->tint);
    memcpy(u->tubefade, v->tube_fade, sizeof u->tubefade);
    put(u->ring, 1.0f, 128.0f, 1.0f / 127.0f, d->path);
    u->in_tube = (d->flags & N2O_DRAW_FADE_TUBE) != 0;

    put(u->bulge, 1.0f / TESS_BULGE, 1.0f / 127.0f, 0.0f, 0.0f);
    /* wobble() below with the angles in turns: pixels / 128, the phase folded so that 24 bits are enough. */
    const float a = (120.0f + c->phase) / 128.0f, b = (184.0f + c->phase + 32.0f) / 128.0f + 0.25f;
    put(u->wavemul, -c->h / 128.0f, c->h / 128.0f, 0.0f, 0.0f);
    put(u->waveadd, a - floorf(a), b - floorf(b), 0.0f, 0.0f);
    put(u->waveamp, 8.0f / c->h, -8.0f / c->h, 0.0f, 0.0f);
}

/* ---- F: walls.c and view_shape.c as they are for a tube whose walls all move, without the light of shots ---- */

typedef struct { float at[PLACES + 1][3]; } point_row;
typedef struct { uint8_t at[PLACES + 1][4]; } color_row;

static struct {
    n2o_vertex vertex[TESS_REBUILD_VERTICES];
    uint16_t index[TESS_REBUILD_INDICES];
    struct { uint16_t first; uint8_t key; } shapes[TESS_RINGS * SIDES];
    struct { n2o_texture texture; uint32_t indices; } key[48];
    uint32_t vertices, indices, shape_count, key_count;
    const tess_scene* cut_for;
    float cut_shape[16][PLACES][2];
} made;

static float fast_sin(float angle)
{
    float x = angle * (1.0f / 4096.0f);
    x -= floorf(x + 0.5f);
    const float y = 8.0f * x - 16.0f * x * fabsf(x);
    return y + 0.225f * (y * fabsf(y) - y);
}

static n2o_vec3 wobble(const tess_camera* c, n2o_vec3 p)
{
    const n2o_vec3 to = n2o_sub(p, c->eye);
    const float z = n2o_dot(to, c->fwd);
    if (z < 128.0f)
        return n2o_v3(0.0f, 0.0f, 0.0f);
    const float x = 184.0f + n2o_dot(to, c->right) / z * c->h, y = 130.0f - n2o_dot(to, c->up) / z * c->h;
    const float dx = 8.0f * fast_sin((y + c->phase) * 32.0f), dy = 8.0f * fast_sin((x + c->phase + 32.0f) * 32.0f + 1024.0f);
    return n2o_add(n2o_scale(c->right, dx * z / c->h), n2o_scale(c->up, -dy * z / c->h));
}

static void find_row(const tess_scene* s, const tess_camera* c, int ring, int half, point_row* out)
{
    const n2o_level* l = &s->data.level;
    const int k = ring < l->segments ? ring : ring - l->segments, next = k + 1 < l->segments ? k + 1 : 0;
    n2o_frame f = n2o_path_at(&s->game, ((float)ring + (float)half * 0.5f) * (float)N2O_SEGMENT);
    f.pos = n2o_sub(f.pos, c->origin);
    const float (*a)[2] = made.cut_shape[l->segment[k].shapes & 15], (*b)[2] = made.cut_shape[l->segment[next].shapes & 15];
    const float s0 = n2o_ring_scale(&l->segment[k]), part = (float)half * 0.5f;
    const float scale = s0 + (n2o_ring_scale(&l->segment[next]) - s0) * part;
    for (int i = 0; i < PLACES; i++) {
        const float x = (a[i][0] + (b[i][0] - a[i][0]) * part) * scale, y = (a[i][1] + (b[i][1] - a[i][1]) * part) * scale;
        out->at[i][0] = f.pos.x + f.right.x * x - f.up.x * y;
        out->at[i][1] = f.pos.y + f.right.y * x - f.up.y * y;
        out->at[i][2] = f.pos.z + f.right.z * x - f.up.z * y;
    }
    memcpy(out->at[PLACES], out->at[0], sizeof out->at[0]);
}

static n2o_vec3 row_point(const point_row* r, int i) { return n2o_v3(r->at[i][0], r->at[i][1], r->at[i][2]); }

static void add_wave(point_row* row, const n2o_vec3* a, const n2o_vec3* b)
{
    n2o_vec3 w[SIDES + 1];
    for (int i = 0; i < SIDES; i++)
        w[i] = b ? n2o_scale(n2o_add(a[i], b[i]), 0.5f) : a[i];
    w[SIDES] = w[0];
    for (int i = 0; i <= PLACES; i++) {
        const n2o_vec3 by = i & 1 ? n2o_scale(n2o_add(w[i >> 1], w[(i >> 1) + 1]), 0.5f) : w[i >> 1];
        row->at[i][0] += by.x;
        row->at[i][1] += by.y;
        row->at[i][2] += by.z;
    }
}

static void add_wave_fine(const tess_camera* c, point_row* row)
{
    for (int i = 0; i < PLACES; i++) {
        const n2o_vec3 by = wobble(c, row_point(row, i));
        row->at[i][0] += by.x;
        row->at[i][1] += by.y;
        row->at[i][2] += by.z;
    }
    memcpy(row->at[PLACES], row->at[0], sizeof row->at[0]);
}

/* `full`: as they are in the level, without the fade. */
static void find_colors(const tess_scene* s, const tess_camera* c, int r, int k, bool full, color_row* out)
{
    const n2o_panel* p = s->data.level.panel[k];
    const float fade = full ? 1.0f : faded_by(c, (float)r - c->fraction);
    for (int i = 0; i < SIDES; i++) {
        const float by = p[i].flags & N2O_PANEL_BRIGHT ? 1.0f : fade;
        for (int n = 0; n < 3; n++)
            out->at[i * 2][n] = (uint8_t)((float)p[i].color[n] * by);
    }
    memcpy(out->at[PLACES], out->at[0], 3);
    for (int i = 1; i < PLACES; i += 2)
        for (int n = 0; n < 3; n++)
            out->at[i][n] = (uint8_t)((out->at[i - 1][n] + out->at[i + 1][n]) >> 1);
}

static void mean_colors(const color_row* a, const color_row* b, color_row* out)
{
    for (int i = 0; i <= PLACES; i++)
        for (int n = 0; n < 3; n++)
            out->at[i][n] = (uint8_t)((a->at[i][n] + b->at[i][n]) >> 1);
}

static n2o_vertex* new_grid(n2o_texture texture)
{
    uint32_t key = 0;
    while (key < made.key_count && made.key[key].texture != texture)
        key++;
    if (key == 48)
        return NULL;
    if (key == made.key_count) {
        made.key[key].texture = texture;
        made.key[key].indices = 0;
        made.key_count++;
    }
    made.shapes[made.shape_count].first = (uint16_t)made.vertices;
    made.shapes[made.shape_count++].key = (uint8_t)key;
    made.key[key].indices += 24;
    n2o_vertex* v = &made.vertex[made.vertices];
    made.vertices += 9;
    return v;
}

static void make_panel(const tess_scene* s, int k, int i, const point_row rows[3], const color_row* const colors[3])
{
    const n2o_panel* panel = &s->data.level.panel[k][i];
    const n2o_image_ref* ref = &s->walls[n2o_tile_now(panel->tile, 0)];
    n2o_vertex* v = new_grid(ref->texture < 512 ? s->handle[ref->texture] : 0);
    if (!v)
        return;
    const float u0 = panel->flip & 1 ? ref->u1 : ref->u0, u1 = panel->flip & 1 ? ref->u0 : ref->u1;
    const float v0 = panel->flip & 2 ? ref->v1 : ref->v0, v1 = panel->flip & 2 ? ref->v0 : ref->v1;
    const float us[3] = { u0, (u0 + u1) * 0.5f, u1 }, vs[3] = { v0, (v0 + v1) * 0.5f, v1 };
    for (int row = 0; row < 3; row++)
        for (int column = 0; column < 3; column++, v++) {
            const float* p = rows[row].at[i * 2 + column];
            const uint8_t* q = colors[row]->at[i * 2 + column];
            v->pos[0] = p[0]; v->pos[1] = p[1]; v->pos[2] = p[2];
            v->uv[0] = us[column];
            v->uv[1] = vs[row];
            v->color[0] = q[0]; v->color[1] = q[1]; v->color[2] = q[2]; v->color[3] = 128;
            v->normal[0] = v->normal[1] = v->normal[2] = v->normal[3] = 0;
        }
}

void tess_rebuild(const tess_scene* s, const tess_camera* c, bool fine, tess_list* out)
{
    const n2o_level* l = &s->data.level;
    if (made.cut_for != s) {                /* once a level */
        made.cut_for = s;
        for (int o = 0; o < 16; o++)
            for (int i = 0; i < PLACES; i++)
                n2o_outline_at(&s->tube[1].outline[o], i >> 1, i & 1 ? 0.5f : 0.0f, made.cut_shape[o][i]);
    }
    made.vertices = made.indices = made.shape_count = made.key_count = 0;
    static n2o_vec3 waves[RINGS][SIDES];
    static color_row colors[RINGS], between;
    static point_row points[3];
    for (int r = 0; r < RINGS && !fine; r++) {
        point_row row;
        find_row(s, c, c->segment + r, 0, &row);
        for (int i = 0; i < SIDES; i++)
            waves[r][i] = wobble(c, row_point(&row, i * 2));
    }
    for (int r = 0; r < TESS_RINGS; r++) {
        const int k = (c->segment + r) % l->segments, next = (k + 1) % l->segments;
        if (!r) {
            find_colors(s, c, 0, k, false, &colors[0]);
            find_row(s, c, c->segment, 0, &points[0]);
            if (fine)
                add_wave_fine(c, &points[0]);
            else
                add_wave(&points[0], waves[0], NULL);
        } else
            points[0] = points[2];
        find_colors(s, c, r + 1, next, false, &colors[r + 1]);
        find_row(s, c, c->segment + r, 1, &points[1]);
        find_row(s, c, c->segment + r + 1, 0, &points[2]);
        if (fine) {
            add_wave_fine(c, &points[1]);
            add_wave_fine(c, &points[2]);
            color_row whole[2];
            find_colors(s, c, r, k, true, &whole[0]);
            find_colors(s, c, r + 1, next, true, &whole[1]);
            mean_colors(&whole[0], &whole[1], &between);
            const float fade = faded_by(c, (float)r + 63.0f / 127.0f - c->fraction);
            for (int i = 0; i <= PLACES; i++)
                for (int n = 0; n < 3; n++)
                    between.at[i][n] = (uint8_t)((float)between.at[i][n] * fade);
        } else {
            add_wave(&points[1], waves[r], waves[r + 1]);
            add_wave(&points[2], waves[r + 1], NULL);
        }
        const color_row* const rows[3] = { &colors[r], &between, &colors[r + 1] };
        bool ready = fine;
        for (int i = 0; i < SIDES; i++) {
            if (l->panel[k][i].flags & N2O_PANEL_OPEN)
                continue;
            if (!ready)
                mean_colors(&colors[r], &colors[r + 1], &between);
            ready = true;
            make_panel(s, k, i, points, rows);
        }
    }

    uint32_t next[48], at = 0;
    for (uint32_t k = 0; k < made.key_count; k++) {
        next[k] = at;
        at += made.key[k].indices;
    }
    for (uint32_t i = 0; i < made.shape_count; i++) {
        static const uint8_t k_grid[24] = { 0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4, 3, 4, 7, 3, 7, 6, 4, 5, 8, 4, 8, 7 };
        uint16_t* index = &made.index[next[made.shapes[i].key]];
        for (int n = 0; n < 24; n++)
            index[n] = (uint16_t)(made.shapes[i].first + k_grid[n]);
        next[made.shapes[i].key] += 24;
    }
    made.indices = at;
    out->count = 0;
    out->vertices = made.vertices;
    out->indices = made.indices;
    for (uint32_t k = 0; k < made.key_count; k++)
        out->draw[out->count++] = (n2o_draw){
            .mesh = TESS_REBUILT, .texture = made.key[k].texture, .first_index = next[k] - made.key[k].indices,
            .index_count = made.key[k].indices, .blend = N2O_BLEND_OPAQUE, .flags = N2O_DRAW_TWO_SIDED,
            .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = n2o_mat_identity() };
}

void tess_rebuild_copy(n2o_vertex* vertices, uint16_t* indices)
{
    memcpy(vertices, made.vertex, made.vertices * sizeof *vertices);
    memcpy(indices, made.index, made.indices * sizeof *indices);
}
