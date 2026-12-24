/* Module 6: the walls. They are one mesh (tube.c), and light on them lies beside it, one value for each vertex, so that the
 * result is the original's: picture x (faded colour + light). Those that move are moved by the vertex shader. */
#include "view_local.h"

#include <string.h>

enum { RINGS = N2O_TUBE_VIEW + 1 + VIEW_BEHIND, SIDES = N2O_TUBE_SIDES };
#define LEAST 1.5f                          /* light too weak to be seen */

/* Light at ring r (0 = the first that is drawn, c->behind before the camera's own) and point i. */
static struct { float add[RINGS][SIDES][3], times[RINGS][SIDES][3]; int first; bool any[RINGS]; } light;

/* ---------------------------------------------------------------- light */

void n2o_light_begin(view_ctx *c)
{
    memset(light.add, 0, sizeof light.add);
    for (int r = 0; r < RINGS; r++) {
        light.any[r] = false;
        for (int i = 0; i < SIDES; i++)
            light.times[r][i][0] = light.times[r][i][1] = light.times[r][i][2] = 1.0f;
    }
    light.first = c->segment - c->behind;
}

typedef struct { int ring[2], side[2]; float share[2][2]; } spread;

/* Between two rings and two points, each gets its part. */
static spread spread_of(float ring, float column)
{
    const float fr = floorf(ring), fc = floorf(column), r = ring - fr, s = column - fc;
    const int k = (int)fr - light.first, i = (int)fc;
    return (spread){ { k, k + 1 }, { i & 15, (i + 1) & 15 }, { { (1.0f - r) * (1.0f - s), (1.0f - r) * s }, { r * (1.0f - s), r * s } } };
}

void n2o_light_add(float ring, float column, float r, float g, float b)
{
    const spread p = spread_of(ring, column);
    for (int k = 0; k < 2; k++) {
        if (p.ring[k] < 0 || p.ring[k] >= RINGS)
            continue;
        light.any[p.ring[k]] = true;
        for (int i = 0; i < 2; i++) {
            float *a = light.add[p.ring[k]][p.side[i]];
            a[0] += r * p.share[k][i];
            a[1] += g * p.share[k][i];
            a[2] += b * p.share[k][i];
        }
    }
}

void n2o_light_shade(float ring, float column, float r, float g, float b)
{
    const spread p = spread_of(ring, column);
    for (int k = 0; k < 2; k++) {
        if (p.ring[k] < 0 || p.ring[k] >= RINGS)
            continue;
        light.any[p.ring[k]] = true;
        for (int i = 0; i < 2; i++) {
            float *m = light.times[p.ring[k]][p.side[i]];
            m[0] *= 1.0f - (1.0f - r) * p.share[k][i];
            m[1] *= 1.0f - (1.0f - g) * p.share[k][i];
            m[2] *= 1.0f - (1.0f - b) * p.share[k][i];
        }
    }
}

void n2o_light_ring(float ring, float r, float g, float b)
{
    const float fr = floorf(ring), part[2] = { 1.0f - (ring - fr), ring - fr };
    for (int n = 0; n < 2; n++) {
        const int k = (int)fr - light.first + n;
        if (k < 0 || k >= RINGS)
            continue;
        light.any[k] = true;
        for (int i = 0; i < SIDES; i++) {
            light.add[k][i][0] += r * part[n];
            light.add[k][i][1] += g * part[n];
            light.add[k][i][2] += b * part[n];
        }
    }
}

float n2o_light_column(const view_ctx *c, float lane)
{
    const n2o_ring *r = &c->now->ring[0];
    int i = 0;
    while (i < 15 && (float)r->lane[i] < lane)
        i++;
    const float width = (float)r->lane_step[i];
    return (float)i - (width > 0.0f ? n2o_clamp(((float)r->lane[i] - lane) / width, 0.0f, 1.0f) : 0.0f);
}

/* ---------------------------------------------------------------- stripes that announce an insect, 800357E4, 80035978 */

enum { STRIPES = 8 };
static struct { uint8_t type, who; bool used; float lane, z; } stripes[STRIPES];

void n2o_stripes_reset(void) { memset(stripes, 0, sizeof stripes); }

void n2o_stripe_begin(int lane, int type, int who)
{
    int oldest = 0;
    for (int i = 0; i < STRIPES; i++) {
        if (!stripes[i].used) {
            oldest = i;
            break;
        }
        if (stripes[i].z > stripes[oldest].z)
            oldest = i;
    }
    stripes[oldest].used = true;
    stripes[oldest].type = (uint8_t)type;
    stripes[oldest].who = (uint8_t)who;
    stripes[oldest].lane = (float)(lane & 4095);
    stripes[oldest].z = 0.0f;
}

void n2o_stripes_step(void)
{
    for (int i = 0; i < STRIPES; i++) {
        stripes[i].z += 1.0f;
        stripes[i].used = stripes[i].used && stripes[i].z < 40.0f;
    }
}

static uint32_t stripe_color(int type)      /* 0xRRGGBB */
{
    switch (type) {
    case 0x09: return 0x787800; case 0x0A: return 0x9B1414; case 0x0B: return 0x149B14; case 0x0C: return 0x50A000;
    case 0x0D: case 0x0E: return 0x9B5528; case 0x0F: case 0x37: return 0x640A00; case 0x10: return 0x9B7300;
    case 0x11: return 0x2B2B9B; case 0x13: return 0x690000; case 0x14: return 0x8A0000; case 0x16: return 0x502814;
    case 0x17: return 0xB40000; case 0x19: return 0x0A8C0A; case 0x1A: return 0xFFFFFF; case 0x1B: case 0x1C: return 0x7C380C;
    case 0x2B: return 0x644646; case 0x2C: case 0x2D: return 0x466446; case 0x3C: return 0x9B9B9B;
    default: return 0;
    }
}

static void light_stripes(view_ctx *c)
{
    for (int i = 0; i < STRIPES; i++) {
        if (!stripes[i].used || (stripes[i].who < 2 && stripes[i].who != c->view && c->now->split))
            continue;
        const uint32_t color = stripe_color(stripes[i].type);
        const float r = (float)(color >> 16 & 255), g = (float)(color >> 8 & 255), b = (float)(color & 255);
        const float column = n2o_light_column(c, stripes[i].lane), head = (float)c->segment + stripes[i].z - 1.0f + c->t;
        for (int k = 0; k < 15; k++) {
            const float by = 1.0f - (float)k / 15.0f;
            n2o_light_add(head - (float)k, column, r * by, g * by, b * by);
        }
    }
}

/* 800355F0: all colours after an extra life. */
static void light_rainbow(float left)
{
    static const uint8_t k_color[16][3] = { { 0, 0, 0 }, { 16, 0, 0 }, { 32, 0, 0 }, { 48, 0, 0 }, { 64, 64, 0 }, { 128, 128, 0 }, { 128, 128, 64 },
                                            { 80, 128, 128 }, { 48, 64, 128 }, { 16, 0, 128 }, { 24, 0, 128 }, { 32, 0, 64 }, { 16, 0, 32 }, { 0, 48, 0 },
                                            { 0, 32, 0 }, { 0, 16, 0 } };       /* 8008F1A0 */
    const float by = left > 32.0f ? 1.0f : left / 32.0f, turn = left - floorf(left);
    for (int k = 0; k < RINGS; k++) {
        light.any[k] = true;
        for (int i = 0; i < SIDES; i++) {
            const uint8_t *a = k_color[(i + k + light.first + (int)left) & 15], *b = k_color[(i + k + light.first + (int)left + 1) & 15];
            for (int n = 0; n < 3; n++)
                light.add[k][i][n] += n2o_lerp((float)a[n], (float)b[n], turn) * by;
        }
    }
}

/* 8003573C: a ring of light comes toward the ship, less often the more eggs wait. Red on the second lap, else blue. */
static void light_pulse(view_ctx *c)
{
    const float round = (float)c->now->eggs_left * 8.0f + 24.0f, at = round - (c->clock - round * floorf(c->clock / round));
    if (at >= 24.0f)
        return;
    const float ring = (float)c->segment + c->fraction + at;
    const bool second = c->now->stage >= 15;
    n2o_light_ring(ring, second ? 100.0f : 0.0f, 0.0f, second ? 0.0f : 100.0f);
    n2o_light_ring(ring + 1.0f, second ? 50.0f : 0.0f, 0.0f, second ? 0.0f : 50.0f);
}

/* ---------------------------------------------------------------- panels made each frame */

static float faded_by(const view_ctx *c, float rings)
{
    const float a = c->fade[0] + c->fade[1] * rings, b = c->fade[2] + c->fade[3] * rings;
    return 1.0f - n2o_clamp(a > b ? a : b, 0.0f, 1.0f);
}

static void cut_outline(int s, const n2o_outline *o);
static void find_moves(int view, int s);

/* The original's walls run straight from point to point, and what stands on them must too. */
static void flatten(n2o_outline *o)
{
    for (int i = 0; n2o_the_art.look.walls && i < 16; i++) {
        n2o_edge *e = &o->edge[i];
        e->x[1] += e->x[2] + e->x[3];
        e->y[1] += e->y[2] + e->y[3];
        e->x[2] = e->x[3] = e->y[2] = e->y[3] = 0.0f;
    }
}

/* The outlines of this moment, between the two steps. */
void n2o_walls_prepare(view_ctx *c)
{
    const int mode = c->now->tube_mode;
    c->shapes_move = mode == N2O_TUBE_MORPH || mode == N2O_TUBE_BREATHE || mode == N2O_TUBE_SWING;
    if (!c->shapes_move)
        return;
    memcpy(c->moving_outline, n2o_the_art.tube.outline, sizeof c->moving_outline);
    const int s = mode == N2O_TUBE_MORPH ? 0 : 14;
    float shape[16][2];
    for (int i = 0; i < 16; i++)
        for (int n = 0; n < 2; n++)
            shape[i][n] = n2o_lerp((float)c->before->shape[s][i][n], (float)c->now->shape[s][i][n], c->t);
    n2o_outline_make(&c->moving_outline[s], (const float(*)[2])shape);
    flatten(&c->moving_outline[s]);
    cut_outline(s, &c->moving_outline[s]);
    find_moves(c->view, s);
}

/* 800407E8: the picture of a ring wobbles like a reflection, eight pixels at most. In a tube with a liquid floor only its
 * points 1 to 5 do. The vertex shader does the same (render.h, n2o_view.wave); this is for n2o_walls_by_cpu. */
static n2o_vec3 wobble(const view_ctx *c, n2o_vec3 p, float phase)
{
    const n2o_vec3 to = n2o_sub(p, c->eye);
    const float z = n2o_dot(to, c->fwd);
    if (z < 128.0f)
        return n2o_v3(0.0f, 0.0f, 0.0f);
    const float x = 184.0f + n2o_dot(to, c->right) / z * c->h, y = 130.0f - n2o_dot(to, c->up) / z * c->h;
    const float dx = 8.0f * n2o_fast_sin((y + phase) * 32.0f), dy = 8.0f * n2o_fast_cos((x + phase + 32.0f) * 32.0f);
    return n2o_add(n2o_scale(c->right, dx * z / c->h), n2o_scale(c->up, -dy * z / c->h));
}

/* ---- rows of points. A ring or the line half way to the next, cut into 32 places round the wall, is worked out once
 * and shared by all panels that touch it. */

enum { PLACES = 32 };
typedef struct { float at[PLACES + 1][3]; } point_row;                           /* the last is the first again */
typedef struct { uint8_t at[PLACES + 1][4]; } color_row;

static float cut_shape[16][PLACES][2];      /* the outlines at those places, x right and y down */

/* What the vertex shader needs of this moment, for each view; read until the end of the frame. */
enum { BENT_SEGMENTS = 40, BENT_ROWS = BENT_SEGMENTS * 2 + 1 + N2O_WALL_ROWS };
static float loaded_shape[PLACES][2];       /* the outline that moves, as it is in the mesh */
static n2o_vec3 moves[2][PLACES];           /* and how far it is from that */
static n2o_mat34 bent_rows[2][BENT_ROWS];
_Static_assert((int)PLACES == N2O_WALL_PLACES, "places round a ring");

static void cut_outline(int s, const n2o_outline *o)
{
    for (int i = 0; i < PLACES; i++)
        n2o_outline_at(o, i >> 1, i & 1 ? 0.5f : 0.0f, cut_shape[s][i]);
}

static void find_moves(int view, int s)
{
    for (int i = 0; i < PLACES; i++)
        moves[view][i] = n2o_v3(cut_shape[s][i][0] - loaded_shape[i][0], cut_shape[s][i][1] - loaded_shape[i][1], 0.0f);
}

/* Where the rings that swing are, and the lines half way between them: those in view. */
static void find_bent_rows(const view_ctx *c)
{
    const n2o_tube *t = &n2o_the_art.tube;
    const int behind = c->segment - c->behind, ahead = c->segment + N2O_TUBE_VIEW;
    const int first = behind > t->motion.bend_first ? behind : t->motion.bend_first, end = ahead < t->motion.bend_end ? ahead : t->motion.bend_end;
    for (int i = (first - t->motion.bend_first) * t->detail; first < end && i <= (end - t->motion.bend_first) * t->detail; i++) {
        const n2o_frame f = n2o_ctx_path(c, ((float)t->motion.bend_first + (float)i / (float)t->detail) * (float)N2O_SEGMENT);
        bent_rows[c->view][i] = n2o_mat_basis(f.right, f.up, f.fwd, f.pos);
    }
}

static void place_row(const n2o_level *l, int k, float half, const n2o_frame *f, float out[][3])
{
    const int next = k + 1 < l->segments ? k + 1 : 0;
    const float (*a)[2] = cut_shape[l->segment[k].shapes & 15], (*b)[2] = cut_shape[l->segment[next].shapes & 15];
    const float s0 = n2o_ring_scale(&l->segment[k]), scale = (s0 + (n2o_ring_scale(&l->segment[next]) - s0) * half);
    for (int i = 0; i < PLACES; i++) {
        const float x = (a[i][0] + (b[i][0] - a[i][0]) * half) * scale, y = (a[i][1] + (b[i][1] - a[i][1]) * half) * scale;
        out[i][0] = f->pos.x + f->right.x * x - f->up.x * y;
        out[i][1] = f->pos.y + f->right.y * x - f->up.y * y;
        out[i][2] = f->pos.z + f->right.z * x - f->up.z * y;
    }
}

/* After n2o_tube_build_detail. */
void n2o_walls_level(void)
{
    n2o_art *a = &n2o_the_art;
    for (int s = 0; s < 16; s++)
        flatten(&a->tube.outline[s]);
    for (int s = 0; s < 16; s++)
        cut_outline(s, &a->tube.outline[s]);
    const n2o_tube_motion *m = &a->tube.motion;
    if (m->shape >= 0)
        memcpy(loaded_shape, cut_shape[m->shape], sizeof loaded_shape);
}

/* Ring `ring`, counted on from the camera's lap, or half a segment past it. */
static void find_row(const view_ctx *c, int ring, int half, point_row *out)
{
    const n2o_level *l = &c->now->data->level;
    const n2o_frame f = n2o_ctx_path(c, ((float)ring + (float)half * 0.5f) * (float)N2O_SEGMENT);
    place_row(l, ring < l->segments ? ring : ring - l->segments, (float)half * 0.5f, &f, out->at);
    memcpy(out->at[PLACES], out->at[0], sizeof out->at[0]);
}

/* The wobble of 16 points, or the mean of two rings', added to a row. */
static void add_wave(point_row *row, const n2o_vec3 *a, const n2o_vec3 *b)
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

/* The colours of a ring with light. */
static void find_tint(const view_ctx *c, int r, int k, color_row *out)
{
    const n2o_panel *p = c->now->data->level.panel[k];
    /* rings behind the camera are as dark as its own */
    const float fade = faded_by(c, (float)(r > c->behind ? r - c->behind : 0) - c->fraction);
    for (int i = 0; i < SIDES; i++) {
        const float by = p[i].flags & N2O_PANEL_BRIGHT ? 1.0f : fade;
        for (int n = 0; n < 3; n++) {
            const float lit = (float)p[i].color[n] * by * light.times[r][i][n] + light.add[r][i][n];
            out->at[i * 2][n] = (uint8_t)(lit > 255.0f ? 255.0f : lit);
        }
    }
    memcpy(out->at[PLACES], out->at[0], 3);
    for (int i = 1; i < PLACES; i += 2)
        for (int n = 0; n < 3; n++)
            out->at[i][n] = (uint8_t)((out->at[i - 1][n] + out->at[i + 1][n]) >> 1);
}

static void mean_colors(const color_row *a, const color_row *b, color_row *out)
{
    for (int i = 0; i <= PLACES; i++)
        for (int n = 0; n < 3; n++)
            out->at[i][n] = (uint8_t)((a->at[i][n] + b->at[i][n]) >> 1);
}

/* Two tubes have tiles with holes, half of all texels: stars show through 12, the backdrop through bonus tube 18. (21 has a few
 * clear texels too, but also points that never darken, whose alpha is 0: it stays whole.) */
static bool holes(const n2o_game *g) { return g->data->level.number == 12 || g->data->level.number == 18; }

/* Panel i of segment k, cut `n` x n, out of n + 1 rows of points and colours. */
static void make_panel(const view_ctx *c, int k, int i, const point_row *const rows[3], const color_row *const colors[3], int n)
{
    const n2o_panel *panel = &c->now->data->level.panel[k][i];
    const n2o_image_ref *ref = &n2o_the_art.wall[n2o_tile_now(panel->tile, c->now->tile_phase)];
    n2o_vertex *v = n2o_shape_grid(n, ref->texture < ART_TEXTURES ? n2o_the_art.texture[ref->texture] : 0, holes(c->now) ? N2O_BLEND_CUTOUT : N2O_BLEND_OPAQUE);
    if (!v)
        return;
    const int apart = n == 2 ? 1 : 2;
    const float u0 = panel->flip & 1 ? ref->u1 : ref->u0, u1 = panel->flip & 1 ? ref->u0 : ref->u1;
    const float v0 = panel->flip & 2 ? ref->v1 : ref->v0, v1 = panel->flip & 2 ? ref->v0 : ref->v1;
    const float us[3] = { u0, n == 2 ? (u0 + u1) * 0.5f : u1, u1 }, vs[3] = { v0, n == 2 ? (v0 + v1) * 0.5f : v1, v1 };
    for (int row = 0; row <= n; row++)
        for (int column = 0; column <= n; column++, v++) {
            const float *p = rows[row]->at[i * 2 + column * apart];
            const uint8_t *q = colors[row]->at[i * 2 + column * apart];
            v->pos[0] = p[0];
            v->pos[1] = p[1];
            v->pos[2] = p[2];
            v->uv[0] = us[column];
            v->uv[1] = vs[row];
            v->color[0] = q[0];
            v->color[1] = q[1];
            v->color[2] = q[2];
            v->color[3] = 128;
            v->normal[0] = v->normal[1] = v->normal[2] = v->normal[3] = 0;
        }
}

static void find_waves(const view_ctx *c, float phase, n2o_vec3 out[RINGS][SIDES])
{
    const n2o_game *g = c->now;
    const bool floor_only = g->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    for (int r = 0; r < RINGS; r++) {
        point_row row;
        find_row(c, light.first + r, 0, &row);
        for (int i = 0; i < SIDES; i++)
            out[r][i] = floor_only && (i < 1 || i > 5) ? n2o_v3(0.0f, 0.0f, 0.0f)
                      : wobble(c, n2o_v3(row.at[i * 2][0], row.at[i * 2][1], row.at[i * 2][2]), phase);
    }
}

static void add_fine_wave(const view_ctx *c, float phase, point_row *row)
{
    const bool floor_only = c->now->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    for (int i = 0; i <= PLACES; i++) {
        float *p = row->at[i];
        const int a = i >> 1 & 15, b = (i + 1) >> 1 & 15;
        const float by = floor_only ? ((a >= 1 && a <= 5 ? 0.5f : 0.0f) + (b >= 1 && b <= 5 ? 0.5f : 0.0f)) : 1.0f;
        const n2o_vec3 w = n2o_scale(wobble(c, n2o_v3(p[0], p[1], p[2]), phase), by);
        p[0] += w.x;
        p[1] += w.y;
        p[2] += w.z;
    }
}

/* n2o_walls_by_cpu: every panel anew, whole. */
static void make_rows(view_ctx *c)
{
    const n2o_game *g = c->now;
    const int cut = n2o_the_art.tube.detail > 2 ? 2 : n2o_the_art.tube.detail;
    const bool water = g->tube_mode == N2O_TUBE_WATER || g->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    const bool fine = water && n2o_walls_by_cpu == 2, shared = water && !fine;
    const float phase = n2o_mix16(c->before->play_steps, g->play_steps, c->t, 4);
    static n2o_vec3 waves[RINGS][SIDES];
    static point_row points[3];
    static color_row tints[2], between;
    if (shared)
        find_waves(c, phase, waves);
    for (int r = 0; r < N2O_TUBE_VIEW + c->behind; r++) {
        const int k = (light.first + r) % g->segments;
        if (r) {
            points[0] = points[cut];
            tints[0] = tints[1];
        }
        for (int i = r ? 1 : 0; i <= cut; i++) {
            const bool half = i == 1 && cut == 2;
            find_row(c, light.first + r + (i == cut), half, &points[i]);
            if (shared)
                add_wave(&points[i], waves[r + (i == cut)], half ? waves[r + 1] : NULL);
            else if (fine)
                add_fine_wave(c, phase, &points[i]);
        }
        if (!r)
            find_tint(c, r, k, &tints[0]);
        find_tint(c, r + 1, (k + 1) % g->segments, &tints[1]);
        mean_colors(&tints[0], &tints[1], &between);
        const point_row *const rows[3] = { &points[0], &points[1], &points[2] };
        const color_row *const colors[3] = { &tints[0], cut == 2 ? &between : &tints[1], &tints[1] };
        for (int i = 0; i < SIDES; i++)
            if (!(g->data->level.panel[k][i].flags & N2O_PANEL_OPEN))
                make_panel(c, k, i, rows, colors, cut);
    }
}

/* ---- light beside the mesh: how much brighter or darker each vertex of a lit panel is, beside its mesh */

typedef struct { int16_t at[PLACES + 2][4]; } glow_row;     /* N2O_LIGHT_ONE is 255. Round the wall, then the first again */

/* Returns bit i for a lit point i; bit 16 is point 0 again. */
static uint32_t find_glow(const view_ctx *c, int r, int k, glow_row *out)
{
    const n2o_panel *p = c->now->data->level.panel[k];
    const float fade = faded_by(c, (float)(r > c->behind ? r - c->behind : 0) - c->fraction);
    uint32_t lit = 0;
    for (int i = 0; i < SIDES; i++) {
        const float *add = light.add[r][i], *times = light.times[r][i], by = p[i].flags & N2O_PANEL_BRIGHT ? 1.0f : fade;
        int16_t *to = out->at[2 * i];
        to[0] = to[1] = to[2] = to[3] = 0;
        if (add[0] == 0.0f && add[1] == 0.0f && add[2] == 0.0f && times[0] == 1.0f && times[1] == 1.0f && times[2] == 1.0f)
            continue;
        for (int n = 0; n < 3; n++) {
            const float base = (float)p[i].color[n] * by, now = base * times[n] + add[n], more = (now > 255.0f ? 255.0f : now) - base;
            if (more > LEAST || more < -LEAST) {
                to[n] = (int16_t)(more * (N2O_LIGHT_ONE / 255.0f));
                lit |= 1u << i;
            }
        }
    }
    lit |= (lit & 1u) << SIDES;
    memcpy(out->at[PLACES], out->at[0], sizeof out->at[0]);
    for (int i = 0; i < SIDES; i++)
        for (int n = 0; n < 4; n++)
            out->at[2 * i + 1][n] = (int16_t)((out->at[2 * i][n] + out->at[2 * i + 2][n]) >> 1);
    return lit;
}

/* Between four corners, however finely the panel is cut. */
static void light_panel(int detail, const int16_t a[4], const int16_t b[4], const int16_t c[4], const int16_t d[4], int16_t (*to)[4])
{
    const float step = 1.0f / (float)detail;
    for (int row = 0; row <= detail; row++)
        for (int column = 0; column <= detail; column++, to++)
            for (int n = 0; n < 4; n++) {
                const float u = (float)column * step, v = (float)row * step;
                to[0][n] = (int16_t)n2o_lerp(n2o_lerp((float)a[n], (float)b[n], u), n2o_lerp((float)c[n], (float)d[n], u), v);
            }
}

static void light_mesh(const view_ctx *c)
{
    const n2o_tube *t = &n2o_the_art.tube;
    static glow_row rows[2];
    static const glow_row k_none;
    const glow_row *near_row = &k_none;
    uint32_t near_lit = 0;
    int next = 0;
    for (int r = 0; r <= N2O_TUBE_VIEW + c->behind; r++) {
        const int k = (light.first + r) % c->now->segments;
        const glow_row *far_row = &k_none;
        uint32_t far_lit = 0;
        if (light.any[r] && (far_lit = find_glow(c, r, k, &rows[next])) != 0) {
            far_row = &rows[next];
            next ^= 1;
        }
        const uint32_t lit = near_lit | far_lit;
        const int before = (k ? k : c->now->segments) - 1;                      /* the panels before ring k */
        const uint16_t *first = t->vertex[before];
        for (int i = 0; r && lit && i < SIDES; i++) {
            if (!(lit >> i & 3u) || first[i] == N2O_TUBE_NO_VERTEX)
                continue;
            int16_t (*to)[4] = rd_mesh_light(t->mesh[t->mesh_of[before]], c->view, first[i], (uint32_t)((t->detail + 1) * (t->detail + 1)));
            if (!to)
                return;
            if (t->detail > 2) {
                light_panel(t->detail, near_row->at[2 * i], near_row->at[2 * i + 2], far_row->at[2 * i], far_row->at[2 * i + 2], to);
                continue;
            }
            const int apart = 2 / t->detail;
            const int16_t (*a)[4] = &near_row->at[2 * i], (*b)[4] = &far_row->at[2 * i];
            for (int j = 0; j <= t->detail; j++, a += apart, b += apart, to++) {
                memcpy(to[0], a[0], sizeof to[0]);
                memcpy(to[(t->detail + 1) * t->detail], b[0], sizeof to[0]);
                for (int n = 0; n < 4 && t->detail == 2; n++)
                    to[3][n] = (int16_t)((a[0][n] + b[0][n]) >> 1);
            }
        }
        near_row = far_row;
        near_lit = far_lit;
    }
}

/* 800440DC: while the ship flies in, the walls are there only up to a ring that moves away by 5 / 16 a step; what lies beyond is
 * still the drawing of the page before (menu_level.c). At most 21 rings of 192 vertices, which leaves room for the ships. */
static int rings_there(const n2o_game *g)
{
    const int most = g->state == N2O_STATE_MENU && g->entry ? 3 + (g->entry >> 4) : N2O_TUBE_VIEW;
    return most < N2O_TUBE_VIEW ? most : N2O_TUBE_VIEW;
}

static void draw_wires(view_ctx *c, int from)
{
    enum { WIRE_LAST = 22 };
    const n2o_level *l = &c->now->data->level;
    n2o_vec3 ring[2][SIDES];
    point_row row;
    for (int r = from; r <= WIRE_LAST; r++) {
        find_row(c, c->segment + r, 0, &row);
        for (int i = 0; i < SIDES; i++)
            ring[r & 1][i] = n2o_v3(row.at[2 * i][0], row.at[2 * i][1], row.at[2 * i][2]);
        if (r == from)
            continue;
        const int k = (c->segment + r - 1) % l->segments;
        n2o_vertex made[SIDES * 12];
        const float tone = 1.6f * n2o_wire_tone(384.0f, (float)(r - 1) - c->fraction - 3.0f);     /* 800449D8; brighter, for the glow of the backdrop that lay behind it */
        const int count = n2o_wire_ring(made, ring[~r & 1], ring[r & 1], l->panel[k], k, l->reversed, tone, c->eye, 0.5f / c->h);
        n2o_vertex *to = count ? n2o_shape_quads(count / 4, 0, N2O_BLEND_ADD) : NULL;
        if (to)
            memcpy(to, made, (size_t)count * sizeof *to);
    }
}

void n2o_draw_walls(view_ctx *c)
{
    const n2o_game *g = c->now;
    const int there = rings_there(g);
    if (there < N2O_TUBE_VIEW && !g->bonus)
        draw_wires(c, there);
    n2o_light_effects(c);
    light_stripes(c);
    if (g->life_flash[c->view])
        light_rainbow((float)g->life_flash[c->view] + 1.0f - c->t);
    light_pulse(c);
    n2o_shapes_walls();
    if (n2o_the_art.tube.motion.lit)
        light_mesh(c);
    else
        make_rows(c);

    n2o_tube_place place = { .origin = c->origin, .view = c->view, .outline = c->shapes_move && !n2o_the_art.tube.motion.skip ? moves[c->view] : NULL };
    n2o_mat34 bent;
    if (g->tube_mode == N2O_TUBE_SWING) {
        bent = g->swing_after;
        for (int i = 0; i < 3 && c->t < 1.0f; i++)
            for (int j = 0; j < 4; j++)
                bent.m[i][j] = n2o_lerp(c->before->swing_after.m[i][j], bent.m[i][j], c->t);
        place.bent = &bent;
        place.bent_from = n2o_the_art.tube.motion.bend_end;
        if (!n2o_the_art.tube.motion.skip) {
            find_bent_rows(c);
            place.rows = bent_rows[c->view];
        }
    }
    n2o_scene *s = c->out;
    const uint32_t used = c->first + s->world_count[c->view], most = g->split && !c->view ? N2O_SCENE_DRAWS / 2 : N2O_SCENE_DRAWS;
    s->world_count[c->view] += n2o_tube_draws_at(&n2o_the_art.tube, &place, c->segment - c->behind, (float)c->behind + c->fraction,
        there + c->behind, g->tile_phase, &s->world[used], used < most ? most - used : 0);
    if (holes(g))
        for (uint32_t i = used - c->first; i < s->world_count[c->view]; i++)
            s->world[c->first + i].blend = N2O_BLEND_CUTOUT;
}
