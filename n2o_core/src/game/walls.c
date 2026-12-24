/* Module 6: the walls. They are one mesh (tube.c), and light on them lies beside it, one value for each vertex. Only on
 * Linux's finest walls it is drawn over them with the same pictures, added or taken away, so that the result is the
 * original's: picture x (faded colour + light). Panels that
 * move are one mesh too, moved in the vertex shader (render.h): here is worked out by how much, and their light goes into
 * the mesh itself. With n2o_walls_by_cpu, for tests, they are made anew each frame instead, light included. */
#include "view_local.h"

#include <string.h>

enum { RINGS = N2O_TUBE_VIEW + 1 + VIEW_BEHIND, SIDES = N2O_TUBE_SIDES };
#define LIGHT_LIFT 0.988f                   /* the lit copy hangs this close to the axis, clear of the wall itself */
#define LEAST 1.5f                          /* light too weak to be seen */

/* Light at ring r (0 = the first that is drawn, c->behind before the camera's own) and point i. */
static struct { float add[RINGS][SIDES][3], times[RINGS][SIDES][3]; int first; bool any[RINGS]; } light;

/* ---------------------------------------------------------------- light */

void n2o_light_begin(view_ctx *c)
{
    memset(light.add, 0, sizeof light.add);
    for (int r = 0; r < RINGS; r++) {
        light.any[r] = false;
        for (int i = 0; i < SIDES; i++)
            light.times[r][i][0] = light.times[r][i][1] = light.times[r][i][2] = 1.0f;
    }
    light.first = c->segment - c->behind;
}

typedef struct { int ring[2], side[2]; float share[2][2]; } spread;

/* Between two rings and two points, each gets its part. */
static spread spread_of(float ring, float column)
{
    const float fr = floorf(ring), fc = floorf(column), r = ring - fr, s = column - fc;
    const int k = (int)fr - light.first, i = (int)fc;
    return (spread){ { k, k + 1 }, { i & 15, (i + 1) & 15 }, { { (1.0f - r) * (1.0f - s), (1.0f - r) * s }, { r * (1.0f - s), r * s } } };
}

void n2o_light_add(float ring, float column, float r, float g, float b)
{
    const spread p = spread_of(ring, column);
    for (int k = 0; k < 2; k++) {
        if (p.ring[k] < 0 || p.ring[k] >= RINGS)
            continue;
        light.any[p.ring[k]] = true;
        for (int i = 0; i < 2; i++) {
            float *a = light.add[p.ring[k]][p.side[i]];
            a[0] += r * p.share[k][i];
            a[1] += g * p.share[k][i];
            a[2] += b * p.share[k][i];
        }
    }
}

void n2o_light_shade(float ring, float column, float r, float g, float b)
{
    const spread p = spread_of(ring, column);
    for (int k = 0; k < 2; k++) {
        if (p.ring[k] < 0 || p.ring[k] >= RINGS)
            continue;
        light.any[p.ring[k]] = true;
        for (int i = 0; i < 2; i++) {
            float *m = light.times[p.ring[k]][p.side[i]];
            m[0] *= 1.0f - (1.0f - r) * p.share[k][i];
            m[1] *= 1.0f - (1.0f - g) * p.share[k][i];
            m[2] *= 1.0f - (1.0f - b) * p.share[k][i];
        }
    }
}

void n2o_light_ring(float ring, float r, float g, float b)
{
    const float fr = floorf(ring), part[2] = { 1.0f - (ring - fr), ring - fr };
    for (int n = 0; n < 2; n++) {
        const int k = (int)fr - light.first + n;
        if (k < 0 || k >= RINGS)
            continue;
        light.any[k] = true;
        for (int i = 0; i < SIDES; i++) {
            light.add[k][i][0] += r * part[n];
            light.add[k][i][1] += g * part[n];
            light.add[k][i][2] += b * part[n];
        }
    }
}

float n2o_light_column(const view_ctx *c, float lane)
{
    const n2o_ring *r = &c->now->ring[0];
    int i = 0;
    while (i < 15 && (float)r->lane[i] < lane)
        i++;
    const float width = (float)r->lane_step[i];
    return (float)i - (width > 0.0f ? n2o_clamp(((float)r->lane[i] - lane) / width, 0.0f, 1.0f) : 0.0f);
}

/* 8008F2A4: a diamond that grows by one cell in 32 of the timer; its edge in front is weaker. */
void n2o_light_diamond(float ring, float column, float grown, float r, float g, float b)
{
    grown = grown > 0.5f ? grown - 0.5f : 0.0f;     /* the original counts whole cells */
    const int reach = (int)grown + 2;
    for (int k = -reach; k <= reach; k++)
        for (int i = -reach; i <= reach; i++) {
            const float d = (float)((k < 0 ? -k : k) + (i < 0 ? -i : i)) - grown;
            const float by = d < -1.0f || d > 1.4f ? 0.0f : d < 0.0f ? 1.0f + d : 1.0f - d * 0.6f;
            if (by > 0.0f)
                n2o_light_add(ring + (float)k, column + (float)i, r * by, g * by, b * by);
        }
}

/* ---- light in patterns round one point */

static void star(float ring, float column, float r, float g, float b, float sides)
{
    n2o_light_add(ring, column, r, g, b);
    n2o_light_add(ring, column - 1.0f, r * sides, g * sides, b * sides);
    n2o_light_add(ring, column + 1.0f, r * sides, g * sides, b * sides);
}

/* Falls off by `less` with every point round the wall, `count` points to each side. */
static void arc(float ring, float column, float r, float g, float b, float less, int count)
{
    n2o_light_add(ring, column, r, g, b);
    for (int i = 1; i <= count; i++) {
        const float by = 1.0f - less * (float)i;
        if (by <= 0.0f)
            return;
        n2o_light_add(ring, column + (float)i, r * by, g * by, b * by);
        n2o_light_add(ring, column - (float)i, r * by, g * by, b * by);
    }
}

static void shadow(float q, float column)                                        /* 800386C0 */
{
    n2o_light_shade(q + 0.5f, column, 0.5f, 0.5f, 0.5f);
    n2o_light_shade(q + 1.5f, column, 0.25f, 0.25f, 0.25f);
    n2o_light_shade(q + 1.5f, column - 1.0f, 0.5f, 0.5f, 0.5f);
    n2o_light_shade(q + 1.5f, column + 1.0f, 0.5f, 0.5f, 0.5f);
    n2o_light_shade(q + 2.5f, column, 0.5f, 0.5f, 0.5f);
}

static void red_shadow(float q, float column)                                    /* 8003855C: keeps the red */
{
    n2o_light_shade(q + 0.5f, column, 1.0f, 0.25f, 0.25f);
    n2o_light_shade(q + 1.5f, column, 1.0f, 0.5f, 0.5f);
    n2o_light_shade(q + 1.5f, column - 1.0f, 1.0f, 0.5f, 0.5f);
    n2o_light_shade(q + 1.5f, column + 1.0f, 1.0f, 0.5f, 0.5f);
}

static float beat(float v, float half)
{
    v -= 2.0f * half * floorf(v / (2.0f * half));
    return v > half ? 2.0f * half - v : v;
}

static void laser_light(const view_ctx *c, float q, float column, float timer, bool second)   /* 8003AEE8, 8003AFD8 */
{
    (void)c;
    const float red = 120.0f - 16.0f * (timer - 8.0f * floorf(timer / 8.0f));
    star(q + 0.5f, column, second ? 0.0f : red, second ? red * 0.5f : 60.0f, second ? red : 0.0f, 0.5f);
}

static void bolt_light(float q, float column, float state)                       /* 80035C00, below termite_bolt */
{
    for (float back = 0.0f, left = state / 16.0f; left > 0.0f && back < 24.0f; back += 1.0f, left -= 1.0f)
        star(q - 0.5f - back, column + beat(state / 8.0f - back * 1.5f, 1.0f), 90.0f, 90.0f, 200.0f, 0.3f);
}

/* 80036760: white in the middle, orange beside it, over three rings. */
static void crash_light(float q, float column, float t)
{
    static const uint8_t k_wide[4] = { 5, 7, 8, 6 };
    const float wide = t < 10.0f ? t * 0.5f + 2.0f : t < 91.0f ? (float)k_wide[(int)(t * 0.25f) & 3] : (100.0f - t) * 0.5f + 2.0f;
    static const float k_strength[3] = { 32.0f, 64.0f, 32.0f };
    for (int k = 0; k < 3; k++) {
        const float most = wide * k_strength[k] > 255.0f ? 255.0f : wide * k_strength[k];
        arc(q - 0.5f + (float)k, column, most, most * 0.55f, most * 0.35f, 1.0f / wide, (int)wide);
    }
}

/* 80037BF8: a wave of yellow both ways along the tube, and a blue patch where it began. */
static void chain_light(float q, float column, float t)
{
    const float blue = t > 128.0f ? 256.0f - t : t, yellow = t < 2.0f ? 192.0f : 110.0f * n2o_clamp((200.0f - t) / 100.0f, 0.0f, 1.0f);
    for (int k = -2; k <= 2; k++) {
        const int wide = 3 - (k < 0 ? -k : k);
        for (int i = -wide; i <= wide; i++) {
            const float own = 1.0f - 0.8f * n2o_clamp(blue / 64.0f, 0.0f, 1.0f);
            n2o_light_shade(q + 0.5f + (float)k, column + (float)i, own, own, 1.0f);
            n2o_light_add(q + 0.5f + (float)k, column + (float)i, 0.0f, 0.0f, i == wide || i == -wide ? blue : blue * 2.0f);
        }
    }
    for (int i = 0; i < 16 && yellow > 0.0f; i++) {
        const float bent = beat((float)i + 4.0f, 8.0f) - 4.0f, away = t / 8.0f;
        n2o_light_add(q + 0.5f + bent - away, column + (float)i, yellow, yellow, 0.0f);
        n2o_light_add(q + 0.5f + bent + away, column + (float)i, yellow, yellow, 0.0f);
    }
}

static void firewall_light(float q, float t)                                     /* 80038010 */
{
    static const float k_at[5] = { 0.5f, -0.5f, 1.5f, -1.5f, -2.5f }, k_by[5] = { 1.0f, 1.0f, 0.5f, 0.5f, 0.25f };
    const float red = (t * 16.0f > 250.0f ? 250.0f : t * 16.0f) - (q + 2.0f - (float)light.first) * 8.0f;
    for (int i = 0; red > 0.0f && i < 5; i++)
        n2o_light_ring(q + k_at[i], red * k_by[i], red * 0.5f * k_by[i], 0.0f);
}

static void wasp_light(float q, float column, float s, bool boss_shot)           /* 80038CC8 */
{
    if (!boss_shot) {
        n2o_light_diamond(q + 0.5f, column, s / 30.0f, 0.0f, 160.0f * n2o_clamp((300.0f - s) / 150.0f, 0.0f, 1.0f), 0.0f);
        return;
    }
    const float n = s / 8.0f + 1.0f, bright = n < 8.0f ? n * 16.0f : 128.0f, away = n < 16.0f ? 0.0f : (n - 15.0f) * 2.0f;
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 3; i++) {
            const float by = bright * (1.0f - 0.25f * (float)i) * n2o_clamp((300.0f - s) / 60.0f, 0.0f, 1.0f);
            n2o_light_ring(q + 0.5f + (float)side * (away + (float)i), by, 0.0f, 0.0f);
        }
}

/* The table 8003B210 fills, one case for each kind of light. q: the object's place in rings. */
void n2o_light_object(view_ctx *c, const n2o_object *o, float z, float lane, float t, float s)
{
    const float q = z / (float)N2O_SEGMENT, column = n2o_light_column(c, lane), x = q + 0.5f, near_x = q + 1.5f, back = q - 0.5f;
    const float beat8 = c->clock - 8.0f * floorf(c->clock / 8.0f);
    switch (o->type) {
    case N2O_T_SHIP1: case N2O_T_SHIP2: {                                        /* 8003B0C8 */
        const float red = 80.0f - 8.0f * beat8;
        n2o_light_add(near_x, column, red, 0.0f, 0.0f);
        star(x, column, red, 30.0f, 0.0f, 0.5f);
        n2o_light_add(back, column, red * 0.5f, 0.0f, 0.0f);
        break;
    }
    case N2O_T_LASER1: laser_light(c, q, column, t, false); break;
    case N2O_T_LASER2: laser_light(c, q, column, t, true); break;
    case N2O_T_ENEMY_SHOT: case N2O_T_COCOON_LOOSE: case N2O_T_WEB_SHOT: arc(near_x, column, 120.0f, 50.0f, 60.0f, 0.12f, 6); break;
    case N2O_T_WASP_SHOT: arc(near_x, column, 0.0f, 128.0f, 0.0f, 0.1f, 6); break;
    case N2O_T_SCORPION: case N2O_T_ENEMY_22: case N2O_T_LARVA: case N2O_T_TERMITE_DEAD: case N2O_T_BUTTERFLY: case N2O_T_BEETLE_BLUE:
    case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED: case N2O_T_LADYBUG: case N2O_T_MOSQUITO: case N2O_T_FLY: case N2O_T_LOUSE:
        red_shadow(q, column); break;
    case N2O_T_ANT: case N2O_T_LOUSE_BALL: case N2O_T_SPINNER: case N2O_T_BONUS_EGG: case N2O_T_CATERPILLAR: case N2O_T_CATERPILLAR_BODY:
    case N2O_T_CATERPILLAR_LOOSE: case N2O_T_BUTTERFLY_FLYING: case N2O_T_WIDOW: case N2O_T_TARANTULA: case N2O_T_LAST_BOSS:
    case N2O_T_WASP: case N2O_T_FX_BEETLE:
        shadow(q, column); break;
    case N2O_T_COCOON: case N2O_T_COCOON_FALLING: arc(near_x, column, 0.0f, 80.0f, 0.0f, 0.125f, 7); break;
    case N2O_T_TERMITE:
        bolt_light(q, column, s);
        red_shadow(q, column);
        break;
    case N2O_T_COLORADO:                                                         /* 80036E18: while it sleeps, far away, stripes run toward the ship */
        if (o->timer != 50 || q < (float)light.first + 20.0f)
            break;
        for (float k = x - 3.0f + beat(c->clock * 0.5f, 3.0f); k > (float)light.first; k -= 3.0f)
            n2o_light_add(k, column, 196.0f, 196.0f, 196.0f);
        break;
    case N2O_T_LAST_BOSS_SHOT: n2o_light_add(x, column, 0.0f, 0.0f, 255.0f); break;
    case N2O_T_MINE: n2o_light_diamond(x, column, beat(c->clock / 8.0f, 2.0f), 0.0f, 0.0f, 80.0f); break;
    case N2O_T_COIN: n2o_light_diamond(x, column, beat(t / 256.0f, 1.0f), 80.0f, 80.0f, 0.0f); break;
    case N2O_T_CRATE: n2o_light_diamond(x, column, beat(c->clock * 5.0f / 16.0f, 3.0f), 50.0f, 50.0f, 50.0f); break;
    case N2O_T_ACID: star(near_x, column, 0.0f, 255.0f, 0.0f, 0.25f); break;
    case N2O_T_FIREFLY:                                                          /* 80038924 */
        n2o_light_add(x, column, 0.0f, 32.0f, 0.0f);
        star(near_x, column, 0.0f, 128.0f, 0.0f, 0.5f);
        n2o_light_add(near_x + 1.0f, column, 0.0f, 32.0f, 0.0f);
        break;
    case N2O_T_FIREFLY_FLYING:
        n2o_light_ring(x, 0.0f, 32.0f, 0.0f);
        n2o_light_ring(near_x, 0.0f, 64.0f, 0.0f);
        n2o_light_ring(near_x + 1.0f, 0.0f, 32.0f, 0.0f);
        break;
    case N2O_T_DRILL: {                                                          /* 80036124: three colours go round it */
        const int turn = (int)(c->clock * 25.0f / 64.0f);
        for (int i = 0; i < 6; i++) {
            const int hue = (turn + i) % 3;
            const float a = 682.7f * (float)i;
            n2o_light_add(x + n2o_fast_sin(a) * 1.5f, column + n2o_fast_cos(a) * 1.5f, hue == 0 ? 64.0f : 0.0f, hue == 1 ? 64.0f : 0.0f, hue == 2 ? 64.0f : 0.0f);
        }
        break;
    }
    case N2O_T_EGG:                                                              /* 8003AD58 */
        star(near_x, column, 30.0f, 0.0f, 50.0f, 0.6f);
        n2o_light_add(near_x + 1.0f, column, 30.0f, 0.0f, 0.0f);
        break;
    case N2O_T_LIGHTNING: {                                                      /* 800377F8 */
        const float wide = 6.0f;
        arc(x, column, 96.0f, 96.0f, 96.0f, 0.16f, (int)wide);
        arc(near_x, column, 160.0f, 160.0f, 160.0f, 0.16f, (int)wide);
        break;
    }
    case N2O_T_CHAIN_SHOT: {
        static const uint8_t k_bright[4] = { 0x34, 0xC8, 0x80, 0x20 };           /* 8008F4A0 */
        const float apart = beat(t, 8.0f) * 0.5f;
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < 4; i++)
                for (int side = -1; side <= 1; side += 2)
                    n2o_light_add(x + (float)k, column + (float)side * (apart + (float)i), (float)k_bright[i], 0.0f, (float)k_bright[i] * 0.5f);
        break;
    }
    case N2O_T_FIREWALL: firewall_light(q, t); break;
    case N2O_T_ZIGZAG_SHOT: {                                                    /* 80037E34 */
        static const uint8_t k_wide[6] = { 2, 4, 7, 5, 3, 2 };
        const float wide = (float)k_wide[t < 0.0f ? 0 : t > 5.0f ? 5 : (int)t];
        arc(back, column, wide * 32.0f, wide * 16.0f, wide * 16.0f, 1.0f / wide, (int)wide);
        arc(near_x, column, wide * 36.0f, wide * 18.0f, wide * 18.0f, 1.0f / wide, (int)wide);
        break;
    }
    case N2O_T_BEAM_SHOT:                                                        /* 80035F64 */
        for (int i = 0; i < 10 && (float)i < t * 0.25f; i++)
            n2o_light_add(q - 1.5f - (float)i, column, 0.0f, 240.0f - 21.0f * (float)i, 0.0f);
        break;
    case N2O_T_HOMING_SHOT:                                                      /* 80036584 */
        if (!(o->sub & 8))
            for (int i = 0; i < 6; i++)
                n2o_light_add(x - (float)i, column, 96.0f - 12.0f * (float)i, 96.0f - 12.0f * (float)i, 0.0f);
        break;
    case N2O_T_DISC_SHOT: case N2O_T_DISC_RESTING: n2o_light_diamond(x, column, beat(c->clock * 5.0f / 16.0f, 2.0f), 50.0f, 50.0f, 0.0f); break;
    case N2O_T_FAN_SHOT: n2o_light_add(x, column, 255.0f, 0.0f, 0.0f); break;
    case N2O_T_ORBIT_SHOT: arc(x, column, 200.0f, 0.0f, 0.0f, 0.15f, 5); break;
    /* effects */
    case N2O_T_FX_LASER_HIT: n2o_light_diamond(x, column, t / 32.0f, 100.0f * (1.0f - t / 256.0f), 70.0f * (1.0f - t / 256.0f), 0.0f); break;
    case N2O_T_FX_BOSS_HIT: case N2O_T_FX_BIG_BURST: n2o_light_diamond(x, column, s / 32.0f, 80.0f * (1.0f - s / 300.0f), 40.0f * (1.0f - s / 300.0f), 0.0f); break;
    case N2O_T_FX_BUTTERFLY: case N2O_T_FX_HOMING_HIT: case N2O_T_FX_SHATTER:
        n2o_light_diamond(x, column, t / 32.0f, 100.0f * (1.0f - t / 300.0f), 40.0f * (1.0f - t / 300.0f), 0.0f);
        break;
    case N2O_T_FX_FLY: case N2O_T_FX_EGG: n2o_light_diamond(x, column, s / 32.0f, 0.0f, 100.0f * (1.0f - s / 300.0f), 0.0f); break;
    case N2O_T_FX_LADYBUG: {                                                     /* 8003642C */
        if (s < 75.0f) {
            n2o_light_diamond(x, column, s / 32.0f, 100.0f, 70.0f, 0.0f);
            break;
        }
        const float bright = s < 203.0f ? s - 75.0f : 331.0f - s;
        for (int k = -2; k <= 2; k++) {
            const float by = bright / (float)(1 << (k < 0 ? -k : k)) * n2o_clamp((300.0f - s) / 100.0f, 0.0f, 1.0f);
            n2o_light_ring(x + (float)k, by * 2.0f, by, by * 0.5f);
        }
        break;
    }
    case N2O_T_FX_CRASH_RING: crash_light(q, column, t); break;
    case N2O_T_FX_CRASH_DEBRIS: n2o_light_ring(back, 100.0f, 100.0f, 0.0f); break;
    case N2O_T_FX_CRASH_GLOW: star(back, column + beat(s / 8.0f, 1.5f) - 0.75f, s > 100.0f ? 100.0f : s, s > 100.0f ? 100.0f : s, 0.0f, 1.0f); break;
    case N2O_T_FX_TARANTULA: {                                                   /* 80036B54 */
        const float by = n2o_clamp((300.0f - s) / 150.0f, 0.0f, 1.0f), flick = beat(s / 8.0f, 1.0f);
        for (int k = 0; k < 2; k++)
            for (int i = -2; i <= 1; i++)
                n2o_light_add(x + (float)k, column + (float)i + flick, 80.0f * by, 34.0f * by, 0.0f);
        break;
    }
    case N2O_T_FX_MOSQUITO: n2o_light_add(x, column, t < 81.0f ? t * 2.0f : t < 600.0f ? 160.0f * (1.0f - t / 600.0f) : 0.0f, 0.0f, 0.0f); n2o_light_add(near_x, column, t < 300.0f ? 224.0f * (1.0f - t / 300.0f) : 0.0f, 0.0f, 0.0f); break;
    case N2O_T_FX_MUSHROOM: {                                                    /* 80036D74: nine spots that part */
        const float apart = t > 16.0f ? t / 32.0f - 0.5f : 0.0f, by = n2o_clamp((300.0f - t) / 60.0f, 0.0f, 1.0f);
        for (int k = -1; k <= 1; k++)
            for (int i = -1; i <= 1; i++)
                n2o_light_add(x + (float)k * apart, column + (float)i * apart, 120.0f * by, 40.0f * by, 0.0f);
        break;
    }
    case N2O_T_FX_SCORPION: {                                                    /* 800376E8 */
        const float bright = (s > 39.0f ? 100.0f - s : s) * 4.0f;
        n2o_light_ring(x, bright, bright, 0.0f);
        n2o_light_ring(back, bright * 0.5f, bright * 0.5f, 0.0f);
        n2o_light_ring(near_x, bright * 0.5f, bright * 0.5f, 0.0f);
        break;
    }
    case N2O_T_FX_LOUSE: {                                                       /* 80037A08 */
        const float bright = s < 64.0f ? s * 4.0f : (319.0f - s) * 0.5f;
        if (bright > 0.0f)
            n2o_light_ring(x, bright, bright * 0.75f, bright);
        break;
    }
    case N2O_T_FX_CHAIN_HIT: chain_light(q, column, t); break;
    case N2O_T_FX_WASP: wasp_light(q, column, s, o->sub != 0); break;
    case N2O_T_FX_WALL_SPARK: n2o_light_add(near_x, column, 64.0f, 64.0f, 64.0f); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- stripes that announce an insect, 800357E4, 80035978 */

enum { STRIPES = 8 };
static struct { uint8_t type, who; bool used; float lane, z; } stripes[STRIPES];

void n2o_stripes_reset(void) { memset(stripes, 0, sizeof stripes); }

void n2o_stripe_begin(int lane, int type, int who)
{
    int oldest = 0;
    for (int i = 0; i < STRIPES; i++) {
        if (!stripes[i].used) {
            oldest = i;
            break;
        }
        if (stripes[i].z > stripes[oldest].z)
            oldest = i;
    }
    stripes[oldest].used = true;
    stripes[oldest].type = (uint8_t)type;
    stripes[oldest].who = (uint8_t)who;
    stripes[oldest].lane = (float)(lane & 4095);
    stripes[oldest].z = 0.0f;
}

void n2o_stripes_step(void)
{
    for (int i = 0; i < STRIPES; i++) {
        stripes[i].z += 1.0f;
        stripes[i].used = stripes[i].used && stripes[i].z < 40.0f;
    }
}

static uint32_t stripe_color(int type)      /* 0xRRGGBB */
{
    switch (type) {
    case 0x09: return 0x787800; case 0x0A: return 0x9B1414; case 0x0B: return 0x149B14; case 0x0C: return 0x50A000;
    case 0x0D: case 0x0E: return 0x9B5528; case 0x0F: case 0x37: return 0x640A00; case 0x10: return 0x9B7300;
    case 0x11: return 0x2B2B9B; case 0x13: return 0x690000; case 0x14: return 0x8A0000; case 0x16: return 0x502814;
    case 0x17: return 0xB40000; case 0x19: return 0x0A8C0A; case 0x1A: return 0xFFFFFF; case 0x1B: case 0x1C: return 0x7C380C;
    case 0x2B: return 0x644646; case 0x2C: case 0x2D: return 0x466446; case 0x3C: return 0x9B9B9B;
    default: return 0;
    }
}

static void light_stripes(view_ctx *c)
{
    for (int i = 0; i < STRIPES; i++) {
        if (!stripes[i].used || (stripes[i].who < 2 && stripes[i].who != c->view && c->now->split))
            continue;
        const uint32_t color = stripe_color(stripes[i].type);
        const float r = (float)(color >> 16 & 255), g = (float)(color >> 8 & 255), b = (float)(color & 255);
        const float column = n2o_light_column(c, stripes[i].lane), head = (float)c->segment + stripes[i].z - 1.0f + c->t;
        for (int k = 0; k < 15; k++) {
            const float by = 1.0f - (float)k / 15.0f;
            n2o_light_add(head - (float)k, column, r * by, g * by, b * by);
        }
    }
}

/* 800355F0: all colours after an extra life. */
static void light_rainbow(float left)
{
    static const uint8_t k_color[16][3] = { { 0, 0, 0 }, { 16, 0, 0 }, { 32, 0, 0 }, { 48, 0, 0 }, { 64, 64, 0 }, { 128, 128, 0 }, { 128, 128, 64 },
                                            { 80, 128, 128 }, { 48, 64, 128 }, { 16, 0, 128 }, { 24, 0, 128 }, { 32, 0, 64 }, { 16, 0, 32 }, { 0, 48, 0 },
                                            { 0, 32, 0 }, { 0, 16, 0 } };       /* 8008F1A0 */
    const float by = left > 32.0f ? 1.0f : left / 32.0f, turn = left - floorf(left);
    for (int k = 0; k < RINGS; k++) {
        light.any[k] = true;
        for (int i = 0; i < SIDES; i++) {
            const uint8_t *a = k_color[(i + k + light.first + (int)left) & 15], *b = k_color[(i + k + light.first + (int)left + 1) & 15];
            for (int n = 0; n < 3; n++)
                light.add[k][i][n] += n2o_lerp((float)a[n], (float)b[n], turn) * by;
        }
    }
}

/* 8003573C: a ring of light comes toward the ship, less often the more eggs wait. Red on the second lap, else blue. */
static void light_pulse(view_ctx *c)
{
    const float round = (float)c->now->eggs_left * 8.0f + 24.0f, at = round - (c->clock - round * floorf(c->clock / round));
    if (at >= 24.0f)
        return;
    const float ring = (float)c->segment + c->fraction + at;
    const bool second = c->now->stage >= 15;
    n2o_light_ring(ring, second ? 100.0f : 0.0f, 0.0f, second ? 0.0f : 100.0f);
    n2o_light_ring(ring + 1.0f, second ? 50.0f : 0.0f, 0.0f, second ? 0.0f : 50.0f);
}

/* ---------------------------------------------------------------- panels made each frame */

static float faded_by(const view_ctx *c, float rings)
{
    const float a = c->fade[0] + c->fade[1] * rings, b = c->fade[2] + c->fade[3] * rings;
    return 1.0f - n2o_clamp(a > b ? a : b, 0.0f, 1.0f);
}

static void cut_outline(int s, const n2o_outline *o);
static void find_moves(int view, int s);

/* The original's walls run straight from point to point, and what stands on them must too. */
static void flatten(n2o_outline *o)
{
    for (int i = 0; n2o_the_art.look.walls && i < 16; i++) {
        n2o_edge *e = &o->edge[i];
        e->x[1] += e->x[2] + e->x[3];
        e->y[1] += e->y[2] + e->y[3];
        e->x[2] = e->x[3] = e->y[2] = e->y[3] = 0.0f;
    }
}

/* The outlines of this moment, between the two steps. */
void n2o_walls_prepare(view_ctx *c)
{
    const int mode = c->now->tube_mode;
    c->shapes_move = mode == N2O_TUBE_MORPH || mode == N2O_TUBE_BREATHE || mode == N2O_TUBE_SWING;
    if (!c->shapes_move)
        return;
    memcpy(c->moving_outline, n2o_the_art.tube.outline, sizeof c->moving_outline);
    const int s = mode == N2O_TUBE_MORPH ? 0 : 14;
    float shape[16][2];
    for (int i = 0; i < 16; i++)
        for (int n = 0; n < 2; n++)
            shape[i][n] = n2o_lerp((float)c->before->shape[s][i][n], (float)c->now->shape[s][i][n], c->t);
    n2o_outline_make(&c->moving_outline[s], (const float(*)[2])shape);
    flatten(&c->moving_outline[s]);
    cut_outline(s, &c->moving_outline[s]);
    find_moves(c->view, s);
}

/* 800407E8: the picture of a ring wobbles like a reflection, eight pixels at most. In a tube with a liquid floor only its
 * points 1 to 5 do. The vertex shader does the same (render.h, n2o_view.wave); this is for n2o_walls_by_cpu. */
static n2o_vec3 wobble(const view_ctx *c, n2o_vec3 p, float phase)
{
    const n2o_vec3 to = n2o_sub(p, c->eye);
    const float z = n2o_dot(to, c->fwd);
    if (z < 128.0f)
        return n2o_v3(0.0f, 0.0f, 0.0f);
    const float x = 184.0f + n2o_dot(to, c->right) / z * c->h, y = 130.0f - n2o_dot(to, c->up) / z * c->h;
    const float dx = 8.0f * n2o_fast_sin((y + phase) * 32.0f), dy = 8.0f * n2o_fast_cos((x + phase + 32.0f) * 32.0f);
    return n2o_add(n2o_scale(c->right, dx * z / c->h), n2o_scale(c->up, -dy * z / c->h));
}

/* ---- rows of points. A ring or the line half way to the next, cut into 32 places round the wall, is worked out once
 * and shared by all panels that touch it. */

enum { PLACES = 32 };
typedef struct { float at[PLACES + 1][3]; } point_row;                           /* the last is the first again */
typedef struct { uint8_t at[PLACES + 1][4]; } color_row;

static float cut_shape[16][PLACES][2];      /* the outlines at those places, x right and y down */
static float still[N2O_SEGMENTS_MAX + 1][2][PLACES][3];     /* a tube that does not move: rows for light, by chunk origin */
static bool all_still;

/* What the vertex shader needs of this moment, for each view; read until the end of the frame. */
enum { BENT_SEGMENTS = 40, BENT_ROWS = BENT_SEGMENTS * 2 + 1 + N2O_WALL_ROWS };
static float loaded_shape[PLACES][2];       /* the outline that moves, as it is in the mesh */
static n2o_vec3 moves[2][PLACES];           /* and how far it is from that */
static n2o_mat34 bent_rows[2][BENT_ROWS];
_Static_assert((int)PLACES == N2O_WALL_PLACES, "places round a ring");

static void cut_outline(int s, const n2o_outline *o)
{
    for (int i = 0; i < PLACES; i++)
        n2o_outline_at(o, i >> 1, i & 1 ? 0.5f : 0.0f, cut_shape[s][i]);
}

static void find_moves(int view, int s)
{
    for (int i = 0; i < PLACES; i++)
        moves[view][i] = n2o_v3(cut_shape[s][i][0] - loaded_shape[i][0], cut_shape[s][i][1] - loaded_shape[i][1], 0.0f);
}

/* Where the rings that swing are, and the lines half way between them: those in view. */
static void find_bent_rows(const view_ctx *c)
{
    const n2o_tube *t = &n2o_the_art.tube;
    const int behind = c->segment - c->behind, ahead = c->segment + N2O_TUBE_VIEW;
    const int first = behind > t->motion.bend_first ? behind : t->motion.bend_first, end = ahead < t->motion.bend_end ? ahead : t->motion.bend_end;
    for (int i = (first - t->motion.bend_first) * t->detail; first < end && i <= (end - t->motion.bend_first) * t->detail; i++) {
        const n2o_frame f = n2o_ctx_path(c, ((float)t->motion.bend_first + (float)i / (float)t->detail) * (float)N2O_SEGMENT);
        bent_rows[c->view][i] = n2o_mat_basis(f.right, f.up, f.fwd, f.pos);
    }
}

static void place_row(const n2o_level *l, int k, float half, const n2o_frame *f, float lift, float out[][3])
{
    const int next = k + 1 < l->segments ? k + 1 : 0;
    const float (*a)[2] = cut_shape[l->segment[k].shapes & 15], (*b)[2] = cut_shape[l->segment[next].shapes & 15];
    const float s0 = n2o_ring_scale(&l->segment[k]), scale = (s0 + (n2o_ring_scale(&l->segment[next]) - s0) * half) * lift;
    for (int i = 0; i < PLACES; i++) {
        const float x = (a[i][0] + (b[i][0] - a[i][0]) * half) * scale, y = (a[i][1] + (b[i][1] - a[i][1]) * half) * scale;
        out[i][0] = f->pos.x + f->right.x * x - f->up.x * y;
        out[i][1] = f->pos.y + f->right.y * x - f->up.y * y;
        out[i][2] = f->pos.z + f->right.z * x - f->up.z * y;
    }
}

/* After n2o_tube_build_detail. */
void n2o_walls_level(void)
{
    n2o_art *a = &n2o_the_art;
    const n2o_level *l = a->tube.level;
    for (int s = 0; s < 16; s++)
        flatten(&a->tube.outline[s]);
    for (int s = 0; s < 16; s++)
        cut_outline(s, &a->tube.outline[s]);
    const n2o_tube_motion *m = &a->tube.motion;
    if (m->shape >= 0)
        memcpy(loaded_shape, cut_shape[m->shape], sizeof loaded_shape);
    all_still = true;
    for (int k = 0; k < l->segments; k++)
        all_still = all_still && !m->moves[k];
    for (int k = 0; all_still && !m->lit && k <= l->segments; k++)
        for (int half = 0; half < (k < l->segments ? 2 : 1); half++) {
            n2o_frame f = half ? n2o_level_frame(l, k, 0.5f) : l->frame[k];
            f.pos = n2o_sub(f.pos, a->tube.origin[(k < l->segments ? k : k - 1) / N2O_TUBE_CHUNK]);
            place_row(l, k < l->segments ? k : 0, (float)half * 0.5f, &f, LIGHT_LIFT, still[k][half]);
        }
}

/* Ring `ring`, counted on from the camera's lap, or half a segment past it. */
static void find_row(const view_ctx *c, int ring, int half, float lift, point_row *out)
{
    const n2o_level *l = &c->now->data->level;
    const int k = ring < l->segments ? ring : ring - l->segments;
    if (all_still) {
        const n2o_vec3 origin = n2o_the_art.tube.origin[k / N2O_TUBE_CHUNK];
        const float (*from)[3] = still[k][half];
        if (ring < l->segments) {
            const n2o_vec3 by = n2o_sub(origin, c->origin);
            for (int i = 0; i < PLACES; i++) {
                out->at[i][0] = from[i][0] + by.x;
                out->at[i][1] = from[i][1] + by.y;
                out->at[i][2] = from[i][2] + by.z;
            }
        } else
            for (int i = 0; i < PLACES; i++) {
                const n2o_vec3 p = n2o_sub(n2o_mat_point(&l->lap, n2o_add(origin, n2o_v3(from[i][0], from[i][1], from[i][2]))), c->origin);
                out->at[i][0] = p.x;
                out->at[i][1] = p.y;
                out->at[i][2] = p.z;
            }
    } else {
        const n2o_frame f = n2o_ctx_path(c, ((float)ring + (float)half * 0.5f) * (float)N2O_SEGMENT);
        place_row(l, k, (float)half * 0.5f, &f, lift, out->at);
    }
    memcpy(out->at[PLACES], out->at[0], sizeof out->at[0]);
}

/* The wobble of 16 points, or the mean of two rings', added to a row. */
static void add_wave(point_row *row, const n2o_vec3 *a, const n2o_vec3 *b)
{
    n2o_vec3 w[SIDES + 1];
    for (int i = 0; i < SIDES; i++)
        w[i] = b ? n2o_scale(n2o_add(a[i], b[i]), 0.5f) : a[i];
    w[SIDES] = w[0];
    for (int i = 0; i <= PLACES; i++) {
        const n2o_vec3 by = i & 1 ? n2o_scale(n2o_add(w[i >> 1], w[(i >> 1) + 1]), 0.5f) : w[i >> 1];
        row->at[i][0] += by.x;
        row->at[i][1] += by.y;
        row->at[i][2] += by.z;
    }
}

/* ---- colours of a ring: as they are with light, and what light adds and takes. 128 in the fourth: solid. */
typedef struct { color_row now, more, less; } tint;

static void find_tint(const view_ctx *c, int r, int k, bool whole, tint *out)
{
    const n2o_panel *p = c->now->data->level.panel[k];
    /* rings behind the camera are as dark as its own */
    const float fade = faded_by(c, (float)(r > c->behind ? r - c->behind : 0) - c->fraction);
    for (int i = 0; i < SIDES; i++) {
        const float by = p[i].flags & N2O_PANEL_BRIGHT ? 1.0f : fade;
        for (int n = 0; n < 3; n++) {
            const float base = (float)p[i].color[n] * by;
            float lit = base * light.times[r][i][n] + light.add[r][i][n];
            lit = lit > 255.0f ? 255.0f : lit;
            if (whole)
                out->now.at[i * 2][n] = (uint8_t)lit;
            out->more.at[i * 2][n] = lit > base + LEAST ? (uint8_t)(lit - base) : 0;
            out->less.at[i * 2][n] = lit < base - LEAST ? (uint8_t)(base - lit) : 0;
        }
    }
    color_row *rows[3] = { &out->more, &out->less, &out->now };
    for (int m = 0; m < (whole ? 3 : 2); m++) {
        memcpy(rows[m]->at[PLACES], rows[m]->at[0], 3);
        for (int i = 1; i < PLACES; i += 2)
            for (int n = 0; n < 3; n++)
                rows[m]->at[i][n] = (uint8_t)((rows[m]->at[i - 1][n] + rows[m]->at[i + 1][n]) >> 1);
    }
}

static void mean_colors(const color_row *a, const color_row *b, color_row *out)
{
    for (int i = 0; i <= PLACES; i++)
        for (int n = 0; n < 3; n++)
            out->at[i][n] = (uint8_t)((a->at[i][n] + b->at[i][n]) >> 1);
}

static bool any_light(const color_row *a, const color_row *b, int i)
{
    const uint8_t *p = a->at[i], *q = a->at[i + 2], *v = b->at[i], *w = b->at[i + 2];
    return (p[0] | p[1] | p[2] | q[0] | q[1] | q[2] | v[0] | v[1] | v[2] | w[0] | w[1] | w[2]) != 0;
}

/* Panel i of segment k, cut `n` x n, out of n + 1 rows of points and colours. */
static void make_panel(const view_ctx *c, int k, int i, const point_row *const rows[3], const color_row *const colors[3], n2o_blend blend, int n)
{
    const n2o_panel *panel = &c->now->data->level.panel[k][i];
    const n2o_image_ref *ref = &n2o_the_art.wall[n2o_tile_now(panel->tile, c->now->tile_phase)];
    n2o_vertex *v = n2o_shape_grid(n, ref->texture < ART_TEXTURES ? n2o_the_art.texture[ref->texture] : 0, blend);
    if (!v)
        return;
    const int apart = n == 2 ? 1 : 2;
    const float u0 = panel->flip & 1 ? ref->u1 : ref->u0, u1 = panel->flip & 1 ? ref->u0 : ref->u1;
    const float v0 = panel->flip & 2 ? ref->v1 : ref->v0, v1 = panel->flip & 2 ? ref->v0 : ref->v1;
    const float us[3] = { u0, n == 2 ? (u0 + u1) * 0.5f : u1, u1 }, vs[3] = { v0, n == 2 ? (v0 + v1) * 0.5f : v1, v1 };
    for (int row = 0; row <= n; row++)
        for (int column = 0; column <= n; column++, v++) {
            const float *p = rows[row]->at[i * 2 + column * apart];
            const uint8_t *q = colors[row]->at[i * 2 + column * apart];
            v->pos[0] = p[0];
            v->pos[1] = p[1];
            v->pos[2] = p[2];
            v->uv[0] = us[column];
            v->uv[1] = vs[row];
            v->color[0] = q[0];
            v->color[1] = q[1];
            v->color[2] = q[2];
            v->color[3] = 128;
            v->normal[0] = v->normal[1] = v->normal[2] = v->normal[3] = 0;
        }
}

static void find_waves(const view_ctx *c, float phase, n2o_vec3 out[RINGS][SIDES])
{
    const n2o_game *g = c->now;
    const bool floor_only = g->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    for (int r = 0; r < RINGS; r++) {
        point_row row;
        find_row(c, light.first + r, 0, 1.0f, &row);
        for (int i = 0; i < SIDES; i++)
            out[r][i] = floor_only && (i < 1 || i > 5) ? n2o_v3(0.0f, 0.0f, 0.0f)
                      : wobble(c, n2o_v3(row.at[i * 2][0], row.at[i * 2][1], row.at[i * 2][2]), phase);
    }
}

static void add_fine_wave(const view_ctx *c, float phase, point_row *row)
{
    const bool floor_only = c->now->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    for (int i = 0; i <= PLACES; i++) {
        float *p = row->at[i];
        const int a = i >> 1 & 15, b = (i + 1) >> 1 & 15;
        const float by = floor_only ? ((a >= 1 && a <= 5 ? 0.5f : 0.0f) + (b >= 1 && b <= 5 ? 0.5f : 0.0f)) : 1.0f;
        const n2o_vec3 w = n2o_scale(wobble(c, n2o_v3(p[0], p[1], p[2]), phase), by);
        p[0] += w.x;
        p[1] += w.y;
        p[2] += w.z;
    }
}

/* Light on a tube still in all its parts, laid over it; with n2o_walls_by_cpu also the panels that move, whole. */
static void make_rows(view_ctx *c)
{
    const n2o_game *g = c->now;
    const n2o_art *a = &n2o_the_art;
    const int cut = a->tube.detail > 2 ? 2 : a->tube.detail;
    const bool water = g->tube_mode == N2O_TUBE_WATER || g->tube_mode == N2O_TUBE_LIQUID_FLOOR;
    static tint tints[RINGS];
    static n2o_vec3 waves[RINGS][SIDES];
    static point_row points[3];
    static color_row between[3];
    const bool fine = water && n2o_walls_by_cpu == 2, shared = water && !fine;
    const float phase = n2o_mix16(c->before->play_steps, g->play_steps, c->t, 4);
    if (shared)
        find_waves(c, phase, waves);
    int tinted = -1, placed = -1;           /* the last ring whose colours are known, and whose points are in points[cut] */
    float lifted = 0.0f;
    for (int r = 0; r < N2O_TUBE_VIEW + c->behind; r++) {
        const int k = (light.first + r) % g->segments, next = (k + 1) % g->segments;
        const bool moving = a->tube.motion.moves[k] != 0;
        if (!moving && !light.any[r] && !light.any[r + 1])
            continue;
        if (tinted < r)
            find_tint(c, r, k, !all_still, &tints[r]);
        find_tint(c, r + 1, next, !all_still, &tints[r + 1]);
        tinted = r + 1;

        const float lift = moving ? 1.0f : LIGHT_LIFT;
        if (placed == r && lifted == lift)
            points[0] = points[cut];
        else {
            find_row(c, light.first + r, 0, lift, &points[0]);
            if (shared)
                add_wave(&points[0], waves[r], NULL);
        }
        if (cut == 2) {
            find_row(c, light.first + r, 1, lift, &points[1]);
            if (shared)
                add_wave(&points[1], waves[r], waves[r + 1]);
        }
        find_row(c, light.first + r + 1, 0, lift, &points[cut]);
        if (shared)
            add_wave(&points[cut], waves[r + 1], NULL);
        for (int i = placed == r && lifted == lift ? 1 : 0; fine && i <= cut; i++)
            add_fine_wave(c, phase, &points[i]);
        placed = r + 1;
        lifted = lift;

        const point_row *const rows[3] = { &points[0], &points[1], &points[2] };
        const tint *t0 = &tints[r], *t1 = &tints[r + 1];
        const color_row *ends[3][2] = { { &t0->more, &t1->more }, { &t0->less, &t1->less }, { &t0->now, &t1->now } };
        static const n2o_blend k_blend[3] = { N2O_BLEND_ADD, N2O_BLEND_SUB, N2O_BLEND_OPAQUE };
        for (int layer = moving ? 2 : 0; layer < (moving ? 3 : 2); layer++) {
            const color_row *near_end = ends[layer][0], *far_end = ends[layer][1];
            const color_row *const colors[3] = { near_end, cut == 2 ? &between[layer] : far_end, far_end };
            bool ready = cut != 2;
            for (int i = 0; i < SIDES; i++) {
                if (g->data->level.panel[k][i].flags & N2O_PANEL_OPEN || (!moving && !any_light(near_end, far_end, i * 2)))
                    continue;
                if (!ready)
                    mean_colors(near_end, far_end, &between[layer]);
                ready = true;
                make_panel(c, k, i, rows, colors, k_blend[layer], cut);
            }
        }
    }
}

/* ---- light beside the mesh: how much brighter or darker each vertex of a lit panel is, beside its mesh */

typedef struct { int16_t at[PLACES + 2][4]; } glow_row;     /* N2O_LIGHT_ONE is 255. Round the wall, then the first again */

/* Returns bit i for a lit point i; bit 16 is point 0 again. */
static uint32_t find_glow(const view_ctx *c, int r, int k, glow_row *out)
{
    const n2o_panel *p = c->now->data->level.panel[k];
    const float fade = faded_by(c, (float)(r > c->behind ? r - c->behind : 0) - c->fraction);
    uint32_t lit = 0;
    for (int i = 0; i < SIDES; i++) {
        const float *add = light.add[r][i], *times = light.times[r][i], by = p[i].flags & N2O_PANEL_BRIGHT ? 1.0f : fade;
        int16_t *to = out->at[2 * i];
        to[0] = to[1] = to[2] = to[3] = 0;
        if (add[0] == 0.0f && add[1] == 0.0f && add[2] == 0.0f && times[0] == 1.0f && times[1] == 1.0f && times[2] == 1.0f)
            continue;
        for (int n = 0; n < 3; n++) {
            const float base = (float)p[i].color[n] * by, now = base * times[n] + add[n], more = (now > 255.0f ? 255.0f : now) - base;
            if (more > LEAST || more < -LEAST) {
                to[n] = (int16_t)(more * (N2O_LIGHT_ONE / 255.0f));
                lit |= 1u << i;
            }
        }
    }
    lit |= (lit & 1u) << SIDES;
    memcpy(out->at[PLACES], out->at[0], sizeof out->at[0]);
    for (int i = 0; i < SIDES; i++)
        for (int n = 0; n < 4; n++)
            out->at[2 * i + 1][n] = (int16_t)((out->at[2 * i][n] + out->at[2 * i + 2][n]) >> 1);
    return lit;
}

static void light_mesh(const view_ctx *c)
{
    const n2o_tube *t = &n2o_the_art.tube;
    static glow_row rows[2];
    static const glow_row k_none;
    const glow_row *near_row = &k_none;
    uint32_t near_lit = 0;
    int next = 0;
    for (int r = 0; r <= N2O_TUBE_VIEW + c->behind; r++) {
        const int k = (light.first + r) % c->now->segments;
        const glow_row *far_row = &k_none;
        uint32_t far_lit = 0;
        if (light.any[r] && (far_lit = find_glow(c, r, k, &rows[next])) != 0) {
            far_row = &rows[next];
            next ^= 1;
        }
        const uint32_t lit = near_lit | far_lit;
        const uint16_t *first = t->vertex[(k ? k : c->now->segments) - 1];      /* the panels before ring k */
        for (int i = 0; r && lit && i < SIDES; i++) {
            if (!(lit >> i & 3u) || first[i] == N2O_TUBE_NO_VERTEX)
                continue;
            int16_t (*to)[4] = rd_mesh_light(t->mesh[0], c->view, first[i], (uint32_t)((t->detail + 1) * (t->detail + 1)));
            if (!to)
                return;
            const int apart = 2 / t->detail;
            const int16_t (*a)[4] = &near_row->at[2 * i], (*b)[4] = &far_row->at[2 * i];
            for (int j = 0; j <= t->detail; j++, a += apart, b += apart, to++) {
                memcpy(to[0], a[0], sizeof to[0]);
                memcpy(to[(t->detail + 1) * t->detail], b[0], sizeof to[0]);
                for (int n = 0; n < 4 && t->detail == 2; n++)
                    to[3][n] = (int16_t)((a[0][n] + b[0][n]) >> 1);
            }
        }
        near_row = far_row;
        near_lit = far_lit;
    }
}

void n2o_draw_walls(view_ctx *c)
{
    const n2o_game *g = c->now;
    n2o_light_effects(c);
    light_stripes(c);
    if (g->life_flash[c->view])
        light_rainbow((float)g->life_flash[c->view] + 1.0f - c->t);
    light_pulse(c);
    n2o_shapes_walls();
    if (n2o_the_art.tube.motion.lit)
        light_mesh(c);
    else
        make_rows(c);

    n2o_tube_place place = { .origin = c->origin, .view = c->view, .outline = c->shapes_move && !n2o_the_art.tube.motion.skip ? moves[c->view] : NULL };
    n2o_mat34 bent;
    if (g->tube_mode == N2O_TUBE_SWING) {
        bent = g->swing_after;
        for (int i = 0; i < 3 && c->t < 1.0f; i++)
            for (int j = 0; j < 4; j++)
                bent.m[i][j] = n2o_lerp(c->before->swing_after.m[i][j], bent.m[i][j], c->t);
        place.bent = &bent;
        place.bent_from = n2o_the_art.tube.motion.bend_end;
        if (!n2o_the_art.tube.motion.skip) {
            find_bent_rows(c);
            place.rows = bent_rows[c->view];
        }
    }
    n2o_scene *s = c->out;
    const uint32_t used = c->first + s->world_count[c->view], most = g->split && !c->view ? N2O_SCENE_DRAWS / 2 : N2O_SCENE_DRAWS;
    s->world_count[c->view] += n2o_tube_draws_at(&n2o_the_art.tube, &place, c->segment - c->behind, (float)c->behind + c->fraction,
        N2O_TUBE_VIEW + c->behind, g->tile_phase, &s->world[used], used < most ? most - used : 0);
}

/* ---------------------------------------------------------------- the sky of open tubes */

/* 80071670: 198 stars that stream past. Here each is a place in a box that repeats, so nothing has to be remembered. */
static void draw_starfield(view_ctx *c)
{
    enum { STARS = 128 };
    const float box = 8192.0f, deep = 9000.0f;
    uint16_t seed = 0x1D3B;
    for (int i = 0; i < STARS; i++) {
        seed = n2o_random(seed);
        const float x = (float)(seed >> 3) - box * 0.5f;
        seed = n2o_random(seed);
        const float y = (float)(seed >> 3) - box * 0.5f;
        seed = n2o_random(seed);
        float z = (float)seed * (deep / 65536.0f) - c->cam_z;
        z -= deep * floorf(z / deep);
        if (x * x + y * y < 160000.0f || z < 200.0f)
            continue;
        const float bright = (deep - z) / 32.0f, size = 0.9f * z / c->h;
        const n2o_vec3 at = n2o_add(c->eye, n2o_add(n2o_scale(c->fwd, z + 2000.0f), n2o_add(n2o_scale(c->right, x), n2o_scale(c->up, y))));
        const n2o_vec3 behind = n2o_add(at, n2o_scale(c->fwd, 120.0f));
        n2o_draw_sprite(c, at, size, size, &(art_part){ 0 }, n2o_gray(bright), N2O_BLEND_ADD);
        n2o_draw_line(c, at, behind, n2o_gray(bright * 0.5f), n2o_gray(32.0f));
    }
}

/* 800624FC: behind the open tube of a bonus stage a funnel of five rings turns, papered with one of 16 pictures. */
static void draw_funnel(view_ctx *c)
{
    const int picture = 26 + (15 - (c->now->stage & 15));
    const float turn = c->clock * 6.0f, far = 15000.0f;
    const art_part part = n2o_art_image(picture);
    float r = 320.0f, bright = 128.0f;
    for (int ring = 0; ring < 5; ring++, r *= 0.5f, bright -= 25.0f)
        for (int i = 0; i < 16; i++) {
            n2o_vec3 p[4];
            for (int k = 0; k < 4; k++) {
                const float a = turn + 256.0f * (float)(i + (k & 1)), at = (k & 2 ? r * 0.5f : r) * far / 320.0f;
                p[k] = n2o_add(c->eye, n2o_add(n2o_scale(c->fwd, far), n2o_add(n2o_scale(c->right, n2o_fast_sin(a) * at), n2o_scale(c->up, n2o_fast_cos(a) * at))));
            }
            const uint32_t color = n2o_gray(bright), inner = n2o_gray(bright - 25.0f);
            art_part own = part;
            if (i & 1) {
                own.u0 = part.u1;
                own.u1 = part.u0;
            }
            n2o_draw_quad(c, p, &own, (const uint32_t[4]){ color, color, inner, inner }, N2O_BLEND_OPAQUE);
        }
}

void n2o_draw_stars(view_ctx *c)
{
    if (c->now->bonus)
        draw_funnel(c);
    else if (c->now->starfield)
        draw_starfield(c);
}
