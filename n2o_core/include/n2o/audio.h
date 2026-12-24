/* The audio seam. The game thread only posts commands; on the 3DS one worker on core 1 owns the
 * DSP, music streaming and every voice. Nothing here blocks. */
#ifndef N2O_AUDIO_H
#define N2O_AUDIO_H

#include "n2o/pack.h"

typedef uint32_t n2o_voice;     /* 0 = none; stale handles are ignored */

/* `pack` outlives audio. False means "run silent": every call stays safe. */
bool au_init(const n2o_pack* pack);
void au_shutdown(void);

/* volume 0..1, pan -1 left..1 right, pitch 1 = the sample's own rate. */
n2o_voice au_play(int sfx, float volume, float pan, float pitch);
void au_update(n2o_voice voice, float volume, float pan, float pitch);
void au_stop(n2o_voice voice);
void au_stop_all(void);

/* track 0-9 = CD tracks 2-11, streamed from music/trackNN.dsp (NN = 02-11), 32 kHz mono. */
void au_music_play(int track, bool loop);
uint32_t au_music_bytes(int track);     /* the size of its file where au_music_play looks for it; 0: there is none */
void au_music_stop(void);
void au_music_volume(float volume);
void au_pause(bool paused);     /* music and voices */

typedef struct { uint32_t underruns, dropped_commands, voices_active; int core; } n2o_audio_stats;
void au_stats(n2o_audio_stats* out);

#endif
