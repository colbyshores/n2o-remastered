/* Host tests of the shared audio code. Built and run by run.sh.
 *   test_audio TEMP_DIR [REFERENCE.dsp REFERENCE.wav]...   (the encoder's own decode as the .wav) */
#include <math.h>
#include <pthread.h>
#include <stdarg.h>

#include "../../src/audio/audio_internal.h"
#include "dsp_encode.h"
#include "n2o/platform.h"

static int s_failures, s_checks;
#define CHECK(ok, ...) \
    do { \
        s_checks++; \
        if (!(ok)) { \
            s_failures++; \
            printf("FAIL %s:%d %s: ", __func__, __LINE__, #ok); \
            printf(__VA_ARGS__); \
            putchar('\n'); \
        } \
    } while (0)

static int s_logged;
void plat_log(const char* format, ...) { (void)format; s_logged++; }

static uint32_t s_random = 1;
static uint32_t rnd(uint32_t below)
{
    s_random = s_random * 1664525u + 1013904223u;
    return (s_random >> 8) % below;
}

static int16_t* tone(uint32_t samples, float period, float level)
{
    int16_t* pcm = malloc(samples * sizeof *pcm);
    for (uint32_t i = 0; i < samples; i++)
        pcm[i] = (int16_t)(level * sinf(6.2831853f * (float)i / period));
    return pcm;
}

static uint8_t* load(const char* path, size_t* size)
{
    FILE* f = fopen(path, "rb");
    *size = 0;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    rewind(f);
    uint8_t* data = malloc(*size);
    if (fread(data, 1, *size, f) != *size)
        *size = 0;
    fclose(f);
    return data;
}

static int16_t* decode_all(const au_sound* s)
{
    int16_t* out = malloc(s->info.samples * sizeof *out);
    n2o_dsp_history h = s->info.start;
    n2o_dsp_decode(s->info.coefs, s->data, 0, s->info.samples, &h, out);
    return out;
}

/* As a player hears it: the loop starts from its own stored history on every pass. */
static int16_t* decode_looped(const au_sound* s)
{
    int16_t* out = decode_all(s);
    n2o_dsp_history h = s->info.loop;
    n2o_dsp_decode(s->info.coefs, s->data, s->info.loop_start, s->info.loop_end - s->info.loop_start, &h, out + s->info.loop_start);
    return out;
}

/* ---- decoder ---- */

static void test_reference(const char* dsp, const char* wav)
{
    size_t dsp_size, wav_size;
    uint8_t *file = load(dsp, &dsp_size), *reference = load(wav, &wav_size);
    au_sound s;
    CHECK(au_sound_open(&s, file, dsp_size), "%s", dsp);
    if (s.data) {
        int16_t* pcm = decode_all(&s);
        CHECK(wav_size >= 44 + s.info.samples * 2u, "%s: %zu bytes for %u samples", wav, wav_size, s.info.samples);
        uint32_t differ = 0;
        for (uint32_t i = 0; i < s.info.samples; i++)
            differ += pcm[i] != (int16_t)(reference[44 + i * 2] | reference[45 + i * 2] << 8);
        CHECK(differ == 0, "%s: %u of %u samples differ", dsp, differ, s.info.samples);
        printf("reference %s: %u samples identical\n", dsp, s.info.samples - differ);
        free(pcm);
    }
    free(file);
    free(reference);
}

static void test_chunks(void)
{
    const uint32_t n = 14 * 20 + 5;
    int16_t* pcm = tone(n, 37.0f, 20000.0f);
    size_t size;
    uint8_t* file = enc_file(pcm, n, 32000, 0, 0, &size);
    au_sound s;
    CHECK(au_sound_open(&s, file, size), "own encoder's file");
    int16_t *whole = decode_all(&s), *parts = malloc(n * sizeof *parts);
    for (uint32_t cut = 0; cut <= n; cut++) {
        n2o_dsp_history h = s.info.start;
        n2o_dsp_decode(s.info.coefs, s.data, 0, cut, &h, parts);
        n2o_dsp_decode(s.info.coefs, s.data, cut, n - cut, &h, parts + cut);
        CHECK(!memcmp(whole, parts, n * sizeof *parts), "cut at %u", cut);
    }
    for (int round = 0; round < 500; round++) {
        n2o_dsp_history h = s.info.start;
        for (uint32_t at = 0; at < n;) {
            uint32_t count = rnd(40);
            count = count > n - at ? n - at : count;
            n2o_dsp_decode(s.info.coefs, s.data, at, count, &h, parts + at);
            at += count;
        }
        CHECK(!memcmp(whole, parts, n * sizeof *parts), "round %d", round);
    }
    free(pcm); free(file); free(whole); free(parts);
}

static void test_parse(void)
{
    int16_t* pcm = tone(280, 40.0f, 9000.0f);
    size_t size;
    uint8_t* file = enc_file(pcm, 280, 22050, 56, 253, &size);
    n2o_dsp_info info;
    CHECK(n2o_dsp_parse(&info, file, size - 96), "good file");
    CHECK(info.samples == 280 && info.rate == 22050, "%u at %u", info.samples, info.rate);
    CHECK(info.loop_start == 56 && info.loop_end == 253, "%u..%u", info.loop_start, info.loop_end);
    CHECK(n2o_dsp_parse(&info, file, 8 * 5 + 3) && info.samples == 74 && info.loop_end == 74, "cut data: %u", info.samples);
    CHECK(n2o_dsp_parse(&info, file, 8 * 2) && info.loop_end == 0, "loop past the data");
    CHECK(!n2o_dsp_parse(&info, file, 0) && !n2o_dsp_parse(&info, file, 1), "no data");
    /* Garbage must never read out of bounds (the sanitizer is the judge). */
    for (int round = 0; round < 3000; round++) {
        const uint32_t bytes = 97 + rnd(100);
        uint8_t* junk = malloc(bytes);
        for (uint32_t i = 0; i < bytes; i++)
            junk[i] = (uint8_t)rnd(256);
        junk[8] = junk[9] = junk[14] = junk[15] = 0;
        au_sound s;
        if (au_sound_open(&s, junk, bytes))
            free(decode_all(&s));
        free(junk);
    }
    free(pcm); free(file);
}

/* ---- stream ---- */

static void test_stream(const char* folder)
{
    const uint32_t n = 14 * 97 + 3;             /* last frame holds 3 samples: 3 bytes on disk */
    char path[512];
    int16_t* pcm = tone(n, 61.0f, 25000.0f);
    size_t size;
    uint8_t* file = enc_file(pcm, n, 32000, 0, 0, &size);
    size -= 5;                                  /* as the shipped encoder writes it */
    snprintf(path, sizeof path, "%s/s.dsp", folder);
    CHECK(strlen(path) < 64, "TEMP_DIR too long: %s", path);
    FILE* f = fopen(path, "wb");
    fwrite(file, 1, size, f);
    fclose(f);
    au_sound s;
    CHECK(au_sound_open(&s, file, size) && s.info.samples == n, "%u", s.info.samples);
    int16_t* whole = decode_all(&s);

    for (uint32_t frames = 1; frames <= 100; frames++) {
        uint8_t* buffer = malloc(frames * 8);
        int16_t* out = malloc(frames * 14 * sizeof *out);
        au_stream stream;
        au_chunk chunk;
        CHECK(au_stream_open(&stream, path), "%s", path);
        uint32_t at = 0;
        while (at < n * 3) {                    /* three laps, each buffer decoded on its own */
            memset(buffer, 0xEE, frames * 8);
            if (au_stream_read(&stream, buffer, frames, true, &chunk) != AU_STREAM_OK) {
                CHECK(false, "read at %u with %u frames", at, frames);
                break;
            }
            n2o_dsp_history h = chunk.history;
            n2o_dsp_decode(stream.info.coefs, buffer, 0, chunk.samples, &h, out);
            CHECK(chunk.predictor_scale == buffer[0], "predictor");
            CHECK(!memcmp(out, whole + at % n, chunk.samples * sizeof *out), "at %u with %u frames", at, frames);
            at += chunk.samples;
            if (at % n == 0) {
                const uint8_t* last = buffer + (n2o_dsp_frames(chunk.samples) - 1) * 8;
                CHECK(!last[3] && !last[4] && !last[5] && !last[6] && !last[7], "short frame not zero-filled");
            }
        }
        CHECK(at == n * 3, "%u", at);
        au_stream_close(&stream);
        free(buffer); free(out);
    }

    uint8_t buffer[8 * 50];
    au_stream stream;
    au_chunk chunk;
    CHECK(au_stream_open(&stream, path), "again");
    uint32_t total = 0;
    au_stream_result r;
    while ((r = au_stream_read(&stream, buffer, 50, false, &chunk)) == AU_STREAM_OK)
        total += chunk.samples;
    CHECK(r == AU_STREAM_END && total == n, "%d after %u", r, total);
    au_stream_close(&stream);

    /* The file goes away and comes back: a failed read keeps its place. */
    char moved[520];
    snprintf(moved, sizeof moved, "%s.x", path);
    CHECK(au_stream_open(&stream, path), "third");
    CHECK(au_stream_read(&stream, buffer, 50, true, &chunk) == AU_STREAM_OK, "first buffer");
    fclose(stream.file);
    stream.file = NULL;
    rename(path, moved);
    CHECK(au_stream_read(&stream, buffer, 50, true, &chunk) == AU_STREAM_FAILED, "file gone");
    CHECK(au_stream_read(&stream, buffer, 50, true, &chunk) == AU_STREAM_FAILED, "still gone");
    rename(moved, path);
    int16_t out[700];
    CHECK(au_stream_read(&stream, buffer, 50, true, &chunk) == AU_STREAM_OK, "file back");
    n2o_dsp_history h = chunk.history;
    n2o_dsp_decode(stream.info.coefs, buffer, 0, chunk.samples, &h, out);
    CHECK(!memcmp(out, whole + 700, chunk.samples * sizeof *out), "resumed elsewhere");
    au_stream_close(&stream);
    CHECK(!au_stream_open(&stream, moved), "missing file");
    remove(path);
    free(pcm); free(file); free(whole);
}

/* ---- ring ---- */

enum { STRESS = 300000 };
static au_ring s_ring;

static void* consume(void* bad)
{
    au_command c;
    for (uint32_t want = 1; want <= STRESS;) {
        if (!au_ring_pop(&s_ring, &c))
            continue;
        if (c.voice != want || c.volume != (float)want)
            ++*(uint32_t*)bad;
        want++;
    }
    return NULL;
}

static void test_ring(void)
{
    au_command c = { 0 };
    uint32_t pushed = 0;
    memset(&s_ring, 0, sizeof s_ring);
    atomic_store(&s_ring.read, UINT32_MAX - 100);       /* across the counter's wrap */
    atomic_store(&s_ring.written, UINT32_MAX - 100);
    CHECK(!au_ring_pop(&s_ring, &c), "empty");
    while (c.voice = pushed + 1, au_ring_push(&s_ring, &c, AU_RING_RESERVE))
        pushed++;
    CHECK(pushed == AU_RING_SIZE - AU_RING_RESERVE && pushed >= 128, "%u", pushed);
    while (c.voice = pushed + 1, au_ring_push(&s_ring, &c, 0))
        pushed++;
    CHECK(pushed == AU_RING_SIZE && au_ring_depth(&s_ring) == AU_RING_SIZE, "%u", pushed);
    for (uint32_t i = 1; i <= pushed; i++)
        CHECK(au_ring_pop(&s_ring, &c) && c.voice == i, "%u at %u", c.voice, i);
    CHECK(!au_ring_pop(&s_ring, &c), "drained");

    pthread_t thread;
    uint32_t bad = 0;
    pthread_create(&thread, NULL, consume, &bad);
    for (uint32_t i = 1; i <= STRESS; i++) {
        c.voice = i;
        c.volume = (float)i;
        while (!au_ring_push(&s_ring, &c, 0))
            ;
    }
    pthread_join(thread, NULL);
    CHECK(bad == 0, "%u commands damaged", bad);
}

/* ---- voices, on a backend that only remembers ---- */

static struct {
    int sfx[AU_VOICES];             /* -1 = silent */
    bool done[AU_VOICES];
    float left[AU_VOICES], right[AU_VOICES], pitch[AU_VOICES];
    int music, pauses;
    float music_volume;
} s_fake;

static bool fake_start(int slot, int sfx, float left, float right, float pitch)
{
    CHECK(s_fake.sfx[slot] < 0, "slot %d started while in use", slot);
    if (sfx == 51)
        return false;
    s_fake.sfx[slot] = sfx;
    s_fake.done[slot] = false;
    s_fake.left[slot] = left;
    s_fake.right[slot] = right;
    s_fake.pitch[slot] = pitch;
    return true;
}
static void fake_set(int slot, float left, float right, float pitch)
{
    s_fake.left[slot] = left;
    s_fake.right[slot] = right;
    s_fake.pitch[slot] = pitch;
}
static void fake_stop(int slot) { s_fake.sfx[slot] = -1; }
static bool fake_done(int slot)
{
    if (s_fake.done[slot])
        s_fake.sfx[slot] = -1;
    return s_fake.done[slot];
}
static void fake_music_play(int track, bool loop) { s_fake.music = loop ? track : -track; }
static void fake_music_stop(void) { s_fake.music = 0; }
static void fake_music_volume(float v) { s_fake.music_volume = v; }
static void fake_pause(bool on) { s_fake.pauses += on ? 1 : -1; }
static const au_backend k_fake = { fake_start, fake_set, fake_stop, fake_done,
                                   fake_music_play, fake_music_stop, fake_music_volume, fake_pause };

static int slot_of(int sfx)
{
    for (int i = 0; i < AU_VOICES; i++)
        if (s_fake.sfx[i] == sfx)
            return i;
    return -1;
}

static void fake_open(void)
{
    memset(&s_fake, 0, sizeof s_fake);
    for (int i = 0; i < AU_VOICES; i++)
        s_fake.sfx[i] = -1;
    au_engine_open(&k_fake);
}

static void test_voices(void)
{
    n2o_voice v[AU_VOICES];
    fake_open();
    for (int i = 0; i < AU_VOICES; i++) {
        v[i] = au_play(i, i == 7 || i == 9 ? 0.1f : 0.5f, 0.0f, 1.0f);
        CHECK(v[i] != 0, "voice %d", i);
        for (int k = 0; k < i; k++)
            CHECK(v[i] != v[k], "handle used twice");
    }
    au_engine_run();
    CHECK(au_engine_count().active == AU_VOICES && au_engine_count().steals == 0, "%u", au_engine_count().active);

    const n2o_voice a = au_play(30, 0.6f, 0.0f, 1.0f);      /* 7 and 9 are quietest, 7 is older */
    au_engine_run();
    CHECK(slot_of(7) < 0 && slot_of(9) >= 0 && slot_of(30) >= 0, "stole the wrong voice");
    au_update(v[9], 0.9f, 0.0f, 1.0f);                      /* now loud; 3 fades to the quietest */
    au_update(v[3], 0.05f, 0.0f, 1.0f);
    au_play(31, 0.6f, 0.0f, 1.0f);
    au_engine_run();
    CHECK(slot_of(9) >= 0 && slot_of(3) < 0, "stealing ignores updates");
    CHECK(au_engine_count().active == AU_VOICES && au_engine_count().steals == 2, "%u", au_engine_count().steals);

    /* a stolen voice's handle must not reach the voice that replaced it */
    const int slot = slot_of(30);
    au_update(v[7], 0.01f, 1.0f, 3.0f);
    au_stop(v[7]);
    au_engine_run();
    CHECK(slot_of(30) == slot && s_fake.left[slot] == 0.6f && s_fake.pitch[slot] == 1.0f, "stale handle acted");
    au_stop(a);
    au_stop(a);
    au_engine_run();
    CHECK(slot_of(30) < 0 && au_engine_count().active == AU_VOICES - 1, "stop");

    /* nor may a voice that played out */
    const int ended = slot_of(12);
    s_fake.done[ended] = true;
    au_engine_run();
    au_play(40, 1.0f, 0.0f, 1.0f);
    au_play(41, 1.0f, 0.0f, 1.0f);
    au_stop(v[12]);
    au_engine_run();
    CHECK(slot_of(40) >= 0 && slot_of(41) >= 0, "handle of an ended voice acted");

    au_stop_all();
    const n2o_voice after = au_play(5, 1.0f, 0.0f, 1.0f);
    au_engine_run();
    CHECK(au_engine_count().active == 1 && slot_of(5) >= 0, "order of stop-all and play");
    au_stop(0);
    au_update(0, 1.0f, 0.0f, 1.0f);
    CHECK(!au_play(-1, 1, 0, 1) && !au_play(AU_SOUNDS, 1, 0, 1), "bad effect number");
    au_play(51, 1.0f, 0.0f, 1.0f);                          /* the backend has no such sound */
    au_engine_run();
    CHECK(au_engine_count().active == 1, "an unplayable effect holds a voice");

    au_music_play(4, true);
    au_music_play(10, true);
    au_music_volume(7.0f);
    au_pause(true);
    au_engine_run();
    CHECK(s_fake.music == 4 && s_fake.music_volume == 1.0f && s_fake.pauses == 1, "music");

    /* full ring: plays are refused and counted, a stop still gets through */
    uint32_t accepted = 0;
    for (int i = 0; i < 1000; i++)
        accepted += au_play(1, 1.0f, 0.0f, 1.0f) != 0;
    CHECK(accepted == AU_RING_SIZE - AU_RING_RESERVE, "%u", accepted);
    CHECK(au_engine_count().dropped == 1000 - accepted, "%u", au_engine_count().dropped);
    au_stop_all();
    au_engine_run();
    CHECK(au_engine_count().active == 0, "stop-all lost in a full ring");
    CHECK(au_engine_count().depth_peak == accepted + 1, "%u", au_engine_count().depth_peak);

    au_engine_close();
    CHECK(au_play(1, 1.0f, 0.0f, 1.0f) == 0, "closed");
    fake_open();
    const n2o_voice fresh = au_play(1, 1.0f, 0.0f, 1.0f);
    CHECK(fresh > after, "a new session reuses old handles");
    au_engine_close();
}

static void test_laws(void)
{
    static const float k[][4] = { { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 1, -1, 1, 0 }, { 0.5f, 0.5f, 0.25f, 0.5f },
                                  { 0.5f, -0.5f, 0.5f, 0.25f }, { 2, 0, 1, 1 }, { -1, 0, 0, 0 }, { 1, 9, 0, 1 },
                                  { NAN, 0, 0, 0 }, { 1, NAN, 1, 1 } };
    for (size_t i = 0; i < sizeof k / sizeof *k; i++) {
        float left, right;
        au_gains(k[i][0], k[i][1], &left, &right);
        CHECK(left == k[i][2] && right == k[i][3], "case %zu: %f %f", i, left, right);
    }
    CHECK(au_playback_rate(11025, 2.0f) == 22050.0f && au_playback_rate(44100, 100.0f) == 176400.0f, "rate");
    CHECK(au_playback_rate(44100, 0.0f) == 50.0f && au_playback_rate(44100, NAN) == 50.0f, "rate");
}

/* ---- mixer ---- */

static au_sound s_sounds[AU_SOUNDS];
static float s_out[2 * 60000];

static void mix(int frames)
{
    for (int at = 0; at < frames; at += AU_MIX_BLOCK) {
        au_engine_run();
        au_mixer_render(s_out + at * 2, frames - at < AU_MIX_BLOCK ? frames - at : AU_MIX_BLOCK);
    }
}

static int s_wanted = -1;
static void want(int track) { s_wanted = track; }

static void test_mixer(void)
{
    const uint32_t n = 4801;
    size_t size_a, size_b, size_c;
    int16_t *pcm_a = tone(n, 100.0f, 12000.0f), *pcm_b = tone(2940, 140.0f, 16000.0f), *pcm_c = tone(5000, 50.0f, 30000.0f);
    uint8_t* a = enc_file(pcm_a, n, 48000, 0, 0, &size_a);
    uint8_t* b = enc_file(pcm_b, 2940, 48000, 1400, 2800, &size_b);     /* loops ten whole periods */
    uint8_t* c = enc_file(pcm_c, 5000, 32000, 0, 0, &size_c);
    au_sound track;
    memset(s_sounds, 0, sizeof s_sounds);
    CHECK(au_sound_open(&s_sounds[0], a, size_a) && au_sound_open(&s_sounds[1], b, size_b) &&
          au_sound_open(&s_sounds[2], c, size_c) && au_sound_open(&track, c, size_c), "open");
    int16_t *whole_a = decode_all(&s_sounds[0]), *whole_b = decode_looped(&s_sounds[1]);

    /* at the output's own rate every sample comes through exactly, at the law's gains */
    au_mixer_open(s_sounds, want);
    au_engine_open(&au_mixer_backend);
    au_play(0, 0.5f, 0.5f, 1.0f);
    mix(6000);
    int wrong = 0;
    for (uint32_t i = 0; i < 6000; i++) {
        const float v = i < n ? (float)whole_a[i] / 32768.0f : 0.0f;
        wrong += fabsf(s_out[i * 2] - v * 0.25f) > 1e-6f || fabsf(s_out[i * 2 + 1] - v * 0.5f) > 1e-6f;
    }
    CHECK(wrong <= 1, "%d samples off", wrong);     /* one: the filter's edge past the end */
    CHECK(au_engine_count().active == 0, "voice still busy after its end");

    /* twice the pitch: half as long, same shape */
    au_play(0, 1.0f, 0.0f, 2.0f);
    mix(3000);
    float worst = 0.0f;
    for (uint32_t i = 0; i < n / 2; i++)
        worst = fmaxf(worst, fabsf(s_out[i * 2] - (float)whole_a[i * 2] / 32768.0f));
    CHECK(worst < 1e-6f, "%f", worst);
    CHECK(s_out[2 * (n / 2 + 3)] == 0.0f, "too long");

    /* a rate that needs the filter stays close to the true curve */
    au_play(2, 1.0f, 0.0f, 0.75f);                  /* 24 kHz, period 50: 100 output samples */
    mix(10240);
    worst = 0.0f;
    for (int i = 200; i < 7800; i++)
        worst = fmaxf(worst, fabsf(s_out[i * 2] - 30000.0f / 32768.0f * sinf(6.2831853f * (float)i / 100.0f)));
    CHECK(worst < 0.02f, "%f", worst);

    /* the loop: intro, then samples 1400-2799 for ever, with no step at the seam */
    const n2o_voice loop = au_play(1, 1.0f, 0.0f, 1.0f);
    mix(20000);
    wrong = 0;
    worst = 0.0f;
    float inside = 0.0f;
    for (int i = 0; i < 20000; i++) {
        const int from = i < 2800 ? i : 1400 + (i - 1400) % 1400;
        wrong += fabsf(s_out[i * 2] - (float)whole_b[from] / 32768.0f) > 1e-6f;
        const float jump = i ? fabsf(s_out[i * 2] - s_out[i * 2 - 2]) : 0.0f;
        if (i >= 2800 && (i - 1400) % 1400 == 0)
            worst = fmaxf(worst, jump);
        else
            inside = fmaxf(inside, jump);
    }
    CHECK(wrong == 0, "%d loop samples off", wrong);
    CHECK(worst <= inside, "seam %f, elsewhere %f", worst, inside);

    /* pause: silence, then on from the same sample */
    au_pause(true);
    mix(2000);
    for (int i = 0; i < 4000; i++)
        CHECK(s_out[i] == 0.0f, "sound while paused");
    au_pause(false);
    mix(1000);
    /* 20000 rendered in blocks of 256 and one of 32: position 20000 continues */
    wrong = 0;
    for (int i = 0; i < 1000; i++)
        wrong += fabsf(s_out[i * 2] - (float)whole_b[1400 + (20000 + i - 1400) % 1400] / 32768.0f) > 1e-6f;
    CHECK(wrong == 0, "%d samples off after the pause", wrong);

    /* a level change ramps */
    au_update(loop, 0.0f, 0.0f, 1.0f);
    mix(512);
    worst = 0.0f;
    for (int i = 1; i < 512; i++)
        worst = fmaxf(worst, fabsf(s_out[i * 2] - s_out[i * 2 - 2]));
    CHECK(worst <= inside * 1.2f && s_out[2 * 400] == 0.0f, "%f", worst);
    au_stop(loop);
    mix(256);
    CHECK(au_engine_count().active == 0, "stop");

    /* music: waits for its file, loops as a whole, obeys volume and stop */
    au_music_play(3, true);
    au_music_volume(0.5f);
    mix(256);
    CHECK(s_wanted == 3 && s_out[100] == 0.0f, "asked for %d", s_wanted);
    au_mixer_give_track(3, &track);
    mix(30000);                                     /* four laps of 7500 output samples */
    float power = 0.0f, high = 0.0f;
    for (int i = 0; i < 30000; i++) {
        power += s_out[i * 2] * s_out[i * 2];
        high = fmaxf(high, fabsf(s_out[i * 2]));
        CHECK(s_out[i * 2] == s_out[i * 2 + 1], "music off centre");
    }
    CHECK(fabsf(sqrtf(power / 30000.0f) - 0.5f * 30000.0f / 32768.0f * 0.70711f) < 0.005f, "level %f", sqrtf(power / 30000.0f));
    worst = 0.0f;
    for (int i = 100; i < 7400; i++)
        worst = fmaxf(worst, fabsf(s_out[i * 2] - s_out[(i + 22500) * 2]));
    CHECK(worst < 1e-3f, "lap 4 differs from lap 1 by %f", worst);
    au_music_stop();
    mix(256);
    CHECK(s_out[0] == 0.0f && s_out[511] == 0.0f, "music stop");
    au_music_play(3, false);
    mix(10240);
    CHECK(s_out[2 * 7000] != 0.0f && s_out[2 * 7600] == 0.0f, "music without loop");

    /* everything at once: clamped, 23 voices */
    for (int i = 0; i < 40; i++)
        au_play(1, 1.0f, 0.0f, 1.0f);
    mix(3000);
    high = 0.0f;
    for (int i = 0; i < 6000; i++)
        high = fmaxf(high, fabsf(s_out[i]));
    CHECK(high == 1.0f && au_engine_count().active == AU_VOICES && au_engine_count().steals == 17, "%f", high);
    au_engine_close();
    free(pcm_a); free(pcm_b); free(pcm_c); free(a); free(b); free(c); free(whole_a); free(whole_b);
}

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    for (int i = 2; i + 1 < argc; i += 2)
        test_reference(argv[i], argv[i + 1]);
    test_chunks();
    test_parse();
    test_stream(argv[1]);
    test_ring();
    test_voices();
    test_laws();
    test_mixer();
    printf("%d checks, %d failed\n", s_checks, s_failures);
    return s_failures != 0;
}
