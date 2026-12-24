/* n2o/audio.h on the 3DS: one worker thread on core 1 makes every ndsp call. It streams the music
 * on channel 23 and plays effects on channels 0-22; the DSP decodes, resamples and mixes.
 *
 * libctru allows an application a single thread on core 1, so nothing else may ask for one.
 * All linear memory is taken in au_init, before the worker exists: linearAlloc has no lock.
 * The worker never logs, because plat_log may write to the SD card; it leaves numbers instead. */
#include <3ds.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../../n2o_core/src/audio/audio_internal.h"
#include "audio_3ds.h"
#include "n2o/platform.h"

enum {
    MUSIC_CHANNEL = AU_VOICES,
    MUSIC_BUFFERS = 16,                 /* 16 x 0.448 s = 7.2 s ahead, 128 KB */
    MUSIC_FRAMES = 1024,
    MUSIC_BYTES = MUSIC_FRAMES * N2O_DSP_FRAME_BYTES,
    TICK_NS = 4 * 1000 * 1000,          /* a DSP frame is 4.9 ms */
    SILENT_TICKS = 25,                  /* a queued channel this long silent is stuck */
    RESUME_TICKS = 25,                  /* ndsp restores its channels after the worker is let go */
    RETRY_TICKS = 250,
    CORE_SHARE = 30,                    /* percent of core 1 */
    STACK_BYTES = 16 * 1024,
    LINEAR_ALIGN = 32,                  /* a cache line */
};

typedef struct { ndspWaveBuf intro, loop; ndspAdpcmData intro_state, loop_state; const ndspWaveBuf* last; uint32_t rate; } voice_buffers;

static struct {
    Thread thread;
    LightEvent wake, started, parked;
    aptHookCookie apt;
    _Atomic bool quit, suspended;
    _Atomic int reported_core;
    int core;                           /* game thread */
    uint32_t failures_told;             /* game thread */

    au_sound sounds[AU_SOUNDS];         /* `data` in linear memory */
    uint8_t *effects, *music;
    voice_buffers voices[AU_VOICES];
    bool paused;                        /* by the game */

    _Atomic uint32_t underruns, queued, lowest, loops, failures, slowest_read, slowest_pass, dsp_dropped;
} s_audio;

/* The worker's own. Buffers are a ring: `count` of them from `oldest` are with the DSP. */
static struct {
    au_stream stream;
    ndspWaveBuf waves[MUSIC_BUFFERS];
    ndspAdpcmData states[MUSIC_BUFFERS];
    int oldest, count;
    bool active, loop, ended;
    bool started;                       /* a buffer was queued since the channel was set up */
    bool filled;                        /* the queue has been full once */
    float volume;
    int silent, grace, retry;
} s_music;

/* Up to 16 s; 32 bits keep the division a multiplication. */
static u32 microseconds(u64 ticks) { return (u32)ticks / (SYSCLOCK_ARM11 / 1000000u); }

static void keep_highest(_Atomic uint32_t* peak, uint32_t value)
{
    if (value > atomic_load_explicit(peak, memory_order_relaxed))
        atomic_store_explicit(peak, value, memory_order_relaxed);
}

static void add_one(_Atomic uint32_t* counter) { atomic_fetch_add_explicit(counter, 1, memory_order_relaxed); }

/* ---- channels ---- */

static void set_mix(int channel, float left, float right)
{
    float mix[12] = { left, right };
    ndspChnSetMix(channel, mix);
}

static void configure(int channel, const n2o_dsp_info* info, float rate, float left, float right)
{
    ndspChnWaveBufClear(channel);
    ndspChnReset(channel);
    ndspChnSetInterp(channel, NDSP_INTERP_POLYPHASE);
    ndspChnSetFormat(channel, NDSP_FORMAT_MONO_ADPCM);
    ndspChnSetAdpcmCoefs(channel, (u16*)info->coefs);
    ndspChnSetRate(channel, rate);
    set_mix(channel, left, right);
    ndspChnSetPaused(channel, s_audio.paused);
}

static void queue(int channel, ndspWaveBuf* wave, ndspAdpcmData* state, const uint8_t* data, uint32_t samples,
                  n2o_dsp_history history, bool looping)
{
    *state = (ndspAdpcmData){ data[0], history.last, history.before };
    *wave = (ndspWaveBuf){ .data_adpcm = (u8*)data, .nsamples = samples, .adpcm_data = state, .looping = looping };
    ndspChnWaveBufAdd(channel, wave);
}

/* `status` is written by ndsp's own thread. */
static bool played(const ndspWaveBuf* wave) { return *(const volatile u8*)&wave->status == NDSP_WBUF_DONE; }

/* ---- effects ---- */

static bool voice_start(int slot, int sfx, float left, float right, float pitch)
{
    const au_sound* sound = &s_audio.sounds[sfx];
    const n2o_dsp_info* info = &sound->info;
    voice_buffers* v = &s_audio.voices[slot];
    if (!sound->data)
        return false;
    configure(slot, info, au_playback_rate(info->rate, pitch), left, right);
    if (!info->loop_end || info->loop_start) {
        queue(slot, &v->intro, &v->intro_state, sound->data, info->loop_end ? info->loop_start : info->samples,
              info->start, false);
        v->last = &v->intro;
    }
    if (info->loop_end) {
        queue(slot, &v->loop, &v->loop_state, sound->data + n2o_dsp_frames(info->loop_start) * N2O_DSP_FRAME_BYTES,
              info->loop_end - info->loop_start, info->loop, true);
        v->last = &v->loop;
    }
    v->rate = info->rate;
    return true;
}

static void voice_set(int slot, float left, float right, float pitch)
{
    set_mix(slot, left, right);
    ndspChnSetRate(slot, au_playback_rate(s_audio.voices[slot].rate, pitch));
}

static void voice_stop(int slot) { ndspChnWaveBufClear(slot); }
static bool voice_done(int slot) { return played(s_audio.voices[slot].last); }

/* ---- music ---- */

static void configure_music(void)
{
    configure(MUSIC_CHANNEL, &s_music.stream.info, (float)s_music.stream.info.rate, s_music.volume, s_music.volume);
}

static void music_stop(void)
{
    if (!s_music.active)
        return;
    ndspChnWaveBufClear(MUSIC_CHANNEL);
    au_stream_close(&s_music.stream);
    if (s_music.count)                  /* the DSP may read this one for a few ms more: fill it last */
        s_music.oldest = (s_music.oldest + 1) % MUSIC_BUFFERS;
    s_music.count = 0;
    s_music.active = false;
}

/* Beside the folders of the packs, not in them: both consoles share the music. */
static void music_path(char* out, size_t size, int track) { snprintf(out, size, "romfs:/music/track%02d.dsp", track + 2); }

static void music_play(int track, bool loop)
{
    char path[48];
    music_stop();
    music_path(path, sizeof path, track);
    if (!au_stream_open(&s_music.stream, path)) {
        add_one(&s_audio.failures);
        return;
    }
    s_music.active = true;
    s_music.loop = loop;
    s_music.ended = s_music.started = s_music.filled = false;
    s_music.silent = s_music.retry = 0;
    configure_music();
}

static void music_volume(float volume)
{
    s_music.volume = volume;
    if (s_music.active)
        set_mix(MUSIC_CHANNEL, volume, volume);
}

static void collect_played(void)
{
    while (s_music.count && played(&s_music.waves[s_music.oldest])) {
        s_music.oldest = (s_music.oldest + 1) % MUSIC_BUFFERS;
        s_music.count--;
    }
}

/* ndsp does not start a channel again after it has run dry or stuck: set it up afresh and hand
 * back what is still queued. Every buffer carries its own decoder state, so this is seamless. */
static void restart_music(void)
{
    add_one(&s_audio.underruns);
    s_music.silent = 0;
    s_music.started = s_music.count > 0;
    configure_music();
    for (int n = 0; n < s_music.count; n++)
        ndspChnWaveBufAdd(MUSIC_CHANNEL, &s_music.waves[(s_music.oldest + n) % MUSIC_BUFFERS]);
}

/* One buffer at most, so a slow card delays waiting effects by one read and no more. */
static void refill_music(void)
{
    const int i = (s_music.oldest + s_music.count) % MUSIC_BUFFERS;
    uint8_t* data = s_audio.music + i * MUSIC_BYTES;
    const bool wraps = s_music.stream.next >= s_music.stream.info.samples;
    au_chunk chunk;
    const u64 from = svcGetSystemTick();
    const au_stream_result result = au_stream_read(&s_music.stream, data, MUSIC_FRAMES, s_music.loop, &chunk);
    keep_highest(&s_audio.slowest_read, microseconds(svcGetSystemTick() - from));
    if (result == AU_STREAM_END) {
        s_music.ended = true;
    } else if (result == AU_STREAM_FAILED) {
        add_one(&s_audio.failures);
        s_music.retry = RETRY_TICKS;
    } else {
        DSP_FlushDataCache(data, MUSIC_BYTES);
        collect_played();               /* the read may have outlasted the whole queue */
        if (!s_music.count && s_music.started)
            restart_music();
        queue(MUSIC_CHANNEL, &s_music.waves[i], &s_music.states[i], data, chunk.samples, chunk.history, false);
        s_music.started = true;
        if (wraps)
            add_one(&s_audio.loops);
        if (++s_music.count == MUSIC_BUFFERS)
            s_music.filled = true;
    }
}

static void run_music(void)
{
    if (!s_music.active) {
        atomic_store_explicit(&s_audio.queued, 0, memory_order_relaxed);
        return;
    }
    collect_played();
    if (s_music.filled && !s_music.ended) {
        const uint32_t count = (uint32_t)s_music.count;
        if (count < atomic_load_explicit(&s_audio.lowest, memory_order_relaxed))
            atomic_store_explicit(&s_audio.lowest, count, memory_order_relaxed);
    }
    if (!s_music.count && s_music.ended) {
        music_stop();
        return;
    }
    if (s_music.grace) {
        s_music.grace--;
    } else if (!s_audio.paused) {
        s_music.silent = !s_music.count || ndspChnIsPlaying(MUSIC_CHANNEL) ? 0 : s_music.silent + 1;
        if ((!s_music.count && s_music.started) || s_music.silent >= SILENT_TICKS)
            restart_music();
    }
    if (s_music.retry)
        s_music.retry--;
    else if (!s_music.ended && s_music.count < MUSIC_BUFFERS)
        refill_music();
    atomic_store_explicit(&s_audio.queued, (uint32_t)s_music.count, memory_order_relaxed);
}

/* ---- worker ---- */

static void hold(bool held)
{
    for (int i = 0; i <= MUSIC_CHANNEL; i++)
        ndspChnSetPaused(i, held);
}

static void set_paused(bool paused)
{
    s_audio.paused = paused;
    hold(paused);
}

static const au_backend k_backend = { voice_start, voice_set, voice_stop, voice_done,
                                      music_play, music_stop, music_volume, set_paused };

static void worker(void* unused)
{
    /* flush-to-zero and default NaN: slow paths in the VFP otherwise trap to the kernel */
    u32 fpscr;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr | 1u << 24 | 1u << 25));
    (void)unused;
    atomic_store(&s_audio.reported_core, (int)svcGetProcessorID());
    LightEvent_Signal(&s_audio.started);

    bool held = false;
    while (!atomic_load(&s_audio.quit)) {
        if (atomic_load(&s_audio.suspended)) {
            if (!held)
                hold(true);
            held = true;
            LightEvent_Signal(&s_audio.parked);
            LightEvent_WaitTimeout(&s_audio.wake, 100 * 1000 * 1000);
            continue;
        }
        if (held) {
            held = false;
            hold(s_audio.paused);
            s_music.silent = 0;
            s_music.grace = RESUME_TICKS;
        }
        const u64 from = svcGetSystemTick();
        au_engine_run();
        run_music();
        keep_highest(&s_audio.slowest_pass, microseconds(svcGetSystemTick() - from));
        atomic_store_explicit(&s_audio.dsp_dropped, ndspGetDroppedFrames(), memory_order_relaxed);
        LightEvent_WaitTimeout(&s_audio.wake, TICK_NS);
    }
    music_stop();
    for (int i = 0; i <= MUSIC_CHANNEL; i++)
        ndspChnWaveBufClear(i);
}

/* Runs on the game thread inside aptMainLoop. Newest hook first, so on the way out the channels
 * stop before ndsp saves them, and nothing is started or read until the system is back. */
static void on_apt(APT_HookType type, void* unused)
{
    (void)unused;
    if (type == APTHOOK_ONSUSPEND || type == APTHOOK_ONSLEEP) {
        LightEvent_Clear(&s_audio.parked);
        atomic_store(&s_audio.suspended, true);
        LightEvent_Signal(&s_audio.wake);
        LightEvent_WaitTimeout(&s_audio.parked, 50 * 1000 * 1000);
    } else if (type == APTHOOK_ONRESTORE || type == APTHOOK_ONWAKEUP) {
        atomic_store(&s_audio.suspended, false);
        LightEvent_Signal(&s_audio.wake);
    }
}

/* ---- game thread ---- */

/* Every effect in one block of linear memory, whole frames, for the DSP to read. */
static bool place_effects(void)
{
    uint32_t total = 0;
    for (int i = 0; i < AU_SOUNDS; i++)
        if (s_audio.sounds[i].data)
            total += (n2o_dsp_frames(s_audio.sounds[i].info.samples) * N2O_DSP_FRAME_BYTES + LINEAR_ALIGN - 1) & ~(LINEAR_ALIGN - 1u);
    if (!total)
        return true;
    uint8_t* at = s_audio.effects = linearAlloc(total);
    if (!at)
        return false;
    memset(at, 0, total);
    for (int i = 0; i < AU_SOUNDS; i++) {
        au_sound* sound = &s_audio.sounds[i];
        const uint32_t size = n2o_dsp_frames(sound->info.samples) * N2O_DSP_FRAME_BYTES;
        if (!sound->data)
            continue;
        memcpy(at, sound->data, size < sound->bytes ? size : sound->bytes);
        sound->data = at;
        at += (size + LINEAR_ALIGN - 1) & ~(LINEAR_ALIGN - 1u);
    }
    DSP_FlushDataCache(s_audio.effects, total);
    return true;
}

/* Returns the core the worker was given: 1, or whatever the default is. */
static int start_worker(void)
{
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    if (priority > 0x18)
        priority--;                     /* above the game: it does little and must not wait for a frame */
    const Result share = APT_SetAppCpuTimeLimit(CORE_SHARE);    /* core 1 refuses threads without it */
    s_audio.thread = R_SUCCEEDED(share) ? threadCreate(worker, NULL, STACK_BYTES, priority, 1, false) : NULL;
    if (s_audio.thread)
        return 1;
    plat_log("audio: *** WORKER IS NOT ON CORE 1 *** (time share %s, %08lx): it takes time from the game's core",
             R_SUCCEEDED(share) ? "granted" : "refused", (unsigned long)share);
    s_audio.thread = threadCreate(worker, NULL, STACK_BYTES, priority, -2, false);
    return 0;
}

static void release(void)
{
    ndspExit();                         /* the DSP has let go of the memory below */
    linearFree(s_audio.effects);
    linearFree(s_audio.music);
    s_audio.effects = s_audio.music = NULL;
}

bool au_init(const n2o_pack* pack)
{
    static bool at_exit;
    if (s_audio.thread)
        return true;
    const Result ndsp = ndspInit();
    if (R_FAILED(ndsp)) {
        plat_log("audio: SILENT, the DSP did not start (%08lx). Is sdmc:/3ds/dspfirm.cdc there?", (unsigned long)ndsp);
        return false;
    }
    memset(&s_audio, 0, sizeof s_audio);
    memset(&s_music, 0, sizeof s_music);
    s_music.volume = 1.0f;
    atomic_store(&s_audio.lowest, UINT32_MAX);
    atomic_store(&s_audio.reported_core, -1);
    LightEvent_Init(&s_audio.wake, RESET_ONESHOT);
    LightEvent_Init(&s_audio.started, RESET_ONESHOT);
    LightEvent_Init(&s_audio.parked, RESET_ONESHOT);

    const int playable = au_sounds_open(pack, s_audio.sounds);
    s_audio.music = linearAlloc(MUSIC_BUFFERS * MUSIC_BYTES);
    if (!s_audio.music || !place_effects()) {
        plat_log("audio: SILENT, no linear memory left");
        release();
        return false;
    }
    au_engine_open(&k_backend);
    s_audio.core = start_worker();
    if (!s_audio.thread) {
        plat_log("audio: SILENT, no worker thread");
        au_engine_close();
        release();
        return false;
    }
    LightEvent_WaitTimeout(&s_audio.started, 100 * 1000 * 1000);
    aptHook(&s_audio.apt, on_apt, NULL);
    if (!at_exit)
        at_exit = atexit(au_shutdown) == 0;     /* a live thread at process exit is a crash */

    /* The emulator calls every core 0; a console tells the truth. */
    plat_log("audio: worker on core %d (the system says %d), %d of %d effects", s_audio.core,
             atomic_load(&s_audio.reported_core), playable, AU_SOUNDS);
    return true;
}

void au_shutdown(void)
{
    if (!s_audio.thread)
        return;
    aptUnhook(&s_audio.apt);
    atomic_store(&s_audio.quit, true);
    LightEvent_Signal(&s_audio.wake);
    threadJoin(s_audio.thread, U64_MAX);
    threadFree(s_audio.thread);
    s_audio.thread = NULL;
    au_engine_close();
    release();
}

uint32_t au_music_bytes(int track)
{
    char path[48];
    struct stat st;
    music_path(path, sizeof path, track);
    return stat(path, &st) == 0 && st.st_size > 0 ? (uint32_t)st.st_size : 0;
}

void au_stats(n2o_audio_stats* out)
{
    const au_engine_counts n = au_engine_count();
    *out = (n2o_audio_stats){ atomic_load(&s_audio.underruns), n.dropped, n.active, s_audio.thread ? s_audio.core : -1 };
    const uint32_t failures = atomic_load(&s_audio.failures);
    if (failures != s_audio.failures_told)
        plat_log("audio: a music file could not be opened or read (%lu times)", (unsigned long)failures);
    s_audio.failures_told = failures;
}

void au_3ds_count(au_3ds_counters* out)
{
    const au_engine_counts n = au_engine_count();
    *out = (au_3ds_counters){
        .music_queued = atomic_load(&s_audio.queued), .music_buffers = MUSIC_BUFFERS,
        .music_lowest = atomic_load(&s_audio.lowest),
        .music_loops = atomic_load(&s_audio.loops), .read_failures = atomic_load(&s_audio.failures),
        .slowest_read_us = atomic_load(&s_audio.slowest_read), .slowest_pass_us = atomic_load(&s_audio.slowest_pass),
        .commands_peak = n.depth_peak, .commands_size = AU_RING_SIZE,
        .steals = n.steals, .dsp_dropped_frames = atomic_load(&s_audio.dsp_dropped),
    };
}
