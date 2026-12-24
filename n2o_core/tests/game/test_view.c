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
#define LOOK_PATH "build-test/look/linux/n2o.pak"   /* the same with made-up detailed models and old textures: make_look.c */
static struct { uint32_t vertices, indices; bool used, moving, walls; n2o_vertex *v; uint16_t *i; n2o_wall_vertex *w; } mesh[MESHES];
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
            mesh[m].moving = mesh[m].walls = false;
            mesh[m].w = NULL;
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
static uint32_t handles_past;                /* vertices that follow a handle no model has */
n2o_mesh rd_mesh_create_moving(const n2o_hd_vertex *v, uint32_t nv, const uint16_t *i, uint32_t ni)
{
    n2o_vertex *plain = malloc(nv * sizeof *plain);
    for (uint32_t k = 0; k < nv; k++) {
        plain[k] = v[k].v;
        for (int h = 0; h < 2; h++)
            handles_past += v[k].handle[h] != 255 && v[k].handle[h] >= N2O_MAX_HANDLES;
    }
    const n2o_mesh m = rd_mesh_create(plain, nv, i, ni);
    free(plain);
    if (m)
        mesh[m].moving = true;
    return m;
}
n2o_mesh rd_mesh_create_walls(const n2o_wall_vertex *v, uint32_t nv, const uint16_t *i, uint32_t ni)
{
    n2o_vertex *plain = malloc(nv * sizeof *plain);
    for (uint32_t k = 0; k < nv; k++) {
        plain[k] = v[k].v;
        handles_past += v[k].right[3] < 0 || v[k].right[3] >= N2O_WALL_PLACES || v[k].down[3] < 0 || v[k].down[3] > 3 * (N2O_WALL_ROWS - 1);
    }
    const n2o_mesh m = rd_mesh_create(plain, nv, i, ni);
    free(plain);
    if (m) {
        mesh[m].walls = true;
        mesh[m].w = malloc(nv * sizeof *v);
        memcpy(mesh[m].w, v, nv * sizeof *v);
    }
    return m;
}
void rd_mesh_destroy(n2o_mesh m) { CHECK(!in_frame && m && mesh[m].used); mesh[m].used = false; free(mesh[m].v); free(mesh[m].i); free(mesh[m].w); meshes_made--; }
enum { TEXTURES = 2048 };
static uint8_t texture_kind[TEXTURES];      /* 0 free, 1 filtered, 2 plain */
static n2o_texture make_texture(uint8_t kind)
{
    CHECK(!in_frame);
    for (int t = 1; t < TEXTURES; t++)
        if (!texture_kind[t]) {
            texture_kind[t] = kind;
            textures_made++;
            return (n2o_texture)t;
        }
    return 0;
}
n2o_texture rd_texture_create(const void *blob, uint32_t size, bool repeat) { (void)blob; (void)size; (void)repeat; return make_texture(1); }
n2o_texture rd_texture_create_plain(const void *blob, uint32_t size, bool repeat) { (void)blob; (void)size; (void)repeat; return make_texture(2); }
void rd_texture_destroy(n2o_texture t) { CHECK(!in_frame && t && texture_kind[t]); texture_kind[t] = 0; textures_made--; }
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
        const bool handles = !d[i].handles || (!(m & 0x8000u) && d[i].handle_count && ((mesh[m].moving && d[i].handle_count <= N2O_MAX_HANDLES) ||
                                                              (mesh[m].walls && d[i].handle_count == N2O_WALL_PLACES)));
        CHECK(!d[i].rows || (!(m & 0x8000u) && mesh[m].walls));
        if (d[i].first_index + d[i].index_count > have || d[i].blend >= N2O_BLEND_COUNT || !finite_matrix(&d[i].model) || !handles ||
            (d[i].texture && !texture_kind[d[i].texture])) {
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

static bool open_pack(const char *path)
{
    FILE *f = fopen(path, "rb");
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
    for (uint32_t i = 0; i < scene.world_count[0]; i++)
        h = hash(h, scene.world[i].handles, scene.world[i].handles ? scene.world[i].handle_count * sizeof(n2o_vec3) : 0);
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
    const n2o_look original_models = { .models = 1 }, usual = { 0 };             /* model_place knows its mesh */
    n2o_art_look(&original_models);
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
    n2o_art_look(&usual);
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

/* Where the vertex that index `n` of a draw names is drawn, before the camera's matrix: what render.h says of it. */
static n2o_vec3 drawn_at(const n2o_draw *d, uint32_t n, float *weight)
{
    const uint32_t m = d->mesh & 0x7FFFu;
    const bool own = !(d->mesh & 0x8000u);
    const uint32_t i = own ? mesh[m].i[n] : made_index[dynamic[m].index + n];
    const n2o_vertex *v = own ? &mesh[m].v[i] : &made[dynamic[m].vertex + i];
    n2o_vec3 p = { v->pos[0], v->pos[1], v->pos[2] };
    *weight = (float)v->normal[3] / 127.0f;
    if (own && mesh[m].walls) {
        const n2o_wall_vertex *w = &mesh[m].w[i];
        const n2o_vec3 by = d->handles ? d->handles[w->right[3]] : n2o_v3(0.0f, 0.0f, 0.0f);
        p = n2o_add(p, n2o_scale(n2o_v3(w->right[0], w->right[1], w->right[2]), by.x / N2O_AXIS_ONE));
        p = n2o_add(p, n2o_scale(n2o_v3(w->down[0], w->down[1], w->down[2]), by.y / N2O_AXIS_ONE));
        if (d->rows)
            p = n2o_mat_point(&d->rows[w->down[3] / 3], p);
    }
    return n2o_mat_point(&d->model, p);
}

/* The points of a wall that moves are where the rules have the wall at that moment, so that what stands on it does. */
static void test_walls_follow(int stage, int flat)
{
    const n2o_look look = { .walls = flat != 0 };
    n2o_art_look(&look);
    begin(stage, N2O_ONE_PLAYER);
    float worst = 0.0f, moved = 0.0f;
    uint32_t looked = 0, bent = 0;
    for (int step = 0; step < 1500; step++) {
        const n2o_input in[2] = { { 0 } };
        now.tally[0].lives = 5;
        n2o_step(&now, in);
        n2o_view_events(&now);
        if (step % 61 || now.camera[0].z < 8 * N2O_SEGMENT)
            continue;
        before = now;
        build(1.0f);
        const n2o_vec3 origin = n2o_path_at(&now, (float)now.camera[0].z).pos;
        for (uint32_t n = 0; n < scene.world_count[0]; n++) {
            const n2o_draw *d = &scene.world[n];
            if (d->mesh & 0x8000u || !mesh[d->mesh].walls)
                continue;
            bent += d->rows != NULL;
            for (uint32_t i = d->first_index; i < d->first_index + d->index_count; i++) {
                const n2o_wall_vertex *w = &mesh[d->mesh].w[mesh[d->mesh].i[i]];
                if (w->v.normal[2] || w->right[3] & 1)
                    continue;                                                     /* between the original's points */
                const int ring = w->v.normal[0] + 128 * w->v.normal[1];
                const float z = floorf(((float)now.camera[0].z / 512.0f) + (float)ring + d->path + 0.5f) * 512.0f;     /* on into the next lap */
                float weight;
                const n2o_vec3 p = drawn_at(d, i, &weight);
                const n2o_segment *s = &data.level.segment[ring % now.segments];
                const int16_t *q = now.shape[s->shapes & 15][w->right[3] / 2];
                const n2o_frame f = n2o_path_at(&now, z);
                const float scale = n2o_ring_scale(s);
                const n2o_vec3 want = n2o_sub(n2o_add(f.pos, n2o_sub(n2o_scale(f.right, (float)q[0] * scale), n2o_scale(f.up, (float)q[1] * scale))), origin);
                worst = fmaxf(worst, between(p, want));
                moved = fmaxf(moved, d->handles ? fabsf(d->handles[w->right[3]].x) + fabsf(d->handles[w->right[3]].y) : 0.0f);
                looked++;
            }
        }
    }
    if (worst >= 1.0f || looked < 1000 || moved < 10.0f)
        printf("    stage %d: %u points, at most %d hundredths from the wall, the outline moves by %d\n", stage, (unsigned)looked, (int)(worst * 100.0f), (int)moved);
    CHECK(worst < 1.0f && looked > 1000 && moved > 10.0f && (bent > 0) == (stage % 15 == 11));
    n2o_art_look(&(n2o_look){ 0 });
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
        x[i] = sx * wide * v->tan_half_fov_y / (v->squeeze > 0.0f ? v->squeeze : 1.0f);
        y[i] = sy * v->tan_half_fov_y;
    }
    const uint32_t from = view ? scene.world_count[0] : 0;
    for (uint32_t n = from; n < from + scene.world_count[view]; n++) {
        const n2o_draw *d = &scene.world[n];
        if (!is_wall(d))
            continue;
        for (uint32_t t = d->first_index; t < d->first_index + d->index_count; t += 3) {
            n2o_vec3 p[3];
            for (int k = 0; k < 3; k++) {
                float weight;
                p[k] = n2o_mat_point(&v->view, drawn_at(d, t + (uint32_t)k, &weight));
                if (d->flags & N2O_DRAW_WAVE && p[k].z >= 128.0f) {
                    const float by = weight * v->wave[3] * p[k].z, sx = v->wave[0] * p[k].y / p[k].z + v->wave[1], sy = v->wave[0] * p[k].x / p[k].z + v->wave[2];
                    p[k].x -= by * n2o_fast_sin(4096.0f * sx);
                    p[k].y -= by * n2o_fast_sin(4096.0f * sy);
                }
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
        if (step % (how == FLY_IN ? 5 : 37) || (now.state == N2O_STATE_MENU && now.entry < 32))     /* 800440DC: five rings at first, and wires */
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
    for (int i = 0; i < 60; i++) {          /* until the dials have come up */
        now.clock++;
        n2o_view_events(&now);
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

/* ---------------------------------------------------------------- parts that move, on the GPU */

/* The points of a model as the renderer would place them, against the table of what moves. */
static void test_handles(void)
{
    static const uint8_t k_moving[] = { 0x46, 0x75, 0x55, 0x4A, 0x4B, 0x54, 0x22, 0x04, 0x08, 0x09, 0x32, 0x33, 0x34, 0x4C, 0x4D, 0x4E, 0x48, 0x49, 0x7A };
    const n2o_look original_models = { .models = 1 }, usual = { 0 };             /* the pack may have detailed ones */
    n2o_art_look(&original_models);
    begin(0, N2O_ONE_PLAYER);
    clear_objects();
    build(1.0f);
    const uint32_t least = made_vertices;
    int most = 0;
    for (size_t i = 0; i < sizeof k_moving; i++) {
        const art_model *m = &n2o_the_art.model[k_moving[i]];
        CHECK(m->group && m->groups && m->groups <= N2O_MAX_HANDLES && mesh[m->mesh].moving);
        most = m->groups > most ? m->groups : most;
        put(40, N2O_T_MUSHROOM, k_moving[i], 0x830, 2600, now.floor_lane);
        now.objects[40].timer = 7;
        before = now;
        build(1.0f);
        int seen = 0;
        for (uint32_t d = 0; d < scene.world_count[0]; d++)
            seen += scene.world[d].mesh == m->mesh && scene.world[d].handles && scene.world[d].handle_count == m->groups;
        CHECK(seen > 0);
        CHECK(made_vertices < least + 200);                                       /* its lines at most, no copy of the model */
    }
    CHECK(most == N2O_MAX_HANDLES);                                               /* the Colorado beetle's shell */
    clear_objects();
    n2o_art_look(&usual);
}

/* ---------------------------------------------------------------- near, middle and far */

static void test_lod_parse(void)
{
    const n2o_lods old = n2o_lod_default(true);
    n2o_lods l = old;
    CHECK(old.normal.triangles[0] == 1200 && old.normal.triangles[2] == 300 && old.boss.triangles[0] == 1200 && old.boss.triangles[2] == 300);
    CHECK(n2o_lod_default(false).normal.triangles[0] == 1200 && n2o_lod_default(false).normal.triangles[2] == 600);
    CHECK(n2o_lod_parse("1200/300/0:50/20x3", &l) && l.normal.triangles[0] == 1200 && l.normal.triangles[1] == 300 && l.normal.triangles[2] == 0 &&
          l.normal.pixels[0] == 50 && l.normal.pixels[1] == 20 && l.normal.most_near == 3 && !memcmp(&l.boss, &old.boss, sizeof l.boss));
    CHECK(n2o_lod_parse("600,x2", &l) && l.normal.triangles[2] == 600 && l.normal.pixels[0] == 50 && l.boss.most_near == 2 && l.boss.triangles[1] == 600);
    CHECK(n2o_lod_parse("", &l));
    static const char *const k_wrong[] = { "x", "600/", "1/2/3/4", "600:9", "600:10/20", "600x999", "600 ", "600,,", "abc", "99999", ":", "600,1200/y" };
    const n2o_lods keep = l;
    for (size_t i = 0; i < sizeof k_wrong / sizeof *k_wrong; i++) {
        if (n2o_lod_parse(k_wrong[i], &l))
            printf("    \"%s\" was understood\n", k_wrong[i]);
        CHECK(!n2o_lod_parse(k_wrong[i], &l) && !memcmp(&l, &keep, sizeof l));
    }
    CHECK(!n2o_lod_parse(NULL, &l));
}

/* What an object in slot 40 is drawn with: 0 the original, else about how many triangles. */
static int drawn_with(int model)
{
    build(1.0f);
    const art_model *m = &n2o_the_art.model[model];
    int found = -1;
    for (uint32_t i = 0; i < scene.world_count[0]; i++) {
        if (scene.world[i].mesh == m->mesh)
            found = 0;
        for (int k = 0; m->hd && k < m->hd->lods; k++)
            if (scene.world[i].mesh == m->hd->lod[k].mesh)
                found = (int)m->hd->lod[k].index_count / 3;
    }
    return found > 1100 ? 1200 : found > 550 ? 600 : found > 250 ? 300 : found;
}

static void set_lods(const char *text)
{
    n2o_lods l = n2o_lod_default(true);
    CHECK(n2o_lod_parse(text, &l));
    n2o_lod_set(&l);
    n2o_lod_forget();
}

static int32_t at_pixels(float pixels)      /* how far ahead a beetle is that large */
{
    const float h = 120.0f / scene.view[0].tan_half_fov_y;
    return (int32_t)(2.0f * n2o_the_art.model[0x04].radius * h / pixels) + (int32_t)now.camera[0].eye[2];
}

static void test_lod_levels(void)
{
    begin(0, N2O_ONE_PLAYER);
    clear_objects();
    build(1.0f);
    CHECK(!n2o_look_missing() && n2o_the_art.model[0x04].hd && n2o_the_art.model[0x04].hd->lods == 3 && !n2o_the_art.model[0x22].hd);
    CHECK(n2o_the_art.model[0x04].hd->own_image >= 0 && n2o_model_texture(n2o_the_art.model[0x04].hd, ART_OWN_IMAGE) &&
          !n2o_model_texture(NULL, ART_OWN_IMAGE));

    /* By size, and with a margin on both sides of a threshold. */
    static const struct { float pixels; int fresh, from_near, from_far; } k_size[] = {
        { 160, 600, 600, 600 }, { 104, 600, 600, 300 }, { 88, 300, 600, 300 }, { 76, 300, 300, 300 }, { 44, 300, 300, 0 }, { 37, 0, 300, 0 }, { 28, 0, 0, 0 } };
    set_lods("600/300/0:96/40x8");
    for (size_t i = 0; i < sizeof k_size / sizeof *k_size; i++)
        for (int from = 0; from < 3; from++) {
            put(40, N2O_T_MUSHROOM, 0x04, 0x830, at_pixels(from == 1 ? 240.0f : 22.0f), now.floor_lane);
            now.objects[40].serial = (uint8_t)(i * 3 + (size_t)from);
            before = now;
            const int32_t there = n2o_wrap(&now, now.camera[0].z + at_pixels(k_size[i].pixels));
            if (from) {
                CHECK(drawn_with(0x04) == (from == 1 ? 600 : 0));
                for (int step = 1; step <= 40; step++) {                          /* flown there, not put there */
                    before = now;
                    now.objects[40].z += (there - now.objects[40].z) / (41 - step);
                    build(1.0f);
                }
            }
            now.objects[40].z = there;
            before = now;
            const int got = drawn_with(0x04), want = from == 0 ? k_size[i].fresh : from == 1 ? k_size[i].from_near : k_size[i].from_far;
            if (got != want)
                printf("    %d pixels from %d: %d, not %d\n", (int)k_size[i].pixels, from, got, want);
            CHECK(got == want);
            CHECK(drawn_with(0x04) == want);                                      /* and it stays */
        }

    /* Trembling at a threshold changes nothing; another object in the slot starts anew. */
    put(40, N2O_T_MUSHROOM, 0x04, 0x830, at_pixels(120.0f), now.floor_lane);
    before = now;
    CHECK(drawn_with(0x04) == 600);
    for (int i = 0; i < 20; i++) {
        now.objects[40].z = n2o_wrap(&now, now.camera[0].z + at_pixels(i & 1 ? 100.0f : 90.0f));
        before = now;
        CHECK(drawn_with(0x04) == 600);
    }
    now.objects[40].z = n2o_wrap(&now, now.camera[0].z + at_pixels(92.0f));
    now.objects[40].serial++;
    before = now;
    CHECK(drawn_with(0x04) == 300);

    /* No more than so many near, the nearest first, and always the same ones. */
    set_lods("600/300/0:30/10x3");
    clear_objects();
    for (int i = 0; i < 8; i++) {
        put(40 + i, N2O_T_MUSHROOM, 0x04, 0x830, at_pixels(90.0f - 6.0f * (float)i), now.floor_lane + 400 * i);
        now.objects[40 + i].serial = (uint8_t)(200 + i);
    }
    before = now;
    for (int again = 0; again < 3; again++) {
        build(1.0f);
        int near = 0, middle = 0;
        const art_hd *hd = n2o_the_art.model[0x04].hd;
        float farthest_near = 0.0f, nearest_middle = 1e9f;
        for (uint32_t i = 0; i < scene.world_count[0]; i++) {
            const n2o_draw *d = &scene.world[i];
            const float z = n2o_mat_point(&scene.view[0].view, n2o_v3(d->model.m[0][3], d->model.m[1][3], d->model.m[2][3])).z;
            if (d->mesh == hd->lod[1].mesh && ++near)
                farthest_near = fmaxf(farthest_near, z);
            if (d->mesh == hd->lod[2].mesh && ++middle)
                nearest_middle = fminf(nearest_middle, z);
        }
        CHECK(near == 3 * hd->lod[1].range_count && middle == 5 * hd->lod[2].range_count && farthest_near < nearest_middle);
    }

    /* Bosses have a chain of their own and are twice as large. */
    set_lods("0:48/20,1200/600/300:60/30x4");
    clear_objects();
    put(40, N2O_T_MUSHROOM, 0x04, 0x830, at_pixels(35.0f), now.floor_lane);
    before = now;
    CHECK(drawn_with(0x04) == 0);
    now.objects[40].boss = 1;
    now.objects[40].serial++;
    before = now;
    CHECK(drawn_with(0x04) == 1200);

    /* The whole chain of the setting, at one size. */
    static const struct { const char *text; int got; } k_chain[] = { { "0", 0 }, { "300", 300 }, { "600/300/0", 600 }, { "600", 600 }, { "1200/600/300", 1200 }, { "1200", 1200 } };
    clear_objects();
    put(40, N2O_T_MUSHROOM, 0x04, 0x830, at_pixels(100.0f), now.floor_lane);
    before = now;
    for (size_t i = 0; i < sizeof k_chain / sizeof *k_chain; i++) {
        set_lods(k_chain[i].text);
        CHECK(drawn_with(0x04) == k_chain[i].got);
    }
    clear_objects();
}

/* A model without a detailed version, or without the wanted one. */
static void test_lod_missing(void)
{
    set_lods("1200");
    put(40, N2O_T_MUSHROOM, 0x1D, 0x830, 1500, now.floor_lane);
    before = now;
    CHECK(!n2o_the_art.model[0x1D].hd && drawn_with(0x1D) == 0);
    put(40, N2O_T_MUSHROOM, 0x04, 0x830, 1500, now.floor_lane);
    before = now;
    art_hd *hd = n2o_the_art.model[0x04].hd;
    const n2o_mesh keep[3] = { hd->lod[0].mesh, hd->lod[1].mesh, hd->lod[2].mesh };
    hd->lod[0].mesh = 0;                                                          /* no memory for the largest: the next */
    CHECK(drawn_with(0x04) == 600);
    hd->lod[1].mesh = hd->lod[2].mesh = 0;
    CHECK(drawn_with(0x04) == 0);
    for (int i = 0; i < 3; i++)
        hd->lod[i].mesh = keep[i];
    CHECK(drawn_with(0x04) == 1200);

    clear_objects();
}

/* Damaged versions are refused, whatever is wrong, and the original is there. Runs without other art loaded. */
static void test_lod_damaged(const n2o_pack *from)
{
    enum { HD, IMAGES, MODEL, PARTS };
    static const char *const k_name[PARTS] = { "hd/004", "images", "model/004" };
    n2o_pack_entry entry[PARTS];
    uint32_t size[PARTS], used = 0;
    for (int i = 0; i < PARTS; i++) {
        CHECK(n2o_pack_find(from, k_name[i], &size[i]));
        used += (size[i] + 127u) & ~127u;
    }
    uint8_t *bytes = malloc(used);
    const n2o_pack own = { bytes, entry, PARTS, used };
    for (int wrong = 0; wrong <= 15; wrong++) {
        used = 0;
        for (int i = 0; i < PARTS; i++) {
            entry[i] = (n2o_pack_entry){ .offset = used, .size = size[i] };
            snprintf(entry[i].name, sizeof entry[i].name, "%s", k_name[i]);
            memcpy(bytes + used, n2o_pack_find(from, k_name[i], NULL), size[i]);
            used += (size[i] + 127u) & ~127u;
        }
        n2o_hd_header *h = (n2o_hd_header *)bytes;
        n2o_model_header *l = (n2o_model_header *)(bytes + h->offset[1]);
        n2o_model_range *r = (n2o_model_range *)(l + 1);
        uint16_t *index = (uint16_t *)((n2o_hd_vertex *)(r + l->range_count) + l->vertex_count);
        for (uint32_t i = 0; i < l->range_count; i++)
            if (r[i].image == ART_OWN_IMAGE && wrong != 14)
                r[i].image = N2O_NO_TEXTURE;                                      /* this pack has no hdtex/004: 14 */
        for (int level = 0; level < 3 && wrong != 14; level += 2) {
            n2o_model_header *o = (n2o_model_header *)(bytes + h->offset[level]);
            for (uint32_t i = 0; i < o->range_count; i++)
                if (((n2o_model_range *)(o + 1))[i].image == ART_OWN_IMAGE)
                    ((n2o_model_range *)(o + 1))[i].image = N2O_NO_TEXTURE;
        }
        switch (wrong) {
        case 1: entry[HD].size = 20; break;
        case 2: h->lod_count = 0; break;
        case 3: h->lod_count = 5; break;
        case 4: h->handle_count = 21; break;
        case 5: h->offset[1] += 2; break;
        case 6: h->offset[2] = size[HD]; break;
        case 7: l->vertex_count = 70000; break;
        case 8: l->index_count = 0x7FFFFFFF; break;
        case 9: l->range_count = 60; break;
        case 10: r[0].first_index = l->index_count + 3; break;
        case 11: r[0].blend = 77; break;
        case 12: r[0].image = 5000; break;
        case 13: index[7] = (uint16_t)l->vertex_count; break;
        case 15: ((n2o_hd_vertex *)(r + l->range_count))[3].handle[1] = 6; break;  /* this beetle has six legs, 0 to 5 */
        default: break;
        }
        CHECK(n2o_art_load(&own));
        CHECK(n2o_the_art.model[4].mesh && (n2o_the_art.model[4].hd != NULL) == !wrong);
        n2o_art_free();
    }
    free(bytes);
}

/* ---------------------------------------------------------------- new and original looks, in every mixture */

static void test_looks(void)
{
    set_lods("600");
    const uint32_t filtered = textures_made;
    for (int mix = 0; mix <= 16; mix++) {   /* 16: back to the new look, everything as at first */
        const n2o_look look = { mix & 1, mix >> 1 & 1, mix >> 2 & 1, mix >> 3 & 1 };
        if (n2o_art_look(&look))
            CHECK(n2o_art_level(&now));
        for (int stage = 0; stage < 2; stage++) {
            begin(stage ? 11 : 0, N2O_ONE_PLAYER);                                /* 11: walls that move */
            clear_objects();
            put(40, N2O_T_MUSHROOM, 0x04, 0x830, 1500, now.floor_lane);
            put(41, N2O_T_WASP, 0x4C, 0x050, 1800, now.floor_lane + 200);
            put(42, N2O_T_MUSHROOM, 0x1D, 0x830, 1700, now.floor_lane - 200);
            before = now;
            CHECK(drawn_with(0x04) == (look.models ? 0 : 600) && drawn_with(0x4C) == (look.models ? 0 : 600) && drawn_with(0x1D) == 0);
            CHECK(n2o_the_art.tube.detail == (look.walls ? 1 : 2));
            int plain = 0, smooth = 0;
            for (uint32_t i = 0; i < scene.world_count[0]; i++)
                if (scene.world[i].texture)
                    *(texture_kind[scene.world[i].texture] == 2 ? &plain : &smooth) += 1;
            /* A detailed model's own picture is in no old set. */
            CHECK(look.textures ? plain > 5 && (look.models ? !smooth : smooth > 0) : smooth > 5 && !plain);
            uint32_t closed = 0;
            const int behind = (int)(-now.camera[0].eye[2] / 512.0f) + 2, first = (now.camera[0].z >> 9) - behind + now.segments;
            for (int r = 0; r < N2O_TUBE_VIEW + behind; r++)
                for (int i = 0; i < N2O_TUBE_SIDES; i++)
                    closed += !(data.level.panel[(first + r) % now.segments][i].flags & N2O_PANEL_OPEN);
            CHECK(wall_panels() == closed);
            /* Flat panels: what stands on them stands on the straight line between two points. */
            const n2o_edge *e = &n2o_the_art.tube.outline[now.data->level.segment[0].shapes & 15].edge[3];
            CHECK(!look.walls || (e->x[2] == 0.0f && e->x[3] == 0.0f && e->y[2] == 0.0f && e->y[3] == 0.0f));
        }
        const uint32_t meshes = meshes_made;
        CHECK(!n2o_art_look(&look) && meshes_made == meshes);                     /* the same again: nothing to do */
    }
    begin(0, N2O_ONE_PLAYER);
    n2o_art_level(&now);
    CHECK(textures_made >= filtered);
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
    if (!open_pack(PACK_PATH))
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
        test_closed(6, FLY_CHASE, 700);
        test_closed(9, FLY_CHASE, 700);
        for (int stage = 0; stage < 30; stage += 15)
            for (int flat = 0; flat < 2; flat++) {
                test_walls_follow(stage + 6, flat);
                test_walls_follow(stage + 10, flat);
                test_walls_follow(stage + 11, flat);
            }
        test_budget(0, N2O_ONE_PLAYER);
        test_budget(3, N2O_ONE_PLAYER);
        test_budget(10, N2O_TWO_SPLIT);
        test_play(5);
        test_play(11);
        test_hud();
        test_handles();
        n2o_art_free();
        CHECK(meshes_made == 0 && textures_made == 0);
        free((void *)(uintptr_t)pack.base);
    }
    test_lod_parse();
    if (!open_pack(LOOK_PATH))
        printf("no " LOOK_PATH ": detailed models and looks are not tested (tools/build_port.sh test makes it)\n");
    else {
        CHECK(n2o_art_load(&pack));
        test_lod_levels();
        test_lod_missing();
        test_looks();
        n2o_art_free();
        CHECK(meshes_made == 0 && textures_made == 0 && !handles_past);
        test_lod_damaged(&pack);
        CHECK(meshes_made == 0 && textures_made == 0);
        free((void *)(uintptr_t)pack.base);
    }
    printf("%s: view, %d failed\n", n2o_failures ? "FAILED" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
