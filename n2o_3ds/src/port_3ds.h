/* What the 3DS files share with each other; the core never includes it. */
#ifndef N2O_PORT_3DS_H
#define N2O_PORT_3DS_H

#include <stdbool.h>
#include <stdint.h>

/* "romfs:/256/" or "romfs:/512/", chosen once at boot. Music is not tiered: "romfs:/music/". */
const char* p3ds_data_dir(void);

/* update_3ds.cpp: asks once for a newer version. Only the installed title does. */
void update_begin(void);

/* Totals since the last call to rd_c3d_stats, over both eyes. */
typedef struct {
    uint32_t draws, vertices, dropped;
    uint32_t eyes;                  /* of the last frame: 1 or 2 */
    uint32_t command_words_peak, command_words;     /* fullest frame, buffer size */
    uint32_t dynamic_vertices_peak;
    uint64_t wait_ticks;            /* spent waiting for the GPU inside rd_* calls */
    uint32_t gpu_us;                /* sum of the GPU's own frame times */
} rd_c3d_totals;
void rd_c3d_stats(rd_c3d_totals* out);
/* -1: the 3D slider decides (as at the start). 0: one eye, 1: both, as far apart as with the slider at its top. */
void rd_c3d_force_stereo(int on);
/* The same for the 800px mode, for a hardware run that cannot carry a settings file: 1 asks for the wide target
 * whenever the slider is down, whatever the menu says; anything else leaves the menu in charge. A model that
 * cannot do wide (plat_has_wide_mode) ignores it just the same. */
void rd_c3d_force_wide(int on);
/* The same for 2x AA: 1 asks for the oversized targets and the display transfer's 2x1 downscale whatever the
 * menu says; anything else leaves the menu in charge. A target that does not fit in video memory still falls
 * back to the plain size, as it does for the option. */
void rd_c3d_force_aa(int on);

#endif
