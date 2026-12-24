/* Module 7: what is behind every page, 80061EC0, and the title's window with the wasp before it, 80060930. A mesh is made for each picture; nothing
 * is allocated. Angles are 4096 to a turn and run as the original's: 0 is straight down, 1024 to the right. */
#include "menu_local.h"
#include "view_local.h"

#include <string.h>

enum { PICTURE_BACKDROP = 133, PICTURE_DOT = 193, PICTURE_GILT = 92 };
enum { SECTORS = 32, RINGS = 5, ARCS = 32, ARC_STEP = 180, BACK_VERTICES = RINGS * SECTORS * 4 + 4 + ARCS * 24 * 4 + 9 * 4, BACK_INDICES = BACK_VERTICES / 4 * 6 };
#define MIDDLE 160.0f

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
    out[0] = MIDDLE + n2o_fast_sin(angle) * radius;
    out[1] = 120.0f + n2o_fast_cos(angle) * radius;
}

/* 0 .. half .. 0 */
static float wave(float v, float half)
{
    v -= 2.0f * half * floorf(v / (2.0f * half));
    return v > half ? 2.0f * half - v : v;
}

/* ---------------------------------------------------------------- how bright, which way round */

/* 800901EC, which each page sets; 128 is the picture as it is. */
static float strength_of(const n2o_menu *m, int page)
{
    switch (page) {
    case N2O_PAGE_ONE_PLAYER: case N2O_PAGE_SHIP: case N2O_PAGE_LEVEL_BONUS: case N2O_PAGE_LEVEL_BONUS_2: return 64.0f;
    case N2O_PAGE_START_LEVEL: case N2O_PAGE_START_LEVEL_2: case N2O_PAGE_NEXT_LEVEL: case N2O_PAGE_NAME: return 96.0f;
    case N2O_PAGE_KILL_BONUS: return 48.0f;
    case N2O_PAGE_SOUND: case N2O_PAGE_PORT: case N2O_PAGE_LOOK: case N2O_PAGE_CHEATS: return 32.0f;
    case N2O_PAGE_COMPLETE: return wave((float)m->spin, 128.0f);                 /* 8006A750 */
    default: return 128.0f;
    }
}

/* The picture turns with the wheel of the main menu and the options, and by itself behind ships and levels (n2o_page_step). */
static float turn_of(const n2o_menu *m, int page)
{
    return page == N2O_PAGE_MAIN ? (float)m->wheel[0] : page == N2O_PAGE_OPTIONS ? (float)m->wheel[1] : (float)m->turn;
}

/* On top of that one colour after another comes and goes, 0 to 63 of it in 256 steps: red, green, blue, green. */
static void color_of(const n2o_menu *m, int page, float c[3])
{
    static const uint8_t k_which[4] = { 0, 1, 2, 1 };
    const float base = strength_of(m, page), more = wave((float)m->clock, 128.0f) * 0.5f;
    for (int i = 0; i < 3; i++)
        c[i] = base + (k_which[m->clock >> 8 & 3] == i ? more : 0.0f);
}

/* ---------------------------------------------------------------- streaks that run out of the middle */

typedef struct { const art_part *part; float clock, color[3]; } streaks_of;

/* A piece of ring from angle a to b. Across the sectors the picture goes to and fro (from, to: texels), outward it runs,
 * 32 texels from one ring to the next, faster on one side. */
static void streak(const streaks_of *k, int ring, int s, const float angle[2], const float across[2])
{
    const float outer = 256.0f / (float)(1 << ring);
    /* 80062284: every other sector loses red, each a little more than the one before */
    const float less = s & 1 ? 0.0f : floorf(k->color[0] / 16.0f) * (float)(s / 2), c[3] = { k->color[0] - less, k->color[1], k->color[2] };
    const float top = wave(k->clock / 128.0f, 63.0f);                           /* slides on, where the original jumped by a texel */
    const float run = k->clock + (float)(32 * ring + (s < SECTORS / 2 ? SECTORS - s : s)), u = run - 128.0f * floorf(run / 128.0f);
    float p[4][2], uv[4][2];
    for (int i = 0; i < 4; i++) {
        around(p[i], angle[i & 1], i & 2 ? outer * 0.5f : outer);
        const float along = u + (i & 2 ? 32.0f : 0.0f);
        uv[i][0] = k->part->u0 + (k->part->u1 - k->part->u0) * along / 160.0f;
        uv[i][1] = k->part->v0 + (k->part->v1 - k->part->v0) * (top + across[i & 1]) / 160.0f;
    }
    quad((const float (*)[2])p, (const float (*)[2])uv, c, 128.0f);
}

static void streaks(const n2o_menu *m, int page, const art_part *part)
{
    static const float k_across[5] = { 0.0f, 15.0f, 31.0f, 15.0f, 0.0f };
    const int size = 4096 / SECTORS, turn = (int)turn_of(m, page);
    streaks_of k = { .part = part, .clock = (float)m->clock };
    color_of(m, page, k.color);
    for (int ring = 0; ring < RINGS; ring++)
        for (int s = 0; s < SECTORS; s++) {
            const float from = (float)((turn + s * size) & 4095);
            streak(&k, ring, s, (const float[2]){ from, from + (float)size }, (const float[2]){ k_across[s & 3], k_across[(s & 3) + 1] });
        }
    /* the hole in the middle, 8006248C */
    const float u0 = part->u0, v0 = part->v0, du = (part->u1 - part->u0) * 0.2f, dv = (part->v1 - part->v0) * 0.2f;
    quad((const float[4][2]){ { MIDDLE - 8.0f, 112.0f }, { MIDDLE + 8.0f, 112.0f }, { MIDDLE - 8.0f, 128.0f }, { MIDDLE + 8.0f, 128.0f } },
         (const float[4][2]){ { u0, v0 }, { u0, v0 + dv }, { u0 + du, v0 }, { u0 + du, v0 + dv } }, k.color, 128.0f);
}

/* ---------------------------------------------------------------- lines and rings of light */

/* 80083DA0: rows of soft points on rings that grow; radius, from, to, brightness. Where both ends are one it is a single point. */
static const struct { uint8_t radius; uint16_t from, to; uint8_t light; } k_arc[ARCS] = {
    { 64, 1820, 2730, 128 }, { 57, 1592, 1820, 128 }, { 64, 2730, 2730, 128 }, { 67, 2730, 2730, 128 }, { 70, 2730, 2730, 128 },
    { 72, 2730, 2730, 128 }, { 74, 2730, 2730, 128 }, { 57, 1820, 1820, 128 }, { 61, 1820, 1820, 128 }, { 59, 1820, 1820, 128 },
    { 50, 2048, 2673, 128 }, { 62, 1479, 1706, 32 }, { 40, 1592, 4551, 32 }, { 42, 1592, 1592, 32 }, { 44, 1592, 1592, 32 },
    { 46, 1592, 1592, 32 }, { 48, 1592, 1592, 32 }, { 42, 455, 455, 32 }, { 44, 455, 455, 32 }, { 46, 455, 455, 32 },
    { 48, 455, 455, 32 }, { 50, 455, 682, 32 }, { 63, 512, 682, 32 }, { 59, 512, 682, 32 }, { 50, 1365, 1592, 32 },
    { 55, 3072, 4096, 32 }, { 59, 3640, 4209, 32 }, { 61, 113, 113, 32 }, { 63, 113, 341, 32 }, { 70, 3515, 4096, 32 },
    { 70, 3072, 3356, 32 }, { 100, 0, 4096, 8 },
};

/* 80061C50. A row of points a pixel and a half apart looks like a soft line, and is drawn as one: the middle row of the
 * point's picture, 1.74 times as bright because that many of them lie over each other. */
static void arcs(const n2o_menu *m, float turn)
{
    const art_part dot = n2o_art_image(PICTURE_DOT);
    const float du = dot.u1 - dot.u0, dv = dot.v1 - dot.v0;
    for (int k = 0; k < ARCS; k++) {
        const float r = k_arc[k].radius == 100 ? 100.0f : (float)(((k_arc[k].radius + m->clock - 32) & 63) + 32);
        const int span = k_arc[k].to - k_arc[k].from;
        const float fading = r > 88.0f && r < 100.0f ? (96.0f - r) / 8.0f : 1.0f;    /* the original's vanish at once */
        const float light = (float)k_arc[k].light * fading * (span ? 1.74f : 1.0f), c[3] = { light, light, light };
        const float from = 2048.0f - ((float)k_arc[k].from - 2.0f * turn);           /* 80061D2C has y the other way up */
        float p[4][2], uv[4][2];
        for (int i = 0; i < 4; i++) {
            uv[i][0] = dot.u0 + du * (i & 1 ? 1.0f : 0.0f);
            uv[i][1] = span ? dot.v0 + dv * 0.375f : dot.v0 + dv * (i & 2 ? 1.0f : 0.0f);
        }
        if (!span) {
            float at[2];
            around(at, from, r);
            for (int i = 0; i < 4; i++) {
                p[i][0] = at[0] + (i & 1 ? 2.0f : -2.0f);
                p[i][1] = at[1] + (i & 2 ? 2.0f : -2.0f);
            }
            quad((const float (*)[2])p, (const float (*)[2])uv, c, 128.0f);
            continue;
        }
        const int steps = span / ARC_STEP + 1;
        for (int s = 0; s < steps; s++) {
            for (int i = 0; i < 4; i++)
                around(p[i], from - (float)span * (float)(s + (i >> 1)) / (float)steps, i & 1 ? r + 2.5f : r - 1.5f);
            quad((const float (*)[2])p, (const float (*)[2])uv, c, 128.0f);
        }
    }
}

/* 80061E34: lines out of the middle, 128 long; six darken what is behind them and three brighten it. */
static void spokes(float turn, int first, int count)
{
    static const uint16_t k_at[9] = { 0x800, 0xAAA, 0xB1C, 0xC00, 0x271, 0, 0x71C, 0xD1C, 0x155 };
    static const float k_none[3] = { 0.0f, 0.0f, 0.0f }, k_bright[3] = { 128.0f, 128.0f, 128.0f };
    for (int k = first; k < first + count; k++) {
        const float a = 2048.0f - ((float)k_at[k] - 2.0f * turn);
        float p[4][2];
        around(p[0], a + 1024.0f, 0.6f);
        around(p[1], a - 1024.0f, 0.6f);
        around(p[2], a + 6.0f, 128.0f);
        around(p[3], a - 6.0f, 128.0f);
        quad((const float (*)[2])p, NULL, k_bright, 255.0f);
        for (uint32_t i = back.vertices - 2; i < back.vertices; i++)
            for (int n = 0; n < 3; n++)
                back.v[i].color[n] = (uint8_t)k_none[n];
    }
}

/* ---------------------------------------------------------------- to the renderer */

typedef struct { uint32_t end; n2o_texture texture; n2o_blend blend; } back_part;

static void back_draw(n2o_scene *out, const back_part *part, int parts)
{
    const n2o_mesh mesh = rd_mesh_dynamic(back.v, back.vertices, back.index, back.indices);
    uint32_t from = 0;
    for (int i = 0; mesh && i < parts && out->flat_count < N2O_SCENE_FLAT; from = part[i++].end)
        out->flat[out->flat_count++] = (n2o_draw){ .mesh = mesh, .texture = part[i].texture, .first_index = from, .index_count = part[i].end - from,
            .blend = (uint8_t)part[i].blend, .flags = N2O_DRAW_TWO_SIDED, .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = n2o_mat_identity() };
}

/* The page before a bonus stage has that stage's sky already, 800624FC (sky.c): five plain rings, each 25 darker than the one
 * before, and a black middle. */
static void funnel(const n2o_menu *m, const art_part *part)
{
    static const float k_across[5] = { 0.0f, 15.0f, 31.0f, 15.0f, 0.0f }, k_black[3] = { 0.0f, 0.0f, 0.0f };
    static const uint8_t k_which[4] = { 0, 1, 2, 1 };
    const float clock = (float)m->clock, top = wave(clock / 128.0f, 64.0f), more = wave(clock, 128.0f) * 0.5f;
    for (int ring = 0; ring < RINGS; ring++) {
        const float outer = 256.0f / (float)(1 << ring), run = clock + (float)(32 * ring), u = run - 128.0f * floorf(run / 128.0f);
        float c[3];
        for (int i = 0; i < 3; i++)
            c[i] = 128.0f - 25.0f * (float)ring + (k_which[m->clock >> 8 & 3] == i ? more : 0.0f);
        for (int s = 0; s < SECTORS; s++) {
            float p[4][2], uv[4][2];
            for (int i = 0; i < 4; i++) {
                around(p[i], (float)((s + (i & 1)) * (4096 / SECTORS)), i & 2 ? outer * 0.5f : outer);
                uv[i][0] = part->u0 + (part->u1 - part->u0) * (u + (i & 2 ? 32.0f : 0.0f)) / 160.0f;
                uv[i][1] = part->v0 + (part->v1 - part->v0) * (top + k_across[(s & 3) + (i & 1)]) / 160.0f;
            }
            quad((const float (*)[2])p, (const float (*)[2])uv, c, 128.0f);
        }
    }
    quad((const float[4][2]){ { MIDDLE - 8.0f, 112.0f }, { MIDDLE + 8.0f, 112.0f }, { MIDDLE - 8.0f, 128.0f }, { MIDDLE + 8.0f, 128.0f } }, NULL, k_black, 128.0f);
}

/* About 1,300 vertices in four draws. */
void n2o_ink_backdrop(const n2o_menu *m, int page, n2o_scene *out)
{
    const art_part part = n2o_art_backdrop((page == N2O_PAGE_ENTER_BONUS ? m->next_stage : page) & 15);
    const float turn = turn_of(m, page);
    back.vertices = back.indices = 0;
    if (page == N2O_PAGE_ENTER_BONUS) {
        funnel(m, &part);
        back_draw(out, &(back_part){ back.indices, part.texture, N2O_BLEND_OPAQUE }, 1);
        return;
    }
    streaks(m, page, &part);
    back_part parts[4] = { { back.indices, part.texture, N2O_BLEND_OPAQUE } };
    spokes(turn, 0, 6);
    parts[1] = (back_part){ back.indices, 0, N2O_BLEND_SUB };
    spokes(turn, 6, 3);
    parts[2] = (back_part){ back.indices, 0, N2O_BLEND_ADD };
    arcs(m, turn);
    parts[3] = (back_part){ back.indices, n2o_art_image(PICTURE_DOT).texture, N2O_BLEND_ADD };
    back_draw(out, parts, 4);
}

/* ---------------------------------------------------------------- the title: 80060930 */

/* The demo is seen through a window of 208 x 140, and round it lies the backdrop as three frames, one in another (800613EC): 48
 * pieces, the picture forth and back from one to the next, running inward. */
enum { WINDOW_X = 80, WINDOW_Y = 50 };
static float screen_x(float x)              /* of the original's 368, y as it is; the outer edge goes to that of a wider screen */
{
    int w = 0, h = 0;
    rd_size(&w, &h);
    const float half = h > 0 ? 120.0f * (float)w / (float)h : 184.0f;
    return MIDDLE + (fabsf(x) >= 184.0f && half > 184.0f ? x / 184.0f * half : x);
}

static void frames(const n2o_menu *m, const art_part *part)
{
    static const float k_x[4] = { 184.0f, 144.0f, 117.0f, 104.0f }, k_y[4] = { 120.0f, 95.0f, 78.0f, 70.0f };
    static const uint8_t k_which[4] = { 0, 1, 2, 1 };
    const float clock = (float)m->clock, across = wave((clock + 64.0f) / 128.0f, 128.0f), more = wave(clock, 128.0f) * 0.25f;
    float c[3];
    for (int i = 0; i < 3; i++)
        c[i] = 64.0f + (k_which[m->clock >> 8 & 3] == i ? more : 0.0f);
    for (int ring = 0; ring < 3; ring++) {
        const float run = clock + 32.0f * (float)ring, u = run - 128.0f * floorf(run / 128.0f);
        for (int side = 0; side < 4; side++)
            for (int s = 0; s < 8; s++) {
                float p[4][2], uv[4][2];
                for (int i = 0; i < 4; i++) {
                    const int in = ring + (i >> 1);
                    const float along = (float)(s + (i & 1)) * 0.25f - 1.0f, out = side & 1 ? 1.0f : -1.0f;
                    p[i][0] = screen_x(side < 2 ? along * k_x[in] : out * k_x[in]);
                    p[i][1] = 120.0f + (side < 2 ? out * k_y[in] : along * k_y[in]);
                    uv[i][0] = part->u0 + (part->u1 - part->u0) * (u + (i & 2 ? 32.0f : 0.0f)) / 160.0f;
                    uv[i][1] = part->v0 + (part->v1 - part->v0) * (across + ((s + i) & 1 ? 23.0f : 0.0f)) / 160.0f;
                }
                quad((const float (*)[2])p, (const float (*)[2])uv, c, 128.0f);
            }
    }
}

/* 80060F50: a gilt edge, picture 92 along each side, fading inward over a shadow. */
static void edge(const art_part *part, float wide, float light)
{
    for (int side = 0; side < 4; side++) {
        float p[4][2];
        for (int i = 0; i < 4; i++) {
            const float in = i & 2 ? wide : 0.0f, along = i & 1 ? 1.0f : -1.0f, out = side & 1 ? 1.0f : -1.0f;
            const float w = (float)(184 - WINDOW_X) - in, h = (float)(120 - WINDOW_Y) - in;
            p[i][0] = MIDDLE + (side < 2 ? along : out) * w;
            p[i][1] = 120.0f + (side < 2 ? out : along) * h;
        }
        const float uv[4][2] = { { part->u0, part->v0 }, { part->u1, part->v0 }, { part->u0, part->v1 }, { part->u1, part->v1 } }, c[3] = { light, light, light };
        const uint32_t from = back.vertices;
        quad((const float (*)[2])p, uv, c, part->texture ? 128.0f : 255.0f);
        for (uint32_t i = from + 2; i < back.vertices; i++)
            memset(back.v[i].color, 0, 3);
    }
}

/* A wasp as large as the window flies about in front of it. It comes from afar, hovers and wanders for as long as chance
 * wants, turns away and is gone for a while. Steps of the menu's clock; what chance says is of no consequence to the game. */
typedef enum { WASP_COMES, WASP_LEAVES, WASP_HOVERS, WASP_AWAY } wasp_does;      /* 8009045C */
static struct { uint32_t clock; bool there; wasp_does does; int time, beat, wait, x, y, z, vx, vy, turn, roll; uint16_t chance; } wasp;

static int wasp_choice(int at, int low, int high)       /* 0-7: 3 turns it back at one end, 0 at the other */
{
    if (at > high || at <= low)
        return at > high ? 3 : 0;
    wasp.chance = n2o_random(wasp.chance);
    return wasp.chance >> 4 & 7;
}

static void wasp_step(void)
{
    static const int8_t k_climb[8] = { 5, 10, 2, -5, -10, -2, 1, -1 };
    wasp.time += 5;
    wasp.beat += 5;
    if (wasp.roll)
        wasp.roll = wasp.roll + 40 > 4096 ? 0 : wasp.roll + 40;
    switch (wasp.does) {
    case WASP_COMES:
        wasp.turn = (int)wave((float)(wasp.time * 2), 256.0f) - 128;
        if (wasp.z < 1024)
            wasp.does = WASP_HOVERS;
        else
            wasp.z -= 50;
        break;
    case WASP_HOVERS: {
        if (wasp.wait > 100) {
            wasp.vy = k_climb[wasp_choice(wasp.y, -117, 484)];
            wasp.wait = 0;
        }
        wasp.y += wasp.vy;
        wasp.wait += 5;
        const int was = wasp.vx;
        if (wasp.time > 200) {
            const int choice = wasp_choice(wasp.x, -17, 384);
            wasp.does = choice > 5 ? WASP_LEAVES : WASP_HOVERS;
            wasp.vx = choice > 5 ? was : choice < 3 ? 5 : -5;
            wasp.time = 0;
        }
        wasp.x += was;
        break;
    }
    case WASP_LEAVES:
        wasp.turn -= (wasp.turn + 2048) >> 4;
        if (wasp.z < 3801) {
            wasp.z += 50;
            break;
        }
        wasp.chance = n2o_random(wasp.chance);
        wasp.wait = wasp.chance & 2047;
        wasp.does = WASP_AWAY;
        break;
    case WASP_AWAY:
        if (wasp.wait >= wasp.time)
            break;
        wasp.does = WASP_COMES;
        wasp.roll = 1;
        wasp.y = -wasp.y;
        break;
    }
}

static void draw_wasp(const n2o_menu *m, n2o_scene *out)
{
    const uint32_t steps = m->clock - wasp.clock;
    wasp.clock = m->clock;
    if (!wasp.there || steps > 8) {         /* the page has just opened */
        const uint16_t chance = (uint16_t)(wasp.chance ^ m->clock);
        memset(&wasp, 0, sizeof wasp);
        wasp.there = true;
        wasp.clock = m->clock;
        wasp.chance = chance;
        wasp.z = 3800;
        wasp.does = WASP_LEAVES;
    } else
        for (uint32_t i = 0; i < steps; i++)
            wasp_step();
    if (wasp.z >= 3600)
        return;
    n2o_frame f = { { (float)wasp.x, (float)-wasp.y, (float)wasp.z }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    f = n2o_turn_z(n2o_turn_y_axis(f, (float)(wasp.turn + 2048)), (float)wasp.roll);
    n2o_flat_model_as(out, 0x4C, &f, (float)(4000 - wasp.z) / 4096.0f, (float)wasp.beat);
}

void n2o_ink_window(const n2o_menu *m, n2o_scene *out)
{
    const art_part part = n2o_art_image(PICTURE_BACKDROP), gilt = n2o_art_image(PICTURE_GILT), none = { 0 };
    back.vertices = back.indices = 0;
    frames(m, &part);
    back_part parts[3] = { { back.indices, part.texture, N2O_BLEND_OPAQUE } };
    edge(&none, 10.0f, 160.0f);
    parts[1] = (back_part){ back.indices, 0, N2O_BLEND_SUB };
    edge(&gilt, 9.0f, 128.0f);
    parts[2] = (back_part){ back.indices, gilt.texture, N2O_BLEND_ADD };
    back_draw(out, parts, 3);
    draw_wasp(m, out);
}
