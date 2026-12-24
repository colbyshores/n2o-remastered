/* The audio probe (SPEC.md P0): drives n2o/audio.h on a console or in the emulator with synthetic
 * sounds, checks what can be checked from inside, and logs core, underruns and queue depths to the
 * screen, the debug port and the game's own log file, sdmc:/3ds/n2o/n2o.log, so
 * n2o_3ds/tools/emurun.sh runs it too.
 *
 * Two libc/libctru calls are wrapped at link time so that faults can be made on purpose: fread, to
 * stall the card until the music runs dry, and aptHook, to send suspend and resume. */
#include <3ds.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../../src/audio_3ds.h"
#include "n2o/audio.h"
#include "n2o/platform.h"

static FILE* s_log;
static int s_failed, s_passed;
static bool s_quit;

void plat_log(const char* format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    puts(line);
    svcOutputDebugString(line, (s32)strlen(line));
    if (s_log) {
        fprintf(s_log, "%s\n", line);
        fflush(s_log);
    }
}

static _Atomic int s_stall_ms;
size_t __real_fread(void* data, size_t size, size_t count, FILE* file);
size_t __wrap_fread(void* data, size_t size, size_t count, FILE* file)
{
    const int stall = atomic_exchange(&s_stall_ms, 0);
    if (stall)
        svcSleepThread((s64)stall * 1000000);
    return __real_fread(data, size, count, file);
}

static aptHookFn s_hook;
void __real_aptHook(aptHookCookie* cookie, aptHookFn hook, void* param);
void __wrap_aptHook(aptHookCookie* cookie, aptHookFn hook, void* param)
{
    s_hook = hook;
    __real_aptHook(cookie, hook, param);
}

static void report(const char* what)
{
    n2o_audio_stats s;
    au_3ds_counters c;
    au_stats(&s);
    au_3ds_count(&c);
    plat_log("%s: core %d, underruns %lu, voices %lu, dropped %lu, steals %lu", what, s.core, (unsigned long)s.underruns,
             (unsigned long)s.voices_active, (unsigned long)s.dropped_commands, (unsigned long)c.steals);
    plat_log("  music %lu/%lu lowest %ld loops %lu fail %lu, ring peak %lu/%lu", (unsigned long)c.music_queued,
             (unsigned long)c.music_buffers, (long)(s32)c.music_lowest, (unsigned long)c.music_loops,
             (unsigned long)c.read_failures, (unsigned long)c.commands_peak, (unsigned long)c.commands_size);
    plat_log("  read max %lu us, pass max %lu us, DSP frames lost %lu", (unsigned long)c.slowest_read_us,
             (unsigned long)c.slowest_pass_us, (unsigned long)c.dsp_dropped_frames);
}

static void expect(bool ok, const char* what)
{
    ok ? s_passed++ : s_failed++;
    plat_log("%s  %s", ok ? "PASS" : "FAIL", what);
}

static u32 frame(void)
{
    if (!aptMainLoop())
        s_quit = true;
    hidScanInput();
    if (hidKeysDown() & KEY_START)
        s_quit = true;
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
    return hidKeysDown();
}

static void run(int ms)
{
    for (const u64 end = osGetTime() + (u64)ms; osGetTime() < end && !s_quit;)
        frame();
}

static n2o_audio_stats stats(void) { n2o_audio_stats s; au_stats(&s); return s; }
static au_3ds_counters counters(void) { au_3ds_counters c; au_3ds_count(&c); return c; }

/* Above every thread on core 0 but ndsp's, and never yielding: only a worker elsewhere still runs. */
static void own_core(void)
{
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x19);
    const n2o_voice hum = au_play(1, 0.0f, 0.0f, 1.0f);
    for (const u64 end = svcGetSystemTick() + SYSCLOCK_ARM11 / 5; svcGetSystemTick() < end;)
        ;
    const bool ran = stats().voices_active == 1;
    svcSetThreadPriority(CUR_THREAD_HANDLE, priority);
    au_stop(hum);
    expect(ran, "the worker runs while the main thread hogs core 0");
}

static void music_and_effects(void)
{
    expect(stats().core == 1, "the worker was given core 1");
    own_core();
    au_music_volume(0.6f);
    au_music_play(0, true);
    run(2000);
    report("music");
    expect(counters().music_queued >= counters().music_buffers - 1, "music queue full after 2 s");
    expect(stats().underruns == 0, "no underrun");

    plat_log("listen: blip left, centre, right, low, high");
    static const float k[5][2] = { { -1.0f, 1.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 0.0f, 0.5f }, { 0.0f, 2.0f } };
    for (int i = 0; i < 5; i++) {
        au_play(0, 0.9f, k[i][0], k[i][1]);
        run(500);
    }
    expect(stats().voices_active == 0, "one-shots give their voices back");

    plat_log("listen: a hum moving left to right, rising");
    const n2o_voice hum = au_play(1, 0.8f, -1.0f, 1.0f);
    for (int i = 0; i <= 120 && !s_quit; i++) {
        au_update(hum, 0.8f, (float)i / 60.0f - 1.0f, 1.0f + (float)i / 120.0f);
        frame();
    }
    expect(stats().voices_active == 1, "a looping effect keeps playing");
    au_stop(hum);
    run(100);
    expect(stats().voices_active == 0, "and stops when told");
}

static void overload(void)
{
    const uint32_t steals = counters().steals;
    for (int i = 0; i < 40; i++)
        au_play(1, 0.05f + 0.001f * (float)i, 0.0f, 0.5f + 0.05f * (float)i);
    run(500);
    report("40 loops at once");
    expect(stats().voices_active == 23 && counters().steals - steals == 17, "23 voices, 17 stolen");
    for (int i = 0; i < 400; i++)
        au_update(1, 0.0f, 0.0f, 1.0f);
    au_stop_all();
    run(200);
    expect(stats().dropped_commands > 0 && stats().voices_active == 0, "a flooded ring drops updates, not the stop");
    expect(stats().underruns == 0, "music unharmed");
}

static void pauses(void)
{
    au_play(1, 0.5f, 0.0f, 1.0f);
    run(200);
    au_pause(true);
    plat_log("listen: one second of silence");
    run(1000);
    const uint32_t queued = counters().music_queued;
    expect(queued == counters().music_buffers && stats().voices_active == 1, "paused: queue full, voice kept");
    au_pause(false);
    run(500);
    if (s_hook) {
        plat_log("listen: silence again (suspend, sent by hand)");
        const u64 from = svcGetSystemTick();
        s_hook(APTHOOK_ONSUSPEND, NULL);
        plat_log("  the worker parked in %lu us", (unsigned long)((u32)(svcGetSystemTick() - from) / 268u));
        svcSleepThread(1500000000LL);
        s_hook(APTHOOK_ONRESTORE, NULL);
        run(500);
        expect(stats().underruns == 0, "suspend and resume without an underrun");
    }
    au_stop_all();
    run(3000);
    report("after the pauses");
    expect(counters().music_loops >= 1, "the track looped");
    expect(stats().underruns == 0, "no underrun across the loop");
}

static void faults(void)
{
    plat_log("listen: the music stops for a moment, then returns (card stalled 9 s)");
    atomic_store(&s_stall_ms, 9000);
    run(11000);
    report("after the stall");
    expect(stats().underruns == 1, "the drained channel was noticed once");
    expect(counters().music_queued >= counters().music_buffers - 1, "and the music came back");

    plat_log("listen: another tone, once, 1.9 s");
    au_music_play(1, false);
    run(1000);
    expect(counters().music_queued > 0, "second track plays");
    run(1800);
    expect(counters().music_queued == 0 && stats().underruns == 1, "and ends by itself, not as an underrun");
    au_music_play(7, true);
    run(200);
    expect(counters().read_failures == 1, "a missing track is reported and survived");
}

int main(void)
{
    size_t size = 0;
    n2o_pack pack;
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/n2o", 0777);
    s_log = fopen("sdmc:/3ds/n2o/n2o.log", "w");
    bool new_model = false;
    APT_CheckNew3DS(&new_model);
    plat_log("n2o audio probe, %s 3DS", new_model ? "New" : "Old");
    if (R_FAILED(romfsInit()))
        plat_log("no romfs");
    FILE* f = fopen("romfs:/n2o.pak", "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        size = (size_t)ftell(f);
        rewind(f);
    }
    void* data = memalign(128, size ? size : 1);
    if (!f || fread(data, 1, size, f) != size || !n2o_pack_open(&pack, data, size)) {
        plat_log("FAIL  romfs:/n2o.pak");
        s_quit = true;
    }
    if (f)
        fclose(f);
    const u32 linear = linearSpaceFree();

    if (!s_quit && !au_init(&pack)) {
        au_play(0, 1.0f, 0.0f, 1.0f);       /* silent, but every call is safe */
        au_music_play(0, true);
        au_shutdown();
        plat_log("SILENT  audio did not start; the calls are harmless");
        s_failed++;
    } else if (!s_quit) {
        music_and_effects();
        overload();
        pauses();
        faults();
        report("before shutdown");
        au_music_play(0, true);
        au_play(1, 0.5f, 0.0f, 1.0f);
        run(200);
        for (int round = 0; round < 3; round++) {   /* shut down while everything plays */
            const u64 from = svcGetSystemTick();
            au_shutdown();
            plat_log("shutdown took %lu us", (unsigned long)((u32)(svcGetSystemTick() - from) / 268u));
            const bool again = au_init(&pack);
            au_music_play(0, true);
            run(300);
            if (!again || stats().core != 1 || counters().music_queued == 0)
                s_failed++;
        }
        report("third session");
        expect(!s_failed, "started and shut down three times");
        plat_log("A: blip  B: noise  START or 10 s: leave");
        for (u64 end = osGetTime() + 10000; osGetTime() < end && !s_quit;) {
            const u32 keys = frame();
            if (keys)
                end = osGetTime() + 60000;
            if (keys & KEY_A)
                au_play(0, 1.0f, 0.0f, 1.0f);
            if (keys & KEY_B)
                au_play(2, 1.0f, 0.0f, 1.0f);
        }
        au_shutdown();
        expect(linearSpaceFree() == linear, "linear memory given back");
    }
    plat_log("exit: RESULT %s, %d passed, %d failed", s_failed || !s_passed ? "FAIL" : "PASS", s_passed, s_failed);
    if (s_log)
        fclose(s_log);
    romfsExit();
    gfxExit();
    return 0;
}
