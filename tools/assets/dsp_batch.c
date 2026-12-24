/* Whole-buffer DSP-ADPCM encode and decode for n2o_sound.py, around the vendored frame encoder. */
#include <stdint.h>
#include <string.h>

void DSPEncodeFrame(short pcm_in_out[16], int samples, unsigned char out[8], const short coefs[8][2]);

/* history[0] is the sample before the first one, history[1] the one before that; both are updated. */
void dsp_encode(const int16_t* pcm, int samples, const short coefs[8][2], int16_t history[2], uint8_t* out)
{
    short work[16] = { history[1], history[0] };
    for (int at = 0; at < samples; at += 14, out += 8) {
        const int n = samples - at < 14 ? samples - at : 14;
        memset(work + 2, 0, 14 * sizeof *work);
        memcpy(work + 2, pcm + at, (size_t)n * sizeof *work);
        DSPEncodeFrame(work, 14, out, coefs);
        history[0] = work[n + 1];
        history[1] = work[n];
        work[0] = work[14];
        work[1] = work[15];
    }
}

/* Written from the format, not from the encoder, so it can check the encoder. */
void dsp_decode(const uint8_t* in, int samples, const short coefs[8][2], int16_t history[2], int16_t* pcm)
{
    int h1 = history[0], h2 = history[1];
    for (int i = 0; i < samples; i++) {
        const uint8_t* frame = in + i / 14 * 8;
        const int nibble = frame[1 + i % 14 / 2] >> (i % 2 ? 0 : 4) & 15;
        const short* c = coefs[frame[0] >> 4 & 7];
        const int delta = (nibble < 8 ? nibble : nibble - 16) * (1 << (frame[0] & 15));
        int v = (delta * 2048 + 1024 + c[0] * h1 + c[1] * h2) >> 11;
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        h2 = h1;
        h1 = v;
        pcm[i] = (int16_t)v;
    }
    history[0] = (int16_t)h1;
    history[1] = (int16_t)h2;
}
