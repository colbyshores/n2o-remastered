/* The ladder: what about a geometry shader stops a console's GPU? Steps 0 to 8 draw arm D's corners through one program
 * each, from the safest to the most suspect: one primitive, a picture's worth, 30 frames in a row, never a plain program in
 * between. Steps from 20 on go back to the game's plain shader, each in another way. Every single frame has its own line in the log, written BEFORE it starts and closed at once, and
 * is waited for: the last line names the frame that stopped the GPU. A stop ends the run, so STEPS chooses what to try.
 *
 * Old 3DS, 2026-12-23: steps 0 to 8 all run, 16 registers in and outputs written in pieces included. Steps 22 and 27 run:
 * the plain program comes from the geometry shader's own binary, so citro3d sends no code. Steps 20, 24, 25 and 26 stop the
 * GPU: the plain program comes from another binary. 21 and 23 are parts of 20 and were not run alone.
 *
 *   make ladder [STEPS=0,1,2]     .../tess_probe_auto/n2o_tess_ladder.3dsx, for hwrun.sh --result tess_ladder.txt */
#include "draw.h"
#include "scene.h"

#include "../../src/hw_loop.h"
#include "build_id.h"
#include "ladder_shbin.h"

#include "n2o/platform.h"

#include <citro3d.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef STEPS
#define STEPS 0, 1, 2, 3, 4, 5, 6, 7, 8, 20, 21, 22, 23, 24, 25, 26, 27
#endif
#define RESULT_PATH "sdmc:/3ds/n2o/tess_ladder.txt"

void plat_log(const char* format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    puts(line);
    static bool begun, complete;            /* RESULT COMPLETE ends the result; n2o.log goes on */
    static const char* const k_path[2] = { RESULT_PATH, "sdmc:/3ds/n2o/n2o.log" };
    for (int i = complete ? 1 : 0; i < 2; i++) {
        FILE* f = fopen(k_path[i], begun ? "a" : "w");
        if (f) {
            fprintf(f, "%s\n", line);
            fclose(f);
        }
    }
    begun = true;
    complete |= !strncmp(line, "RESULT", 6);
}

enum { V_WHOLE, V_SPLIT, G_PASS12, G_PASS16, G_QUAD16, G_WHOLE, G_SPLIT, V_GAME };      /* the order of LADDER in the Makefile */
enum { OWN_E = 7, OWN_H = 8, SAME_BINARY = 9 };
static const struct { const char* name; int vertex, geometry, registers; } k_step[] = {
    { "whole vertex, 12 in, 1 triangle out", V_WHOLE, G_PASS12, 12 },
    { "split vertex, 12 in, 1 triangle out", V_SPLIT, G_PASS12, 12 },
    { "whole vertex, 16 in, 1 triangle out", V_WHOLE, G_PASS16, 16 },
    { "whole vertex, 16 in, 2 triangles out", V_WHOLE, G_QUAD16, 16 },
    { "whole vertex, whole 2x2", V_WHOLE, G_WHOLE, 16 },
    { "split vertex, whole 2x2", V_SPLIT, G_WHOLE, 16 },
    { "arm D as it was: split vertex, split 2x2", V_SPLIT, G_SPLIT, 16 },
    { "arm E's shader", STAGE_PATCH4, STAGE_PATCH4_CUT, 16 },
    { "arm H's shader", STAGE_WAVE2, STAGE_WAVE2_CUT, 16 },
    { "the game's shader in the ladder's binary", V_GAME, 0, 0 },
};
/* Steps from LEAVE on: 30 frames of arm D (or E), then the game's plain shader, leaving geometry mode in one of these ways. */
enum { LEAVE = 20 };
static const struct { const char* name; int how; bool same_binary, then_own, arm_e; } k_leave[] = {
    { "a list to settle, and empty writes", DR_LEAVE_SETTLE | DR_LEAVE_PRIMITIVE, false, false, false },
    { "a list to settle", DR_LEAVE_SETTLE, false, false, false },
    { "nothing, but the plain program is of the same binary: no new code is sent", 0, true, false, false },
    { "empty writes after each geometry draw", DR_LEAVE_PRIMITIVE, false, false, false },
    { "nothing, as in the first console runs", 0, false, false, false },
    { "a frame with a plain program of the same binary, then the one of another", 0, true, true, false },
    { "a list that sends the plain program's code to the geometry unit", DR_LEAVE_CODE, false, false, false },
    { "nothing, but as the probe does it: arm E, then arm B, of one binary longer than 512 instructions", 0, false, false, true },
};
enum { STEP_COUNT = sizeof k_step / sizeof k_step[0] };

static tess_scene s_scene;
static tess_list s_corners, s_plain;
static tess_camera s_camera;

static bool finished(void) { return dr_begin() && (dr_end(), true); }

/* `at` < 0: the game's own shader on its 2x2 mesh. */
static bool one(const char* what, int at, int corner_limit)
{
    plat_log("  %s ...", what);
    if (!dr_begin())
        return false;
    if (at < 0)
        dr_walls(&s_scene, ARM_B, &s_camera, &s_plain, false, 0.0f, 0x000000FF);
    else
        dr_ladder_walls(at, corner_limit, &s_scene, &s_camera, at == SAME_BINARY ? &s_plain : &s_corners);
    dr_end();
    return finished();
}

static void look_from_the_start(void)
{
    tess_camera_at(&s_scene, 0, &s_camera);
    tess_draws(&s_scene, ARM_B, &s_camera, &s_plain);
    tess_draws(&s_scene, ARM_D, &s_camera, &s_corners);
}

/* A unit left with old code or numbers draws wrong triangles before it stops anything: compared with
 * arm B's picture in the probe's own first console run. An emulator's differs. */
static bool same_picture(void)
{
    static u8 now[DR_W * DR_H * 3];
    if (!dr_capture(0, now))
        return false;
    u32 h = 2166136261u;
    for (size_t i = 0; i < sizeof now; i++)
        h = (h ^ now[i]) * 16777619u;
    plat_log("    picture %08lx, %s", (unsigned long)h, h == 0xDF1F0873u ? "right" : "ANOTHER");
    return true;
}

static bool many(int at)
{
    plat_log("  30 frames ...");
    for (int n = 0; n < 30; n++) {
        tess_camera_at(&s_scene, n, &s_camera);
        tess_draws(&s_scene, ARM_D, &s_camera, &s_corners);
        if (!dr_begin())
            return false;
        dr_ladder_walls(at, 0, &s_scene, &s_camera, &s_corners);
        dr_end();
    }
    if (!dr_begin())
        return false;
    const int gpu_us = (int)(C3D_GetDrawingTime() * 1000.0f);
    dr_end();
    look_from_the_start();
    plat_log("  the last one took the GPU %d us", gpu_us);
    return true;
}

static bool climb(void)
{
    static const int k_order[] = { STEPS };
    if (!one("plain frame first", -1, 0) || !same_picture() || !one("and another", -1, 0) || !same_picture())
        return false;
    for (size_t i = 0; i < sizeof k_order / sizeof k_order[0]; i++) {
        const int at = k_order[i];
        if (at < LEAVE) {
            plat_log("step %d: %s", at, k_step[at].name);
            if (!one("one primitive a draw", at, k_step[at].registers / 4 * (at < 2 ? 4 : 1)) || !one("all of them", at, 0) || !many(at))
                return false;
            continue;
        }
        plat_log("step %d: leaving geometry mode by %s", at, k_leave[at - LEAVE].name);
        dr_ladder_leave(k_leave[at - LEAVE].how);
        const int plain = k_leave[at - LEAVE].same_binary ? SAME_BINARY : -1;
        for (int turn = 0; turn < 5; turn++)
            if (!many(k_leave[at - LEAVE].arm_e ? OWN_E : 6) || !one("a plain frame", plain, 0) || !same_picture() ||
                !one("a second one", k_leave[at - LEAVE].then_own ? -1 : plain, 0) || !same_picture())
                return false;
    }
    return true;
}

static bool set_up(void)
{
    static n2o_pack pack;
    FILE* f = R_SUCCEEDED(romfsInit()) ? fopen("romfs:/tess.pak", "rb") : NULL;
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    const size_t size = (size_t)ftell(f);
    rewind(f);
    void* data = malloc(size);
    const bool read = data && fread(data, 1, size, f) == size;
    fclose(f);
    if (!read || !n2o_pack_open(&pack, data, size) || !dr_init() || !tess_scene_load(&s_scene, SCENE_ROUND, &pack))
        return false;
    DVLB_s* const ladder = DVLB_ParseFile((u32*)(uintptr_t)ladder_shbin, ladder_shbin_size);
    for (int i = 0; i < STEP_COUNT; i++)
        if (!dr_ladder_load(i, i == OWN_E || i == OWN_H ? dr_ladder_arms() : ladder, k_step[i].vertex, k_step[i].geometry,
                            k_step[i].registers, k_step[i].name))
            return false;
    look_from_the_start();
    return true;
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    aptSetSleepAllowed(false);
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/n2o", 0777);
    plat_log("N2O tessellation ladder, build %s", BUILD_ID);
    const bool ready = set_up();
    const bool ok = ready && climb();
    if (!ok)
        plat_log(ready ? "THE GPU STOPPED: the frame above did not finish within 3 s" : "it could not start");
    else
        plat_log("every step ran");
    plat_log("RESULT COMPLETE %s", BUILD_ID);
    if (ready && !ok)
        dr_abandon();                       /* plat_log closed its files */
    dr_exit();
    plat_log("exit: ok");
    romfsExit();
    gfxExit();
    n2o_hw_return_to_stub();
    return 0;
}
