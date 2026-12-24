/* Module 6: models, pictures and the tube of a level, from the pack to the renderer. */
#include "n2o/platform.h"
#include "view_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACK_FILE "n2o.pak"

n2o_art n2o_the_art;
int n2o_wall_detail;

static n2o_texture load_texture(const n2o_pack *pack, int number, bool repeat)
{
    char name[24];
    snprintf(name, sizeof name, "tex/%03d", number);
    const n2o_pack_entry *e = n2o_pack_entry_of(pack, name);
    void *blob = e ? malloc(e->size) : NULL;
    const n2o_texture texture = blob && plat_read_range(PACK_FILE, e->offset, blob, e->size)
                              ? rd_texture_create(blob, e->size, repeat) : 0;
    free(blob);
    if (!texture)
        plat_log("texture %s missing", name);
    return texture;
}

/* ---------------------------------------------------------------- models */

/* A sprite of the original: a rectangle in the model's xy plane, four corners after another. */
static bool is_sprite(const art_model *m, const n2o_model_range *r)
{
    if (r->image == N2O_NO_TEXTURE || r->blend < N2O_BLEND_MIX || (r->flags & N2O_DRAW_LIT) || !(r->flags & N2O_DRAW_TWO_SIDED) ||
        r->index_count % 6)
        return false;
    for (uint32_t i = 0; i < r->index_count; i += 6) {
        const n2o_vertex *v = &m->vertices[m->indices[r->first_index + i]];
        for (int k = 1; k < 6; k++) {
            const n2o_vertex *w = &m->vertices[m->indices[r->first_index + i + (uint32_t)k]];
            if (w->pos[2] != v->pos[2] || (w->pos[0] != v->pos[0] && w->pos[1] != v->pos[1] && k == 1))
                return false;
        }
    }
    return true;
}

/* The models of SHIP.TMD that hold sprites (packet 0xA4). */
static bool may_have_sprites(int model)
{
    static const uint8_t k_models[] = { 0x01, 0x07, 0x1A, 0x22, 0x3B, 0x45, 0x51, 0x58, 0x64, 0x90, 0x91 };
    return memchr(k_models, model, sizeof k_models) != NULL;
}

/* The converter wrote a line as two crossed ribbons, 1.2% of the model's radius wide (tools/assets/n2o_model.py). Finds
 * their middle lines again. */
static bool ribbon(const art_model *m, uint32_t at, art_line *out)
{
    const uint16_t *i = &m->indices[at];
    if (i[1] != i[3] || i[2] != i[5])
        return false;
    const n2o_vertex *v[4] = { &m->vertices[i[0]], &m->vertices[i[1]], &m->vertices[i[2]], &m->vertices[i[4]] };
    n2o_vec3 p[4];
    for (int k = 0; k < 4; k++) {
        if (v[k]->normal[0] || v[k]->normal[1] || v[k]->normal[2])
            return false;
        p[k] = n2o_v3(v[k]->pos[0], v[k]->pos[1], v[k]->pos[2]);
    }
    const n2o_vec3 s = n2o_sub(p[1], p[0]), e = n2o_sub(p[3], p[2]), apart = n2o_sub(s, e);
    const float width = sqrtf(n2o_dot(s, s)), most = m->radius * 0.012f;
    if (width < most * 0.9f || width > most * 1.1f || n2o_dot(apart, apart) > 0.01f * width * width)
        return false;
    out->a = n2o_scale(n2o_add(p[0], p[1]), 0.5f);
    out->b = n2o_scale(n2o_add(p[2], p[3]), 0.5f);
    out->ca = (uint32_t)v[0]->color[0] | (uint32_t)v[0]->color[1] << 8 | (uint32_t)v[0]->color[2] << 16;
    out->cb = (uint32_t)v[2]->color[0] | (uint32_t)v[2]->color[1] << 8 | (uint32_t)v[2]->color[2] << 16;
    out->group_a = m->group ? m->group[i[0]] : 0;
    out->group_b = m->group ? m->group[i[2]] : 0;
    return true;
}

static void find_lines(art_model *m)
{
    int most = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t r = 0; r < m->range_count; r++) {
            const n2o_model_range *range = &m->ranges[r];
            if (range->image != N2O_NO_TEXTURE || (range->flags & N2O_DRAW_LIT))
                continue;
            for (uint32_t i = range->first_index; i + 6 <= range->first_index + range->index_count; i += 3) {
                art_line line = { .blend = range->blend, .fades = (range->flags & N2O_DRAW_FADE) != 0 };
                if (!ribbon(m, i, &line))
                    continue;
                i += 3;
                if (!pass) {
                    most++;
                    continue;
                }
                const art_line *last = m->line_count ? &m->lines[m->line_count - 1] : NULL;     /* the crossing ribbon */
                const n2o_vec3 d = last ? n2o_sub(last->a, line.a) : line.a, e = last ? n2o_sub(last->b, line.b) : line.b;
                if (!last || n2o_dot(d, d) + n2o_dot(e, e) > 0.05f)
                    m->lines[m->line_count++] = line;
            }
        }
        if (!most || (!pass && !(m->lines = malloc((size_t)most * sizeof *m->lines))))
            return;
    }
}

static void load_model(n2o_art *a, int number)
{
    char name[24];
    uint32_t size;
    art_model *m = &a->model[number];
    snprintf(name, sizeof name, "model/%03d", number);
    const n2o_model_header *h = n2o_pack_find(a->pack, name, &size);
    if (!h || size < sizeof *h || !h->vertex_count || !h->index_count)
        return;
    m->ranges = (const n2o_model_range *)(h + 1);
    m->vertices = (const n2o_vertex *)(m->ranges + h->range_count);
    m->indices = (const uint16_t *)(m->vertices + h->vertex_count);
    m->vertex_count = (uint16_t)h->vertex_count;
    m->range_count = (uint16_t)h->range_count;
    m->index_count = h->index_count;
    m->radius = h->radius;
    m->mesh = rd_mesh_create(m->vertices, h->vertex_count, m->indices, h->index_count);
    for (uint32_t r = 0; may_have_sprites(number) && r < h->range_count && r < 32; r++)
        if (is_sprite(m, &m->ranges[r]))
            m->sprites |= 1u << r;
    uint8_t *group = calloc(h->vertex_count, 1);
    if (group && n2o_anim_groups(number, m->vertices, h->vertex_count, group))
        m->group = group;
    else
        free(group);
    find_lines(m);
}

bool n2o_art_load(const n2o_pack *pack)
{
    n2o_art *a = &n2o_the_art;
    uint32_t size;
    memset(a, 0, sizeof *a);
    a->pack = pack;
    a->image = n2o_pack_find(pack, "images", &size);
    if (!a->image)
        return false;
    a->image_count = (int)(size / sizeof *a->image);
    for (int i = 0; i < a->image_count; i++) {
        const int id = a->image[i].texture;
        if (id < ART_TEXTURES && !a->texture[id])
            a->texture[id] = load_texture(pack, id, false);
    }
    for (int i = 0; i < ART_MODELS; i++)
        load_model(a, i);
    return true;
}

/* ---------------------------------------------------------------- the level */

static void free_level(n2o_art *a)
{
    n2o_tube_free(&a->tube);
    for (int i = 0; i < ART_TEXTURES; i++)
        if (a->wall_texture[i]) {
            rd_texture_destroy(a->texture[i]);
            a->texture[i] = 0;
            a->wall_texture[i] = false;
        }
    a->level_ready = false;
}

void n2o_art_free(void)
{
    n2o_art *a = &n2o_the_art;
    free_level(a);
    for (int i = 0; i < ART_TEXTURES; i++)
        if (a->texture[i])
            rd_texture_destroy(a->texture[i]);
    for (int i = 0; i < ART_MODELS; i++) {
        if (a->model[i].mesh)
            rd_mesh_destroy(a->model[i].mesh);
        free((void *)(uintptr_t)a->model[i].group);
        free(a->model[i].lines);
    }
    memset(a, 0, sizeof *a);
}

/* The segments whose panels move while the level is flown: both rings of a panel count. */
static int find_moving(const n2o_game *g, uint8_t moving[N2O_SEGMENTS_MAX])
{
    const n2o_segment *s = g->data->level.segment;
    int count = 0;
    for (int k = 0; k < g->segments; k++) {
        const int here = s[k].shapes & 15, next = s[k].shapes >> 4;
        const bool breathes = here == 14 || next == 14, morphs = here == 0 || next == 0;
        bool m = false;
        switch (g->tube_mode) {
        case N2O_TUBE_MORPH: m = morphs; break;
        case N2O_TUBE_BREATHE: m = breathes; break;
        case N2O_TUBE_WATER: case N2O_TUBE_LIQUID_FLOOR: m = true; break;
        case N2O_TUBE_SWING: m = breathes || (k >= 114 && k < 147); break;
        default: break;
        }
        moving[k] = m;
        count += m;
    }
    return count;
}

bool n2o_art_level(const n2o_game *g)
{
    n2o_art *a = &n2o_the_art;
    char name[24];
    uint32_t size = 0;
    free_level(a);
    const n2o_level *l = &g->data->level;
    snprintf(name, sizeof name, "walls/%02d", l->number);
    a->wall = a->pack ? n2o_pack_find(a->pack, name, &size) : NULL;
    if (!a->wall || size != N2O_TUBE_TILES * sizeof *a->wall) {
        plat_log("%s is not in the pack", name);
        return false;
    }
    for (int i = 0; i < N2O_TUBE_TILES; i++) {
        const int id = a->wall[i].texture;
        if (id < ART_TEXTURES && !a->texture[id]) {
            a->texture[id] = load_texture(a->pack, id, false);     /* no wrapping: a tile must not show its other edge at a seam */
            a->wall_texture[id] = a->texture[id] != 0;
        }
    }
    int detail = n2o_wall_detail, width = 0, height = 0;
    rd_size(&width, &height);
    if (!detail)
        detail = height > 240 ? 4 : 2;
    if (find_moving(g, a->moving) && detail > (g->split ? 1 : 2))
        detail = g->split ? 1 : 2;          /* moving panels are made each frame, and both kinds must meet */
    a->level_ready = n2o_tube_build_detail(&a->tube, l, a->wall, a->texture, detail, a->moving);
    if (!a->level_ready)
        plat_log("level %d did not build", l->number);
    else
        n2o_walls_level();
    return a->level_ready;
}

/* ---------------------------------------------------------------- pictures */

art_part n2o_art_image(int image)
{
    const n2o_art *a = &n2o_the_art;
    if (image < 0 || image >= a->image_count || a->image[image].texture >= ART_TEXTURES)
        return (art_part){ 0 };
    const n2o_image_ref *r = &a->image[image];
    return (art_part){ a->texture[r->texture], r->u0, r->v0, r->u1, r->v1 };
}

art_part n2o_art_part(int image, float iw, float ih, float x, float y, float w, float h)
{
    const art_part all = n2o_art_image(image);
    const float du = (all.u1 - all.u0) / iw, dv = (all.v1 - all.v0) / ih;
    return (art_part){ all.texture, all.u0 + du * x, all.v0 + dv * y, all.u0 + du * (x + w), all.v0 + dv * (y + h) };
}
