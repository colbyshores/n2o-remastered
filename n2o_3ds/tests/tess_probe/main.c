/* The subdivision probe (SPEC.md 5.6): does the PICA200's geometry shader cut tunnel walls faster than meshes cut at
 * load time? Three of the game's tunnels, nine ways of drawing them (scene.h), mono and stereo, timed on a console.
 * AN EMULATOR'S TIMES MEAN NOTHING HERE; it only shows that the arms draw the same picture.
 *
 * What is timed is a frame that never waits for the screen: CPU time (building the frame, then recording and sending
 * it), GPU time (citro3d's drawing time: both eyes' clears, walls and copies to the screen) and the time from one frame
 * to the next. Arm "none" draws nothing, so its GPU time is the part all arms share. Arms are visited in shuffled order,
 * round after round, over the same flight; an error is the spread of the rounds' means.
 *
 * Results: sdmc:/3ds/n2o/tess_probe.txt, a table and then the same as CSV, ending in RESULT COMPLETE; n2o.log beside it
 * says the same. Build options are in the Makefile. */
#include "draw.h"
#include "scene.h"

#include "../../src/hw_loop.h"
#include "build_id.h"
#include "paper.h"                          /* written by host_check.c: instructions and vertices of a panel */

#include "n2o/platform.h"

#include <citro3d.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef AUTORUN
#define AUTORUN 0
#endif
#ifndef FORCE_STEREO
#define FORCE_STEREO AUTORUN
#endif
#ifndef BUDGET_S
#define BUDGET_S 170                        /* of measuring; loading and checking take some seconds more */
#endif
#define RESULT_PATH "sdmc:/3ds/n2o/tess_probe.txt"

enum { MAX_CELLS = 80, MAX_ROUNDS = 64 };
static int s_warm = 10, s_frames = 48;
static const char k_letter[ARM_COUNT + 1] = "-ABCDEFGH";
static const char* const k_what[ARM_COUNT] = {
    "nothing: clears and copies only", "original panels, 1x1", "load-time mesh, 2x2 (the game today)", "load-time mesh, 4x4",
    "geometry shader, 2x2", "geometry shader, 4x4", "moving: CPU rebuild, 2x2 (the game today)", "moving: vertex shader on a 2x2 mesh",
    "moving: vertex + geometry shader, 2x2",
};

/* ---- output: the result file, the log and the screen ---- */

static FILE *s_result, *s_log;
static bool s_quiet;

static void write_line(const char* format, va_list args)
{
    char line[480];
    vsnprintf(line, sizeof line, format, args);
    if (!s_quiet)
        puts(line);
    svcOutputDebugString(line, (s32)strlen(line));
    FILE* const files[2] = { s_result, s_log };
    for (int i = 0; i < 2; i++)
        if (files[i]) {
            fprintf(files[i], "%s\n", line);
            if (!s_quiet)
                fflush(files[i]);
        }
}

void plat_log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write_line(format, args);
    va_end(args);
}

static void only_log(const char* text)
{
    if (s_log) {
        fprintf(s_log, "%s\n", text);
        fflush(s_log);
    }
}

/* A float as text: printf would need it as a type this port does not use (AGENTS.md F1). Good for sixteen a call. */
static const char* num(float v, int width, int decimals, bool sign)
{
    static char text[16][24];
    static int at;
    static const int k_ten[5] = { 1, 10, 100, 1000, 10000 };
    char digits[20];
    char* out = text[at = (at + 1) & 15];
    const int all = (int)lrintf(n2o_clamp(fabsf(v), 0.0f, 200000.0f) * (float)k_ten[decimals]);
    const char* mark = v < 0.0f && all ? "-" : sign ? "+" : "";
    if (decimals)
        snprintf(digits, sizeof digits, "%s%d.%0*d", mark, all / k_ten[decimals], decimals, all % k_ten[decimals]);
    else
        snprintf(digits, sizeof digits, "%s%d", mark, all);
    snprintf(out, sizeof text[0], "%*s", width, digits);
    return out;
}

/* ---- the machine ---- */

static bool s_new;
static u8 s_model = 0xFF;
static float s_slider;

static const char* model_name(void)
{
    static const char* const k_name[6] = { "Old 3DS", "Old 3DS XL", "New 3DS", "2DS", "New 3DS XL", "New 2DS XL" };
    return s_model < 6 ? k_name[s_model] : "unknown";
}

static float slider_now(void)
{
    const float v = osGet3DSliderState();
    return v > 0.02f ? (v < 1.0f ? v : 1.0f) : 0.0f;       /* an emulator may say NaN */
}

/* Timing with the slider down draws both eyes as if it were all the way up. */
static float stereo_strength(void) { const float v = slider_now(); return v > 0.0f ? v : FORCE_STEREO ? 1.0f : 0.0f; }

static float micros(u64 ticks) { return (float)(u32)ticks * (1000000.0f / (float)SYSCLOCK_ARM11); }

/* ---- one frame ---- */

static tess_scene* s_scene[SCENE_COUNT];
static bool s_hung;

typedef struct { float build, submit, gpu, frame; } sample;

/* Draws frame n of the flight. *last gets the times of the frame before it, whose GPU time is only known now. */
static bool frame(const tess_scene* s, tess_arm arm, bool stereo, float slider, int n, u32 clear, tess_list* list, sample* last)
{
    static u64 before;
    static float build, submit;
    tess_camera camera;
    const u64 t0 = svcGetSystemTick();
    tess_camera_at(s, n, &camera);
    if (arm == ARM_F || arm == ARM_F_FINE)
        tess_rebuild(s, &camera, arm == ARM_F_FINE, list);
    else
        tess_draws(s, arm, &camera, list);
    const u64 t1 = svcGetSystemTick();
    if (!dr_begin()) {
        s_hung = true;
        return false;
    }
    const u64 t2 = svcGetSystemTick();
    if (last)
        *last = (sample){ build, submit, C3D_GetDrawingTime() * 1000.0f, micros(t2 - before) };
    before = t2;
    dr_walls(s, arm, &camera, list, stereo, slider, clear);
    dr_end();
    build = micros(t1 - t0);
    submit = micros(svcGetSystemTick() - t2);
    return true;
}

/* ---- do the arms draw the same picture? ---- */

enum { PICTURE = DR_W * DR_H * 3, CHECKS = 3, MAGENTA = (int)0xFF00FFFF };

static u8* s_picture[2];
static FILE* s_sheet;                       /* every checked picture, one below the other */
static int s_sheet_count;

static u32 hash_of(const u8* p)
{
    u32 h = 2166136261u;
    for (int i = 0; i < PICTURE; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static bool picture(const tess_scene* s, tess_arm arm, int n, u32 clear, u8* out)
{
    static tess_list list;
    if (!frame(s, arm, false, 0.0f, n, clear, &list, NULL))
        return false;
    s_hung = !dr_capture(0, out);           /* it waits for the frame, so this is where a stopped GPU shows first */
    return !s_hung;
}

static int holes(const u8* p)
{
    int count = 0;
    for (int i = 0; i < PICTURE; i += 3)
        count += p[i] == 255 && p[i + 1] == 0 && p[i + 2] == 255;
    return count;
}

static void compare(const char* name, tess_arm arm, tess_arm with, int n)
{
    u32 sum = 0;
    int most = 0, over8 = 0;
    const u8 *a = s_picture[0], *b = s_picture[1];
    for (int i = 0; i < PICTURE; i += 3) {
        int worst = 0;
        for (int c = 0; c < 3; c++) {
            const int d = abs(a[i + c] - b[i + c]);
            sum += (u32)d;
            worst = d > worst ? d : worst;
        }
        most = worst > most ? worst : most;
        over8 += worst > 8;
    }
    plat_log("check %-6s frame %2d  %c vs %s  mean %s  max %3d  over 8: %5d px  hash %08lx %08lx", name, n, k_letter[arm],
             with == ARM_F_FINE ? "F*" : (char[2]){ k_letter[with], 0 }, num((float)sum / (float)PICTURE, 0, 4, false), most, over8,
             (unsigned long)hash_of(b), (unsigned long)hash_of(a));
}

/* Every arm is drawn here first, with its name in the log before it starts: if the GPU stops, the log says at which. */
static bool check_pictures(void)
{
    static const struct { uint8_t scene, arm, with; } k_pair[] = {
        { SCENE_ROUND, ARM_B, ARM_B }, { SCENE_ROUND, ARM_B, ARM_A }, { SCENE_ROUND, ARM_C, ARM_B }, { SCENE_ROUND, ARM_D, ARM_B },
        { SCENE_ROUND, ARM_D, ARM_D }, { SCENE_ROUND, ARM_B, ARM_B }, { SCENE_ROUND, ARM_E, ARM_C },
        { SCENE_SQUARE, ARM_B, ARM_A }, { SCENE_SQUARE, ARM_D, ARM_B }, { SCENE_SQUARE, ARM_E, ARM_C },
        { SCENE_MOVING, ARM_D, ARM_B }, { SCENE_MOVING, ARM_E, ARM_C }, { SCENE_MOVING, ARM_H, ARM_F },
        { SCENE_MOVING, ARM_G, ARM_F_FINE }, { SCENE_MOVING, ARM_G, ARM_F }, { SCENE_MOVING, ARM_F, ARM_B },
    };
    static const int k_frame[CHECKS] = { 0, 17, 41 };
    plat_log("pictures, left eye, mono; differences of 0..255 colour values. B vs A and F vs B show how large a real change is;");
    plat_log("F* is F with the wave worked out at every vertex, which is what G draws. E vs C: E's quarter points are a parabola's.");
    plat_log("An arm against itself is the noise: a console does not repeat every pixel, with or without a geometry shader.");
    /* Thrown away: the first frame of a run came out different on a console in two runs of ladder.c, the second did not. */
    if (!picture(s_scene[SCENE_ROUND], ARM_B, 0, 0x000000FF, s_picture[0]))
        return false;
    for (size_t i = 0; i < sizeof k_pair / sizeof k_pair[0]; i++) {
        const tess_scene* s = s_scene[k_pair[i].scene];
        const tess_arm arm = (tess_arm)k_pair[i].arm, with = (tess_arm)k_pair[i].with;
        char note[64];
        snprintf(note, sizeof note, "drawing %s %c", s->name, k_letter[arm]);
        only_log(note);
        int gaps[2] = { 0, 0 };
        for (int n = 0; n < CHECKS; n++) {
            if (!picture(s, arm, k_frame[n], 0x000000FF, s_picture[0]) || !picture(s, with, k_frame[n], 0x000000FF, s_picture[1]))
                return false;
            compare(s->name, arm, with, k_frame[n]);
            if (s_sheet && n == 1 && (!AUTORUN || (s == s_scene[SCENE_ROUND] && arm == ARM_D) || arm == ARM_H)) {
                fwrite(s_picture[1], 1, PICTURE, s_sheet);
                fwrite(s_picture[0], 1, PICTURE, s_sheet);
                s_sheet_count += 2;
            }
            /* Again on magenta: what shines through is the open far end, or a crack. */
            if (!picture(s, arm, k_frame[n], (u32)MAGENTA, s_picture[0]) || !picture(s, with, k_frame[n], (u32)MAGENTA, s_picture[1]))
                return false;
            gaps[0] += holes(s_picture[0]);
            gaps[1] += holes(s_picture[1]);
        }
        plat_log("check %-6s background showing: %c %d px, %s %d px", s->name, k_letter[arm], gaps[0],
                 with == ARM_F_FINE ? "F*" : (char[2]){ k_letter[with], 0 }, gaps[1]);
    }
    only_log("both eyes, every arm");
    tess_list* list = malloc(sizeof *list);
    bool ok = list != NULL;
    for (int arm = 0; ok && arm < ARM_COUNT; arm++) {
        char note[64];
        snprintf(note, sizeof note, "both eyes: %c", k_letter[arm]);
        only_log(note);
        for (int n = 0; ok && n < 6; n++)
            ok = frame(s_scene[SCENE_MOVING], (tess_arm)arm, true, 1.0f, n, 0x000000FF, list, NULL);
    }
    free(list);
    if (ok && (s_hung = !dr_begin()))
        ok = false;
    if (ok)
        dr_end();
    return ok;
}

/* ---- the measurement ---- */

typedef struct { uint8_t scene, arm; bool stereo, fast; } cell;
typedef struct {
    sample mean[MAX_ROUNDS], worst;
    uint32_t frames, draws, vertices, indices, lists;
} tally;

static cell s_cell[MAX_CELLS];
static tally s_tally[MAX_CELLS];
static int s_cells, s_rounds;
static u32 s_random, s_seed;

static u32 next_random(void)
{
    s_random ^= s_random << 13;
    s_random ^= s_random >> 17;
    return s_random ^= s_random << 5;
}

static void add_cells(bool fast, bool with_stereo)
{
    for (int stereo = 0; stereo <= (with_stereo ? 1 : 0); stereo++)
        for (int scene = 0; scene < SCENE_COUNT; scene++)
            for (int arm = 0; arm < ARM_COUNT; arm++)
                if (arm == ARM_NONE ? scene == SCENE_ROUND : arm < ARM_F || scene == SCENE_MOVING)
                    s_cell[s_cells++] = (cell){ (uint8_t)scene, (uint8_t)arm, stereo != 0, fast };
}

static float most(float a, float b) { return a > b ? a : b; }

static bool visit(int at, int round, float slider)
{
    static tess_list list;
    const cell* c = &s_cell[at];
    tally* t = &s_tally[at];
    sample sum = { 0.0f, 0.0f, 0.0f, 0.0f };
    gfxSet3D(c->stereo);
    /* One frame more than is counted: a frame's times are read when the next one starts. */
    for (int n = 0; n <= s_warm + s_frames; n++) {
        sample last;
        if (!frame(s_scene[c->scene], (tess_arm)c->arm, c->stereo, slider, n, 0x000000FF, &list, &last))
            return false;
        if (n <= s_warm)
            continue;
        sum.build += last.build; sum.submit += last.submit; sum.gpu += last.gpu; sum.frame += last.frame;
        t->worst.build = most(t->worst.build, last.build + last.submit);        /* of the CPU as a whole */
        t->worst.gpu = most(t->worst.gpu, last.gpu);
        t->worst.frame = most(t->worst.frame, last.frame);
        const uint32_t eyes = c->stereo ? 2 : 1;
        t->draws += list.count * eyes;
        t->vertices += list.vertices * eyes;
        t->indices += list.indices * eyes;
        t->lists++;
    }
    const float by = 1.0f / (float)s_frames;
    t->mean[round] = (sample){ sum.build * by, sum.submit * by, sum.gpu * by, sum.frame * by };
    t->frames += (uint32_t)s_frames;
    return true;
}

static bool keep_running(void) { return aptMainLoop(); }

/* Whole rounds until the time is up, two at least. Both clocks of a New 3DS take turns, the first one by lot. */
static bool measure(int least_rounds, int budget_s, float slider)
{
    int order[MAX_CELLS];
    const u64 start = svcGetSystemTick(), budget = (u64)budget_s * SYSCLOCK_ARM11;
    u64 longest = 0;
    for (s_rounds = 0; s_rounds < MAX_ROUNDS; s_rounds++) {
        const u64 from = svcGetSystemTick();
        if (s_rounds >= least_rounds && from - start + longest > budget)
            break;
        for (int i = 0; i < s_cells; i++)
            order[i] = i;
        for (int i = s_cells - 1; i > 0; i--) {
            const int j = (int)(next_random() % (u32)(i + 1)), keep = order[i];
            order[i] = order[j];
            order[j] = keep;
        }
        const bool fast_first = next_random() & 1;
        for (int pass = 0; pass < (s_new ? 2 : 1); pass++) {
            const bool fast = s_new && (pass == 0) == fast_first;
            if (s_new)
                osSetSpeedupEnable(fast);
            for (int i = 0; i < s_cells; i++) {
                if (s_cell[order[i]].fast != fast)
                    continue;
                if (!keep_running() || !visit(order[i], s_rounds, slider))
                    return false;
            }
        }
        const u64 took = svcGetSystemTick() - from;
        longest = took > longest ? took : longest;
        printf("\x1b[28;0Hround %d, %lu s of %d      ", s_rounds + 1, (unsigned long)((svcGetSystemTick() - start) / SYSCLOCK_ARM11), budget_s);
        gfxFlushBuffers();
    }
    return true;
}

typedef enum { V_CPU, V_BUILD, V_SUBMIT, V_GPU, V_FRAME } value;
static float value_of(const sample* s, value v)
{
    switch (v) {
    case V_CPU: return s->build + s->submit;
    case V_BUILD: return s->build;
    case V_SUBMIT: return s->submit;
    case V_GPU: return s->gpu;
    default: return s->frame;
    }
}

/* Of the rounds' means, or with `less` >= 0 of their difference from that cell in the same round. */
static float mean_of(int at, int less, value v, float* error)
{
    float sum = 0.0f, squares = 0.0f;
    for (int r = 0; r < s_rounds; r++)
        sum += value_of(&s_tally[at].mean[r], v) - (less < 0 ? 0.0f : value_of(&s_tally[less].mean[r], v));
    const float mean = s_rounds ? sum / (float)s_rounds : 0.0f;
    for (int r = 0; r < s_rounds; r++) {
        const float d = value_of(&s_tally[at].mean[r], v) - (less < 0 ? 0.0f : value_of(&s_tally[less].mean[r], v)) - mean;
        squares += d * d;
    }
    if (error)
        *error = s_rounds > 1 ? sqrtf(squares / (float)(s_rounds - 1) / (float)s_rounds) : 0.0f;
    return mean;
}

static int find_cell(int scene, int arm, bool stereo, bool fast)
{
    for (int i = 0; i < s_cells; i++)
        if (s_cell[i].scene == scene && s_cell[i].arm == arm && s_cell[i].stereo == stereo && s_cell[i].fast == fast)
            return i;
    return -1;
}

/* ---- the report ---- */

static const char* clock_name(bool fast) { return fast ? "804" : "268"; }

static void report_paper(void)
{
    plat_log(" ");
    plat_log("PAPER ESTIMATE, not measured: shader work of one panel, one eye. One instruction = one cycle at 268 MHz, four");
    plat_log("vertex units (three and one geometry unit with a geometry shader), nothing for fetching, triangle setup or pixels.");
    plat_log("The units work while pixels are drawn: where the pixels take longer, the difference between arms does not show.");
    plat_log("arm  vertex runs x instr.  geometry instr.  emitted  triangles  cycles  400 panels");
    for (int arm = ARM_A; arm < ARM_COUNT; arm++) {
        const paper_panel* p = &k_paper[arm];
        const float vertex = (float)(p->vertices * p->vertex_instructions) / (p->geometry_instructions ? 3.0f : 4.0f);
        const float cycles = most(vertex, (float)p->geometry_instructions);
        plat_log(" %c   %11d x %-5d  %15d  %7d  %9d  %s  %s us", k_letter[arm], p->vertices, p->vertex_instructions,
                 p->geometry_instructions, p->emitted, p->triangles, num(cycles, 6, 0, false), num(cycles * 400.0f / 268.1f, 6, 1, false));
    }
}

static void report(float slider, bool finished)
{
    s_quiet = true;                         /* files only */
    plat_log(" ");
    plat_log("MEASURED%s: %d rounds of %d frames after %d to warm up; times in microseconds, mean +- standard error (worst frame)",
             finished ? "" : " (CUT SHORT)", s_rounds, s_frames, s_warm);
    plat_log("cpu = build + submit; gpu = citro3d's drawing time; no waiting for the screen in any of them");
    plat_log("scene  arm eyes clock |   gpu    +-  (worst) |   cpu    +-  (worst) = build + submit |  frame   +-  (worst) | draws shaded submitted | mesh KB");
    for (int i = 0; i < s_cells; i++) {
        const cell* c = &s_cell[i];
        const tally* t = &s_tally[i];
        float e[3];
        const float gpu = mean_of(i, -1, V_GPU, &e[0]), cpu = mean_of(i, -1, V_CPU, &e[1]), whole = mean_of(i, -1, V_FRAME, &e[2]);
        const uint32_t n = t->lists ? t->lists : 1;
        plat_log("%-6s  %c   %d   %s   | %s %s (%s) | %s %s (%s) = %s + %s | %s %s (%s) | %5lu %6lu %9lu | %5lu",
                 s_scene[c->scene]->name, k_letter[c->arm], c->stereo ? 2 : 1, clock_name(c->fast), num(gpu, 6, 0, false), num(e[0], 5, 1, false),
                 num(t->worst.gpu, 6, 0, false), num(cpu, 6, 0, false), num(e[1], 5, 1, false), num(t->worst.build, 6, 0, false), num(mean_of(i, -1, V_BUILD, NULL), 5, 0, false),
                 num(mean_of(i, -1, V_SUBMIT, NULL), 5, 0, false), num(whole, 6, 0, false), num(e[2], 5, 1, false), num(t->worst.frame, 6, 0, false), (unsigned long)(t->draws / n),
                 (unsigned long)(t->vertices / n), (unsigned long)(t->indices / n),
                 (unsigned long)(tess_arm_bytes(s_scene[c->scene], (tess_arm)c->arm) / 1024));
    }
    plat_log(" ");
    plat_log("AGAINST THE GAME TODAY, round by round (B; for the moving walls F too): minus is faster");
    for (int i = 0; i < s_cells; i++) {
        const cell* c = &s_cell[i];
        for (int with = ARM_B; with <= ARM_F; with += ARM_F - ARM_B) {
            if (c->arm == with || c->arm == ARM_NONE || (with == ARM_F && c->arm < ARM_F) || (with == ARM_B && c->arm >= ARM_F))
                continue;
            const int other = find_cell(c->scene, with, c->stereo, c->fast);
            float e[3];
            const float gpu = mean_of(i, other, V_GPU, &e[0]), cpu = mean_of(i, other, V_CPU, &e[1]), whole = mean_of(i, other, V_FRAME, &e[2]);
            plat_log("%-6s  %c - %c  eyes %d  clock %s  gpu %s +- %s  cpu %s +- %s  frame %s +- %s", s_scene[c->scene]->name,
                     k_letter[c->arm], k_letter[with], c->stereo ? 2 : 1, clock_name(c->fast), num(gpu, 7, 1, true), num(e[0], 5, 1, false), num(cpu, 7, 1, true),
                     num(e[1], 5, 1, false), num(whole, 7, 1, true), num(e[2], 5, 1, false));
        }
    }
    plat_log(" ");
    plat_log("csv,build,model,clock_mhz,slider,stereo_forced,scene,arm,eyes,rounds,frames,gpu_us,gpu_se,gpu_worst,cpu_us,cpu_se,cpu_worst,"
             "cpu_build_us,cpu_submit_us,frame_us,frame_se,frame_worst,draws,vertices_shaded,submitted,mesh_bytes");
    for (int i = 0; i < s_cells; i++) {
        const cell* c = &s_cell[i];
        const tally* t = &s_tally[i];
        float e[3];
        const float gpu = mean_of(i, -1, V_GPU, &e[0]), cpu = mean_of(i, -1, V_CPU, &e[1]), whole = mean_of(i, -1, V_FRAME, &e[2]);
        const uint32_t n = t->lists ? t->lists : 1;
        plat_log("csv,%s,%s,%s,%s,%d,%s,%c,%d,%d,%lu,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%lu,%lu,%lu,%lu", BUILD_ID,
                 model_name(), clock_name(c->fast), num(s_slider, 0, 2, false), slider != s_slider && c->stereo, s_scene[c->scene]->name,
                 k_letter[c->arm], c->stereo ? 2 : 1, s_rounds, (unsigned long)t->frames, num(gpu, 0, 1, false), num(e[0], 0, 2, false), num(t->worst.gpu, 0, 0, false),
                 num(cpu, 0, 1, false), num(e[1], 0, 2, false), num(t->worst.build, 0, 0, false), num(mean_of(i, -1, V_BUILD, NULL), 0, 1, false),
                 num(mean_of(i, -1, V_SUBMIT, NULL), 0, 1, false), num(whole, 0, 1, false), num(e[2], 0, 2, false), num(t->worst.frame, 0, 0, false), (unsigned long)(t->draws / n),
                 (unsigned long)(t->vertices / n), (unsigned long)(t->indices / n),
                 (unsigned long)tess_arm_bytes(s_scene[c->scene], (tess_arm)c->arm));
    }
    s_quiet = false;
}

/* The bottom screen: the last clock's rows, mono and stereo, GPU / CPU in ms. */
static void summary(void)
{
    const bool fast = s_new;
    printf("\x1b[2J\x1b[0;0H%s at %s MHz, build %s\nGPU ms/CPU ms, one eye | both eyes\n", model_name(), clock_name(fast), BUILD_ID);
    for (int scene = 0; scene < SCENE_COUNT; scene++)
        for (int arm = 0; arm < ARM_COUNT; arm++) {
            const int one = find_cell(scene, arm, false, fast), two = find_cell(scene, arm, true, fast);
            if (one < 0)
                continue;
            printf("%-6s %c %s/%s", s_scene[scene]->name, k_letter[arm], num(mean_of(one, -1, V_GPU, NULL) / 1000.0f, 5, 2, false),
                   num(mean_of(one, -1, V_CPU, NULL) / 1000.0f, 5, 2, false));
            if (two >= 0)
                printf(" | %s/%s", num(mean_of(two, -1, V_GPU, NULL) / 1000.0f, 5, 2, false), num(mean_of(two, -1, V_CPU, NULL) / 1000.0f, 5, 2, false));
            printf("\n");
        }
    gfxFlushBuffers();
}

static bool run(int least_rounds, int budget_s)
{
    s_slider = slider_now();
    const float slider = stereo_strength();
    s_cells = 0;
    memset(s_tally, 0, sizeof s_tally);
    s_seed = s_random = (u32)svcGetSystemTick() | 1u;
    if (s_new)
        add_cells(true, slider > 0.0f);
    add_cells(false, slider > 0.0f);
    plat_log(" ");
    plat_log("3D slider %s; stereo %s", num(s_slider, 0, 2, false),
             s_slider > 0.0f ? "timed at that slider" : slider > 0.0f ? "FORCED: both eyes drawn as with the slider at the top, though it is down and nobody would see it"
                                                      : "NOT TIMED: it needs the slider up (or a build with FORCE_STEREO=1)");
    plat_log("measuring %d combinations for about %d s, order seed %08lx", s_cells, budget_s, (unsigned long)s_seed);
    gfxFlushBuffers();
    const bool ok = measure(least_rounds, budget_s, slider);
    if (s_new)
        osSetSpeedupEnable(true);
    report(slider, ok);
    plat_log("command buffer peak %s%%", num(dr_command_peak() * 100.0f, 0, 0, false));
    if (ok)
        summary();
    return ok;
}

/* ---- by hand ---- */

static void by_hand(void)
{
    int arm = ARM_B, scene = SCENE_ROUND, n = 0;
    bool stereo = false, fly = true, show = true;
    float gpu = 0.0f, cpu = 0.0f;
    static tess_list list;
    while (keep_running()) {
        hidScanInput();
        const u32 down = hidKeysDown();
        if (down & KEY_START)
            return;
        if (down & KEY_SELECT) {
            s_result = fopen(RESULT_PATH, "a");
            run(3, BUDGET_S);
            plat_log("RESULT COMPLETE %s", BUILD_ID);
            if (s_result)
                fclose(s_result);
            s_result = NULL;
            printf("press A to go on\n");
            while (keep_running() && (hidScanInput(), !(hidKeysDown() & KEY_A)))
                gspWaitForVBlank();
            show = true;
        }
        const int old = arm;
        if (down & (KEY_RIGHT | KEY_R)) arm = (arm + 1) % ARM_COUNT;
        if (down & (KEY_LEFT | KEY_L)) arm = (arm + ARM_COUNT - 1) % ARM_COUNT;
        if (down & KEY_UP) scene = (scene + 1) % SCENE_COUNT;
        if (down & KEY_DOWN) scene = (scene + SCENE_COUNT - 1) % SCENE_COUNT;
        if (arm >= ARM_F && scene != SCENE_MOVING) {
            if (arm != old) scene = SCENE_MOVING; else arm = ARM_B;
        }
        if (down & KEY_X) stereo = !stereo;
        if (down & KEY_Y) fly = !fly;
        if (down & KEY_B && s_new) { static bool slow; slow = !slow; osSetSpeedupEnable(!slow); }
        gfxSet3D(stereo);
        sample last;
        if (!frame(s_scene[scene], (tess_arm)arm, stereo, stereo ? stereo_strength() : 0.0f, n % 480, 0x000000FF, &list, &last))
            return;
        n += fly;
        gpu += (last.gpu - gpu) * 0.05f;
        cpu += (last.build + last.submit - cpu) * 0.05f;
        if (show || down || n % 30 == 0) {
            printf("\x1b[2J\x1b[0;0HN2O tessellation probe %s\n\n%c  %s\n\nscene %s, %s\n\ngpu %s ms   cpu %s ms\n%lu draws, %lu vertices shaded\n\n"
                   "left/right  arm\nup/down     tunnel\nX  both eyes (3D slider up)\nY  stop or fly\n%sSELECT  the whole test, %d s\nSTART   leave\n",
                   BUILD_ID, k_letter[arm], k_what[arm], s_scene[scene]->name, stereo ? "both eyes" : "one eye", num(gpu / 1000.0f, 6, 3, false),
                   num(cpu / 1000.0f, 6, 3, false), (unsigned long)list.count, (unsigned long)list.vertices, s_new ? "B  268 / 804 MHz\n" : "", BUDGET_S);
            show = false;
            gfxFlushBuffers();
        }
        gspWaitForVBlank();
    }
}

/* ---- start and end ---- */

/* emurun.sh leaves this file; a console build that runs by itself does not look for it. */
static bool under_emurun(bool* hold)
{
    FILE* f = AUTORUN ? NULL : fopen("sdmc:/3ds/n2o/n2o_test.cfg", "r");
    char line[128];
    *hold = false;
    if (!f)
        return false;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, "hold=1", 6))
            *hold = true;
    fclose(f);
    return true;
}

static void* load_pack(n2o_pack* pack)
{
    FILE* f = fopen("romfs:/tess.pak", "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    const size_t size = (size_t)ftell(f);
    rewind(f);
    void* data = malloc(size);
    const bool ok = data && fread(data, 1, size, f) == size && n2o_pack_open(pack, data, size);
    fclose(f);
    if (!ok) {
        free(data);
        return NULL;
    }
    return data;
}

static bool set_up(void)
{
    n2o_pack pack;
    void* data = load_pack(&pack);
    if (!data || !dr_init()) {
        plat_log(data ? "the renderer did not start" : "romfs:/tess.pak is missing or damaged");
        return false;
    }
    const u32 before = linearSpaceFree();
    for (int i = 0; i < SCENE_COUNT; i++) {
        s_scene[i] = malloc(sizeof *s_scene[i]);
        if (!s_scene[i] || !tess_scene_load(s_scene[i], (tess_scene_id)i, &pack))
            return false;
        tess_scene* s = s_scene[i];
        plat_log("%-6s level %2d: KB of mesh for the tunnel  1x1 %lu  2x2 %lu  4x4 %lu  control %lu;  F writes %lu a frame;  largest bulge %s",
                 s->name, s->level, (unsigned long)(tess_arm_bytes(s, ARM_A) / 1024), (unsigned long)(tess_arm_bytes(s, ARM_B) / 1024),
                 (unsigned long)(tess_arm_bytes(s, ARM_C) / 1024), (unsigned long)(tess_arm_bytes(s, ARM_D) / 1024),
                 (unsigned long)(tess_arm_bytes(s, ARM_F) / 1024), num(s->worst_bulge, 0, 1, false));
    }
    plat_log("linear memory: %lu KB used by textures and meshes of all arms, %lu KB left", (unsigned long)((before - linearSpaceFree()) / 1024),
             (unsigned long)(linearSpaceFree() / 1024));
    for (int i = 0; i < 2; i++)
        if (!(s_picture[i] = malloc(PICTURE)))
            return false;
    return true;                            /* the pack stays: the scenes point into it */
}

int main(void)
{
    bool hold = false;
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/n2o", 0777);
    s_result = fopen(RESULT_PATH, "w");
    s_log = fopen("sdmc:/3ds/n2o/n2o.log", "w");
    APT_CheckNew3DS(&s_new);
    if (R_SUCCEEDED(cfguInit())) {
        CFGU_GetSystemModel(&s_model);
        cfguExit();
    }
    if (s_new)
        osSetSpeedupEnable(true);
    if (AUTORUN)
        aptSetSleepAllowed(false);
    const bool testing = under_emurun(&hold);
    plat_log("N2O tessellation probe, build %s%s%s", BUILD_ID, AUTORUN ? ", runs by itself" : "", FORCE_STEREO ? ", stereo forced" : "");
    plat_log("%s (model %d), %s; %s", model_name(), s_model, s_new ? "clocks 804 and 268 MHz" : "clock 268 MHz",
             testing ? "EMULATOR: the times below are worthless" : "if this is an emulator, its times are worthless");
    plat_log("%d rings in view; arms:", TESS_RINGS);
    for (int i = ARM_A; i < ARM_COUNT; i++)
        plat_log("  %c  %s", k_letter[i], k_what[i]);

    bool ok = R_SUCCEEDED(romfsInit()) && set_up();
    if (ok) {
        /* Pictures for looking at: emurun fetches frame.ppm, the console's loop only .log files. It is a PPM either way. */
        s_sheet = fopen(testing ? "sdmc:/3ds/n2o/frame.ppm" : "sdmc:/3ds/n2o/tess_frames.log", "wb");
        const char* const blank = "P6\n400 00000\n255\n";
        if (s_sheet)
            fputs(blank, s_sheet);
        ok = check_pictures();
        if (s_sheet) {
            rewind(s_sheet);
            fprintf(s_sheet, "P6\n400 %05d\n255\n", s_sheet_count * DR_H);
            fclose(s_sheet);
        }
        report_paper();
    }
    if (ok && (AUTORUN || testing)) {
        if (testing) {
            s_warm = 2;
            s_frames = 3;
        }
        ok = run(2, testing ? 1 : BUDGET_S);
    }
    if (s_hung)
        plat_log("THE GPU STOPPED: it did not finish a frame within 3 s. n2o.log names the arm.");
    plat_log("%s", ok ? "all steps done" : "STOPPED EARLY");
    plat_log("RESULT COMPLETE %s", BUILD_ID);
    if (s_result)
        fclose(s_result);
    s_result = NULL;
    if (s_hung) {
        if (s_log)
            fclose(s_log);
        dr_abandon();
    }

    if (testing && hold && ok) {
        only_log("test: holding");
        static tess_list list;
        while (keep_running() && frame(s_scene[SCENE_ROUND], ARM_D, false, 0.0f, 17, 0x000000FF, &list, NULL))
            gspWaitForVBlank();
    } else if (!AUTORUN && !testing && ok)
        by_hand();
    else if (!AUTORUN && !testing) {
        printf("\nSTART: leave\n");
        while (keep_running() && (hidScanInput(), !(hidKeysDown() & KEY_START)))
            gspWaitForVBlank();
    }
    if (s_new)
        osSetSpeedupEnable(false);
    if (s_hung) {                           /* by hand, or while holding */
        if (s_log)
            fclose(s_log);
        dr_abandon();
    }
    dr_exit();
    only_log(ok ? "exit: ok" : "exit: failed");
    if (s_log)
        fclose(s_log);
    romfsExit();
    gfxExit();
    if (AUTORUN)
        n2o_hw_return_to_stub();
    return 0;
}
