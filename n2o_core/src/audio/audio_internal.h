/* What the two audio backends share: commands, voices, handles, the pan law, the effect table,
 * the music file reader and (Linux and tests) the software mixer. Not for game code.
 *
 * Two threads. The GAME thread calls n2o/audio.h, which only writes to the ring. The AUDIO thread
 * (the core 1 worker, or SDL's callback) calls au_engine_run and owns everything behind it. */
#ifndef N2O_AUDIO_INTERNAL_H
#define N2O_AUDIO_INTERNAL_H

#include <stdatomic.h>
#include <stdio.h>

#include "n2o/audio.h"
#include "n2o/dsp_adpcm.h"

enum {
    AU_VOICES = 23,         /* the 3DS DSP has 24 channels; music keeps the last */
    AU_SOUNDS = 71,         /* sfx/00-70: 52 samples, then the game's reuses of them at other rates */
    AU_TRACKS = 10,
    AU_RING_SIZE = 256,     /* power of two */
    AU_RING_RESERVE = 32,   /* kept for stops, music and pause: a lost stop would hum forever */
};

typedef enum {
    AU_PLAY, AU_UPDATE, AU_STOP, AU_STOP_ALL, AU_MUSIC_PLAY, AU_MUSIC_STOP, AU_MUSIC_VOLUME, AU_PAUSE,
} au_command_type;

typedef struct {
    uint8_t type;
    bool flag;                  /* loop, or paused */
    int16_t index;              /* sfx, or track */
    n2o_voice voice;
    float volume, pan, pitch;
} au_command;

/* Lock-free, one producer and one consumer. */
typedef struct {
    au_command slot[AU_RING_SIZE];
    _Atomic uint32_t written, read;
} au_ring;

/* False when `reserve` or fewer slots are free. */
bool au_ring_push(au_ring* ring, const au_command* command, uint32_t reserve);
bool au_ring_pop(au_ring* ring, au_command* command);
uint32_t au_ring_depth(const au_ring* ring);

/* What a target does for a voice. Slots are 0..AU_VOICES-1; the engine decides which. */
typedef struct {
    bool (*voice_start)(int slot, int sfx, float left, float right, float pitch);
    void (*voice_set)(int slot, float left, float right, float pitch);
    void (*voice_stop)(int slot);
    bool (*voice_done)(int slot);           /* played out; never true for a loop */
    void (*music_play)(int track, bool loop);
    void (*music_stop)(void);
    void (*music_volume)(float volume);
    void (*pause)(bool paused);
} au_backend;

void au_engine_open(const au_backend* backend);     /* before the audio thread starts */
void au_engine_close(void);                         /* after it has ended */
void au_engine_run(void);                           /* audio thread: finished voices, then commands */

typedef struct { uint32_t dropped, active, steals, depth_peak; } au_engine_counts;
au_engine_counts au_engine_count(void);

/* The original's law (0x8004DB58): the near side keeps the full volume, the far side falls in
 * proportion. The game itself never went past |pan| = 0.75. */
void au_gains(float volume, float pan, float* left, float* right);
/* Playback rate in Hz, limited to the PS1 SPU's range. */
float au_playback_rate(uint32_t rate, float pitch);

typedef struct {
    n2o_dsp_info info;
    const uint8_t* data;        /* frames; NULL = no such sound */
    uint32_t bytes;             /* held at `data`; the last frame may be cut short */
} au_sound;

/* One whole .dsp file in memory. */
bool au_sound_open(au_sound* sound, const void* file, size_t size);
/* sfx/NN from the pack. Returns how many are playable, for the caller to log. */
int au_sounds_open(const n2o_pack* pack, au_sound sounds[AU_SOUNDS]);

/* A .dsp file read a buffer at a time, each with the state the decoder must start it from. */
typedef struct {
    FILE* file;
    char path[64];
    n2o_dsp_info info;
    n2o_dsp_history history;    /* at `next` */
    uint32_t next;              /* the next sample */
    uint32_t bytes;             /* after the header */
} au_stream;

typedef struct { uint32_t samples; uint16_t predictor_scale; n2o_dsp_history history; } au_chunk;
typedef enum { AU_STREAM_OK, AU_STREAM_END, AU_STREAM_FAILED } au_stream_result;

bool au_stream_open(au_stream* stream, const char* path);
void au_stream_close(au_stream* stream);
/* Fills `frames` whole frames at `dst`, or up to the track's end, zero-padding a short last frame.
 * With `loop` the read after the end starts over. After FAILED the position is unchanged. */
au_stream_result au_stream_read(au_stream* stream, uint8_t* dst, uint32_t frames, bool loop, au_chunk* chunk);

/* The software mixer: the same voices as the DSP, rendered to 48 kHz stereo float. */
enum { AU_MIX_RATE = 48000, AU_MIX_BLOCK = 256 };
extern const au_backend au_mixer_backend;
/* `want_track` is called on the audio thread when a track is needed that is not there yet. */
void au_mixer_open(const au_sound sounds[AU_SOUNDS], void (*want_track)(int track));
void au_mixer_give_track(int track, const au_sound* sound);     /* any thread; must stay valid */
void au_mixer_render(float* stereo, int frames);                /* overwrites; clamped to -1..1 */

#endif
