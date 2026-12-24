#include "n2o/tube.h"
#include "n2o/game/path.h"

#include <stdlib.h>
#include <string.h>

/* ---- the rounded outline ---- */

typedef struct { float x, y; } vec2;

static vec2 unit(vec2 v)
{
    const float length = sqrtf(v.x * v.x + v.y * v.y);
    return length > 0.0f ? (vec2){ v.x / length, v.y / length } : (vec2){ 0.0f, 0.0f };
}

void n2o_outline_make(n2o_outline* out, const float shape[16][2])
{
    vec2 along[16], tangent[16][2];                  /* of edge i; at point i, arriving and leaving */
    float length[16];
    for (int i = 0; i < 16; i++) {
        const int j = (i + 1) & 15;
        const vec2 d = { shape[j][0] - shape[i][0], shape[j][1] - shape[i][1] };
        length[i] = sqrtf(d.x * d.x + d.y * d.y);
        along[i] = unit(d);
    }
    for (int i = 0; i < 16; i++) {
        const vec2 in = along[(i + 15) & 15], leave = along[i];
        const bool smooth = in.x * leave.x + in.y * leave.y > N2O_OUTLINE_CORNER;
        const vec2 middle = unit((vec2){ in.x + leave.x, in.y + leave.y });
        tangent[i][0] = smooth ? middle : in;
        tangent[i][1] = smooth ? middle : leave;
    }
    for (int i = 0; i < 16; i++) {
        const int j = (i + 1) & 15;
        const float l = length[i];
        const vec2 m0 = tangent[i][1], m1 = tangent[j][0];
        const float d[2] = { shape[j][0] - shape[i][0], shape[j][1] - shape[i][1] };
        n2o_edge* e = &out->edge[i];
        e->x[0] = shape[i][0];
        e->y[0] = shape[i][1];
        e->x[1] = m0.x * l;
        e->y[1] = m0.y * l;
        e->x[2] = 3.0f * d[0] - (2.0f * m0.x + m1.x) * l;
        e->y[2] = 3.0f * d[1] - (2.0f * m0.y + m1.y) * l;
        e->x[3] = (m0.x + m1.x) * l - 2.0f * d[0];
        e->y[3] = (m0.y + m1.y) * l - 2.0f * d[1];
    }
}

/* ---- building ---- */

/* An animated tile's four pictures take turns. They fill the same rectangle of four textures, so only the texture
 * changes; a group that does not is left still. */
void n2o_tile_textures(n2o_texture out[4], const n2o_image_ref* walls, int tile, const n2o_texture* handles)
{
    const n2o_image_ref* own = &walls[tile];
    for (int phase = 0; phase < 4; phase++) {
        const n2o_image_ref* ref = &walls[n2o_tile_now(tile, phase)];
        if (ref->texture == N2O_NO_TEXTURE || memcmp(&ref->u0, &own->u0, 4 * sizeof ref->u0) != 0)
            ref = own;
        out[phase] = ref->texture == N2O_NO_TEXTURE ? 0 : handles[ref->texture];
    }
}

/* What a build works with; one panel after another is appended to the open mesh. */
typedef struct {
    n2o_tube* tube;
    const n2o_image_ref* walls;
    n2o_vertex* vertices;
    uint16_t* indices;
    uint32_t nv, ni, max_vertices;
    int meshes;
} builder;

static bool close_mesh(builder* b)
{
    if (!b->ni)
        return true;
    if (b->meshes == N2O_TUBE_MAX_MESHES)
        return false;
    const n2o_mesh mesh = rd_mesh_create(b->vertices, b->nv, b->indices, b->ni);
    b->tube->mesh[b->meshes++] = mesh;
    b->nv = b->ni = 0;
    return mesh != 0;
}

/* The frame `step` of `detail` parts of the way from ring k to the next; exactly the ring's own at both ends, so that
 * neighbouring segments share their edges. */
static n2o_frame row_frame(const n2o_level* l, int k, int step, int detail)
{
    return step == detail ? l->frame[k + 1] : step == 0 ? l->frame[k] : n2o_level_frame(l, k, (float)step / (float)detail);
}

static float mix(float a, float b, float t) { return t <= 0.0f ? a : t >= 1.0f ? b : a + (b - a) * t; }

static void add_panel(builder* b, int k, int i, n2o_vec3 origin, const n2o_frame* frames)
{
    const n2o_level* l = b->tube->level;
    const int detail = b->tube->detail, j = (i + 1) % N2O_TUBE_SIDES, next = (k + 1) % l->segments;
    const n2o_panel* panel = &l->panel[k][i];
    const n2o_image_ref* ref = &b->walls[panel->tile];
    const n2o_outline* here = &b->tube->outline[l->segment[k].shapes & 15];
    const n2o_outline* there = &b->tube->outline[l->segment[next].shapes & 15];
    const uint8_t* color[4] = { l->panel[k][i].color, l->panel[k][j].color, l->panel[next][i].color, l->panel[next][j].color };
    const float scale[2] = { n2o_ring_scale(&l->segment[k]), n2o_ring_scale(&l->segment[next]) };
    const int flip = panel->flip & 3;                /* mirrors: bit 0 left-right, bit 1 near-far */
    const uint32_t base = b->nv;
    for (int r = 0; r <= detail; r++) {
        const float v = (float)r / (float)detail, s = mix(scale[0], scale[1], v);
        const n2o_frame* f = &frames[r];
        for (int c = 0; c <= detail; c++) {
            const float u = (float)c / (float)detail;
            /* The last column is the next edge's first, to the bit. */
            const int edge = c == detail ? j : i;
            const float along = c == detail ? 0.0f : u;
            float p[2], q[2];
            n2o_outline_at(here, edge, along, p);
            n2o_outline_at(there, edge, along, q);
            const float x = mix(p[0], q[0], v) * s, y = mix(p[1], q[1], v) * s;
            n2o_vertex* out = &b->vertices[b->nv++];
            const n2o_vec3 at = n2o_sub(n2o_add(f->pos, n2o_sub(n2o_scale(f->right, x), n2o_scale(f->up, y))), origin);
            out->pos[0] = at.x; out->pos[1] = at.y; out->pos[2] = at.z;
            out->uv[0] = mix(ref->u0, ref->u1, flip & 1 ? 1.0f - u : u);
            out->uv[1] = mix(ref->v0, ref->v1, flip & 2 ? 1.0f - v : v);
            for (int n = 0; n < 3; n++)
                out->color[n] = (uint8_t)(mix(mix((float)color[0][n], (float)color[1][n], u),
                                              mix((float)color[2][n], (float)color[3][n], u), v) + 0.5f);
            out->color[3] = 128;
            const int ring = r == detail ? k + 1 : k;
            out->normal[0] = (int8_t)(ring & 127);
            out->normal[1] = (int8_t)(ring >> 7);
            out->normal[2] = (int8_t)(r == detail ? 0 : (r * 127) / detail);
            out->normal[3] = 0;
        }
    }
    const uint32_t row = (uint32_t)detail + 1;
    for (uint32_t r = 0; r < (uint32_t)detail; r++)
        for (uint32_t c = 0; c < (uint32_t)detail; c++) {
            const uint32_t a = base + r * row + c;
            const uint32_t quad[6] = { a, a + 1, a + row + 1, a, a + row + 1, a + row };
            for (int n = 0; n < 6; n++)
                b->indices[b->ni++] = (uint16_t)quad[n];
        }
}

/* All panels of one tile within a chunk, in the order of their rings. */
static bool add_range(builder* b, int chunk, int count, int tile, bool bright, const uint8_t* skip, const n2o_texture* handles,
                      const n2o_frame (*frames)[N2O_TUBE_MAX_DETAIL + 1])
{
    n2o_tube* t = b->tube;
    if (t->range_count == N2O_TUBE_MAX_RANGES)
        return false;
    n2o_tube_range* range = &t->range[t->range_count];
    const uint32_t start = b->ni;
    for (int r = 0; r <= N2O_TUBE_CHUNK; r++) {
        range->row[r] = b->ni;
        if (r >= count)
            continue;
        const int k = chunk * N2O_TUBE_CHUNK + r;
        if (skip && skip[k])
            continue;
        for (int i = 0; i < N2O_TUBE_SIDES; i++) {
            const n2o_panel* p = &t->level->panel[k][i];
            if (p->tile == tile && !(p->flags & N2O_PANEL_OPEN) && ((p->flags & N2O_PANEL_BRIGHT) != 0) == bright)
                add_panel(b, k, i, t->origin[chunk], frames[r]);
        }
    }
    if (b->ni == start)
        return true;
    range->chunk = (uint16_t)chunk;
    range->mesh = (uint8_t)b->meshes;
    range->bright = bright;
    range->count = b->ni - start;
    n2o_tile_textures(range->texture, b->walls, tile, handles);
    t->range_count++;
    return true;
}

static bool add_chunk(builder* b, int chunk, const uint8_t* skip, const n2o_texture* handles)
{
    n2o_tube* t = b->tube;
    const n2o_level* l = t->level;
    const int first = chunk * N2O_TUBE_CHUNK, left = l->segments - first, count = left < N2O_TUBE_CHUNK ? left : N2O_TUBE_CHUNK;
    n2o_frame frames[N2O_TUBE_CHUNK][N2O_TUBE_MAX_DETAIL + 1];
    for (int r = 0; r < count; r++)
        for (int s = 0; s <= t->detail; s++)
            frames[r][s] = row_frame(l, first + r, s, t->detail);
    t->origin[chunk] = l->frame[first].pos;
    bool done[2][N2O_TUBE_TILES] = { { false } };    /* fading, bright */
    for (int p = 0; p < count * N2O_TUBE_SIDES; p++) {
        const n2o_panel* panel = &l->panel[first + p / N2O_TUBE_SIDES][p % N2O_TUBE_SIDES];
        const bool bright = (panel->flags & N2O_PANEL_BRIGHT) != 0;
        if (done[bright][panel->tile])
            continue;
        done[bright][panel->tile] = true;
        if (!add_range(b, chunk, count, panel->tile, bright, skip, handles, (const n2o_frame(*)[N2O_TUBE_MAX_DETAIL + 1])frames))
            return false;
    }
    return true;
}

bool n2o_tube_build_detail(n2o_tube* tube, const n2o_level* level, const n2o_image_ref walls[N2O_TUBE_TILES],
                           const n2o_texture* handles, int detail, const uint8_t* skip)
{
    memset(tube, 0, sizeof *tube);
    tube->level = level;
    tube->detail = detail < 1 ? 1 : detail > N2O_TUBE_MAX_DETAIL ? N2O_TUBE_MAX_DETAIL : detail;
    for (int s = 0; s < 16; s++) {
        float shape[16][2];
        for (int i = 0; i < 16; i++)
            for (int n = 0; n < 2; n++)
                shape[i][n] = (float)level->shape[s][i][n];
        n2o_outline_make(&tube->outline[s], (const float(*)[2])shape);
    }
    const uint32_t d = (uint32_t)tube->detail, corners = (d + 1) * (d + 1);
    const uint32_t panels = (uint32_t)level->segments * N2O_TUBE_SIDES, chunk = N2O_TUBE_CHUNK * N2O_TUBE_SIDES;
    /* As many whole chunks to a mesh as 16-bit indices reach. */
    const uint32_t reach = 65536u / (chunk * corners) * chunk, most = panels < reach ? panels : reach;
    builder b = { .tube = tube, .walls = walls, .max_vertices = most * corners };
    b.vertices = malloc(b.max_vertices * sizeof *b.vertices);
    b.indices = malloc(most * d * d * 6 * sizeof *b.indices);
    bool ok = b.vertices && b.indices;
    for (int c = 0; ok && c * N2O_TUBE_CHUNK < level->segments; c++) {
        const int left = level->segments - c * N2O_TUBE_CHUNK;
        const uint32_t need = (uint32_t)(left < N2O_TUBE_CHUNK ? left : N2O_TUBE_CHUNK) * N2O_TUBE_SIDES * corners;
        if (b.nv + need > b.max_vertices)
            ok = close_mesh(&b);
        ok = ok && add_chunk(&b, c, skip, handles);
    }
    ok = ok && close_mesh(&b);
    free(b.vertices);
    free(b.indices);
    return ok;
}

bool n2o_tube_build(n2o_tube* tube, const n2o_level* level, const n2o_image_ref walls[N2O_TUBE_TILES],
                    const n2o_texture* handles)
{
    return n2o_tube_build_detail(tube, level, walls, handles, 1, NULL);
}

void n2o_tube_free(n2o_tube* tube)
{
    for (int i = 0; i < N2O_TUBE_MAX_MESHES; i++)
        if (tube->mesh[i])
            rd_mesh_destroy(tube->mesh[i]);
    memset(tube, 0, sizeof *tube);
}

/* ---- drawing ---- */

/* `m` after moving by `first`, then moved by -origin. */
static n2o_mat34 placed(const n2o_mat34* m, n2o_vec3 first, n2o_vec3 origin)
{
    n2o_mat34 out = *m;
    const n2o_vec3 at = n2o_sub(n2o_mat_point(m, first), origin);
    out.m[0][3] = at.x;
    out.m[1][3] = at.y;
    out.m[2][3] = at.z;
    return out;
}

uint32_t n2o_tube_draws_at(const n2o_tube* tube, const n2o_tube_place* place, int segment, float fraction, int ahead,
                           int tile_phase, n2o_draw* out, uint32_t max)
{
    const n2o_mat34 lap[2] = { n2o_mat_identity(), tube->level->lap };
    uint32_t n = 0;
    for (int pass = 0; pass < 2; pass++) {
        const int shift = pass * tube->level->segments, from = segment - shift, to = from + ahead;
        n2o_mat34 bent = lap[pass];
        if (place->bent)                             /* the whole next lap hangs on the bent end of this one */
            bent = n2o_mat_mul(place->bent, &lap[pass]);
        for (int r = 0; r < tube->range_count && n < max; r++) {
            const n2o_tube_range* range = &tube->range[r];
            const int start = range->chunk * N2O_TUBE_CHUNK;
            if (start + N2O_TUBE_CHUNK <= from || start >= to)
                continue;
            const int first = from > start ? from - start : 0, end = to < start + N2O_TUBE_CHUNK ? to - start : N2O_TUBE_CHUNK;
            /* A chunk may be bent only from some ring on; then it takes two draws. */
            int cut = !place->bent ? end : pass ? first : place->bent_from - start;
            cut = cut < first ? first : cut > end ? end : cut;
            const int part[3] = { first, cut, end };
            for (int side = 0; side < 2 && n < max; side++) {
                const uint32_t count = range->row[part[side + 1]] - range->row[part[side]];
                if (!count)
                    continue;
                out[n++] = (n2o_draw){
                    .mesh = tube->mesh[range->mesh], .texture = range->texture[tile_phase & 3],
                    .first_index = range->row[part[side]], .index_count = count, .blend = N2O_BLEND_OPAQUE,
                    .flags = range->bright ? N2O_DRAW_TWO_SIDED : N2O_DRAW_FADE_TUBE | N2O_DRAW_TWO_SIDED,
                    .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .path = -((float)from + fraction),
                    .model = placed(side ? &bent : &lap[pass], tube->origin[range->chunk], place->origin),
                };
            }
        }
    }
    return n;
}

uint32_t n2o_tube_draws(const n2o_tube* tube, int segment, float fraction, int ahead, int tile_phase, n2o_draw* out,
                        uint32_t max)
{
    const n2o_tube_place still = { { 0.0f, 0.0f, 0.0f }, 0, NULL };
    return n2o_tube_draws_at(tube, &still, segment, fraction, ahead, tile_phase, out, max);
}
