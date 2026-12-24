/* Module 7: what every page is made of. Letters and pictures go through the flat list of module 6, which batches them;
 * only the backdrop makes a mesh of its own. Nothing is allocated. */
#include "menu_local.h"
#include "view_local.h"

#include <stdio.h>

enum { PICTURE_ARROWS = 247, PICTURE_BIG = 258 };
enum { LINE = 15 };
#define MIDDLE 160.0f
#define WIDEST 308.0f

static void color_of(float out[4], uint32_t color, float strength)
{
    for (int i = 0; i < 3; i++)
        out[i] = (float)(color >> 8 * i & 255) / 128.0f;
    out[3] = strength;
}

/* ---------------------------------------------------------------- words */

/* Between [ and ] the letters are white, as in 800282E8. */
static float run(const menu_ink *i, const char *text, float x, float y, float scale, uint32_t color, bool shadow)
{
    float normal[4], bright[4];
    char piece[96];
    size_t n = 0;
    bool marked = false;
    color_of(normal, color, i->shown);
    color_of(bright, shadow ? 0 : 0xFFFFFF, i->shown);
    for (;; text++) {
        const bool mark = *text == '[' || *text == ']';
        if (n && (!*text || mark || n + 1 == sizeof piece)) {
            piece[n] = '\0';
            x += n2o_flat_text(i->out, piece, x, y, scale, marked ? bright : normal);
            n = 0;
        }
        if (!*text)
            return x;
        if (mark)
            marked = *text == '[';
        else
            piece[n++] = *text;
    }
}

static void place(const menu_ink *i, const char *text, float x, float y, float room, float side, uint32_t color)
{
    if (!text || !*text || i->shown <= 0.0f)
        return;
    const float full = n2o_text_measure(text, 1.0f), scale = full > room ? room / full : 1.0f;
    const float width = full * scale;
    float left = n2o_clamp(MIDDLE + x - width * side, 2.0f, 318.0f - width), top = y + (1.0f - scale) * LINE * 0.5f;
    if (scale == 1.0f) {                    /* on whole pixels of the 3DS's 240 lines, or every letter is blurred */
        left = floorf(left + 0.5f);
        top = floorf(top + 0.5f);
    }
    run(i, text, left + 1.0f, top + 2.0f, scale, 0, true);
    run(i, text, left, top, scale, color, false);
}

void n2o_ink_box(const menu_ink *i, const char *text, float x, float y, uint32_t color)
{
    const float beside = x < 0.0f ? -x : x;
    place(i, text, x, y, beside > 0.0f ? 2.0f * (158.0f - beside) : WIDEST, 0.5f, color);
}
void n2o_ink_left(const menu_ink *i, const char *text, float x, float y, uint32_t color) { place(i, text, x, y, 158.0f - x, 0.0f, color); }
void n2o_ink_right(const menu_ink *i, const char *text, float x, float y, uint32_t color) { place(i, text, x, y, 158.0f + x, 1.0f, color); }

/* 800902B8: A to Z and the sign of a mirrored tube. Bits: 0 x, 7 y, 14 width, 19 height, 24 drop, 26 how letters lean
 * into each other (8005FA04). */
static const uint32_t k_big[27] = {
    0x03858800, 0x03854816, 0x0384882C, 0x03858842, 0x03848858, 0x03858000, 0x03858016, 0x0785402C, 0x03830042,
    0x0383086E, 0x2785004E, 0x10BC2000, 0x0386D05C, 0x24C4A028, 0x03855800, 0x03A5AB80, 0x07A56C16, 0x03859816,
    0x0384982C, 0x0784C062, 0x07855000, 0x03859016, 0x0386902C, 0x07855046, 0x07A56C2C, 0x00BDE010, 0x0F8FEDC2,
};

static const uint32_t *big_of(char c)
{
    const int n = c >= 'a' && c <= 'z' ? c - 'a' : c >= 'A' && c <= '[' ? c - 'A' : -1;
    return n < 0 ? NULL : &k_big[n];
}

static float big_step(uint32_t g)
{
    const uint32_t lean = g >> 26;
    return (float)((int)(g >> 14 & 31) - (lean & 1 ? 1 : 2) - (lean & 2 ? 1 : 0) - (lean & 4 ? 3 : 0) + (lean & 8 ? 1 : 0));
}

static void big_run(const menu_ink *i, const char *text, float x, float y, float scale, float spread, int picture, const float color[4])
{
    for (; *text; text++) {
        const uint32_t *g = big_of(*text);
        if (g) {
            const float w = (float)(*g >> 14 & 31), h = (float)(*g >> 19 & 31);
            const art_part part = n2o_art_part(picture, 128.0f, 108.0f, (float)(*g & 127), (float)(*g >> 7 & 127), w, h);
            n2o_flat_part(i->out, &part, x + (float)(*g >> 26 & 1) * scale, y + (float)(*g >> 24 & 3) * scale, w * scale, h * scale, color, N2O_BLEND_ALPHA);
        }
        x += (g ? big_step(*g) + spread : 8.0f) * scale;
    }
}

void n2o_ink_big(const menu_ink *i, const char *text, float x, float y, int palette)
{
    float width = 9.0f;                     /* the last letter is wider than its step, and the shadow */
    for (const char *c = text; *c; c++)
        width += big_of(*c) ? big_step(*big_of(*c)) : 8.0f;
    const float scale = width > WIDEST ? WIDEST / width : 1.0f;
    width *= scale;
    const float left = n2o_clamp(MIDDLE + x - width * 0.5f, 4.0f, 318.0f - width);
    big_run(i, text, left + 3.0f, y + 3.0f, scale, 0.0f, PICTURE_BIG, (const float[4]){ 0.0f, 0.0f, 0.0f, 0.5f * i->shown });
    big_run(i, text, left, y, scale, 0.0f, PICTURE_BIG + palette, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown });
}

float n2o_ink_big_width(const char *text, float spread)
{
    float width = 0.0f;
    for (; *text; text++)
        width += big_of(*text) ? big_step(*big_of(*text)) + spread : 8.0f;
    return width;
}

void n2o_ink_big_at(const menu_ink *i, const char *text, float x, float y, float spread, int palette, const float color[4])
{
    big_run(i, text, MIDDLE + x, y, 1.0f, spread, PICTURE_BIG + (palette < 0 ? 0 : palette), color);
}

/* ---------------------------------------------------------------- shapes */

void n2o_ink_fill(const menu_ink *i, float x, float y, float w, float h, uint32_t color, float alpha)
{
    float c[4];
    for (int k = 0; k < 3; k++)
        c[k] = (float)(color >> 8 * k & 255) / 255.0f;
    c[3] = alpha * i->shown;
    if (c[3] > 0.0f)
        n2o_flat_image(i->out, N2O_NO_TEXTURE, MIDDLE + x, y, w, h, c, N2O_BLEND_ALPHA);
}

void n2o_ink_picture(const menu_ink *i, int image, float iw, float ih, float u, float v, float w, float h, float x, float y)
{
    const art_part part = n2o_art_part(image, iw, ih, u, v, w, h);
    n2o_flat_part(i->out, &part, MIDDLE + x, y, w, h, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown }, N2O_BLEND_ALPHA);
}

/* The port's own is drawn as large as n2o_logo.py made it for the 3DS, one to one. With the original's pictures it is the original's. */
void n2o_ink_logo(const menu_ink *i, float aside)
{
    enum { ORIGINAL = 119 };
    if (n2o_the_art.logo < 0 || (n2o_the_art.look.textures && !(n2o_the_art.missing & N2O_LOOK_NO_OLD_TEXTURES)))
        n2o_ink_picture(i, ORIGINAL, 128.0f, 64.0f, 0.0f, 0.0f, 128.0f, 64.0f, -64.0f + aside, 63.0f);
    else
        n2o_ink_picture(i, n2o_the_art.logo, 160.0f, 90.0f, 0.0f, 0.0f, 160.0f, 90.0f, -80.0f + aside, 54.0f);
}

/* The original's picture is 368 wide, and one of 320 has to do where the display is no wider. */
float n2o_ink_fit(void)
{
    int w = 0, h = 0;
    rd_size(&w, &h);
    return n2o_clamp(h > 0 ? (float)w * 240.0f / (float)h / 368.0f : 1.0f, 320.0f / 368.0f, 1.0f);
}

void n2o_ink_arrow(const menu_ink *i, menu_arrow which, float x, float y)
{
    n2o_ink_picture(i, PICTURE_ARROWS, 56.0f, 14.0f, 14.0f * (float)which, 0.0f, 14.0f, 14.0f, x - 7.0f, y - 7.0f);
}

void n2o_ink_bar(const menu_ink *i, float x, float y, int value, int most, bool chosen)
{
    const float step = 124.0f / (float)most;
    for (int k = 0; k < most; k++)
        n2o_ink_fill(i, x + step * (float)k, y, step * 0.6f, 9.0f, k < value ? (chosen ? 0xFFF0C0 : 0xC09070) : 0x604030, k < value ? 1.0f : 0.6f);
}

/* 80029744: two pictures of 32 x 17, a pill that ends in cross and one that begins with triangle. Their plain ends and a column
 * of what lies between make pills of any length. */
enum { PILL_CROSS = 253, PILL_TRIANGLE = 238, PILL_END = 4, PILL_SIGN = 19, PILL_HIGH = 17 };

static void pill_piece(const menu_ink *i, int picture, float u, float w, float x, float y, float wide)
{
    const art_part part = n2o_art_part(picture, 32.0f, (float)PILL_HIGH, u, 0.0f, w, (float)PILL_HIGH);
    n2o_flat_part(i->out, &part, MIDDLE + x, y, wide, (float)PILL_HIGH, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown }, N2O_BLEND_ALPHA);
}

/* w: with the signs. */
static void pill(const menu_ink *i, float x, float y, float w, bool triangle, bool cross)
{
    art_part sign;
    if ((triangle || cross) && n2o_flat_sign(triangle ? '^' : '%', true, &sign)) {      /* another controller's: on a plain one */
        const float from = triangle ? 6.0f : 0.0f;
        pill(i, x + from, y, w - 6.0f, false, false);
        n2o_flat_part(i->out, &sign, floorf(MIDDLE + (triangle ? x : x + w - 15.0f) + 0.5f), floorf(y + 1.0f), 15.0f, 15.0f, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown }, N2O_BLEND_ALPHA);
        return;
    }
    const float left = (float)(triangle ? PILL_SIGN : PILL_END), right = (float)(cross ? PILL_SIGN : PILL_END);
    pill_piece(i, triangle ? PILL_TRIANGLE : PILL_CROSS, 0.0f, left, x, y, left);
    pill_piece(i, PILL_TRIANGLE, 21.0f, 1.0f, x + left, y, w - left - right);
    pill_piece(i, cross ? PILL_CROSS : PILL_TRIANGLE, 32.0f - right, right, x + w - right, y, right);
}

void n2o_ink_heading(const menu_ink *i, const char *text)
{
    const float w = n2o_clamp(n2o_text_measure(text, 1.0f), 0.0f, 280.0f) + 28.0f;
    pill(i, -w * 0.5f, 17.0f, w, false, false);
    n2o_ink_box(i, text, 0.0f, 18.0f, 0x808080);
}

void n2o_ink_footer(const menu_ink *i, const char *left, const char *right)
{
    const float y = 206.0f;
    if (left && *left) {
        pill(i, -150.0f, y - 1.0f, n2o_text_measure(left, 1.0f) + 28.0f, true, false);
        n2o_ink_left(i, left, -130.0f, y, 0x808080);
    }
    if (right && *right) {
        const float w = n2o_text_measure(right, 1.0f) + 28.0f;
        pill(i, 150.0f - w, y - 1.0f, w, false, true);
        n2o_ink_right(i, right, 130.0f, y, 0x808080);
    }
}

/* 8002CA04. */
void n2o_ink_message(n2o_scene *out, const char *text, bool can_disable, bool tutorial)
{
    enum { MOST = 16, STEP = 12 };
    const float scale = 0.75f, inner = 268.0f;
    const menu_ink ink = { out, 1.0f };
    menu_line line[MOST];
    const int count = n2o_text_wrap(text, inner / scale, line, MOST);
    const float height = (float)(count * STEP + 22 + (can_disable ? STEP + 2 : 0)), top = n2o_clamp((240.0f - height) * 0.5f - 12.0f, 6.0f, 240.0f);
    n2o_ink_fill(&ink, -144.0f, top - 7.0f, 288.0f, height + 14.0f, 0x907040, 0.9f);
    n2o_ink_fill(&ink, -142.0f, top - 5.0f, 284.0f, height + 10.0f, 0x201008, 0.9f);
    for (int k = 0; k < count; k++)
        n2o_flat_text(out, line[k].text, MIDDLE - inner * 0.5f + (line[k].narrow ? 12.0f : 0.0f), top + (float)(k * STEP), scale, (const float[4]){ 1.2f, 1.25f, 0.9f, 1.0f });
    const float y = top + (float)(count * STEP) + 6.0f;
    char words[64];
    n2o_text_fill(words, sizeof words, "% %s", NULL, n2o_text(501));
    n2o_ink_left(&ink, words, -134.0f, y, 0x80FFFF);
    if (can_disable) {
        n2o_text_fill(words, sizeof words, "^ %s", NULL, n2o_text(tutorial ? 503 : 502));
        n2o_ink_left(&ink, words, -134.0f, y + STEP + 2.0f, 0x80C0FF);
    }
}

void n2o_ink_white(n2o_scene *out, float strength)
{
    if (strength > 0.0f)        /* wider than any display, whose edges lie outside the 320 */
        n2o_flat_image(out, N2O_NO_TEXTURE, -200.0f, 0.0f, 720.0f, 240.0f, (const float[4]){ 1.0f, 1.0f, 1.0f, n2o_clamp(strength, 0.0f, 1.0f) }, N2O_BLEND_ALPHA);
}

/* 80029ED0: the line over the title and over the pages after a level. */
void n2o_ink_best(const menu_ink *i, int32_t score)
{
    enum { SIGNS = 113 };
    char digits[12];
    snprintf(digits, sizeof digits, "%07d", (int)(score < 0 ? 0 : score > 9999999 ? 9999999 : score));
    n2o_ink_picture(i, SIGNS, 128.0f, 128.0f, 76.0f, 22.0f, 51.0f, 6.0f, -49.0f, 13.0f);
    for (int k = 0; digits[k]; k++)
        n2o_ink_picture(i, SIGNS, 128.0f, 128.0f, 64.0f + 6.0f * (float)(digits[k] - '0'), 56.0f, 6.0f, 8.0f, 7.0f + 6.0f * (float)k, 12.0f);
}
