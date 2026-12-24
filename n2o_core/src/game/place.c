/* Module 6: every object at its place in the tube, turned and animated by its type (8005AF88). Angles are 4096 to a
 * turn; a height is counted from the wall towards the axis. */
#include "view_local.h"

#include <string.h>

#define JUMPED_Z 700.0f                     /* farther than anything flies in a step: do not draw the way between */
#define JUMPED_LANE 400
#define SEEN_FROM 200.0f                    /* of the camera; the eye is 224 or more behind it. The original drew nothing before its next ring */
#define SEEN_TO (float)((N2O_TUBE_VIEW + 1) * N2O_SEGMENT)

/* Where an object is between two steps. */
typedef struct { float z, lane, timer, state, link; bool steady; } pose;

static pose pose_of(const view_ctx *c, int slot)
{
    const n2o_object *n = &c->now->objects[slot], *b = &c->before->objects[slot];
    const float here = (float)n->z, was = n2o_near(c->now, (float)b->z, here);
    const int turned = n2o_lane_gap(b->lane & 4095, n->lane & 4095);
    const bool jumped = c->t >= 1.0f || !n2o_object_active(b) || b->serial != n->serial || fabsf(here - was) > JUMPED_Z ||
                        turned > JUMPED_LANE || turned < -JUMPED_LANE;
    pose p = { here, (float)(n->lane & 4095), (float)n->timer, (float)(int16_t)n->state, (float)(int16_t)n->link, jumped };
    if (!jumped) {
        p.z = n2o_lerp(was, here, c->t);
        p.lane = n2o_lane_lerp(b->lane & 4095, n->lane & 4095, c->t);
        if (b->type == n->type) {
            p.timer = n2o_mix16(b->timer, n->timer, c->t, 512);
            p.state = n2o_mix16(b->state, n->state, c->t, 64);
            p.link = n2o_mix16(b->link, n->link, c->t, 128);
        }
    }
    p.z = n2o_near(c->now, p.z, c->cam_z);
    return p;
}

/* A triangle wave: 0 .. half .. 0 over 2 * half. */
static float wave(float v, float half)
{
    v -= 2.0f * half * floorf(v / (2.0f * half));
    return v > half ? 2.0f * half - v : v;
}

/* ---------------------------------------------------------------- the ship */

/* 8004EB48: puffs of the engines, shorter and brighter the slower it flies; a turn of the ship bends them. */
int n2o_engine_puffs(int who, int ship, float beat, float step, float roll, engine_puff out[ENGINE_PUFFS])
{
    typedef struct { int16_t x, y, back; } engine;
    static const engine k_engine[N2O_SHIPS][3] = {
        { { 35, -20, 140 }, { -35, -20, 140 } }, { { 58, -16, 133 }, { -56, -16, 133 }, { 0, -16, 133 } },
        { { 178, 46, 69 }, { -178, 46, 69 }, { 0, -11, 149 } }, { { 40, 22, 127 }, { -40, 22, 127 } },
        { { 85, 21, 136 }, { -85, 21, 136 } } };
    const float less = step * 0.875f < 118.0f ? 128.0f - step * 0.875f : 10.0f;
    int count = 0;
    ship = ship >= 0 && ship < N2O_SHIPS ? ship : 0;
    for (int e = 0; e < 3 && k_engine[ship][e].back; e++) {
        const engine *k = &k_engine[ship][e];
        const float phase = beat - 128.0f * floorf(beat / 128.0f);
        const int bright = (int)(beat / 128.0f) & 15;
        float back = phase - 128.0f - 2.0f * (float)k->back, size = 128.0f, x = (float)k->x;
        for (int i = 0; i < 8; i++) {
            const float z = i == 0 ? -(float)k->back : back * 0.5f;
            if (i)
                back -= size;
            size -= less;
            if (size < 1.0f)
                break;
            const float n = (float)i, more = i == bright ? 32.0f : 0.0f;
            const uint32_t color = who == 0 ? n2o_rgb(128.0f - 7.0f * n + more, 80.0f - 4.0f * n + more, 32.0f - n + more)
                                            : n2o_rgb(56.0f - 3.0f * n + more, 64.0f - 3.0f * n + more, 160.0f - 9.0f * n + more);
            out[count++] = (engine_puff){ { x, (float)k->y, z }, size + 5.0f, color };
            x += roll;
        }
        beat += 45.0f;
    }
    return count;
}

static void draw_engines(view_ctx *c, int who, const n2o_frame *f, float step, float roll)
{
    const n2o_player *p = &c->now->player[who];
    engine_puff puff[ENGINE_PUFFS];
    const int count = n2o_engine_puffs(who, p->ship, (float)p->engine, step, roll, puff);
    for (int i = 0; i < count; i++)
        n2o_draw_spark(c, n2o_local(f, puff[i].at.x, puff[i].at.y, puff[i].at.z), puff[i].size * 256.0f, 0.0f, 74, puff[i].color);
}

/* Model 36, a dark patch; the original bent two of its corners to the wall, here all follow it. */
static void draw_shadow(view_ctx *c, float z, float lane)
{
    const art_model *m = &n2o_the_art.model[0x36];
    if (!m->mesh || m->index_count % 3)
        return;
    const float across = 4096.0f / (float)(c->now->perimeter ? c->now->perimeter : 4096);
    const int id = n2o_the_art.image[m->ranges[0].image].texture;
    for (uint32_t t = 0; t < m->index_count; t += 3) {
        n2o_vec3 p[4];
        float u[4], v[4];
        for (int k = 0; k < 4; k++) {
            const n2o_vertex *w = &m->vertices[m->indices[t + (uint32_t)(k < 3 ? k : 2)]];
            p[k] = n2o_ctx_place(c, z + w->pos[2], lane - w->pos[0] * across, 6.0f).pos;
            u[k] = w->uv[0];
            v[k] = w->uv[1];
        }
        n2o_draw_quad_uv(c, p, id < ART_TEXTURES ? n2o_the_art.texture[id] : 0, u, v, 0x808080, N2O_BLEND_SUB);
    }
}

void n2o_draw_ship(view_ctx *c, int who)
{
    const n2o_object *o = &c->now->objects[who];
    if (!n2o_object_active(o) || (o->flags & (N2O_F_CRASHED | N2O_F_HIDDEN)))
        return;
    const pose p = pose_of(c, who);
    const float ahead = p.z - c->cam_z;
    if (ahead < SEEN_FROM || ahead > SEEN_TO)
        return;
    const n2o_player *n = &c->now->player[who], *b = p.steady ? n : &c->before->player[who];
    const float t = c->t, lean = n2o_lerp((float)b->lean, (float)n->lean, t), kick = n2o_lerp((float)b->camera_kick, (float)n->camera_kick, t);
    const float step = n2o_lerp((float)b->step, (float)n->step, t), tilt = lean * 4.0f;
    /* jump runs 0 to 2048 and then is 0 again, which is the same height */
    const float jump = n->jump ? n2o_lerp((float)b->jump, (float)n->jump, t) : b->jump ? n2o_lerp((float)b->jump, 2048.0f, t) : 0.0f;
    const float rise = n2o_fast_sin(jump) * 256.0f;

    n2o_frame f = n2o_ctx_place(c, p.z, p.lane, 0.0f);
    f = n2o_turn_y_axis(n2o_turn_z(f, tilt * 4.0f), kick - lean * 8.0f);
    f.pos = n2o_add(f.pos, n2o_scale(f.up, 100.0f + fabsf(tilt) + rise));
    model_look look = { .part = MODEL_SOLID };
    const int model = n2o_ship_model(who, n->ship);
    n2o_draw_model(c, model, &f, &look);
    n2o_ship_lit(c, who, &f, p.z, step);

    look.part = MODEL_BLENDED;
    n2o_draw_model(c, model, &f, &look);
    draw_shadow(c, p.z, p.lane);
    draw_engines(c, who, &f, step, (float)n->roll);
    if (o->flags & N2O_F_SHIELDED) {        /* 8005AD68: it shrinks at the end */
        const float left = n2o_lerp((float)b->shield_time, (float)n->shield_time, t), size = left < 256.0f ? (left + 1.0f) / 256.0f : 1.0f;
        const float beat = 0.75f + 0.25f * n2o_fast_sin(c->clock * 160.0f);
        const float color[4] = { beat, beat, beat, 1.0f };
        const model_look shield = { .scale = { size, size, 1.0f }, .color = color };
        n2o_draw_model(c, 0x18, &f, &shield);
    }
}

/* ---------------------------------------------------------------- insects and things */

typedef struct {
    const n2o_object *o;
    pose p;
    n2o_frame wall, centre;                 /* on the wall at height 0, and at the axis with the same turn */
    n2o_vec3 in;                            /* from the wall straight to the axis */
    float height;
    uint8_t lod;                            /* LOD_CODE */
} thing;

/* 8005AB20. When it is about to hatch the light goes out and comes back: `sub` counts by threes, over and over. */
static void beam_of(const view_ctx *c, const thing *k, int model, anim_move out[3])
{
    static const float k_beside[3] = { 32.0f, -32.0f, 0.0f };
    const n2o_object *b = &c->before->objects[k->o - c->now->objects];
    float sub = (float)k->o->sub, length[3];
    if (!k->p.steady && b->type == k->o->type)
        sub = (float)b->sub + (float)(uint8_t)(k->o->sub - b->sub) * c->t;
    sub -= sub >= 256.0f ? 256.0f : 0.0f;
    const float shown = sub < 208.0f ? 1.0f : sub < 240.0f ? (240.0f - sub) / 32.0f : (sub - 239.0f) / 16.0f;
    for (int i = 0; i < 3; i++)
        length[i] = (n2o_wall_at(c->now, k->p.z, n2o_wrap_lane(k->p.lane + k_beside[i])).radius + 32.0f) * (shown > 1.0f ? 1.0f : shown);
    n2o_anim_beam(model, length, out);
}

static void put_model(view_ctx *c, const thing *k, int model, const n2o_frame *f, model_look look)
{
    static const float k_hit[4] = { 2.0f, 0.35f, 0.35f, 1.0f };     /* 80059C48: a boss that was just hit glows */
    anim_move move[ART_GROUPS];
    bool moves = false;
    if (model > 0 && model < ART_MODELS && n2o_the_art.model[model].group) {
        const float timer = model >= 0x32 && model <= 0x34 ? k->p.link : k->p.timer;
        n2o_anim_pose(model, c->clock, timer, move, &moves);
    }
    if (k->o->type == N2O_T_EGG && (model == 3 || model == 0x14)) {
        beam_of(c, k, model, move);
        moves = true;
    }
    look.move = moves ? move : NULL;
    look.lod = k->lod;
    n2o_frame big = *f;
    if (k->o->boss) {                       /* 8005AEA8: a boss is drawn twice as large, a little higher */
        if (k->o->type != N2O_T_LAST_BOSS)
            big.pos = n2o_local(f, 0.0f, -80.0f, 0.0f);
        for (int i = 0; i < 3; i++)
            look.scale[i] = 2.0f * (look.scale[i] != 0.0f ? look.scale[i] : 1.0f);
        if (k->o->boss > 1)
            look.color = k_hit;
    }
    n2o_draw_model(c, model, &big, &look);
}

/* How far the body of a winged insect goes down with each beat. */
static float bob(const thing *k)
{
    anim_move move[ART_GROUPS];
    bool moves;
    return n2o_anim_pose(k->o->model, 0.0f, k->p.timer, move, &moves);
}

/* The wasp and the fly dip while `sub` counts to 36. */
static float dip(int sub) { return sub == 0 || sub >= 36 ? 0.0f : 32.0f * (float)(sub > 18 ? 36 - sub : sub); }

static float height_of(const thing *k)
{
    const n2o_object *o = k->o;
    const float t = k->p.timer;
    switch (o->type) {
    case N2O_T_COCOON_LOOSE: return 90.0f;
    case N2O_T_COCOON: case N2O_T_COCOON_FALLING: return 170.0f;
    case N2O_T_WASP: return 400.0f - bob(k);
    case N2O_T_MOSQUITO: {                  /* hops: 80090160 is half a sine */
        const float at = t - 256.0f * floorf(t / 256.0f);
        return 90.0f + (at < 128.0f ? n2o_fast_sin(at * 16.0f) * 199.0f : 0.0f) - bob(k);
    }
    case N2O_T_COLORADO: return 80.0f;
    case N2O_T_FLY: return 90.0f - bob(k);
    case N2O_T_LOUSE_BALL: return 120.0f;
    case N2O_T_CRATE: return 150.0f;
    case N2O_T_BUTTERFLY_FLYING:
        return t < 150.0f ? fabsf(t) * 2.0f + 100.0f : 336.0f + wave(t + 128.0f, 128.0f);
    case N2O_T_CHAIN_SHOT: {                /* 80090180: from below the wall to 290 above it and back */
        const float at = (float)((int)t & 15) + (t - floorf(t));
        return 400.0f * n2o_fast_sin(at * 128.0f) - 20.0f;
    }
    default: return 90.0f;
    }
}

/* The drawing group in the low bits of the flags chooses the turn: against the wall (f) or towards the axis of the tube. The
 * original turned to the object's angle first (8005B084), so that up is where the middle is, and then to the wall or not. */
static n2o_frame turn_of(n2o_frame f, n2o_frame axis, n2o_vec3 in, uint16_t flags, float z, float t, float s)
{
    const n2o_vec3 right = axis.right, up = axis.up;
    const float co = n2o_dot(in, up), si = -n2o_dot(in, right);
    axis.right = n2o_add(n2o_scale(right, co), n2o_scale(up, si));
    axis.up = n2o_sub(n2o_scale(up, co), n2o_scale(right, si));
    axis.pos = f.pos;
    switch (flags & N2O_F_GROUPS) {
    case 1: return n2o_turn_y_axis(n2o_turn_z(axis, z), 2048.0f);
    case 2: return n2o_turn_y_axis(n2o_turn_z(axis, t * 2.0f), 2048.0f);
    case 3: return n2o_turn_y_axis(axis, 2048.0f);
    case 4: return n2o_turn_y_axis(n2o_turn_z(axis, s), 2048.0f);
    case 8: return n2o_turn_x(n2o_turn_y_axis(f, 2048.0f), t * -4.0f);
    case 9: return n2o_turn_y_axis(f, 1984.0f + wave(t, 128.0f));
    case 10: return n2o_turn_y_axis(f, 1920.0f + wave(t, 128.0f) * 2.0f);
    case 11: return n2o_turn_y_axis(f, 2048.0f + s * 4.0f);
    case 12: return n2o_turn_x(n2o_turn_y_axis(f, 2048.0f), s * 8.0f);
    default: return n2o_turn_y_axis(f, 2048.0f);
    }
}

static n2o_frame turned(const thing *k)
{
    n2o_frame f = k->wall;
    f.pos = n2o_add(f.pos, n2o_scale(k->in, k->height));
    return turn_of(f, k->centre, k->in, k->o->flags, k->p.z, k->p.timer, k->p.state);
}

n2o_frame n2o_stand(view_ctx *c, float z, float lane, float height, uint16_t flags, float timer, float state)
{
    n2o_frame f = n2o_ctx_place(c, z, lane, 0.0f);
    const n2o_frame axis = n2o_ctx_path(c, z);
    const n2o_vec3 in = n2o_normalize(n2o_sub(axis.pos, f.pos));
    f.pos = n2o_add(f.pos, n2o_scale(in, height));
    return turn_of(f, axis, in, flags, z, timer, state);
}

/* 80059194: legs that walk, a jaw that opens, a body that rears. */
static void draw_last_boss(view_ctx *c, const thing *k, n2o_frame f)
{
    const float t = k->p.timer;
    float rear = 0.0f;
    if (t > 0.0f && t < 288.0f)
        rear = n2o_fast_sin(8.0f * n2o_clamp(t >= 160.0f ? 288.0f - t : t, 0.0f, 128.0f)) * 256.0f;
    else if (t >= 288.0f && t < 416.0f)
        rear = n2o_fast_sin(16.0f * wave(t - 288.0f, 64.0f)) * -128.0f;
    f = n2o_turn_x(f, rear);
    const float size = k->o->boss ? 1.0f : 2.0f;             /* always double; put_model does it for a boss */
    const model_look large = { .scale = { size, size, size } };
    put_model(c, k, 0x3A, &f, large);
    put_model(c, k, 0x86, &f, large);
    const float spin = c->clock * 5.0f, bite = spin * 2.0f - 2048.0f * floorf(spin / 1024.0f);
    n2o_frame jaw = f;
    if (bite < 384.0f) {
        const float open = bite > 255.0f ? 384.0f - bite : bite > 128.0f ? 128.0f : bite;
        jaw.pos = n2o_local(&f, 0.0f, open * 0.5f, open);
        jaw = n2o_turn_x(jaw, open * 2.0f);
    }
    put_model(c, k, 0x89, &jaw, large);
    float phase = spin * 8.0f, side = -300.0f;
    for (int i = 0; i < 3; i++, phase += 1365.0f, side += 400.0f)
        for (int left = 0; left < 2; left++) {
            const float a = phase + (left ? 1165.0f : -200.0f) , at = a - 2048.0f * floorf(a / 2048.0f);
            const float swing = (at < 1638.0f ? at * 0.25f - 200.0f : 1838.0f - at) + side;
            const float step = phase + (left ? 1365.0f : 0.0f);                  /* 80059888: only half a turn of it is used */
            const float lift = n2o_fast_sin(step - 2048.0f * floorf(step / 2048.0f)) * -512.0f + (left ? 100.0f : 200.0f);
            const float up = lift > 0.0f ? 0.0f : lift;
            const n2o_frame leg = n2o_turn_y_axis(n2o_turn_z(f, left ? -up : up), left ? -swing : swing);
            put_model(c, k, left ? 0x88 : 0x87, &leg, large);
        }
}

/* Models of objects that have none of their own. */
static void draw_by_type(view_ctx *c, const thing *k)
{
    const n2o_object *o = k->o;
    const float t = k->p.timer, s = k->p.state;
    n2o_frame f = turned(k);
    switch (o->type) {
    case N2O_T_CLOUD:
        put_model(c, k, 0x38, &f, (model_look){ 0 });
        n2o_draw_glow(c, f.pos, 200.0f, true);
        break;
    case N2O_T_WIDOW:
        put_model(c, k, 0x4A, &f, (model_look){ 0 });
        put_model(c, k, 0x60, &f, (model_look){ 0 });
        break;
    case N2O_T_TERMITE:
        put_model(c, k, 0x55, &f, (model_look){ 0 });
        f.pos = n2o_local(&f, 0.0f, (wave(c->clock * 5.0f, 64.0f) - 32.0f) * 0.5f, 0.0f);
        put_model(c, k, 0x85, &f, (model_look){ 0 });
        break;
    case N2O_T_TERMITE_DEAD:                /* it lies flat and gets up */
        f.pos = n2o_local(&f, 0.0f, 80.0f - s * 0.25f, 0.0f);
        put_model(c, k, 0x55, &f, (model_look){ 0 });
        put_model(c, k, 0x85, &f, (model_look){ 0 });
        break;
    case N2O_T_LAST_BOSS: draw_last_boss(c, k, f); break;
    case N2O_T_FIREFLY:
        put_model(c, k, 0x79, &f, (model_look){ 0 });
        put_model(c, k, 0x78, &f, (model_look){ 0 });
        break;
    case N2O_T_FIREFLY_FLYING: {
        const float glow = 0.3f + wave(t, 512.0f) * (0.7f / 512.0f), color[4] = { glow, glow * 1.3f, glow, 1.0f };
        f.pos = n2o_local(&f, 0.0f, -k->p.link, 0.0f);
        put_model(c, k, 0x7A, &f, (model_look){ 0 });
        put_model(c, k, 0x78, &f, (model_look){ 0 });
        put_model(c, k, 0x7B, &f, (model_look){ .color = color });
        break;
    }
    case N2O_T_WEB_SHOT: {
        const float size = n2o_clamp((t + 5.0f) / 256.0f, 0.02f, 1.0f);
        put_model(c, k, 0x50, &f, (model_look){ .scale = { size, size, size } });
        break;
    }
    case N2O_T_OFFSPRING_BORN: break;       /* turns into the offspring; its ring is an effect */
    default: {
        n2o_frame centre = n2o_turn_y_axis(k->centre, 2048.0f);
        n2o_draw_shot(c, o, &f, &centre, t, s, k->p.z);
    }
    }
}

/* 80035EA0, 80053414: the web grows from the wall to the middle, then each closed sector shows its threads. */
static void draw_web(view_ctx *c, const thing *k)
{
    const float grown = n2o_clamp(k->p.state, 0.0f, 128.0f) / 128.0f, size = n2o_clamp(k->p.state / 256.0f, 0.01f, 1.0f);
    const n2o_frame axis = n2o_ctx_path(c, k->p.z);
    n2o_frame f = n2o_turn_y_axis(k->wall, 2048.0f);
    f.pos = n2o_lerp3(k->wall.pos, axis.pos, grown);
    put_model(c, k, 0x42, &f, (model_look){ 0 });
    put_model(c, k, 0x66, &f, (model_look){ .scale = { size, size, 1.0f } });
    if (k->p.state <= 127.0f)
        return;
    const float out = n2o_clamp((256.0f - k->p.state) / 128.0f, 0.0f, 1.0f);
    for (int i = 0; i < 8; i++) {
        if (k->o->sub >> i & 1)
            continue;
        float lane = k->p.lane + (float)i * 512.0f;
        lane -= lane >= 4096.0f ? 4096.0f : 0.0f;
        const n2o_frame wall = n2o_ctx_place(c, k->p.z, lane, 0.0f);
        n2o_frame knot = n2o_turn_y_axis(wall, 2048.0f);
        knot.pos = n2o_lerp3(wall.pos, axis.pos, out);
        put_model(c, k, 0x43, &knot, (model_look){ 0 });
        /* 80053414: three threads go straight up from the wall, half as far as the middle is, and from there to the middle. */
        const n2o_vec3 way = n2o_sub(axis.pos, knot.pos);
        const float half = 0.5f * sqrtf(n2o_dot(way, way));
        for (int side = -1; side <= 1 && half > 1.0f; side++) {
            const float strong = side ? 120.0f : 240.0f;
            const n2o_vec3 from = n2o_local(&knot, 0.0f, 0.0f, side ? -200.0f : 0.0f), bend = n2o_local(&knot, 60.0f * (float)side, -half, side ? -500.0f : -300.0f);
            n2o_draw_line(c, from, bend, n2o_gray(strong * 0.25f), n2o_gray(strong));
            n2o_draw_line(c, bend, axis.pos, n2o_gray(strong), n2o_gray(strong * 0.25f));
        }
    }
}

static void draw_thing(view_ctx *c, thing *k)
{
    const n2o_object *o = k->o;
    if (o->type == N2O_T_WEB) {
        draw_web(c, k);
        return;
    }
    k->height = height_of(k);
    if (o->type == N2O_T_BUTTERFLY)         /* the angle its wings are folded at */
        k->p.link = k->p.timer + 1024.0f;
    else if (o->type == N2O_T_BUTTERFLY_FLYING) {
        const float beat = (k->p.timer - 2048.0f * floorf(k->p.timer / 2048.0f)) * 8.0f;
        k->p.link = beat > 256.0f ? beat - 512.0f : beat;
    }
    if (!o->model) {
        draw_by_type(c, k);
        return;
    }
    const float t = k->p.timer, s = k->p.state;
    n2o_frame f = turned(k), wall = k->wall;
    wall.pos = f.pos;
    model_look look = { 0 };
    if ((o->flags & 0x200) && t > 0.0f)
        look.scale[0] = look.scale[1] = t / 64.0f;
    switch (o->type) {
    case N2O_T_WASP: case N2O_T_FLY:
        if (o->sub)
            f = n2o_turn_x(n2o_turn_y_axis(wall, 2048.0f), dip(o->sub));
        break;
    case N2O_T_COCOON_LOOSE: case N2O_T_COCOON_FALLING: case N2O_T_LOUSE_BALL:       /* roll */
        f = n2o_turn_z(n2o_turn_y_axis(wall, 3072.0f), t * 2.0f);
        break;
    case N2O_T_COIN: case N2O_T_DISC_SHOT: case N2O_T_DISC_RESTING: f = n2o_turn_y_axis(wall, t); break;
    case N2O_T_CATERPILLAR: case N2O_T_CATERPILLAR_BODY: f = n2o_turn_y_axis(wall, -1024.0f - t); break;
    case N2O_T_CATERPILLAR_LOOSE: f = n2o_turn_z(n2o_turn_y_axis(wall, -1024.0f - t), s * 2.0f); break;
    case N2O_T_HOMING_SHOT: f = wall; break;    /* 8005A86C: this one is not turned round, its flame is behind */
    case N2O_T_ORBIT_SHOT: look.scale[0] = look.scale[1] = (t + 10440.0f) / 8192.0f; break;
    case N2O_T_LOUSE:                       /* it breathes along its length while it walks */
        if (!(o->state & 0x80))
            look.scale[2] = 0.25f + wave(c->clock * 640.0f, 2048.0f) / 4096.0f;
        break;
    default: break;
    }
    put_model(c, k, o->model, &f, look);
    if (o->type == N2O_T_EGG) {
        const float depth = n2o_ctx_depth(c, f.pos);
        if (depth < 3072.0f)
            n2o_draw_glow(c, f.pos, depth > 700.0f ? depth - 700.0f : 0.0f, true);
    } else if (o->type >= N2O_T_LIGHTNING || o->type == N2O_T_ENEMY_SHOT) {
        const n2o_frame centre = n2o_turn_y_axis(k->centre, 2048.0f);
        n2o_draw_shot(c, o, &f, &centre, t, s, k->p.z);
    }
}

/* How large the model it is known by is; of those without one of their own, that of draw_by_type. */
static float radius_of(const n2o_object *o)
{
    const int model = o->model > 0 && o->model < ART_MODELS ? o->model
                    : o->type == N2O_T_WIDOW ? 0x4A : o->type == N2O_T_TERMITE || o->type == N2O_T_TERMITE_DEAD ? 0x55
                    : o->type == N2O_T_LAST_BOSS ? 0x86 : o->type == N2O_T_FIREFLY ? 0x79 : o->type == N2O_T_FIREFLY_FLYING ? 0x7A : 0;
    return n2o_the_art.model[model].radius * (o->boss || o->type == N2O_T_LAST_BOSS ? 2.0f : 1.0f);
}

static void choose_lods(const view_ctx *c, thing *seen, const uint8_t *order, int count)
{
    static lod_wish wish[N2O_OBJECTS];
    static uint8_t code[N2O_OBJECTS];
    for (int i = 0; i < count; i++) {
        const thing *k = &seen[order[count - 1 - i]];                            /* the nearest first */
        wish[i] = (lod_wish){ (uint8_t)(k->o - c->now->objects), k->o->serial, k->o->boss || k->o->type == N2O_T_LAST_BOSS,
                              n2o_model_pixels(c, k->wall.pos, radius_of(k->o)) };
    }
    n2o_lod_choose(c->view, wish, count, code);
    for (int i = 0; i < count; i++)
        seen[order[count - 1 - i]].lod = code[i];
}

/* Far to near, so that blended models lie over the ones behind them. */
void n2o_draw_objects(view_ctx *c)
{
    static thing seen[N2O_OBJECTS];
    static uint8_t order[N2O_OBJECTS];
    int count = 0;
    for (int slot = 2; slot < N2O_OBJECTS; slot++) {
        const n2o_object *o = &c->now->objects[slot];
        if (!n2o_object_active(o) || (o->flags & (N2O_F_CRASHED | N2O_F_HIDDEN)) || n2o_type_is_effect(o->type))
            continue;
        thing *k = &seen[count];
        k->o = o;
        k->p = pose_of(c, slot);
        const float ahead = k->p.z - c->cam_z;
        if (ahead < SEEN_FROM || ahead > SEEN_TO)
            continue;
        k->wall = n2o_ctx_place(c, k->p.z, k->p.lane, 0.0f);
        k->centre = n2o_ctx_path(c, k->p.z);
        k->in = n2o_normalize(n2o_sub(k->centre.pos, k->wall.pos));
        if (o->flags & N2O_F_HEIGHT)
            k->wall.pos = n2o_sub(k->centre.pos, n2o_scale(k->in, k->p.link));
        int i = count++;
        for (; i > 0 && seen[order[i - 1]].p.z < k->p.z; i--)
            order[i] = order[i - 1];
        order[i] = (uint8_t)(k - seen);
        n2o_light_object(c, o, k->p.z, k->p.lane, k->p.timer, k->p.state);
    }
    for (int who = 0; who < 2; who++)
        if (n2o_object_active(&c->now->objects[who]) && !(c->now->objects[who].flags & (N2O_F_CRASHED | N2O_F_HIDDEN))) {
            const pose p = pose_of(c, who);
            n2o_light_object(c, &c->now->objects[who], p.z, p.lane, p.timer, p.state);
        }
    choose_lods(c, seen, order, count);
    for (int i = 0; i < count; i++)
        draw_thing(c, &seen[order[i]]);
}
