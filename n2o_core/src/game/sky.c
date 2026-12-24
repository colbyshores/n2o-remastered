/* Module 6: what is seen through the gaps of open tubes: stars, 80071670, and in a bonus stage the backdrop of the menus, 800624FC. */
#include "view_local.h"

#include <string.h>

#define FAR_AWAY 16300.0f                   /* behind all walls, which stand back (view.c), and before z_far */

/* ---------------------------------------------------------------- stars that stream past */

/* 198 of them, for two views 99 each (80071A3C). They are points before the camera, not places in the tube: a bend carries them
 * aside, a roll turns them. Where each was on the screen in the last steps makes its trail. */
enum { STARS = 198, SEEN = 4, STAR_NEAR = 100, STAR_NEW = 5000 };
typedef struct { float x, y, z; float at[SEEN][2]; uint8_t seen; } star;         /* at[0]: now, pixels from the middle */
static struct { star of[2][STARS]; float turned[2]; int32_t cam_z[2]; uint16_t rng; bool there; } sky;

void n2o_stars_reset(void)
{
    const uint16_t keep = sky.rng;
    memset(&sky, 0, sizeof sky);
    sky.rng = keep ? keep : 0x1D3B;
}

static float place(int most)                /* the original's random numbers, but not its generator: that is the game's */
{
    sky.rng = n2o_random(sky.rng);
    return (float)((sky.rng >> 4) % most);
}

static void star_new(star *s, float z)
{
    *s = (star){ place(4096) - 2048.0f, place(4096) - 2048.0f, z, { { 0 } }, 0 };
}

static void stars_step(const n2o_game *g, int view)
{
    const n2o_level *l = &g->data->level;
    const n2o_segment *here = &l->segment[(g->camera[view].z >> 9) % l->segments];
    int32_t by = g->camera[view].z - sky.cam_z[view];
    by += by < -g->tube_length / 2 ? g->tube_length : 0;
    sky.cam_z[view] = g->camera[view].z;
    if (by < 0 || by > 2 * N2O_SEGMENT)     /* the camera jumped */
        by = 0;
    sky.turned[view] += 2.0f * (float)here->roll * (float)by / 512.0f;           /* 80091428 */
    const float roll = g->camera[view].turn * (4096.0f / N2O_TAU) - sky.turned[view], sr = n2o_fast_sin(roll), cr = n2o_fast_cos(roll);
    /* turns of the tube in the last step, seen upright: 1 / 4096 of a turn a unit is what the original has in 17 bits */
    const float across = -(float)here->turn_y * (float)by / 8.0f, up = (float)here->turn_x * (float)by / 8.0f;
    const float s = n2o_fast_sin(sky.turned[view]), c = n2o_fast_cos(sky.turned[view]);
    const float dx = (across * c - up * s) / 131072.0f, dy = (across * s + up * c) / 131072.0f;
    for (int i = 0; i < (g->split ? STARS / 2 : STARS); i++) {
        star *p = &sky.of[view][i];
        p->x += dx * p->z;
        p->y += dy * p->z;
        p->z -= (float)by;
        if (p->z <= (float)STAR_NEAR)
            star_new(p, (float)STAR_NEW + place(4096));
        memmove(&p->at[1], &p->at[0], sizeof p->at - sizeof p->at[0]);
        p->at[0][0] = (p->x * cr - p->y * sr) * 320.0f / p->z;
        p->at[0][1] = (p->x * sr + p->y * cr) * 320.0f / p->z;
        p->seen = (uint8_t)(p->seen < SEEN ? p->seen + 1 : SEEN);
    }
}

void n2o_stars_step(const n2o_game *g)
{
    if (!g->starfield || g->bonus)
        return;
    for (int view = 0; view < 2; view++) {
        if (!sky.there)
            for (int i = 0; i < STARS; i++)
                star_new(&sky.of[view][i], (float)STAR_NEAR + place(4000) * 2.2f);
        if (!view || g->split)
            stars_step(g, view);
    }
    sky.there = true;
}

static n2o_vec3 on_sky(const view_ctx *c, float x, float y)                      /* pixels from the middle of the screen, y down */
{
    const float to_world = FAR_AWAY / c->h;
    return n2o_add(c->eye, n2o_add(n2o_scale(c->fwd, FAR_AWAY), n2o_add(n2o_scale(c->right, x * to_world), n2o_scale(c->up, (c->lower - y) * to_world))));
}

/* The trail is one line, from the star now to where it was two steps ago: 198 of 4 vertices. */
static void draw_starfield(view_ctx *c)
{
    const float t = c->t;
    for (int i = 0; i < (c->now->split ? STARS / 2 : STARS) && sky.there; i++) {
        const star *p = &sky.of[c->view][i];
        if (p->seen < SEEN)
            continue;
        const float hx = n2o_lerp(p->at[1][0], p->at[0][0], t), hy = n2o_lerp(p->at[1][1], p->at[0][1], t);
        float tx = n2o_lerp(p->at[3][0], p->at[2][0], t), ty = n2o_lerp(p->at[3][1], p->at[2][1], t);
        if (fabsf(hx) > 230.0f || fabsf(hy) > 140.0f)
            continue;
        const float bright = (9000.0f - p->z) / 32.0f > 255.0f ? 255.0f : (9000.0f - p->z) / 32.0f, dx = hx - tx, dy = hy - ty, long_by = sqrtf(dx * dx + dy * dy);
        if (bright <= 0.0f)
            continue;
        if (long_by < 1.0f) {               /* a point of its own */
            tx = hx - 0.5f;
            ty = hy;
        }
        const float side = 0.5f / (long_by < 1.0f ? 0.5f : long_by), nx = -(hy - ty) * side, ny = (hx - tx) * side;
        const uint32_t head = n2o_gray(bright), tail = long_by < 1.0f ? head : 0x202020;
        n2o_draw_quad(c, (const n2o_vec3[4]){ on_sky(c, hx - nx, hy - ny), on_sky(c, hx + nx, hy + ny), on_sky(c, tx - nx, ty - ny), on_sky(c, tx + nx, ty + ny) },
                      NULL, (const uint32_t[4]){ head, head, tail, tail }, N2O_BLEND_ADD);
    }
}

/* ---------------------------------------------------------------- the funnel of a bonus stage */

static float wave(float v, float half)
{
    v -= 2.0f * half * floorf(v / (2.0f * half));
    return v > half ? 2.0f * half - v : v;
}

/* The backdrop of the menus in the palette of the stage, five rings that get darker and run towards the place where the tube
 * disappears. It rolls with the camera, and one colour after another comes and goes on it. */
static void draw_funnel(view_ctx *c)
{
    enum { RINGS = 5, SECTORS = 32 };               /* 161 quads */
    static const float k_across[5] = { 0.0f, 15.0f, 31.0f, 15.0f, 0.0f };
    static const uint8_t k_which[4] = { 0, 1, 2, 1 };
    const art_part part = n2o_art_backdrop(c->now->stage & 15);
    const float du = (part.u1 - part.u0) / 160.0f, dv = (part.v1 - part.v0) / 160.0f, clock = c->clock;
    const float top = wave(clock / 128.0f, 64.0f), other = wave(clock / 128.0f + 1.0f, 64.0f), more = wave(clock, 128.0f) * 0.5f;
    const int streak = (int)~((uint32_t)clock >> 3) & 15;                       /* one of 16 shows the next row: a shimmer that goes round */
    const int which = k_which[(int)(clock / 256.0f) & 3];
    const n2o_vec3 end = n2o_sub(n2o_ctx_path(c, c->cam_z + 24.0f * 512.0f).pos, c->eye);
    const float z = n2o_dot(end, c->fwd);
    float ex = z > 512.0f ? n2o_dot(end, c->right) / z * c->h : 0.0f, ey = z > 512.0f ? c->lower - n2o_dot(end, c->up) / z * c->h : 0.0f;
    const float turn = c->now->camera[c->view].turn * (-4096.0f / N2O_TAU);
    float radius = 256.0f, bright = 128.0f;
    for (int ring = 0; ring < RINGS; ring++, radius *= 0.5f, bright -= 25.0f) {
        const float near_by = (float)ring / 3.0f, far_by = (float)(ring + 1) / 3.0f;         /* 80062634: how far the middle has gone */
        const uint32_t color = n2o_rgb(bright + (which == 0 ? more : 0.0f), bright + (which == 1 ? more : 0.0f), bright + (which == 2 ? more : 0.0f));
        for (int s = 0; s < SECTORS; s++) {
            const float run = clock + (float)(32 * ring), u = run - 128.0f * floorf(run / 128.0f);
            n2o_vec3 p[4];
            float us[4], vs[4];
            for (int k = 0; k < 4; k++) {
                const float a = turn + 128.0f * (float)(s + (k & 1)), r = k & 2 ? radius * 0.5f : radius, by = k & 2 ? far_by : near_by;
                p[k] = on_sky(c, ex * by + n2o_fast_sin(a) * r, ey * by + n2o_fast_cos(a) * r);
                us[k] = part.u0 + du * (u + (k & 2 ? 32.0f : 0.0f));
                vs[k] = part.v0 + dv * (((s >> 1) == streak ? other : top) + k_across[(s & 3) + (k & 1)]);
            }
            n2o_draw_quad_uv(c, p, part.texture, us, vs, color, N2O_BLEND_OPAQUE);
        }
    }
    ex *= RINGS / 3.0f;
    ey *= RINGS / 3.0f;
    n2o_draw_quad(c, (const n2o_vec3[4]){ on_sky(c, ex - 8.0f, ey - 8.0f), on_sky(c, ex + 8.0f, ey - 8.0f), on_sky(c, ex - 8.0f, ey + 8.0f), on_sky(c, ex + 8.0f, ey + 8.0f) },
                  NULL, (const uint32_t[4]){ 0 }, N2O_BLEND_OPAQUE);
}

void n2o_draw_stars(view_ctx *c)
{
    if (c->now->bonus)
        draw_funnel(c);
    else if (c->now->starfield)
        draw_starfield(c);
}
