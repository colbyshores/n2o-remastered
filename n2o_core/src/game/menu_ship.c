/* Module 7: the page where each player takes a ship, 80065394: its shape, its three colours, and its pattern. */
#include "menu_local.h"
#include "view_local.h"

#include "n2o/game/sound.h"

#include <string.h>

typedef enum { TAKE_SHAPE, TAKE_COLOR, TAKE_PATTERN, TAKES } take;               /* 80091394: square goes from one to the next */
enum { PAINT_CHOSEN = 0x80, HELD_LONG = 7, SLIDE = 25, SLIDE_HALF = 13 };
static const uint16_t k_name[N2O_SHIPS] = { 315, 316, 317, 318, 339 };
static const uint8_t k_brake[N2O_SHIPS] = { 60, 76, 53, 38, 76 }, k_turn[N2O_SHIPS] = { 63, 50, 69, 76, 76 };  /* 80090B2C, 80090B34 */

/* What the player painted is his; else the original's own two sets. */
static const uint8_t *paint_now(const n2o_menu *m, int who, uint8_t out[4])
{
    memcpy(out, m->paint[who][3] & PAINT_CHOSEN ? m->paint[who] : n2o_paint_of(who), 4);
    out[3] &= 15;
    return out;
}

/* For the ships that are made from now on: a saved choice counts before anybody has opened this page. */
void n2o_page_ship_paint(const n2o_menu *m)
{
    uint8_t paint[4];
    for (int who = 0; who < 2; who++)
        n2o_paint_choose(who, paint_now(m, who, paint));
}

void n2o_page_ship_enter(n2o_menu *m)
{
    n2o_page_ship_paint(m);
    for (int who = 0; who < 2; who++) {
        m->paint_take[who] = TAKE_SHAPE;
        n2o_paint_ship(who, m->ship[who]);
    }
}

static void ship_change(n2o_menu *m, int who, uint16_t pressed)
{
    int ship = m->ship[who];
    if (pressed & KEY_LEFT)
        ship = ship ? ship - 1 : m->ship_count - 1;
    else if (pressed & KEY_RIGHT)
        ship = ship + 1 < m->ship_count ? ship + 1 : 0;
    else
        return;
    m->ship[who] = (uint8_t)ship;
    m->slide[who] = 0;
    n2o_sound_menu(SOUND_CHANGE);
}

/* A colour goes on changing while the button is held. */
static void paint_change(n2o_menu *m, int who, uint16_t held, uint16_t pressed)
{
    uint8_t paint[4];
    const bool color = m->paint_take[who] == TAKE_COLOR;
    paint_now(m, who, paint);
    if (color && (pressed & (KEY_UP | KEY_DOWN))) {
        m->paint_row[who] = (uint8_t)((m->paint_row[who] + (pressed & KEY_UP ? 1 : 2)) % 3);
        n2o_sound_menu(SOUND_BACK);
        return;
    }
    const uint16_t way = held & (KEY_LEFT | KEY_RIGHT);
    m->paint_held[who] = (uint8_t)(!way || (pressed & way) ? 0 : m->paint_held[who] < HELD_LONG ? m->paint_held[who] + 1 : HELD_LONG);
    if (!(pressed & way) && !(color && way && m->paint_held[who] == HELD_LONG))
        return;
    const int by = way & KEY_LEFT ? 1 : -1, part = color ? m->paint_row[who] : 3;
    paint[part] = (uint8_t)((paint[part] + by) & (color ? 63 : 15));
    n2o_sound_menu(color ? SOUND_MOVE : SOUND_CHANGE);
    memcpy(m->paint[who], paint, 4);
    m->paint[who][3] |= PAINT_CHOSEN;
    n2o_paint_choose(who, paint);
}

/* Two players: each agrees for himself, and the last one opens the next page. Triangle takes it back, then leaves. */
void n2o_page_ship_step(n2o_menu *m, const menu_keys *k)
{
    const bool one = m->page == N2O_PAGE_ONE_PLAYER;
    for (int who = 0; who < (one ? 1 : 2); who++) {
        const uint8_t bit = (uint8_t)(1 << who);
        const bool choosing = one || (m->reading & bit);
        m->slide[who] = (uint8_t)(m->slide[who] < SLIDE ? m->slide[who] + 1 : SLIDE);
        if (choosing && (k->pressed[who] & KEY_MORE)) {
            m->paint_take[who] = (uint8_t)((m->paint_take[who] + 1) % TAKES);
            n2o_sound_menu(SOUND_BACK);
        } else if (choosing && m->paint_take[who] == TAKE_SHAPE)
            ship_change(m, who, k->pressed[who]);
        else if (choosing)
            paint_change(m, who, k->held[who], k->pressed[who]);
        n2o_paint_ship(who, m->ship[who]);
        if (k->pressed[who] & KEY_BACK) {
            if (one || (m->reading & bit)) {
                m->players = N2O_ONE_PLAYER;
                n2o_menu_go(m, N2O_PAGE_MAIN, SOUND_BACK);
                return;
            }
            m->reading |= bit;
            n2o_sound_menu(SOUND_BACK);
        } else if (k->pressed[who] & KEY_YES) {
            if (one || !(m->reading & ~bit & 3)) {
                if (m->net.role == N2O_NET_ALONE)       /* in a network game the second ship is somebody else's */
                    n2o_save_write(m, NULL);
                n2o_menu_go(m, one ? N2O_PAGE_START_LEVEL : N2O_PAGE_START_LEVEL_2, SOUND_YES);
                return;
            }
            m->reading &= (uint8_t)~bit;
            n2o_sound_menu(SOUND_BACK);
        }
    }
    n2o_page_turn(m, (uint16_t)(m->paint_take[0] == TAKE_SHAPE ? keys_any(k) : 0));
}

/* ---------------------------------------------------------------- brake and turn, 800660F8 */

static void down_the_side(const menu_ink *i, const char *text, float x, float y)
{
    float top = y - 8.0f * (float)strlen(text);
    for (; *text; text++, top += 16.0f) {
        const char letter[2] = { *text, 0 };
        const float at = 160.0f + x - n2o_flat_text_width(letter, 1.0f) * 0.5f;
        n2o_flat_text(i->out, letter, at + 1.0f, top + 1.0f, 1.0f, (const float[4]){ 0.0f, 0.0f, 0.0f, 0.5f * i->shown });
        n2o_flat_text(i->out, letter, at, top, 1.0f, (const float[4]){ 0.75f, 0.7f, 0.7f, 0.8f * i->shown });
    }
}

/* A bent glass of 56 x 98 with 75 rows of red in it, which end in a slant. The two sides are pictures of their own. */
static void gauge(const menu_ink *i, const char *name, bool right, float y, int value, float fit)
{
    const float left = (right ? 277.0f - 184.0f + 56.0f : 32.0f - 184.0f) * fit - (right ? 56.0f : 0.0f), light = 0.875f * i->shown;
    const art_part glass = n2o_art_part(right ? 180 : 98, 56.0f, 98.0f, 0.0f, 0.0f, 56.0f, 96.0f);
    n2o_flat_part(i->out, &glass, 160.0f + left, y - 48.0f, 56.0f, 96.0f, (const float[4]){ 1.3f, 1.12f, 1.12f, 0.5f * i->shown }, N2O_BLEND_ALPHA);
    const int over = value - 40, flat = over > 0 ? over - over * 145 / 180 : 0, wide = flat > 0 ? (35 / flat + 1 < 2 ? 2 : 35 / flat + 1) : 36;
    const float red = right ? 283.0f - 277.0f : 15.0f;
    for (int from = 0, high = value > 75 ? 75 : value; from < 36 && high > 0; from += wide, high--) {
        const float w = (float)(from + wide > 36 ? 36 - from : wide), u = right ? 36.0f - (float)from - w : (float)from;
        const art_part part = n2o_art_part(right ? 181 : 99, 36.0f, 76.0f, u, (float)(75 - high), w, (float)high);
        n2o_flat_part(i->out, &part, 160.0f + left + red + u, y - 36.0f + (float)(75 - high), w, (float)high, (const float[4]){ 2.0f * light, 2.0f * light, 2.0f * light, 1.0f }, N2O_BLEND_ADD);
    }
    down_the_side(i, name, right ? left + 62.0f : left - 5.0f, y);
}

/* ---------------------------------------------------------------- the paint shop, 80065A98 */

static void circle_of(const menu_ink *i, uint32_t color, float x, float y)
{
    const float c[4] = { (float)(color & 255) / 128.0f, (float)(color >> 8 & 255) / 128.0f, (float)(color >> 16 & 255) / 128.0f, i->shown };
    const art_part ball = n2o_art_image(123);
    n2o_ink_picture(i, 122, 40.0f, 40.0f, 0.0f, 0.0f, 40.0f, 40.0f, x, y);
    n2o_flat_part(i->out, &ball, 160.0f + x + 3.0f, y + 6.0f, 32.0f, 32.0f, c, N2O_BLEND_ALPHA);
}

static void colors_build(const menu_ink *i, const uint8_t paint[4], int row, float x, float y)
{
    static const uint8_t k_row[3] = { 2, 1, 0 };                                /* the yellow marks on top */
    for (int pass = 0; pass < 2; pass++)                                         /* the wheel lies over the others */
        for (int n = 0; n < 3; n++) {
            const float top = y + 40.0f * (float)n;
            if ((k_row[n] == row) != (pass == 1))
                continue;
            circle_of(i, n2o_paint_color(paint[k_row[n]]), x, top);
            if (!pass)
                continue;
            const art_part ring = n2o_art_image(60);
            n2o_flat_part(i->out, &ring, 160.0f + x - 18.0f, top - 16.0f, 76.0f, 76.0f, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown }, N2O_BLEND_ALPHA);
            for (int k = 0; k < 64; k++) {  /* 80065CF4: all of them, the chosen one at the top */
                const float angle = 2048.0f - 64.0f * (float)(k - (63 - paint[row]));
                n2o_ink_fill(i, x + 20.0f + n2o_fast_sin(angle) * 32.0f - 1.5f, top + 22.0f + n2o_fast_cos(angle) * 32.0f - 1.5f, 3.0f, 3.0f, n2o_paint_color(63 - k), 1.0f);
            }
        }
}

static void pattern_build(const menu_ink *i, int pattern, float x, float y)
{
    n2o_ink_picture(i, 245, 72.0f, 40.0f, 0.0f, 0.0f, 70.0f, 40.0f, x, y);
    const art_part cloth = n2o_art_image(n2o_paint_pattern(pattern));
    n2o_flat_part(i->out, &cloth, 160.0f + x + 18.0f, y + 3.0f, 32.0f, 32.0f, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown }, N2O_BLEND_ALPHA);
}

/* ---------------------------------------------------------------- the page */

static void one_ship(const n2o_menu *m, const menu_ink *i, int who, bool one, float fit)
{
    static const uint16_t k_take[TAKES] = { 470, 471, 472 };
    const float y = one ? 120.0f : who ? 170.0f : 70.0f;                         /* 80065428 */
    const int ship = m->ship[who];
    const bool ready = !one && !(m->reading & 1 << who);
    uint8_t paint[4];
    paint_now(m, who, paint);
    n2o_ink_big(i, n2o_text(k_name[ship]), 0.0f, one ? 184.0f : who ? 190.0f : 14.0f, who ? 7 : 1);
    if (m->paint_take[who] == TAKE_SHAPE || ready) {
        gauge(i, n2o_text(140), false, y, k_brake[ship], fit);
        gauge(i, n2o_text(141), true, y, k_turn[ship], fit);
    } else if (m->paint_take[who] == TAKE_COLOR)
        colors_build(i, paint, m->paint_row[who], (316.0f - 184.0f) * fit - 20.0f, y - 60.0f);
    else
        pattern_build(i, paint[3], (315.0f - 184.0f) * fit - 35.0f, y - 10.0f);
    if (i->shown > 0.5f) {                  /* models do not fade; a new ship comes in from the side */
        const float away = m->slide[who] < SLIDE_HALF ? 1024.0f * (1.0f - (float)m->slide[who] / (float)SLIDE_HALF) : 0.0f;
        const uint32_t turned = who ? ~m->clock : m->clock;
        n2o_flat_ship(i->out, who, ship, m->turn_right ? -away : away, y, (float)(turned * 25u & 4095u), m->clock);
    }
    if (ready)
        n2o_ink_box(i, n2o_text(416), 0.0f, y - 8.0f, who ? 0xFF5050 : 0x5050FF);
    else if (one) {
        n2o_ink_box(i, n2o_text(319), 0.0f, 40.0f, 0x5050FF);
        n2o_ink_box(i, n2o_text(k_take[m->paint_take[who] % TAKES]), 0.0f, 60.0f, 0xA0A0A0);
    } else
        n2o_ink_box(i, n2o_text(k_take[m->paint_take[who] % TAKES]), 0.0f, who ? 126.0f : 100.0f, who ? 0xC08080 : 0x8080C0);
}

void n2o_page_ship_build(const n2o_menu *m, int page, const menu_ink *i)
{
    const bool one = page == N2O_PAGE_ONE_PLAYER;
    const float fit = n2o_ink_fit();
    n2o_ink_footer(i, n2o_text(900), n2o_text(902));
    for (int who = 0; who < (one ? 1 : 2); who++)
        one_ship(m, i, who, one, fit);
}
