#include "n2o/dsp_adpcm.h"

static uint32_t be32(const uint8_t* p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int16_t be16(const uint8_t* p) { return (int16_t)(uint16_t)(p[0] << 8 | p[1]); }

/* Header positions count nibbles, two of them per frame being the frame's own header. */
static uint32_t sample_at(uint32_t nibble)
{
    const uint32_t in_frame = nibble % 16;
    return nibble / 16 * N2O_DSP_FRAME_SAMPLES + (in_frame > 2 ? in_frame - 2 : 0);
}

static uint32_t samples_held(size_t bytes)
{
    const size_t tail = bytes % N2O_DSP_FRAME_BYTES;
    const size_t held = bytes / N2O_DSP_FRAME_BYTES * N2O_DSP_FRAME_SAMPLES + (tail > 1 ? (tail - 1) * 2 : 0);
    return held < UINT32_MAX ? (uint32_t)held : UINT32_MAX;
}

bool n2o_dsp_parse(n2o_dsp_info* info, const uint8_t header[N2O_DSP_HEADER_BYTES], size_t data_size)
{
    const uint32_t held = samples_held(data_size);
    *info = (n2o_dsp_info){
        .samples = be32(header),
        .rate = be32(header + 0x08),
        .start = { be16(header + 0x40), be16(header + 0x42) },
        .loop = { be16(header + 0x46), be16(header + 0x48) },
    };
    if (info->samples > held)
        info->samples = held;
    if (be16(header + 0x0E) != 0 || info->samples == 0 || info->rate < 1000 || info->rate > 192000)
        return false;
    for (int i = 0; i < 16; i++)
        info->coefs[i] = be16(header + 0x1C + i * 2);
    if (be16(header + 0x0C)) {
        info->loop_start = sample_at(be32(header + 0x10));
        info->loop_end = sample_at(be32(header + 0x14)) + 1;    /* the header names the last sample */
        if (info->loop_end > info->samples)
            info->loop_end = info->samples;
        if (info->loop_start >= info->loop_end)
            info->loop_start = info->loop_end = 0;
    }
    return true;
}

void n2o_dsp_decode(const int16_t coefs[16], const uint8_t* data, uint32_t first, uint32_t count,
                    n2o_dsp_history* history, int16_t* out)
{
    int32_t last = history->last, before = history->before;
    const uint8_t* frame = data + (size_t)(first / N2O_DSP_FRAME_SAMPLES) * N2O_DSP_FRAME_BYTES;
    uint32_t n = first % N2O_DSP_FRAME_SAMPLES;

    for (; count; frame += N2O_DSP_FRAME_BYTES, n = 0) {
        const int32_t scale = 1 << (frame[0] & 15);
        const int32_t a = coefs[(frame[0] >> 4 & 7) * 2], b = coefs[(frame[0] >> 4 & 7) * 2 + 1];
        for (; n < N2O_DSP_FRAME_SAMPLES && count; n++, count--) {
            const int32_t byte = frame[1 + n / 2];
            const int32_t nibble = (((n & 1 ? byte : byte >> 4) & 15) ^ 8) - 8;
            /* 64 bits: two extreme coefficients and samples reach 2^31 */
            const int64_t sum = (int64_t)a * last + (int64_t)b * before + (nibble * scale * 2048 + 1024);
            int32_t v = (int32_t)(sum >> 11);
            v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
            before = last;
            last = v;
            if (out)
                *out++ = (int16_t)v;
        }
    }
    history->last = (int16_t)last;
    history->before = (int16_t)before;
}
