/* Which chain of detailed insects a console can afford: see bench.h. */
#include "n2o/bench.h"

#include "game/view_local.h"
#include "n2o/game/rules.h"
#include "n2o/platform.h"

#include <stdio.h>
#include <string.h>

enum { WARM_UP = 6, FRAMES = 24, CHAINS = 6, SCENES = 3, WALL_CHAINS = 2, ARMS = (CHAINS + WALL_CHAINS) * 2 * SCENES };
#define BUDGET_NS (195ull * 1000000000ull)      /* no new pass that would end after this */
#define LIMIT_NS (215ull * 1000000000ull)       /* and none goes on after this: the whole run stays under four minutes */

/* For insects and bosses alike; the sizes at which one follows the other stay the target's own. */
static const char *const k_chain[CHAINS] = { "0", "300", "600/300/0", "600", "1200/600/300", "1200" };
static const int k_wall_chain[WALL_CHAINS] = { 0, 2 };              /* these also with the original's flat panels */
static const struct { const char *name; int stage; bool crowd; } k_scene[SCENES] = { { "crowd", 5, true }, { "stage6", 5, false }, { "stage12", 11, false } };

typedef struct { uint8_t chain, scene, walls; bool stereo; } arm;
typedef struct {
    float mean[3], spread[3];                   /* of the runs' means, and their squared distances from it: frame, CPU, GPU; us */
    uint32_t worst[3], runs, draws, vertices, made, pictures, linear_kb, dropped;
} result;

static struct {
    n2o_game *now;
    n2o_game before, start[SCENES];             /* where each scene begins */
    n2o_scene scene;
    arm arms[ARMS];
    result results[ARMS];
    uint8_t order[ARMS];
    int at, frame, frames, pass;                /* the next picture: place in `order`, picture of the run */
    int stage, walls;                           /* what is loaded */
    bool measured, over;
    int measured_arm;
    uint32_t run_sum[3];
    uint64_t began, pass_began, longest_pass;
} bench;

/* ---------------------------------------------------------------- the scenes */

/* Every slot is taken: half of them insects that move, at all distances, a few of them bosses. */
static void make_crowd(n2o_game *g)
{
    static const struct { uint8_t type, model; uint16_t flags; } k_kind[16] = {
        { 0x17, 0x75, 0x83B }, { 0x1D, 0x52, 0x830 }, { 0x10, 0x4C, 0x050 }, { 0x07, 0x51, 0x810 }, { 0x16, 0x4B, 0x83A }, { 0x1D, 0x52, 0x830 },
        { 0x12, 0x54, 0x830 }, { 0x07, 0x51, 0x810 }, { 0x0B, 0x09, 0x83A }, { 0x1D, 0x52, 0x830 }, { 0x11, 0x49, 0x830 }, { 0x07, 0x51, 0x810 },
        { 0x0F, 0x32, 0x839 }, { 0x1D, 0x52, 0x830 }, { 0x19, 0x48, 0x830 }, { 0x07, 0x51, 0x810 } };
    for (int i = 2; i < N2O_OBJECTS; i++)
        g->objects[i] = (n2o_object){ .type = k_kind[i & 15].type, .model = k_kind[i & 15].model, .flags = k_kind[i & 15].flags,
            .timer = (uint16_t)(i * 7), .state = 40, .boss = i % 48 == 4, .z = n2o_wrap(g, g->camera[0].z + 600 + 78 * i), .lane = (uint16_t)(i * 1117 & 4095) };
}

static n2o_input pilot(int step)
{
    return (n2o_input){ .steer = (int16_t)(step / 90 % 3 * 50 - 50), .held = step % 60 < 20 ? N2O_ACT_LASER : 0 };
}

static void one_step(n2o_game *g, int step)
{
    const n2o_input in[2] = { pilot(step), { 0 } };
    g->tally[0].lives = 5;
    memcpy(&bench.before, g, sizeof *g);
    n2o_step(g, in);
}

/* How many triangles of insects are close enough to be seen. */
static int crowded(const n2o_game *g)
{
    int sum = 0;
    for (int i = 2; i < N2O_OBJECTS; i++) {
        const n2o_object *o = &g->objects[i];
        const float ahead = n2o_near(g, (float)o->z, (float)g->camera[0].z) - (float)g->camera[0].z;
        if (n2o_object_active(o) && !(o->flags & (N2O_F_CRASHED | N2O_F_HIDDEN)) && ahead > 300.0f && ahead < 9000.0f && o->model > 0 && o->model < ART_MODELS)
            sum += n2o_the_art.model[o->model].groups ? 4 : 1;
    }
    return sum;
}

static bool begin_stage(int stage)
{
    n2o_game *g = bench.now;
    bench.stage = -1;
    n2o_game_init(g, g->data, 0x1234);
    g->help_code = -1;
    if (!n2o_play_start(g, stage, N2O_ONE_PLAYER))
        return false;
    bench.stage = stage;
    return true;
}

/* Flies the stage for a while and keeps its busiest moment. */
static void find_start(int scene)
{
    n2o_game *g = bench.now;
    int most = -1;
    for (int step = 0; step < 1500; step++) {
        one_step(g, step);
        if (step < 200 || step % 10 || g->state != N2O_STATE_PLAY)
            continue;
        const int now = crowded(g);
        if (now > most) {
            most = now;
            bench.start[scene] = *g;
        }
    }
    if (most < 0)
        bench.start[scene] = *g;
    plat_log("bench: %s starts at %ld with %d", k_scene[scene].name, (long)bench.start[scene].camera[0].z, most);
}

/* ---------------------------------------------------------------- the order */

static uint32_t next_random(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    return *seed ^= *seed << 5;
}

/* Shuffled, but what shares a tunnel stays together: loading one takes seconds. Every other pass starts with the tunnel
 * the last one ended with. */
static void shuffle(void)
{
    uint32_t seed = 0x9E3779B9u * (uint32_t)(bench.pass + 1);
    int count = 0;
    for (int block = 0; block < 4; block++) {
        const int b = bench.pass & 1 ? 3 - block : block, stage = b & 2 ? 11 : 5, walls = b == 1 || b == 2 ? 1 : 2, first = count;
        for (int i = 0; i < ARMS; i++)
            if (k_scene[bench.arms[i].scene].stage == stage && bench.arms[i].walls == walls)
                bench.order[count++] = (uint8_t)i;
        for (int i = count - 1; i > first; i--) {
            const int j = first + (int)(next_random(&seed) % (uint32_t)(i - first + 1));
            const uint8_t keep = bench.order[i];
            bench.order[i] = bench.order[j];
            bench.order[j] = keep;
        }
    }
}

bool n2o_bench_start(n2o_game *now, int frames)
{
    memset(&bench, 0, sizeof bench);
    bench.now = now;
    bench.frames = frames > 0 ? frames : FRAMES;
    int count = 0;
    for (uint8_t scene = 0; scene < SCENES; scene++)
        for (int stereo = 0; stereo < 2; stereo++) {
            for (uint8_t chain = 0; chain < CHAINS; chain++)
                bench.arms[count++] = (arm){ chain, scene, 2, stereo };
            for (int i = 0; i < WALL_CHAINS; i++)
                bench.arms[count++] = (arm){ (uint8_t)k_wall_chain[i], scene, 1, stereo };
        }
    for (int scene = SCENES - 1; scene >= 0; scene--) {     /* the first to be shown is loaded last */
        if (scene && !k_scene[scene].crowd) {
            if (!begin_stage(k_scene[scene].stage))
                return false;
            find_start(scene);
        } else {
            bench.start[scene] = bench.start[scene + 1];    /* the crowd stands in the next scene's tunnel */
            make_crowd(&bench.start[scene]);
        }
    }
    shuffle();
    bench.walls = 0;
    bench.began = bench.pass_began = plat_time_ns();
    return true;
}

/* ---------------------------------------------------------------- a picture */

static const arm *current(void) { return &bench.arms[bench.order[bench.at]]; }
bool n2o_bench_stereo(void) { return bench.now && !bench.over && current()->stereo; }

/* The first picture of a run: its tunnel, its chain, its beginning. */
static bool prepare(const arm *a)
{
    const int stage = k_scene[a->scene].stage;
    const bool other = bench.stage != stage || bench.walls != a->walls;
    if (bench.stage != stage && !begin_stage(stage))
        return false;
    *bench.now = bench.start[a->scene];
    if (other) {
        n2o_wall_detail = a->walls;
        bench.walls = a->walls;
        if (!n2o_art_level(bench.now))
            return false;
    }
    int width, height;
    rd_size(&width, &height);
    n2o_lods lods = n2o_lod_default(height <= 240);
    char text[64];
    snprintf(text, sizeof text, "%s,%s", k_chain[a->chain], k_chain[a->chain]);
    if (!n2o_lod_parse(text, &lods))
        return false;
    n2o_lod_set(&lods);
    n2o_lod_forget();
    n2o_view_reset();
    bench.before = *bench.now;
    return true;
}

static void draw(void)
{
    n2o_scene *s = &bench.scene;
    n2o_scene_clear(s);
    rd_frame_begin(s->clear);
    n2o_view_build(&bench.before, bench.now, 0.5f, 0, s);
    n2o_hud_build(bench.now, s);
    n2o_scene_flush(s);
    n2o_scene_draw(s);
    rd_frame_end();
}

static void count_picture(result *r)
{
    const n2o_scene *s = &bench.scene;
    r->pictures++;
    r->draws += s->world_count[0] + s->flat_count;
    r->made += n2o_shapes_sent();
    for (uint32_t i = 0; i < s->world_count[0]; i++)
        r->vertices += s->world[i].index_count;
    for (uint32_t i = 0; i < s->flat_count; i++)
        r->vertices += s->flat[i].index_count;
}

/* After the last picture of a pass. */
static void end_pass(void)
{
    const uint64_t now = plat_time_ns(), took = now - bench.pass_began;
    bench.longest_pass = took > bench.longest_pass ? took : bench.longest_pass;
    bench.pass++;
    bench.at = 0;
    bench.pass_began = now;
    bench.over = now - bench.began + bench.longest_pass > BUDGET_NS;
    if (!bench.over)
        shuffle();
}

bool n2o_bench_frame(void)
{
    if (plat_time_ns() - bench.began > LIMIT_NS)
        bench.over = true;
    if (bench.over)
        return false;
    const arm *a = current();
    if (!bench.frame && !prepare(a)) {
        plat_log("bench: %s could not be loaded", k_scene[a->scene].name);
        bench.over = true;
        return false;
    }
    if (!bench.frame && !bench.pass)            /* once, while the picture is not measured */
        plat_log("bench: %s, walls %d, %s, %s", k_scene[a->scene].name, a->walls, a->stereo ? "stereo" : "mono", k_chain[a->chain]);
    if (k_scene[a->scene].crowd) {              /* no rules: everybody moves on the spot */
        bench.before = *bench.now;
        bench.now->clock++;
        for (int i = 2; i < N2O_OBJECTS; i++)
            bench.now->objects[i].timer++;
    } else {
        one_step(bench.now, bench.frame);
        n2o_view_events(bench.now);
    }
    draw();
    bench.measured_arm = bench.order[bench.at];
    bench.measured = bench.frame >= WARM_UP;
    if (bench.measured)
        count_picture(&bench.results[bench.measured_arm]);
    if (++bench.frame == WARM_UP + bench.frames) {
        bench.frame = 0;
        if (++bench.at == ARMS)
            end_pass();
    }
    return true;
}

void n2o_bench_add(const n2o_bench_sample *s)
{
    if (!bench.measured)
        return;
    bench.measured = false;
    result *r = &bench.results[bench.measured_arm];
    const uint32_t value[3] = { s->frame_us, s->cpu_us, s->gpu_us };
    const bool last = !bench.frame;             /* n2o_bench_frame has gone on to the next run */
    for (int i = 0; i < 3; i++) {
        bench.run_sum[i] += value[i];
        r->worst[i] = value[i] > r->worst[i] ? value[i] : r->worst[i];
        if (last) {
            const float mean = (float)bench.run_sum[i] / (float)bench.frames;
            const float off = mean - r->mean[i];
            r->mean[i] += off / (float)(r->runs + 1);
            r->spread[i] += off * (mean - r->mean[i]);
            bench.run_sum[i] = 0;
        }
    }
    r->runs += last;
    r->dropped += s->dropped;
    if (!r->linear_kb || s->linear_kb < r->linear_kb)
        r->linear_kb = s->linear_kb;
}

/* ---------------------------------------------------------------- the result */

/* "12.34+-0.05 worst 13.10" of microseconds; the error is that of the mean, from the differences between runs. */
static void words(char *out, size_t size, const result *r, int i)
{
    const float n = (float)r->runs, error = r->runs > 1 && r->spread[i] > 0.0f ? sqrtf(r->spread[i] / (n * (n - 1.0f))) : 0.0f;
    const uint32_t m = (uint32_t)(r->mean[i] + 5.0f) / 10u, e = (uint32_t)(error + 5.0f) / 10u, w = (r->worst[i] + 5u) / 10u;
    snprintf(out, size, "%u.%02u+-%u.%02u worst %u.%02u", (unsigned)(m / 100), (unsigned)(m % 100), (unsigned)(e / 100), (unsigned)(e % 100),
             (unsigned)(w / 100), (unsigned)(w % 100));
}

bool n2o_bench_report(void (*line)(const char *text))
{
    char text[320], time[3][48];
    bool all = true;
    snprintf(text, sizeof text, "bench: %d passes in %d s; ms per picture, error of the mean over runs of %d; draws and vertices per eye", bench.pass,
             (int)((plat_time_ns() - bench.began) / 1000000000ull), bench.frames);
    line(text);
    if (n2o_look_missing() & N2O_LOOK_NO_DETAILED_MODELS)
        line("bench: THIS PACK HAS NO DETAILED MODELS: every chain shows the original meshes");
    for (int i = 0; i < ARMS; i++) {
        const arm *a = &bench.arms[i];
        const result *r = &bench.results[i];
        if (!r->runs) {
            all = false;
            continue;
        }
        for (int k = 0; k < 3; k++)
            words(time[k], sizeof time[k], r, k);
        const uint32_t n = r->pictures ? r->pictures : 1;
        snprintf(text, sizeof text, "%-8s walls %dx%d %-6s %-13s runs %u frame %s cpu %s gpu %s draws %u vertices %u made %u dropped %u linear %u KB",
                 k_scene[a->scene].name, a->walls, a->walls, a->stereo ? "stereo" : "mono", k_chain[a->chain], (unsigned)r->runs, time[0], time[1], time[2],
                 (unsigned)(r->draws / n), (unsigned)(r->vertices / n), (unsigned)(r->made / n), (unsigned)r->dropped, (unsigned)r->linear_kb);
        line(text);
    }
    return all;
}
