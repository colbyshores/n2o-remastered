/* make_wav SAMPLES RATE OUT.wav -- a chirp with noise and a loud burst, PCM16 mono. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv)
{
    if (argc != 4)
        return 2;
    const uint32_t n = (uint32_t)atoi(argv[1]), rate = (uint32_t)atoi(argv[2]);
    const uint32_t header[11] = { 0x46464952, 36 + n * 2, 0x45564157, 0x20746D66, 16, 0x00010001, rate, rate * 2, 0x00100002, 0x61746164, n * 2 };
    FILE* f = fopen(argv[3], "wb");
    if (!f || fwrite(header, sizeof header, 1, f) != 1)
        return 1;
    uint32_t noise = 1;
    float phase = 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        phase += 0.01f + 2.0f * (float)i / (float)n;
        noise = noise * 1664525u + 1013904223u;
        float v = 0.5f * sinf(phase) + 0.1f * ((float)(noise >> 16) / 32768.0f - 1.0f);
        if (i / 500 % 7 == 3)
            v *= 3.0f;
        v = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
        const int16_t s = (int16_t)(v * 32767.0f);
        fwrite(&s, 2, 1, f);
    }
    return fclose(f) != 0;
}
