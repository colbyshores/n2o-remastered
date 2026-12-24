/* Module 6 against a renderer that only takes notes. The parts about models need the converted pack
 * (build-assets/linux/n2o.pak, tools/build_port.sh assets); without it only the tunnel's shape is tested. */
#include "../../src/game/view_local.h"
#include "diff.h"
#include "n2o/game/camera.h"
#include "n2o/game/enemy.h"
#include "n2o/game/rules.h"
#include "n2o/platform.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- the renderer's notebook */

#define MESHES 1024
#define PACK_PATH "build-assets/linux/n2o.pak"
static struct { uint32_t vertices, indices; bool used; n2o_vertex *v; uint16_t *i; } mesh[MESHES];
static n2o_vertex made[N2O_MAX_DYNAMIC_VERTICES];
static uint16_t made_index[N2O_MAX_DYNAMIC_INDICES];
static uint32_t made_vertices, made_indices, meshes_made, textures_made;
static struct { uint32_t vertex, index, vertices, indices; } dynamic[8];
static uint32_t dynamics;
static bool in_frame, keep_mesh;
static n2o_vertex *kept_vertices;
static uint32_t kept_count;

void rd_size(int *w, int *h) { *w = 400; *h = 240; }
n2o_mesh rd_mesh_create(const n2o_vertex *v, uint32_t nv, const uint16_t *i, uint32_t ni)
{
    CHECK(!in_frame && nv <= 65536);
    for (uint32_t k = 0; k < ni; k++)
        if (i[k] >= nv) { CHECK(!"index past its mesh"); break; }
    if (keep_mesh) {
        kept_vertices = realloc(kept_vertices, (kept_count + nv) * sizeof *v);
        memcpy(kept_vertices + kept_count, v, nv * sizeof *v);
        kept_count += nv;
    }
    for (n2o_mesh m = 1; m < MESHES; m++)
        if (!mesh[m].used) {
            mesh[m].used = true;
            mesh[m].vertices = nv;
            mesh[m].indices = ni;
            mesh[m].v = malloc(nv * sizeof *v);
            mesh[m].i = malloc(ni * sizeof *i);
            memcpy(mesh[m].v, v, nv * sizeof *v);
            memcpy(mesh[m].i, i, ni * sizeof *i);
            meshes_made++;
            return m;
        }
    return 0;
}
void rd_mesh_destroy(n2o_mesh m) { CHECK(!in_frame && m && mesh[m].used); mesh[m].used = false; free(mesh[m].v); free(mesh[m].i); meshes_made--; }
n2o_texture rd_texture_create(const void *blob, uint32_t size, bool repeat) { (void)blob; (void)size; (void)repeat; CHECK(!in_frame); return (n2o_texture)++textures_made; }
bool plat_read_range(const char *path, uint32_t offset, void *data, uint32_t size) { (void)path; (void)offset; memset(data, 0, size); return true; }
void rd_frame_begin(const float clear[3]) { (void)clear; in_frame = true; made_vertices = made_indices = dynamics = 0; }
void rd_frame_end(void) { in_frame = false; }
n2o_mesh rd_mesh_dynamic(const n2o_vertex *v, uint32_t nv, const uint16_t *i, uint32_t ni)
{
    CHECK(in_frame && nv && ni && dynamics < 8);
    CHECK(made_vertices + nv <= N2O_MAX_DYNAMIC_VERTICES && made_indices + ni <= N2O_MAX_DYNAMIC_INDICES);
    if (made_vertices + nv > N2O_MAX_DYNAMIC_VERTICES || made_indices + ni > N2O_MAX_DYNAMIC_INDICES || dynamics == 8)
        return 0;
    for (uint32_t k = 0; k < ni; k++)
        if (i[k] >= nv) { CHECK(!"index past the made vertices"); break; }
    memcpy(made + made_vertices, v, nv * sizeof *v);
    memcpy(made_index + made_indices, i, ni * sizeof *i);
    dynamic[dynamics].vertex = made_vertices;
    dynamic[dynamics].index = made_indices;
    dynamic[dynamics].vertices = nv;
    dynamic[dynamics].indices = ni;
    made_vertices += nv;
    made_indices += ni;
    return (n2o_mesh)(0x8000u | dynamics++);
}

static bool finite_matrix(const n2o_mat34 *m)
{
    for (int i = 0; i < 12; i++)
        if (!isfinite(((const float *)m->m)[i]))
            return false;
    return true;
}
static uint32_t draws_seen;
static void check_draws(const n2o_draw *d, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++, draws_seen++) {
        const uint32_t m = d[i].mesh, have = m & 0x8000u ? ((m & 0x7FFFu) < dynamics ? dynamic[m & 0x7FFFu].indices : 0) : m < MESHES && mesh[m].used ? mesh[m].indices : 0;
        if (d[i].first_index + d[i].index_count > have || d[i].blend >= N2O_BLEND_COUNT || !finite_matrix(&d[i].model)) {
            CHECK(!"a draw outside its mesh");
            return;
        }
    }
}
void rd_draw_3d(const n2o_view *v, const n2o_draw *d, uint32_t count) { CHECK(in_frame && finite_matrix(&v->view)); check_draws(d, count); }
void rd_draw_2d(const n2o_draw *d, uint32_t count) { CHECK(in_frame); check_draws(d, count); }

/* ---------------------------------------------------------------- the rounded tunnel */

static float apart(const float a[2], const float b[2]) { return hypotf(a[0] - b[0], a[1] - b[1]); }

static void test_outline(void)
{
    float circle[16][2], square[16][2];
    for (int i = 0; i < 16; i++) {
        circle[i][0] = 600.0f * sinf((float)i * N2O_TAU / 16.0f);
        circle[i][1] = 600.0f * cosf((float)i * N2O_TAU / 16.0f);
        const int side = i / 4, along = i % 4;
        const float t = (float)along * 300.0f - 600.0f;
        square[i][0] = side == 0 ? t : side == 1 ? 600.0f : side == 2 ? -t : -600.0f;
        square[i][1] = side == 0 ? 600.0f : side == 1 ? -t : side == 2 ? -600.0f : t;
    }
    n2o_outline o;
    n2o_outline_make(&o, (const float(*)[2])circle);
    float worst = 0.0f, p[2], q[2];
    for (int i = 0; i < 16; i++) {
        n2o_outline_at(&o, i, 0.0f, p);
        CHECK(p[0] == circle[i][0] && p[1] == circle[i][1]);                      /* through every point, to the bit */
        n2o_outline_at(&o, i, 1.0f, q);
        CHECK(apart(q, circle[(i + 1) & 15]) < 0.01f);
        for (int k = 0; k <= 10; k++) {
            n2o_outline_at(&o, i, (float)k / 10.0f, p);
            worst = fmaxf(worst, fabsf(hypotf(p[0], p[1]) - 600.0f));
        }
    }
    CHECK(worst < 0.5f);                                                          /* round; the straight edges are 11.5 off */
    n2o_outline_make(&o, (const float(*)[2])square);
    for (int i = 0; i < 16; i++) {                                                /* a square stays one */
        n2o_outline_at(&o, i, 0.37f, p);
        CHECK(fabsf(fmaxf(fabsf(p[0]), fabsf(p[1])) - 600.0f) < 0.01f);
    }
}

/* Every point of a panel's rim must be a point of its neighbour's: compares the corners of all quads by place. */
static void test_tube(n2o_data *d)
{
    static n2o_tube coarse, fine;
    static n2o_image_ref walls[N2O_TUBE_TILES];
    static const n2o_texture handles[1] = { 7 };
    for (int i = 0; i < N2O_TUBE_TILES; i++)
        walls[i] = (n2o_image_ref){ 0, 0, 0.0f, 0.0f, 1.0f, 1.0f };
    keep_mesh = true;
    CHECK(n2o_tube_build(&coarse, &d->level, walls, handles));
    const uint32_t open_panels = kept_count / 4;
    const n2o_level *l = &d->level;
    uint32_t at = 0;
    float worst = 0.0f;
    for (int r = 0; r < coarse.range_count; r++)                                  /* 1x1: the original's points */
        for (int row = 0; row < N2O_TUBE_CHUNK; row++)
            for (uint32_t i = coarse.range[r].row[row]; i < coarse.range[r].row[row + 1]; i += 6, at += 4) {
                const int k = coarse.range[r].chunk * N2O_TUBE_CHUNK + row;
                const n2o_vertex *v = &kept_vertices[at];
                const n2o_vec3 o = coarse.origin[coarse.range[r].chunk];
                const n2o_vec3 p = n2o_add(o, n2o_v3(v->pos[0], v->pos[1], v->pos[2]));
                float nearest = 1e9f;
                for (int s = 0; s < 16; s++) {
                    const int16_t *q = l->shape[l->segment[k].shapes & 15][s];
                    const float scale = n2o_ring_scale(&l->segment[k]);
                    const n2o_frame *f = &l->frame[k];
                    const n2o_vec3 w = n2o_add(f->pos, n2o_sub(n2o_scale(f->right, (float)q[0] * scale), n2o_scale(f->up, (float)q[1] * scale)));
                    const n2o_vec3 e = n2o_sub(w, p);
                    nearest = fminf(nearest, n2o_dot(e, e));
                }
                worst = fmaxf(worst, nearest);
            }
    CHECK(at == kept_count && worst < 0.01f);
    n2o_tube_free(&coarse);
    for (int detail = 2; detail <= 4; detail += 2) {
        kept_count = 0;
        CHECK(n2o_tube_build_detail(&fine, l, walls, handles, detail, NULL));
        CHECK(kept_count == open_panels * (uint32_t)((detail + 1) * (detail + 1)));
        n2o_tube_free(&fine);
    }
    free(kept_vertices);
    kept_vertices = NULL;
    kept_count = 0;
    keep_mesh = false;
}

/* ---------------------------------------------------------------- a game to look at */

static n2o_pack pack;
static n2o_data data;
static n2o_game before, now;
static n2o_scene scene;

static bool open_pack(void)
{
    FILE *f = fopen(PACK_PATH, "rb");
    n2o_pack_header h;
    if (!f)
        return false;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == N2O_PACK_MAGIC;
    n2o_pack_entry *e = ok ? malloc(h.count * sizeof *e) : NULL;
    ok = e && fread(e, sizeof *e, h.count, f) == h.count;
    const uint32_t size = ok ? n2o_pack_resident_size(&h, e) : 0;
    free(e);
    void *all = ok ? malloc(size) : NULL;                                         /* kept to the end of the tests */
    fseek(f, 0, SEEK_END);
    const long whole = ftell(f);
    rewind(f);
    ok = all && fread(all, 1, size, f) == size && n2o_pack_open_partial(&pack, all, size, (size_t)whole);
    fclose(f);
    return ok;
}

static void build(float t)
{
    n2o_scene_clear(&scene);
    rd_frame_begin(scene.clear);
    for (int view = 0; view < (now.split ? 2 : 1); view++)
        n2o_view_build(&before, &now, t, view, &scene);
    n2o_hud_build(&now, &scene);
    n2o_scene_flush(&scene);
    n2o_scene_draw(&scene);
    rd_frame_end();
    CHECK(scene.world_count[0] + scene.world_count[1] <= N2O_SCENE_DRAWS && scene.flat_count <= N2O_SCENE_FLAT);
}

/* The walls are never what a full budget loses: the static ones and the panels made for this frame together close every
 * segment in view. */
static uint32_t wall_panels(void)
{
    uint32_t panels = 0;
    const uint32_t cut = (uint32_t)(n2o_the_art.tube.detail > 2 ? 2 : n2o_the_art.tube.detail);
    for (uint32_t i = 0; i < scene.world_count[0]; i++) {
        const n2o_draw *d = &scene.world[i];
        bool fixed = false;
        for (int m = 0; m < N2O_TUBE_MAX_MESHES; m++)
            fixed |= n2o_the_art.tube.mesh[m] && d->mesh == n2o_the_art.tube.mesh[m];
        if (fixed)
            panels += d->index_count / (6u * (uint32_t)(n2o_the_art.tube.detail * n2o_the_art.tube.detail));
        else if (d->blend == N2O_BLEND_OPAQUE && d->texture && d->mesh & 0x8000u && (d->flags & N2O_DRAW_TWO_SIDED) && !(d->flags & N2O_DRAW_LIT))
            for (int w = 0; w < N2O_TUBE_TILES; w++)
                if (n2o_the_art.wall[w].texture < ART_TEXTURES && n2o_the_art.texture[n2o_the_art.wall[w].texture] == d->texture) {
                    panels += d->index_count / (6u * cut * cut);
                    break;
                }
    }
    return panels;
}

static void begin(int stage, n2o_players players)
{
    n2o_game_init(&now, &data, 0x1234);
    now.help_code = -1;
    CHECK(n2o_play_start(&now, stage, players) && n2o_art_level(&now));
    n2o_view_reset();
    const n2o_input in[2] = { { 0 } };
    for (int i = 0; i < 100; i++)                                                 /* past the fly-in */
        n2o_step(&now, in);
    n2o_view_events(&now);
    before = now;
}

static void clear_objects(void)
{
    for (int i = 2; i < N2O_OBJECTS; i++)
        now.objects[i] = (n2o_object){ 0 };
    now.eggs_left = 4000;                                                         /* keeps the ring of light far away */
    n2o_view_reset();
    before = now;
}

static uint64_t hash(uint64_t h, const void *data_, size_t size)
{
    for (const uint8_t *p = data_; size--; p++)
        h = (h ^ *p) * 1099511628211ull;
    return h;
}
/* Everything a frame shows. */
static uint64_t picture(float t)
{
    build(t);
    uint64_t h = hash(14695981039346656037ull, scene.world, (scene.world_count[0] + scene.world_count[1]) * sizeof *scene.world);
    h = hash(h, scene.view, sizeof scene.view);
    h = hash(h, scene.flat, scene.flat_count * sizeof *scene.flat);
    return hash(h, made, made_vertices * sizeof *made);
}

/* The last draw that is no made-up shape and no wall: the model put there by a test. */
static n2o_vec3 model_place(void)
{
    for (uint32_t i = 0; i < scene.world_count[0]; i++)
        if (scene.world[i].mesh == n2o_the_art.model[0x1D].mesh)
            return n2o_v3(scene.world[i].model.m[0][3], scene.world[i].model.m[1][3], scene.world[i].model.m[2][3]);
    return n2o_v3(0.0f, 0.0f, -1.0f);
}
static float between(n2o_vec3 a, n2o_vec3 b) { const n2o_vec3 d = n2o_sub(a, b); return sqrtf(n2o_dot(d, d)); }

static void put(int slot, int type, int model, uint16_t flags, int32_t ahead, int lane)
{
    now.objects[slot] = (n2o_object){ .type = (uint8_t)type, .model = (int16_t)model, .flags = flags, .timer = 40, .state = 40,
                                      .z = n2o_wrap(&now, now.camera[0].z + ahead), .lane = (uint16_t)(lane & 4095) };
}

/* ---------------------------------------------------------------- between two steps */

static void test_moments(void)
{
    const n2o_input in[2] = { { .steer = 60 } };
    begin(0, N2O_ONE_PLAYER);
    before = now;
    n2o_step(&now, in);
    n2o_view_events(&now);
    const uint64_t last = picture(1.0f);                                          /* t = 1 is the state itself */
    const n2o_game keep = before;
    before = now;
    CHECK(picture(0.3f) == last);
    before = keep;
    CHECK(picture(0.5f) != last);

    static n2o_game copy[2];                                                      /* drawing changes nothing */
    copy[0] = before;
    copy[1] = now;
    build(0.5f);
    CHECK(!memcmp(&copy[0], &before, sizeof before) && !memcmp(&copy[1], &now, sizeof now));

    before.camera[0].cut++;                                                       /* a cut: only the new view */
    CHECK(picture(0.01f) == last);
    before = keep;
    before.camera[0].z = n2o_wrap(&now, now.camera[0].z - 2560);                  /* and without a mark, by its size */
    CHECK(picture(0.01f) == last);
}

static void test_object_jumps(void)
{
    begin(0, N2O_ONE_PLAYER);
    clear_objects();
    put(40, N2O_T_MUSHROOM, 0x1D, 0x830, 3000, now.floor_lane);
    before = now;
    before.objects[40].z = n2o_wrap(&now, now.objects[40].z - 100);
    build(1.0f);
    const n2o_vec3 end = model_place();
    build(0.0f);
    const n2o_vec3 start = model_place();
    build(0.5f);
    const n2o_vec3 half = model_place();
    CHECK(between(start, end) > 60.0f && between(start, end) < 140.0f);
    CHECK(fabsf(between(start, half) - between(half, end)) < 4.0f);
    before.objects[40].serial++;                                                  /* another thing in the slot */
    build(0.0f);
    CHECK(between(model_place(), end) < 0.5f);
    before.objects[40].serial--;
    before.objects[40].z = n2o_wrap(&now, now.objects[40].z - 5000);              /* no mark, but too far for one step */
    build(0.0f);
    CHECK(between(model_place(), end) < 0.5f);
    before.objects[40].z = now.objects[40].z;                                     /* the short way round the wall */
    now.objects[40].lane = 20;
    before.objects[40].lane = 4076;
    build(1.0f);
    const n2o_vec3 right = model_place();
    build(0.5f);
    const float share = between(model_place(), right);
    build(0.0f);
    CHECK(share > 0.5f && share < between(model_place(), right) && between(model_place(), right) < 120.0f);
}

/* Frames at 120 and at 30 a second, through a whole lap: the eye moves on evenly, over the seam too. */
static void test_smooth(int stage, int frames_a_step)
{
    const n2o_input in[2] = { { .steer = 20 } };
    begin(stage, N2O_ONE_PLAYER);
    now.tally[0].lives = 9;
    float worst = 0.0f;
    int laps = 0, cuts = 0;
    float last_z = 0.0f;
    bool known = false;
    for (int step = 0; step < 1500 && laps < 1; step++) {
        const int32_t z = now.camera[0].z;
        const uint8_t cut = now.camera[0].cut;
        memcpy(&before, &now, sizeof now);
        n2o_step(&now, in);
        n2o_view_events(&now);
        laps += now.camera[0].z < z - 60000;
        if (cut != now.camera[0].cut) {
            cuts++;
            known = false;
        }
        if (frames_a_step == 0) {                                                 /* 30 a second */
            if (step & 1)
                continue;
            build(1.0f);
        } else
            for (int f = 1; f <= frames_a_step; f++)
                build((float)f / (float)frames_a_step);
        /* A place fixed in the tunnel, a ring ahead: how far the eye is from it tells how it moved. */
        const float ahead = -scene.view[0].view.m[2][3], here = n2o_near(&now, (float)now.camera[0].z, last_z);
        if (known && step > 5)
            worst = fmaxf(worst, fabsf(here - last_z));
        CHECK(isfinite(ahead));
        last_z = (float)now.camera[0].z;
        known = true;
    }
    CHECK(worst > 40.0f && worst < 420.0f);
    printf("      stage %d: %d cuts, the camera moved %d at most between frames\n", stage, cuts, (int)worst);
}

static void test_seam(void)
{
    begin(1, N2O_ONE_PLAYER);
    clear_objects();
    put(40, N2O_T_MUSHROOM, 0x1D, 0x830, 0, now.floor_lane);
    n2o_vec3 last = { 0 };
    for (int i = 0; i <= 60; i++) {                                               /* 0.1 of a step at a time across it */
        const int step = i / 10;
        const int32_t a = now.tube_length - 300 + 100 * step;
        before.camera[0].z = n2o_wrap(&now, a);
        now.camera[0].z = n2o_wrap(&now, a + 100);
        now.objects[40].z = n2o_wrap(&now, a + 100 + 2000);
        before.objects[40] = now.objects[40];
        before.objects[40].z = n2o_wrap(&now, a + 2000);
        build((float)(i % 10) / 10.0f);
        const n2o_vec3 seen = n2o_mat_point(&scene.view[0].view, model_place());
        CHECK(!i || between(seen, last) < 6.0f);                                  /* it flies along with the camera */
        last = seen;
    }
}

/* ---------------------------------------------------------------- everything can be seen */

static void test_types(void)
{
    /* what the game puts into `model`, and the flags; 0 where the type decides alone */
    static const struct { uint8_t type, model; uint16_t flags; } k_types[] = {
        { 0x03, 0x01, 0x10 }, { 0x04, 0x1A, 0x10 }, { 0x05, 0x07, 0x810 }, { 0x06, 0x37, 0x830 }, { 0x07, 0x51, 0x810 }, { 0x08, 0, 0x81B },
        { 0x09, 0x04, 0x83A }, { 0x0A, 0x08, 0x83A }, { 0x0B, 0x09, 0x83A }, { 0x0C, 0x0B, 0x839 }, { 0x0D, 0x17, 0x832 }, { 0x0E, 0x37, 0x830 },
        { 0x0F, 0x32, 0x839 }, { 0x10, 0x4C, 0x050 }, { 0x11, 0x49, 0x830 }, { 0x12, 0x54, 0x830 }, { 0x13, 0, 0x83A }, { 0x14, 0x56, 0x83B },
        { 0x16, 0x4B, 0x83A }, { 0x17, 0x75, 0x83B }, { 0x18, 0, 0x830 }, { 0x19, 0x48, 0x830 }, { 0x1B, 0x69, 0x830 }, { 0x1C, 0x6A, 0x830 },
        { 0x1D, 0x52, 0x830 }, { 0x20, 0, 0x8830 }, { 0x21, 0x45, 0x810 }, { 0x23, 0x24, 0x830 }, { 0x24, 0x8C, 0x830 }, { 0x25, 0, 0x830 },
        { 0x26, 0x41, 0x830 }, { 0x27, 0, 0x810 }, { 0x28, 0x84, 0x831 }, { 0x2A, 0x80, 0x830 }, { 0x2B, 0x1B, 0x830 }, { 0x2C, 0x1C, 0x830 },
        { 0x2D, 0x1C, 0x830 }, { 0x2E, 0, 0x83B }, { 0x2F, 0, 0x83B }, { 0x31, 0x7D, 0x810 }, { 0x32, 0, 0x810 }, { 0x33, 0x62, 0x810 },
        { 0x34, 0, 0x810 }, { 0x37, 0x32, 0x05B }, { 0x3A, 0x03, 0x010 }, { 0x3B, 0x15, 0x010 }, { 0x3C, 0x16, 0x210 }, { 0x42, 0x41, 0x010 },
        { 0x43, 0x3D, 0x010 }, { 0x48, 0, 0x010 }, { 0x4A, 0, 0x01B }, { 0x51, 0, 0x010 }, { 0x5A, 0x22, 0x010 }, { 0x5E, 0x63, 0x010 },
        { 0x66, 0x63, 0x810 }, { 0x6B, 0x3E, 0x010 }, { 0x6D, 0, 0x018 }, { 0x74, 0x3F, 0x010 } };
    begin(0, N2O_ONE_PLAYER);
    clear_objects();
    const uint64_t empty = picture(1.0f);
    const uint32_t least = scene.world_count[0], points = made_vertices;
    for (size_t i = 0; i < sizeof k_types / sizeof *k_types; i++) {
        put(40, k_types[i].type, k_types[i].model, k_types[i].flags, 2600, now.floor_lane + 300);
        before = now;
        const uint64_t seen = picture(1.0f);
        /* light on the wall alone would not do: something must stand there, so there are more draws or many more points */
        if (seen == empty || (scene.world_count[0] <= least && made_vertices < points + 4)) {
            printf("    type %02X is not seen\n", k_types[i].type);
            CHECK(!"an object that is not drawn");
        }
    }
    for (int type = 0; type < N2O_T_COUNT; type++) {                              /* every real type is in the list, or known */
        bool listed = type == N2O_T_NONE || type == N2O_T_SHIP1 || type == N2O_T_SHIP2 || type == N2O_T_ENEMY_22 || n2o_type_is_effect(type) ||
                      type == N2O_T_OFFSPRING_BORN;                               /* never seen: it is the widow's burst until it lands */
        for (size_t i = 0; i < sizeof k_types / sizeof *k_types; i++)
            listed |= k_types[i].type == type;
        static const uint8_t k_unused[] = { 0x15, 0x1A, 0x1F, 0x22, 0x29, 0x35, 0x39, 0x44, 0x50, 0x54, 0x62, 0x6A };
        CHECK(listed || memchr(k_unused, type, sizeof k_unused));
    }
    clear_objects();
    int unseen = 0;
    for (int type = 0; type < N2O_T_COUNT; type++) {
        if (!n2o_type_is_effect(type) || type == N2O_T_TERMITE_BOLT || type == N2O_T_FX_LETTER || type == N2O_T_FX_BONUS_END ||
            type == N2O_T_FX_FIREFLY_LIGHT || type == N2O_T_FX_MOSQUITO_SPRAY ||
            type == N2O_T_FX_CRASH_GLOW)                                              /* drawn with others, or not at all */
            continue;
        n2o_view_reset();
        n2o_events_clear(&now);
        n2o_emit_effect_at(&now, type, n2o_wrap(&now, now.camera[0].z + 2600), now.floor_lane + 300, 0, type == N2O_T_FX_MUSHROOM ? 0x52 : type == N2O_T_FX_BEETLE ? 0x1D : 1);
        n2o_view_events(&now);
        n2o_events_clear(&now);
        uint32_t most = 0;
        for (int age = 0; age < 40; age++) {
            now.clock++;
            before = now;
            n2o_view_events(&now);
            build(1.0f);
            const uint32_t seen = made_vertices + (scene.world_count[0] > least ? 4 : 0);
            most = seen > most ? seen : most;
        }
        if (most < points + 4) {
            printf("    effect %02X is not seen\n", type);
            unseen++;
        }
        for (int age = 0; age < 260; age++) {                                     /* and every effect ends */
            now.clock++;
            n2o_view_events(&now);
        }
        before = now;
        build(1.0f);
        CHECK(made_vertices < points + 40);                                       /* the engine's flame varies */
    }
    CHECK(!unseen);
}

/* ---------------------------------------------------------------- no hole in the wall beside the camera */

static bool is_wall(const n2o_draw *d)
{
    for (int m = 0; m < N2O_TUBE_MAX_MESHES; m++)
        if (n2o_the_art.tube.mesh[m] && d->mesh == n2o_the_art.tube.mesh[m])
            return true;
    return d->mesh & 0x8000u && d->blend == N2O_BLEND_OPAQUE && d->texture;
}

/* Does the line of sight (x, y, 1) meet the triangle? In the eye's own space. */
static bool meets(float x, float y, const n2o_vec3 p[3])
{
    const n2o_vec3 d = { x, y, 1.0f }, e = n2o_sub(p[1], p[0]), f = n2o_sub(p[2], p[0]), h = n2o_cross(d, f);
    const float a = n2o_dot(e, h);
    if (fabsf(a) < 1e-6f)
        return false;
    const n2o_vec3 s = n2o_scale(p[0], -1.0f), q = n2o_cross(s, e);
    const float u = n2o_dot(s, h) / a, v = n2o_dot(d, q) / a, slack = 1e-3f;
    return u >= -slack && v >= -slack && u + v <= 1.0f + slack && n2o_dot(f, q) / a > 0.0f;
}

/* A line of sight may run along the whole tunnel, through a bend, into the dark: at ring 22 it is still inside. One
 * that left through a hole beside the camera is far outside by then. */
static bool looks_along(float x, float y, int view)
{
    const n2o_view *v = &scene.view[view];
    const float ring = (float)(now.camera[view].z >> 9) + 22.0f, z = ring * 512.0f;
    const n2o_frame here = n2o_path_at(&now, (float)now.camera[view].z), there = n2o_path_at(&now, z);
    const n2o_vec3 to = n2o_sub(there.pos, here.pos);                             /* the view's own origin is the path at the camera */
    const n2o_vec3 tip = n2o_mat_point(&v->view, to), edge = n2o_mat_point(&v->view, n2o_add(to, there.fwd));
    const n2o_vec3 fwd = n2o_sub(edge, tip), d = { x, y, 1.0f };
    const n2o_vec3 off = n2o_sub(n2o_scale(d, n2o_dot(tip, fwd) / n2o_dot(d, fwd)), tip);
    float widest = 0.0f;
    for (int lane = 0; lane < 4096; lane += 256)
        widest = fmaxf(widest, n2o_wall_at(&now, z >= (float)now.tube_length ? z - (float)now.tube_length : z, (float)lane).radius);
    return n2o_dot(off, off) < widest * widest;
}

enum { RIM = 72 };
/* How many of the lines of sight along the rim of the picture, at three widths of screen, leave the tube. */
static int holes(int view)
{
    static const float k_wide[3] = { 400.0f / 240.0f, 16.0f / 9.0f, 21.0f / 9.0f };
    float x[RIM], y[RIM];
    bool closed[RIM] = { false };
    const n2o_view *v = &scene.view[view];
    for (int i = 0; i < RIM; i++) {
        const int side = i / 6 % 4;
        const float along = (float)(i % 6) / 3.0f - 1.0f, wide = k_wide[i / 24] * (now.split ? 0.5f : 1.0f);
        const float sx = side == 0 ? along : side == 1 ? 1.0f : side == 2 ? -along : -1.0f, sy = side == 0 ? 1.0f : side == 1 ? -along : side == 2 ? -1.0f : along;
        x[i] = sx * wide * v->tan_half_fov_y;
        y[i] = sy * v->tan_half_fov_y;
    }
    const uint32_t from = view ? scene.world_count[0] : 0;
    for (uint32_t n = from; n < from + scene.world_count[view]; n++) {
        const n2o_draw *d = &scene.world[n];
        if (!is_wall(d))
            continue;
        const bool own = !(d->mesh & 0x8000u);
        const uint32_t m = d->mesh & 0x7FFFu;
        const n2o_vertex *vertices = own ? mesh[m].v : &made[dynamic[m].vertex];
        const uint16_t *indices = own ? mesh[m].i : &made_index[dynamic[m].index];
        const n2o_mat34 all = n2o_mat_mul(&v->view, &d->model);
        for (uint32_t t = d->first_index; t < d->first_index + d->index_count; t += 3) {
            n2o_vec3 p[3];
            for (int k = 0; k < 3; k++) {
                const float *q = vertices[indices[t + (uint32_t)k]].pos;
                p[k] = n2o_mat_point(&all, n2o_v3(q[0], q[1], q[2]));
            }
            if ((p[0].z < 0.0f && p[1].z < 0.0f && p[2].z < 0.0f) || (p[0].z > 12000.0f && p[1].z > 12000.0f))
                continue;
            for (int i = 0; i < RIM; i++)
                closed[i] = closed[i] || meets(x[i], y[i], p);
        }
    }
    int open = 0;
    for (int i = 0; i < RIM; i++)
        open += !closed[i] && !looks_along(x[i], y[i], view);
    return open;
}

static bool closed_here(int view)
{
    for (int r = -4; r < N2O_TUBE_VIEW; r++)
        for (int i = 0; i < N2O_TUBE_SIDES; i++)
            if (data.level.panel[((now.camera[view].z >> 9) + r + now.segments) % now.segments][i].flags & N2O_PANEL_OPEN)
                return false;
    return true;
}

typedef enum { FLY_CHASE, FLY_COCKPIT, FLY_SHARED, FLY_SPLIT, FLY_TITLE, FLY_IN, FLY_WAYS } flight;

static void test_closed(int stage, flight how, int steps)
{
    static const char *const k_name[FLY_WAYS] = { "chase", "cockpit", "shared", "split", "title", "fly-in" };
    n2o_game_init(&now, &data, 0x4321);
    now.help_code = -1;
    CHECK(n2o_play_start(&now, stage, how == FLY_SHARED ? N2O_TWO_SHARED : how == FLY_SPLIT ? N2O_TWO_SPLIT : N2O_ONE_PLAYER) && n2o_art_level(&now));
    if (how == FLY_TITLE)
        n2o_attract_set(&now, true);
    n2o_view_reset();
    int looked = 0, open = 0;
    float back = 0.0f;
    for (int step = 0; step < steps; step++) {
        n2o_input in[2] = { { .steer = (int16_t)(step / 70 % 3 * 90 - 90) }, { .steer = (int16_t)(step / 110 % 3 * 80 - 80) } };
        if (how == FLY_COCKPIT)
            in[0].held = N2O_ACT_ZOOM_IN;
        now.tally[0].lives = 5;
        now.tally[1].lives = how == FLY_SHARED || how == FLY_SPLIT ? 5 : 0;
        before = now;
        n2o_step(&now, in);
        n2o_view_events(&now);
        if (step % (how == FLY_IN ? 5 : 37))
            continue;
        build(0.5f);
        for (int view = 0; view < (now.split ? 2 : 1); view++) {
            back = fminf(back, now.camera[view].eye[2]);
            if (!closed_here(view))
                continue;
            looked++;
            const int lost = holes(view);
            if (lost && open < 3)
                printf("    stage %d, %s, step %d, view %d: %d of %d lines of sight leave the tube\n", stage, k_name[how], step, view, lost, RIM);
            open += lost;
        }
    }
    CHECK(looked > 0 && !open);
    printf("      stage %d, %s: %d pictures without a hole, the eye at most %d back\n", stage, k_name[how], looked, (int)-back);
}

/* ---------------------------------------------------------------- everything at once */

static void test_budget(int stage, n2o_players players)
{
    begin(stage, players);
    static const uint8_t k_costly[8][2] = { { 0x4B, 0x16 }, { 0x04, 0x09 }, { 0, 0x20 }, { 0x75, 0x17 }, { 0, 0x32 }, { 0, 0x25 }, { 0, 0x48 }, { 0, 0x13 } };
    for (int i = 2; i < N2O_OBJECTS; i++)
        put(i, k_costly[i & 7][1], k_costly[i & 7][0], i & 16 ? 0x8830 : 0x830, 400 + 80 * i, i * 311);
    for (int i = 0; i < N2O_EVENTS_MAX; i++) {
        static const uint8_t k_fx[6] = { N2O_T_FX_TARANTULA, N2O_T_FX_CRASH_BLAST, N2O_T_FX_MUSHROOM, N2O_T_FX_EGG, N2O_T_FX_CHAIN_HIT, N2O_T_FX_LOUSE };
        n2o_emit_effect_at(&now, k_fx[i % 6], n2o_wrap(&now, now.camera[0].z + 500 + 60 * i), i * 173, 0, 100);
    }
    now.clock++;
    n2o_view_events(&now);
    now.life_flash[0] = now.life_flash[1] = 100;
    now.shake = 50;
    now.dazzle[0] = 64;
    for (int i = 0; i < 2; i++) {
        now.tally[i] = (n2o_tally){ .score = 9999999, .coins = 999, .lives = 30, .stars = 13 };
        now.player[i].firewalls = now.player[i].shields = now.player[i].ammo = now.player[i].ammo2 = 99;
        now.player[i].shield_time = 4500;
    }
    before = now;
    for (int age = 0; age < 12; age++) {
        now.clock += 1;
        n2o_view_events(&now);
        build(0.5f);
        uint32_t closed = 0;
        const int behind = (int)(-now.camera[0].eye[2] / 512.0f) + 2, first = (now.camera[0].z >> 9) - behind + now.segments;
        for (int r = 0; r < N2O_TUBE_VIEW + behind; r++)
            for (int i = 0; i < N2O_TUBE_SIDES; i++)
                closed += !(data.level.panel[(first + r) % now.segments][i].flags & N2O_PANEL_OPEN);
        CHECK(wall_panels() == closed);
    }
    printf("      stage %d, %d views, pools full: %u + %u draws, %u points made of %u\n", stage, now.split ? 2 : 1,
           (unsigned)(scene.world_count[0] + scene.world_count[1]), (unsigned)scene.flat_count, (unsigned)made_vertices, N2O_MAX_DYNAMIC_VERTICES);
}

/* A real stretch of play on a level: what a busy scene costs, and that nothing falls over. */
static void test_play(int stage)
{
    begin(stage, N2O_ONE_PLAYER);
    uint32_t draws = 0, points = 0;
    for (int step = 0; step < 900; step++) {
        const n2o_input in[2] = { { .steer = (int16_t)(step / 90 % 3 * 50 - 50), .held = N2O_ACT_LASER,
                                    .pressed = step % 120 == 0 ? N2O_ACT_SPECIAL : step % 333 == 0 ? N2O_ACT_FIREWALL : 0 } };
        now.tally[0].lives = 5;
        now.player[0].ammo = 9;
        now.player[0].weapon = (uint8_t)(step / 120 % 9);
        before = now;
        n2o_step(&now, in);
        n2o_view_events(&now);
        build(0.5f);
        if (scene.world_count[0] + scene.flat_count > draws)
            draws = scene.world_count[0] + scene.flat_count;
        points = made_vertices > points ? made_vertices : points;
    }
    printf("      stage %d, 900 steps: %u draws and %u points made at most\n", stage, (unsigned)draws, (unsigned)points);
}

static void test_hud(void)
{
    begin(6, N2O_TWO_SHARED);
    for (int i = 0; i < 2; i++) {
        now.tally[i] = (n2o_tally){ .score = 1234567, .coins = 987, .lives = 5, .stars = 6 };
        now.player[i].firewalls = 3;
        now.player[i].ammo = 12;
    }
    before = now;
    build(1.0f);
    float low = 1e9f, high = -1e9f;
    for (uint32_t i = 0; i < dynamic[dynamics - 1].vertices; i++) {
        const n2o_vertex *v = &made[dynamic[dynamics - 1].vertex + i];
        low = fminf(low, v->pos[0]);
        high = fmaxf(high, v->pos[0]);
        CHECK(v->pos[1] >= 0.0f && v->pos[1] <= 240.0f);
    }
    CHECK(low >= -40.0f && high <= 360.0f);                                       /* a 400 wide screen shows -40 to 360 */
    CHECK(low < 0.0f && high > 320.0f);                                           /* and its sides are used */
}

int main(void)
{
    test_outline();
    if (n2o_diff_available()) {
        n2o_data *d = n2o_diff_data();
        static n2o_game g;
        n2o_game_init(&g, d, 1);
        CHECK(n2o_level_load(&g, 0, 0, N2O_NORMAL));
        test_tube(d);
    }
    if (!open_pack())
        printf("no " PACK_PATH ": models, effects and play are not tested\n");
    else {
        n2o_data_init(&data, &pack);
        CHECK(n2o_art_load(&pack));
        test_moments();
        test_object_jumps();
        test_seam();
        test_types();
        test_smooth(0, 2);
        test_smooth(11, 0);
        test_closed(0, FLY_TITLE, 2400);
        test_closed(0, FLY_CHASE, 1200);
        test_closed(1, FLY_COCKPIT, 1200);
        test_closed(1, FLY_SHARED, 1200);
        test_closed(2, FLY_SPLIT, 1200);
        test_closed(3, FLY_CHASE, 700);
        test_closed(11, FLY_TITLE, 1500);
        test_closed(4, FLY_IN, 80);
        test_budget(0, N2O_ONE_PLAYER);
        test_budget(3, N2O_ONE_PLAYER);
        test_budget(10, N2O_TWO_SPLIT);
        test_play(5);
        test_play(11);
        test_hud();
        n2o_art_free();
        CHECK(meshes_made == 0);
        free((void *)(uintptr_t)pack.base);
    }
    printf("%s: view, %d failed\n", n2o_failures ? "FAILED" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
