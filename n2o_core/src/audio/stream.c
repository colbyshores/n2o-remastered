/* Reading a .dsp track a buffer at a time (3DS music). */
#include <string.h>

#include "audio_internal.h"

/* Opens the file again at a frame. A new FILE every time: libctru's romfs files can keep the
 * end-of-file mark across a seek, and every later read then returns nothing. */
static bool reopen(au_stream* s, uint32_t sample)
{
    const long at = N2O_DSP_HEADER_BYTES + (long)(sample / N2O_DSP_FRAME_SAMPLES) * N2O_DSP_FRAME_BYTES;
    if (s->file)
        fclose(s->file);
    s->file = fopen(s->path, "rb");
    if (!s->file)
        return false;
    setvbuf(s->file, NULL, _IONBF, 0);      /* one system read per buffer, straight into it */
    return fseek(s->file, at, SEEK_SET) == 0;
}

bool au_stream_open(au_stream* s, const char* path)
{
    uint8_t header[N2O_DSP_HEADER_BYTES];
    memset(s, 0, sizeof *s);
    if (strlen(path) >= sizeof s->path)
        return false;
    strcpy(s->path, path);
    s->file = fopen(path, "rb");
    if (s->file && fread(header, 1, sizeof header, s->file) == sizeof header && fseek(s->file, 0, SEEK_END) == 0) {
        const long end = ftell(s->file);    /* encoders disagree on the header's length field */
        if (end > N2O_DSP_HEADER_BYTES && n2o_dsp_parse(&s->info, header, (size_t)end - N2O_DSP_HEADER_BYTES)) {
            s->bytes = (uint32_t)(end - N2O_DSP_HEADER_BYTES);
            s->history = s->info.start;
            if (reopen(s, 0))
                return true;
        }
    }
    au_stream_close(s);
    return false;
}

void au_stream_close(au_stream* s)
{
    if (s->file)
        fclose(s->file);
    s->file = NULL;
}

au_stream_result au_stream_read(au_stream* s, uint8_t* dst, uint32_t frames, bool loop, au_chunk* chunk)
{
    if (s->next >= s->info.samples) {
        if (!loop)
            return AU_STREAM_END;
        if (!reopen(s, 0))
            return AU_STREAM_FAILED;
        s->next = 0;
        s->history = s->info.start;
    }
    uint32_t samples = s->info.samples - s->next;
    if (samples > frames * N2O_DSP_FRAME_SAMPLES)
        samples = frames * N2O_DSP_FRAME_SAMPLES;
    const uint32_t size = n2o_dsp_frames(samples) * N2O_DSP_FRAME_BYTES;
    const uint32_t left = s->bytes - s->next / N2O_DSP_FRAME_SAMPLES * N2O_DSP_FRAME_BYTES;
    const uint32_t want = size < left ? size : left;
    if ((!s->file || fread(dst, 1, want, s->file) != want) &&
        (!reopen(s, s->next) || fread(dst, 1, want, s->file) != want)) {
        au_stream_close(s);                 /* the next attempt opens it again */
        return AU_STREAM_FAILED;
    }
    memset(dst + want, 0, size - want);
    *chunk = (au_chunk){ samples, dst[0], s->history };
    n2o_dsp_decode(s->info.coefs, dst, 0, samples, &s->history, NULL);
    s->next += samples;
    return AU_STREAM_OK;
}
