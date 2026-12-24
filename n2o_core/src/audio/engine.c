/* The game side of n2o/audio.h, and the one place where voices and handles are decided.
 *
 * A handle is a serial number the game thread takes for itself, so au_play answers at once. The
 * audio thread keeps the table of which serial sits in which slot. A finished, stopped or stolen
 * voice is simply no longer in the table, which is all it takes to ignore a stale handle. */
#include <string.h>

#include "audio_internal.h"
#include "n2o/platform.h"

typedef struct { n2o_voice voice; float volume; } voice_slot;

static struct {
    au_ring ring;
    /* game thread */
    bool open;
    n2o_voice serial;
    uint32_t dropped;
    /* audio thread */
    const au_backend* backend;
    voice_slot slots[AU_VOICES];
    /* written by the audio thread, read by the game */
    _Atomic uint32_t active, steals, depth_peak;
} s_engine;

/* ---- ring ---- */

bool au_ring_push(au_ring* ring, const au_command* command, uint32_t reserve)
{
    const uint32_t at = atomic_load_explicit(&ring->written, memory_order_relaxed);
    const uint32_t used = at - atomic_load_explicit(&ring->read, memory_order_acquire);
    if (used + reserve >= AU_RING_SIZE)
        return false;
    ring->slot[at % AU_RING_SIZE] = *command;
    atomic_store_explicit(&ring->written, at + 1, memory_order_release);
    return true;
}

bool au_ring_pop(au_ring* ring, au_command* command)
{
    const uint32_t at = atomic_load_explicit(&ring->read, memory_order_relaxed);
    if (at == atomic_load_explicit(&ring->written, memory_order_acquire))
        return false;
    *command = ring->slot[at % AU_RING_SIZE];
    atomic_store_explicit(&ring->read, at + 1, memory_order_release);
    return true;
}

uint32_t au_ring_depth(const au_ring* ring)
{
    const uint32_t read = atomic_load_explicit(&ring->read, memory_order_acquire);
    return atomic_load_explicit(&ring->written, memory_order_acquire) - read;
}

/* ---- shared laws ---- */

/* Also turns a NaN into `low`. */
static float limit(float v, float low, float high) { return v > low ? (v < high ? v : high) : low; }

void au_gains(float volume, float pan, float* left, float* right)
{
    volume = limit(volume, 0.0f, 1.0f);
    pan = pan == pan ? limit(pan, -1.0f, 1.0f) : 0.0f;
    *left = pan > 0.0f ? volume * (1.0f - pan) : volume;
    *right = pan < 0.0f ? volume * (1.0f + pan) : volume;
}

float au_playback_rate(uint32_t rate, float pitch) { return limit((float)rate * pitch, 50.0f, 176400.0f); }

/* ---- sounds ---- */

bool au_sound_open(au_sound* sound, const void* file, size_t size)
{
    const uint8_t* bytes = file;
    *sound = (au_sound){ 0 };
    if (!file || size <= N2O_DSP_HEADER_BYTES || size > UINT32_MAX ||
        !n2o_dsp_parse(&sound->info, bytes, size - N2O_DSP_HEADER_BYTES))
        return false;
    sound->data = bytes + N2O_DSP_HEADER_BYTES;
    sound->bytes = (uint32_t)(size - N2O_DSP_HEADER_BYTES);
    return true;
}

int au_sounds_open(const n2o_pack* pack, au_sound sounds[AU_SOUNDS])
{
    int playable = 0;
    for (int i = 0; i < AU_SOUNDS; i++) {
        char name[24];
        uint32_t size = 0;
        snprintf(name, sizeof name, "sfx/%02d", i);
        const void* file = n2o_pack_find(pack, name, &size);
        if (!au_sound_open(&sounds[i], file, size)) {
            if (file)
                plat_log("audio: %s is not a usable .dsp file", name);
            continue;
        }
        n2o_dsp_info* info = &sounds[i].info;
        /* The DSP can only start a buffer on a frame. PS1 loops start on 28-sample blocks. */
        if (info->loop_start % N2O_DSP_FRAME_SAMPLES) {
            plat_log("audio: %s loops from sample %u, not a multiple of 14: PLAYED WITHOUT ITS LOOP",
                     name, (unsigned)info->loop_start);
            info->loop_start = info->loop_end = 0;
        }
        playable++;
    }
    return playable;
}

/* ---- audio thread ---- */

static int find(n2o_voice voice)
{
    for (int i = 0; i < AU_VOICES; i++)
        if (s_engine.slots[i].voice == voice)
            return i;
    return -1;
}

static void stop(int slot)
{
    if (s_engine.slots[slot].voice) {
        s_engine.backend->voice_stop(slot);
        s_engine.slots[slot].voice = 0;
    }
}

/* A free slot, else the quietest voice's, the oldest among equals. */
static int take_slot(void)
{
    int best = find(0);
    if (best >= 0)
        return best;
    best = 0;
    for (int i = 1; i < AU_VOICES; i++) {
        const voice_slot *a = &s_engine.slots[i], *b = &s_engine.slots[best];
        if (a->volume < b->volume || (a->volume == b->volume && (int32_t)(a->voice - b->voice) < 0))
            best = i;
    }
    stop(best);
    atomic_fetch_add_explicit(&s_engine.steals, 1, memory_order_relaxed);
    return best;
}

static void play(const au_command* c)
{
    float left, right;
    const int slot = take_slot();
    au_gains(c->volume, c->pan, &left, &right);
    if (s_engine.backend->voice_start(slot, c->index, left, right, c->pitch))
        s_engine.slots[slot] = (voice_slot){ c->voice, left > right ? left : right };
}

static void update(const au_command* c)
{
    float left, right;
    const int slot = find(c->voice);
    if (slot < 0)
        return;
    au_gains(c->volume, c->pan, &left, &right);
    s_engine.slots[slot].volume = left > right ? left : right;
    s_engine.backend->voice_set(slot, left, right, c->pitch);
}

static void execute(const au_command* c)
{
    const au_backend* b = s_engine.backend;
    int slot;
    switch ((au_command_type)c->type) {
    case AU_PLAY: play(c); break;
    case AU_UPDATE: update(c); break;
    case AU_STOP:
        slot = find(c->voice);
        if (slot >= 0)
            stop(slot);
        break;
    case AU_STOP_ALL:
        for (slot = 0; slot < AU_VOICES; slot++)
            stop(slot);
        break;
    case AU_MUSIC_PLAY: b->music_play(c->index, c->flag); break;
    case AU_MUSIC_STOP: b->music_stop(); break;
    case AU_MUSIC_VOLUME: b->music_volume(limit(c->volume, 0.0f, 1.0f)); break;
    case AU_PAUSE: b->pause(c->flag); break;
    }
}

void au_engine_run(void)
{
    for (int i = 0; i < AU_VOICES; i++)
        if (s_engine.slots[i].voice && s_engine.backend->voice_done(i))
            s_engine.slots[i].voice = 0;

    /* only what was there on entry: a busy game thread cannot hold this loop */
    const uint32_t depth = au_ring_depth(&s_engine.ring);
    if (depth > atomic_load_explicit(&s_engine.depth_peak, memory_order_relaxed))
        atomic_store_explicit(&s_engine.depth_peak, depth, memory_order_relaxed);
    au_command command;
    for (uint32_t i = 0; i < depth && au_ring_pop(&s_engine.ring, &command); i++)
        execute(&command);

    uint32_t active = 0;
    for (int i = 0; i < AU_VOICES; i++)
        active += s_engine.slots[i].voice != 0;
    atomic_store_explicit(&s_engine.active, active, memory_order_relaxed);
}

/* ---- game thread ---- */

void au_engine_open(const au_backend* backend)
{
    const n2o_voice serial = s_engine.serial;       /* handles of an earlier session stay stale */
    memset(&s_engine, 0, sizeof s_engine);
    s_engine.serial = serial;
    s_engine.backend = backend;
    s_engine.open = true;
}

void au_engine_close(void)
{
    s_engine.open = false;
    atomic_store(&s_engine.active, 0);
}

au_engine_counts au_engine_count(void)
{
    return (au_engine_counts){ s_engine.dropped, atomic_load(&s_engine.active), atomic_load(&s_engine.steals),
                               atomic_load(&s_engine.depth_peak) };
}

static bool post(au_command command)
{
    if (!s_engine.open)
        return false;
    const bool can_wait = command.type == AU_PLAY || command.type == AU_UPDATE;
    if (au_ring_push(&s_engine.ring, &command, can_wait ? AU_RING_RESERVE : 0))
        return true;
    s_engine.dropped++;
    return false;
}

n2o_voice au_play(int sfx, float volume, float pan, float pitch)
{
    if (sfx < 0 || sfx >= AU_SOUNDS)
        return 0;
    if (++s_engine.serial == 0)
        s_engine.serial = 1;
    const au_command c = { .type = AU_PLAY, .index = (int16_t)sfx, .voice = s_engine.serial,
                           .volume = volume, .pan = pan, .pitch = pitch };
    return post(c) ? c.voice : 0;
}

void au_update(n2o_voice voice, float volume, float pan, float pitch)
{
    if (voice)
        post((au_command){ .type = AU_UPDATE, .voice = voice, .volume = volume, .pan = pan, .pitch = pitch });
}

void au_stop(n2o_voice voice)
{
    if (voice)
        post((au_command){ .type = AU_STOP, .voice = voice });
}

void au_stop_all(void) { post((au_command){ .type = AU_STOP_ALL }); }

void au_music_play(int track, bool loop)
{
    if (track >= 0 && track < AU_TRACKS)
        post((au_command){ .type = AU_MUSIC_PLAY, .index = (int16_t)track, .flag = loop });
}

void au_music_stop(void) { post((au_command){ .type = AU_MUSIC_STOP }); }
void au_music_volume(float volume) { post((au_command){ .type = AU_MUSIC_VOLUME, .volume = volume }); }
void au_pause(bool paused) { post((au_command){ .type = AU_PAUSE, .flag = paused }); }
