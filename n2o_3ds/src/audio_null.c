/* Silent stand-in, linked only while src/audio_3ds.c does not exist. */
#include "n2o/audio.h"

#include <string.h>

bool au_init(const n2o_pack* pack) { (void)pack; return false; }
void au_shutdown(void) {}
n2o_voice au_play(int sfx, float volume, float pan, float pitch)
{
    (void)sfx; (void)volume; (void)pan; (void)pitch;
    return 0;
}
void au_update(n2o_voice voice, float volume, float pan, float pitch)
{
    (void)voice; (void)volume; (void)pan; (void)pitch;
}
void au_stop(n2o_voice voice) { (void)voice; }
void au_stop_all(void) {}
void au_music_play(int track, bool loop) { (void)track; (void)loop; }
uint32_t au_music_bytes(int track) { (void)track; return 0; }
void au_music_stop(void) {}
void au_music_volume(float volume) { (void)volume; }
void au_pause(bool paused) { (void)paused; }
void au_stats(n2o_audio_stats* out)
{
    memset(out, 0, sizeof *out);
    out->core = -1;
}
