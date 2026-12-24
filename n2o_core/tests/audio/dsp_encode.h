/* A small DSP-ADPCM encoder for tests and the 3DS probe: fixed predictors, exhaustive search.
 * Shipped assets are not made with it. */
#ifndef DSP_ENCODE_H
#define DSP_ENCODE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "n2o/dsp_adpcm.h"

static const int16_t k_enc_coefs[16] = { 0, 0, 2048, 0, 4096, -2048, 3584, -1664, 3072, -1024, 1024, 0, 3968, -1984, -1024, 0 };

static inline void enc_frame(const int16_t* pcm, uint32_t count, n2o_dsp_history* h, uint8_t out[8])
{
    int64_t best = INT64_MAX;
    n2o_dsp_history best_history = *h;
    for (int p = 0; p < 8; p++) {
        for (int shift = 0; shift <= 12; shift++) {
            uint8_t frame[8] = { (uint8_t)(p << 4 | shift) };
            n2o_dsp_history now = *h;
            int64_t error = 0;
            for (uint32_t n = 0; n < 14 && error < best; n++) {
                const int32_t want = n < count ? pcm[n] : 0;
                const int32_t guess = (k_enc_coefs[p * 2] * now.last + k_enc_coefs[p * 2 + 1] * now.before) / 2048;
                const int32_t d = want - guess, unit = 1 << shift;
                int32_t q = (d + (d >= 0 ? unit / 2 : -unit / 2)) / unit;
                q = q > 7 ? 7 : q < -8 ? -8 : q;
                frame[1 + n / 2] |= (uint8_t)((q & 15) << (n & 1 ? 0 : 4));
                int16_t got;
                n2o_dsp_decode(k_enc_coefs, frame, n, 1, &now, &got);
                error += (int64_t)(want - got) * (want - got);
            }
            if (error < best) {
                best = error;
                best_history = now;
                memcpy(out, frame, 8);
            }
        }
    }
    *h = best_history;
}

static inline void enc_put(uint8_t* p, uint32_t v, int bytes)
{
    while (bytes--) {
        p[bytes] = (uint8_t)v;
        v >>= 8;
    }
}

/* A whole .dsp file, malloc'd. loop_end 0 = no loop; loop_start must be a multiple of 14. The loop
 * is encoded from the history it wraps to, so it decodes alike whether a decoder restores the
 * stored loop state or keeps its own. */
static inline uint8_t* enc_file(const int16_t* pcm, uint32_t samples, uint32_t rate, uint32_t loop_start,
                                uint32_t loop_end, size_t* size)
{
    const uint32_t frames = n2o_dsp_frames(samples);
    uint8_t* file = calloc(1, N2O_DSP_HEADER_BYTES + (size_t)frames * 8);
    uint8_t* data = file + N2O_DSP_HEADER_BYTES;
    n2o_dsp_history h = { 0, 0 }, wrap = { 0, 0 };
    const uint32_t intro = loop_end ? loop_start / 14 : frames;
    for (uint32_t f = 0; f < intro; f++)
        enc_frame(pcm + f * 14, samples - f * 14, &h, data + f * 8);
    if (loop_end) {
        wrap = h;
        for (int pass = 0; pass < 32; pass++) {
            const n2o_dsp_history from = wrap;
            h = from;
            for (uint32_t f = intro; f < frames; f++)
                enc_frame(pcm + f * 14, samples - f * 14, &h, data + f * 8);
            wrap = from;
            n2o_dsp_decode(k_enc_coefs, data, loop_start, loop_end - loop_start, &wrap, NULL);
            if (wrap.last == from.last && wrap.before == from.before)
                break;
            if (pass == 31)
                wrap = from;
        }
    }
    enc_put(file, samples, 4);
    enc_put(file + 4, frames * 16, 4);
    enc_put(file + 8, rate, 4);
    enc_put(file + 0x0C, loop_end != 0, 2);
    enc_put(file + 0x10, loop_start / 14 * 16 + loop_start % 14 + 2, 4);
    if (loop_end)
        enc_put(file + 0x14, (loop_end - 1) / 14 * 16 + (loop_end - 1) % 14 + 2, 4);
    for (int i = 0; i < 16; i++)
        enc_put(file + 0x1C + i * 2, (uint16_t)k_enc_coefs[i], 2);
    enc_put(file + 0x3E, data[0], 2);
    if (loop_end) {
        enc_put(file + 0x44, data[loop_start / 14 * 8], 2);
        enc_put(file + 0x46, (uint16_t)wrap.last, 2);
        enc_put(file + 0x48, (uint16_t)wrap.before, 2);
        if (loop_start == 0) {
            enc_put(file + 0x40, (uint16_t)wrap.last, 2);
            enc_put(file + 0x42, (uint16_t)wrap.before, 2);
        }
    }
    *size = N2O_DSP_HEADER_BYTES + (size_t)frames * 8;
    return file;
}

#endif
