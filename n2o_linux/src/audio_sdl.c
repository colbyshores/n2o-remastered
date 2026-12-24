/* n2o/audio.h on SDL3: the software mixer runs in the device's callback. Music files are read
 * whole by a loader thread, so neither the game nor the callback waits for a disk. A track stays
 * loaded once played (about 5 MB each, ten tracks). */
#include <SDL3/SDL.h>
#include <stdlib.h>

#include "../../n2o_core/src/audio/audio_internal.h"
#include "n2o/platform.h"

static struct {
    SDL_AudioStream* stream;
    SDL_Thread* loader;
    SDL_Semaphore* wake;
    _Atomic bool quit;
    _Atomic uint32_t wanted;            /* bit per track */
    au_sound sounds[AU_SOUNDS];
    au_sound tracks[AU_TRACKS];         /* the loader's until given to the mixer */
    void* files[AU_TRACKS];
} s_audio;

static void want_track(int track)
{
    atomic_fetch_or(&s_audio.wanted, 1u << track);
    SDL_SignalSemaphore(s_audio.wake);
}

static void track_path(char* out, size_t size, int track) { SDL_snprintf(out, size, "music/track%02d.dsp", track + 2); }

uint32_t au_music_bytes(int track)
{
    char path[32];
    track_path(path, sizeof path, track);
    return plat_file_size(path);
}

static void load_track(int track)
{
    char path[32];
    size_t size = 0;
    if (s_audio.files[track])
        return;
    track_path(path, sizeof path, track);
    void* file = plat_read_file(path, &size);
    if (!au_sound_open(&s_audio.tracks[track], file, size)) {
        plat_log("audio: %s is missing or not a usable .dsp file", path);
        free(file);
        return;
    }
    s_audio.files[track] = file;
    au_mixer_give_track(track, &s_audio.tracks[track]);
}

static int SDLCALL loader(void* unused)
{
    (void)unused;
    for (;;) {
        SDL_WaitSemaphore(s_audio.wake);
        if (atomic_load(&s_audio.quit))
            return 0;
        const uint32_t wanted = atomic_exchange(&s_audio.wanted, 0);
        for (int i = 0; i < AU_TRACKS; i++)
            if (wanted >> i & 1)
                load_track(i);
    }
}

static void SDLCALL feed(void* unused, SDL_AudioStream* stream, int needed, int total)
{
    float block[AU_MIX_BLOCK * 2];
    (void)unused;
    (void)total;
    for (; needed > 0; needed -= (int)sizeof block) {
        au_engine_run();
        au_mixer_render(block, AU_MIX_BLOCK);
        SDL_PutAudioStreamData(stream, block, sizeof block);
    }
}

bool au_init(const n2o_pack* pack)
{
    const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, AU_MIX_RATE };
    if (s_audio.stream)
        return true;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        plat_log("audio: no sound system (%s)", SDL_GetError());
        return false;
    }
    SDL_zero(s_audio);
    const int playable = au_sounds_open(pack, s_audio.sounds);
    au_mixer_open(s_audio.sounds, want_track);
    au_engine_open(&au_mixer_backend);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    s_audio.wake = SDL_CreateSemaphore(0);
    s_audio.loader = s_audio.wake ? SDL_CreateThread(loader, "n2o music", NULL) : NULL;
    s_audio.stream = s_audio.loader ? SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL) : NULL;
    if (!s_audio.stream || !SDL_ResumeAudioStreamDevice(s_audio.stream)) {
        plat_log("audio: no output (%s)", SDL_GetError());
        au_shutdown();
        return false;
    }
    plat_log("audio: %d of %d effects, SDL driver %s", playable, AU_SOUNDS, SDL_GetCurrentAudioDriver());
    return true;
}

void au_shutdown(void)
{
    if (!s_audio.wake && !s_audio.stream)
        return;
    SDL_DestroyAudioStream(s_audio.stream);     /* the callback has returned for good after this */
    au_engine_close();
    atomic_store(&s_audio.quit, true);
    SDL_SignalSemaphore(s_audio.wake);
    SDL_WaitThread(s_audio.loader, NULL);
    SDL_DestroySemaphore(s_audio.wake);
    for (int i = 0; i < AU_TRACKS; i++)
        free(s_audio.files[i]);
    SDL_zero(s_audio);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void au_stats(n2o_audio_stats* out)
{
    const au_engine_counts n = au_engine_count();
    *out = (n2o_audio_stats){ .dropped_commands = n.dropped, .voices_active = n.active, .core = -1 };
}
