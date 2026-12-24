/* Silent stand-in, built only while src/audio_sdl.c does not exist. The rest of n2o/audio.h is the
 * core's own engine (n2o_core/src/audio), which is safe to call when au_init fails. */
#include "n2o/audio.h"

bool au_init(const n2o_pack* pack) { (void)pack; return false; }
void au_shutdown(void) { }
void au_stats(n2o_audio_stats* out) { *out = (n2o_audio_stats){ 0 }; }
