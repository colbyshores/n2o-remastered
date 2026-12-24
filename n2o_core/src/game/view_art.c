/* Module 6: models, pictures and the tube of a level, from the pack to the renderer. */
#include "n2o/platform.h"
#include "view_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACK_FILE "n2o.pak"
#define BACKDROPS 16
#define LETTERS_SIZE 928                    /* tables.py */

n2o_art n2o_the_art;
int n2o_wall_detail;
int n2o_walls_by_cpu;

/* No wrapping: a tile must not show its other edge at a seam. */
static n2o_texture load_texture_of(const n2o_pack *pack, const char *set, int number, bool plain)
{
    char name[24];
    snprintf(name, sizeof name, "%s/%03d", set, number);
    const n2o_pack_entry *e = n2o_pack_entry_of(pack, name);
    void *blob = e ? malloc(e->size) : NULL;
    n2o_texture texture = 0;
    if (blob && plat_read_range(PACK_FILE, e->offset, blob, e->size))
        texture = plain ? rd_texture_create_plain(blob, e->size, false) : rd_texture_create(blob, e->size, false);
    free(blob);
    return texture;
}

/* From the set the player chose, or from the other where it has none: a detailed model's own picture is in no old set. */
static void want_texture(n2o_art *a, int id, int use)
{
    if (id >= ART_TEXTURES)
        return;
    if (!a->texture[id]) {
        const bool old = a->look.textures != 0;
        a->texture[id] = load_texture_of(a->pack, old ? "old" : "tex", id, old);
        if (!a->texture[id])
            a->texture[id] = load_texture_of(a->pack, old ? "tex" : "old", id, !old);
        if (!a->texture[id])
            plat_log("texture %03d missing", id);
    }
    if (a->texture[id])
        a->texture_use[id] |= (uint8_t)use;
}

static void drop_textures(n2o_art *a, int use)
{
    for (int i = 0; i < ART_TEXTURES; i++) {
        if (!(a->texture_use[i] & use))
            continue;
        a->texture_use[i] &= (uint8_t)~use;
        if (!a->texture_use[i]) {
            rd_texture_destroy(a->texture[i]);
            a->texture[i] = 0;
        }
    }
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

/* The same mesh with each moving part on a handle. */
static n2o_mesh make_moving(art_model *m)
{
    n2o_hd_vertex *v = malloc(m->vertex_count * sizeof *v);
    for (uint32_t i = 0; v && i < m->vertex_count; i++) {
        const uint8_t g = m->group[i];
        v[i] = (n2o_hd_vertex){ m->vertices[i], { (uint8_t)(g ? g - 1 : 255), 255 }, { g ? 255 : 0, 0 } };
        m->groups = g > m->groups ? g : m->groups;
    }
    const n2o_mesh mesh = v ? rd_mesh_create_moving(v, m->vertex_count, m->indices, m->index_count) : 0;
    free(v);
    return mesh;
}

/* ---------------------------------------------------------------- detailed models */

/* One version of hd/NNN at `data`, `size` bytes to the end of the entry. False: it is damaged. */
static bool check_lod(const n2o_art *a, const uint8_t *data, uint32_t size, int own_image, int groups)
{
    const n2o_model_header *h = (const n2o_model_header *)data;
    if (size < sizeof *h || !h->vertex_count || h->vertex_count > 65535 || !h->index_count || h->index_count > size / 2 || !h->range_count || h->range_count > 64)
        return false;
    if (size - sizeof *h < h->range_count * sizeof(n2o_model_range) + h->vertex_count * sizeof(n2o_hd_vertex) + h->index_count * 2)
        return false;
    const n2o_model_range *r = (const n2o_model_range *)(h + 1);
    const n2o_hd_vertex *v = (const n2o_hd_vertex *)(r + h->range_count);
    const uint16_t *index = (const uint16_t *)(v + h->vertex_count);
    for (uint32_t i = 0; i < h->range_count; i++)
        if (r[i].first_index > h->index_count || r[i].index_count > h->index_count - r[i].first_index || r[i].blend >= N2O_BLEND_COUNT ||
            (r[i].image == ART_OWN_IMAGE ? own_image < 0 : r[i].image != N2O_NO_TEXTURE && r[i].image >= a->image_count))
            return false;
    for (uint32_t i = 0; i < h->index_count; i++)
        if (index[i] >= h->vertex_count)
            return false;
    for (uint32_t i = 0; i < h->vertex_count; i++)                               /* only parts that this model moves */
        if ((v[i].handle[0] != 255 && v[i].handle[0] >= groups) || (v[i].handle[1] != 255 && v[i].handle[1] >= groups))
            return false;
    return true;
}

/* The number of its own picture, or -1. */
static int own_image_of(const n2o_art *a, int number)
{
    char name[24];
    uint32_t size;
    snprintf(name, sizeof name, "hdtex/%03d", number);
    const uint16_t *image = n2o_pack_find(a->pack, name, &size);
    return image && size >= sizeof *image && *image < a->image_count ? *image : -1;
}

static void free_hd(art_model *m)
{
    for (int i = 0; m->hd && i < m->hd->lods; i++)
        if (m->hd->lod[i].mesh)
            rd_mesh_destroy(m->hd->lod[i].mesh);
    free(m->hd);
    m->hd = NULL;
}

static void load_hd(n2o_art *a, int number)
{
    char name[24];
    uint32_t size;
    art_model *m = &a->model[number];
    snprintf(name, sizeof name, "hd/%03d", number);
    const uint8_t *data = n2o_pack_find(a->pack, name, &size);
    if (!data || !m->mesh)
        return;
    const n2o_hd_header *h = (const n2o_hd_header *)data;
    const int own = own_image_of(a, number);
    bool good = size >= sizeof *h && h->lod_count && h->lod_count <= N2O_MAX_LODS && h->handle_count <= N2O_MAX_HANDLES;
    for (uint32_t i = 0; good && i < h->lod_count; i++)
        good = h->offset[i] % 4 == 0 && h->offset[i] < size && check_lod(a, data + h->offset[i], size - h->offset[i], own, m->groups);
    m->hd = good ? calloc(1, sizeof *m->hd) : NULL;
    if (!m->hd) {
        plat_log("%s is damaged: the original model is used", name);
        return;
    }
    m->hd->lods = (int)h->lod_count;
    m->hd->own_image = own;
    for (int i = 0; i < m->hd->lods; i++) {
        const n2o_model_header *l = (const n2o_model_header *)(data + h->offset[i]);
        art_lod *lod = &m->hd->lod[i];
        lod->ranges = (const n2o_model_range *)(l + 1);
        lod->range_count = (uint16_t)l->range_count;
        lod->index_count = l->index_count;
        const n2o_hd_vertex *v = (const n2o_hd_vertex *)(lod->ranges + l->range_count);
        lod->mesh = rd_mesh_create_moving(v, l->vertex_count, (const uint16_t *)(v + l->vertex_count), l->index_count);
    }
    if (own >= 0)
        want_texture(a, a->image[own].texture, ART_FOR_MODELS);
}

static void set_models(n2o_art *a)
{
    for (int i = 0; i < ART_MODELS; i++) {
        free_hd(&a->model[i]);
        if (!a->look.models)
            load_hd(a, i);
    }
    if (a->look.models)
        drop_textures(a, ART_FOR_MODELS);
}

/* ---------------------------------------------------------------- everything */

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
    for (uint32_t r = 0; may_have_sprites(number) && r < h->range_count && r < 32; r++)
        if (is_sprite(m, &m->ranges[r]))
            m->sprites |= 1u << r;
    uint8_t *group = calloc(h->vertex_count, 1);
    if (group && n2o_anim_groups(number, m->vertices, h->vertex_count, group))
        m->group = group;
    else
        free(group);
    m->mesh = m->group ? make_moving(m) : rd_mesh_create(m->vertices, h->vertex_count, m->indices, h->index_count);
    find_lines(m);
}

/* Those of the pages, the effects and the original models: all but the detailed models' own and the backdrops. */
static void load_images(n2o_art *a)
{
    bool *own = calloc((size_t)a->image_count + 1, sizeof *own);
    for (int i = 0; own && i < ART_MODELS; i++) {
        const int image = own_image_of(a, i);
        if (image >= 0)
            own[image] = true;
    }
    for (int i = 1; own && a->backdrops && i < BACKDROPS; i++)                   /* n2o_art_page */
        own[a->backdrops[i]] = true;
    for (int i = 0; i < a->image_count; i++)
        if (!own || !own[i])
            want_texture(a, a->image[i].texture, ART_FOR_IMAGES);
    free(own);
}

static bool pack_has(const n2o_pack *pack, const char *prefix)
{
    for (uint32_t i = 0; i < pack->count; i++)
        if (!strncmp(pack->entries[i].name, prefix, strlen(prefix)))
            return true;
    return false;
}

unsigned n2o_look_missing(void) { return n2o_the_art.pack ? n2o_the_art.missing : N2O_LOOK_NO_OLD_TEXTURES | N2O_LOOK_NO_DETAILED_MODELS; }

static n2o_look chosen;                     /* also before the art is there, and after */

bool n2o_art_look(const n2o_look *look)
{
    n2o_art *a = &n2o_the_art;
    const n2o_look was = a->look;
    chosen = *look;
    if (!a->pack)
        return false;
    a->look = *look;
    const bool textures = look->textures != was.textures && !(a->missing & N2O_LOOK_NO_OLD_TEXTURES), models = look->models != was.models;
    if (textures) {
        uint8_t use[ART_TEXTURES];
        memcpy(use, a->texture_use, sizeof use);
        drop_textures(a, 255);              /* all first: there is no room for both sets */
        for (int i = 0; i < ART_TEXTURES; i++)
            if (use[i] & ~ART_FOR_LEVEL)
                want_texture(a, i, use[i] & ~ART_FOR_LEVEL);
    }
    if (models)
        set_models(a);
    return a->level_ready && (textures || look->walls != was.walls);
}

bool n2o_art_load(const n2o_pack *pack)
{
    n2o_art *a = &n2o_the_art;
    uint32_t size;
    memset(a, 0, sizeof *a);
    a->pack = pack;
    a->buttons = a->logo = -1;
    a->look = chosen;
    a->missing = (uint8_t)((pack_has(pack, "old/") ? 0 : N2O_LOOK_NO_OLD_TEXTURES) | (pack_has(pack, "hd/") ? 0 : N2O_LOOK_NO_DETAILED_MODELS));
    a->image = n2o_pack_find(pack, "images", &size);
    if (!a->image)
        return false;
    a->image_count = (int)(size / sizeof *a->image);
    uint32_t of = 0;
    a->letters = n2o_pack_find(pack, "table/letters", &size);
    a->letter_of = n2o_pack_find(pack, "table/letter_of", &of);
    if (size < LETTERS_SIZE || of < 256)
        a->letters = NULL;
    uint32_t have[3] = { 0, 0, 0 };
    a->signs = n2o_pack_find(pack, "table/signs", &have[0]);
    a->digits = n2o_pack_find(pack, "table/digits", &have[1]);
    a->sign_names = n2o_pack_find(pack, "table/sign_names", &have[2]);
    if (have[0] < 192 || have[1] < 40 || have[2] < 188) {
        a->signs = a->digits = NULL;
        a->sign_names = NULL;
    }
    a->backdrops = n2o_pack_find(pack, "backdrops", &size);
    for (int i = 0; a->backdrops && i < BACKDROPS; i++)
        if (size < BACKDROPS * sizeof *a->backdrops || a->backdrops[i] >= a->image_count)
            a->backdrops = NULL;
    const uint16_t *buttons = n2o_pack_find(pack, "buttons", &size);
    a->buttons = buttons && size >= sizeof *buttons && *buttons < a->image_count ? *buttons : -1;
    const uint16_t *logo = n2o_pack_find(pack, "logo", &size);
    a->logo = logo && size >= sizeof *logo && *logo < a->image_count ? *logo : -1;
    a->ship_colors = n2o_pack_find(pack, "table/ship_colours", &size);
    load_images(a);
    for (int i = 0; i < ART_MODELS; i++)
        load_model(a, i);
    set_models(a);
    int width, height;
    rd_size(&width, &height);
    n2o_lod_start(height <= 240);
    return true;
}

/* ---------------------------------------------------------------- the level */

static void free_level(n2o_art *a)
{
    n2o_tube_free(&a->tube);
    drop_textures(a, ART_FOR_LEVEL);
    a->level_ready = false;
}

void n2o_art_free(void)
{
    n2o_art *a = &n2o_the_art;
    free_level(a);
    n2o_paint_free();
    drop_textures(a, 255);
    for (int i = 0; i < ART_MODELS; i++) {
        free_hd(&a->model[i]);
        if (a->model[i].mesh)
            rd_mesh_destroy(a->model[i].mesh);
        free((void *)(uintptr_t)a->model[i].group);
        free(a->model[i].lines);
    }
    memset(a, 0, sizeof *a);
}

/* What moves while the level is flown. A panel touches two rings and moves with either. */
static bool find_motion(const n2o_game *g, n2o_tube_motion *m)
{
    const n2o_segment *s = g->data->level.segment;
    const bool water = g->tube_mode == N2O_TUBE_WATER || g->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    bool any = false;
    memset(m, 0, sizeof *m);
    m->skip = n2o_walls_by_cpu != 0;
    m->shape = g->tube_mode == N2O_TUBE_MORPH ? 0 : g->tube_mode == N2O_TUBE_BREATHE || g->tube_mode == N2O_TUBE_SWING ? 14 : -1;
    if (g->tube_mode == N2O_TUBE_SWING) {
        m->bend_first = 114;                /* the way to the first ring that turns */
        m->bend_end = 147;
    }
    if (water && !m->skip)                  /* 800407E8: with a liquid floor only points 1 to 5 */
        m->wave = g->tube_mode == N2O_TUBE_WATER ? 0xFFFF : 0x003E;
    for (int k = 0; k < g->segments; k++) {
        const bool own = water || (s[k].shapes & 15) == m->shape || s[k].shapes >> 4 == m->shape || (k >= m->bend_first && k < m->bend_end);
        m->moves[k] = own || m->skip;
        any |= own;
    }
    return any;
}

bool n2o_art_level(const n2o_game *g)
{
    n2o_art *a = &n2o_the_art;
    char name[24];
    uint32_t size = 0;
    free_level(a);
    for (int who = 0; who < 2; who++)
        n2o_paint_ship(who, g->player[who].ship);
    if (g->bonus)
        n2o_art_page(g->stage);
    const n2o_level *l = &g->data->level;
    snprintf(name, sizeof name, "walls/%02d", l->number);
    a->wall = a->pack ? n2o_pack_find(a->pack, name, &size) : NULL;
    if (!a->wall || size != N2O_TUBE_TILES * sizeof *a->wall) {
        plat_log("%s is not in the pack", name);
        return false;
    }
    for (int i = 0; i < N2O_TUBE_TILES; i++)
        want_texture(a, a->wall[i].texture, ART_FOR_LEVEL);
    int detail = n2o_wall_detail, width = 0, height = 0;
    rd_size(&width, &height);
    if (!detail)
        detail = height > 240 ? 4 : 2;
    static n2o_tube_motion motion;
    if (find_motion(g, &motion) && detail > (g->split ? 1 : 2))
        detail = g->split ? 1 : 2;          /* the shader knows 32 places of an outline (render.h); split: as it always was */
    if (a->look.walls)
        detail = 1;
    motion.lit = !motion.skip;
    a->level_ready = n2o_tube_build_detail(&a->tube, l, a->wall, a->texture, detail, &motion);
    n2o_lod_forget();
    if (!a->level_ready)
        plat_log("level %d did not build", l->number);
    else
        n2o_walls_level();                  /* and flattens the outline if the walls are the original's */
    return a->level_ready;
}

/* ---------------------------------------------------------------- pictures */

void n2o_art_page(int page)
{
    n2o_art *a = &n2o_the_art;
    const int number = page & (BACKDROPS - 1), id = a->backdrops ? a->image[a->backdrops[number]].texture : N2O_NO_TEXTURE;
    if (id >= ART_TEXTURES || (a->texture_use[id] & ART_FOR_PAGE))
        return;
    drop_textures(a, ART_FOR_PAGE);
    want_texture(a, id, ART_FOR_PAGE);
}

art_part n2o_art_backdrop(int number)
{
    const n2o_art *a = &n2o_the_art;
    const art_part own = n2o_art_image(133), part = a->backdrops ? n2o_art_image(a->backdrops[number & (BACKDROPS - 1)]) : own;
    return part.texture ? part : own;
}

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
