/* The five tunnels that move by themselves, and some that do not, drawn twice, offscreen: moved by the vertex shader, as the game does, and made
 * anew by the CPU each frame, as it did before (n2o_walls_by_cpu). The same play, so the same light on the walls.
 *
 *   shoot_walls DATA_DIR check              fails when the two differ by more than rounding explains
 *   shoot_walls DATA_DIR OUT_DIR [STAGE]    every moment as OUT_DIR/STAGE-LOOK-MOMENT.ppm: shader, CPU, difference x 8 */
#include "../../n2o_core/src/game/view_local.h"
#include "../../n2o_core/src/game/rules_local.h"
#include "n2o/game/rules.h"
#include "n2o/platform.h"
#include "platform.h"
#include "render_vk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { W = 400, H = 240, BYTES = W * H * 3, MOMENTS = 12, APART = 131 };     /* steps between moments: together over a lap */

#define HUNDREDTHS(x) (int)(x), (int)((x) * 100.0f) % 100             /* for "%d.%02d" */

static n2o_pack pack;
static n2o_data data;
static n2o_game before, now;
static n2o_scene scene;
static char shot_path[4096];
static uint8_t shot[2][BYTES];

void plat_rumble(int who, int strength) { (void)who; (void)strength; }     /* main.c's; app.c wants it */
bool plat_has_rumble(void) { return true; }
bool plat_local_players(void) { return true; }
bool plat_has_wide_mode(void) { return false; }
bool plat_has_aa_2x(void) { return false; }
n2o_update plat_update(void) { return (n2o_update){ N2O_UPDATE_NONE, 0 }; }
void plat_update_do(n2o_update_wish wish) { (void)wish; }
n2o_signs plat_signs(void) { return N2O_SIGNS_PLAYSTATION; }

static void take(uint8_t *out)
{
    n2o_scene_clear(&scene);
    rd_frame_begin(scene.clear);
    for (int view = 0; view < (now.split ? 2 : 1); view++)
        n2o_view_build(&before, &now, 0.5f, view, &scene);
    n2o_scene_flush(&scene);
    n2o_scene_draw(&scene);
    rd_frame_end();
    FILE *f = rd_capture(shot_path) ? fopen(shot_path, "rb") : NULL;
    if (!f || fseek(f, -(long)BYTES, SEEK_END) || fread(out, 1, BYTES, f) != BYTES) {
        fprintf(stderr, "no picture\n");
        exit(1);
    }
    fclose(f);
}

typedef struct { int over8, over32, largest; float mean; } difference;

static difference compare(const uint8_t *a, const uint8_t *b)
{
    difference d = { 0 };
    uint32_t sum = 0;
    for (int i = 0; i < BYTES; i += 3) {
        int most = 0;
        for (int n = 0; n < 3; n++) {
            const int by = abs(a[i + n] - b[i + n]);
            sum += (uint32_t)by;
            most = by > most ? by : most;
        }
        d.over8 += most > 8;
        d.over32 += most > 32;
        d.largest = most > d.largest ? most : d.largest;
    }
    d.mean = (float)sum / (float)BYTES;
    return d;
}

static void save(const char *folder, const char *name, const uint8_t *a, const uint8_t *b)
{
    char path[4096];
    snprintf(path, sizeof path, "%s/%s.ppm", folder, name);
    FILE *f = fopen(path, "wb");
    if (!f || fprintf(f, "P6\n%d %d\n255\n", 3 * W, H) < 0)
        exit(1);
    for (int y = 0; y < H; y++) {
        uint8_t row[W * 3];
        fwrite(a + y * W * 3, 1, W * 3, f);
        fwrite(b + y * W * 3, 1, W * 3, f);
        for (int x = 0; x < W * 3; x++) {
            const int by = 8 * abs(a[y * W * 3 + x] - b[y * W * 3 + x]);
            row[x] = (uint8_t)(by > 255 ? 255 : by);
        }
        fwrite(row, 1, sizeof row, f);
    }
    if (fclose(f))
        exit(1);
}

/* What was seen of one tunnel in all its moments: the worst, and the mean of the means. */
typedef struct { const char *what; int by_cpu; difference all; } result;

static void draw_by(int by_cpu, uint8_t *out)
{
    n2o_walls_by_cpu = by_cpu;
    if (!n2o_art_level(&now))
        exit(1);
    take(out);
}

/* Flies through a stage and draws each moment by the shader and in every way of `results`. */
static void play(int stage, const char *kind, n2o_players players, const char *folder, result *results, int count)
{
    n2o_walls_by_cpu = 0;
    n2o_game_init(&now, &data, 0x1234);
    now.help_code = -1;
    if (!n2o_play_start(&now, stage - 1, players) || !n2o_art_level(&now))
        exit(1);
    n2o_view_reset();
    for (int step = 0, n = 0; n < MOMENTS; step++) {
        n2o_input in[2] = { { 0 } };
        for (int who = 0; who < 2; who++) {
            now.tally[who].lives = 5;
            in[who].held = in[who].pressed = n2o_pilot(&now, who);
        }
        before = now;
        n2o_step(&now, in);
        n2o_view_events(&now);
        if (step < 200 || (step - 200) % APART)
            continue;
        n2o_popups_reset();                 /* messages and stars take the points that the CPU's walls need */
        now.starfield = before.starfield = false;
        draw_by(0, shot[0]);
        for (int i = 0; i < count; i++) {
            draw_by(results[i].by_cpu, shot[1]);
            difference d = compare(shot[0], shot[1]);
            if (d.over32 > W * H / 1000) {
                /* Seen on a Radeon RX 6600M (RADV) that others were using too: now and then a picture has blocks of 16 x 8
                 * pixels full of noise, by either path. What really differs does so again. */
                static uint8_t again[2][BYTES];
                draw_by(0, again[0]);
                draw_by(results[i].by_cpu, again[1]);
                const difference second = compare(again[0], again[1]);
                if (second.over32 != d.over32)
                    printf("shoot_walls: stage %d, %s, moment %d was not drawn the same twice: %d and %d pixels differ\n", stage, kind, n, d.over32, second.over32);
                if (second.over32 < d.over32) {
                    d = second;
                    memcpy(shot, again, sizeof shot);
                }
            }
            difference *all = &results[i].all;
            all->over8 = d.over8 > all->over8 ? d.over8 : all->over8;
            all->over32 = d.over32 > all->over32 ? d.over32 : all->over32;
            all->largest = d.largest > all->largest ? d.largest : all->largest;
            all->mean += d.mean / (float)MOMENTS;
            char name[64];
            snprintf(name, sizeof name, "%02d-%s-%02d%s", stage, kind, n, results[i].by_cpu == 2 ? "-fine" : "");
            if (folder)
                save(folder, name, shot[0], shot[1]);
        }
        n++;
    }
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return 2;
    platform_set_data_dir(argv[1]);
    const bool checking = !strcmp(argv[2], "check");
    snprintf(shot_path, sizeof shot_path, "%s/walls-%ld.tmp", checking ? (getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") : argv[2], (long)getpid());
    rdvk_configure(NULL, W, H);
    void *base = n2o_pack_load(&pack, "n2o.pak");
    if (!base || !n2o_data_init(&data, &pack) || !rd_init() || !n2o_art_load(&pack)) {
        fprintf(stderr, "could not start\n");
        return 1;
    }
    static const struct { uint8_t stage; const char *what; } k_stage[] = {
        { 4, "water" }, { 7, "breathes" }, { 10, "liquid floor" }, { 11, "morphs" }, { 12, "swings" },
        { 19, "water" }, { 22, "breathes" }, { 25, "liquid floor" }, { 26, "morphs" }, { 27, "swings" },
        { 1, "still" }, { 6, "still" }, { 13, "still" }, { 28, "still" }, { 30, "still" } };
    const int only = argc > 3 ? atoi(argv[3]) : 0;
    int wrong = 0;
    printf("stage             walls     against       mean  >8 of 255  >32 (worst moment)  largest\n");
    for (size_t s = 0; s < sizeof k_stage / sizeof *k_stage; s++)
        for (int kind = 0; kind < 3; kind++) {                              /* rounded, flat, split screen */
            const int stage = k_stage[s].stage;
            const bool wave = k_stage[s].what[0] == 'w' || k_stage[s].what[0] == 'l';
            /* Still walls are cut 2x2 in split screen too: twice that is more than the CPU's walls have room for. */
            const bool too_many = kind == 2 && !strcmp(k_stage[s].what, "still");
            if ((only && only != stage) || (checking && ((kind == 2 && stage > 15) || too_many)))
                continue;
            const n2o_look look = { .walls = kind == 1 };
            n2o_art_look(&look);
            static const char *const k_kind[3] = { "new", "original", "split" };
            /* A wobble worked out at every vertex differs from one shared between the original's points, where panels are cut. */
            result results[2] = { { .what = "CPU", .by_cpu = 1 }, { .what = "fine CPU", .by_cpu = 2 } };
            const int first = wave && checking ? 1 : 0, count = wave ? 2 - first : 1;
            play(stage, k_kind[kind], kind == 2 ? N2O_TWO_SPLIT : N2O_ONE_PLAYER, checking ? NULL : argv[2], results + first, count);
            for (int i = first; i < first + count; i++) {
                const difference *d = &results[i].all;
                /* What is left is rounding. Two cases have more: split, the walls of the CPU take so many vertices that some
                 * effects are missing beside them; and in the tunnel that swings some segments stand still, where the CPU's
                 * light is a layer that hangs a little off the wall. */
                const bool loose = kind == 2 || !strcmp(k_stage[s].what, "swings");
                const bool bad = checking && (d->mean > 1.0f || d->over32 > W * H / (loose ? 25 : 1000));
                printf("%2d %-14s %-9s %-10s %4d.%02d %6d.%02d%% %5d.%02d%% %18d%s\n", stage, k_stage[s].what, k_kind[kind], results[i].what,
                       HUNDREDTHS(d->mean), HUNDREDTHS(100.0f * (float)d->over8 / (float)(W * H)),
                       HUNDREDTHS(100.0f * (float)d->over32 / (float)(W * H)), d->largest, bad ? "  TOO MUCH" : "");
                wrong += bad;
            }
        }
    remove(shot_path);
    n2o_art_free();
    rd_shutdown();
    free(base);
    return wrong || rdvk_failed() || rdvk_validation_errors() ? 1 : 0;
}
