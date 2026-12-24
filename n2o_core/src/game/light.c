/* Module 6: the light and the shadow that each thing throws on the wall round it: the functions that 8003B210 puts into the table
 * by type. The original changes whole points of whole rings: its ring is the last one before the thing, which is half a segment
 * behind it on the average, so that is where the light is here, between two rings and two points. */
#include "view_local.h"

/* Ring by ring along the tube, column by column round it, from where the thing is. */
typedef struct { float ring, column; } spot;
static void add(const spot *p, float k, float i, float r, float g, float b) { n2o_light_add(p->ring + k, p->column + i, r, g, b); }
static void shade(const spot *p, float k, float i, float r, float g, float b) { n2o_light_shade(p->ring + k, p->column + i, r, g, b); }

static float wave(float v, float half)      /* 0 .. half .. 0 */
{
    v -= 2.0f * half * floorf(v / (2.0f * half));
    return v > half ? 2.0f * half - v : v;
}
static float smaller(float a, float b) { return a < b ? a : b; }

/* ---------------------------------------------------------------- patterns */

static void star(const spot *p, float k, float r, float g, float b, float sides)
{
    add(p, k, 0.0f, r, g, b);
    add(p, k, -1.0f, r * sides, g * sides, b * sides);
    add(p, k, 1.0f, r * sides, g * sides, b * sides);
}

/* The middle, then `count` points to each side that begin with `first` and lose `less` each. */
static void fan(const spot *p, float k, const float middle[3], const float first[3], const float less[3], int count)
{
    add(p, k, 0.0f, middle[0], middle[1], middle[2]);
    for (int i = 0; i < count; i++) {
        const float n = (float)i, r = first[0] - less[0] * n, g = first[1] - less[1] * n, b = first[2] - less[2] * n;
        if (r <= 0.0f && g <= 0.0f && b <= 0.0f)
            return;
        add(p, k, n + 1.0f, n2o_clamp(r, 0.0f, 255.0f), n2o_clamp(g, 0.0f, 255.0f), n2o_clamp(b, 0.0f, 255.0f));
        add(p, k, -n - 1.0f, n2o_clamp(r, 0.0f, 255.0f), n2o_clamp(g, 0.0f, 255.0f), n2o_clamp(b, 0.0f, 255.0f));
    }
}

/* As wide as `wide`, `strong` a point in the middle, and falling to nothing at the edge; how much of it green and blue get. */
static void hill(const spot *p, float k, float wide, float strong, float green, float blue, bool white)
{
    const float most = smaller(wide * strong, 255.0f);
    if (wide <= 0.0f)
        return;
    add(p, k, 0.0f, most, white ? most : most * green, white ? most : most * blue);
    for (int i = 1; (float)i < wide; i++) {
        const float a = smaller((wide - (float)i) * strong, 255.0f);
        add(p, k, (float)i, a, a * green, a * blue);
        add(p, k, (float)-i, a, a * green, a * blue);
    }
}

/* Diamonds, n whole steps from the middle; a growing one is mixed from two. */
static void diamond(const spot *p, int n, int widest, float r, float g, float b)
{
    for (int k = -n; k <= n && r + g + b > 0.0f; k++) {
        const int i = n - (k < 0 ? -k : k);
        if (i > widest)
            continue;
        add(p, (float)k, (float)i, r, g, b);
        if (i)
            add(p, (float)k, (float)-i, r, g, b);
    }
}

/* 8008F2A4: bursts. Eight pictures of 32 of the timer each: a bright diamond in a dim one, 0 0 1 2 3 3 4 4 steps large. */
static void burst(const spot *p, float t, bool green)
{
    static const float k_size[10] = { 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 3.0f, 4.0f, 4.0f, 4.0f, 4.0f };
    const float at = n2o_clamp(t / 32.0f - 0.5f, 0.0f, 8.0f), end = n2o_clamp((262.0f - t) / 24.0f, 0.0f, 1.0f);
    const float size = n2o_lerp(k_size[(int)at], k_size[(int)at + 1], at - floorf(at));
    for (int i = 0; i < 2; i++) {
        const int n = (int)size + i;
        const float by = end * (i ? size - floorf(size) : 1.0f - (size - floorf(size))), other = green ? 0.0f : 1.0f;
        diamond(p, n, 3, 100.0f * by * other, (green ? 100.0f : 70.0f) * by, 0.0f);
        diamond(p, n + 1, 3, 60.0f * by * other, (green ? 60.0f : 10.0f) * by, 0.0f);
    }
}

/* Steps through `count` pictures of points, given as ring, column; each is there fully in the middle of its time. */
typedef struct { int8_t ring, column; uint8_t light; } cell;
static void pictures(const spot *p, const cell *const *picture, const uint8_t *cells, int count, float at, float r, float g, float b)
{
    at -= (float)count * floorf(at / (float)count);
    const int now = (int)at % count, next = (now + 1) % count;
    const float part = at - floorf(at);
    for (int k = 0; k < 2; k++) {
        const int n = k ? next : now;
        const float by = (k ? part : 1.0f - part) / 255.0f;
        for (int i = 0; i < cells[n]; i++) {
            const cell *c = &picture[n][i];
            add(p, c->ring, c->column, r * by * (float)c->light, g * by * (float)c->light, b * by * (float)c->light);
        }
    }
}

/* ---------------------------------------------------------------- shadows */

static void shadow(const spot *p, float middle)                                  /* 800386C0; the wasp's is darker: 80038B44 */
{
    shade(p, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f);
    shade(p, 1.0f, 0.0f, middle, middle, middle);
    shade(p, 1.0f, -1.0f, 0.5f, 0.5f, 0.5f);
    shade(p, 1.0f, 1.0f, 0.5f, 0.5f, 0.5f);
    shade(p, 2.0f, 0.0f, 0.5f, 0.5f, 0.5f);
}

static void red_shadow(const spot *p)                                            /* 8003855C: keeps the red */
{
    shade(p, 0.0f, 0.0f, 1.0f, 0.25f, 0.25f);
    shade(p, 1.0f, 0.0f, 1.0f, 0.5f, 0.5f);
    shade(p, 1.0f, -1.0f, 1.0f, 0.5f, 0.5f);
    shade(p, 1.0f, 1.0f, 1.0f, 0.5f, 0.5f);
}

/* ---------------------------------------------------------------- things */

static void light_ship(const spot *p, float ticks)                               /* 8003B0C8 */
{
    const float red = 80.0f - 8.0f * (ticks - 8.0f * floorf(ticks / 8.0f));
    add(p, 1.0f, 0.0f, red, 0.0f, 0.0f);
    star(p, 0.0f, red, 30.0f, 0.0f, 0.5f);
    add(p, -1.0f, 0.0f, red * 0.5f, 0.0f, 0.0f);
}

static void light_laser(const spot *p, float timer, bool second)                 /* 8003AEE8, 8003AFD8 */
{
    const float beat = 120.0f - 16.0f * (timer - 8.0f * floorf(timer / 8.0f));
    star(p, 0.0f, second ? 0.0f : beat, second ? beat : 60.0f, second ? 90.0f : 0.0f, 0.5f);
}

static void light_bolt(const spot *p, float state)                               /* 80035C00: along the termite's lightning */
{
    static const float k_beside[4] = { -1.0f, 0.0f, 1.0f, 0.0f };
    float s = state;
    for (float back = 3.0f, left = state / 16.0f; left > 0.0f && back < 25.0f; back += 1.0f, left -= 1.0f) {
        s -= s > 12.0f ? 12.0f : 0.0f;
        const float beside = k_beside[(int)(s / 8.0f) & 3];
        add(p, -back, beside, 128.0f, 128.0f, 255.0f);
        add(p, -back, beside - 1.0f, 0.0f, 0.0f, 50.0f);
        add(p, -back, beside + 1.0f, 0.0f, 0.0f, 50.0f);
    }
}

static void light_mine(const spot *p, float t)                                   /* 80037388, 8008F418 */
{
    static const cell k_0[] = { { 0, 0, 60 } }, k_1[] = { { 0, 0, 30 }, { -1, 0, 60 }, { 1, 0, 60 }, { 0, -1, 60 }, { 0, 1, 60 } },
        k_2[] = { { -1, 0, 30 }, { 1, 0, 30 }, { 0, -1, 30 }, { 0, 1, 30 }, { -2, 0, 60 }, { -1, 1, 60 }, { -1, -1, 60 }, { 0, 2, 60 } },
        k_3[] = { { 0, 0, 60 }, { -1, 0, 30 }, { 1, 0, 30 }, { 0, -1, 30 }, { 0, 1, 30 } }, k_4[] = { { 0, 0, 80 } },
        k_5[] = { { 0, 0, 40 }, { -1, 0, 80 }, { 1, 0, 80 }, { 0, -1, 80 }, { 0, 1, 80 } },
        k_6[] = { { -1, 0, 40 }, { 1, 0, 40 }, { 0, -1, 40 }, { 0, 1, 40 }, { -2, 0, 80 }, { -1, 1, 80 }, { -1, -1, 80 }, { 0, 2, 80 } },
        k_7[] = { { 0, 0, 80 }, { -1, 0, 40 }, { 1, 0, 40 }, { 0, -1, 40 }, { 0, 1, 40 } };
    static const cell *const k_picture[8] = { k_0, k_1, k_2, k_3, k_4, k_5, k_6, k_7 };
    static const uint8_t k_cells[8] = { 1, 5, 8, 5, 1, 5, 8, 5 };
    pictures(p, k_picture, k_cells, 8, t / 4.0f, 0.0f, 0.0f, 255.0f);
}

static void light_coin(const spot *p, float t)                                   /* 8003745C, 8008F478 */
{
    static const cell k_0[] = { { 0, 0, 80 }, { -1, 0, 50 } }, k_1[] = { { 0, 0, 80 }, { 0, 1, 50 }, { -1, 1, 30 } },
        k_2[] = { { 0, 0, 80 }, { 0, -1, 30 }, { 0, 1, 30 } }, k_3[] = { { 0, 0, 80 }, { 0, -1, 50 }, { -1, -1, 30 } };
    static const cell *const k_picture[4] = { k_0, k_1, k_2, k_3 };
    static const uint8_t k_cells[4] = { 2, 3, 3, 3 };
    shade(p, 1.0f, 0.0f, 0.5f, 0.5f, 0.5f);                                      /* and its shadow */
    shade(p, 2.0f, 0.0f, 0.25f, 0.25f, 0.25f);
    pictures(p, k_picture, k_cells, 4, t / 256.0f, 255.0f, 255.0f, 0.0f);
}

static void light_crate(const spot *p, float spin)                               /* 80036FF0, 8008F320: opens and closes */
{
    static const cell k_0[] = { { 1, 0, 50 }, { -1, 0, 50 }, { 0, -1, 50 }, { 0, 1, 50 } },
        k_1[] = { { -1, -1, 50 }, { -1, 0, 50 }, { -1, 1, 50 }, { 0, -1, 50 }, { 0, 1, 50 }, { 1, -1, 50 }, { 1, 0, 50 }, { 1, 1, 50 } },
        k_2[] = { { 0, -2, 50 }, { -1, -1, 50 }, { -2, 0, 50 }, { -1, 1, 50 }, { 0, 2, 50 }, { 1, -1, 50 }, { 2, 0, 50 }, { 1, 1, 50 } },
        k_3[] = { { -2, -1, 50 }, { -2, 0, 50 }, { -2, 1, 50 }, { 2, -1, 50 }, { 2, 0, 50 }, { 2, 1, 50 }, { -1, 2, 50 }, { 0, 2, 50 }, { 1, 2, 50 },
                  { -1, -2, 50 }, { 0, -2, 50 }, { 1, -2, 50 } };
    static const cell *const k_picture[8] = { k_0, k_1, k_2, k_3, k_3, k_2, k_1, k_0 };
    static const uint8_t k_cells[8] = { 4, 8, 8, 12, 12, 8, 8, 4 };
    pictures(p, k_picture, k_cells, 8, spin / 16.0f, 255.0f, 255.0f, 255.0f);
}

static void light_disc(const spot *p, float spin)                                /* 800370EC, 8008F370: goes round */
{
    static const cell k_0[] = { { 0, -1, 50 }, { -1, -2, 50 }, { -2, -1, 50 }, { -2, 0, 50 }, { -2, 1, 50 } },
        k_1[] = { { 1, 0, 50 }, { 2, -1, 50 }, { 1, -2, 50 }, { 0, -2, 50 }, { -1, -2, 50 } },
        k_2[] = { { 0, 1, 50 }, { 1, 2, 50 }, { 2, 1, 50 }, { 2, 0, 50 }, { 2, -1, 50 } },
        k_3[] = { { -1, 0, 50 }, { -2, 1, 50 }, { -1, 2, 50 }, { 1, 2, 50 }, { 2, 2, 50 } };
    static const cell *const k_picture[4] = { k_0, k_1, k_2, k_3 };
    static const uint8_t k_cells[4] = { 5, 5, 5, 5 };
    pictures(p, k_picture, k_cells, 4, spin / 16.0f, 255.0f, 255.0f, 0.0f);
}

static void light_drill(const spot *p, float state)                              /* 80036124, 8008F4B4: three colours go round it */
{
    static const int8_t k_at[12][2] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 }, { 0, 2 }, { 1, 1 }, { 2, 0 }, { 1, -1 }, { 0, -2 }, { -1, -1 }, { -2, 0 }, { -1, 1 } };
    for (int i = 0; i < 12; i++) {
        const int hue = ((int)(state / 64.0f) + i) % 3;
        add(p, k_at[i][0], k_at[i][1], hue == 0 ? 64.0f : 0.0f, hue == 1 ? 64.0f : 0.0f, hue == 2 ? 64.0f : 0.0f);
    }
}

static void light_egg(const spot *p, bool back)                                  /* 8003AD58: more on the side it turns to */
{
    const float way = back ? -1.0f : 1.0f;
    add(p, 0.0f, 0.0f, 15.0f, 0.0f, 0.0f);
    add(p, 1.0f, 0.0f, 30.0f, 0.0f, 40.0f);
    add(p, 1.0f, -way, 15.0f, 0.0f, 20.0f);
    add(p, 1.0f, way, 15.0f, 0.0f, 80.0f);
    add(p, 2.0f, 0.0f, 30.0f, 0.0f, 0.0f);
}

/* ---------------------------------------------------------------- weapons */

static void light_lightning(const spot *p, int model)                            /* 800377F8 */
{
    static const uint8_t k_wide[6] = { 2, 4, 6, 7, 5, 3 };                       /* 8008F45C + 60: its pictures count from 60 to 65 */
    const float wide = (float)k_wide[model < 60 ? 0 : model > 65 ? 5 : model - 60];
    hill(p, 0.0f, wide, 16.0f, 1.0f, 1.0f, true);
    hill(p, 1.0f, wide, 32.0f, 1.0f, 1.0f, true);
}

static void light_chain_shot(const spot *p, float t)                             /* 80037AD8 */
{
    static const uint8_t k_bright[4] = { 0x34, 0xC8, 0x80, 0x20 };               /* 8008F4A0 */
    const float apart = wave(t, 8.0f) * 0.5f;
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 4; i++)
            for (int side = -1; side <= 1; side += 2)
                add(p, (float)k, (float)side * (apart + (float)i), (float)k_bright[i], 0.0f, (float)k_bright[i] * 0.5f);
}

static void light_firewall(const spot *p, float t, float ahead)                  /* 80038010 */
{
    static const float k_at[5] = { 0.0f, -1.0f, 1.0f, -2.0f, -3.0f }, k_by[5] = { 1.0f, 1.0f, 0.5f, 0.5f, 0.25f };
    const float red = smaller(t * 16.0f, 250.0f) - ahead * 8.0f;
    for (int i = 0; red > 0.0f && i < 5; i++)
        n2o_light_ring(p->ring + k_at[i], red * k_by[i], red * 0.5f * k_by[i], 0.0f);
}

static void light_orbit(const spot *p, float t, bool left)                       /* 80037270: drags its light behind it */
{
    const float age = -t, most = age > 5220.0f ? 418.0f - age / 32.0f : 255.0f, count = smaller(age / 128.0f + 1.0f, 8.0f);
    for (int i = 0; (float)i < count; i++)
        if (most > 31.0f * (float)i)
            add(p, 0.0f, left ? (float)-i : (float)i, (most - 31.0f * (float)i) * smaller(count - (float)i, 1.0f), 0.0f, 0.0f);
}

/* ---------------------------------------------------------------- effects */

static void light_crash(const spot *p, float t)                                  /* 80036760: white in the middle, orange beside it */
{
    static const uint8_t k_wide[4] = { 6, 3, 5, 4 };                             /* 8008F2C4 */
    static const float k_strong[3] = { 32.0f, 64.0f, 32.0f };
    const float wide = t < 10.0f ? t * 0.5f + 2.0f : t < 91.0f ? (float)k_wide[(int)(t * 0.25f) & 3] : (100.0f - t) * 0.5f + 2.0f;
    const int now = (int)t, lean = !(now & 1) ? 0 : now & 2 ? -1 : 1;
    for (int k = 0; k < 3; k++) {
        const spot at = { p->ring, p->column - (float)(lean * (k + 1)) };
        hill(&at, (float)(k - 2), wide - (float)k, k_strong[k], 0.5f, 1.0f / 3.0f, true);
    }
}

/* 80037BF8: a wave of yellow both ways along the tube, bent by the points of the wall, and a blue patch where it began. The
 * original adds to the blue of the point before, not of the point itself, so the patch gets stronger from one side to the other. */
static void light_chain(const spot *p, float t)
{
    static const uint8_t k_wide[5] = { 1, 2, 3, 4, 2 };
    const float blue = t > 128.0f ? 256.0f - t : t, yellow = (t < 2.0f ? 255.0f : 128.0f) * n2o_clamp((255.0f - t) / 16.0f, 0.0f, 1.0f), away = t / 8.0f;
    for (int k = 0; k < 5 && blue > 0.0f; k++) {
        float sum = 0.0f;
        for (int i = -k_wide[k]; i <= k_wide[k]; i++) {
            sum += i == k_wide[k] || i == -k_wide[k] ? blue : blue * 2.0f;
            add(p, (float)(k - 2), (float)i, 0.0f, 0.0f, smaller(sum, 255.0f));
        }
    }
    for (int i = 0; i < 16; i++) {
        const float bent = wave((float)i + 4.5f, 8.0f) - 4.5f;
        n2o_light_add(p->ring + bent - away, (float)i, yellow, yellow, 0.0f);
        n2o_light_add(p->ring + bent + away, (float)i, yellow, yellow, 0.0f);
    }
}

/* 80038CC8 means whole rings and lights only the first point of each, wherever the wasp is. So does this. */
static void light_wasp(const spot *p, float s, bool shot)
{
    const float n = s / 8.0f + 1.0f, out = n < 16.0f ? 0.0f : (n - 15.0f) * 2.0f, by = 255.0f * n2o_clamp((300.0f - s) / 30.0f, 0.0f, 1.0f);
    const float at[4] = { out, out + 2.0f, out + 4.0f, 3.0f - out };
    for (int i = 0; i < 4; i++)
        n2o_light_add(p->ring + at[i], 0.0f, shot ? by : 0.0f, shot ? 0.0f : by, 0.0f);
}

static void light_ladybug(const spot *p, float s)                                /* 8003642C */
{
    if (s < 75.0f) {
        burst(p, s, false);
        return;
    }
    const float bright = s < 203.0f ? s - 75.0f : 128.0f - 6.4f * (s - 203.0f);  /* the original's goes out at once */
    const int wide = ((int)(s - 75.0f) / 32 + 1) / 2;
    for (int k = -wide; k <= wide && bright > 0.0f; k++) {
        const float by = bright / (float)(1 << (k < 0 ? -k : k));
        n2o_light_ring(p->ring + (float)k, by * 2.0f > 255.0f ? 255.0f : by * 2.0f, by, by * 0.5f);
    }
}

static void light_tarantula(const spot *p, float s)                              /* 80036B54, 8008F2C8 */
{
    static const int8_t k_at[8] = { 0, 1, -1, 2, 0, 1, -1, 2 };
    const float flicker = (int)s >> ((int)s & 8 ? 2 : 3) & 2 ? -1.0f : 0.0f, by = n2o_clamp((300.0f - s) / 30.0f, 0.0f, 1.0f);
    for (int i = 0; i < 8; i++)
        add(p, i < 4 ? 0.0f : 1.0f, (float)k_at[i] + flicker, (100.0f - 16.0f * (float)(i & 3)) * by, (50.0f - 8.0f * (float)(i & 3)) * by, 0.0f);
}

static void light_mosquito(const spot *p, float t)                               /* 80036D0C: these two points are red and nothing else */
{
    const float end = n2o_clamp((600.0f - t) / 60.0f, 0.0f, 1.0f), keep = 1.0f - end;
    shade(p, 0.0f, 0.0f, keep, keep, keep);
    shade(p, 1.0f, 0.0f, keep, keep, keep);
    add(p, 0.0f, 0.0f, smaller(t * 2.0f, 160.0f) * end, 0.0f, 0.0f);
    add(p, 1.0f, 0.0f, 224.0f * end, 0.0f, 0.0f);
}

static void light_mushroom(const spot *p, float t)                               /* 80036D74: nine spots that part */
{
    const float apart = t > 16.0f ? t / 32.0f - 0.5f : 0.0f, by = n2o_clamp((300.0f - t) / 30.0f, 0.0f, 1.0f);
    for (int k = -1; k <= 1; k++)
        for (int i = -1; i <= 1; i++)
            add(p, (float)k * apart, (float)i * apart, 120.0f * by, 40.0f * by, 0.0f);
}

/* ---------------------------------------------------------------- all of them */

void n2o_light_object(view_ctx *c, const n2o_object *o, float z, float lane, float t, float s)
{
    const spot here = { z / (float)N2O_SEGMENT - 0.5f, n2o_light_column(c, lane) }, *p = &here;
    switch (o->type) {
    case N2O_T_SHIP1: case N2O_T_SHIP2: light_ship(p, c->clock); break;
    case N2O_T_LASER1: light_laser(p, t, false); break;
    case N2O_T_LASER2: light_laser(p, t, true); break;
    case N2O_T_ENEMY_SHOT: case N2O_T_COCOON_LOOSE: case N2O_T_WEB_SHOT:         /* 800375A0 */
        fan(p, 1.0f, (const float[3]){ 120.0f, 50.0f, 60.0f }, (const float[3]){ 96.0f, 38.0f, 48.0f }, (const float[3]){ 12.0f, 6.0f, 6.0f }, 6);
        break;
    case N2O_T_WASP_SHOT:                                                        /* 80035B50 */
        fan(p, 1.0f, (const float[3]){ 0.0f, 128.0f, 0.0f }, (const float[3]){ 0.0f, 103.0f, 0.0f }, (const float[3]){ 0.0f, 12.0f, 0.0f }, 6);
        break;
    case N2O_T_SCORPION: case N2O_T_ENEMY_22: case N2O_T_LARVA: case N2O_T_TERMITE_DEAD: case N2O_T_BUTTERFLY: case N2O_T_BEETLE_BLUE:
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: case N2O_T_LADYBUG: case N2O_T_MOSQUITO: case N2O_T_FLY: case N2O_T_LOUSE:
        red_shadow(p); break;
    case N2O_T_ANT: case N2O_T_LOUSE_BALL: case N2O_T_SPINNER: case N2O_T_BONUS_EGG: case N2O_T_CATERPILLAR: case N2O_T_CATERPILLAR_BODY:
    case N2O_T_CATERPILLAR_LOOSE: case N2O_T_BUTTERFLY_FLYING: case N2O_T_WIDOW: case N2O_T_TARANTULA: case N2O_T_LAST_BOSS: case N2O_T_FX_BEETLE:
        shadow(p, 0.25f); break;
    case N2O_T_WASP: shadow(p, 0.125f); break;
    case N2O_T_COCOON:                                                           /* 80038DAC: to one side in one step, to the other in the next */
        fan(p, 1.0f, (const float[3]){ 0.0f, 80.0f, 0.0f }, (const float[3]){ 0.0f, 35.0f, 0.0f }, (const float[3]){ 0.0f, 5.0f, 0.0f }, 6);
        break;
    case N2O_T_COCOON_FALLING:                                                   /* 80038E20 */
        for (int k = 0; k < 7; k++)
            add(p, 1.0f + (float)k, 0.0f, 0.0f, 80.0f - 10.0f * (float)k, 0.0f);
        break;
    case N2O_T_TERMITE:
        light_bolt(p, s);
        red_shadow(p);
        break;
    case N2O_T_COLORADO:                                                         /* 80036E18: while it sleeps, far away, stripes run toward the ship */
        if (o->timer != 50 || p->ring < (float)c->segment + 18.5f)
            break;
        for (float k = wave(c->clock * 0.5f, 3.0f) - 3.0f; p->ring + k > (float)(c->segment - c->behind); k -= 3.0f) {
            shade(p, k, 0.0f, 0.0f, 0.0f, 0.0f);
            add(p, k, 0.0f, 196.0f, 196.0f, 196.0f);
        }
        break;
    case N2O_T_LAST_BOSS_SHOT: add(p, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f); break;    /* 80037250 */
    case N2O_T_MINE: light_mine(p, c->clock); break;
    case N2O_T_COIN: light_coin(p, t); break;
    case N2O_T_CRATE: light_crate(p, c->clock * 5.0f); break;
    case N2O_T_ACID:                                                             /* 8003732C */
        star(p, 0.0f, 0.0f, 255.0f, 0.0f, 0.25f);
        break;
    case N2O_T_FIREFLY:                                                          /* 80038924 */
        add(p, 0.0f, 0.0f, 0.0f, 32.0f, 0.0f);
        star(p, 1.0f, 0.0f, 128.0f, 0.0f, 0.5f);
        add(p, 2.0f, 0.0f, 0.0f, 32.0f, 0.0f);
        break;
    case N2O_T_FIREFLY_FLYING:                                                   /* 80038A54 */
        n2o_light_ring(p->ring, 0.0f, 32.0f, 0.0f);
        n2o_light_ring(p->ring + 1.0f, 0.0f, 64.0f, 0.0f);
        n2o_light_ring(p->ring + 2.0f, 0.0f, 32.0f, 0.0f);
        break;
    case N2O_T_DRILL: light_drill(p, c->clock * 25.0f); break;
    case N2O_T_EGG: light_egg(p, (o->timer & 0x80) != 0); break;
    case N2O_T_LIGHTNING: light_lightning(p, o->model); break;
    case N2O_T_CHAIN_SHOT: light_chain_shot(p, t); break;
    case N2O_T_FIREWALL: light_firewall(p, t, p->ring - (float)c->segment); break;
    case N2O_T_ZIGZAG_SHOT: {                                                    /* 80037E34, 8008F4A4 */
        static const uint8_t k_wide[6] = { 2, 4, 7, 5, 3, 2 };
        const float wide = (float)k_wide[t < 0.0f ? 0 : t > 5.0f ? 5 : (int)t];
        hill(p, -1.0f, wide, 32.0f, 0.5f, 0.5f, false);
        hill(p, 1.0f, wide, 64.0f, 0.5f, 0.5f, false);
        break;
    }
    case N2O_T_BEAM_SHOT:                                                        /* 80035F64 */
        for (int i = 0; i < 10 && (float)i < t * 0.25f; i++)
            add(p, -2.0f - (float)i, 0.0f, 0.0f, 240.0f - 21.0f * (float)i, 0.0f);
        break;
    case N2O_T_HOMING_SHOT:                                                      /* 80036584 */
        if (!(o->sub & 8))
            for (int i = 0; i < 6; i++)
                add(p, (float)-i, 0.0f, 104.0f - 13.0f * (float)i, 104.0f - 13.0f * (float)i, 0.0f);
        break;
    case N2O_T_DISC_SHOT: case N2O_T_DISC_RESTING: light_disc(p, c->clock * 5.0f); break;
    case N2O_T_FAN_SHOT: add(p, 0.0f, 0.0f, 255.0f, 0.0f, 0.0f); break;          /* 80037230 */
    case N2O_T_ORBIT_SHOT: light_orbit(p, t, s < 0.0f); break;
    /* effects */
    case N2O_T_FX_BIG_BURST: burst(p, s, false); break;                          /* 8005E4F0 */
    case N2O_T_FX_LASER_HIT: case N2O_T_FX_BOSS_HIT: case N2O_T_FX_BUTTERFLY: case N2O_T_FX_HOMING_HIT: case N2O_T_FX_SHATTER:
        burst(p, t, false); break;                                               /* 80036EA4, 80036204 */
    case N2O_T_FX_FLY: case N2O_T_FX_EGG: burst(p, t, true); break;              /* 80036348 */
    case N2O_T_FX_LADYBUG: light_ladybug(p, s); break;
    case N2O_T_FX_CRASH_RING: light_crash(p, t); break;
    case N2O_T_FX_CRASH_DEBRIS: n2o_light_ring(p->ring - 1.0f, 100.0f, 100.0f, 0.0f); break;                                             /* 80036A04 */
    case N2O_T_FX_CRASH_GLOW: {                                                  /* 80036A7C */
        const spot at = { p->ring, p->column + wave(s / 8.0f, 2.0f) - 1.0f };
        star(&at, -1.0f, smaller(s, 100.0f), smaller(s, 100.0f), 0.0f, 1.0f);
        break;
    }
    case N2O_T_FX_TARANTULA: light_tarantula(p, s); break;
    case N2O_T_FX_MOSQUITO: light_mosquito(p, t); break;
    case N2O_T_FX_MUSHROOM: light_mushroom(p, t); break;
    case N2O_T_FX_SCORPION: {                                                    /* 800376E8 */
        const float bright = s > 40.0f ? (100.0f - s) * 4.0f : s > 36.0f ? n2o_lerp(36.0f, 240.0f, (s - 36.0f) * 0.25f) : s;
        n2o_light_ring(p->ring, bright, bright, 0.0f);
        n2o_light_ring(p->ring - 1.0f, bright * 0.5f, bright * 0.5f, 0.0f);
        n2o_light_ring(p->ring + 1.0f, bright * 0.5f, bright * 0.5f, 0.0f);
        break;
    }
    case N2O_T_FX_LOUSE: {                                                       /* 80037A08 */
        const float bright = s < 64.0f ? s * 2.0f : (319.0f - s) * 0.5f;
        if (bright > 0.0f)
            n2o_light_ring(p->ring, bright, bright * 0.75f, bright);
        break;
    }
    case N2O_T_FX_CHAIN_HIT: light_chain(p, t); break;
    case N2O_T_FX_WASP: light_wasp(p, s, o->sub != 0); break;
    case N2O_T_FX_WALL_SPARK: add(p, 1.0f, 0.0f, 64.0f, 64.0f, 64.0f); break;    /* 80038E8C */
    default: break;
    }
}
