/* The 3DS platform layer: memory split, services, files, pad, clock, log, and the apt loop. */
#include "n2o/bench.h"
#include "n2o/math.h"
#include "n2o/platform.h"
#include "n2o/prof.h"
#include "hw_loop.h"
#include "port_3ds.h"

#include <3ds.h>
#include <citro3d.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>

#define SD_DIR "sdmc:/3ds/n2o/"
#define STICK_DEAD 0.10f
#define STICK_FULL (1.0f / 150.0f)      /* the circle pad reaches about 156 */

/* ---- memory ----
 * Textures, meshes, framebuffers and the command list live in the linear heap. The main heap holds
 * the pack without its textures (under 3 MB), one texture on its way to linear memory, a level's
 * temporary vertices, the game state, libctru and the main stack. The stack is 128 KB, because
 * libctru's 32 KB is one careless local array away from the heap. */
#define MAIN_HEAP (12u << 20)
#define BIG_MEMORY (96u << 20)          /* application memory that holds the 512 tier */
u32 __stacksize__ = 128 * 1024;
u32 __ctru_heap_size = 0, __ctru_linear_heap_size = 0;
extern u32 __ctru_heap, __ctru_linear_heap;
extern char *fake_heap_start, *fake_heap_end;
void __system_allocateHeaps(void);

void __system_allocateHeaps(void)
{
    Handle limits = 0;
    s64 most = 0, used = 0;
    ResourceLimitType type = RESLIMIT_COMMIT;
    if (R_FAILED(svcGetResourceLimit(&limits, CUR_PROCESS_HANDLE)))
        svcBreak(USERBREAK_PANIC);
    svcGetResourceLimitLimitValues(&most, limits, &type, 1);
    svcGetResourceLimitCurrentValues(&used, limits, &type, 1);
    svcCloseHandle(limits);

    const u32 left = (u32)(most - used) & ~0xFFFu;
    __ctru_heap_size = MAIN_HEAP;
    __ctru_linear_heap_size = left - __ctru_heap_size;
    if (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0, __ctru_heap_size, MEMOP_ALLOC,
                                  MEMPERM_READ | MEMPERM_WRITE)) ||
        R_FAILED(svcControlMemory(&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR,
                                  MEMPERM_READ | MEMPERM_WRITE)))
        svcBreak(USERBREAK_PANIC);
    mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);       /* gspInit needs it */
    fake_heap_start = (char*)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}

/* ---- log ----
 * No SD writes in the frame loop: one is easily 100 ms on a console. Before play, and whenever a test is watching,
 * every line goes out at once. In play (a person's build) lines wait in a buffer far larger than a session's few
 * lines, which goes out on HOME, sleep and exit (log_flush); the once-a-second statistics are only for tests and
 * the appliance. Those statistics filled the old 16 KB buffer every minute or so, and its write was the stall
 * players saw. */
#ifdef N2O_SD_BAIT
enum { LOG_BUFFER = 16 * 1024, HITCH_US = 33000, HITCHES = 48 };      /* 1.00-1.03, for the check's self-test */
#else
enum { LOG_BUFFER = 64 * 1024, HITCH_US = 33000, HITCHES = 48 };
#endif
static FILE* log_file;
static bool log_live, log_playing;
static char last_message[256];

static void log_line(bool flush, const char* format, va_list args)
{
    vsnprintf(last_message, sizeof last_message - 1, format, args);
    strcat(last_message, "\n");
    svcOutputDebugString(last_message, (s32)strlen(last_message));
    if (log_file) {
        fputs(last_message, log_file);
        if (log_live || (flush && !log_playing))
            fflush(log_file);
    }
}

void plat_log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    log_line(true, format, args);
    va_end(args);
}

static void __attribute__((format(printf, 1, 2))) log_quiet(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    log_line(false, format, args);
    va_end(args);
}

/* Frames slower than two vblanks, when and how long, written with the log (level loads among them). */
static struct { uint64_t since; uint32_t count, lost; struct { uint32_t at_ms, us; } item[HITCHES]; } s_hitches;

static void note_hitch(uint64_t now, uint32_t us)
{
    if (s_hitches.count == HITCHES) {
        s_hitches.lost++;
        return;
    }
    s_hitches.item[s_hitches.count].at_ms = (uint32_t)((now - s_hitches.since) / (SYSCLOCK_ARM11 / 1000));
    s_hitches.item[s_hitches.count++].us = us;
}

static void log_flush(void)
{
    if (!log_file)
        return;
    for (uint32_t i = 0; i < s_hitches.count; i++)
        fprintf(log_file, "hitch: at %lu.%lu s, %lu ms\n", (unsigned long)(s_hitches.item[i].at_ms / 1000),
                (unsigned long)(s_hitches.item[i].at_ms % 1000 / 100), (unsigned long)(s_hitches.item[i].us / 1000));
    if (s_hitches.lost)
        fprintf(log_file, "hitch: %lu more\n", (unsigned long)s_hitches.lost);
    s_hitches.count = s_hitches.lost = 0;
    fflush(log_file);
}

/* ---- what reaches the SD card in play ----
 * Every write of the card, whoever makes it (log, saves, updater), passes the device's write function, which is
 * wrapped here and counted while the frame loop runs. HOME, sleep and exit are not play: their hook stops the count
 * while it writes. A person's build should count none; `tools/build_port.sh cia` runs the program as a person's build
 * (test setting player=1) for longer than the old log buffer took to fill, and fails on any. */
static devoptab_t s_sd_device;
static ssize_t (*s_sd_write)(struct _reent* r, void* fd, const char* ptr, size_t len);
static volatile bool s_sd_counting;
static volatile uint32_t s_sd_play_writes;

static ssize_t counting_write(struct _reent* r, void* fd, const char* ptr, size_t len)
{
    if (s_sd_counting)
        s_sd_play_writes++;
    return s_sd_write(r, fd, ptr, len);
}

static void count_sd_writes(void)
{
    const int i = FindDevice("sdmc:");
    if (i < 0 || !devoptab_list[i] || !devoptab_list[i]->write_r)
        return;
    s_sd_device = *devoptab_list[i];
    s_sd_write = s_sd_device.write_r;
    s_sd_device.write_r = counting_write;
    devoptab_list[i] = &s_sd_device;
}

/* ---- clock ---- */

/* ticks * 1e9 / 268111856 without a division: the factor is 2^29 fixed point. */
uint64_t plat_time_ns(void)
{
    const uint64_t factor = (1000000000ull << 29) / SYSCLOCK_ARM11;
    const uint64_t t = svcGetSystemTick();
    return ((t >> 32) * factor << 3) + ((t & 0xFFFFFFFFu) * factor >> 29);
}

static unsigned long ticks_to_us(uint64_t ticks)        /* spans under a minute */
{
    return (unsigned long)((ticks * ((1000000ull << 32) / SYSCLOCK_ARM11)) >> 32);
}

/* ---- files ---- */

static const char* data_dir = "romfs:/256/";

const char* p3ds_data_dir(void) { return data_dir; }

/* Once, by console model. An Old 3DS never gets the 512 tier, nor does a New 3DS that runs us in an
 * Old 3DS's memory. */
static void choose_tier(bool new_model)
{
    struct stat st;
    if (new_model && osGetMemRegionSize(MEMREGION_APPLICATION) >= BIG_MEMORY && stat("romfs:/512/n2o.pak", &st) == 0)
        data_dir = "romfs:/512/";
    plat_log("boot: %s 3DS, %lu MB, data %s", new_model ? "New" : "Old",
             (unsigned long)(osGetMemRegionSize(MEMREGION_APPLICATION) >> 20), data_dir);
}

static FILE* open_data(const char* path)
{
    char full[256];
    snprintf(full, sizeof full, "%s%s", data_dir, path);
    FILE* file = fopen(full, "rb");
    if (file)
        setvbuf(file, NULL, _IONBF, 0);
    return file;
}

bool plat_read_range(const char* path, uint32_t offset, void* data, uint32_t size)
{
    FILE* file = open_data(path);
    const bool ok = file && fseek(file, (long)offset, SEEK_SET) == 0 && fread(data, 1, size, file) == size;
    if (file)
        fclose(file);
    return ok;
}

void plat_rumble(int who, int strength) { (void)who; (void)strength; }     /* no motor */
bool plat_has_rumble(void) { return false; }
bool plat_local_players(void) { return false; }   /* one set of buttons: two play over the network */

/* The 800px mode: every model but the Old 2DS, whose top screen cannot show one wide picture (libctru's gfx.h:
 * wide fails there, while the New 2DS XL takes it). Asked once at boot; a console whose configuration service
 * does not answer keeps the row hidden, as the safe mode. */
static bool s_wide_screen;
bool plat_has_wide_mode(void) { return s_wide_screen; }

/* The Old 2DS (CFG_MODEL_2DS) is one rigid wedge: its top and bottom sections share a single LCD panel and one
 * backlight, so powering the bottom section off blanks the whole display while the game and its sound keep running
 * (issue #3, "Black screen although still having sound"). The clamshells - Old 3DS, New 3DS, New 2DS XL - have
 * separate panels, so their bottom backlight can go dark for battery. Asked once at boot with the model; a console
 * whose configuration service does not answer is treated as single-panel too, so an unknown model keeps its display
 * lit rather than risking a black screen. s_old_2ds tells a known Old 2DS from an unknown model (both keep the panel
 * lit, but the log says which), so the boot line can name the Old 2DS only when it really is one. */
static bool s_single_panel;
static bool s_old_2ds;

/* 2x AA: the display transfer's 2x1 box-downscale, which every 3DS model has — Old, New, and both 2DSes:
 * unlike the 800px mode it needs no particular panel, only video memory for the oversized target, and the
 * renderer falls back to the plain size when that does not fit. */
bool plat_has_aa_2x(void) { return true; }

static void ask_model(void)
{
    u8 model = 0xFF;
    Result r = cfguInit();
    if (R_SUCCEEDED(r)) {
        r = CFGU_GetSystemModel(&model);
        cfguExit();
    }
    const bool known = R_SUCCEEDED(r);
    s_old_2ds = known && model == CFG_MODEL_2DS;
    s_wide_screen = known && model != CFG_MODEL_2DS;
    s_single_panel = !known || model == CFG_MODEL_2DS;
    plat_log("screen: model %u, 800px mode %s, bottom light %s", (unsigned)model,
             known ? (s_wide_screen ? "offered" : "hidden") : "hidden (the configuration service did not answer)",
             s_old_2ds ? "stays on (one LCD panel)" : s_single_panel ? "stays on (model unknown)" : "can go dark");
}

n2o_signs plat_signs(void) { return N2O_SIGNS_3DS; }

uint32_t plat_file_size(const char* path)
{
    char full[256];
    struct stat st;
    snprintf(full, sizeof full, "%s%s", data_dir, path);
    return stat(full, &st) == 0 && st.st_size > 0 ? (uint32_t)st.st_size : 0;
}

void* plat_read_file(const char* path, size_t* size)
{
    char full[256];
    *size = 0;
    snprintf(full, sizeof full, "%s%s", data_dir, path);
    FILE* file = fopen(full, "rb");
    if (!file) {
        plat_log("cannot open %s", full);
        return NULL;
    }
    setvbuf(file, NULL, _IONBF, 0);                     /* one large read, straight to its place */
    void* data = NULL;
    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && fseek(file, 0, SEEK_SET) == 0) {
        data = malloc((size_t)length);
        if (!data)
            plat_log("no memory for %s (%ld bytes)", full, length);
        else if (fread(data, 1, (size_t)length, file) != (size_t)length) {
            plat_log("short read of %s", full);
            free(data);
            data = NULL;
        }
    }
    fclose(file);
    if (data)
        *size = (size_t)length;
    return data;
}

/* Written beside the old save and then swapped, so losing power leaves one of the two. */
bool plat_save_write(const char* name, const void* data, size_t size)
{
    char path[128], fresh[128];
    snprintf(path, sizeof path, SD_DIR "%s", name);
    snprintf(fresh, sizeof fresh, SD_DIR "%s.new", name);
    FILE* file = fopen(fresh, "wb");
    if (!file)
        return false;
    bool ok = fwrite(data, 1, size, file) == size;
    ok = fclose(file) == 0 && ok;
    if (!ok)
        return false;
    remove(path);                                       /* FAT will not rename over a file */
    return rename(fresh, path) == 0;
}

static bool read_exactly(const char* path, void* data, size_t size)
{
    FILE* file = fopen(path, "rb");
    if (!file)
        return false;
    const bool ok = fread(data, 1, size, file) == size && fgetc(file) == EOF;
    fclose(file);
    return ok;
}

bool plat_save_read(const char* name, void* data, size_t size)
{
    char path[128], fresh[128];
    snprintf(path, sizeof path, SD_DIR "%s", name);
    snprintf(fresh, sizeof fresh, SD_DIR "%s.new", name);
    return read_exactly(path, data, size) || read_exactly(fresh, data, size);
}

#define SAVE_MOST 65536L
void* plat_save_load(const char* name, size_t* size)
{
    char path[128];
    snprintf(path, sizeof path, SD_DIR "%s", name);
    FILE* file = fopen(path, "rb");
    if (!file) {                                        /* power was lost between the two halves of plat_save_write */
        snprintf(path, sizeof path, SD_DIR "%s.new", name);
        file = fopen(path, "rb");
    }
    void* data = NULL;
    long length = -1;
    *size = 0;
    if (file && fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && length <= SAVE_MOST && fseek(file, 0, SEEK_SET) == 0)
        data = malloc((size_t)length);
    if (data && fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        data = NULL;
    }
    if (file)
        fclose(file);
    if (data)
        *size = (size_t)length;
    return data;
}

/* ---- pad ---- */

static float stick_axis(int raw)
{
    const float v = n2o_clamp((float)raw * STICK_FULL, -1.0f, 1.0f);
    const float size = fabsf(v);
    return size <= STICK_DEAD ? 0.0f : copysignf((size - STICK_DEAD) * (1.0f / (1.0f - STICK_DEAD)), v);
}

static n2o_pad read_pad(bool extra_buttons)
{
    static const struct { u32 key; uint32_t pad; } map[] = {    /* by position on the pad */
        { KEY_A, N2O_PAD_CIRCLE }, { KEY_B, N2O_PAD_CROSS }, { KEY_X, N2O_PAD_TRIANGLE }, { KEY_Y, N2O_PAD_SQUARE },
        { KEY_L, N2O_PAD_L1 }, { KEY_R, N2O_PAD_R1 }, { KEY_ZL, N2O_PAD_L2 }, { KEY_ZR, N2O_PAD_R2 },
        { KEY_START, N2O_PAD_START }, { KEY_SELECT, N2O_PAD_SELECT },
        { KEY_DUP, N2O_PAD_UP }, { KEY_DDOWN, N2O_PAD_DOWN }, { KEY_DLEFT, N2O_PAD_LEFT }, { KEY_DRIGHT, N2O_PAD_RIGHT },
    };
    hidScanInput();
    u32 keys = hidKeysHeld();
    if (extra_buttons) {                                /* ZL and ZR come from another service */
        irrstScanInput();
        keys |= irrstKeysHeld() & (KEY_ZL | KEY_ZR);
    }
    n2o_pad pad = { 0 };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (keys & map[i].key)
            pad.held |= map[i].pad;
    circlePosition c;
    hidCircleRead(&c);
    pad.stick_x = stick_axis(c.dx);
    pad.stick_y = stick_axis(c.dy);
    return pad;
}

/* ---- test settings ----
 * sdmc:/3ds/n2o/n2o_test.cfg, "key=value" lines: level, frames, dt, script, capture, lod, look, tour, bench, cpu_walls,
 * and net, net_address, net_port, net_local, net_pilot as in n2o_config; hold=1 keeps the last frame on screen instead of leaving;
 * update=1 lets the updater run; player=1 logs as a person's build does (the check of SD writes in play). */
static bool test_hold;
static bool test_update;
static bool test_any;                   /* a settings file: the updater waits unless update=1 */

static void read_test_config(n2o_config* config)
{
    static char script[128], capture[128], lod[64], look[8], address[16];
    char line[192];
    FILE* file = fopen(SD_DIR "n2o_test.cfg", "r");
    if (!file)
        return;
    log_live = test_any = true;
    bool player = false;
    while (fgets(line, sizeof line, file)) {
        line[strcspn(line, "\r\n")] = 0;
        char* value = strchr(line, '=');
        if (!value)
            continue;
        *value++ = 0;
        if (!strcmp(line, "level")) config->start_level = atoi(value);
        else if (!strcmp(line, "frames")) config->max_frames = atoi(value);
        else if (!strcmp(line, "dt")) config->fixed_dt = strtof(value, NULL);
        else if (!strcmp(line, "hold")) test_hold = atoi(value) != 0;
        else if (!strcmp(line, "script") && *value) { snprintf(script, sizeof script, "%s", value); config->script_path = script; }
        else if (!strcmp(line, "capture")) {        /* empty: no picture at the end (sdcheck) */
            snprintf(capture, sizeof capture, "%s", value);
            config->capture_path = *value ? capture : NULL;
        }
        else if (!strcmp(line, "lod") && *value) { snprintf(lod, sizeof lod, "%s", value); config->lod = lod; }
        else if (!strcmp(line, "look") && *value) { snprintf(look, sizeof look, "%s", value); config->look = look; }
        else if (!strcmp(line, "net")) config->net = atoi(value);
        else if (!strcmp(line, "net_address") && *value) { snprintf(address, sizeof address, "%s", value); config->net_address = address; }
        else if (!strcmp(line, "net_port")) config->net_port = atoi(value);
        else if (!strcmp(line, "net_local")) config->net_local = atoi(value);
        else if (!strcmp(line, "net_pilot")) config->net_pilot = atoi(value);
        else if (!strcmp(line, "tour")) config->tour = atoi(value);
        else if (!strcmp(line, "update")) test_update = atoi(value) != 0;
        else if (!strcmp(line, "bench")) config->bench = atoi(value);
        else if (!strcmp(line, "cpu_walls")) config->cpu_walls = atoi(value);
        else if (!strcmp(line, "player")) player = atoi(value) != 0;   /* log as a person's build does */
        else if (*value) plat_log("test: unknown setting %s", line);
    }
    fclose(file);
    log_live = !player;
    plat_log("test: level %d, frames %d, dt %ld us, script %s, capture %s", config->start_level, config->max_frames,
             (long)(config->fixed_dt * 1e6f), config->script_path ? config->script_path : "-",
             config->capture_path ? config->capture_path : "-");
}

/* ---- hardware runs ----
 * The appliance can deliver a program but no settings file, so `make HW=1` bakes them in: it plays
 * for HW_SECONDS, writes n2o.log, and hands the console back. */
#ifdef N2O_HW_SECONDS
static uint64_t hw_deadline;
static bool hw_time_is_up(void)
{
    const uint64_t now = svcGetSystemTick();
    if (N2O_HW_BENCH || N2O_HW_TOUR)            /* they end by themselves */
        return false;
    if (!hw_deadline)                           /* from the first frame, so loading does not count */
        hw_deadline = now + (uint64_t)N2O_HW_SECONDS * SYSCLOCK_ARM11;
    return now >= hw_deadline;
}
#else
static bool hw_time_is_up(void) { return false; }
#endif

/* ---- the experiment with detailed insects (n2o/bench.h) ----
 * `make HW=1 HW_BENCH=1`, or bench=1 in the test settings. The result goes to the log and to bench.txt. */
#ifndef N2O_HW_BENCH
#define N2O_HW_BENCH 0
#endif
#ifndef N2O_HW_BUILD
#define N2O_HW_BUILD "not-a-hardware-build"
#endif
static FILE* bench_file;
static void bench_line(const char* text)
{
    plat_log("%s", text);
    if (bench_file)
        fprintf(bench_file, "%s\n", text);
}

static bool bench_result(bool new_model)
{
    bench_file = fopen(SD_DIR "bench.txt", "w");
    bench_line(new_model ? "bench: New 3DS, 804 MHz" : "bench: Old 3DS, 268 MHz");
    const bool all = n2o_bench_report(bench_line);
    bench_line(all ? "RESULT COMPLETE " N2O_HW_BUILD : "RESULT INCOMPLETE " N2O_HW_BUILD);
    if (bench_file)
        fclose(bench_file);
    bench_file = NULL;
    return all;
}

/* ---- the loop ---- */

#ifdef N2O_PROFILE
static struct { uint64_t mark; uint32_t frame[N2O_PROF_PHASES], sum[N2O_PROF_PHASES], worst[N2O_PROF_PHASES], worst_all; } prof;

void n2o_prof(n2o_prof_phase phase)
{
    const uint64_t now = svcGetSystemTick();
    prof.frame[phase] += (uint32_t)(now - prof.mark);
    prof.mark = now;
}

static void prof_begin(void) { prof.mark = svcGetSystemTick(); }

static void prof_frame(void)
{
    uint32_t all = 0;
    for (int i = 0; i < N2O_PROF_PHASES; i++) {
        prof.sum[i] += prof.frame[i];
        all += i == N2O_PROF_WAIT ? 0 : prof.frame[i];
    }
    if (all > prof.worst_all) {
        prof.worst_all = all;
        memcpy(prof.worst, prof.frame, sizeof prof.worst);
    }
    memset(prof.frame, 0, sizeof prof.frame);
}

static void prof_report(uint32_t frames)
{
    static const char* const k_name[N2O_PROF_PHASES] = { "other", "step", "events", "sound", "ships", "objects", "effects", "walls", "hud", "flush", "wait", "record" };
    char text[400];
    int at = 0;
    for (int i = 0; i < N2O_PROF_PHASES; i++)
        at += snprintf(text + at, sizeof text - (size_t)at, " %s %lu/%lu", k_name[i], (unsigned long)ticks_to_us(prof.sum[i] / frames), (unsigned long)ticks_to_us(prof.worst[i]));
    log_quiet("prof: us, mean/worst frame:%s", text);
    memset(prof.sum, 0, sizeof prof.sum);
    prof.worst_all = 0;
}
#else
static void prof_begin(void) { }
static void prof_frame(void) { }
static void prof_report(uint32_t frames) { (void)frames; }
#endif

typedef struct { uint64_t since, last, cpu, worst; uint32_t frames; } frame_stats;
/* The least free linear heap and video memory seen since the targets came up: headroom for a profile.
 * Both are sampled once a second with the stat line, from the same reads it prints — a free-list walk every
 * frame would skew the very timings a profile measures — so a sub-second dip between stat lines can be
 * missed. The final values are taken after n2o_app_shutdown(), when the targets are gone. */
static uint32_t s_linear_min_kb, s_vram_min_kb;

static void count_frame(frame_stats* s, uint64_t start, uint64_t end, rd_c3d_totals* sum, bool bench)
{
    rd_c3d_totals t;
    rd_c3d_stats(&t);
    if (bench) {
        n2o_bench_add(&(n2o_bench_sample){ .cpu_us = (uint32_t)ticks_to_us(end - start - t.wait_ticks), .gpu_us = t.gpu_us,
            .frame_us = s->last ? (uint32_t)ticks_to_us(start - s->last) : 0, .linear_kb = linearSpaceFree() / 1024u, .dropped = t.dropped });
        s->last = start;
        return;
    }
    if (s->last && start - s->last > s->worst)
        s->worst = start - s->last;
    if (s->last && ticks_to_us(start - s->last) > HITCH_US)
        note_hitch(start, (uint32_t)ticks_to_us(start - s->last));
    s->last = start;
    s->cpu += end - start - t.wait_ticks;
    s->frames++;
    sum->draws += t.draws;
    sum->vertices += t.vertices;
    sum->dropped += t.dropped;
    sum->gpu_us += t.gpu_us;
    if (t.command_words_peak > sum->command_words_peak)
        sum->command_words_peak = t.command_words_peak;
    if (t.dynamic_vertices_peak > sum->dynamic_vertices_peak)
        sum->dynamic_vertices_peak = t.dynamic_vertices_peak;
    if (start - s->since < SYSCLOCK_ARM11)
        return;
#if !defined(N2O_HW_SECONDS) && !defined(N2O_SD_BAIT)      /* the bait: the bug of 1.00-1.03, for the check's self-test */
    if (!log_live) {                    /* a person's build: nothing to the card in play */
        *s = (frame_stats){ .since = start, .last = start };
        memset(sum, 0, sizeof *sum);
        return;
    }
#endif
    const unsigned long n = s->frames, frame = ticks_to_us(start - s->since) / n, cpu = ticks_to_us(s->cpu) / n;
    const unsigned long worst = ticks_to_us(s->worst), gpu = sum->gpu_us / n;
    const uint32_t lin_kb = linearSpaceFree() / 1024u, vram_kb = vramSpaceFree() / 1024u;
    if (lin_kb < s_linear_min_kb)
        s_linear_min_kb = lin_kb;                   /* the once-a-second minima, from these same reads */
    if (vram_kb < s_vram_min_kb)
        s_vram_min_kb = vram_kb;
    log_quiet("stat: frame %lu.%02lu ms (worst %lu.%02lu) cpu %lu.%02lu gpu %lu.%02lu eyes %lu draws %lu verts %lu "
              "dropped %lu cmd %lu/%lu words dyn %lu linear %lu KB free vram %lu KB",
              frame / 1000, frame % 1000 / 10, worst / 1000, worst % 1000 / 10, cpu / 1000, cpu % 1000 / 10,
              gpu / 1000, gpu % 1000 / 10, (unsigned long)t.eyes, sum->draws / n, sum->vertices / n,
              (unsigned long)sum->dropped, (unsigned long)sum->command_words_peak, (unsigned long)t.command_words,
              (unsigned long)sum->dynamic_vertices_peak, (unsigned long)lin_kb,
              (unsigned long)vram_kb);
    prof_report((uint32_t)n);
    *s = (frame_stats){ .since = start, .last = start };
    memset(sum, 0, sizeof *sum);
}

/* ---- the bottom screen: nothing is drawn there, so its backlight is off while the game is in front (battery) ----
 * As in ../mdk-sdl (and Turok and Perfect Dark before it, on consoles): gsp::Lcd is opened for one command and closed,
 * never held, above all not across HOME or sleep, where a held session deadlocks the change of applet. The HOME Menu
 * needs the screen and the launcher does not light it again, so suspend, sleep and exit light it; coming back only
 * sets a flag, and the frame loop takes it dark again. Emulators do not answer: the screen stays lit, nothing worse.
 * The Old 2DS is the exception (issue #3): its top and bottom share one LCD panel and one backlight, so powering the
 * bottom section off blanks the whole display while the game and sound keep running - a black screen with audio. On
 * that model the bottom light is never powered off, and lighting it lights both sections; the battery saving is simply
 * not available there. s_single_panel (set by ask_model, which runs before the first bottom_light call) decides. */
static aptHookCookie s_screen_hook;
static volatile bool s_dark_again;

static bool bottom_light(bool lit)
{
    /* The Old 2DS shares one panel: never power the bottom section off, or the whole display goes dark (issue #3).
     * Lighting it powers the bottom section on, whose bit drives the shared panel - the same call that worked in
     * v1.04 - so a suspend, sleep, failure screen or exit leaves the display lit. */
    if (s_single_panel) {
        if (!lit)
            return true;                       /* stays lit on purpose: one shared backlight, not a gsp::Lcd failure */
        if (R_FAILED(gspLcdInit()))
            return false;
        const Result result = GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTTOM);
        gspLcdExit();
        return R_SUCCEEDED(result);
    }
    if (R_FAILED(gspLcdInit()))
        return false;
    const Result result = lit ? GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTTOM) : GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTTOM);
    gspLcdExit();
    return R_SUCCEEDED(result);
}

static void on_screen_apt(APT_HookType type, void *param)
{
    (void)param;
    if (type == APTHOOK_ONRESTORE || type == APTHOOK_ONWAKEUP)
        s_dark_again = true;
    else if (type == APTHOOK_ONSUSPEND || type == APTHOOK_ONSLEEP || type == APTHOOK_ONEXIT) {
        bottom_light(true);
        const bool counting = s_sd_counting;
        s_sd_counting = false;
        log_flush();                    /* the game is not in front: a slow card costs nothing */
        s_sd_counting = counting;
    }
}

static void bottom_dark_again(void)
{
    if (s_dark_again) {
        s_dark_again = false;
        bottom_light(false);
    }
}

static void run(bool extra_buttons, bool bench)
{
    frame_stats stats = { .since = svcGetSystemTick() };
    rd_c3d_totals sum = { 0 };
    s_hitches.since = stats.since;
    log_flush();
    log_playing = true;
    s_sd_counting = true;
    rd_c3d_force_wide(N2O_HW_WIDE);
    rd_c3d_force_aa(N2O_HW_AA);
    while (aptMainLoop()) {
        bottom_dark_again();
        C3D_FrameSync();        /* start every frame at a vblank: the core's clock then steps evenly */
        const uint64_t start = svcGetSystemTick();
        if (bench)
            rd_c3d_force_stereo(n2o_bench_stereo());
        const n2o_pad pads[2] = { read_pad(extra_buttons) };
        prof_begin();
        const bool more = n2o_app_frame(pads);
        prof_frame();
        count_frame(&stats, start, svcGetSystemTick(), &sum, bench);
        if (!more || hw_time_is_up())
            break;
    }
    s_sd_counting = false;
    plat_log("sd: %lu writes while playing", (unsigned long)s_sd_play_writes);
    if (test_hold) {
        plat_log("test: holding the last frame");
        while (aptMainLoop()) {
            bottom_dark_again();
            gspWaitForVBlank();
        }
    }
}

/* Without a screen message a missing pack is just a black console. */
static void show_failure(void)
{
    bottom_light(true);                 /* the message is down there */
    consoleInit(GFX_BOTTOM, NULL);
    printf("N2O could not start.\n\n%s\nThe log is in " SD_DIR "n2o.log\n\nPress START.", last_message);
    while (!log_live && aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START)
            break;
        gfxFlushBuffers();
        gspWaitForVBlank();
    }
}

static void set_float_mode(void)        /* flush-to-zero and default-NaN, for this thread */
{
    u32 fpscr;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr | 1u << 24 | 1u << 25));
}

int main(void)
{
    n2o_config config = { .start_level = -1 };
    bool new_model = false;
    set_float_mode();
    count_sd_writes();
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/n2o", 0777);
    log_file = fopen(SD_DIR "n2o.log", "w");
    if (log_file)
        setvbuf(log_file, NULL, _IOFBF, LOG_BUFFER);

    gfxInitDefault();
    for (int side = 0; side < 2; side++) {      /* nothing is drawn below yet: black, not noise */
        u16 w, h;
        u8* pixels = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &w, &h);
        memset(pixels, 0, (size_t)w * h * 3);
        gfxFlushBuffers();
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
        gspWaitForVBlank();
    }
    ask_model();                                /* sets s_single_panel before the hook or the first bottom_light call */
    aptHook(&s_screen_hook, on_screen_apt, NULL);
    plat_log("screen: the bottom screen's backlight %s",
             s_old_2ds ? "stays on (the Old 2DS shares one LCD panel)"
             : s_single_panel ? "stays on (model unknown; keeping the panel lit)"
             : bottom_light(false) ? "is off" : "stays on (gsp::Lcd did not answer)");
    APT_CheckNew3DS(&new_model);
    osSetSpeedupEnable(new_model);              /* 804 MHz and the L2 cache are off until asked for */
    const bool extra_buttons = new_model && R_SUCCEEDED(irrstInit());
    plat_log("boot: N2O 3DS, main heap %lu KB, linear heap %lu KB, stack %lu KB", (unsigned long)__ctru_heap_size / 1024,
             (unsigned long)__ctru_linear_heap_size / 1024, (unsigned long)__stacksize__ / 1024);
    const Result romfs = romfsInit();
    if (R_FAILED(romfs))
        plat_log("romfs is missing (%08lx)", (unsigned long)romfs);
    choose_tier(new_model);
    read_test_config(&config);
#ifdef N2O_HW_SECONDS
    config.start_level = N2O_HW_LEVEL;
    config.bench = N2O_HW_BENCH;
    config.tour = N2O_HW_TOUR;
    config.net = N2O_HW_NET;
    config.net_address = N2O_HW_NET_ADDRESS;
    config.net_pilot = N2O_HW_NET != 0;
    config.lod = N2O_HW_LOD[0] ? N2O_HW_LOD : NULL;
    plat_log("hw: chain of detailed insects %s", config.lod ? config.lod : "of the target");
    plat_log("hw: build %s, %d seconds, level %d, stereo %s, 800px %s, 2x AA %s", N2O_HW_BUILD, N2O_HW_SECONDS, N2O_HW_LEVEL,
             N2O_HW_STEREO == 1 ? "forced up" : N2O_HW_STEREO == 2 ? "forced down" : "by the slider",
             N2O_HW_WIDE ? "forced" : "by the option", N2O_HW_AA ? "forced" : "by the option");
#endif

    bool complete = true;
    const bool started = n2o_app_init(&config);
    if (started) {
        const uint32_t lin0 = (uint32_t)linearSpaceFree() / 1024u, vram0 = (uint32_t)vramSpaceFree() / 1024u;
        plat_log("ready: linear %lu KB free, video memory %lu KB free", (unsigned long)lin0, (unsigned long)vram0);
        s_linear_min_kb = lin0;                     /* the minima cover the run from here */
        s_vram_min_kb = vram0;
#ifndef N2O_HW_SECONDS
        if (!test_any || test_update)           /* in a test only when it asks for that */
            update_begin();
#endif
        run(extra_buttons, config.bench != 0);
        plat_update_do(N2O_UPDATE_DROP);        /* its thread and the sockets end before the services */
        if (config.bench)
            complete = bench_result(new_model);
    } else {
        show_failure();
    }

    /* The reverse of the start: sound threads and GPU users before the services under them. */
    n2o_app_shutdown();
    const uint32_t linear_final_kb = (uint32_t)linearSpaceFree() / 1024u;   /* the targets are gone now */
    const uint32_t vram_final_kb = (uint32_t)vramSpaceFree() / 1024u;
    if (R_SUCCEEDED(romfs))
        romfsExit();
    if (extra_buttons)
        irrstExit();
    bottom_light(true);                 /* the launcher does not light it again */
    aptUnhook(&s_screen_hook);
    gfxExit();
    log_playing = false;
    log_flush();
    plat_log("exit: %s", started ? "clean" : "failed to start");
    if (s_linear_min_kb || s_vram_min_kb)
        plat_log("memory: linear min %lu KB, final %lu KB; VRAM min %lu KB, final %lu KB",
                 (unsigned long)s_linear_min_kb, (unsigned long)linear_final_kb,
                 (unsigned long)s_vram_min_kb, (unsigned long)vram_final_kb);
#ifdef N2O_HW_SECONDS
    plat_log("RESULT %s %s", complete && (started || !N2O_HW_BENCH) ? "COMPLETE" : "INCOMPLETE", N2O_HW_BUILD);
#endif
    (void)complete;
    if (log_file)
        fclose(log_file);
    log_file = NULL;
#ifdef N2O_HW_SECONDS
    n2o_hw_return_to_stub();
#endif
    return started ? 0 : 1;
}
