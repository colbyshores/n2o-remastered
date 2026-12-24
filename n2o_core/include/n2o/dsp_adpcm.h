/* Nintendo DSP-ADPCM: a standard 96-byte big-endian .dsp header, then frames of 8 bytes
 * (predictor and scale, then 14 four-bit samples). The 3DS DSP decodes it in hardware; Linux
 * and the tests use this decoder, and the 3DS uses it to carry the history between buffers.
 *
 * The DSP also plays the history it is given: its firmware puts those two samples in the place of
 * the last two it decoded. So a loop must be encoded from the history it wraps to, or start and
 * end in silence; otherwise the seam ticks. */
#ifndef N2O_DSP_ADPCM_H
#define N2O_DSP_ADPCM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { N2O_DSP_HEADER_BYTES = 96, N2O_DSP_FRAME_BYTES = 8, N2O_DSP_FRAME_SAMPLES = 14 };

typedef struct { int16_t last, before; } n2o_dsp_history;   /* the two samples decoded last */

typedef struct {
    uint32_t samples, rate;
    uint32_t loop_start, loop_end;          /* samples, end exclusive; loop_end 0 = no loop */
    n2o_dsp_history start, loop;            /* history at sample 0, and at loop_start */
    int16_t coefs[16];
} n2o_dsp_info;

/* `data_size` is the number of bytes after the header. The header's own length is not trusted:
 * samples and loop are cut to what the data holds. False if nothing playable is left. */
bool n2o_dsp_parse(n2o_dsp_info* info, const uint8_t header[N2O_DSP_HEADER_BYTES], size_t data_size);

/* Decode samples [first, first + count) of the frames at `data`; `history` is the state at
 * `first` and is moved to the end. `out` may be NULL to advance the history only. Reads no byte
 * past the one holding the last sample. */
void n2o_dsp_decode(const int16_t coefs[16], const uint8_t* data, uint32_t first, uint32_t count,
                    n2o_dsp_history* history, int16_t* out);

static inline uint32_t n2o_dsp_frames(uint32_t samples)
{
    return samples / N2O_DSP_FRAME_SAMPLES + (samples % N2O_DSP_FRAME_SAMPLES != 0);
}

#endif
