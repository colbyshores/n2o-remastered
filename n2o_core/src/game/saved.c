/* Module 7: the pages of saved games, 0x10 and 0x11 of the original, with its words. There they went to the memory card; the
 * list is the original's too, "1.P1-L5-S12300": slot, players, level, score. The first line is the game's own save. */
#include "menu_local.h"

#include "n2o/game/sound.h"

#include <stdio.h>
#include <string.h>

enum { CHOOSING, ASK_NO, ASK_YES, DONE, DONE_STEPS = 50 };

void n2o_saved_keep(n2o_menu *m, const n2o_game *g, int slot)
{
    n2o_saved_game *s = &m->saved[slot];
    *s = (n2o_saved_game){ .used = 1, .level = (uint8_t)(m->next_stage + 1), .players = m->players, .difficulty = g->difficulty };
    for (int who = 0; who < 2; who++) {
        const n2o_player *p = &g->player[who];
        const n2o_tally *t = &g->tally[who];
        s->player[who] = (n2o_saved_player){ .score = t->score, .coins = (uint16_t)t->coins, .lives = t->lives, .stars = t->stars, .ship = p->ship,
            .shields = p->shields, .firewalls = p->firewalls, .ammo = p->ammo, .weapon = p->weapon, .ammo2 = p->ammo2, .weapon2 = p->weapon2 };
    }
}

/* Somebody has to be alive to go on. */
static bool usable(const n2o_saved_game *s) { return s->used && s->level && (s->player[0].lives || (s->player[1].lives && s->players != N2O_ONE_PLAYER)); }

/* The original's 437, 438 and 493. */
static const char *line_of(const n2o_menu *m, int slot, char *out, size_t size)
{
    const n2o_saved_game *s = &m->saved[slot];
    const int32_t best = s->player[1].score > s->player[0].score ? s->player[1].score : s->player[0].score;
    char number[8] = "auto";
    if (slot)
        snprintf(number, sizeof number, "%d", slot);
    if (!usable(s))
        snprintf(out, size, "%s.empty", number);
    else
        snprintf(out, size, "%s.%s-L%d-S%d", number, s->players == N2O_TWO_SPLIT ? "SP2" : s->players == N2O_TWO_SHARED ? "P2" : "P1", s->level, (int)best);
    return out;
}

static bool any(const n2o_menu *m)
{
    for (int i = 0; i < N2O_SAVED_GAMES; i++)
        if (usable(&m->saved[i]))
            return true;
    return false;
}

void n2o_saved_enter(n2o_menu *m)
{
    m->asking = CHOOSING;
    m->row = m->next == N2O_PAGE_SAVE ? 1 : 0;
    for (int i = 1; m->next == N2O_PAGE_SAVE && i < N2O_SAVED_GAMES; i++)       /* an empty place is offered first */
        if (!usable(&m->saved[i])) {
            m->row = (int16_t)i;
            break;
        }
}

static void act(n2o_menu *m, n2o_game *g, int page)
{
    if (page == N2O_PAGE_LOAD) {
        n2o_sound_menu(SOUND_YES);
        n2o_menu_resume(m, g, &m->saved[m->row]);
        return;
    }
    n2o_saved_keep(m, g, m->row);
    n2o_save_write(m, g);
    n2o_sound_menu(SOUND_YES);
    m->asking = DONE;
    m->page_value[0] = DONE_STEPS;
}

void n2o_saved_step(n2o_menu *m, n2o_game *g, int page, const menu_keys *k)
{
    const uint16_t pressed = keys_any(k);
    const int first = page == N2O_PAGE_SAVE ? 1 : 0, lines = N2O_SAVED_GAMES - first;
    const n2o_page back = page == N2O_PAGE_SAVE ? N2O_PAGE_NEXT_LEVEL : N2O_PAGE_MAIN;
    if (m->asking == DONE) {
        if (--m->page_value[0] <= 0 || (pressed & (KEY_YES | KEY_BACK)))
            n2o_menu_go(m, back, 0);
        return;
    }
    if (m->asking) {
        if (pressed & (KEY_LEFT | KEY_RIGHT)) {
            m->asking = m->asking == ASK_YES ? ASK_NO : ASK_YES;
            n2o_sound_menu(SOUND_MOVE);
        } else if ((pressed & KEY_YES) && m->asking == ASK_YES)
            act(m, g, page);
        else if (pressed & (KEY_YES | KEY_BACK)) {
            m->asking = CHOOSING;
            n2o_sound_menu(SOUND_BACK);
        }
        return;
    }
    if (pressed & (KEY_UP | KEY_DOWN)) {
        m->row = (int16_t)(first + (m->row - first + (pressed & KEY_DOWN ? 1 : lines - 1)) % lines);
        n2o_sound_menu(SOUND_MOVE);
    }
    const bool used = usable(&m->saved[m->row]);
    if (pressed & KEY_BACK)
        n2o_menu_go(m, back, SOUND_BACK);
    else if (!(pressed & KEY_YES))
        return;
    else if (page == N2O_PAGE_SAVE && !used)
        act(m, g, page);
    else if (used) {
        m->asking = ASK_YES;
        n2o_sound_menu(SOUND_BACK);
    }
}

void n2o_saved_build(const n2o_menu *m, int page, const menu_ink *ink)
{
    const bool save = page == N2O_PAGE_SAVE;
    const int row = m->row >= 0 && m->row < N2O_SAVED_GAMES ? m->row : 0;       /* a network game's host may say anything */
    char text[48], question[80];
    n2o_ink_heading(ink, save ? "Save game" : n2o_text(125));
    for (int i = save ? 1 : 0; i < N2O_SAVED_GAMES; i++) {
        const bool chosen = i == row;
        n2o_ink_box(ink, line_of(m, i, text, sizeof text), 0.0f, 43.0f + 15.0f * (float)i, chosen ? 0xA0A0A0 : usable(&m->saved[i]) ? 0x50A0A0 : 0x605050);
    }
    line_of(m, row, text, sizeof text);
    if (m->asking == DONE)
        n2o_ink_box(ink, n2o_text(491), 0.0f, 184.0f, 0x20FF20);
    else if (m->asking)
        n2o_ink_box(ink, n2o_text_fill(question, sizeof question, n2o_text((save ? 430 : 441) + (m->asking == ASK_NO)), NULL, text), 0.0f, 184.0f, 0x5050FF);
    else if (!save && !any(m))
        n2o_ink_box(ink, n2o_text(440), 0.0f, 184.0f, 0x5050FF);
    n2o_ink_footer(ink, n2o_text(900), save || usable(&m->saved[row]) ? n2o_text(902) : NULL);
}
