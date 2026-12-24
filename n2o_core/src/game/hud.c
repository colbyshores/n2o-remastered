/* Module 6: the instruments (800292E4, 80029ED0, 8002B884, 80044F14) and the messages in big letters.
 * Positions are the original's on its 368 lines wide picture. The flat screen here is 320 wide, more on a wide display:
 * what stood at the left stays as far from the left edge, the same at the right, and the middle stays the middle. */
#include "menu_local.h"
#include "view_local.h"

#include <stdio.h>
#include <string.h>

#define WHITE 1.0f, 1.0f, 1.0f, 1.0f

typedef struct { n2o_scene *out; float edge, drop; } board;                      /* edge: how far the display goes on beyond 0; drop: everything this much lower */

static float widest(void)
{
    int w = 0, h = 0;
    rd_size(&w, &h);
    return h > 0 ? n2o_clamp(((float)w * 240.0f / (float)h - 320.0f) * 0.5f, 0.0f, 54.0f) : 0.0f;
}
static float left(const board *b, float x) { return x - b->edge; }
static float right(const board *b, float x) { return x - 48.0f + b->edge; }      /* x counted on 368 */
static float middle(float x) { return x - 24.0f; }

/* A piece of a picture at its original size. Colours as the original's: 0-255, 128 = unchanged. */
static void piece(const board *b, int image, float iw, float ih, float u, float v, float w, float h, float x, float y, uint32_t color, int blend)
{
    const art_part part = n2o_art_part(image, iw, ih, u, v, w, h);
    const float c[4] = { (float)(color & 255) / 128.0f, (float)(color >> 8 & 255) / 128.0f, (float)(color >> 16 & 255) / 128.0f, 1.0f };
    n2o_flat_part(b->out, &part, x, y + b->drop, w, h, c, blend);
}
static void sign(const board *b, float u, float v, float w, float h, float x, float y, uint32_t color)       /* of the page of signs, 113 */
{
    piece(b, 113, 128.0f, 128.0f, u, v, w, h, x, y, color, N2O_BLEND_ALPHA);
}

/* ---------------------------------------------------------------- score, stars, coins, lives */

static int digits_of(int32_t v, int count, char *out)
{
    for (int i = count - 1; i >= 0; i--, v /= 10)
        out[i] = (char)(v % 10);
    return count;
}

/* One player's block. The second one's is a mirror image, except for the numbers. */
static void draw_tally(const board *b, const n2o_tally *t, float x0, bool mirrored, float spin, bool shadow)
{
    static const uint32_t k_cycle[8] = { 0x000080, 0x008080, 0x008000, 0x808000, 0x808080, 0x800000, 0x800080, 0x808080 };      /* 8008E970 */
    char d[8];
    const float x = x0 + (shadow ? 2.0f : 0.0f), y = shadow ? 18.0f : 16.0f;
    const uint32_t white = shadow ? 0 : 0x808080, gold = shadow ? 0 : 0x208080, gray = shadow ? 0 : 0x606060;
    digits_of(t->score, 7, d);
    for (int i = 0; i < 7; i++)
        sign(b, (float)d[i] * 8.0f, 0.0f, 8.0f, 16.0f, x + 9.0f * (float)i, y, white);
    for (int i = 0; i < t->stars && i < 13; i++) {
        const uint32_t color = shadow ? 0 : t->stars > 4 ? k_cycle[((int)spin + i) & 7] : 0x000080;
        sign(b, 120.0f, 29.0f, 7.0f, 8.0f, mirrored ? x - 8.0f - 8.0f * (float)i : x + 63.0f + 8.0f * (float)i, y + 7.0f, color);
    }
    digits_of(t->coins, 3, d);
    sign(b, 92.0f, 28.0f, 13.0f, 15.0f, mirrored ? x + 51.0f : x, y + 16.0f, gold);
    for (int i = 0; i < 3; i++)
        sign(b, (float)d[i] * 8.0f, 0.0f, 8.0f, 16.0f, x + (mirrored ? 24.0f : 14.0f) + 9.0f * (float)i, y + 16.0f, gold);
    const int spare = t->lives > 1 ? t->lives - 1 : 0;
    for (int i = 0; i < (spare > 6 ? 1 : spare); i++)
        sign(b, 80.0f, 28.0f, 12.0f, 14.0f, mirrored ? x + 49.0f - 14.0f * (float)i : x + 14.0f * (float)i, y + 32.0f, gray);
    if (spare > 6) {
        const int count = digits_of(spare, spare > 9 ? 2 : 1, d);
        for (int i = 0; i < count; i++)
            sign(b, (float)d[i] * 8.0f, 0.0f, 8.0f, 16.0f, (mirrored ? x + 46.0f - 9.0f * (float)count : x + 14.0f) + 9.0f * (float)i, y + 32.0f, gray);
    }
}

static void draw_scores(const board *b, const n2o_game *g)
{
    const float spin = (float)g->clock * 5.0f / 32.0f;
    const bool two = g->players != N2O_ONE_PLAYER;
    for (int shadow = 1; shadow >= 0; shadow--) {
        draw_tally(b, &g->tally[0], left(b, 24.0f), false, spin, shadow != 0);
        if (two)
            draw_tally(b, &g->tally[1], right(b, 288.0f), true, spin, shadow != 0);
    }
    char d[8];
    const int32_t best = g->tally[0].score > g->hi_score ? g->tally[0].score : g->hi_score;
    const uint32_t beat = best > g->hi_score || !best ? n2o_gray(80.0f + 24.0f * n2o_fast_sin((float)g->clock * 128.0f)) : 0x505050;
    sign(b, 76.0f, 22.0f, 51.0f, 6.0f, middle(135.0f), 13.0f, 0xA0A0A0);
    digits_of(best > g->tally[1].score ? best : g->tally[1].score, 7, d);
    for (int i = 0; i < 7; i++)
        sign(b, 64.0f + 6.0f * (float)d[i], 56.0f, 6.0f, 8.0f, middle(191.0f + 6.0f * (float)i), 12.0f, beat);
}

/* ---------------------------------------------------------------- eggs, the boss's strength, the drills */

static const char *words(int number, const char *fallback)
{
    const char *t = n2o_text(number);
    return t && *t ? t : fallback;
}

static void centred(const board *b, const char *text, float x, float y, const float color[4])
{
    n2o_flat_text(b->out, text, x - n2o_flat_text_width(text, 1.0f) * 0.5f, y, 1.0f, color);
}

static void draw_eggs(const board *b, const n2o_game *g)
{
    int left_over = g->eggs_left, total = g->eggs_total;
    uint32_t color = 0xA02870;
    if (g->boss_active) {
        total = g->boss_health;
        left_over = total - g->boss_damage;
        color = 0x000080;
    }
    left_over = left_over < 0 ? 0 : left_over;
    const float c = 160.0f;
    for (int i = 0; i < total && i < 120; i += 2) {                              /* outward from the number, one mark an egg */
        const float x = 3.0f * (float)(i / 2);
        const uint32_t past = 0x501438;
        piece(b, 97, 32.0f, 22.0f, 6.0f, 0.0f, 4.0f, 5.0f, c + 9.0f + x, 21.0f, i < left_over ? color : past & 0x3F3F3F, N2O_BLEND_ALPHA);
        piece(b, 97, 32.0f, 22.0f, 0.0f, 0.0f, 4.0f, 5.0f, c - 12.0f - x, 21.0f, i + 1 < left_over ? color : past & 0x3F3F3F, N2O_BLEND_ALPHA);
    }
    piece(b, 97, 32.0f, 22.0f, 12.0f, 0.0f, 17.0f, 7.0f, c - 8.0f, 19.0f, 0x808080, N2O_BLEND_ALPHA);
    const int tens = left_over / 10, ones = left_over % 10;
    if (tens)
        piece(b, 97, 32.0f, 22.0f, (float)(tens & 3) * 8.0f, 7.0f + 5.0f * (float)(tens >> 2), 5.0f, 5.0f, c - 5.0f, 20.0f, 0x808080, N2O_BLEND_ALPHA);
    piece(b, 97, 32.0f, 22.0f, (float)(ones & 3) * 8.0f, 7.0f + 5.0f * (float)(ones >> 2), 5.0f, 5.0f, c + 1.0f, 20.0f, 0x808080, N2O_BLEND_ALPHA);
    if (g->allow_drills && !g->drills_on) {                                     /* 800292E4: in a bonus stage too */
        char text[24];
        snprintf(text, sizeof text, "%d", (int)(g->drill_timer >> 6));
        centred(b, g->drill_timer >> 6 ? text : words(172, "Driller time..."), c, 28.0f, (const float[4]){ 1.0f, 0.1f, 0.1f, 1.0f });
    }
}

/* ---------------------------------------------------------------- weapons */

/* What the view remembers about the chain, because the state only says that it changed. */
static struct { uint16_t shown; uint8_t age; } chain[2];
/* 346, 340: the dials come up from below when play begins, 4 lines a step, the scores from above while the ship flies in, 2 a step. */
enum { DIAL_HIDDEN = 58, SCORES_HIDDEN = 62 };
static int play_age;                        /* steps since play began, as far as it matters */

static int insect_model(int type)           /* the small models of 8002B884 */
{
    switch (type) {
    case 0x09: return 0x2C; case 0x0A: return 0x2D; case 0x0B: return 0x2E; case 0x0C: return 0x2F; case 0x0F: case 0x37: return 0x35;
    case 0x10: return 0x5A; case 0x11: return 0x5F; case 0x12: return 0x53; case 0x13: return 0x68; case 0x14: return 0x47;
    case 0x16: return 0x5E; case 0x17: return 0x77; case 0x18: return 0x19; case 0x19: return 0x30; case 0x1B: case 0x1C: return 0x6C;
    case 0x26: return 0x57; case 0x2B: return 0x6E; case 0x2D: return 0x6F; case 0x2E: case 0x2F: return 0x7C;
    default: return 0;
    }
}

/* A picture with how many there are. Returns its width. */
static float stock_width(int count) { return count > 9 ? 28.0f : count > 1 ? 21.0f : 17.0f; }
static float draw_stock(const board *b, int image, int count, float x, float y, bool mirrored, uint32_t color)
{
    const float w = stock_width(count);
    if (mirrored)
        x -= w;
    piece(b, image, 16.0f, 16.0f, 0.0f, 0.0f, 16.0f, 16.0f, x, y, color, N2O_BLEND_ALPHA);
    if (count > 9) {
        piece(b, 242, 80.0f, 10.0f, (float)(count / 10 > 9 ? 9 : count / 10) * 8.0f, 0.0f, 8.0f, 10.0f, x + 10.0f, y + 1.0f, color, N2O_BLEND_ALPHA);
        piece(b, 242, 80.0f, 10.0f, (float)(count % 10) * 8.0f, 0.0f, 8.0f, 10.0f, x + 17.0f, y + 1.0f, color, N2O_BLEND_ALPHA);
    } else if (count > 1)
        piece(b, 242, 80.0f, 10.0f, (float)count * 8.0f, 0.0f, 8.0f, 10.0f, x + 10.0f, y + 1.0f, color, N2O_BLEND_ALPHA);
    return mirrored ? -w : w;
}

/* The lamps of the brake: how far the ship has fallen behind, in five pieces of picture 19 round the dial. */
static void draw_brake(const board *b, const n2o_player *p, float x, float y, bool mirrored)
{
    typedef struct { uint8_t x, y, w, h, u, v; } lamp;
    static const lamp k_left[5] = { { 11, 52, 13, 8, 16, 16 }, { 5, 38, 7, 15, 30, 0 }, { 5, 25, 11, 13, 18, 0 }, { 10, 14, 14, 12, 0, 15 }, { 23, 5, 18, 14, 0, 0 } };
    static const lamp k_right[5] = { { 30, 52, 13, 8, 8, 43 }, { 44, 38, 7, 15, 0, 27 }, { 38, 25, 11, 13, 8, 27 }, { 30, 14, 14, 12, 22, 42 }, { 13, 5, 18, 14, 20, 27 } };
    if (!p->brake_lag || p->brake_limit <= 0)
        return;
    int amount = p->brake_lag * 40 / p->brake_limit;
    amount = amount < 1 ? 1 : amount > 39 ? 39 : amount;
    const lamp *k = mirrored ? k_right : k_left;
    for (int i = 0; i <= amount >> 3; i++) {
        const float own = i < amount >> 3 ? 7.0f : (float)(amount & 7);
        piece(b, 19, 40.0f, 54.0f, (float)k[i].u, (float)k[i].v, (float)k[i].w, (float)k[i].h, x + (float)k[i].x, y + (float)k[i].y,
              n2o_rgb(64.0f + 25.0f * own, 64.0f - 4.0f * own, 64.0f - 4.0f * own), N2O_BLEND_ALPHA);
    }
}

/* The shield runs out as a spiral of light round the dial. */
static void draw_shield_time(const board *b, const n2o_player *p, float cx, float cy, float clock)
{
    if (p->shield_time <= 0)
        return;
    const int count = (p->shield_time >> 6) + 2 > 17 ? 17 : (p->shield_time >> 6) + 2;
    float turn = clock * -128.0f, r = 12.0f, x = cx + n2o_fast_sin(turn) * r, y = cy + n2o_fast_cos(turn) * r;
    for (int i = 0; i < count; i++) {
        turn += 240.0f;
        r += 1.0f;
        const float nx = cx + n2o_fast_sin(turn) * r, ny = cy + n2o_fast_cos(turn) * r, by = 1.0f - (float)i * 0.03f;
        n2o_flat_line(b->out, x, y, nx, ny, (const float[4]){ 0.1f * (float)i * 0.5f, by, by, 1.0f });
        x = nx;
        y = ny;
    }
}

static void draw_dial(const board *b, const n2o_game *g, int who)
{
    static const uint8_t k_weapon[9] = { 186, 188, 184, 185, 183, 187, 189, 190, 190 };                    /* 8008FF0C */
    const n2o_player *p = &g->player[who];
    const bool mirrored = who == 1;
    const float x = mirrored ? right(b, 304.0f) : left(b, 8.0f), y = 162.0f;
    const float cx = mirrored ? right(b, 328.0f) : left(b, 40.0f), cy = 199.0f;

    /* the tray grows with what lies on it */
    float tray = 12.0f;
    tray += p->firewalls ? stock_width(p->firewalls) : 0.0f;
    tray += p->shields ? stock_width(p->shields) : 0.0f;
    tray += p->ammo ? stock_width(p->ammo) : 0.0f;
    tray += p->ammo2 ? stock_width(p->ammo2) : 0.0f;
    tray = n2o_clamp(tray, 27.0f, 128.0f);
    if (mirrored)
        piece(b, 128, 128.0f, 25.0f, 0.0f, 0.0f, tray, 25.0f, x + 9.0f - tray, y + 35.0f, 0x808080, N2O_BLEND_ALPHA);
    else
        piece(b, 127, 128.0f, 25.0f, 128.0f - tray, 0.0f, tray, 25.0f, x + 46.0f, y + 35.0f, 0x808080, N2O_BLEND_ALPHA);
    /* its glass is light on what lies behind it */
    piece(b, mirrored ? 126 : 125, 36.0f, 31.0f, 0.0f, 0.0f, 34.0f, 31.0f, x + (mirrored ? 7.0f : 14.0f), y + 22.0f, 0x808080, N2O_BLEND_ADD);
    piece(b, mirrored ? 130 : 129, 56.0f, 64.0f, 0.0f, 0.0f, 54.0f, 64.0f, x, y, 0x808080, N2O_BLEND_ALPHA);
    draw_brake(b, p, x, y, mirrored);

    float at = x + (mirrored ? 7.0f : 52.0f);
    if (p->firewalls)
        at += draw_stock(b, 179, p->firewalls, at, y + 39.0f, mirrored, 0x808080);
    if (p->shields)
        at += draw_stock(b, 191, p->shields, at, y + 39.0f, mirrored, 0x808080);
    if (p->ammo)
        at += draw_stock(b, k_weapon[p->weapon < 9 ? p->weapon : 0], p->ammo, at, y + 39.0f, mirrored, 0x808080);
    if (p->ammo2)
        draw_stock(b, k_weapon[p->weapon2 < 9 ? p->weapon2 : 0], p->ammo2, at, y + 39.0f, mirrored, 0x303030);
    draw_shield_time(b, p, cx, cy, (float)g->clock);

    if (g->bonus) {                         /* 8002B884: its speed, on a small counter of light without noughts in front */
        char d[8];
        bool any = false;
        const float ox = x + (mirrored ? 7.0f : 14.0f);
        piece(b, 225, 32.0f, 32.0f, 0.0f, 0.0f, 32.0f, 32.0f, ox, y + 22.0f, 0x808080, N2O_BLEND_ADD);
        digits_of((g->advance[who] * 6 / 5) % 10000, 4, d);
        for (int i = 0; i < 4; i++)
            if ((any |= d[i] || i == 3))
                piece(b, 226, 48.0f, 7.0f, (float)d[i] * 4.0f, 0.0f, 4.0f, 7.0f, ox + 7.0f + 5.0f * (float)i, y + 35.0f, 0x808080, N2O_BLEND_ALPHA);
        return;
    }
    const int count = g->chain_show[who] >> 8, model = insect_model(g->chain_type[who]);
    if (chain[who].age && chain[who].age < 17) {
        /* 8002B884, 48B3: picture 22 is 15 rings one in another, and each step it is drawn with the next palette of picture 23: a
         * ring that runs outward with a tail, white, yellow, red. Half as bright as the palette. */
        static const uint32_t k_tail[6] = { 0x7C7C7C, 0x2C6C68, 0x284458, 0x201C48, 0x101024, 0x000000 };
        for (int i = 0; i < 5; i++) {
            const float head = (float)chain[who].age - 1.8f * (float)i, tail = head - 1.8f;
            if (head > 0.0f)
                n2o_flat_ring(b->out, cx, cy, 1.52f * (tail > 0.0f ? tail : 0.0f), 1.52f * (head < 15.5f ? head : 15.5f), k_tail[i + 1], k_tail[i]);
        }
    } else if (count > 1) {
        char text[8];
        const float gray = 0.55f + 0.45f * n2o_fast_sin((float)g->clock * 128.0f);
        snprintf(text, sizeof text, "X%d", count);
        centred(b, text, cx - 1.0f, 203.0f, (const float[4]){ gray, gray, gray, 1.0f });
    }
    if (model && b->drop <= 0.0f)
        n2o_flat_tumbling(b->out, model, cx, cy, (float)g->clock);
}

/* Buttons that are not ready glow while they cool down. */
static void draw_cooldowns(const board *b, const n2o_game *g, int who)
{
    typedef struct { int16_t x, y; uint8_t image, which; } lamp;
    static const lamp k_lamp[3] = { { 32, 80, 44, N2O_COOL_FIREWALL }, { 48, 96, 46, N2O_COOL_LASER }, { 64, 80, 47, N2O_COOL_SPECIAL } };  /* 8008EAF0 */
    for (int i = 0; i < 3; i++) {
        const int left_over = g->player[who].cooldown[k_lamp[i].which];
        if (!left_over)
            continue;
        const float gray = (float)(left_over + 1 > 31 ? 31 : left_over + 1) * 8.0f, x = (float)k_lamp[i].x;
        piece(b, k_lamp[i].image, 16.0f, 16.0f, 0.0f, 0.0f, 16.0f, 16.0f, who ? right(b, 352.0f - x) : left(b, x), (float)k_lamp[i].y, n2o_gray(gray), N2O_BLEND_ADD);
    }
}

/* 80044F14: between the two views a strip shows the whole tube, both ships and the eggs. */
static void draw_map(const board *b, const n2o_game *g)
{
    static const float k_back[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    const float one = (320.0f + 2.0f * b->edge) / 512.0f;                        /* a pixel of the original's wide screen */
    n2o_flat_part(b->out, &(art_part){ 0 }, 160.0f - 3.0f * one, 52.0f, 5.0f * one, 168.0f, k_back, N2O_BLEND_ALPHA);
    for (int i = N2O_OBJECTS - 1; i >= 0; i--) {
        const n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o) || !(o->type == N2O_T_SHIP1 || o->type == N2O_T_SHIP2 || o->type == N2O_T_EGG) || g->tube_length <= 0)
            continue;
        const float y = 54.0f + (float)(g->tube_length - o->z) * 160.0f / (float)g->tube_length;
        static const float k_color[3][4] = { { 1.0f, 1.0f, 0.0f, 1.0f }, { 0.5f, 0.5f, 1.0f, 1.0f }, { 0.125f, 0.125f, 0.25f, 1.0f } };
        n2o_flat_part(b->out, &(art_part){ 0 }, 160.0f - 2.0f * one, y, 3.0f * one, 2.0f, k_color[o->type == N2O_T_SHIP1 ? 0 : o->type == N2O_T_SHIP2 ? 1 : 2], N2O_BLEND_ALPHA);
    }
}

/* ---------------------------------------------------------------- all of it */

static void cover(const board *b, float r, float g, float blue, float alpha)
{
    if (alpha > 0.0f)
        n2o_flat_part(b->out, &(art_part){ 0 }, -60.0f, 0.0f, 440.0f, 240.0f, (const float[4]){ r, g, blue, alpha > 1.0f ? 1.0f : alpha }, N2O_BLEND_ALPHA);
}

/* 8006A8CC, 8005F5E4: the page before the level goes on while the ship flies in. Its words slide out to the right from the
 * middle of the flight on, and so does the insect. */
static void draw_entry(const n2o_game *g, n2o_scene *out)
{
    const menu_ink ink = { out, 1.0f };
    const float entry = (float)g->entry, aside = entry > 256.0f ? (entry - 256.0f) * 4.0f : 0.0f;
    draw_scores(&(board){ out, widest(), n2o_clamp(0.4f * entry - (float)SCORES_HIDDEN, -(float)SCORES_HIDDEN, 0.0f) }, g);
    if (g->bonus) {                         /* 8006B0AC */
        if (aside < 400.0f)
            n2o_ink_level(&ink, words(487, "Bonus stage"), NULL, g->stage % 15, 0.0f, aside, -40.0f, g->clock * 5);
        return;
    }
    if (g->split || g->options.tutorial)
        return;
    if (g->entry < 300)
        n2o_ink_insect(out, g->stage % 15, 1280.0f, entry, g->clock * 5);
    if (aside < 400.0f)
        n2o_ink_level_name(&ink, g->stage, 0.0f, aside, g->clock * 5);
}

void n2o_hud_build(const n2o_game *now, n2o_scene *out)
{
    board b = { out, widest(), 0.0f };
    const bool flying = now->state == N2O_STATE_PLAY || now->state == N2O_STATE_FADE;
    cover(&b, 1.0f, 1.0f, 0.95f, n2o_glare(1.0f));
    cover(&b, 1.0f, 1.0f, 1.0f, now->flash == 2 ? 0.3f : now->flash == 1 ? 0.5f : 0.0f);      /* one step of white, softened */
    if (flying && !now->autopilot) {
        if (now->split)
            draw_map(&b, now);
        for (int who = 0; who < (now->players == N2O_ONE_PLAYER ? 1 : 2); who++) {
            b.drop = play_age * 4 < DIAL_HIDDEN ? (float)(DIAL_HIDDEN - 4 * play_age) : 0.0f;
            draw_dial(&b, now, who);
            b.drop = 0.0f;
            draw_cooldowns(&b, now, who);
        }
        draw_eggs(&b, now);
        draw_scores(&b, now);
    }
    if (now->state == N2O_STATE_MENU && now->entry)
        draw_entry(now, out);
    if ((now->pause_flags & N2O_PAUSE_PAUSED) && !(now->pause_flags & (N2O_PAUSE_QUIT | N2O_PAUSE_OPTIONS))) {
        static uint32_t blink;
        if (blink++ & 0x20)
            centred(&b, words(102, "Paused"), 160.0f, 48.0f, (const float[4]){ 1.0f, 0.15f, 0.15f, 1.0f });
    }
    if (now->state == N2O_STATE_FADE)
        cover(&b, 1.0f, 1.0f, 1.0f, (float)now->fade / 128.0f);
}

/* ---------------------------------------------------------------- messages: words that fly toward the player, 8003C390 */

enum { WORDS = 12, WORD_LETTERS = 15, DOT = 241 };
static struct { char text[WORD_LETTERS + 1]; uint8_t who; bool used; float z[2]; } word[WORDS];

void n2o_popups_reset(void)
{
    memset(word, 0, sizeof word);
    memset(chain, 0, sizeof chain);
    play_age = 0;
}

static void add_word(const char *text, size_t length, int who, float z)
{
    int slot = 0;
    for (int i = 0; i < WORDS; i++) {
        if (!word[i].used) {
            slot = i;
            break;
        }
        if (word[i].z[1] < word[slot].z[1])
            slot = i;
    }
    length = length > WORD_LETTERS ? WORD_LETTERS : length;
    memcpy(word[slot].text, text, length);
    word[slot].text[length] = 0;
    word[slot].who = (uint8_t)who;
    word[slot].used = true;
    word[slot].z[0] = word[slot].z[1] = z;
}

static const char *message_of(int popup, bool bonus)
{
    switch (popup) {
    case N2O_POPUP_OFFSPRING: return words(116, "Wasp bonus %d");
    case N2O_POPUP_COCOON: return words(151, "Cocoon bonus %d");
    case N2O_POPUP_SCORPION: return words(110, "Scorpion bonus %d");
    case N2O_POPUP_ANTS: return words(167, "Ant bonus %d");
    case N2O_POPUP_CATERPILLAR: return words(168, "Cat bonus %d");
    case N2O_POPUP_WEB: return words(176, "Web bonus %d");
    case N2O_POPUP_LEVEL: return bonus ? words(492, "Bonus stage %d") : words(112, "Entering level %d");       /* 8003C544 */
    case N2O_POPUP_LIFE: return words(113, "Player%d extra life");
    case N2O_POPUP_BOSS: return words(490, "Beware - of - BOSS");
    case N2O_POPUP_CRASH: return words(111, "Game over man");
    default: return "%d";
    }
}

/* Texts come from the disc's language file, so only a plain %d is filled in, by hand. */
static void fill_in(const char *format, int32_t number, char *out, size_t size)
{
    size_t n = 0;
    for (; *format && n + 1 < size; format++) {
        if (format[0] == '%' && format[1] == 'd') {
            const int written = snprintf(out + n, size - n, "%d", (int)number);
            n += written > 0 && (size_t)written < size - n ? (size_t)written : 0;
            format++;
        } else
            out[n++] = *format;
    }
    out[n] = 0;
}

void n2o_popup_begin(const n2o_game *g, const n2o_event *e)
{
    char text[64];
    const int view = g->split && e->who == 1 ? 1 : 0;
    fill_in(message_of(e->a, g->bonus != 0), e->b, text, sizeof text);
    float z = (float)g->camera[view].z + (float)e->z;
    for (const char *p = text; *p;) {
        const char *end = strchr(p, ' ');
        const size_t length = end ? (size_t)(end - p) : strlen(p);
        if (length) {
            add_word(p, length, e->who, z);
            z += 2048.0f;
        }
        p += length + (end != NULL);
    }
}

void n2o_popups_step(void)
{
    for (int i = 0; i < WORDS; i++) {
        word[i].z[0] = word[i].z[1];
        word[i].z[1] -= 50.0f;
    }
    for (int i = 0; i < 2; i++)
        chain[i].age += chain[i].age && chain[i].age < 17;
}

void n2o_chain_seen(const n2o_game *g)
{
    play_age = g->state == N2O_STATE_MENU ? 0 : play_age < DIAL_HIDDEN ? play_age + 1 : play_age;
    for (int i = 0; i < 2; i++)
        if (chain[i].shown != g->chain_show[i]) {
            chain[i].shown = g->chain_show[i];
            chain[i].age = (g->chain_show[i] & 255) != 0;
        }
}

/* 8005119C: every dot of the letters is a soft point of three pixels, however far away the word is; a letter is 8 dots
 * wide, 14 high, and the next begins 10 further on. Added to what is behind, so that far away, where they lie over each
 * other, the word is brightest. One letter costs up to 90 points of light, 4 vertices each, and a word no more than one draw. */
static void draw_dots(view_ctx *c, const char *text, n2o_vec3 middle, float depth, uint32_t color)
{
    const uint8_t *const letters = n2o_the_art.letters, *const letter_of = n2o_the_art.letter_of;
    const art_part part = n2o_art_part(DOT, 4.0f, 4.0f, 0.0f, 0.0f, 3.0f, 3.0f);
    const float pixel = depth / c->h, cell = 81920.0f / 14.0f / c->h, wide = 3.0f * pixel;
    const n2o_vec3 right = n2o_scale(c->right, cell), down = n2o_scale(c->up, -cell), across = n2o_scale(c->right, wide), high = n2o_scale(c->up, -wide);
    int count = 0;
    for (const char *p = text; *p; p++)
        count += letter_of[(uint8_t)*p] != 0;
    n2o_vec3 corner = n2o_sub(n2o_sub(middle, n2o_scale(right, 5.0f * (float)count)), n2o_scale(down, 7.0f));
    for (; *text; text++) {
        const int n = letter_of[(uint8_t)*text] - 1;
        if (n < 0 || n > 63)
            continue;
        const uint8_t *row = letters + n + (n & 32 ? 448 : 0);
        int dots = 0;
        for (int y = 0; y < 14; y++)
            dots += __builtin_popcount(row[32 * y]);
        n2o_vertex *v = dots ? n2o_shape_quads(dots, part.texture, N2O_BLEND_ADD) : NULL;
        n2o_vec3 line = corner;
        for (int y = 0; v && y < 14; y++, line = n2o_add(line, down)) {
            n2o_vec3 at = line;
            for (uint32_t bits = row[32 * y]; bits; bits = bits << 1 & 255u, at = n2o_add(at, right)) {
                if (!(bits & 128u))
                    continue;
                const n2o_vec3 low = n2o_add(at, high);
                const float p[4][3] = { { at.x, at.y, at.z }, { at.x + across.x, at.y + across.y, at.z + across.z },
                                        { low.x, low.y, low.z }, { low.x + across.x, low.y + across.y, low.z + across.z } };
                for (int k = 0; k < 4; k++, v++)
                    *v = (n2o_vertex){ { p[k][0], p[k][1], p[k][2] }, { k & 1 ? part.u1 : part.u0, k & 2 ? part.v1 : part.v0 },
                                       { (uint8_t)color, (uint8_t)(color >> 8), (uint8_t)(color >> 16), 128 }, { 0, 0, 0, 0 } };
            }
        }
        corner = n2o_add(corner, n2o_scale(right, 10.0f));
    }
}

void n2o_draw_popups(view_ctx *c)
{
    const float lap = (float)c->now->tube_length;
    for (int i = 0; i < WORDS; i++) {
        if (!word[i].used || (c->now->split && word[i].who < 2 && word[i].who != c->view))
            continue;
        float z = n2o_lerp(word[i].z[0], word[i].z[1], c->t);
        while (z - c->cam_z > lap * 0.5f)
            z -= lap;
        const float ahead = z - c->cam_z;
        if (ahead < 0.0f) {
            word[i].used = false;
            continue;
        }
        const n2o_vec3 middle_of = n2o_ctx_path(c, z).pos;
        const float depth = n2o_ctx_depth(c, middle_of), size = 256.0f / 14.0f;
        if (depth < 64.0f || depth > VIEW_FAR)
            continue;
        n2o_light_ring(z / 512.0f - 0.5f, word[i].who == 1 ? 0.0f : 25.0f, 25.0f, word[i].who == 0 ? 0.0f : 25.0f);         /* 80036C30: on the wall round it */
        const float bright = n2o_clamp(350.0f - depth / 32.0f, 20.0f, 255.0f) * (n2o_the_art.letters ? 0.25f : 0.4f);
        const uint32_t color = word[i].who == 0 ? n2o_rgb(bright, bright, 0.0f) : word[i].who == 1 ? n2o_rgb(0.0f, bright, bright) : n2o_gray(bright);
        if (n2o_the_art.letters) {
            draw_dots(c, word[i].text, middle_of, depth, color);
            continue;
        }
        float width = 0.0f, w;
        for (const char *p = word[i].text; *p; p++, width += w)
            n2o_letter(*p, &w);
        float x = width * -0.5f;
        for (const char *p = word[i].text; *p; p++, x += w) {
            const art_part part = n2o_letter(*p, &w);
            const n2o_vec3 at = n2o_add(middle_of, n2o_scale(c->right, (x + w * 0.5f) * size));
            if (part.texture)
                n2o_draw_sprite(c, at, (w - 1.0f) * 0.5f * size, 7.5f * size, &part, color, N2O_BLEND_ADD);
        }
    }
}
