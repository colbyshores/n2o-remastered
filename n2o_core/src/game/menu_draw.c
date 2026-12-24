/* Module 7: what every page is made of. Letters and pictures go through the flat list of module 6, which batches them;
 * only the backdrop makes a mesh of its own. Nothing is allocated. */
#include "menu_local.h"
#include "view_local.h"

#include <stdio.h>

enum { PICTURE_BUTTONS = 48, PICTURE_STAR = 82, PICTURE_BACKDROP = 133, PICTURE_ARROWS = 247, PICTURE_BIG = 258 };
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
    const float left = n2o_clamp(MIDDLE + x - width * side, 2.0f, 318.0f - width), top = y + (1.0f - scale) * LINE * 0.5f;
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

static void big_run(const menu_ink *i, const char *text, float x, float y, float scale, int picture, const float color[4])
{
    for (; *text; text++) {
        const uint32_t *g = big_of(*text);
        if (g) {
            const float w = (float)(*g >> 14 & 31), h = (float)(*g >> 19 & 31);
            const art_part part = n2o_art_part(picture, 128.0f, 108.0f, (float)(*g & 127), (float)(*g >> 7 & 127), w, h);
            n2o_flat_part(i->out, &part, x + (float)(*g >> 26 & 1) * scale, y + (float)(*g >> 24 & 3) * scale, w * scale, h * scale, color, N2O_BLEND_ALPHA);
        }
        x += (g ? big_step(*g) : 8.0f) * scale;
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
    big_run(i, text, left + 3.0f, y + 3.0f, scale, PICTURE_BIG, (const float[4]){ 0.0f, 0.0f, 0.0f, 0.5f * i->shown });
    big_run(i, text, left, y, scale, PICTURE_BIG + palette, (const float[4]){ 1.0f, 1.0f, 1.0f, i->shown });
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

/* 80029744: black pills with a light edge. */
static void pill(const menu_ink *i, float x, float y, float w, float h)
{
    n2o_ink_fill(i, x + 1.0f, y - 1.0f, w - 2.0f, h + 2.0f, 0xB0B0B0, 0.8f);
    n2o_ink_fill(i, x - 1.0f, y + 1.0f, w + 2.0f, h - 2.0f, 0xB0B0B0, 0.8f);
    n2o_ink_fill(i, x, y, w, h, 0, 1.0f);
}

void n2o_ink_heading(const menu_ink *i, const char *text)
{
    const float w = n2o_clamp(n2o_text_measure(text, 1.0f), 0.0f, 280.0f) + 20.0f;
    pill(i, -w * 0.5f, 17.0f, w, 17.0f);
    n2o_ink_box(i, text, 0.0f, 18.0f, 0x808080);
}

void n2o_ink_footer(const menu_ink *i, const char *left, const char *right)
{
    const float y = 206.0f;
    if (left && *left) {
        pill(i, -146.0f, y, n2o_text_measure(left, 1.0f) + 28.0f, 17.0f);
        n2o_ink_left(i, left, -126.0f, y + 1.0f, 0x808080);
        n2o_ink_picture(i, PICTURE_BUTTONS, 64.0f, 16.0f, 0.0f, 0.0f, 16.0f, 16.0f, -145.0f, y);
    }
    if (right && *right) {
        const float w = n2o_text_measure(right, 1.0f) + 28.0f;
        pill(i, 146.0f - w, y, w, 17.0f);
        n2o_ink_right(i, right, 126.0f, y + 1.0f, 0x808080);
        n2o_ink_picture(i, PICTURE_BUTTONS, 64.0f, 16.0f, 32.0f, 0.0f, 16.0f, 16.0f, 129.0f, y);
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

/* ---------------------------------------------------------------- 80061EC0: streaks that run out of the middle */

enum { SECTORS = 32, RINGS = 5, ARCS = 25, BACK_VERTICES = RINGS * SECTORS * 4 + ARCS * 20 * 4 + 12 * 4, BACK_INDICES = BACK_VERTICES / 4 * 6 };

/* The original gave every page a palette of its own; here one picture is tinted, by the look of the original's pages. */
static uint32_t tint_of(int page)
{
    switch (page) {
    case N2O_PAGE_OPTIONS: case N2O_PAGE_CREDITS: return 0xFF50A0;
    case N2O_PAGE_ONE_PLAYER: case N2O_PAGE_SHIP: case N2O_PAGE_CONTROLS: return 0xB08050;
    case N2O_PAGE_START_LEVEL: case N2O_PAGE_START_LEVEL_2: case N2O_PAGE_NEXT_LEVEL: return 0x204090;
    case N2O_PAGE_CODES: return 0x30A070;
    case N2O_PAGE_SOUND: case N2O_PAGE_PORT: case N2O_PAGE_LOOK: return 0x907030;
    case N2O_PAGE_FEATURES: return 0x804060;
    case N2O_PAGE_KILL_BONUS: return 0x60FF40;
    case N2O_PAGE_NAME: return 0xB07090;
    case N2O_PAGE_TITLE: return 0x606060;
    default: return 0x909060;
    }
}

typedef struct { n2o_vertex v[BACK_VERTICES]; uint16_t index[BACK_INDICES]; uint32_t vertices, indices; } back_mesh;
static back_mesh back;          /* room to build in, nothing is remembered in it */

static void quad(const float p[4][2], const float uv[4][2], const float c[3], float alpha)
{
    if (back.vertices + 4 > BACK_VERTICES)
        return;
    for (int i = 0; i < 4; i++)
        back.v[back.vertices + (uint32_t)i] = (n2o_vertex){ { p[i][0], p[i][1], 0.0f }, { uv ? uv[i][0] : 0.0f, uv ? uv[i][1] : 0.0f },
            { (uint8_t)n2o_clamp(c[0], 0.0f, 255.0f), (uint8_t)n2o_clamp(c[1], 0.0f, 255.0f), (uint8_t)n2o_clamp(c[2], 0.0f, 255.0f), (uint8_t)alpha }, { 0, 0, 0, 0 } };
    static const uint8_t order[6] = { 0, 1, 3, 0, 3, 2 };
    for (int i = 0; i < 6; i++)
        back.index[back.indices++] = (uint16_t)(back.vertices + order[i]);
    back.vertices += 4;
}

static void around(float out[2], float angle, float radius)
{
    out[0] = MIDDLE + n2o_fast_cos(angle) * radius;
    out[1] = 120.0f + n2o_fast_sin(angle) * radius;
}

/* The title's window, half its size (80060930): the backdrop stays out of it. */
#define WINDOW_W 104.0f
#define WINDOW_H 69.5f

static float window_edge(float angle)
{
    const float c = fabsf(n2o_fast_cos(angle)), s = fabsf(n2o_fast_sin(angle));
    return c * WINDOW_H > s * WINDOW_W ? WINDOW_W / c : WINDOW_H / s;
}

/* A piece of ring from angle a to b. Across the sectors the picture goes to and fro (from, to: texels), outward it runs,
 * 32 texels from one ring to the next, faster on one side. */
static void streak(const n2o_menu *m, const art_part *part, int page, int ring, int s, const float angle[2], const float across[2], bool window)
{
    const uint32_t tint = tint_of(page);
    const float outer = 256.0f / (float)(1 << ring), dark = s & 1 ? 1.0f : 1.0f - (float)(s / 2) / 20.0f;
    const float c[3] = { (float)(tint & 255) * dark, (float)(tint >> 8 & 255) * dark, (float)(tint >> 16 & 255) * dark };
    const float drift = (float)(m->clock >> 7 & 127), top = drift < 64.0f ? drift : 127.0f - drift;
    const float u = (float)((m->clock + (uint32_t)(32 * ring + (s < SECTORS / 2 ? SECTORS - s : s))) & 127);
    float p[4][2], uv[4][2];
    for (int i = 0; i < 4; i++) {
        float radius = i & 2 ? outer * 0.5f : ring ? outer : 320.0f;        /* the outermost reaches every corner */
        if (window && (i & 2) && window_edge(angle[i & 1]) > radius)
            radius = window_edge(angle[i & 1]);
        around(p[i], angle[i & 1], radius);
        const float along = n2o_clamp(u + 64.0f * (outer - radius) / outer, 0.0f, 160.0f);
        uv[i][0] = part->u0 + (part->u1 - part->u0) * along / 160.0f;
        uv[i][1] = part->v0 + (part->v1 - part->v0) * (top + across[i & 1]) / 160.0f;
    }
    quad((const float (*)[2])p, (const float (*)[2])uv, c, 128.0f);
}

/* With the window only the two outer rings are left, and a sector over one of its corners is cut in two there. */
static void streaks(const n2o_menu *m, int page, const art_part *part, bool window)
{
    static const float k_across[5] = { 0.0f, 15.0f, 31.0f, 15.0f, 0.0f };
    static const int16_t k_corner[4] = { 384, 1664, 2432, 3712 };
    const int size = 4096 / SECTORS;
    for (int ring = 0; ring < (window ? 2 : RINGS); ring++)
        for (int s = 0; s < SECTORS; s++) {
            const int from = (m->turn + s * size) & 4095;
            const float a = (float)from, b = (float)(from + size), va = k_across[s & 3], vb = k_across[(s & 3) + 1];
            int cut = 0;
            for (int i = 0; window && i < 4; i++)
                if (k_corner[i] > from && k_corner[i] < from + size)
                    cut = k_corner[i];
            if (!cut) {
                streak(m, part, page, ring, s, (const float[2]){ a, b }, (const float[2]){ va, vb }, window);
                continue;
            }
            const float middle = (float)cut, v = va + (vb - va) * (middle - a) / (float)size;
            streak(m, part, page, ring, s, (const float[2]){ a, middle }, (const float[2]){ va, v }, window);
            streak(m, part, page, ring, s, (const float[2]){ middle, b }, (const float[2]){ v, vb }, window);
        }
}

/* 80083DA0: rings of light that grow; radius, from, to, brightness. */
static const struct { uint8_t radius; uint16_t from, to; uint8_t light; } k_arc[ARCS] = {
    { 64, 1820, 2730, 128 }, { 57, 1592, 1820, 128 }, { 50, 2048, 2673, 128 }, { 62, 1479, 1706, 32 }, { 40, 455, 1592, 32 },
    { 50, 455, 682, 32 }, { 63, 512, 682, 32 }, { 59, 512, 682, 32 }, { 50, 1365, 1592, 32 }, { 55, 3072, 4096, 32 },
    { 59, 3640, 4209, 32 }, { 63, 113, 341, 32 }, { 70, 3515, 4096, 32 }, { 70, 3072, 3356, 32 }, { 100, 0, 4096, 8 },
    { 67, 2700, 2760, 128 }, { 70, 2700, 2760, 128 }, { 74, 2700, 2760, 128 }, { 61, 1790, 1850, 128 }, { 44, 1560, 1620, 32 },
    { 48, 1560, 1620, 32 }, { 42, 425, 485, 32 }, { 48, 425, 485, 32 }, { 61, 83, 143, 32 }, { 46, 1560, 1620, 32 },
};

static void arcs(const n2o_menu *m)
{
    for (int k = 0; k < ARCS; k++) {
        const float r = k_arc[k].radius == 100 ? 100.0f : (float)(((k_arc[k].radius + m->clock - 32) & 63) + 32);
        const float light = (float)k_arc[k].light * (r > 80.0f && r < 100.0f ? (96.0f - r) / 16.0f : 1.0f), c[3] = { light, light, light };
        const int span = k_arc[k].to - k_arc[k].from, steps = span / 216 + 1;
        const float from = (float)(k_arc[k].from + 4096 - (m->turn & 4095)), step = (float)span / (float)steps;
        for (int s = 0; s < steps; s++) {
            float p[4][2];
            for (int i = 0; i < 4; i++)
                around(p[i], -(from + step * (float)(s + (i & 1))), i & 2 ? r - 2.5f : r);
            quad((const float (*)[2])p, NULL, c, 255.0f);
        }
    }
}

static void spokes(const n2o_menu *m)
{
    static const uint16_t k_at[10] = { 0x155, 0xD1C, 0x71C, 0, 0x271, 0xC00, 0xB1C, 0xAAA, 0x800, 0x4E0 };
    for (int k = 0; k < 10; k++) {
        const float a = (float)(k_at[k] - m->turn);
        float p[4][2];
        around(p[0], a + 512.0f, 0.4f);
        around(p[1], a - 512.0f, 0.4f);
        around(p[2], a + 4.0f, 128.0f);
        around(p[3], a - 4.0f, 128.0f);
        quad((const float (*)[2])p, NULL, (const float[3]){ 60.0f, 60.0f, 60.0f }, 255.0f);
    }
}

/* Hands what was built to the renderer: `plain` indices with the picture, the rest as light without one. */
static void back_draw(n2o_scene *out, n2o_texture texture, uint32_t plain)
{
    const n2o_mesh mesh = rd_mesh_dynamic(back.v, back.vertices, back.index, back.indices);
    if (!mesh || out->flat_count + 2 > N2O_SCENE_FLAT)
        return;
    n2o_draw d = { .mesh = mesh, .texture = texture, .index_count = plain, .blend = N2O_BLEND_OPAQUE,
                   .flags = N2O_DRAW_TWO_SIDED, .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = n2o_mat_identity() };
    out->flat[out->flat_count++] = d;
    d.texture = 0;
    d.first_index = plain;
    d.index_count = back.indices - plain;
    d.blend = N2O_BLEND_ADD;
    if (d.index_count)
        out->flat[out->flat_count++] = d;
}

void n2o_ink_backdrop(const n2o_menu *m, int page, n2o_scene *out)
{
    const art_part part = n2o_art_image(PICTURE_BACKDROP);
    back.vertices = back.indices = 0;
    streaks(m, page, &part, false);
    const uint32_t plain = back.indices;
    arcs(m);
    spokes(m);
    back_draw(out, part.texture, plain);
    const float glow[4] = { 0.7f, 0.7f, 0.7f, 1.0f };
    n2o_flat_image(out, PICTURE_STAR, 96.0f, 56.0f, 128.0f, 128.0f, glow, N2O_BLEND_ADD);
}

static void border(const menu_ink *i, float in, float wide, uint32_t color, float alpha)
{
    const float w = WINDOW_W - in, h = WINDOW_H - in;
    n2o_ink_fill(i, -w, 120.0f - h, 2.0f * w, wide, color, alpha);
    n2o_ink_fill(i, -w, 120.0f + h - wide, 2.0f * w, wide, color, alpha);
    n2o_ink_fill(i, -w, 120.0f - h + wide, wide, 2.0f * (h - wide), color, alpha);
    n2o_ink_fill(i, w - wide, 120.0f - h + wide, wide, 2.0f * (h - wide), color, alpha);
}

/* 80060930: the demo is seen through a window with a gilt edge. */
void n2o_ink_window(const n2o_menu *m, n2o_scene *out)
{
    const art_part part = n2o_art_image(PICTURE_BACKDROP);
    const menu_ink ink = { out, 1.0f };
    back.vertices = back.indices = 0;
    streaks(m, N2O_PAGE_TITLE, &part, true);
    back_draw(out, part.texture, back.indices);
    border(&ink, 0.0f, 1.0f, 0x000000, 1.0f);
    border(&ink, 1.0f, 1.0f, 0x00D6D6, 1.0f);
    border(&ink, 2.0f, 2.0f, 0x306020, 0.8f);
    border(&ink, 4.0f, 2.0f, 0x103010, 0.6f);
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
