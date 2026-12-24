/* A pack holding only synthetic effects, for the SDL test and the 3DS probe.
 *   0 a short 440 Hz blip   1 a looping hum with an intro   2 noise */
#ifndef TEST_PACK_H
#define TEST_PACK_H

#include <math.h>
#include <stdio.h>

#include "dsp_encode.h"
#include "n2o/pack.h"

static inline int16_t* test_tone(uint32_t samples, float period, float level, float decay)
{
    int16_t* pcm = malloc(samples * sizeof *pcm);
    for (uint32_t i = 0; i < samples; i++)
        pcm[i] = (int16_t)(level * sinf(6.2831853f * (float)i / period) * expf(-decay * (float)i / (float)samples));
    return pcm;
}

static inline uint8_t* test_pack_make(size_t* size)
{
    enum { COUNT = 3 };
    int16_t* pcm[COUNT] = { test_tone(4410, 50.0f, 20000.0f, 4.0f), test_tone(4200, 70.0f, 12000.0f, 0.0f), malloc(5600 * 2) };
    const uint32_t samples[COUNT] = { 4410, 4200, 5600 }, rate[COUNT] = { 22050, 11025, 16000 };
    uint32_t noise = 7;
    for (int i = 0; i < 5600; i++) {
        noise = noise * 1664525u + 1013904223u;
        pcm[2][i] = (int16_t)(((int32_t)(noise >> 16) - 32768) / 3);
    }
    uint8_t* files[COUNT];
    size_t sizes[COUNT], at = 128;
    for (int i = 0; i < COUNT; i++) {
        files[i] = enc_file(pcm[i], samples[i], rate[i], i == 1 ? 1400 : 0, i == 1 ? 4200 : 0, &sizes[i]);
        at += (sizes[i] + 127) & ~(size_t)127;
        free(pcm[i]);
    }
    uint8_t* pack = calloc(1, at);
    n2o_pack_entry* entries = (n2o_pack_entry*)(pack + sizeof(n2o_pack_header));
    *(n2o_pack_header*)pack = (n2o_pack_header){ N2O_PACK_MAGIC, N2O_PACK_VERSION, COUNT, (uint32_t)at };
    *size = at;
    at = 128;
    for (int i = 0; i < COUNT; i++) {
        snprintf(entries[i].name, sizeof entries[i].name, "sfx/%02d", i);
        entries[i].offset = (uint32_t)at;
        entries[i].size = (uint32_t)sizes[i];
        memcpy(pack + at, files[i], sizes[i]);
        at += (sizes[i] + 127) & ~(size_t)127;
        free(files[i]);
    }
    return pack;
}

/* A steady tone. With whole periods and whole frames it loops without a seam. */
static inline uint8_t* test_track_make(uint32_t samples, float period, size_t* size)
{
    int16_t* pcm = test_tone(samples, period, 14000.0f, 0.0f);
    uint8_t* file = enc_file(pcm, samples, 32000, 0, samples % 14 ? 0 : samples, size);
    free(pcm);
    return file;
}

#endif
