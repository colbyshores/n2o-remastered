/* Counters behind n2o/audio.h, for the console probe and profiling. */
#ifndef N2O_AUDIO_3DS_H
#define N2O_AUDIO_3DS_H

#include <stdint.h>

typedef struct {
    uint32_t music_queued, music_buffers;   /* wave buffers waiting in the DSP, and how many there are */
    uint32_t music_lowest;                  /* fewest since the queue was first full; ~0 = never full */
    uint32_t music_loops, read_failures;
    uint32_t slowest_read_us, slowest_pass_us;      /* one buffer read; one whole worker pass */
    uint32_t commands_peak, commands_size;  /* deepest the command ring was found */
    uint32_t steals, dsp_dropped_frames;
} au_3ds_counters;

void au_3ds_count(au_3ds_counters* out);

#endif
