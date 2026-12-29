/* Takes pictures of every model with moving parts over a whole cycle of its animation, of one object of every type, and of
 * some play, offscreen. Usage: shoot_models DATA_DIR OUT_DIR [LOOK [CHAINS]]   (DATA_DIR holds a converted n2o.pak)
 * LOOK is four digits, 0 new and 1 original, for textures, models, walls and motion; CHAINS as n2o_lod_parse reads them.
 * Two builds that should draw the same are compared by comparing their folders, file by file.
 *
 * With OUT_DIR "check" nothing is kept: every picture of a moving model is drawn once more with its parts moved here, on
 * the CPU, and the two must be the same to the last bit. */
#include "../../n2o_core/src/game/view_local.h"
#include "n2o/game/rules.h"
#include "n2o/platform.h"
#include "platform.h"
#include "render_vk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { W = 640, H = 480, CELL_W = 240, CELL_H = 180, GRID = 4, SHEET_W = CELL_W * GRID, SHEET_H = CELL_H * GRID };

static n2o_pack pack;
static n2o_data data;
static n2o_game before, now;
static n2o_scene scene;
static char shot_path[4096];
static uint8_t frame[W * H * 3], sheet[SHEET_W * SHEET_H * 3];
static size_t frame_bytes = sizeof frame;
static bool checking, on_cpu;             /* checking: smaller pictures and every other pose, to be quick */

void plat_rumble(int who, int strength) { (void)who; (void)strength; }     /* main.c's; app.c wants it */
bool plat_has_rumble(void) { return true; }
bool plat_local_players(void) { return true; }
bool plat_has_wide_mode(void) { return false; }
bool plat_has_aa_2x(void) { return false; }
n2o_update plat_update(void) { return (n2o_update){ N2O_UPDATE_NONE, 0 }; }
void plat_update_do(n2o_update_wish wish) { (void)wish; }
n2o_signs plat_signs(void) { return N2O_SIGNS_PLAYSTATION; }

/* Gives the renderer the finished vertices instead of the handles, as the port did before it had them. */
static void move_here(void)
{
    static n2o_vertex v[N2O_MAX_DYNAMIC_VERTICES];
    n2o_mesh from = 0, to = 0;
    const n2o_vec3 *by = NULL;
    for (uint32_t i = 0; i < scene.world_count[0]; i++) {
        n2o_draw *d = &scene.world[i];
        if (!d->handles)
            continue;
        if (d->mesh != from || d->handles != by) {
            const n2o_hd_vertex *hd = NULL;
            const art_model *m = NULL;
            const uint16_t *index = NULL;
            uint32_t vertices = 0, indices = 0;
            for (int n = 0; n < ART_MODELS && !index; n++) {
                m = &n2o_the_art.model[n];
                if (m->mesh == d->mesh) {
                    vertices = m->vertex_count;
                    indices = m->index_count;
                    index = m->indices;
                }
                for (int k = 0; m->hd && k < m->hd->lods; k++)
                    if (m->hd->lod[k].mesh == d->mesh) {
                        const n2o_model_header *h = (const n2o_model_header *)m->hd->lod[k].ranges - 1;
                        vertices = h->vertex_count;
                        indices = h->index_count;
                        hd = (const n2o_hd_vertex *)(m->hd->lod[k].ranges + h->range_count);
                        index = (const uint16_t *)(hd + vertices);
                    }
            }
            for (uint32_t k = 0; k < vertices; k++) {
                v[k] = hd ? hd[k].v : m->vertices[k];
                n2o_vec3 off = { 0.0f, 0.0f, 0.0f };
                for (int h = 0; h < 2; h++) {
                    const int handle = hd ? hd[k].handle[h] : h || !m->group[k] ? 255 : m->group[k] - 1;
                    if (handle < d->handle_count)
                        off = n2o_add(off, n2o_scale(d->handles[handle], hd ? (float)hd[k].weight[h] / 255.0f : 1.0f));
                }
                v[k].pos[0] += off.x;
                v[k].pos[1] += off.y;
                v[k].pos[2] += off.z;
            }
            from = d->mesh;
            by = d->handles;
            to = rd_mesh_dynamic(v, vertices, index, indices);
        }
        d->mesh = to;
        d->handles = NULL;
    }
}

static void draw(float t)
{
    n2o_scene_clear(&scene);
    rd_frame_begin(scene.clear);
    n2o_view_build(&before, &now, t, 0, &scene);
    n2o_scene_flush(&scene);
    if (on_cpu)
        move_here();
    n2o_scene_draw(&scene);
    rd_frame_end();
    FILE *f = rd_capture(shot_path) ? fopen(shot_path, "rb") : NULL;
    if (!f || fseek(f, -(long)frame_bytes, SEEK_END) || fread(frame, 1, frame_bytes, f) != frame_bytes) {
        fprintf(stderr, "no picture\n");
        exit(1);
    }
    fclose(f);
}

/* The part of the last picture round x, y goes into cell n. */
static void keep(int n, int x, int y)
{
    x = x < CELL_W / 2 ? 0 : x > W - CELL_W / 2 ? W - CELL_W : x - CELL_W / 2;
    y = y < CELL_H / 2 ? 0 : y > H - CELL_H / 2 ? H - CELL_H : y - CELL_H / 2;
    for (int row = 0; row < CELL_H; row++)
        memcpy(&sheet[3 * ((n / GRID * CELL_H + row) * SHEET_W + n % GRID * CELL_W)], &frame[3 * ((y + row) * W + x)], CELL_W * 3);
}

static void save(const char *folder, const char *name)
{
    char path[4096];
    snprintf(path, sizeof path, "%s/%s.ppm", folder, name);
    FILE *f = fopen(path, "wb");
    if (!f || fprintf(f, "P6\n%d %d\n255\n", SHEET_W, SHEET_H) < 0 || fwrite(sheet, 1, sizeof sheet, f) != sizeof sheet || fclose(f))
        exit(1);
    memset(sheet, 0, sizeof sheet);
}

static bool begin(int stage)
{
    n2o_game_init(&now, &data, 0x1234);
    now.help_code = -1;
    if (!n2o_play_start(&now, stage, N2O_ONE_PLAYER) || !n2o_art_level(&now))
        return false;
    n2o_view_reset();
    const n2o_input in[2] = { { 0 } };
    for (int i = 0; i < 100; i++)
        n2o_step(&now, in);
    before = now;
    return true;
}

static void alone(int type, int model, uint16_t flags, int ahead)
{
    for (int i = 0; i < N2O_OBJECTS; i++)
        now.objects[i] = (n2o_object){ 0 };
    now.eggs_left = 4000;
    now.shake = 0;
    n2o_view_reset();
    now.objects[40] = (n2o_object){ .type = (uint8_t)type, .model = (int16_t)model, .flags = flags, .timer = 40, .state = 40,
                                    .z = n2o_wrap(&now, now.camera[0].z + ahead), .lane = (uint16_t)(now.floor_lane & 4095) };
}

/* Where the first model of the picture is on it: walls and made-up shapes are not turned. */
static void find(int *x, int *y)
{
    *x = W / 2;
    *y = H / 2;
    for (uint32_t i = 0; i < scene.world_count[0]; i++) {
        const n2o_draw *d = &scene.world[i];
        if (d->model.m[0][0] == 1.0f)
            continue;
        const n2o_vec3 p = n2o_mat_point(&scene.view[0].view, n2o_v3(d->model.m[0][3], d->model.m[1][3], d->model.m[2][3]));
        const float k = (float)H * 0.5f / (scene.view[0].tan_half_fov_y * p.z);
        *x = W / 2 + (int)(p.x * k);
        *y = H / 2 - (int)(p.y * k);
        return;
    }
}

/* How many pixels of the picture differ when the CPU moves the parts. */
static int check_picture(void)
{
    static uint8_t gpu[sizeof frame];
    int wrong = 0;
    memcpy(gpu, frame, frame_bytes);
    on_cpu = true;
    draw(1.0f);
    on_cpu = false;
    for (size_t i = 0; i < frame_bytes / 3; i++)
        wrong += memcmp(&gpu[3 * i], &frame[3 * i], 3) != 0;
    return wrong;
}

/* Returns the number of pixels that differ, when checking. */
static int moving_models(const char *folder)
{
    /* the model, and by how much its own timer goes on from one picture to the next: 16 of them are a cycle or more */
    static const struct { uint8_t model, step; } k_moving[] = {
        { 0x46, 1 }, { 0x75, 1 }, { 0x55, 1 }, { 0x4A, 1 }, { 0x4B, 1 }, { 0x54, 1 }, { 0x22, 1 }, { 0x04, 1 }, { 0x08, 1 }, { 0x09, 1 },
        { 0x32, 0 }, { 0x33, 0 }, { 0x34, 0 }, { 0x4C, 8 }, { 0x4D, 8 }, { 0x4E, 8 }, { 0x48, 4 }, { 0x49, 4 }, { 0x7A, 16 } };
    const int32_t clock = now.clock;
    int wrong = 0;
    for (size_t m = 0; m < sizeof k_moving / sizeof *k_moving; m++) {
        const int model = k_moving[m].model;
        int x = 0, y = 0;
        for (int i = 0; i < 16; i += checking ? 2 : 1) {
            const bool folds = model >= 0x32 && model <= 0x34;      /* its link is the angle of the wings, not its height */
            alone(N2O_T_MUSHROOM, model, folds ? 0x830 : 0x830 | N2O_F_HEIGHT, folds ? 2000 : 1300);
            now.clock = clock + 3 * i;
            now.objects[40].timer = (uint16_t)(k_moving[m].step * i);
            now.objects[40].link = (uint16_t)(folds ? 256 * i : 150);
            before = now;
            draw(1.0f);
            if (checking) {
                const int here = check_picture();
                if (here)
                    printf("shoot_models: model %02X, picture %d: %d pixels differ\n", (unsigned)model, i, here);
                wrong += here;
                continue;
            }
            if (!i)
                find(&x, &y);
            keep(i, x, y);
        }
        char name[32];
        snprintf(name, sizeof name, "model_%02X", (unsigned)model);
        if (!checking)
            save(folder, name);
    }
    now.clock = clock;
    return wrong;
}

/* What the game puts into `model`, and the flags; from test_view.c. */
static void types(const char *folder)
{
    static const struct { uint8_t type, model; uint16_t flags; } k_types[] = {
        { 0x05, 0x07, 0x810 }, { 0x08, 0, 0x81B }, { 0x09, 0x04, 0x83A }, { 0x0A, 0x08, 0x83A }, { 0x0B, 0x09, 0x83A }, { 0x0C, 0x0B, 0x839 },
        { 0x0F, 0x32, 0x839 }, { 0x10, 0x4C, 0x050 }, { 0x11, 0x49, 0x830 }, { 0x12, 0x54, 0x830 }, { 0x13, 0, 0x83A }, { 0x14, 0x56, 0x83B },
        { 0x16, 0x4B, 0x83A }, { 0x17, 0x75, 0x83B }, { 0x18, 0, 0x830 }, { 0x19, 0x48, 0x830 }, { 0x1B, 0x69, 0x830 }, { 0x1C, 0x6A, 0x830 },
        { 0x20, 0, 0x8830 }, { 0x25, 0, 0x830 }, { 0x2B, 0x1B, 0x830 }, { 0x2E, 0, 0x83B }, { 0x2F, 0, 0x83B }, { 0x31, 0x7D, 0x810 },
        { 0x32, 0, 0x810 }, { 0x33, 0x62, 0x810 }, { 0x34, 0, 0x810 }, { 0x37, 0x32, 0x05B }, { 0x5A, 0x22, 0x010 }, { 0x6B, 0x3E, 0x010 } };
    const int count = (int)(sizeof k_types / sizeof *k_types);
    char name[32];
    for (int i = 0; i < count; i++) {
        alone(k_types[i].type, k_types[i].model, k_types[i].flags, 1900);
        now.objects[40].boss = i & 1;
        before = now;
        draw(1.0f);
        int x, y;
        find(&x, &y);
        keep(i % 16, x, y);
        if (i % 16 == 15 || i == count - 1) {
            snprintf(name, sizeof name, "types_%d", i / 16);
            save(folder, name);
        }
    }
}

static void play(const char *folder, int stage)
{
    if (!begin(stage))
        exit(1);
    for (int step = 0, n = 0; n < 16; step++) {
        const n2o_input in[2] = { { .steer = (int16_t)(step / 90 % 3 * 50 - 50), .held = N2O_ACT_LASER } };
        now.tally[0].lives = 5;
        before = now;
        n2o_step(&now, in);
        n2o_view_events(&now);
        if (step % 97)
            continue;
        draw(0.5f);
        keep(n++, W / 2, H * 5 / 8);
    }
    char name[32];
    snprintf(name, sizeof name, "play_%d", stage);
    save(folder, name);
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return 2;
    platform_set_data_dir(argv[1]);
    checking = !strcmp(argv[2], "check");
    snprintf(shot_path, sizeof shot_path, "%s/shot-%ld.tmp", checking ? (getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") : argv[2], (long)getpid());
    frame_bytes = checking ? sizeof frame / 4 : sizeof frame;
    rdvk_configure(NULL, checking ? W / 2 : W, checking ? H / 2 : H);
    if (argc > 3 && strlen(argv[3]) == 4) {
        const n2o_look look = { argv[3][0] == '1', argv[3][1] == '1', argv[3][2] == '1', argv[3][3] == '1' };
        n2o_art_look(&look);
    }
    n2o_lods lods = n2o_lod_default(false);
    if (argc > 4 && !n2o_lod_parse(argv[4], &lods))
        return 2;
    n2o_lod_set(&lods);
    void *base = n2o_pack_load(&pack, "n2o.pak");
    if (!base || !n2o_data_init(&data, &pack) || !rd_init() || !n2o_art_load(&pack) || !begin(0)) {
        fprintf(stderr, "could not start\n");
        return 1;
    }
    const int wrong = moving_models(argv[2]);
    if (checking)
        printf("shoot_models: 19 moving models in 8 poses, %d pixels differ from the CPU's\n", wrong);
    else {
        types(argv[2]);
        play(argv[2], 5);
        play(argv[2], 11);
    }
    remove(shot_path);
    n2o_art_free();
    rd_shutdown();
    free(base);
    return wrong || rdvk_failed() || rdvk_validation_errors() ? 1 : 0;
}
