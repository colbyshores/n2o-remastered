/* Module 7: the pages before a level: its tunnel as a drawing of lines (8006CAB0), its number, name and sign (8005FA04), and
 * the insect that leads the way in (8005F5E4). hud.c goes on with them while the ship flies in (800440DC).
 * Positions are the original's on its 368 lines wide picture, counted from the middle. */
#include "menu_local.h"
#include "view_local.h"

#include "n2o/tube.h"

#include <stdio.h>
#include <string.h>

enum { SIDES = 16, TUNNEL_RINGS = 19, LAYER_VERTICES = TUNNEL_RINGS * SIDES * 12 };
#define ENTRANCE 512.0f                     /* 8006C4D0: the first ring stands a segment before the distance asked for */

/* ---------------------------------------------------------------- the tunnel */

static struct {
    n2o_level level;                        /* of the page; the game's own is another one while the player chooses */
    n2o_outline outline[16];
    int key;
    float z;
    uint32_t clock;
    n2o_vertex v[LAYER_VERTICES];
    uint16_t index[LAYER_VERTICES / 4 * 6];
} tunnel = { .key = -1 };

/* While drawing, so that whoever shows the page has it; nothing is read from the card. */
static bool load(int stage, int bonus, int difficulty)
{
    static n2o_tables tables;
    const n2o_pack *pack = n2o_the_art.pack;
    const int number = stage % 15 + (bonus ? 15 : 0), key = number << 3 | (stage >= 15) << 2 | (difficulty & 3);
    char name[16];
    uint32_t size;
    if (key == tunnel.key)
        return true;
    tunnel.key = -1;
    snprintf(name, sizeof name, "level/%02d", number);
    const uint8_t *block = pack ? n2o_pack_find(pack, name, &size) : NULL;
    if (block && !tables.sine[1024])
        n2o_tables_init(&tables, pack);
    if (!block || !n2o_level_parse(&tunnel.level, &tables, block, size, number, stage >= 15, (n2o_difficulty)difficulty))
        return false;
    for (int s = 0; s < 16; s++) {
        float shape[16][2];
        for (int i = 0; i < SIDES; i++)
            for (int n = 0; n < 2; n++)
                shape[i][n] = (float)tunnel.level.shape[s][i][n];
        n2o_outline_make(&tunnel.outline[s], (const float (*)[2])shape);
    }
    tunnel.key = key;
    return true;
}

/* One more segment of the drawing. `a`, `b`: the 16 points of its two rings; tone: 0 what is gone in the distance, 1 as painted. */
int n2o_wire_ring(n2o_vertex *v, const n2o_vec3 a[16], const n2o_vec3 b[16], const n2o_panel *panel, int ring, bool second, float tone, n2o_vec3 eye, float pixel)
{
    n2o_vertex *const first = v;
    const uint8_t line = (uint8_t)(64.0f * tone), full = (uint8_t)(112.0f * tone);
    for (int i = 0; i < SIDES; i++) {
        const int j = (i + 1) & 15;
        if (panel[i].flags & N2O_PANEL_OPEN)
            continue;
        const bool stripe = i == (ring & 15);                                    /* winds round the tunnel */
        const uint8_t color[4] = { stripe || second ? full : 0, stripe ? full : 0, stripe || second ? 0 : full, 255 };
        const n2o_vec3 p[4] = { a[i], a[j], b[i], b[j] };
        for (int k = 0; k < 4; k++, v++)
            *v = (n2o_vertex){ { p[k].x, p[k].y, p[k].z }, { 0.0f, 0.0f }, { color[0], color[1], color[2], 255 }, { 0, 0, 0, 0 } };
        for (int k = 0; k < 2; k++) {       /* the near edge, and from there to the next ring */
            const n2o_vec3 from = k ? a[j] : a[i], to = k ? b[j] : a[j], look = n2o_sub(from, eye);
            const n2o_vec3 side = n2o_scale(n2o_normalize(n2o_cross(n2o_sub(to, from), look)), pixel * sqrtf(n2o_dot(look, look)));
            const n2o_vec3 q[4] = { n2o_sub(from, side), n2o_add(from, side), n2o_sub(to, side), n2o_add(to, side) };
            for (int n = 0; n < 4; n++, v++)
                *v = (n2o_vertex){ { q[n].x, q[n].y, q[n].z }, { 0.0f, 0.0f }, { line, line, line, 255 }, { 0, 0, 0, 0 } };
        }
    }
    return (int)(v - first);
}

/* How bright a ring of the drawing is, the first is 0: colours go to black by 200 / 4096 a ring (8006CC2C). */
float n2o_wire_tone(float distance, float ring) { return n2o_clamp(1.0f - (distance / 4.0f - 1024.0f + 200.0f * (ring + 1.0f)) / 4096.0f, 0.0f, 1.25f); }

static void ring_points(float place, const n2o_frame *eye, float depth, n2o_vec3 out[16])
{
    const n2o_level *l = &tunnel.level;
    const int k = (int)place;
    const float part = place - (float)k;
    const n2o_segment *here = &l->segment[k % l->segments], *there = &l->segment[(k + 1) % l->segments];
    const n2o_frame f = n2o_level_frame(l, k, part);
    const n2o_vec3 to = n2o_sub(f.pos, eye->pos);
    const n2o_vec3 at = n2o_v3(n2o_dot(to, eye->right), n2o_dot(to, eye->up), n2o_dot(to, eye->fwd) + depth);
    const n2o_vec3 x = n2o_v3(n2o_dot(f.right, eye->right), n2o_dot(f.right, eye->up), n2o_dot(f.right, eye->fwd));
    const n2o_vec3 y = n2o_v3(n2o_dot(f.up, eye->right), n2o_dot(f.up, eye->up), n2o_dot(f.up, eye->fwd));
    const float scale = n2o_lerp(n2o_ring_scale(here), n2o_ring_scale(there), part);
    for (int i = 0; i < SIDES; i++) {
        float a[2], b[2];
        n2o_outline_at(&tunnel.outline[here->shapes & 15], i, 0.0f, a);
        n2o_outline_at(&tunnel.outline[there->shapes & 15], i, 0.0f, b);
        out[i] = n2o_add(at, n2o_sub(n2o_scale(x, n2o_lerp(a[0], b[0], part) * scale), n2o_scale(y, n2o_lerp(a[1], b[1], part) * scale)));
    }
}

/* The tunnel `distance` away, flying by at `speed` a step. Up to 3,700 vertices, one draw; a few ms more when it is another one. */
void n2o_ink_tunnel(const menu_ink *i, int stage, int bonus, int difficulty, uint32_t clock, float distance, float speed)
{
    if (!load(stage, bonus, difficulty))
        return;
    const n2o_level *l = &tunnel.level;
    const float lap = (float)(l->segments * N2O_SEGMENT);
    const uint32_t steps = clock - tunnel.clock;
    tunnel.clock = clock;
    tunnel.z += steps < 60 ? speed * (float)steps : 0.0f;
    tunnel.z -= lap * floorf(tunnel.z / lap);
    const float place = tunnel.z / (float)N2O_SEGMENT, first = floorf(place), eye_depth = distance - ENTRANCE;
    const n2o_frame eye = n2o_level_frame(l, (int)first, place - first);
    n2o_vec3 ring[2][SIDES];
    uint32_t n = 0;
    ring_points(place, &eye, eye_depth, ring[0]);
    for (int r = 0; r < TUNNEL_RINGS; r++) {
        const int k = (int)first + r;
        const float tone = n2o_wire_tone(distance, r ? (float)r - (place - first) : 0.0f);
        ring_points((float)(k + 1), &eye, eye_depth, ring[~r & 1]);
        if (tone > 0.03f)
            n += (uint32_t)n2o_wire_ring(&tunnel.v[n], ring[r & 1], ring[~r & 1], l->panel[k % l->segments], k, l->reversed, tone, n2o_v3(0.0f, 0.0f, 0.0f), 0.5f / 320.0f);
    }
    for (uint32_t q = 0; q < n / 4; q++) {
        static const uint8_t order[6] = { 0, 1, 3, 0, 3, 2 };
        for (int c = 0; c < 6; c++)
            tunnel.index[6 * q + (uint32_t)c] = (uint16_t)(4 * q + order[c]);
    }
    n2o_flat_space(i->out, n ? rd_mesh_dynamic(tunnel.v, n, tunnel.index, n / 4 * 6) : 0, 0, n / 4 * 6, N2O_BLEND_ADD);
}

/* ---------------------------------------------------------------- number, name and sign */

enum { FONT = 116, FONT_BLUE = 265, DIGITS = 102, SIGNS = 94, EMBLEMS = 12, SHOWN_FROM = 320 };

static float piece(const menu_ink *i, int image, float iw, float ih, uint32_t g, float x, float y, float extra, const float color[4])
{
    const float w = (float)(g >> 14 & 31), h = (float)(g >> 19 & 31) + extra;
    const art_part part = n2o_art_part(image, iw, ih, (float)(g & 127), (float)(g >> 7 & 127), w, h);
    n2o_flat_part(i->out, &part, 160.0f + x, y, w, h, color, N2O_BLEND_ALPHA);
    return w;
}

/* 80090324: x, y, width, height less 2, and how far each leans over the one before. */
static void number_run(const menu_ink *i, const char *text, float x, float y, const float color[4])
{
    const uint32_t *glyph = n2o_the_art.digits;
    for (; glyph && *text; text++) {
        const uint32_t g = glyph[*text - '0'];
        x += 2.0f - (float)(g >> 26);
        x += piece(i, DIGITS, 128.0f, 98.0f, g, x, y, 2.0f, color) - 1.0f;
    }
}

static float signs_run(const menu_ink *i, int tube, float x, float y, float spread, const float color[4])
{
    const uint8_t *names = n2o_the_art.sign_names;
    const uint32_t *sign = n2o_the_art.signs;
    float width = 0.0f;
    if (!names || !sign)
        return 0.0f;
    const uint32_t at = *(const uint32_t *)(const void *)(names + 0x80 + 4 * tube) - 0x800901FCu;
    for (const uint8_t *s = names + at; at < 0x80 && *s < 48; s++) {
        const uint32_t g = sign[*s];
        const float w = (float)(g >> 14 & 31);
        if (color)
            piece(i, SIGNS, 128.0f, 140.0f, g, x + width, y + (float)(g >> 24 & 15), 0.0f, color);
        width += w + 1.0f + spread;
    }
    return width;
}

/* spread: how far apart the letters are while another level takes over. aside: how far everything has slid away to the right.
 * number NULL: only the name, `name` in place of the tube's. */
void n2o_ink_level(const menu_ink *i, const char *name, const char *number, int tube, float spread, float aside, float down, int32_t spin)
{
    static const float k_dark[4] = { 0.0f, 0.0f, 0.0f, 0.55f }, k_white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    const float fit = n2o_ink_fit(), right = (SHOWN_FROM - 184.0f) * fit, x = right - n2o_ink_big_width(name, spread) + aside, y = 158.0f + down;
    const float signs_x = right - signs_run(i, tube, 0.0f, 0.0f, spread, NULL) + aside;
    const float strength = n2o_clamp(1.0f - spread / 32.0f, 0.0f, 1.0f);
    const art_part emblem = n2o_art_part(EMBLEMS, 192.0f, 192.0f, (float)(tube & 3) * 48.0f, (float)(tube >> 2) * 48.0f, 48.0f, 48.0f);
    const int swing = spin >> 2 & 255;
    const float wide = (float)((swing > 127 ? 255 - swing : swing) + 32) / 16.0f;
    for (int c = 0; c < 3; c++) {           /* once in each colour, and white where they meet */
        const float angle = (float)(spin * 8 & 4095) + 1365.0f * (float)c;
        const float color[4] = { c == 0 ? strength : 0.0f, c == 1 ? strength : 0.0f, c == 2 ? strength : 0.0f, 1.0f };
        n2o_flat_part(i->out, &emblem, 160.0f + (316.0f - 184.0f) * fit - 24.0f + aside + n2o_fast_sin(angle) * wide, 136.0f + down + n2o_fast_cos(angle) * wide, 48.0f, 48.0f, color, N2O_BLEND_ADD);
    }
    for (int pass = 0; pass < 2; pass++) {
        const float off = pass ? 0.0f : 4.0f, *color = pass ? k_white : k_dark;
        signs_run(i, tube, signs_x + off, y + 16.0f + 0.75f * off, spread, color);
        n2o_ink_big_at(i, name, x + off, y + 0.75f * off, spread, pass ? 7 + tube : -1, color);
        if (!number)
            continue;
        const float nx = (24.0f - 184.0f) * fit + 2.0f * aside + off, ny = 68.0f + 0.75f * off;
        const art_part drops = n2o_art_part(FONT_BLUE + tube, 128.0f, 108.0f, 86.0f, 48.0f, 42.0f, 43.0f);
        n2o_flat_part(i->out, &drops, 160.0f + nx, ny, 42.0f, 43.0f, color, N2O_BLEND_ALPHA);
        number_run(i, number, nx + 43.0f, ny + 7.0f, color);
    }
}

/* ---------------------------------------------------------------- the insect, 8005F5E4, 8005F0FC */

/* It waits 220 behind the entrance and leaves to the right when the ship has flown in far enough. */
void n2o_ink_insect(n2o_scene *out, int tube, float launch, float entry, int32_t spin)
{
    static const uint8_t k_model[15][2] = { { 0x04 }, { 0x17 }, { 0x0B }, { 0x49 }, { 0x4A, 0x60 }, { 0x56 }, { 0x69 }, { 0x46 }, { 0x1B }, { 0x4C },
                                            { 0x32 }, { 0x48 }, { 0x4B }, { 0x79, 0x78 }, { 0x54 } };       /* 800900F8 */
    const float x = entry * 16.0f - 2500.0f > 0.0f ? entry * 16.0f - 2500.0f : 0.0f;
    const float turn = n2o_fast_cos((float)(spin & 0x1FF) * 8.0f) * 256.0f + 1948.0f;
    for (int k = 0; k < 2; k++)
        if (k_model[tube][k])
            n2o_flat_model_at(out, k_model[tube][k], n2o_v3(x, 0.0f, launch + 220.0f), turn, -150.0f, (float)spin * 0.2f);
}
