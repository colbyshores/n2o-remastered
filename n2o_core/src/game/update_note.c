/* Module 7: the line under the title when there is a newer version of the program (platform.h, plat_update), in the manner of the
 * sibling ports: it runs along the bottom, the button left of the four takes it, and nothing is said while there is nothing to say. */
#include "menu_local.h"
#include "view_local.h"

#include "n2o/game/sound.h"

#include <math.h>
#include <stdio.h>

enum { FAILED_STEPS = 600 };
#define NOTE_Y 223.0f
#define NOTE_HIGH 15.0f

/* True: an update is on its way, and no game may begin: a level would take its memory and break it off. */
bool n2o_update_step(n2o_menu *m, uint16_t pressed)
{
    const n2o_update was = m->update;
    m->update = plat_update();
    if (m->update.state == N2O_UPDATE_FAILED && was.state != N2O_UPDATE_FAILED && !m->update_told)
        m->update_told = FAILED_STEPS;
    else if (m->update_told > 1)
        m->update_told--;
    switch (m->update.state) {
    case N2O_UPDATE_OFFERED:
        if (!(pressed & KEY_MORE))
            return false;
        n2o_sound_menu(SOUND_YES);
        plat_update_do(N2O_UPDATE_INSTALL);
        return true;
    case N2O_UPDATE_LOADING:
        if (pressed & KEY_YES) {
            n2o_sound_menu(SOUND_BACK);
            plat_update_do(N2O_UPDATE_CANCEL);
        }
        return true;
    case N2O_UPDATE_INSTALLING:
        return true;
    case N2O_UPDATE_READY:
        if (pressed & (KEY_YES | KEY_START)) {
            n2o_sound_menu(SOUND_YES);
            n2o_save_write(m, NULL);
            plat_update_do(N2O_UPDATE_RESTART);
            m->ended = 1;
        }
        return true;
    default:
        return false;
    }
}

/* What stands in place of "press % to start"; NULL: that. */
const char *n2o_update_words(const n2o_menu *m)
{
    switch (m->update.state) {
    case N2O_UPDATE_LOADING: return "press % to cancel";
    case N2O_UPDATE_INSTALLING: return "please wait";
    case N2O_UPDATE_READY: return "press % to restart";
    default: return NULL;
    }
}

static float screen_width(void)
{
    int w = 0, h = 0;
    rd_size(&w, &h);
    return h > 0 ? 240.0f * (float)w / (float)h : 400.0f;
}

/* Comes in at the right and leaves at the left, a pixel a step. */
static void running(const menu_ink *ink, const char *text, uint32_t clock)
{
    const float screen = screen_width(), wide = n2o_flat_text_width(text, 1.0f), way = screen + wide;
    const float gone = (float)(clock % (uint32_t)way), x = floorf(160.0f + screen * 0.5f - gone);
    n2o_flat_text(ink->out, text, x + 1.0f, NOTE_Y + 1.0f, 1.0f, (const float[4]){ 0.0f, 0.0f, 0.0f, 1.0f });
    n2o_flat_text(ink->out, text, x, NOTE_Y, 1.0f, (const float[4]){ 1.1f, 1.1f, 0.7f, 1.0f });
}

void n2o_update_build(const n2o_menu *m, const menu_ink *ink)
{
    const n2o_update *u = &m->update;
    const bool told = m->update_told > 1;
    if (u->state == N2O_UPDATE_NONE || (u->state == N2O_UPDATE_FAILED && !told))
        return;
    const float screen = screen_width();
    n2o_ink_fill(ink, -screen * 0.5f, NOTE_Y - 1.0f, screen, NOTE_HIGH + 3.0f, 0x000000, 0.6f);
    if (u->state == N2O_UPDATE_OFFERED)
        running(ink, "Update available - press # to update", m->clock);
    else if (u->state == N2O_UPDATE_FAILED)
        n2o_ink_box(ink, "The update failed. The game is as it was.", 0.0f, NOTE_Y, 0x80C0FF);
    else if (u->state == N2O_UPDATE_READY)
        n2o_ink_box(ink, "Update installed", 0.0f, NOTE_Y, 0x80FF80);
    else {
        n2o_ink_right(ink, u->state == N2O_UPDATE_LOADING ? "Downloading" : "Installing", -12.0f, NOTE_Y, 0x80E0E0);
        n2o_ink_bar(ink, -4.0f, NOTE_Y + 3.0f, u->percent * 31 / 100, 31, true);
    }
}
