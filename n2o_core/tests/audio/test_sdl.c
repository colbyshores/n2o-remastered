/* The Linux backend end to end, on SDL's dummy or disk driver.  test_sdl TEMP_DIR [PACK_DIR] */
#include <SDL3/SDL.h>
#include <stdarg.h>

#include "../../src/audio/audio_internal.h"
#include "n2o/platform.h"
#include "test_pack.h"

static const char* s_folder;
static int s_failures;
#define CHECK(ok) do { if (!(ok)) { s_failures++; printf("FAIL line %d: %s\n", __LINE__, #ok); } } while (0)

void plat_log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
}

void* plat_read_file(const char* path, size_t* size)
{
    char full[512];
    snprintf(full, sizeof full, "%s/%s", s_folder, path);
    return SDL_LoadFile(full, size);
}

uint32_t plat_file_size(const char* path)
{
    size_t size = 0;
    void* data = plat_read_file(path, &size);
    SDL_free(data);
    return (uint32_t)size;
}

static uint32_t active(void)
{
    n2o_audio_stats stats;
    au_stats(&stats);
    return stats.voices_active;
}

/* A real pack: every effect must open, and its loop must start on a frame and wrap to a state the
 * DSP reaches either way (restored or carried). */
static void check_pack(const n2o_pack* pack)
{
    static au_sound sounds[AU_SOUNDS];
    int loops = 0, uneven = 0;
    const int playable = au_sounds_open(pack, sounds);
    for (int i = 0; i < AU_SOUNDS; i++) {
        const n2o_dsp_info* info = &sounds[i].info;
        if (!sounds[i].data || !info->loop_end)
            continue;
        n2o_dsp_history h = info->loop;
        n2o_dsp_decode(info->coefs, sounds[i].data, info->loop_start, info->loop_end - info->loop_start, &h, NULL);
        loops++;
        if (h.last != info->loop.last || h.before != info->loop.before) {
            uneven++;
            printf("  sfx/%02d: loop %u-%u stores history %d,%d but ends on %d,%d\n", i, info->loop_start, info->loop_end,
                   info->loop.last, info->loop.before, h.last, h.before);
        }
    }
    printf("pack: %d of %d effects, %d loops, %d whose stored state is not the one they end on\n", playable, AU_SOUNDS, loops, uneven);
    CHECK(playable == AU_SOUNDS);
}

int main(int argc, char** argv)
{
    size_t size;
    n2o_pack pack;
    void* data;
    if (argc < 2)
        return 2;
    s_folder = argc > 2 ? argv[2] : argv[1];
    if (argc > 2) {
        data = plat_read_file("n2o.pak", &size);
    } else {
        char path[512];
        size_t track_size;
        data = test_pack_make(&size);
        uint8_t* track = test_track_make(32000, 100.0f, &track_size);
        snprintf(path, sizeof path, "%s/music", s_folder);
        SDL_CreateDirectory(path);
        snprintf(path, sizeof path, "%s/music/track02.dsp", s_folder);
        CHECK(SDL_SaveFile(path, track, track_size));
        free(track);
    }
    CHECK(n2o_pack_open(&pack, data, size));
    if (argc > 2)
        check_pack(&pack);

    CHECK(au_play(0, 1.0f, 0.0f, 1.0f) == 0);       /* before init: safe and silent */
    for (int round = 0; round < 2; round++) {
        CHECK(au_init(&pack));
        au_music_play(0, true);
        CHECK(argc > 2 || (au_music_bytes(0) > 96 && au_music_bytes(9) == 0));      /* where au_music_play looks */
        au_music_play(9, true);                     /* absent in the synthetic set */
        au_music_play(0, true);
        const n2o_voice voice = au_play(argc > 2 ? 0 : 1, 0.8f, -0.5f, 1.0f);
        CHECK(voice != 0);
        SDL_Delay(300);
        CHECK(argc > 2 || active() == 1);
        au_update(voice, 0.4f, 0.5f, 1.5f);
        au_pause(true);
        SDL_Delay(100);
        au_pause(false);
        for (int i = 0; i < 30; i++)
            au_play(i % 3, 0.5f, 0.0f, 1.0f);
        SDL_Delay(300);
        au_stop_all();
        SDL_Delay(200);
        CHECK(active() == 0);
        au_play(0, 1.0f, 0.0f, 1.0f);               /* left playing at shutdown */
        au_shutdown();
        au_shutdown();
    }
    if (argc > 2)
        SDL_free(data);
    else
        free(data);
    printf("SDL backend on '%s': %s\n", getenv("SDL_AUDIO_DRIVER"), s_failures ? "FAILED" : "ok");
    return s_failures != 0;
}
