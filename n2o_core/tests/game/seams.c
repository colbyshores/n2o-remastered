/* Do-nothing renderer, sound and platform, so every game source links into every test. All weak: a
 * test that cares (test_view, test_menu) defines its own and replaces these. */
#include "n2o/audio.h"
#include "n2o/platform.h"
#include "n2o/render.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define WEAK __attribute__((weak))

WEAK bool rd_init(void) { return true; }
WEAK void rd_stereo_depth(float factor) { (void)factor; }
WEAK void rd_wide_mode(bool enable) { (void)enable; }
WEAK void rd_aa_2x(bool enable) { (void)enable; }
WEAK void plat_rumble(int who, int strength) { (void)who; (void)strength; }
bool n2o_test_rumble = true;
bool n2o_test_local = true;
bool n2o_test_wide;                     /* off at first, so the pages keep their rows until a test asks */
bool n2o_test_aa;                       /* off at first, as the Linux host has no display-transfer supersampling */
n2o_update n2o_test_update;
int n2o_test_wish = -1;
WEAK n2o_update plat_update(void) { return n2o_test_update; }
WEAK void plat_update_do(n2o_update_wish wish) { n2o_test_wish = (int)wish; }
WEAK bool plat_has_rumble(void) { return n2o_test_rumble; }
WEAK bool plat_local_players(void) { return n2o_test_local; }
WEAK bool plat_has_wide_mode(void) { return n2o_test_wide; }
WEAK bool plat_has_aa_2x(void) { return n2o_test_aa; }
WEAK void rd_shutdown(void) {}
WEAK void rd_size(int* width, int* height) { *width = 400; *height = 240; }
WEAK n2o_mesh rd_mesh_create(const n2o_vertex* v, uint32_t nv, const uint16_t* i, uint32_t ni) { (void)v; (void)nv; (void)i; (void)ni; return 1; }
WEAK n2o_mesh rd_mesh_create_moving(const n2o_hd_vertex* v, uint32_t nv, const uint16_t* i, uint32_t ni) { (void)v; (void)nv; (void)i; (void)ni; return 1; }
WEAK n2o_mesh rd_mesh_create_walls(const n2o_wall_vertex* v, uint32_t nv, const uint16_t* i, uint32_t ni) { (void)v; (void)nv; (void)i; (void)ni; return 1; }
WEAK int16_t (*rd_mesh_light(n2o_mesh m, int set, uint32_t first, uint32_t count))[4] { static int16_t any[25][4]; (void)m; (void)set; (void)first; return count <= 25 ? any : NULL; }
WEAK void rd_mesh_destroy(n2o_mesh mesh) { (void)mesh; }
WEAK n2o_texture rd_texture_create(const void* blob, uint32_t size, bool repeat) { (void)blob; (void)size; (void)repeat; return 1; }
WEAK n2o_texture rd_texture_create_plain(const void* blob, uint32_t size, bool repeat) { (void)blob; (void)size; (void)repeat; return 1; }
WEAK void rd_texture_destroy(n2o_texture texture) { (void)texture; }
WEAK void rd_frame_begin(const float clear_color[3]) { (void)clear_color; }
WEAK n2o_mesh rd_mesh_dynamic(const n2o_vertex* v, uint32_t nv, const uint16_t* i, uint32_t ni) { (void)v; (void)nv; (void)i; (void)ni; return 1; }
WEAK void rd_draw_3d(const n2o_view* view, const n2o_draw* draws, uint32_t count) { (void)view; (void)draws; (void)count; }
WEAK void rd_draw_2d(const n2o_draw* draws, uint32_t count) { (void)draws; (void)count; }
WEAK void rd_frame_end(void) {}

WEAK n2o_voice au_play(int sfx, float volume, float pan, float pitch) { (void)sfx; (void)volume; (void)pan; (void)pitch; return 0; }
WEAK void au_update(n2o_voice voice, float volume, float pan, float pitch) { (void)voice; (void)volume; (void)pan; (void)pitch; }
WEAK void au_stop(n2o_voice voice) { (void)voice; }
WEAK void au_stop_all(void) {}
WEAK void au_music_play(int track, bool loop) { (void)track; (void)loop; }
WEAK uint32_t au_music_bytes(int track) { (void)track; return 0; }
WEAK void au_music_stop(void) {}
WEAK void au_music_volume(float volume) { (void)volume; }
WEAK void au_pause(bool paused) { (void)paused; }

WEAK void plat_log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}
WEAK bool plat_read_range(const char* path, uint32_t offset, void* data, uint32_t size) { (void)path; (void)offset; memset(data, 0, size); return false; }
WEAK bool plat_save_write(const char* name, const void* data, size_t size) { (void)name; (void)data; (void)size; return false; }
WEAK void* plat_save_load(const char* name, size_t* size) { (void)name; *size = 0; return NULL; }
WEAK bool plat_save_read(const char* name, void* data, size_t size) { (void)name; (void)data; (void)size; return false; }
WEAK uint32_t plat_file_size(const char* path) { (void)path; return 0; }
WEAK void* plat_read_file(const char* path, size_t* size) { (void)path; *size = 0; return NULL; }
WEAK uint64_t plat_time_ns(void) { return 0; }
WEAK n2o_signs plat_signs(void) { return N2O_SIGNS_PLAYSTATION; }
