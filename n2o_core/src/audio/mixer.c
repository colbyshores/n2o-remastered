/* The DSP's job in software, for Linux and the tests: decode, resample, pan, sum. */
#include <string.h>

#include "audio_internal.h"

enum { BLOCK_SAMPLES = 8 * N2O_DSP_FRAME_SAMPLES, MUSIC = AU_VOICES };

typedef struct {
    const au_sound* sound;              /* NULL = idle */
    uint32_t loop_start, loop_end;      /* loop_end 0 = play once */
    n2o_dsp_history loop_history, history;
    uint32_t next;                      /* next sample to decode */
    int16_t block[BLOCK_SAMPLES];
    uint32_t have, at;
    float tap[4];                       /* the output lies between tap[1] and tap[2] */
    int silence;                        /* samples fed after the end */
    uint32_t fraction;                  /* position between them, 0.32 */
    uint64_t step;                      /* 32.32 */
    float left, right, to_left, to_right;
} channel;

static struct {
    const au_sound* sounds;
    void (*want_track)(int track);
    channel channels[AU_VOICES + 1];
    _Atomic(const au_sound*) tracks[AU_TRACKS];
    int pending;                        /* track to start once it is loaded, -1 = none */
    bool pending_loop, paused;
    float music_volume;
} s_mixer;

static float next_sample(channel* c)
{
    if (c->at == c->have) {
        const uint32_t end = c->loop_end ? c->loop_end : c->sound->info.samples;
        if (c->next >= end) {
            if (!c->loop_end) {
                c->silence++;
                return 0.0f;
            }
            c->next = c->loop_start;
        }
        if (c->loop_end && c->next == c->loop_start)
            c->history = c->loop_history;   /* on every pass, as the DSP's loop buffer does */
        uint32_t stop = c->next < c->loop_start ? c->loop_start : end;
        if (stop - c->next > BLOCK_SAMPLES)
            stop = c->next + BLOCK_SAMPLES;
        c->have = stop - c->next;
        c->at = 0;
        n2o_dsp_decode(c->sound->info.coefs, c->sound->data, c->next, c->have, &c->history, c->block);
        c->next = stop;
    }
    return (float)c->block[c->at++] * (1.0f / 32768.0f);
}

static void set_rate(channel* c, float rate) { c->step = (uint64_t)(rate * (4294967296.0f / AU_MIX_RATE)); }

typedef enum { LOOP_NONE, LOOP_OWN, LOOP_WHOLE } loop_mode;

static void start(channel* c, const au_sound* sound, loop_mode loop, float left, float right, float rate)
{
    const n2o_dsp_info* info = &sound->info;
    memset(c, 0, sizeof *c);
    c->sound = sound;
    c->history = c->loop_history = info->start;
    if (loop == LOOP_WHOLE)
        c->loop_end = info->samples;
    if (loop == LOOP_OWN && info->loop_end) {
        c->loop_start = info->loop_start;
        c->loop_end = info->loop_end;
        c->loop_history = info->loop;
    }
    c->left = c->to_left = left;
    c->right = c->to_right = right;
    set_rate(c, rate);
    for (int i = 1; i < 4; i++)
        c->tap[i] = next_sample(c);
}

/* Cubic through four samples, standing in for the DSP's four-tap filter. */
static float between(const float p[4], float t)
{
    const float a = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
    const float b = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3];
    return ((a * t + b) * t + 0.5f * (p[2] - p[0])) * t + p[1];
}

static void render(channel* c, float* stereo, int frames)
{
    const float slope_left = (c->to_left - c->left) / (float)frames;    /* no step in the level */
    const float slope_right = (c->to_right - c->right) / (float)frames;
    for (int i = 0; i < frames && c->silence < 3; i++) {
        const float v = between(c->tap, (float)c->fraction * (1.0f / 4294967296.0f));
        stereo[i * 2] += v * c->left;
        stereo[i * 2 + 1] += v * c->right;
        c->left += slope_left;
        c->right += slope_right;
        const uint64_t position = c->fraction + c->step;
        c->fraction = (uint32_t)position;
        for (uint32_t n = (uint32_t)(position >> 32); n && c->silence < 3; n--) {
            memmove(c->tap, c->tap + 1, 3 * sizeof c->tap[0]);
            c->tap[3] = next_sample(c);
        }
    }
    c->left = c->to_left;
    c->right = c->to_right;
    if (c->silence >= 3)
        c->sound = NULL;
}

/* ---- backend ---- */

static bool voice_start(int slot, int sfx, float left, float right, float pitch)
{
    const au_sound* sound = &s_mixer.sounds[sfx];
    if (!sound->data)
        return false;
    start(&s_mixer.channels[slot], sound, LOOP_OWN, left, right, au_playback_rate(sound->info.rate, pitch));
    return true;
}

static void voice_set(int slot, float left, float right, float pitch)
{
    channel* c = &s_mixer.channels[slot];
    if (!c->sound)
        return;
    c->to_left = left;
    c->to_right = right;
    set_rate(c, au_playback_rate(c->sound->info.rate, pitch));
}

static void voice_stop(int slot) { s_mixer.channels[slot].sound = NULL; }
static bool voice_done(int slot) { return !s_mixer.channels[slot].sound; }

static void music_stop(void)
{
    s_mixer.pending = -1;
    s_mixer.channels[MUSIC].sound = NULL;
}

static void music_play(int track, bool loop)
{
    music_stop();
    s_mixer.pending = track;
    s_mixer.pending_loop = loop;
    if (!atomic_load(&s_mixer.tracks[track]) && s_mixer.want_track)
        s_mixer.want_track(track);
}

static void music_volume(float volume)
{
    s_mixer.music_volume = volume;
    s_mixer.channels[MUSIC].to_left = s_mixer.channels[MUSIC].to_right = volume;
}

static void set_paused(bool paused) { s_mixer.paused = paused; }

const au_backend au_mixer_backend = { voice_start, voice_set, voice_stop, voice_done,
                                      music_play, music_stop, music_volume, set_paused };

void au_mixer_open(const au_sound sounds[AU_SOUNDS], void (*want_track)(int track))
{
    memset(&s_mixer, 0, sizeof s_mixer);
    s_mixer.sounds = sounds;
    s_mixer.want_track = want_track;
    s_mixer.pending = -1;
    s_mixer.music_volume = 1.0f;
}

void au_mixer_give_track(int track, const au_sound* sound) { atomic_store(&s_mixer.tracks[track], sound); }

void au_mixer_render(float* stereo, int frames)
{
    memset(stereo, 0, (size_t)frames * 2 * sizeof *stereo);
    if (s_mixer.paused || frames <= 0)
        return;
    if (s_mixer.pending >= 0) {
        const au_sound* track = atomic_load(&s_mixer.tracks[s_mixer.pending]);
        if (track) {
            const float v = s_mixer.music_volume;
            start(&s_mixer.channels[MUSIC], track, s_mixer.pending_loop ? LOOP_WHOLE : LOOP_NONE, v, v,
                  (float)track->info.rate);
            s_mixer.pending = -1;
        }
    }
    for (int i = 0; i <= AU_VOICES; i++)
        if (s_mixer.channels[i].sound)
            render(&s_mixer.channels[i], stereo, frames);
    for (int i = 0; i < frames * 2; i++)
        stereo[i] = stereo[i] > 1.0f ? 1.0f : stereo[i] < -1.0f ? -1.0f : stereo[i];
}
