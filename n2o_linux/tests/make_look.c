/* Adds made-up detailed models (hd/, hdtex/) and old textures (old/) to a converted pack, so that everything about the
 * looks can be tested whatever the pack has: real ones in it are left out. Usage: make_look IN OUT LINUX_PACK [hd] [old]   (neither: both)
 *
 * hd/NNN is the original mesh with its longest edges cut in two until it has 1200, 600 and 300 triangles, so it must look
 * like the original. old/NNN is tex/NNN at 64x64, taken from LINUX_PACK; its hard squares are easy to see. The pack's own
 * target is found by itself. */
#include "../../n2o_core/src/game/view_local.h"
#include "n2o/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MOST = 1400, OLD_SIDE = 64, OWN_PICTURES = 5 };
static const int k_levels[3] = { 1200, 600, 300 };
/* Insects and their parts; not the shots, which hold sprites. */
static const uint8_t k_models[] = { 0x04, 0x08, 0x09, 0x0B, 0x17, 0x32, 0x33, 0x34, 0x37, 0x3A, 0x46, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E,
    0x52, 0x54, 0x55, 0x56, 0x60, 0x69, 0x6A, 0x75, 0x78, 0x79, 0x7A, 0x7B, 0x85, 0x86, 0x87, 0x88, 0x89 };

void plat_rumble(int who, int strength) { (void)who; (void)strength; }
bool plat_has_rumble(void) { return true; }
bool plat_local_players(void) { return true; }
bool plat_has_wide_mode(void) { return false; }
bool plat_has_aa_2x(void) { return false; }
n2o_update plat_update(void) { return (n2o_update){ N2O_UPDATE_NONE, 0 }; }
void plat_update_do(n2o_update_wish wish) { (void)wish; }
n2o_signs plat_signs(void) { return N2O_SIGNS_PLAYSTATION; }

/* ---- packs ---- */

typedef struct { char name[24]; uint8_t *data; uint32_t size; } blob;
static blob out[2048];
static uint32_t out_count;

static void fail(const char *why) { fprintf(stderr, "make_look: %s\n", why); exit(1); }

static void add(const char *name, const void *data, uint32_t size)
{
    if (out_count == sizeof out / sizeof *out)
        fail("too many entries");
    blob *b = &out[out_count++];
    snprintf(b->name, sizeof b->name, "%s", name);
    b->size = size;
    b->data = malloc(size);
    memcpy(b->data, data, size);
}

static uint8_t *read_all(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f || fseek(f, 0, SEEK_END))
        fail("cannot open a pack");
    *size = (size_t)ftell(f);
    rewind(f);
    uint8_t *data = malloc(*size);
    if (!data || fread(data, 1, *size, f) != *size)
        fail("cannot read a pack");
    fclose(f);
    return data;
}

static bool is_texture(const char *name) { return !strncmp(name, "tex/", 4) || !strncmp(name, "old/", 4); }
static int by_name(const void *a, const void *b) { return strcmp(((const blob *)a)->name, ((const blob *)b)->name); }

static void write_pack(const char *path)
{
    static n2o_pack_entry entry[2048];
    static const uint8_t zero[128];
    qsort(out, out_count, sizeof *out, by_name);
    uint32_t at = (uint32_t)(sizeof(n2o_pack_header) + out_count * sizeof *entry);
    for (int textures = 0; textures < 2; textures++)
        for (uint32_t i = 0; i < out_count; i++)
            if (is_texture(out[i].name) == textures) {
                at = (at + 127u) & ~127u;
                memcpy(entry[i].name, out[i].name, sizeof entry[i].name);
                entry[i].offset = at;
                entry[i].size = out[i].size;
                at += out[i].size;
            }
    const n2o_pack_header header = { N2O_PACK_MAGIC, N2O_PACK_VERSION, out_count, at };
    FILE *f = fopen(path, "wb");
    if (!f)
        fail("cannot write");
    size_t done = fwrite(&header, 1, sizeof header, f) + fwrite(entry, 1, out_count * sizeof *entry, f);
    for (int textures = 0; textures < 2; textures++)
        for (uint32_t i = 0; i < out_count; i++)
            if (is_texture(out[i].name) == textures) {
                done += fwrite(zero, 1, entry[i].offset - done, f);
                done += fwrite(out[i].data, 1, out[i].size, f);
            }
    if (done != at || fclose(f))
        fail("short write");
}

/* ---- models ---- */

typedef struct { n2o_hd_vertex v[3]; int range; } triangle;
static triangle tri[MOST + 64];
static int tris;

static bool same_place(const n2o_hd_vertex *a, const n2o_hd_vertex *b) { return !memcmp(a->v.pos, b->v.pos, sizeof a->v.pos); }

/* Half way between two; its movement is the mean of theirs, or the two strongest parts of it. */
static n2o_hd_vertex middle(const n2o_hd_vertex *a, const n2o_hd_vertex *b)
{
    n2o_hd_vertex m = *a;
    float n[3], length = 0.0f;
    for (int i = 0; i < 3; i++) {
        m.v.pos[i] = (a->v.pos[i] + b->v.pos[i]) * 0.5f;
        n[i] = (float)a->v.normal[i] + (float)b->v.normal[i];
        length += n[i] * n[i];
    }
    for (int i = 0; i < 3; i++)
        m.v.normal[i] = (int8_t)(length > 0.0f ? n[i] * 127.0f / sqrtf(length) : 0.0f);
    for (int i = 0; i < 2; i++)
        m.v.uv[i] = (a->v.uv[i] + b->v.uv[i]) * 0.5f;
    for (int i = 0; i < 4; i++)
        m.v.color[i] = (uint8_t)((a->v.color[i] + b->v.color[i] + 1) / 2);
    int weight[256] = { 0 };
    for (int i = 0; i < 2; i++) {
        weight[a->handle[i]] += a->handle[i] == 255 ? 0 : a->weight[i];
        weight[b->handle[i]] += b->handle[i] == 255 ? 0 : b->weight[i];
    }
    for (int i = 0; i < 2; i++) {
        int best = 255;
        for (int h = 0; h < 255; h++)
            if (weight[h] > (best == 255 ? 0 : weight[best]))
                best = h;
        m.handle[i] = (uint8_t)best;
        m.weight[i] = (uint8_t)(best == 255 ? 0 : (weight[best] + 1) / 2);
        weight[best] = 0;
    }
    return m;
}

static float edge2(const triangle *t, int e)
{
    const float *a = t->v[e].v.pos, *b = t->v[(e + 1) % 3].v.pos;
    return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
}

/* Cuts the longest edge in every triangle that has it, so no crack opens. */
static void cut_longest(void)
{
    int at = 0, edge = 0;
    for (int t = 0; t < tris; t++)
        for (int e = 0; e < 3; e++)
            if (edge2(&tri[t], e) > edge2(&tri[at], edge)) {
                at = t;
                edge = e;
            }
    const n2o_hd_vertex a = tri[at].v[edge], b = tri[at].v[(edge + 1) % 3];
    const int before = tris;
    for (int t = 0; t < before; t++)
        for (int e = 0; e < 3; e++) {
            const n2o_hd_vertex p = tri[t].v[e], q = tri[t].v[(e + 1) % 3], r = tri[t].v[(e + 2) % 3];
            if (!((same_place(&p, &a) && same_place(&q, &b)) || (same_place(&p, &b) && same_place(&q, &a))))
                continue;
            const n2o_hd_vertex m = middle(&p, &q);
            if (tris == MOST + 64)
                fail("too many triangles");
            tri[tris++] = (triangle){ { m, q, r }, tri[t].range };
            tri[t] = (triangle){ { p, m, r }, tri[t].range };
            break;
        }
}

static uint32_t put_level(uint8_t *to, const n2o_model_header *h, const n2o_model_range *ranges, int own_image)
{
    static n2o_hd_vertex v[3 * MOST];
    static uint16_t index[3 * MOST];
    n2o_model_header head = { 0, 0, 0, h->radius };
    n2o_model_range r[64];
    for (uint32_t i = 0; i < h->range_count; i++) {
        r[head.range_count] = ranges[i];
        r[head.range_count].first_index = head.index_count;
        for (int t = 0; t < tris; t++)
            for (int k = 0; k < 3 && tri[t].range == (int)i; k++) {
                uint32_t n = 0;
                while (n < head.vertex_count && memcmp(&v[n], &tri[t].v[k], sizeof *v))
                    n++;
                if (n == head.vertex_count)
                    v[head.vertex_count++] = tri[t].v[k];
                index[head.index_count++] = (uint16_t)n;
            }
        r[head.range_count].index_count = head.index_count - r[head.range_count].first_index;
        if (own_image >= 0 && ranges[i].image == own_image)
            r[head.range_count].image = ART_OWN_IMAGE;
        head.range_count++;
    }
    uint8_t *p = to;
    memcpy(p, &head, sizeof head);
    p += sizeof head;
    memcpy(p, r, head.range_count * sizeof *r);
    p += head.range_count * sizeof *r;
    memcpy(p, v, head.vertex_count * sizeof *v);
    p += head.vertex_count * sizeof *v;
    memcpy(p, index, head.index_count * sizeof *index);
    return (uint32_t)(p - to) + head.index_count * (uint32_t)sizeof *index;
}

static void add_model(const n2o_pack *pack, int number, int own_image, uint16_t own_number)
{
    static uint8_t file[1 << 20];
    char name[24];
    uint32_t size;
    snprintf(name, sizeof name, "model/%03d", number);
    const n2o_model_header *h = n2o_pack_find(pack, name, &size);
    if (!h || !h->index_count)
        fail("a model is missing");
    const n2o_model_range *ranges = (const n2o_model_range *)(h + 1);
    const n2o_vertex *v = (const n2o_vertex *)(ranges + h->range_count);
    const uint16_t *index = (const uint16_t *)(v + h->vertex_count);
    uint8_t *group = calloc(h->vertex_count, 1);
    n2o_anim_groups(number, v, h->vertex_count, group);
    tris = 0;
    for (uint32_t r = 0; r < h->range_count; r++)
        for (uint32_t i = 0; i < ranges[r].index_count; i += 3, tris++) {
            tri[tris].range = (int)r;
            for (uint32_t k = 0; k < 3; k++) {
                const uint16_t n = index[ranges[r].first_index + i + k];
                tri[tris].v[k] = (n2o_hd_vertex){ v[n], { (uint8_t)(group[n] ? group[n] - 1 : 255), 255 }, { group[n] ? 255 : 0, 0 } };
            }
        }
    n2o_hd_header head = { .lod_count = 3, .radius = h->radius };
    for (uint32_t i = 0; i < h->vertex_count; i++)
        head.handle_count = group[i] > head.handle_count ? group[i] : head.handle_count;
    free(group);
    uint32_t used = sizeof head;
    for (int level = 2; level >= 0; level--) {
        while (tris < k_levels[level])
            cut_longest();
        head.offset[level] = used;
        used = (used + put_level(file + used, h, ranges, own_image) + 3u) & ~3u;
    }
    memcpy(file, &head, sizeof head);
    snprintf(name, sizeof name, "hd/%03d", number);
    add(name, file, used);
    if (own_image >= 0) {
        snprintf(name, sizeof name, "hdtex/%03d", number);
        add(name, &own_number, sizeof own_number);
    }
}

/* The picture that covers most of a model. */
static int main_image(const n2o_pack *pack, int number)
{
    char name[24];
    snprintf(name, sizeof name, "model/%03d", number);
    const n2o_model_header *h = n2o_pack_find(pack, name, NULL);
    const n2o_model_range *r = (const n2o_model_range *)(h + 1);
    uint32_t most = 0;
    int image = -1;
    for (uint32_t i = 0; i < h->range_count; i++)
        if (r[i].image != N2O_NO_TEXTURE && r[i].index_count > most) {
            most = r[i].index_count;
            image = r[i].image;
        }
    return image;
}

static void add_models(const n2o_pack *pack)
{
    uint32_t size;
    const n2o_image_ref *images = n2o_pack_find(pack, "images", &size);
    uint32_t count = size / (uint32_t)sizeof *images;
    n2o_image_ref *more = malloc(size + OWN_PICTURES * sizeof *more);
    memcpy(more, images, size);
    int texture = 0;
    for (uint32_t i = 0; i < pack->count; i++)
        if (!strncmp(pack->entries[i].name, "tex/", 4) && atoi(pack->entries[i].name + 4) >= texture)
            texture = atoi(pack->entries[i].name + 4) + 1;
    for (size_t i = 0; i < sizeof k_models; i++) {
        int own = i < OWN_PICTURES ? main_image(pack, k_models[i]) : -1;
        if (own >= 0) {                     /* the same picture again under a number of its own */
            char name[24];
            snprintf(name, sizeof name, "tex/%03d", images[own].texture);
            const n2o_pack_entry *e = n2o_pack_entry_of(pack, name);
            snprintf(name, sizeof name, "tex/%03d", texture);
            add(name, pack->base + e->offset, e->size);
            more[count] = images[own];
            more[count].texture = (uint16_t)texture++;
        }
        add_model(pack, k_models[i], own, (uint16_t)count);
        count += own >= 0;
    }
    add("images", more, count * (uint32_t)sizeof *more);
    free(more);
}

/* ---- textures ---- */

static uint32_t morton(uint32_t x, uint32_t y)
{
    uint32_t n = 0;
    for (int b = 0; b < 3; b++)
        n |= (x >> b & 1) << 2 * b | (y >> b & 1) << (2 * b + 1);
    return n;
}

/* As tex3ds writes them: one picture of the whole size, RGBA5551, no mips, not compressed. */
static uint32_t put_t3x(uint8_t *to, const uint8_t *rgba)
{
    enum { S = OLD_SIDE, FORMAT_RGBA5551 = 2, LOG = 3, BYTES = S * S * 2 };
    const uint8_t head[21] = { 1, 0, LOG | LOG << 3, FORMAT_RGBA5551, 0, S, 0, S, 0, 0, 0, 0, 4, 0, 4, 0, 0, 0, BYTES & 255, BYTES >> 8, 0 };
    memcpy(to, head, sizeof head);
    for (uint32_t y = 0; y < S; y++)
        for (uint32_t x = 0; x < S; x++) {
            const uint8_t *p = rgba + 4 * (y * S + x);
            const uint16_t v = (uint16_t)((p[0] >> 3) << 11 | (p[1] >> 3) << 6 | (p[2] >> 3) << 1 | (p[3] > 127));
            const uint32_t at = ((y / 8) * (S / 8) + x / 8) * 64 + morton(x & 7, y & 7);
            memcpy(to + sizeof head + 2 * at, &v, 2);
        }
    return sizeof head + BYTES;
}

static void add_old(const n2o_pack *pack, const n2o_pack *linux_pack)
{
    static uint8_t file[sizeof(n2o_image) + OLD_SIDE * OLD_SIDE * 4];
    for (uint32_t i = 0; i < linux_pack->count; i++) {
        const n2o_pack_entry *e = &linux_pack->entries[i];
        const n2o_pack_entry *own = n2o_pack_entry_of(pack, e->name);
        if (strncmp(e->name, "tex/", 4) || !own)
            continue;
        const n2o_image *image = (const n2o_image *)(linux_pack->base + e->offset);
        const uint8_t *pixels = (const uint8_t *)(image + 1);
        for (int side = image->width; side > OLD_SIDE; side /= 2)
            pixels += side * side * 4;
        uint32_t size = sizeof file;
        const uint8_t *first = pack->base + own->offset;
        if (first[0] == 1 && first[1] == 0)
            size = put_t3x(file, pixels);
        else {
            const n2o_image head = { OLD_SIDE, OLD_SIDE, 1, image->alpha };
            memcpy(file, &head, sizeof head);
            memcpy(file + sizeof head, pixels, sizeof file - sizeof head);
        }
        char name[24];
        snprintf(name, sizeof name, "old/%s", e->name + 4);
        add(name, file, size);
    }
}

int main(int argc, char **argv)
{
    n2o_pack pack, linux_pack;
    size_t size, linux_size;
    if (argc < 4)
        return 2;
    uint8_t *data = read_all(argv[1], &size), *linux_data = read_all(argv[3], &linux_size);
    if (!n2o_pack_open(&pack, data, size) || !n2o_pack_open(&linux_pack, linux_data, linux_size))
        fail("not a pack");
    const bool hd = argc < 5 || !strcmp(argv[4], "hd"), old = argc < 5 || !strcmp(argv[4], "old");
    for (uint32_t i = 0; i < pack.count; i++)
        if (!(hd && (!strcmp(pack.entries[i].name, "images") || !strncmp(pack.entries[i].name, "hd", 2))) &&
            !(old && !strncmp(pack.entries[i].name, "old/", 4)))
            add(pack.entries[i].name, data + pack.entries[i].offset, pack.entries[i].size);
    if (hd)
        add_models(&pack);
    if (old)
        add_old(&pack, &linux_pack);
    write_pack(argv[2]);
    for (uint32_t i = 0; i < out_count; i++)
        free(out[i].data);
    free(data);
    free(linux_data);
    return 0;
}
