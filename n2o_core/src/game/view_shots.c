/* Module 6: shots and things that have no model, or carry a light: beam, zigzag, homing trail, firewall, crate, acid.
 * Local axes as n2o_local: y down, x and z turned half round. */
#include "view_local.h"

#include <string.h>

/* 80050F18: rings behind the beam, one for every segment, dimmer the farther back. */
static void draw_beam(view_ctx *c, const n2o_object *o, float t, float z)
{
    const int rings = t * 0.25f > 10.0f ? 10 : (int)(t * 0.25f);
    for (int i = 0; i <= rings; i++) {
        const float back = i == 0 ? 0.0f : i == 1 ? 256.0f : 512.0f * (float)(i - 1), bright = 190.0f - 16.0f * (float)(i ? i - 1 : 0);
        if (bright <= 0.0f || z - back < c->cam_z)
            return;
        const n2o_vec3 at = n2o_ctx_place(c, z - back, (float)(o->lane & 4095), 90.0f).pos;
        n2o_draw_spark(c, at, 62768.0f, 0.0f, 142, n2o_rgb(bright * 0.25f, bright, bright * 0.25f));
    }
}

/* 80052434: an arc of dots over the ground from where it was to where it will be, running from end to end. */
static void draw_zigzag(view_ctx *c, const n2o_frame *f, float t)
{
    static const uint16_t k_arc[7] = { 0x0D00, 0x0A80, 0x0800, 0x0820, 0x0600, 0x0400, 0x0400 };  /* 8008FC7C << 2 */
    static const uint8_t k_ends[7] = { 2, 2, 3, 1, 1, 1, 0 };                                       /* bit 1: far end, bit 0: near end */
    const int i = t < 0.0f ? 0 : t >= 6.0f ? 6 : (int)t;
    const float start = i < 6 ? n2o_lerp((float)k_arc[i], (float)k_arc[i + 1], t - (float)i) : 1024.0f;
    const uint32_t color = n2o_rgb(125.0f, 62.0f, 62.0f);
    for (int k = 0; k < 2; k++)
        if (k_ends[i] & (2 >> k))
            n2o_draw_spark(c, n2o_local(f, 0.0f, 0.0f, k ? -500.0f : 500.0f), 49152.0f, 32.0f, 252, color);
    for (int k = 0; k < 12; k++) {
        const float a = start + 169.0f * (float)k;
        if (a >= 2048.0f && a < 4096.0f)
            n2o_draw_spark(c, n2o_local(f, 0.0f, n2o_fast_sin(a) * 500.0f + 80.0f, n2o_fast_cos(a) * 500.0f), 98304.0f, 32.0f, 252, color);
    }
}

/* ---- the homing shot's trail, 8004EE10. The original kept 16 places of each shot; so does the view. */
enum { TRAILS = 8, TRAIL_POINTS = 48, TRAIL_EVERY = 3 };
typedef struct { uint8_t slot, serial; bool used; int count; float z[TRAIL_POINTS], lane[TRAIL_POINTS]; } trail;
static trail k_trail[TRAILS];

void n2o_trails_reset(void) { memset(k_trail, 0, sizeof k_trail); }

static trail *trail_of(int slot, int serial)
{
    for (int i = 0; i < TRAILS; i++)
        if (k_trail[i].used && k_trail[i].slot == slot && k_trail[i].serial == serial)
            return &k_trail[i];
    return NULL;
}

void n2o_trails_step(const n2o_game *g)
{
    for (int i = 0; i < TRAILS; i++) {
        const n2o_object *o = &g->objects[k_trail[i].slot];
        if (k_trail[i].used && (!n2o_object_active(o) || o->type != N2O_T_HOMING_SHOT || o->serial != k_trail[i].serial))
            k_trail[i].used = false;
    }
    for (int slot = 0; slot < N2O_OBJECTS; slot++) {
        const n2o_object *o = &g->objects[slot];
        if (!n2o_object_active(o) || o->type != N2O_T_HOMING_SHOT)
            continue;
        trail *t = trail_of(slot, o->serial);
        for (int i = 0; !t && i < TRAILS; i++)
            if (!k_trail[i].used) {
                t = &k_trail[i];
                *t = (trail){ .slot = (uint8_t)slot, .serial = o->serial, .used = true };
            }
        if (!t)
            return;
        memmove(&t->z[1], &t->z[0], (TRAIL_POINTS - 1) * sizeof *t->z);
        memmove(&t->lane[1], &t->lane[0], (TRAIL_POINTS - 1) * sizeof *t->lane);
        t->z[0] = (float)o->z;
        t->lane[0] = (float)(o->lane & 4095);
        t->count += t->count < TRAIL_POINTS;
    }
}

static void draw_trail(view_ctx *c, const n2o_object *o, const n2o_vec3 head, float t)
{
    const trail *k = trail_of(n2o_object_slot(c->now, o), o->serial);
    if (!k)
        return;
    const art_part part = n2o_art_part(221, 32.0f, 7.0f, 0.0f, 0.0f, 16.0f, 7.0f);
    n2o_vec3 last = head;
    float bright = 64.0f;
    for (int i = TRAIL_EVERY; i < k->count && bright > 6.0f; i += TRAIL_EVERY) {
        const n2o_vec3 at = n2o_ctx_place(c, n2o_near(c->now, k->z[i], c->cam_z), k->lane[i], 90.0f).pos;
        const float turn = t * 64.0f + 400.0f * (float)(i / TRAIL_EVERY);
        const n2o_vec3 a = n2o_add(n2o_scale(c->right, n2o_fast_cos(turn) * 62.0f), n2o_scale(c->up, n2o_fast_sin(turn) * 62.0f));
        const n2o_vec3 b = n2o_add(n2o_scale(c->right, n2o_fast_cos(turn + 400.0f) * 62.0f), n2o_scale(c->up, n2o_fast_sin(turn + 400.0f) * 62.0f));
        const n2o_vec3 p[4] = { n2o_sub(last, a), n2o_add(last, a), n2o_sub(at, b), n2o_add(at, b) };
        const uint32_t color = i == TRAIL_EVERY ? 0x407080 : n2o_gray(bright);
        if (n2o_ctx_depth(c, at) > 64.0f && n2o_ctx_depth(c, last) > 64.0f)
            n2o_draw_quad(c, p, &part, (const uint32_t[4]){ color, color, color, color }, N2O_BLEND_ADD);
        last = at;
        bright -= 5.0f;
    }
}

/* 80051904: a curtain of fire round the whole tube. It opens from the ship for the first twelve steps. */
void n2o_draw_curtain(view_ctx *c, const n2o_frame *path, n2o_vec3 from, float z, float grown, const float *inside, int first, int count,
                      const float *strength, float scroll, n2o_vec3 outer[17])
{
    const n2o_game *g = c->now;
    const n2o_segment *segment = g->data->level.segment;
    float place = z / (float)N2O_SEGMENT;
    int k = (int)floorf(place);
    place -= (float)k;
    k = k < 0 ? k + g->segments : k >= g->segments ? k - g->segments : k;
    const int next = k + 1 < g->segments ? k + 1 : 0;
    const float scale = n2o_lerp(n2o_ring_scale(&segment[k]), n2o_ring_scale(&segment[next]), place) * 0.985f;
    n2o_vec3 inner[17];
    for (int i = 0; i <= count; i++) {
        float a[2], b[2];
        n2o_outline_at(n2o_ctx_outline(c, segment[k].shapes & 15), first + i, 0.0f, a);
        n2o_outline_at(n2o_ctx_outline(c, segment[next].shapes & 15), first + i, 0.0f, b);
        const float x = n2o_lerp(a[0], b[0], place) * scale, y = n2o_lerp(a[1], b[1], place) * scale;
        const n2o_vec3 wall = n2o_add(path->pos, n2o_sub(n2o_scale(path->right, x), n2o_scale(path->up, y)));
        outer[i] = n2o_lerp3(from, wall, n2o_clamp(grown, 0.0f, 1.0f));
        inner[i] = n2o_lerp3(from, outer[i], inside[i]);
    }
    for (int i = 0; i < count; i++) {
        const uint32_t ca = n2o_gray(strength[i]), cb = n2o_gray(strength[i + 1]);
        const n2o_vec3 p[4] = { inner[i], inner[i + 1], outer[i], outer[i + 1] };
        const float u = scroll + (i & 1 ? 32.0f : 0.0f);        /* the 128 wide strip, mirrored every other time */
        art_part part = n2o_art_part(89, 128.0f, 64.0f, u, 0.5f, i & 1 ? -32.0f : 32.0f, 63.0f);
        n2o_draw_quad(c, p, &part, (const uint32_t[4]){ ca, cb, ca, cb }, N2O_BLEND_ADD);
    }
}

static void draw_firewall(view_ctx *c, const n2o_object *o, const n2o_frame *centre, float t, float z)
{
    const float depth = n2o_ctx_depth(c, centre->pos), haze = n2o_clamp(depth / 128.0f - 20.0f, 0.0f, 118.0f);
    const float grown = t < 128.0f ? (t + 8.0f) / 128.0f : 1.0f;
    z -= 384.0f;                            /* 80051904 takes the ring before it, or half way to the one before that */
    const n2o_frame path = n2o_ctx_path(c, z);
    const n2o_vec3 from = t < 128.0f ? n2o_ctx_place(c, z, (float)(o->lane & 4095), 90.0f).pos : path.pos;
    float strength[17], inside[17];
    n2o_vec3 wall[17];
    for (int i = 0; i < 17; i++) {
        strength[i] = 154.0f - haze;
        inside[i] = 0.5f;
    }
    float scroll = t * 0.25f;
    scroll -= 128.0f * floorf(scroll / 128.0f);
    n2o_draw_curtain(c, &path, from, z, grown, inside, 0, 16, strength, scroll > 64.0f ? 128.0f - scroll : scroll, wall);
}

/* 80052F38: the weapon's picture, with sparks round it. */
static void draw_crate(view_ctx *c, const n2o_object *o, const n2o_frame *f)
{
    static const uint8_t k_picture[9] = { 186, 188, 184, 185, 183, 187, 189, 190, 190 };                   /* 8008FF0C */
    static const uint8_t k_gray[4] = { 0x70, 0x50, 0x30, 0x20 };
    static const float k_size[3] = { 40000.0f, 26667.0f, 20000.0f }, k_behind[3] = { 0.0f, 100.0f, 166.0f };
    static const float k_low_size[4] = { 40000.0f, 30000.0f, 20000.0f, 20000.0f }, k_low_behind[4] = { 0.0f, 240.0f, 350.0f, 450.0f };
    const float spin = c->clock * 40.0f;
    const art_part icon = n2o_art_image(k_picture[o->sub < 8 ? o->sub : 0]);
    const n2o_vec3 p[4] = { n2o_local(f, 128, -128, 0), n2o_local(f, -128, -128, 0), n2o_local(f, 128, 128, 0), n2o_local(f, -128, 128, 0) };
    n2o_draw_quad(c, p, &icon, (const uint32_t[4]){ 0x808080, 0x808080, 0x808080, 0x808080 }, N2O_BLEND_ADD);
    for (int ring = 0; ring < 3; ring++)                    /* four bounce on a half circle */
        for (int i = 0; i < 4; i++) {
            const float a = spin - k_behind[ring] + 1024.0f * (float)i;
            n2o_draw_spark(c, n2o_local(f, n2o_fast_sin(a) * 200.0f, 128.0f - fabsf(n2o_fast_cos(a)) * 400.0f, 0.0f), k_size[ring], 0.0f, 117,
                           n2o_gray((float)k_gray[ring]));
        }
    for (int ring = 0; ring < 4; ring++)                    /* and five go round its foot */
        for (int i = 0; i < 5; i++) {
            const float a = spin - k_low_behind[ring] + 819.0f * (float)i;
            n2o_draw_spark(c, n2o_local(f, n2o_fast_sin(a) * 160.0f, 150.0f, n2o_fast_cos(a) * 160.0f), k_low_size[ring], 0.0f, 117,
                           n2o_gray((float)k_gray[ring]));
        }
}

/* 80053FF8 */
static void draw_acid(view_ctx *c, const n2o_frame *f, float t)
{
    for (int i = 0; i < 3; i++)
        n2o_draw_spark(c, n2o_local(f, n2o_fast_sin(t / 16.0f + 1288.0f * (float)i) * 32.0f, 0.0f, 50.0f * (float)(i + 1)), 40000.0f, 0.0f, 85, 0x808080);
}

void n2o_draw_shot(view_ctx *c, const n2o_object *o, const n2o_frame *f, const n2o_frame *centre, float timer, float state, float z)
{
    (void)state;
    switch (o->type) {
    case N2O_T_CRATE: draw_crate(c, o, f); break;
    case N2O_T_ACID: draw_acid(c, f, timer); break;
    case N2O_T_FIREWALL: draw_firewall(c, o, centre, timer, z); break;
    case N2O_T_ZIGZAG_SHOT: draw_zigzag(c, f, timer); break;
    case N2O_T_BEAM_SHOT: draw_beam(c, o, timer, z); break;
    case N2O_T_HOMING_SHOT: draw_trail(c, o, f->pos, timer); break;
    default: break;
    }
}
