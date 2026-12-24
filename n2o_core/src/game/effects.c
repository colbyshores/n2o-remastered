/* Module 6: what only shows and never counts. The original kept these in the pool of objects; here each comes from an
 * event, lives in a list of the view's own, moves one step at a time as 80033690 moved it, and is drawn as 8005AF88's
 * helpers drew it. Local axes as n2o_local: y down, x and z turned half round. Angles are 4096 to a turn. */
#include "view_local.h"

#include <string.h>

enum { EFFECTS = 96 };

/* [0] before the step, [1] after it. */
typedef struct {
    uint8_t type, sub, who;
    bool used;
    int16_t model, age, life;
    uint16_t flags;
    float timer[2], state[2], z[2], lane[2];
} effect;

static struct {
    effect list[EFFECTS];
    int last_clock;
    uint16_t rng;                           /* the effects' own; never the game's */
    int glare;                              /* 80040CA0: 1-18 while a firefly blinds the player */
    bool light;                             /* a firefly's light is on its way; there is never more than one */
    float light_z;
} fx;

static float chance(void)                   /* 0 .. 1 */
{
    fx.rng = n2o_random(fx.rng);
    return (float)fx.rng / 65536.0f;
}

/* ---------------------------------------------------------------- birth */

/* Life in steps; then what the original wrote into the new object. */
typedef struct { uint8_t type, life; uint8_t model; uint16_t flags; } birth;
static const birth k_birth[] = {
    { N2O_T_FX_LASER_HIT, 24, 0x06, 0x10 }, { N2O_T_FX_CATERPILLAR, 60, 0, 0x10 }, { N2O_T_FX_BEETLE, 60, 0x1D, 0x18 },
    { N2O_T_FX_COCOON, 25, 0x20, 0x101B }, { N2O_T_FX_SCORPION, 25, 0x10, 0x210 }, { N2O_T_FX_MINE, 37, 0x24, 0x10 },
    { N2O_T_FX_WALL_SPARK, 80, 5, 0x14 }, { N2O_T_FX_CRASH_BLAST, 100, 0x21, 0x10 }, { N2O_T_FX_CRASH_GLOW, 130, 0x58, 0x210 },
    { N2O_T_FX_CRASH_DEBRIS, 50, 0x21, 0x10 }, { N2O_T_FX_CRASH_RING, 100, 0, 0x10 }, { N2O_T_FX_COIN_TAKEN, 60, 0, 0x10 },
    { N2O_T_FX_BOSS_HIT, 60, 0, 0x10 }, { N2O_T_FX_BUTTERFLY, 60, 0, 0x10 }, { N2O_T_FX_BUTTERFLY_HURT, 51, 0, 0x10 },
    { N2O_T_FX_CHAIN_HIT, 255, 0, 0x10 }, { N2O_T_FX_MOSQUITO, 120, 0, 0x10 }, { N2O_T_FX_MUSHROOM, 60, 0, 0x10 },
    { N2O_T_FX_COLORADO, 25, 0x54, 0x1010 }, { N2O_T_FX_MUZZLE, 16, 0, 0x10 }, { N2O_T_FX_WASP, 60, 0, 0x10 },
    { N2O_T_FX_TARANTULA, 60, 0, 0x10 }, { N2O_T_FX_HOMING_HIT, 60, 0, 0x10 }, { N2O_T_FX_BIG_BURST, 60, 0, 0x10 },
    { N2O_T_FX_SPRAY, 24, 0, 0x10 }, { N2O_T_FX_WIDOW, 120, 0, 0x10 }, { N2O_T_FX_OFFSPRING_RING, 120, 0, 0x10 },
    { N2O_T_FX_LADYBUG, 75, 0, 0x10 }, { N2O_T_FX_OFFSPRING, 104, 0, 0x10 }, { N2O_T_FX_ANT, 51, 0, 0x10 },
    { N2O_T_FX_CRATE, 60, 0, 0x10 }, { N2O_T_FX_BEAM_HIT, 60, 0, 0x10 }, { N2O_T_FX_DISC_HIT, 30, 0, 0x10 },
    { N2O_T_FX_ORBIT_HIT, 255, 0, 0x10 }, { N2O_T_FX_FLY, 60, 0, 0x10 }, { N2O_T_FX_LOUSE_DUST, 25, 0, 0x10 },
    { N2O_T_FX_LOUSE, 60, 0, 0x10 }, { N2O_T_FX_WEB_OPEN, 60, 0, 0x10 }, { N2O_T_FX_SHATTER, 60, 0, 0x10 }, { N2O_T_FX_EGG, 60, 0, 0x10 },
};

static effect *new_effect(int type)
{
    const birth *b = NULL;
    for (size_t i = 0; i < sizeof k_birth / sizeof *k_birth && !b; i++)
        if (k_birth[i].type == type)
            b = &k_birth[i];
    if (!b)
        return NULL;
    effect *oldest = &fx.list[0];
    for (int i = 0; i < EFFECTS; i++) {     /* a full list loses what has been seen longest */
        effect *e = &fx.list[i];
        if (!e->used) {
            oldest = e;
            break;
        }
        if (e->life - e->age < oldest->life - oldest->age)
            oldest = e;
    }
    *oldest = (effect){ .type = (uint8_t)type, .used = true, .model = b->model, .flags = b->flags, .life = b->life };
    return oldest;
}

static void start(effect *e, float timer, float state)
{
    e->timer[0] = e->timer[1] = timer;
    e->state[0] = e->state[1] = state;
}

static void add_effect(const n2o_event *ev)
{
    if (ev->a == N2O_T_FX_FIREFLY_LIGHT) {
        if (!fx.glare && !fx.light) {
            fx.light = true;
            fx.light_z = (float)ev->z;
        }
        return;
    }
    effect *e = new_effect(ev->a);
    if (!e)
        return;
    e->who = ev->who;
    e->sub = (uint8_t)ev->b;
    e->z[0] = e->z[1] = (float)ev->z;
    e->lane[0] = e->lane[1] = (float)(ev->lane & 4095);
    const float number = (float)(int16_t)ev->b;
    switch (e->type) {
    case N2O_T_FX_LASER_HIT: start(e, 16.0f, 0.0f); break;
    case N2O_T_FX_CATERPILLAR: case N2O_T_FX_CRATE: start(e, number, 0.0f); break;
    case N2O_T_FX_BEETLE: e->model = (int16_t)ev->b; break;
    case N2O_T_FX_SCORPION: start(e, 64.0f, 0.0f); break;
    case N2O_T_FX_WALL_SPARK: start(e, 100.0f, 0.0f); break;
    case N2O_T_FX_CRASH_RING: case N2O_T_FX_CRASH_BLAST: case N2O_T_FX_CRASH_DEBRIS: start(e, 0.0f, number); break;
    case N2O_T_FX_MUSHROOM: case N2O_T_FX_ANT: start(e, 0.0f, number); break;
    case N2O_T_FX_MUZZLE: start(e, 16.0f, 0.0f); break;
    default: break;
    }
}

/* 80031FA8: a crash leaves glowing bits on the wall round it. */
static void add_embers(const effect *from)
{
    effect *e = new_effect(N2O_T_FX_CRASH_GLOW);
    if (!e || e == from)
        return;
    const float aside = chance() * 512.0f - 256.0f;
    e->z[0] = e->z[1] = from->z[1];
    e->lane[0] = e->lane[1] = n2o_wrap_lane(from->lane[1] + aside);
    start(e, 2.0f, 100.0f + chance() * 31.0f - from->timer[1]);
}

/* ---------------------------------------------------------------- one step */

static void move(const n2o_game *g, effect *e, float z)
{
    const float lap = (float)g->tube_length;
    e->z[1] += z;
    e->z[1] -= e->z[1] >= lap ? lap : 0.0f;
}

static void step(const n2o_game *g, effect *e)
{
    float *t = &e->timer[1], *s = &e->state[1];
    e->timer[0] = *t;
    e->state[0] = *s;
    e->z[0] = e->z[1];
    e->lane[0] = e->lane[1];
    if (++e->age > e->life) {
        e->used = false;
        return;
    }
    switch (e->type) {
    case N2O_T_FX_LASER_HIT: *t += 10.0f; break;
    case N2O_T_FX_BEETLE:                   /* tumbles away, faster and faster */
        *t -= 30.0f;
        move(g, e, (float)(g->speed_target >> 2) - *t * 0.25f);
        break;
    case N2O_T_FX_COCOON: case N2O_T_FX_COLORADO: *s += 4.0f; break;
    case N2O_T_FX_SCORPION:                 /* swells, then flies apart */
        *s += 4.0f;
        if (*s < 40.0f)
            *t += 8.0f;
        else if (*s < 49.0f)
            e->flags = 0x1011;
        else
            move(g, e, 512.0f);
        break;
    case N2O_T_FX_MINE:
        *t += 3.0f;
        if (*t > 48.0f)
            e->model = (int16_t)(0x24 + ((int)((*t - 48.0f) * 0.125f) > 7 ? 7 : (int)((*t - 48.0f) * 0.125f)));
        break;
    case N2O_T_FX_WALL_SPARK:               /* bounces along the edge */
        e->lane[1] = n2o_wrap_lane(e->lane[1] + ((int)e->z[1] & 6 ? 8.0f : -8.0f));
        *t += (float)e->sub - 127.0f;
        e->sub = (uint8_t)(e->sub - 1 < 0x5F ? e->sub + 0x3F : e->sub - 1);
        *s += 400.0f;
        break;
    case N2O_T_FX_CRASH_BLAST: case N2O_T_FX_CRASH_RING:
        *t += 1.0f;
        *s -= *s > 0.0f ? 1.0f : 0.0f;
        move(g, e, *s);
        if (e->type == N2O_T_FX_CRASH_BLAST && ((int)*t & 7) == 3 && *t < 55.0f)
            add_embers(e);
        break;
    case N2O_T_FX_CRASH_GLOW:
        *t = *s < 32.0f ? *s * 4.0f : 64.0f + fabsf((float)((int)*s & 31) - 16.0f) * 2.0f;
        *s -= 1.0f;
        e->used = *s > 0.0f;
        break;
    case N2O_T_FX_CRASH_DEBRIS: move(g, e, *s); break;
    case N2O_T_FX_COIN_TAKEN:
        *t += 5.0f;
        *s += 5.0f;
        if (*s <= 150.0f)
            move(g, e, (float)g->player[e->who < 2 ? e->who : 0].step);
        break;
    case N2O_T_FX_BOSS_HIT: case N2O_T_FX_BUTTERFLY_HURT: case N2O_T_FX_WASP: case N2O_T_FX_TARANTULA: case N2O_T_FX_BIG_BURST:
    case N2O_T_FX_WIDOW: case N2O_T_FX_OFFSPRING_RING: case N2O_T_FX_LADYBUG: case N2O_T_FX_CATERPILLAR: case N2O_T_FX_CRATE:
    case N2O_T_FX_BEAM_HIT: case N2O_T_FX_FLY: case N2O_T_FX_LOUSE: case N2O_T_FX_EGG:
        *s += 5.0f;
        break;
    case N2O_T_FX_WEB_OPEN:
        *s += 5.0f;
        move(g, e, (float)(g->speed - 40 < 10 ? 10 : g->speed - 40));
        break;
    case N2O_T_FX_BUTTERFLY: case N2O_T_FX_MOSQUITO: case N2O_T_FX_MUSHROOM: case N2O_T_FX_HOMING_HIT: case N2O_T_FX_SPRAY:
    case N2O_T_FX_ANT: case N2O_T_FX_SHATTER:
        *t += 5.0f;
        break;
    case N2O_T_FX_OFFSPRING:
        *t += 5.0f;
        move(g, e, (float)g->speed);
        break;
    case N2O_T_FX_CHAIN_HIT: case N2O_T_FX_ORBIT_HIT: *t += 1.0f; break;
    case N2O_T_FX_MUZZLE:
        *t += 15.0f;
        if (e->sub != 2)
            move(g, e, (float)g->speed_target);
        break;
    case N2O_T_FX_DISC_HIT: case N2O_T_FX_LOUSE_DUST: *s += 10.0f; break;
    default: break;
    }
}

void n2o_view_reset(void)
{
    const uint16_t keep = fx.rng;
    memset(&fx, 0, sizeof fx);
    fx.rng = keep ? keep : 0x2B5D;
    fx.last_clock = -1;
    n2o_trails_reset();
    n2o_stars_reset();
    n2o_stripes_reset();
    n2o_popups_reset();
}

/* 80038B0C: the light goes off when it is less than seven rings away. */
static void light_step(const n2o_game *g)
{
    fx.glare = fx.glare && fx.glare < 18 ? fx.glare + 1 : 0;
    if (!fx.light)
        return;
    const float ahead = n2o_near(g, fx.light_z, (float)g->camera[0].z) - (float)g->camera[0].z;
    if (ahead < 7.0f * 512.0f) {
        fx.light = false;
        fx.glare = ahead > 0.0f;
    }
}

void n2o_view_events(const n2o_game *now)
{
    if (now->clock != fx.last_clock) {      /* else it is paused, and nothing moves; but play can begin behind a help popup, with a message */
        fx.last_clock = now->clock;
        for (int i = 0; i < EFFECTS; i++)
            if (fx.list[i].used)
                step(now, &fx.list[i]);
        light_step(now);
        n2o_stripes_step();
        n2o_popups_step();
        n2o_chain_seen(now);
        n2o_trails_step(now);
        n2o_stars_step(now);
    }
    for (int i = 0; i < now->event_count; i++) {
        const n2o_event *ev = &now->events[i];
        if (ev->kind == N2O_EV_EFFECT)
            add_effect(ev);
        else if (ev->kind == N2O_EV_STRIPE)
            n2o_stripe_begin(ev->lane, ev->a, ev->who);
        else if (ev->kind == N2O_EV_POPUP)
            n2o_popup_begin(now, ev);
    }
}

float n2o_glare(float t)                    /* 0 .. 1: how white the screen is */
{
    if (!fx.glare)
        return 0.0f;
    const float at = (float)fx.glare - 1.0f + t;
    return at < 15.0f ? at / 15.0f : n2o_clamp((19.0f - at) / 4.0f, 0.0f, 1.0f);
}

/* ---------------------------------------------------------------- a glow with its ghosts, 800527B4 */

void n2o_draw_glow(view_ctx *c, n2o_vec3 at, float fade, bool cold)
{
    /* Along the line from the thing through the middle of the screen: where, how large in pixels, colour (8008FDF4). */
    typedef struct { int16_t place, size; uint32_t color; } ghost;
    static const ghost k_ghost[8] = { { 256, 64, 0x808080 }, { 120, 16, 0x57474D }, { 71, 12, 0x33000F }, { 53, 20, 0x202038 },
                                      { -84, 25, 0x302800 }, { -151, 20, 0x291433 }, { -225, 48, 0x400228 }, { -476, 12, 0x001030 } };
    const n2o_vec3 to = n2o_sub(at, c->eye);
    const float x = n2o_dot(to, c->right), y = n2o_dot(to, c->up), z = n2o_dot(to, c->fwd);
    if (z < 96.0f || z > VIEW_FAR)
        return;
    const float sx = x / z * c->h, sy = y / z * c->h, away = sx * sx + sy * sy;    /* pixels from the middle */
    const float strength = 1.0f - (fade + (cold ? 1536.0f : 0.0f) + (away > 24128.0f ? (away - 24128.0f) * 0.5f : 0.0f)) / 4096.0f;
    if (strength <= 0.0f || away > 48256.0f)
        return;
    for (int i = 0; i < 9; i++) {
        /* the ninth is a ring that is larger the nearer the thing is to the middle */
        const float round = 139.0f - fabsf(sx) - fabsf(sy);
        const ghost g = i < 8 ? k_ghost[i] : (ghost){ -412, (int16_t)(round < 2.0f ? 2.0f : round), 0x061416 };
        const float s = (float)g.place / 256.0f, half = (float)g.size * 0.5f * z / 320.0f;
        const n2o_vec3 p = n2o_add(c->eye, n2o_add(n2o_scale(c->fwd, z), n2o_add(n2o_scale(c->right, x * s), n2o_scale(c->up, y * s))));
        const art_part part = n2o_art_image(i == 0 ? 115 : i < 8 ? 155 : 162);
        n2o_draw_sprite(c, p, half, half, &part, n2o_rgb((float)(g.color & 255) * strength, (float)(g.color >> 8 & 255) * strength,
                                                         (float)(g.color >> 16 & 255) * strength), N2O_BLEND_ADD);
    }
}

/* ---------------------------------------------------------------- drawing; t and s are the object's timer and state */

typedef struct { view_ctx *c; const effect *e; n2o_frame f; float t, s; } shown;

static n2o_vec3 at(const shown *k, float x, float y, float z) { return n2o_local(&k->f, x, y, z); }
static float sine(float a) { return n2o_fast_sin(a); }
static float cosine(float a) { return n2o_fast_cos(a); }
static uint32_t dim(uint32_t color, float by)
{
    return n2o_rgb((float)(color & 255) * by, (float)(color >> 8 & 255) * by, (float)(color >> 16 & 255) * by);
}

/* A strip of four-cornered pictures through `count` + 1 pairs of points; every other one may be mirrored. */
static void strip_of(view_ctx *c, const n2o_vec3 *a, const n2o_vec3 *b, int count, const art_part *part, uint32_t color, bool mirror)
{
    for (int i = 0; i < count; i++) {
        art_part p = *part;
        if ((i & 1) && mirror) {
            p.u0 = part->u1;
            p.u1 = part->u0;
        }
        n2o_draw_quad(c, (const n2o_vec3[4]){ a[i], a[i + 1], b[i], b[i + 1] }, &p, (const uint32_t[4]){ color, color, color, color }, N2O_BLEND_ADD);
    }
}

static void strip(view_ctx *c, const n2o_vec3 *a, const n2o_vec3 *b, int count, const art_part *part, uint32_t color) { strip_of(c, a, b, count, part, color, true); }

/* A ring round the thing between two circles, each at a height of its own: 80050538, 80050CB8. */
static void wall_ring(const shown *k, float out, float in, float y_out, float y_in, const art_part *part, uint32_t color)
{
    n2o_vec3 a[9], b[9];
    for (int i = 0; i < 9; i++) {
        const float angle = 512.0f * (float)i, x = cosine(angle), z = sine(angle);
        a[i] = at(k, x * out, y_out, z * out);
        b[i] = at(k, x * in, y_in, z * in);
    }
    strip_of(k->c, a, b, 8, part, color, false);
}

static void draw_offspring(const shown *k)                                       /* 64: stars that rise in a fan */
{
    static const uint8_t k_star[4] = { 231, 232, 233, 233 };
    float reach = k->t * 4.0f, bright = 255.0f - k->t * 0.5f;
    const float less = reach * 0.125f > 128.0f ? 128.0f : reach * 0.125f;
    for (int layer = 0; layer < 4 && bright > 0.0f; layer++, bright -= 50.0f, reach -= less)
        for (int i = 0; i < 9; i++) {
            const float a = 1568.0f + 120.0f * (float)i, r = i & 1 ? reach * 0.75f : reach;
            const n2o_vec3 p = at(k, sine(a) * r, cosine(a) * r + 80.0f, 0.0f);
            n2o_draw_spark(k->c, p, 15.0f * n2o_ctx_depth(k->c, p), 0.0f, k_star[layer], n2o_rgb(bright, bright * 0.5f, bright * 0.5f));
        }
}

/* 63: it takes off on a column of fire, and bursts against the wall 600 above. The numbers: 8008FA98. */
static void draw_ladybug(const shown *k)
{
    enum { CEILING = 600 };
    static const int16_t k_foot[16][2] = { { -1047, 3720 }, { 1013, 3366 }, { 2429, 2481 }, { 3701, 1886 }, { 3540, 502 }, { 3314, -1124 }, { 2526, -3039 },
        { 2059, -3860 }, { 611, -3924 }, { -999, -3715 }, { -2930, -2926 }, { -3687, -2234 }, { -4041, -931 }, { -3751, 904 }, { -2930, 2095 }, { -2961, 3527 } };
    const float s = k->s, reach = (s * 2.0f + 90.0f) / 4096.0f;
    const uint32_t color = s < 121.0f ? n2o_rgb(80.0f - s * 0.47f, 32.0f - s / 15.0f, 40.0f - s * 0.133f) : n2o_gray(24.0f - (s + 120.0f) / 32.0f);
    for (int i = 0; i < 16 && color; i++)
        n2o_draw_spark(k->c, at(k, (float)k_foot[i][0] * reach, 0.0f, (float)k_foot[i][1] * reach), 50000.0f, 32.0f, 117, color);
    const float left = (1.0f - cosine(s * 2.0f)) * 1024.0f, rise = left * 8.0f;
    int burst = 0;
    for (int i = 0; i < 8 && left - 12.0f * (float)i >= 0.0f; i++) {
        const float y = 120.0f * (float)i - rise, size = 80000.0f - 3000.0f * (float)i, less = 24.0f * (float)i;
        if (y > (float)-CEILING) {
            n2o_draw_spark(k->c, at(k, 0.0f, y, 0.0f), size, 64.0f, 117, n2o_rgb(224.0f - 18.0f * (float)i, 176.0f - less, 176.0f - less));
            continue;
        }
        const float turn = 1792.0f * (float)i, down = (float)CEILING + 40.0f * (float)burst++, away = y + down - 300.0f, bright = away / 8.0f + 255.0f;
        if (bright > 0.0f && bright < 256.0f)
            n2o_draw_spark(k->c, at(k, sine(turn) * away * 0.25f, -down, cosine(turn) * away * 0.25f), size, 64.0f, 56, n2o_rgb(bright, bright * 0.5f, bright * 0.25f));
    }
    if (rise < 750.0f) {
        const n2o_frame up = { at(k, 0.0f, -rise, 0.0f), k->f.right, k->f.up, k->f.fwd };
        n2o_draw_model(k->c, 0x56, &up, NULL);
    }
}

static void draw_big_burst(const shown *k, bool twice)                           /* 5C: threes of sparks that climb and turn over */
{
    float climb = k->s > 256.0f ? k->s * 2.0f - 256.0f : k->s;
    const float apart = k->s * 0.25f > 64.0f ? 64.0f : k->s * 0.25f;
    const n2o_frame leaning = n2o_turn_x(k->f, 682.0f);                          /* 8005E540: the others lie back by 60 degrees */
    climb += 1024.0f;
    for (int turn = 0; turn <= (twice ? 1 : 0); turn++) {
        float a = climb;
        for (int i = 0; i < 12 && a < 3072.0f; i++, a += apart) {
            const float r = 336.0f - sine(a) * 256.0f, y = cosine(a) * 512.0f + 80.0f, n = (float)i;
            const uint32_t color = twice ? n2o_rgb(48.0f + 17.0f * n, 48.0f + 13.0f * n, 48.0f + 6.0f * n)
                                         : n2o_rgb(48.0f + 11.0f * n, 48.0f + 17.0f * n, 48.0f + 6.0f * n);
            for (int j = 0; j < 3; j++) {
                const float b = 1365.0f * (float)j;
                n2o_draw_spark(k->c, n2o_local(turn ? &leaning : &k->f, sine(b) * r, y, cosine(b) * r), 14000.0f + 1500.0f * n, 0.0f, 117, color);
            }
        }
    }
    if (k->s < 64.0f) {
        const float glow = k->s < 32.0f ? 95.0f + k->s : 159.0f - k->s, color[4] = { glow / 128.0f, glow / 128.0f, glow / 128.0f, 1.0f };
        n2o_draw_model(k->c, 0x7E, &k->f, &(model_look){ .color = color });
    }
}

static void draw_splash(const shown *k)                                          /* 5F, 61: slime along the wall */
{
    const float back = k->s * 4.0f > 800.0f ? 800.0f : k->s * 4.0f, bright = 1.0f - k->s / 600.0f;
    const art_part part = n2o_art_image(170);
    const uint32_t color = n2o_gray(128.0f * bright);
    n2o_draw_quad(k->c, (const n2o_vec3[4]){ at(k, -183, 78, -back), at(k, 183, 78, -back), at(k, -183, 78, 0), at(k, 183, 78, 0) }, &part,
                  (const uint32_t[4]){ color, color, color, color }, N2O_BLEND_ADD);
}

static void draw_dust(const shown *k)                                            /* 6F: two pairs of lines that fly up and away beside it */
{
    const uint32_t color = n2o_gray(255.0f - k->s), low = dim(color, 1.0f / 16.0f);
    const float aside = k->s * 4.0f;
    float ahead = -aside, up = aside * 0.5f;
    for (int i = 0; i < 2; i++, ahead -= 200.0f, up *= 0.5f)
        for (int side = -1; side <= 1; side += 2)
            n2o_draw_line(k->c, at(k, aside * (float)side, -up, ahead * 2.0f), at(k, aside * 0.5f * (float)side, up * -0.5f, ahead), color, low);
}

static void draw_louse(const shown *k)                                           /* 70: a spiral of 24 sparks */
{
    if (k->s < 120.0f)
        n2o_draw_model(k->c, 0x6B, &k->f, NULL);
    for (int i = 0; i < 12; i++) {
        const float n = (float)i, a = k->s * 16.0f + 341.0f * n, r = (20000.0f + 256.0f * k->s + 64.0f * k->s * n) / 640.0f;
        const float bright = 1.0f - n2o_clamp((k->s * 32.0f - 2500.0f - k->s * n) / 4096.0f, -0.6f, 1.0f), size = r * 0.625f * (600.0f - k->s);
        const n2o_vec3 off = n2o_add(n2o_scale(k->c->right, sine(a) * r), n2o_scale(k->c->up, cosine(a) * r));
        n2o_draw_spark(k->c, n2o_add(k->f.pos, off), size, 0.0f, 117, dim(0xF0D0F0, bright));
        n2o_draw_spark(k->c, n2o_sub(k->f.pos, off), size, 0.0f, 117, dim(0xF0D0F0, bright));
    }
}

/* 55, 72: rings of fire that widen and cool, from explosion pictures 146 to 150. The rings: 8008FBA4 and on. */
static void draw_fire_rings(const shown *k, int look)
{
    typedef struct { uint8_t reach, cool, height, count; } ring;
    static const ring k_mushroom[5] = { { 35, 3, 0, 1 }, { 43, 2, 60, 3 }, { 114, 2, 117, 5 }, { 192, 0, 188, 7 }, { 82, 0, 255, 3 } };
    static const ring k_web[4] = { { 35, 3, 0, 1 }, { 43, 2, 50, 3 }, { 74, 1, 128, 4 }, { 82, 0, 255, 4 } };
    static const ring k_mine[5] = { { 255, 3, 0, 7 }, { 200, 2, 64, 5 }, { 108, 1, 108, 4 }, { 80, 2, 152, 3 }, { 32, 0, 192, 2 } };
    const ring *r = look == 1 ? k_web : look == 2 ? k_mine : k_mushroom;
    float t = k->t, turn = t * 16.0f;                                           /* 8004F5AC */
    for (int i = 0; i < (look == 1 ? 4 : 5); i++) {
        turn += 819.0f;
        float height = (float)r[i].height * (t < 128.0f ? t / 128.0f : 1.0f);
        const float reach = (float)r[i].reach * (t + 50.0f) / 256.0f;
        const float bright = t < 241.0f ? 128.0f : 300.0f - t;
        if (bright < 9.0f)
            break;
        const int cool = r[i].cool + (t > 210.0f) + (t > 240.0f);
        float own = t;
        for (int j = 0; j < r[i].count; j++, turn += 4096.0f / (float)r[i].count, height += 20.0f) {
            own += 5.0f;
            const int picture = cool + (own > 180.0f);
            n2o_draw_spark(k->c, at(k, sine(turn) * reach, 80.0f - height, cosine(turn) * reach), 40000.0f, 48.0f,
                           146 + (picture > 4 ? 4 : picture), n2o_gray(bright));
        }
        t = own;                                                                 /* each ring is older than the one below it */
    }
}

static void draw_widow(const shown *k)                                           /* 5F */
{
    const float s = k->s, bright = 128.0f - s, green = bright - s * 0.5f > 0.0f ? bright - s * 0.5f : 0.0f;
    for (int i = 0; bright > 0.0f && i < 32; i++) {
        const float a = s + 128.0f * (float)i, r = s * 4.0f + 50.0f;
        n2o_draw_spark(k->c, at(k, sine(a) * r, cosine(a) * r * 0.25f, cosine(a) * r - 100.0f), 40000.0f, 32.0f, 20,
                       n2o_rgb(bright * 1.125f, green * 0.875f, bright * 0.5f));
    }
    n2o_draw_model(k->c, s > 90.0f ? 0x61 : 0x4A, &k->f, NULL);
    draw_splash(k);
    const float grown = s * 1.5f, size = 1.0f - grown / 1024.0f;
    if (size > 0.0f)
        n2o_draw_exploding(k->c, 0x60, &k->f, &(model_look){ .scale = { size, size, 1.0f + grown / 64.0f } }, 0x0080FF, 4.0f, grown - 160.0f);
}

static void draw_mosquito(const shown *k)                                        /* 53: three puffs and the bare legs */
{
    const float t = k->t, bright = (190.0f - t) * 2.0f, up = sine(t * 16.0f) * 64.0f;
    const uint32_t color = n2o_rgb(bright, bright * 0.12f, bright * 0.12f);
    n2o_draw_model(k->c, t < 72.0f ? 0x49 : 0x4F, &k->f, NULL);
    n2o_draw_spark(k->c, at(k, t, up, 0.0f), 20000.0f + 256.0f * t, 0.0f, 159, color);
    n2o_draw_spark(k->c, at(k, -t, up, 0.0f), 20000.0f + 256.0f * t, 0.0f, 159, color);
    n2o_draw_spark(k->c, at(k, 0.0f, up * -2.0f, 0.0f), 60000.0f + 512.0f * t, 0.0f, 159, color);
}

static void draw_wasp(const shown *k)                                            /* 58: blades of light and a green flash */
{
    static const uint8_t k_blade[7][4] = { { 3, 36, 12, 43 }, { 35, 35, 42, 25 }, { 60, 30, 68, 23 }, { 105, 12, 115, 20 },
                                           { 135, 22, 149, 36 }, { 187, 29, 194, 39 }, { 213, 19, 224, 16 } };
    const float s = k->s, first = s < 32.0f ? (s + 1.0f) / 32.0f : s < 80.0f ? 1.0f : n2o_clamp((212.0f - s) / 132.0f, 0.0f, 1.0f);
    const float bright = s < 32.0f ? (s + 2.0f) * 4.0f : s < 80.0f ? 128.0f : (335.0f - s) * 0.5f;
    const float size = (k->e->sub ? 0.5f : 1.0f), reach = first * 567.0f * size;
    const uint32_t core = k->e->sub ? 0x8888FF : 0x88FF88;
    for (int i = 0; i < 7 && reach > 0.0f; i++) {
        const uint8_t *b = k_blade[i];
        const float a = s * 4.0f + (float)b[0] * 16.0f, d = s * 4.0f + (float)b[2] * 16.0f;
        const float ra = reach * (float)b[1] / 43.0f, rd = reach * (float)b[3] / 43.0f;
        const n2o_vec3 p[3] = { n2o_add(k->f.pos, n2o_add(n2o_scale(k->c->right, sine(a) * ra), n2o_scale(k->c->up, cosine(a) * ra))),
                                n2o_add(k->f.pos, n2o_add(n2o_scale(k->c->right, sine(d) * rd), n2o_scale(k->c->up, cosine(d) * rd))), k->f.pos };
        n2o_draw_triangle(k->c, p, (const uint32_t[3]){ 0, 0, core }, N2O_BLEND_ADD);
    }
    n2o_draw_spark(k->c, k->f.pos, (s < 32.0f ? (s + 1.0f) / 32.0f : (345.0f - s) / 313.0f) * 135168.0f * size, 0.0f, 168,
                   k->e->sub ? n2o_rgb(bright, 0.0f, 0.0f) : n2o_gray(bright));
    if (k->e->sub)
        n2o_draw_glow(k->c, k->f.pos, s * 8.0f + 200.0f, true);
    else if (s < 72.0f)
        n2o_draw_model(k->c, 0x4D, &k->f, NULL);
}

/* 59: belts of flame round the spider, wider and lower with time (80050180): one goes while the next is there already.
 * Radius and height of the six: 8008FC18; which of them in each eighth of a cycle, and how: 8008FBF8. */
static void draw_belt(const shown *k, float r, float tall, float bright)
{
    const float scroll = k->s - 128.0f * floorf(k->s / 128.0f), u = scroll > 64.0f ? 127.0f - scroll : scroll;
    const art_part part = n2o_art_part(89, 128.0f, 64.0f, u, 0.0f, 60.0f, 63.0f);
    n2o_vec3 low[9], high[9];
    for (int i = 0; i < 9; i++) {
        const float a = k->s * 4.0f + 512.0f * (float)i;
        low[i] = at(k, sine(a) * r, 100.0f, cosine(a) * r);
        high[i] = at(k, sine(a) * r, 100.0f - tall, cosine(a) * r);
    }
    strip(k->c, high, low, 8, &part, n2o_gray(bright));
}

static void draw_tarantula(const shown *k)
{
    static const uint8_t k_belt[6][2] = { { 0x2A, 0xFF }, { 0x4A, 0xD5 }, { 0x60, 0x83 }, { 0x76, 0x45 }, { 0xA0, 0x39 }, { 0xCD, 0x20 } };
    const float s = k->s * 1.5f;
    const int stage = (int)(k->s / 32.0f);
    const float part = k->s / 32.0f - (float)stage;
    if (s < 301.0f) {
        n2o_draw_exploding(k->c, 0x4B, &k->f, NULL, 0x0040FF, 5.0f, s * 2.0f - 525.0f);
        if (stage >= 1 && stage <= 6)
            draw_belt(k, 2.0f * (float)k_belt[stage - 1][0], 2.0f * (float)k_belt[stage - 1][1], 128.0f * (1.0f - part));
        if (stage <= 5)
            draw_belt(k, 2.0f * (float)k_belt[stage][0], 2.0f * (float)k_belt[stage][1] * (stage ? 1.0f : part), stage == 5 ? 128.0f * part : 128.0f);
    }
    if (s >= 121.0f) {
        const float size = s < 301.0f ? s * 13.0f / 4096.0f : 1.0f;
        n2o_draw_model(k->c, 0x59, &k->f, &(model_look){ .scale = { size, size, 1.0f } });
    }
}

static void draw_chain_hit(const shown *k)                                       /* 52: two flat shock rings */
{
    const float t = k->t, blue = t < 241.0f ? 255.0f - t : 15.0f, other = blue * 0.75f - (t > 128.0f ? 64.0f : t * 0.5f);
    const float r = (t > 128.0f ? 128.0f : t) + 32.0f;
    const uint32_t color = n2o_rgb(other, other, blue);
    const art_part part = n2o_art_part(163, 64.0f, 8.0f, 0.0f, 0.0f, 32.0f, 8.0f), second = n2o_art_part(163, 64.0f, 8.0f, 31.0f, 0.0f, 32.0f, 8.0f);
    const float y[3] = { cosine(t * 16.0f + 2048.0f) * 128.0f - 128.0f, cosine(t * 16.0f + 3048.0f) * 128.0f - 128.0f, cosine(t * 16.0f + 4048.0f) * 128.0f - 128.0f };
    wall_ring(k, r * 3.0f, r * 1.125f, y[0], y[1], &part, color);
    wall_ring(k, r * 1.125f, r * 0.42f, y[1], y[2], &second, color);
}

static void draw_muzzle(const shown *k)                                          /* 57: a ring that flies ahead */
{
    const float t = k->t > 255.0f ? 255.0f : k->t;
    float wide, tall;
    uint32_t color;
    if (k->e->sub == 1) {
        wide = (t + 128.0f) * 1024.0f;
        tall = wide;
        const float bright = t < 64.0f ? t * 2.0f : (255.0f - t) * 0.5f;
        if (t >= 64.0f) {
            tall = wide * (256.0f - t) / 256.0f;
            wide = wide * (t + 128.0f) / 128.0f;
        }
        color = n2o_gray(bright);
    } else if (k->e->sub == 2) {
        wide = tall = (t + 32.0f) * 512.0f;
        color = n2o_rgb(255.0f - t, 0.0f, 0.0f);
    } else {
        wide = tall = (340.0f - t) * 1024.0f;
        color = n2o_rgb(t * 0.125f, t * 0.5f, t * 0.125f);
    }
    const art_part part = n2o_art_image(162);
    n2o_draw_sprite(k->c, k->f.pos, wide / 640.0f, tall / 640.0f, &part, color, N2O_BLEND_ADD);
}

static void draw_spray(const shown *k)                                           /* 5D: twenty needles */
{
    const float t = k->t, r = (t + 8.0f) * 2048.0f / 320.0f;
    const uint32_t color = n2o_gray((128.0f - t) * 2.0f);
    for (int i = 0; i < 20; i++) {
        const float a = t + 204.8f * (float)i, own = i & 1 ? r * 0.875f : r;
        const float x = sine(a) * own, y = cosine(a) * own * (k->e->sub ? 0.5f : 1.0f);
        const n2o_vec3 to = n2o_add(n2o_scale(k->c->right, x), n2o_scale(k->c->up, y));
        n2o_draw_line(k->c, k->e->sub ? n2o_add(k->f.pos, n2o_scale(to, 0.5f)) : k->f.pos, n2o_add(k->f.pos, to), 0, color);
    }
}

static void draw_homing_hit(const shown *k)                                      /* 5B */
{
    const float t = k->t, red = t < 241.0f ? 255.0f - t : 15.0f, other = red * 0.75f - (t > 128.0f ? 64.0f : t * 0.5f);
    const float r = ((t > 128.0f ? 128.0f : t) + 128.0f) * (k->e->sub ? 1.0f : 2.0f);
    const art_part part = n2o_art_image(197);
    wall_ring(k, r, r * 0.375f, (t > 128.0f ? 128.0f : t) * -0.5f - 64.0f, 0.0f, &part, n2o_rgb(red, other, other));       /* a dish */
    if (!k->e->sub)
        n2o_draw_glow(k->c, k->f.pos, t * 8.0f, false);
}

static void draw_coin_taken(const shown *k)                                      /* 4C: a wreath of stars that opens */
{
    /* 8008FC24: a star, white first and gold last or the other way, and its six rays, whose tips have colours of their own. */
    static const uint32_t k_star[8] = { 0xB4B400, 0xAAA000, 0xA08C00, 0x967800, 0x8C6400, 0x825000, 0x783C00, 0x6E2800 },
        k_ray[8] = { 0xFFFFFF, 0xC8FFFF, 0xB4E6E6, 0x80DADA, 0x64B4B4, 0x50A0B4, 0x3C96B4, 0x1E8CAA },
        k_tip[6] = { 0x352E00, 0x400073, 0x691C09, 0x004040, 0x0C4419, 0x401240 };
    const art_part star = n2o_art_image(57);
    const int count = (k->e->sub & 6) | 8;
    const float t = k->t, r = t * 2.0f + 40.0f, most = n2o_ctx_depth(k->c, k->f.pos) * 32.0f / k->c->h, size = r * 0.25f > most ? most : r * 0.25f;
    const float fade = t > 270.0f ? n2o_clamp((300.0f - t) / 30.0f, 0.0f, 1.0f) : 1.0f;
    for (int i = 0; i < count; i++) {
        const float a = t * 8.0f + 4096.0f * (float)i / (float)count;
        const n2o_vec3 p = n2o_add(k->f.pos, n2o_sub(n2o_scale(k->c->right, sine(a) * r), n2o_scale(k->c->up, cosine(a) * r)));
        const n2o_vec3 x = n2o_scale(k->c->right, size), y = n2o_scale(k->c->up, size);
        const int hue = ((int)(k->c->clock * 0.5f) + i) & 7;
        const uint32_t color = dim(k_star[hue], fade), ray = dim(k_ray[hue], fade);
        n2o_draw_quad(k->c, (const n2o_vec3[4]){ n2o_sub(p, x), n2o_add(p, y), n2o_sub(p, y), n2o_add(p, x) }, &star,
                      (const uint32_t[4]){ color, color, color, color }, N2O_BLEND_ADD);
        for (int j = 0; j < 6; j++) {
            const float b = t * 32.0f + 682.7f * (float)j;
            n2o_draw_line(k->c, n2o_add(p, n2o_sub(n2o_scale(x, sine(b)), n2o_scale(y, cosine(b)))), p, dim(k_tip[j], fade), ray);
        }
    }
}

/* 4B: the curtain of fire of a crash, over nine points of the outline beside the ship, with sparks on it. */
static void draw_crash_ring(const shown *k)
{
    static const uint8_t k_high[9] = { 0, 38, 76, 102, 128, 102, 76, 38, 0 };    /* 8008FC70, of 256 towards the middle of the tube */
    const float t = k->t, z = n2o_near(k->c->now, k->e->z[1], k->c->cam_z) - 950.0f;      /* 80051F6C works with the rings before it: measured */
    const float bright = t < 69.0f ? 128.0f : t < 100.0f ? (100.0f - t) * 4.0f : 0.0f;
    const n2o_frame path = n2o_ctx_path(k->c, z);
    const int first = (n2o_lane_edge(&k->c->now->ring[0], (int)k->e->lane[1]) + 12) & 15;
    const n2o_vec3 from = path.pos;         /* the axis */
    float strength[9], inside[9];
    for (int i = 0; i < 9; i++) {
        const int side = i < 4 ? i : 8 - i;
        const float own = t + 12.0f * (float)(side > 3 ? 3 : side), flicker = t + 13.0f * (float)(i + 1), wave = flicker - 32.0f * floorf(flicker / 32.0f);
        strength[i] = own < 32.0f ? own : n2o_lerp(32.0f, bright, n2o_clamp((own - 32.0f) / 6.0f, 0.0f, 1.0f));
        inside[i] = 1.0f - ((float)k_high[i] + 4.0f * (wave > 16.0f ? 32.0f - wave : wave)) / 256.0f * (t < 32.0f ? 1.0f : bright / 128.0f);
    }
    const float scroll = t - 128.0f * floorf(t / 128.0f);
    n2o_vec3 wall[17];
    n2o_draw_curtain(k->c, &path, from, z, 1.0f, inside, first, 8, strength, scroll > 63.0f ? 127.0f - scroll : scroll, wall);
    const float glow = t < 69.0f ? 1.0f : n2o_clamp((100.0f - t) / 32.0f, 0.0f, 1.0f), out = n2o_clamp(t / 16.0f, 0.0f, 1.0f);
    for (int i = 1; i < 8; i++) {           /* one spark over each point of the wall, 80052190: some of them flicker */
        const int beat = (int)(t * 0.5f) + 10 * i;
        const float up = n2o_dot(n2o_sub(from, wall[i]), k->c->up) * (1.0f - (inside[i] * 127.0f + 128.0f) * 6.0f / 2048.0f);
        const n2o_vec3 p = n2o_add(wall[i], n2o_scale(k->c->up, up));
        n2o_draw_spark(k->c, n2o_lerp3(wall[4], p, out), 128000.0f * (beat & 32 ? (float)((beat & 16 ? ~beat : beat) & 15) / 16.0f + 0.25f : 1.0f), 32.0f, 106, dim(0x4D5CFF, glow));
    }
}

static const int8_t k_ant_spark[10][3] = { { 22, -74, 95 }, { 25, -77, 33 }, { 43, -57, 2 }, { 82, -59, -9 }, { 63, -41, -20 }, { 100, -7, -38 }, { 43, -57, -47 },
                                           { 87, -39, -56 }, { 41, -57, -75 }, { 22, -24, -79 } };      /* 8008FE94, the last halved */
static void draw_ant(const shown *k)                                             /* 65 */
{
    const float size = k->t / 64.0f + 0.5f, bright = 255.0f - k->t;
    n2o_draw_exploding(k->c, 0x46, &k->f, NULL, 0x4040FF, 2.0f, k->t - 125.0f);
    for (int i = 0; i < 20; i++) {
        const int8_t *p = k_ant_spark[i % 10];
        n2o_draw_spark(k->c, at(k, (float)p[0] * size * (i < 10 ? -1.0f : 1.0f), (float)p[1] * size, (float)p[2] * 2.0f), 30000.0f, 0.0f, 117, n2o_rgb(bright, bright * 0.5f, bright));
    }
}

static void draw_stream(const shown *k, int image)                               /* 67, 38: eight that fly up one after another */
{
    float a = k->t, up = k->s * 16.0f - 800.0f;
    for (int i = 0; i < 8; i++, a += 6436.0f, up += 100.0f) {
        if (up < 0.0f || up >= 2048.0f)
            continue;
        const float r = 256.0f - sine(up + 1024.0f) * 256.0f;
        n2o_draw_spark(k->c, at(k, sine(a) * r, cosine(up + 1024.0f) * 256.0f, cosine(a) * r), 20000.0f, 0.0f, image, 0x808080);
    }
}

static void draw_beam_hit(const shown *k)                                        /* 68: a disc of colours that folds open */
{
    const float s = k->s, edge = s * 8.0f, fold = edge < 1024.0f ? edge : 2047.0f - edge, flat = fold - 512.0f * floorf(fold / 512.0f);
    const float bright = s > 268.0f ? (300.0f - s) * 4.0f : s + 10.0f > 128.0f ? 128.0f : s + 10.0f;
    n2o_vec3 a[9], b[9];
    for (int i = 0; i < 9; i++) {
        const float angle = s * 32.0f + (i & 1 ? 0.0f : flat) - 1024.0f * (float)(i >> 1);
        a[i] = at(k, sine(angle) * 256.0f, cosine(angle) * 256.0f, 0.0f);
        b[i] = at(k, sine(angle) * 0.5f * s, cosine(angle) * 0.5f * s, 0.0f);
    }
    const art_part part = n2o_art_part(59, 32.0f, 16.0f, 0.0f, 0.0f, 32.0f, 16.0f);
    strip(k->c, a, b, 8, &part, n2o_gray(bright));
}

static void draw_disc_hit(const shown *k)                                        /* 69: five golden rings side by side */
{
    const float left = 300.0f - k->s, r = k->s * 0.8f;
    const float bright = left > 128.0f ? 128.0f : left;
    const art_part part = n2o_art_image(171);
    for (int i = -2; i <= 2 && bright > 0.0f; i++) {
        n2o_vec3 a[9], b[9];
        for (int j = 0; j < 9; j++) {
            const float angle = 512.0f * (float)j, x = sine(angle) * r, y = cosine(angle) * r;
            const n2o_vec3 middle = at(k, 100.0f * (float)i, 0.0f, 0.0f);
            a[j] = n2o_add(middle, n2o_sub(n2o_scale(k->c->right, x), n2o_scale(k->c->up, y)));
            b[j] = n2o_lerp3(middle, a[j], 0.5f);
        }
        strip(k->c, a, b, 8, &part, n2o_rgb(bright, bright * 0.5f, bright * 0.5f));
    }
}

static void draw_orbit_hit(const shown *k)                                       /* 6C: four tongues of fire and a red disc on the wall */
{
    const float t = k->t, up = 190.0f - t > 160.0f ? (t + 10.0f) * 4.0f : 190.0f - t;
    art_part flame = n2o_art_image(234);
    const art_part disc = n2o_art_image(235);
    const float left = flame.u0;            /* the tall side of the flame is in the middle */
    flame.u0 = flame.u1;
    flame.u1 = left;
    const uint32_t plain[4] = { 0x808080, 0x808080, 0x808080, 0x808080 }, red = n2o_gray(255.0f - t);
    const n2o_vec3 foot = at(k, 0, 70, 0), top = at(k, 0, 80.0f - up, 0);
    for (int i = 0; i < 4 && up > 0.0f; i++) {
        const float x = i == 0 ? up : i == 2 ? -up : 0.0f, z = i == 1 ? up : i == 3 ? -up : 0.0f;
        n2o_draw_quad(k->c, (const n2o_vec3[4]){ top, at(k, x, 80.0f - up, z), foot, at(k, x, 70.0f, z) }, &flame, plain, N2O_BLEND_ADD);
    }
    const float r = t * 4.0f;
    n2o_draw_quad(k->c, (const n2o_vec3[4]){ at(k, r, 76, 0), at(k, 0, 76, r), at(k, 0, 76, -r), at(k, -r, 76, 0) }, &disc,
                  (const uint32_t[4]){ red, red, red, red }, N2O_BLEND_ADD);
}

/* 75, 4D: a crown of light rays round it. */
static void draw_crown(const shown *k, int around, int high, uint32_t color)
{
    const float out = k->s * 2.0f;
    for (int i = 0; i < around; i++) {
        const float turn = out + 4096.0f * (float)i / (float)around, cs = cosine(turn), sn = sine(turn);
        for (int j = 0; j < high; j++) {
            const float a = 1024.0f + (high == 4 ? 256.0f : 170.0f) * (float)j, x = sine(a), y = cosine(a) * (high == 4 ? 2.0f : 1.0f);
            const n2o_vec3 p = at(k, x * (out + 60.0f) * cs, y * (out + 60.0f) + 80.0f, x * (out + 60.0f) * -sn);
            const n2o_vec3 q = at(k, x * out * cs, y * out + 80.0f, x * out * -sn);
            n2o_draw_line(k->c, p, q, color, 0);
        }
    }
}

static void draw_egg(const shown *k)                                             /* 75 */
{
    const float bright = 301.0f - k->s > 255.0f ? 255.0f : 301.0f - k->s, low = bright * 0.25f;
    const uint32_t color = k->e->sub ? n2o_rgb(bright, low, low) : n2o_rgb(low, bright, low);
    draw_crown(k, 7, 4, color);
    const float wide = 60000.0f / 640.0f, tall = wide * (301.0f - k->s) / 127.0f;
    const art_part part = n2o_art_image(252);
    n2o_draw_sprite(k->c, k->f.pos, wide, tall, &part, color, N2O_BLEND_ADD);
}

static void draw_fly(const shown *k)                                             /* 6E: three pairs of bat wings, one after another */
{
    float turn = 1024.0f, other = 3072.0f, age = k->s, inner = age * 32.0f + 640.0f;
    for (int i = 0; i < 3; i++, turn += 341.0f, other -= 341.0f, inner -= 1600.0f, age -= 50.0f) {
        const float bright = 200.0f - age > 127.0f ? 127.0f : 200.0f - age;
        if (age <= 0.0f || bright <= 0.0f)
            continue;
        const float out = (age + 20.0f) * 4.0f, in = (inner - out) * 0.125f;
        for (int side = 0; side < 2; side++) {
            const float a = side ? other : turn;
            const n2o_vec3 tip = at(k, sine(a) * out, cosine(a) * out, 0), root = at(k, sine(a) * out * 0.25f, cosine(a) * out * 0.25f, 0);
            const n2o_vec3 l = at(k, sine(a + 200.0f) * in, cosine(a + 200.0f) * in, 0), r = at(k, sine(a - 200.0f) * in, cosine(a - 200.0f) * in, 0);
            const uint32_t color = n2o_rgb(bright, bright * 2.0f, bright);
            n2o_draw_quad(k->c, (const n2o_vec3[4]){ l, root, tip, r }, NULL, (const uint32_t[4]){ 0, 0, color, 0 }, N2O_BLEND_ADD);     /* the fold runs from root to tip */
            n2o_draw_line(k->c, tip, root, n2o_rgb(bright * 2.0f, bright * 2.0f, bright * 2.0f), 0);
        }
    }
}

static void draw_web_open(const shown *k)                                        /* 71: a flare */
{
    const float grown = k->s + 40.0f > 256.0f ? 256.0f : k->s + 40.0f, bright = 300.0f - k->s > 255.0f ? 255.0f : 300.0f - k->s;
    n2o_draw_spark(k->c, k->f.pos, grown * 1024.0f, 0.0f, 106, n2o_gray(bright));
}

/* 80052C68: grey light fills the tube at that place. */
static void draw_haze(const shown *k, float z)
{
    const n2o_frame path = n2o_ctx_path(k->c, z);
    const uint32_t middle = n2o_gray(144.0f * n2o_clamp((104.0f - k->s) / 40.0f, 0.0f, 1.0f));
    for (int i = 0; i < 16; i++) {
        const float a = 256.0f * (float)i;
        const n2o_vec3 p[3] = { path.pos, n2o_ctx_place(k->c, z, a, 0.0f).pos, n2o_ctx_place(k->c, z, n2o_wrap_lane(a + 256.0f), 0.0f).pos };
        n2o_draw_triangle(k->c, p, (const uint32_t[3]){ middle, i & 1 ? 0x182828 : 0x181818, i & 1 ? 0x181818 : 0x182828 }, N2O_BLEND_ADD);
    }
}

static void draw_crash(const shown *k)                                           /* 45 */
{
    const float t = k->t, late = t > 20.0f ? t - 20.0f : 0.0f;
    const n2o_player *p = &k->c->now->player[k->e->who & 1];
    const n2o_frame ship = n2o_turn_x(n2o_turn_y_axis(k->f, 2048.0f), t);
    n2o_draw_model(k->c, 0x21, &k->f, NULL);
    n2o_draw_shattered(k->c, n2o_ship_model(k->e->who & 1, p->ship), &ship, NULL, late < 60.0f ? late * 0.5f : late - 30.0f, 1.0f);
    const float flare = t < 17.0f ? t * 2.0f : t < 68.0f ? 32.0f : 100.0f - t;
    n2o_draw_glow(k->c, k->f.pos, (32.0f - flare) * 256.0f, false);
}

static void draw_effect(view_ctx *c, const effect *e)
{
    const float t = c->t, z1 = n2o_near(c->now, e->z[1], c->cam_z), z0 = n2o_near(c->now, e->z[0], z1);
    const float z = n2o_lerp(z0, z1, t), ahead = z - c->cam_z;
    if (ahead < 0.0f || ahead > (float)(N2O_TUBE_VIEW * N2O_SEGMENT))
        return;
    shown k = { .c = c, .e = e, .t = n2o_lerp(e->timer[0], e->timer[1], t), .s = n2o_lerp(e->state[0], e->state[1], t) };
    float turned = e->lane[0] - e->lane[1];
    turned += turned > 2048.0f ? -4096.0f : turned < -2048.0f ? 4096.0f : 0.0f;
    const float lane = n2o_wrap_lane(e->lane[1] + turned * (1.0f - t));
    const float height = e->type == N2O_T_FX_WALL_SPARK || e->type == N2O_T_FX_COIN_TAKEN ? k.t : e->type == N2O_T_FX_BEETLE ? 300.0f
                       : e->type == N2O_T_FX_LOUSE ? 120.0f : e->type == N2O_T_FX_WASP ? 400.0f : 90.0f;
    k.f = n2o_stand(c, z, lane, height, e->flags, k.t, k.s);
    const model_look scaled = { .scale = { k.t / 64.0f, k.t / 64.0f, 1.0f } };
    switch (e->type) {
    case N2O_T_FX_LASER_HIT: {                                                   /* 8007F51C: the model grows with the light */
        const float bright = 1.0f - k.t / 280.0f, color[4] = { bright, bright, bright, 1.0f };
        n2o_draw_model(c, e->model, &k.f, &(model_look){ .color = color });
        break;
    }
    case N2O_T_FX_CATERPILLAR: {
        draw_stream(&k, 54);
        const n2o_frame whirl = n2o_turn_y_axis(k.f, 2048.0f + k.s * 32.0f);      /* 8005DC2C */
        n2o_draw_exploding(c, 0x1C, &whirl, NULL, 0x40FF40, 2.0f, k.s - 35.0f);
        break;
    }
    case N2O_T_FX_COCOON: case N2O_T_FX_COLORADO: {                              /* the Colorado beetle has just opened its shell */
        anim_move open[ART_GROUPS];
        bool moves = false;
        if (e->type == N2O_T_FX_COLORADO)
            n2o_anim_pose(e->model, 0.0f, 0.0f, open, &moves);
        n2o_draw_shattered(c, e->model, &k.f, moves ? open : NULL, k.s / 16.0f, 1.0f);
        break;
    }
    case N2O_T_FX_SCORPION:
        if (e->flags & 0x1000)
            draw_haze(&k, z - 256.0f);                                           /* the ring before it */
        else {
            n2o_draw_glow(c, k.f.pos, 1538.0f - k.s * 32.0f, false);
            n2o_draw_model(c, e->model, &k.f, &scaled);
        }
        break;
    case N2O_T_FX_MINE: case N2O_T_FX_WALL_SPARK: case N2O_T_FX_BEETLE: case N2O_T_FX_CRASH_DEBRIS: n2o_draw_model(c, e->model, &k.f, NULL); break;
    case N2O_T_FX_CRASH_GLOW: n2o_draw_model(c, e->model, &k.f, &scaled); break;
    case N2O_T_FX_CRASH_BLAST: draw_crash(&k); break;
    case N2O_T_FX_CRASH_RING: draw_crash_ring(&k); break;
    case N2O_T_FX_COIN_TAKEN: draw_coin_taken(&k); break;
    case N2O_T_FX_BOSS_HIT: draw_crown(&k, 11, 6, n2o_gray((301.0f - k.s) * 2.0f)); break;
    case N2O_T_FX_BUTTERFLY: {
        const float size = 0.49f + k.t / 512.0f, bright = 128.0f - 0.40625f * k.t < 10.0f ? 10.0f : 128.0f - 0.40625f * k.t;
        n2o_draw_rising(c, 0x90, &k.f, size, k.t * 4.0f, n2o_rgb(bright, bright * 0.5f, bright * 0.5f));
        break;
    }
    case N2O_T_FX_BUTTERFLY_HURT: {
        const float size = 1.0f - k.s / 256.0f;
        if (size > 0.01f)
            n2o_draw_model(c, 0x39, &k.f, &(model_look){ .scale = { size, size, size } });
        break;
    }
    case N2O_T_FX_CHAIN_HIT: draw_chain_hit(&k); break;
    case N2O_T_FX_MOSQUITO: draw_mosquito(&k); break;
    case N2O_T_FX_MUSHROOM:
        draw_fire_rings(&k, 0);
        if (k.t < 30.0f)
            n2o_draw_model(c, (int)e->state[1], &k.f, NULL);
        break;
    case N2O_T_FX_MUZZLE: draw_muzzle(&k); break;
    case N2O_T_FX_WASP: draw_wasp(&k); break;
    case N2O_T_FX_TARANTULA: draw_tarantula(&k); break;
    case N2O_T_FX_HOMING_HIT: draw_homing_hit(&k); break;
    case N2O_T_FX_BIG_BURST: draw_big_burst(&k, e->sub != 0); break;
    case N2O_T_FX_SPRAY: draw_spray(&k); break;
    case N2O_T_FX_WIDOW: draw_widow(&k); break;
    case N2O_T_FX_OFFSPRING_RING: draw_splash(&k); break;
    case N2O_T_FX_LADYBUG: draw_ladybug(&k); break;
    case N2O_T_FX_OFFSPRING: draw_offspring(&k); break;
    case N2O_T_FX_ANT: draw_ant(&k); break;
    case N2O_T_FX_CRATE: draw_stream(&k, 117); break;
    case N2O_T_FX_BEAM_HIT: draw_beam_hit(&k); break;
    case N2O_T_FX_DISC_HIT: draw_disc_hit(&k); break;
    case N2O_T_FX_ORBIT_HIT: draw_orbit_hit(&k); break;
    case N2O_T_FX_FLY: draw_fly(&k); break;
    case N2O_T_FX_LOUSE_DUST: draw_dust(&k); break;
    case N2O_T_FX_LOUSE: draw_louse(&k); break;
    case N2O_T_FX_WEB_OPEN: draw_web_open(&k); break;
    case N2O_T_FX_SHATTER: draw_fire_rings(&k, e->sub); break;
    case N2O_T_FX_EGG: draw_egg(&k); break;
    default: break;
    }
}

void n2o_draw_effects(view_ctx *c)
{
    for (int i = 0; i < EFFECTS; i++)
        if (fx.list[i].used)
            draw_effect(c, &fx.list[i]);
    n2o_draw_popups(c);
}

/* Their light on the wall; walls.c knows what each gives. */
void n2o_light_effects(view_ctx *c)
{
    for (int i = 0; i < EFFECTS; i++) {
        const effect *e = &fx.list[i];
        if (!e->used)
            continue;
        const n2o_object o = { .type = e->type, .sub = e->sub, .model = e->model, .flags = N2O_F_ACTIVE };
        const float z1 = n2o_near(c->now, e->z[1], c->cam_z), z0 = n2o_near(c->now, e->z[0], z1);
        n2o_light_object(c, &o, n2o_lerp(z0, z1, c->t), e->lane[1], n2o_lerp(e->timer[0], e->timer[1], c->t), n2o_lerp(e->state[0], e->state[1], c->t));
    }
}
