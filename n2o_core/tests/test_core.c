/* Host tests for the core: maths, pack validation, tube building. No renderer: rd_* are recorded. */
#include "n2o/tube.h"

/* The parts of the game a tube is made from, compiled in here because tools/build_port.sh links only math, pack and
 * tube. Their own tests are in tests/game. */
#include "../src/game/lane.c"
#include "../src/game/level.c"
#include "../src/game/path.c"
#include "../src/game/state.c"
#include "../src/game/tables.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static n2o_vertex* mesh_vertices;
static uint16_t* mesh_indices;
static uint32_t mesh_nv, mesh_ni;
n2o_mesh rd_mesh_create(const n2o_vertex* v, uint32_t nv, const uint16_t* i, uint32_t ni)
{
    mesh_vertices = malloc(nv * sizeof *v);
    mesh_indices = malloc(ni * sizeof *i);
    memcpy(mesh_vertices, v, nv * sizeof *v);
    memcpy(mesh_indices, i, ni * sizeof *i);
    mesh_nv = nv; mesh_ni = ni;
    return 1;
}
n2o_mesh rd_mesh_create_walls(const n2o_wall_vertex* v, uint32_t nv, const uint16_t* i, uint32_t ni) { (void)v; (void)nv; (void)i; (void)ni; return 0; }
void rd_mesh_destroy(n2o_mesh m) { (void)m; free(mesh_vertices); free(mesh_indices); }

static bool near(float a, float b, float tolerance) { return fabsf(a - b) <= tolerance; }
static float distance(n2o_vec3 a, n2o_vec3 b) { const n2o_vec3 d = n2o_sub(a, b); return sqrtf(n2o_dot(d, d)); }

static void test_math(void)
{
    CHECK(near(n2o_lerp_angle(0.1f, N2O_TAU - 0.1f, 0.5f), 0.0f, 1e-4f));    /* the short way */
    CHECK(n2o_lerp(0.1f, 12345.678f, 1.0f) == 12345.678f);                  /* exact at the end */
    const n2o_vec3 x = n2o_rotate(n2o_v3(0, 0, 1), n2o_v3(0, 1, 0), N2O_PI / 2);
    CHECK(near(x.x, 1.0f, 1e-5f) && near(x.z, 0.0f, 1e-5f));                /* yaw turns forward to right */
    const n2o_vec3 r = n2o_v3(0, 0, -1), u = n2o_v3(0, 1, 0), f = n2o_v3(1, 0, 0), p = n2o_v3(5, 6, 7);
    const n2o_mat34 world = n2o_mat_basis(r, u, f, p), view = n2o_mat_view(r, u, f, p);
    const n2o_mat34 both = n2o_mat_mul(&view, &world);
    const n2o_vec3 q = n2o_mat_point(&both, n2o_v3(1, 2, 3));
    CHECK(distance(q, n2o_v3(1, 2, 3)) < 1e-4f);
}

static void test_pack(void)
{
    _Alignas(128) uint8_t file[512] = { 0 };
    const n2o_pack_header h = { N2O_PACK_MAGIC, N2O_PACK_VERSION, 2, sizeof file };
    n2o_pack_entry e[2] = { { "a", 128, 4 }, { "b/01", 256, 8 } };
    n2o_pack pack;
    uint32_t size;
    memcpy(file, &h, sizeof h);
    memcpy(file + sizeof h, e, sizeof e);
    CHECK(n2o_pack_open(&pack, file, sizeof file));
    CHECK(n2o_pack_find(&pack, "b/01", &size) == file + 256 && size == 8);
    CHECK(!n2o_pack_find(&pack, "c", &size) && size == 0);
    CHECK(!n2o_pack_open(&pack, file, sizeof file - 1));                     /* truncated */
    e[1].size = 1000;
    memcpy(file + sizeof h, e, sizeof e);
    CHECK(!n2o_pack_open(&pack, file, sizeof file));                         /* blob past the end */
    CHECK(!n2o_pack_open(&pack, NULL, 0));
    e[1] = (n2o_pack_entry){ "tex/001", 256, 8 };                            /* only the part before textures */
    memcpy(file + sizeof h, e, sizeof e);
    CHECK(n2o_pack_resident_size(&h, e) == 256);
    CHECK(n2o_pack_open_partial(&pack, file, 256, sizeof file));
    CHECK(n2o_pack_find(&pack, "a", &size) == file + 128);
    CHECK(!n2o_pack_find(&pack, "tex/001", &size) && n2o_pack_entry_of(&pack, "tex/001")->offset == 256);
    e[0].offset = 384;                                                       /* textures not last: load it all */
    CHECK(n2o_pack_resident_size(&h, e) == sizeof file);
}

enum { SEGMENTS = 192, T = 16, SIZE = T + 0x1608 + SEGMENTS * 136 };

static uint8_t* make_level(void)
{
    uint8_t* d = calloc(1, SIZE);
    d[8] = T;
    d[T] = SEGMENTS;
    for (int i = 0; i < 16; i++) {                                           /* shape 0: a circle, y down */
        const float a = N2O_TAU * (float)i / 16.0f;
        d[T + 4 + 2 * i] = (uint8_t)(int8_t)(100.0f * cosf(a));
        d[T + 5 + 2 * i] = (uint8_t)(int8_t)(100.0f * sinf(a));
    }
    for (int k = 0; k < SEGMENTS; k++) {
        d[T + 0x1608 + 8 * k] = (uint8_t)(k % 7 - 3);
        d[T + 0x1608 + 8 * k + 1] = 2;
    }
    for (int q = 0; q < SEGMENTS * 16; q++) {
        uint8_t* panel = d + T + 0x1608 + SEGMENTS * 8 + 8 * q;
        panel[0] = panel[1] = panel[2] = 128;
        panel[3] = q == 5 ? 0x80 : 0;                                        /* one hidden panel */
        panel[4] = (uint8_t)(q % 3);
        if (q == 70 * 16 || q == 70 * 16 + 3)
            panel[3] = 1;                                                    /* two bright ones of tiles 1 and 1 */
        if (q == 100 * 16 + 1)
            panel[4] = 226;                                                  /* one animated */
    }
    return d;
}

static void test_tube(void)
{
    uint8_t* level = make_level();
    static n2o_tube tube;
    static n2o_tables tables;
    static n2o_level parsed;
    n2o_image_ref walls[N2O_TUBE_TILES];
    n2o_texture handles[8] = { 11, 12, 13, 14, 21, 22, 23, 24 };
    for (int i = 0; i < N2O_TUBE_TILES; i++)
        walls[i] = (n2o_image_ref){ (uint16_t)(i < 224 ? i % 3 : 4 + (i & 3)), 0, 0.0f, 0.0f, 1.0f, 1.0f };
    CHECK(!n2o_tables_init(&tables, NULL));                                              /* the disc's own are missing */
    CHECK(!n2o_level_parse(&parsed, &tables, level, SIZE - 1, 3, false, N2O_NORMAL));    /* truncated */
    CHECK(n2o_level_parse(&parsed, &tables, level, SIZE, 3, false, N2O_NORMAL));
    CHECK(n2o_tube_build(&tube, &parsed, walls, handles));
    CHECK(mesh_ni == (SEGMENTS * 16 - 1) * 6 && mesh_nv == (SEGMENTS * 16 - 1) * 4);

    uint32_t covered = 0;
    for (int r = 0; r < tube.range_count; r++)
        covered += tube.range[r].count;
    CHECK(covered == mesh_ni);
    for (uint32_t i = 0; i < mesh_ni; i++)
        if (mesh_indices[i] >= mesh_nv) { CHECK(!"index out of range"); break; }

    for (int k = 0; k <= SEGMENTS; k++) {                                    /* frames stay orthonormal */
        const n2o_frame* f = &parsed.frame[k];
        CHECK(near(n2o_dot(f->fwd, f->right), 0.0f, 1e-4f) && near(n2o_dot(f->up, f->up), 1.0f, 1e-3f));
        CHECK(distance(n2o_cross(f->up, f->fwd), f->right) < 1e-3f);
    }
    /* The path is continuous across the lap seam, and the camera moves evenly. */
    n2o_vec3 last = n2o_level_frame(&parsed, SEGMENTS - 2, 0.0f).pos;
    for (int s = 1; s < 60; s++) {
        const n2o_vec3 p = n2o_level_frame(&parsed, SEGMENTS - 2 + s / 10, (float)(s % 10) / 10.0f).pos;
        CHECK(near(distance(p, last), N2O_TUBE_STEP / 10.0f, 2.0f));
        last = p;
    }
    for (int k = 0; k < SEGMENTS; k++) {                                    /* each step leaves along the ring's axis */
        const n2o_vec3 step = n2o_sub(parsed.frame[k + 1].pos, parsed.frame[k].pos);
        CHECK(distance(step, n2o_scale(parsed.frame[k].fwd, N2O_TUBE_STEP)) < 0.1f);
    }
    CHECK(mesh_vertices[0].normal[0] == 0 && mesh_vertices[mesh_nv - 2].normal[0] + 128 * mesh_vertices[mesh_nv - 2].normal[1] == SEGMENTS);
    static n2o_draw draws[1024];
    CHECK(n2o_tube_draws(&tube, 0, 0.0f, 16, 0, draws, 1024) == 3);                   /* one chunk, three textures */
    CHECK(n2o_tube_draws(&tube, SEGMENTS - 8, 0.5f, 16, 0, draws, 1024) == 6);        /* the end, then the next lap */
    CHECK(draws[5].model.m[2][3] == parsed.lap.m[2][3] && draws[5].path == 7.5f && draws[0].path == -(SEGMENTS - 8 + 0.5f));
    CHECK(n2o_tube_draws(&tube, 0, 0.0f, 25, 0, draws, 2) == 2);                      /* never past the caller's array */
    CHECK((draws[0].flags & N2O_DRAW_FADE_TUBE) != 0);
    /* Bright panels have ranges of their own and do not fade. */
    const uint32_t n = n2o_tube_draws(&tube, 64, 0.0f, 16, 0, draws, 1024);
    uint32_t bright = 0, faded = 0;
    for (uint32_t i = 0; i < n; i++)
        *(draws[i].flags & N2O_DRAW_FADE_TUBE ? &faded : &bright) += draws[i].index_count;
    CHECK(n == 4 && bright == 2 * 6 && faded == (16 * 16 - 2) * 6);
    /* An animated tile goes through its group of four and comes round. */
    for (int phase = 0; phase < 5; phase++) {
        const uint32_t m = n2o_tube_draws(&tube, 96, 0.0f, 16, phase, draws, 1024);
        uint32_t found = 0;
        for (uint32_t i = 0; i < m; i++)
            if (draws[i].texture >= 21) {
                CHECK(draws[i].texture == 21 + (2 + phase) % 4 && draws[i].index_count == 6);
                found++;
            }
        CHECK(m == 4 && found == 1);
    }
    n2o_tube_free(&tube);
    free(level);
}

int main(void)
{
    test_math();
    test_pack();
    test_tube();
    printf("%s: core tests, %d failed\n", failures ? "FAIL" : "PASS", failures);
    return failures != 0;
}
