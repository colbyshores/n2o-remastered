/* Writes a small made-up n2o.pak, so the real program can be tested without the game's disc.
 * Usage: make_pack FILE */
#include "n2o/math.h"
#include "n2o/pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEGMENTS 40
#define SIDES 16
#define TILE 64

static uint8_t file_data[4u << 20];
static n2o_pack_entry entries[64];
static uint32_t entry_count, used = 4096;       /* the directory fits below this */

static void add(const char* name, const void* data, uint32_t size)
{
    if (entry_count == 64 || used + size + 128u > sizeof file_data)
        abort();
    n2o_pack_entry* e = &entries[entry_count++];
    snprintf(e->name, sizeof e->name, "%s", name);
    e->offset = used;
    e->size = size;
    memcpy(file_data + used, data, size);
    used = (used + size + 127u) & ~127u;
}

static int by_name(const void* a, const void* b)
{
    return strcmp(((const n2o_pack_entry*)a)->name, ((const n2o_pack_entry*)b)->name);
}

static void put32(uint8_t* p, uint32_t v) { memcpy(p, &v, sizeof v); }

static void add_level(int number)
{
    enum { T = 12, SIZE = T + 0x1608 + SEGMENTS * (8 + 8 * SIDES) };
    static uint8_t block[SIZE];
    memset(block, 0, sizeof block);
    put32(block + 8, T);
    put32(block + T, SEGMENTS);
    for (int shape = 0; shape < 16; shape++)
        for (int side = 0; side < SIDES; side++) {
            const float angle = N2O_TAU * (float)side / (float)SIDES, radius = shape == 1 ? 70.0f : 100.0f;
            block[T + 4 + 32 * shape + 2 * side] = (uint8_t)(int8_t)(radius * cosf(angle));
            block[T + 4 + 32 * shape + 2 * side + 1] = (uint8_t)(int8_t)(radius * sinf(angle));
        }
    uint8_t* segments = block + T + 0x1608;
    uint8_t* panels = segments + 8 * SEGMENTS;
    for (int k = 0; k < SEGMENTS; k++) {
        segments[8 * k] = (uint8_t)(int8_t)(k < 20 ? 3 * (number + 1) : -6);        /* yaw */
        segments[8 * k + 1] = (uint8_t)(int8_t)(k % 16 < 8 ? 4 : -4);               /* pitch */
        segments[8 * k + 4] = k % 8 == 7;                                           /* a narrow ring */
        for (int i = 0; i < SIDES; i++) {
            uint8_t* p = panels + 8 * (k * SIDES + i);
            p[0] = (uint8_t)(i * 8 + 64);
            p[1] = 128;
            p[2] = (uint8_t)(200 - i * 8);
            p[3] = i == 4 && k % 10 == 5 ? 0x80 : 0;                                /* a gap */
            p[4] = (uint8_t)(k % 5 == 0);
            p[5] = (uint8_t)(k & 3);
        }
    }
    char name[24];
    snprintf(name, sizeof name, "level/%02d", number);
    add(name, block, sizeof block);
    n2o_image_ref walls[256];
    for (int i = 0; i < 256; i++)
        walls[i] = (n2o_image_ref){ (uint16_t)(i & 1), 0, 0.0f, 0.0f, 1.0f, 1.0f };
    snprintf(name, sizeof name, "walls/%02d", number);
    add(name, walls, sizeof walls);
}

static void add_texture(int number)
{
    static uint8_t blob[sizeof(n2o_image) + TILE * TILE * 4 * 2];
    n2o_image image = { TILE, TILE, 0, 0 };
    uint8_t* out = blob + sizeof image;
    for (int size = TILE; size; size >>= 1, image.mips++)
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++, out += 4) {
                const int u = x * 8 / size, v = y * 8 / size;
                const int light = number ? (u == 0 || v == 0 ? 255 : 40) : (u ^ v) & 1 ? 200 : 90;
                out[0] = (uint8_t)light;
                out[1] = (uint8_t)(u < 4 && v < 4 ? light : light / 2);             /* the first corner is marked */
                out[2] = (uint8_t)light;
                out[3] = 255;
            }
    memcpy(blob, &image, sizeof image);
    char name[24];
    snprintf(name, sizeof name, "tex/%03d", number);
    add(name, blob, (uint32_t)(out - blob));
}

/* A cube with a colour and a normal per face. */
static void add_model(void)
{
    struct { n2o_model_header header; n2o_model_range range; n2o_vertex vertices[24]; uint16_t indices[36]; } m;
    memset(&m, 0, sizeof m);
    m.header = (n2o_model_header){ 24, 36, 1, 200.0f };
    m.range = (n2o_model_range){ 0, 36, N2O_NO_TEXTURE, 0, 1 };
    for (int face = 0; face < 6; face++) {
        const int axis = face / 2, b = (axis + 1) % 3, c = (axis + 2) % 3, side = face & 1 ? 1 : -1;
        static const int8_t corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
        static const uint8_t order[6] = { 0, 1, 2, 0, 2, 3 };
        for (int i = 0; i < 4; i++) {
            n2o_vertex* v = &m.vertices[4 * face + i];
            v->pos[axis] = 120.0f * (float)side;
            v->pos[b] = 120.0f * (float)corner[i][0];
            v->pos[c] = 120.0f * (float)(corner[i][1] * side);
            v->normal[axis] = (int8_t)(127 * side);
            v->color[axis] = 255;
            v->color[b] = side > 0 ? 200 : 60;
            v->color[c] = 60;
            v->color[3] = 255;
        }
        for (int i = 0; i < 6; i++)
            m.indices[6 * face + i] = (uint16_t)(4 * face + order[i]);
    }
    add("model/002", &m, sizeof m);
}

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    add_level(0);
    add_level(1);
    add_model();
    add_texture(0);
    add_texture(1);
    qsort(entries, entry_count, sizeof *entries, by_name);
    const n2o_pack_header header = { N2O_PACK_MAGIC, N2O_PACK_VERSION, entry_count, used };
    memcpy(file_data, &header, sizeof header);
    memcpy(file_data + sizeof header, entries, entry_count * sizeof *entries);
    FILE* f = fopen(argv[1], "wb");
    const bool ok = f && fwrite(file_data, 1, used, f) == used;
    return f && fclose(f) == 0 && ok ? 0 : 1;
}
