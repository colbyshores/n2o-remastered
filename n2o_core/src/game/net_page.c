/* Module 7, new: the page where two players find each other, and the line over the game when the network has something to
 * say. All of it works with a 3DS's buttons. The network itself is src/net; they meet in m->net (menu.h). */
#include "menu_local.h"

#include "n2o/game/sound.h"

#include <stdio.h>
#include <string.h>

typedef enum { SCREEN_TOP, SCREEN_HOST, SCREEN_FIND, SCREEN_ADDRESS, SCREEN_CALL } net_screen;
enum { TOP_ROWS = 3, DIGITS = 12, REPEAT_FIRST = 18, REPEAT_NEXT = 5, ROW_FIRST = 84, ROW_NEXT = 20, NAME_LIGHT = 0xA0A0A0, NAME_DARK = 0x605050, VALUE = 0x4040C0 };

/* ---------------------------------------------------------------- the address: four numbers of three digits */

static const uint8_t k_place[3] = { 100, 10, 1 };

/* One digit up or down; a number never gets past 255. */
static void digit_turn(n2o_net_menu *p, int by)
{
    uint8_t *part = &p->address[p->digit / 3];
    const int place = k_place[p->digit % 3], digit = *part / place % 10, others = *part - digit * place;
    int now = digit;
    do
        now = (now + by + 10) % 10;
    while (others + now * place > 255);
    *part = (uint8_t)(others + now * place);
}

static void address_step(n2o_menu *m, const menu_keys *k)
{
    n2o_net_menu *p = &m->net;
    const uint16_t pressed = keys_any(k), held = k->held[0] | k->held[1];
    if (pressed & (KEY_LEFT | KEY_RIGHT)) {
        p->digit = (uint8_t)((p->digit + (pressed & KEY_LEFT ? DIGITS - 1 : 1)) % DIGITS);
        n2o_sound_menu(SOUND_MOVE);
    }
    if (pressed & (KEY_UP | KEY_DOWN))
        m->repeat = REPEAT_FIRST;
    else if (!(held & (KEY_UP | KEY_DOWN)) || --m->repeat)
        return;
    else
        m->repeat = REPEAT_NEXT;
    digit_turn(p, held & KEY_DOWN ? -1 : 1);
    n2o_sound_menu(SOUND_CHANGE);
}

static const char *address_text(char *out, size_t size, const uint8_t ip[4])
{
    snprintf(out, size, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    return out;
}

/* ---------------------------------------------------------------- a step */

static void go(n2o_menu *m, net_screen screen, n2o_net_want want)
{
    m->net.screen = (uint8_t)screen;
    m->net.want = (uint8_t)want;
    m->row = 0;
}

static void call(n2o_menu *m)
{
    go(m, SCREEN_CALL, N2O_NET_WANT_JOIN);
    n2o_sound_menu(SOUND_YES);
}

static void rows(n2o_menu *m, uint16_t pressed, int count)
{
    if (m->row >= count)
        m->row = (int16_t)(count - 1);
    if (!(pressed & (KEY_UP | KEY_DOWN)))
        return;
    m->row = (int16_t)((m->row + (pressed & KEY_DOWN ? 1 : count - 1)) % count);
    n2o_sound_menu(SOUND_MOVE);
}

static void type_address(n2o_menu *m)
{
    static const uint8_t none[4] = { 0, 0, 0, 0 };
    if (!memcmp(m->net.address, none, 4))
        memcpy(m->net.address, (const uint8_t[4]){ 192, 168, 1, 1 }, 4);
    m->net.port = 0;
    m->net.digit = 9;
    go(m, SCREEN_ADDRESS, N2O_NET_WANT_NOTHING);
    n2o_sound_menu(SOUND_YES);
}

static void find_step(n2o_menu *m, uint16_t pressed)
{
    n2o_net_menu *p = &m->net;
    rows(m, pressed, p->found_count + 1);
    if (!(pressed & KEY_YES))
        return;
    if (m->row == p->found_count) {
        type_address(m);
        return;
    }
    const n2o_net_found *f = &p->found[m->row];
    if (!f->same || !f->open) {
        n2o_sound_menu(SOUND_BACK);
        return;
    }
    memcpy(p->address, f->ip, 4);
    p->port = f->port;
    call(m);
}

static void top_step(n2o_menu *m, uint16_t pressed)
{
    rows(m, pressed, TOP_ROWS);
    if (pressed)
        m->net.why = N2O_NET_FINE;          /* it was read */
    if (pressed & KEY_BACK)
        n2o_menu_go(m, N2O_PAGE_MAIN, SOUND_BACK);
    if (!(pressed & KEY_YES))
        return;
    if (m->row == 2) {
        type_address(m);
        return;
    }
    n2o_sound_menu(SOUND_YES);
    if (m->row == 0)
        go(m, SCREEN_HOST, N2O_NET_WANT_HOST);
    else
        go(m, SCREEN_FIND, N2O_NET_WANT_SEARCH);
}

void n2o_net_page_step(n2o_menu *m, const menu_keys *k)
{
    n2o_net_menu *p = &m->net;
    const uint16_t pressed = keys_any(k);
    if (m->page_timer == 1)
        go(m, SCREEN_TOP, N2O_NET_WANT_NOTHING);
    /* The network has given up what this screen was for. */
    if ((p->screen == SCREEN_HOST || p->screen == SCREEN_FIND || p->screen == SCREEN_CALL) && p->want == N2O_NET_WANT_NOTHING)
        go(m, SCREEN_TOP, N2O_NET_WANT_NOTHING);
    if (p->screen == SCREEN_TOP) {
        top_step(m, pressed);
        return;
    }
    if (pressed & KEY_BACK) {
        go(m, SCREEN_TOP, N2O_NET_WANT_NOTHING);
        n2o_sound_menu(SOUND_BACK);
        return;
    }
    if (p->screen == SCREEN_FIND)
        find_step(m, pressed);
    else if (p->screen == SCREEN_ADDRESS) {
        if (pressed & KEY_YES)
            call(m);
        else
            address_step(m, k);
    }
}

/* ---------------------------------------------------------------- pictures */

static const char *why_text(int why)
{
    switch (why) {
    case N2O_NET_NO_SOCKET: return "No network here. Is Wi-Fi on?";
    case N2O_NET_NO_ANSWER: return "No answer from that address";
    case N2O_NET_OTHER_VERSION: return "The other N2O is a different version";
    case N2O_NET_OTHER_DATA: return "The other N2O has different levels";
    case N2O_NET_FULL: return "That game has two players already";
    case N2O_NET_LEFT: return "The other player has left";
    case N2O_NET_CUT: return "The connection was lost";
    case N2O_NET_NO_LEVEL: return "A level could not be loaded";
    default: return NULL;
    }
}

static void row_text(const menu_ink *ink, const char *text, int row, bool chosen)
{
    n2o_ink_box(ink, text, 0.0f, (float)(ROW_FIRST + ROW_NEXT * row), chosen ? NAME_LIGHT : NAME_DARK);
}

static void top_build(const n2o_menu *m, const menu_ink *ink)
{
    static const char *const k_row[TOP_ROWS] = { "Host a game", "Find a game", "Type an address" };
    for (int i = 0; i < TOP_ROWS; i++)
        row_text(ink, k_row[i], i, i == m->row);
    if (why_text(m->net.why))
        n2o_ink_box(ink, why_text(m->net.why), 0.0f, 160.0f, 0x4040F0);
    n2o_ink_footer(ink, n2o_text(900), n2o_text(902));
}

static void host_build(const n2o_menu *m, const menu_ink *ink)
{
    char ip[24], text[48];
    if (m->net.state != N2O_NET_HOSTING)
        return;
    if (m->clock & 0x20)
        n2o_ink_box(ink, "Waiting for the other player", 0.0f, 84.0f, NAME_LIGHT);
    if (m->net.own_known) {
        snprintf(text, sizeof text, "Address %s", address_text(ip, sizeof ip, m->net.own));
        n2o_ink_box(ink, text, 0.0f, 116.0f, VALUE);
    }
    n2o_ink_box(ink, "The other player finds it, or types the address", 0.0f, 148.0f, NAME_DARK);
    n2o_ink_footer(ink, n2o_text(900), NULL);
}

static void find_build(const n2o_menu *m, const menu_ink *ink)
{
    const n2o_net_menu *p = &m->net;
    char ip[24], text[64];
    for (int i = 0; i < p->found_count; i++) {
        const n2o_net_found *f = &p->found[i];
        snprintf(text, sizeof text, "%s%s", address_text(ip, sizeof ip, f->ip), !f->same ? " - other version" : !f->open ? " - full" : "");
        row_text(ink, text, i, i == m->row);
    }
    row_text(ink, "Type an address", p->found_count, m->row == p->found_count);
    if (!p->found_count && (m->clock & 0x20))
        n2o_ink_box(ink, "Looking for a game", 0.0f, 130.0f, VALUE);
    n2o_ink_footer(ink, n2o_text(900), n2o_text(902));
}

static void address_build(const n2o_menu *m, const menu_ink *ink)
{
    const n2o_net_menu *p = &m->net;
    enum { DIGIT = 18, GAP = 8 };
    n2o_ink_box(ink, "Address of the host", 0.0f, 72.0f, NAME_LIGHT);
    for (int i = 0; i < DIGITS; i++) {
        const char text[2] = { (char)('0' + p->address[i / 3] / k_place[i % 3] % 10), 0 };
        const float x = (float)(i * DIGIT + i / 3 * GAP - (11 * DIGIT + 3 * GAP) / 2);
        n2o_ink_box(ink, text, x, 112.0f, i == p->digit ? 0xFFFFFF : 0x807070);
        if (i % 3 == 2 && i < DIGITS - 1)
            n2o_ink_box(ink, ".", x + 13.0f, 112.0f, 0x807070);
        if (i == p->digit) {
            n2o_ink_arrow(ink, ARROW_UP, x, 100.0f);
            n2o_ink_arrow(ink, ARROW_DOWN, x, 134.0f);
        }
    }
    n2o_ink_footer(ink, n2o_text(900), n2o_text(902));
}

static void call_build(const n2o_menu *m, const menu_ink *ink)
{
    char ip[24], text[48];
    snprintf(text, sizeof text, "Calling %s", address_text(ip, sizeof ip, m->net.address));
    n2o_ink_box(ink, m->net.state == N2O_NET_PLAYING ? "Connected" : text, 0.0f, 100.0f, NAME_LIGHT);
    n2o_ink_footer(ink, n2o_text(900), NULL);
}

void n2o_net_page_build(const n2o_menu *m, n2o_scene *out)
{
    const menu_ink ink = { out, 1.0f };
    n2o_ink_heading(&ink, "Network game");
    switch (m->net.screen) {
    case SCREEN_HOST: host_build(m, &ink); break;
    case SCREEN_FIND: find_build(m, &ink); break;
    case SCREEN_ADDRESS: address_build(m, &ink); break;
    case SCREEN_CALL: call_build(m, &ink); break;
    default: top_build(m, &ink);
    }
}

void n2o_net_note_build(const n2o_menu *m, n2o_scene *out)
{
    static const char *const k_note[] = { "", "Waiting for the other player", "The connection is weak", "The other player has left", "The connection was lost" };
    const menu_ink ink = { out, 1.0f };
    if (m->net.note >= sizeof k_note / sizeof *k_note)
        return;
    n2o_ink_fill(&ink, -110.0f, 204.0f, 220.0f, 18.0f, 0x000000, 0.6f);
    n2o_ink_box(&ink, k_note[m->net.note], 0.0f, 206.0f, 0x40C0F0);
}
