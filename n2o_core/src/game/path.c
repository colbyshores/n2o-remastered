#include "n2o/game/path.h"

#define TURN_UNIT (N2O_TAU / 4096.0f)
#define STEP ((float)N2O_SEGMENT)
#define SWING_FIRST 115
#define SWING_END 147

/* Turns `a` towards `b` in their common plane. */
static void turn(n2o_vec3 *a, n2o_vec3 *b, float angle)
{
    const float c = cosf(angle), s = sinf(angle);
    const n2o_vec3 a0 = *a, b0 = *b;
    *a = n2o_add(n2o_scale(a0, c), n2o_scale(b0, s));
    *b = n2o_sub(n2o_scale(b0, c), n2o_scale(a0, s));
}

static n2o_frame moved(const n2o_mat34 *m, n2o_frame f)
{
    n2o_mat34 turn_only = *m;
    turn_only.m[0][3] = turn_only.m[1][3] = turn_only.m[2][3] = 0.0f;
    f.pos = n2o_mat_point(m, f.pos);
    f.right = n2o_mat_point(&turn_only, f.right);
    f.up = n2o_mat_point(&turn_only, f.up);
    f.fwd = n2o_mat_point(&turn_only, f.fwd);
    return f;
}

static n2o_mat34 basis(const n2o_frame *f) { return n2o_mat_basis(f->right, f->up, f->fwd, f->pos); }

/* From the frame a ring's segment starts in to the ring itself: a ring's own turn comes before the ring. */
static n2o_frame ring_turn(n2o_frame f, const n2o_segment *s, int turn_y)
{
    turn(&f.fwd, &f.up, (float)s->turn_x * TURN_UNIT);
    turn(&f.fwd, &f.right, (float)turn_y * TURN_UNIT);
    turn(&f.up, &f.right, 2.0f * (float)s->roll * TURN_UNIT);
    f.fwd = n2o_normalize(f.fwd);           /* 256 steps must not skew the basis */
    f.right = n2o_normalize(n2o_sub(f.right, n2o_scale(f.fwd, n2o_dot(f.right, f.fwd))));
    f.up = n2o_cross(f.fwd, f.right);
    return f;
}

static n2o_frame advanced(n2o_frame f)
{
    f.pos = n2o_add(f.pos, n2o_scale(f.fwd, STEP));
    return f;
}

void n2o_path_trace(n2o_level *l)
{
    n2o_frame f = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    for (int k = 0; k < l->segments; k++) {
        l->frame[k] = ring_turn(f, &l->segment[k], l->segment[k].turn_y);
        f = advanced(l->frame[k]);
    }
    l->lap = basis(&f);
    for (int k = 0; k < 2; k++)
        l->frame[l->segments + k] = moved(&l->lap, l->frame[k]);
}

static bool swings(const n2o_game *g) { return g->tube_mode == N2O_TUBE_SWING && g->segments > SWING_END; }

int n2o_turn_y(const n2o_game *g, int ring)
{
    if (!swings(g) || ring < SWING_FIRST || ring >= SWING_END)
        return g->data->level.segment[ring].turn_y;
    const int quarter = (ring - SWING_FIRST) / 8;
    return quarter == 0 || quarter == 3 ? g->swing : (int8_t)-g->swing;
}

void n2o_path_swing(n2o_game *g)
{
    if (!swings(g))
        return;
    const n2o_level *l = &g->data->level;
    n2o_frame f = l->frame[SWING_FIRST - 1];
    for (int k = SWING_FIRST; k < SWING_END; k++)
        f = g->swing_ring[k - SWING_FIRST] = ring_turn(advanced(f), &l->segment[k], n2o_turn_y(g, k));
    f = ring_turn(advanced(f), &l->segment[SWING_END], l->segment[SWING_END].turn_y);
    const n2o_frame *was = &l->frame[SWING_END];
    const n2o_mat34 now = basis(&f), back = n2o_mat_view(was->right, was->up, was->fwd, was->pos);
    g->swing_after = n2o_mat_mul(&now, &back);
}

/* Hermite through both rings along their own directions, so the camera never turns a corner. Exactly `a` at 0. */
static n2o_frame between(const n2o_frame *a, const n2o_frame *b, float t)
{
    if (t <= 0.0f)
        return *a;
    const float t2 = t * t, t3 = t2 * t;
    const float h1 = (t3 - 2.0f * t2 + t) * STEP, h2 = 3.0f * t2 - 2.0f * t3, h3 = (t3 - t2) * STEP;
    n2o_frame f;
    f.pos = n2o_add(n2o_lerp3(a->pos, b->pos, h2), n2o_add(n2o_scale(a->fwd, h1), n2o_scale(b->fwd, h3)));
    f.fwd = n2o_normalize(n2o_lerp3(a->fwd, b->fwd, t));
    f.right = n2o_lerp3(a->right, b->right, t);
    f.right = n2o_normalize(n2o_sub(f.right, n2o_scale(f.fwd, n2o_dot(f.right, f.fwd))));
    f.up = n2o_cross(f.fwd, f.right);
    return f;
}

n2o_frame n2o_level_frame(const n2o_level *l, int segment, float fraction)
{
    const bool next_lap = segment >= l->segments;
    const int k = next_lap ? segment - l->segments : segment;
    const n2o_frame f = between(&l->frame[k], &l->frame[k + 1], fraction);
    return next_lap ? moved(&l->lap, f) : f;
}

static n2o_frame ring_now(const n2o_game *g, bool swing, int k)
{
    const n2o_frame *f = &g->data->level.frame[k];
    if (!swing || k < SWING_FIRST)
        return *f;
    return k < SWING_END ? g->swing_ring[k - SWING_FIRST] : moved(&g->swing_after, *f);
}

n2o_frame n2o_path_at(const n2o_game *g, float z)
{
    const n2o_level *l = &g->data->level;
    const bool swing = swings(g);
    const float place = z / STEP, ring = floorf(place);
    int k = (int)ring;
    const int lap = k < 0 ? -1 : k >= l->segments ? 1 : 0;
    k -= lap * l->segments;
    k = k < 0 ? 0 : k >= l->segments ? l->segments - 1 : k;
    const n2o_frame a = ring_now(g, swing, k), b = ring_now(g, swing, k + 1);
    const n2o_frame f = between(&a, &b, place - ring);
    if (lap == 0)
        return f;
    const n2o_mat34 on = swing ? n2o_mat_mul(&g->swing_after, &l->lap) : l->lap;
    if (lap > 0)
        return moved(&on, f);
    const n2o_vec3 right = { on.m[0][0], on.m[1][0], on.m[2][0] }, up = { on.m[0][1], on.m[1][1], on.m[2][1] };
    const n2o_vec3 fwd = { on.m[0][2], on.m[1][2], on.m[2][2] }, pos = { on.m[0][3], on.m[1][3], on.m[2][3] };
    const n2o_mat34 back = n2o_mat_view(right, up, fwd, pos);
    return moved(&back, f);
}

n2o_frame n2o_place_at(const n2o_game *g, float z, float lane, float height)
{
    const n2o_frame p = n2o_path_at(g, z);
    const n2o_wall w = n2o_wall_at(g, z, lane);
    const float r = w.radius - height, s = sinf(w.facing), c = cosf(w.facing);
    n2o_frame f;
    f.pos = n2o_add(p.pos, n2o_add(n2o_scale(p.right, r * sinf(w.angle)), n2o_scale(p.up, -r * cosf(w.angle))));
    f.right = n2o_add(n2o_scale(p.right, c), n2o_scale(p.up, s));
    f.up = n2o_sub(n2o_scale(p.up, c), n2o_scale(p.right, s));
    f.fwd = p.fwd;
    return f;
}
