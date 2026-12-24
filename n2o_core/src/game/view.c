/* Module 6: one view of the game between two of its steps: the camera, its lights, and the order of the parts. */
#include "n2o/prof.h"
#include "view_local.h"

#include <string.h>

#define ANGLE (N2O_TAU / 4096.0f)
#define BEHIND_MORE 2                       /* the segment the eye is in, and one for a bend or a wide screen */
#define JUMP_MOST 1536.0f                   /* the camera's own guard: no step moves it further, 128 is the fastest speed */

/* ---------------------------------------------------------------- the tube, seen from the camera's lap */

static n2o_frame between(const n2o_frame *a, const n2o_frame *b, float t)
{
    return (n2o_frame){ n2o_lerp3(a->pos, b->pos, t), n2o_lerp3(a->right, b->right, t), n2o_lerp3(a->up, b->up, t), n2o_lerp3(a->fwd, b->fwd, t) };
}

static n2o_frame path(const view_ctx *c, float z)
{
    n2o_frame f = n2o_path_at(c->now, z);
    if (c->now->tube_mode == N2O_TUBE_SWING && c->t < 1.0f && c->before->tube_mode == N2O_TUBE_SWING) {
        const n2o_frame was = n2o_path_at(c->before, z);
        f = between(&was, &f, c->t);
    }
    return f;
}

n2o_frame n2o_ctx_path(const view_ctx *c, float z)
{
    n2o_frame f = path(c, z);
    f.pos = n2o_sub(f.pos, c->origin);
    return f;
}

const n2o_outline *n2o_ctx_outline(const view_ctx *c, int s)
{
    return c->shapes_move ? &c->moving_outline[s] : &n2o_the_art.tube.outline[s];
}

/* The point of an outline at a lane: which edge, and how far along it. All shapes share shape 0's lanes. */
static void outline_lane(const n2o_ring *r, float lane, int *edge, float *share)
{
    int i = 0;
    while (i < 15 && (float)r->lane[i] < lane)
        i++;
    const float width = (float)r->lane_step[i];
    *edge = (i + 15) & 15;
    *share = width > 0.0f ? n2o_clamp(1.0f - ((float)r->lane[i] - lane) / width, 0.0f, 1.0f) : 0.0f;
}

n2o_frame n2o_ctx_place(const view_ctx *c, float z, float lane, float height)
{
    const n2o_game *g = c->now;
    const n2o_segment *segment = g->data->level.segment;
    const n2o_frame p = n2o_ctx_path(c, z);
    lane = lane < 0.0f ? lane + 4096.0f : lane >= 4096.0f ? lane - 4096.0f : lane;
    float place = z / (float)N2O_SEGMENT;
    const float ring = floorf(place);
    int k = (int)ring;
    k = k < 0 ? k + g->segments : k >= g->segments ? k - g->segments : k;
    const int next = k + 1 < g->segments ? k + 1 : 0;
    place -= ring;

    int edge;
    float share, a[2], b[2];
    outline_lane(&g->ring[segment[k].shapes & 15], lane, &edge, &share);
    n2o_outline_at(n2o_ctx_outline(c, segment[k].shapes & 15), edge, share, a);
    n2o_outline_at(n2o_ctx_outline(c, segment[next].shapes & 15), edge, share, b);
    const float scale = n2o_lerp(n2o_ring_scale(&segment[k]), n2o_ring_scale(&segment[next]), place);
    const float x = n2o_lerp(a[0], b[0], place) * scale, y = n2o_lerp(a[1], b[1], place) * scale;
    const float radius = sqrtf(x * x + y * y), in = radius > 1.0f ? (radius - height) / radius : 0.0f;

    const float facing = n2o_wall_at(g, z, lane).facing / ANGLE, s = n2o_fast_sin(facing), co = n2o_fast_cos(facing);
    n2o_frame f;
    f.pos = n2o_add(p.pos, n2o_sub(n2o_scale(p.right, x * in), n2o_scale(p.up, y * in)));
    f.right = n2o_add(n2o_scale(p.right, co), n2o_scale(p.up, s));
    f.up = n2o_sub(n2o_scale(p.up, co), n2o_scale(p.right, s));
    f.fwd = p.fwd;
    return f;
}

/* ---------------------------------------------------------------- camera */

static void look(view_ctx *c)
{
    const n2o_camera *b = &c->before->camera[c->view], *n = &c->now->camera[c->view];
    const bool cut = b->cut != n->cut || c->before->stage != c->now->stage || c->before->bonus != c->now->bonus ||
                     fabsf(n2o_near(c->now, (float)b->z, (float)n->z) - (float)n->z) > JUMP_MOST;
    if (cut) {
        c->t = 1.0f;                        /* everything else holds still with the camera */
        b = n;
    }
    const float t = c->t;
    c->cam_z = n2o_z_lerp(c->now, b->z, n->z, t);
    const float back = n2o_lerp(b->eye[2], n->eye[2], t);
    c->behind = back < 0.0f ? (int)(-back / (float)N2O_SEGMENT) + BEHIND_MORE : BEHIND_MORE;
    c->behind = c->behind > VIEW_BEHIND ? VIEW_BEHIND : c->behind;
    if (c->cam_z < (float)(c->behind * N2O_SEGMENT))
        c->cam_z += (float)c->now->tube_length;         /* the rings behind belong to the lap before: count from there */
    const float place = c->cam_z / (float)N2O_SEGMENT;
    c->segment = (int)place;
    c->fraction = place - (float)c->segment;

    const n2o_frame p = path(c, c->cam_z);
    c->origin = p.pos;
    const float x = n2o_lerp(b->eye[0], n->eye[0], t), y = n2o_lerp(b->eye[1], n->eye[1], t), z = n2o_lerp(b->eye[2], n->eye[2], t);
    c->eye = n2o_add(n2o_scale(p.right, x), n2o_add(n2o_scale(p.up, y), n2o_scale(p.fwd, z)));
    const float turn = n2o_lerp_angle(b->turn, n->turn, t), pitch = n2o_lerp_angle(b->pitch, n->pitch, t);
    const float ct = cosf(turn), st = sinf(turn), cp = cosf(pitch), sp = sinf(pitch);
    c->right = n2o_add(n2o_scale(p.right, ct), n2o_scale(p.up, st));
    const n2o_vec3 up = n2o_sub(n2o_scale(p.up, ct), n2o_scale(p.right, st));
    c->fwd = n2o_sub(n2o_scale(p.fwd, cp), n2o_scale(up, sp));
    c->up = n2o_add(n2o_scale(up, cp), n2o_scale(p.fwd, sp));
}

static void set_light(n2o_view *v, int i, n2o_vec3 towards, float r, float g, float b)
{
    v->light_dir[i][0] = towards.x;
    v->light_dir[i][1] = towards.y;
    v->light_dir[i][2] = towards.z;
    v->light_color[i][0] = r;
    v->light_color[i][1] = g;
    v->light_color[i][2] = b;
}

static float centre_of(const n2o_game *g) { return g->split ? 120.0f : g->centre_y ? (float)g->centre_y : 130.0f; }

/* The original drew first and then let it decay by one; the state holds what is left. */
static int dazzle_of(const n2o_game *g, int view) { return g->dazzle[view] ? (int)g->dazzle[view] + 1 : 0; }

/* The two kinds of 3D, as Turok's port has them (gfx_citro3d.cpp, stereo_terms). Classic: the glass of the screen is at the ship
 * and the tunnel lies behind it, up to 20 pixels deep. Deep: the glass is twice as far away, so that the ship and the walls
 * beside it stand in front of the screen; what is far away is up to 12.8 pixels deep, the 0.032 half screens a side that
 * Turok has for this field of view. Both at full depth and with the slider up. Models on pages are always classic. */
#define DEEP_GLASS 2.0f
#define DEEP_PARALLAX 0.64f
static bool deep = true;
void n2o_view_stereo(bool is_deep) { deep = is_deep; }

/* FLOW.md section 12. The fade of the tube, per ring: brightest three rings ahead, black near ring 21. A crash darkens
 * it, a shot or an explosion brightens it (8003996C). */
static void view_of(view_ctx *c, n2o_view *v)
{
    const n2o_game *b = c->before, *n = c->now;
    const bool level = c->t < 1.0f;
    c->h = n2o_lerp((float)(level && b->focus ? b->focus : 320), (float)(n->focus ? n->focus : 320), c->t);
    if (!level)
        c->h = n->focus ? (float)n->focus : 320.0f;
    const float dark = n2o_lerp((float)b->shake, (float)n->shake, c->t) * 16.0f
                     - n2o_lerp((float)dazzle_of(b, c->view), (float)dazzle_of(n, c->view), c->t) * 128.0f;
    c->fade[0] = (2140.0f + dark) / 4096.0f;
    c->fade[1] = -670.0f / 4096.0f;
    c->fade[2] = (130.0f - 660.0f + dark) / 4096.0f;
    c->fade[3] = 220.0f / 4096.0f;

    *v = (n2o_view){ .tan_half_fov_y = 120.0f / c->h, .z_near = 32.0f, .z_far = 16384.0f, .ambient = { 60.0f / 256.0f, 0.0f, 0.0f },
                     .fade_a = 1.0f, .fade_b = -24.0f * c->h };
    v->view = n2o_mat_view(c->right, c->up, c->fwd, c->eye);
    /* The original's picture is not centred on the screen: the horizon sits lower. That is a shear, y grows with z. */
    c->lower = n2o_lerp(centre_of(b), centre_of(n), c->t) - 120.0f;
    const float lower = c->lower / c->h;
    for (int i = 0; i < 4; i++)
        v->view.m[1][i] -= lower * v->view.m[2][i];
    memcpy(v->tube_fade, c->fade, sizeof c->fade);
    /* A split screen has 512 pixels where the whole one has 368, and the same ones to each unit: what each player sees is
     * squeezed, 128 pixels to each side of the middle (8003F87C, 80060484). Here it is squeezed by as much as the screen asks
     * for; a wide one does it less. */
    if (n->split) {
        int wide = 0, high = 0;
        rd_size(&wide, &high);
        v->squeeze = high > 0 ? n2o_clamp(60.0f * (float)wide / (float)high / 128.0f, 0.5f, 1.0f) : 1.0f;
    }
    v->tube_first = -c->fraction;
    /* 800407E8, the wobble of walls.c: the angles are pixels of the original's screen, 128 to a turn. The phase is folded,
     * so that 24 bits are enough for it. */
    const float phase = n2o_mix16(b->play_steps, n->play_steps, c->t, 4);
    const float turn_x = (130.0f - lower * c->h + phase) / 128.0f, turn_y = (184.0f + 32.0f + phase) / 128.0f + 0.25f;
    v->wave[0] = c->h / 128.0f;
    v->wave[1] = floorf(turn_x) - turn_x;
    v->wave[2] = turn_y - floorf(turn_y);
    v->wave[3] = 8.0f / c->h;
    set_light(v, 0, n2o_sub(c->up, n2o_scale(c->fwd, 0.5f)), 2.0f, 2.0f, 2.0f);      /* above and behind */
    set_light(v, 1, n2o_scale(c->up, -1.0f), 0.25f, 0.0f, 0.0f);
    set_light(v, 2, c->right, 0.0f, 0.25f, 0.0f);
    const n2o_camera *cb = &b->camera[c->view], *cn = &n->camera[c->view];          /* the glass is at the ship */
    v->convergence = n2o_clamp(n2o_lerp((float)cb->dist - cb->eye[2], (float)cn->dist - cn->eye[2], c->t), 480.0f, 3500.0f);
    if (deep) {
        v->convergence *= DEEP_GLASS;
        v->parallax = DEEP_PARALLAX;
    }
}

/* ---------------------------------------------------------------- the ships' own lights, 80059F20 */

static struct {
    n2o_view view;
    uint32_t end;                           /* of its draws in the world list; they start where the last ship's end */
} ship_light[2][2];

void n2o_ship_lit(view_ctx *c, int who, const n2o_frame *f, float z, float step)
{
    n2o_view *v = &ship_light[c->view][who].view;
    *v = c->out->view[c->view];
    /* The lights go round the ship as it flies, and the engine's glow falls on it from behind. */
    const float turn = z * -0.5f, s = n2o_fast_sin(turn), co = n2o_fast_cos(turn);
    const n2o_vec3 towards = n2o_sub(c->up, n2o_scale(c->fwd, 0.5f));
    const float x = n2o_dot(towards, f->right), y = n2o_dot(towards, f->up), w = n2o_dot(towards, f->fwd);
    const n2o_vec3 round = n2o_add(n2o_scale(f->up, y), n2o_add(n2o_scale(f->right, x * co + w * s), n2o_scale(f->fwd, w * co - x * s)));
    set_light(v, 0, round, 2.0f, 2.0f, 2.0f);
    const float glow = step * 32.0f / 4096.0f;
    set_light(v, 2, n2o_scale(f->fwd, -1.0f), glow, glow, 0.0f);
    ship_light[c->view][who].end = c->out->world_count[c->view];
}

/* ---------------------------------------------------------------- the walls stand back */

/* The original sorted, it had no depth. Walls went 1024 units further back than they are (32 steps, the end of 800407E8), so that
 * the floor in front of a thing never cuts what goes a little below it: rings of light, flames, wings. Here the walls are drawn
 * with another depth: at 1000 they lie at 1650, at 2000 at 3100, at 6000 at 7600, and from 12000 on where they are. */
#define WALLS_NEAR 0.57f                    /* of z_near */
#define WALLS_FAR 23150.0f
static struct { uint32_t first, end; } walls_of[2];

/* ---------------------------------------------------------------- calls */

void n2o_scene_clear(n2o_scene *out)
{
    out->world_count[0] = out->world_count[1] = out->flat_count = 0;
    out->clear[0] = out->clear[1] = out->clear[2] = 0.0f;
    memset(ship_light, 0, sizeof ship_light);
    memset(walls_of, 0, sizeof walls_of);
    n2o_flat_begin();
    n2o_shapes_clear();
}

void n2o_view_build(const n2o_game *before, const n2o_game *now, float t, int view, n2o_scene *out)
{
    static view_ctx c;
    if (!n2o_the_art.level_ready || view < 0 || view > 1 || (view && !now->split))
        return;
    memset(&c, 0, sizeof c);
    c.before = before && before->data == now->data ? before : now;
    c.now = now;
    c.t = c.before == now ? 1.0f : n2o_clamp(t, 0.0f, 1.0f);
    c.view = view;
    c.out = out;
    c.first = view ? out->world_count[0] : 0;
    out->world_count[view] = 0;
    look(&c);
    view_of(&c, &out->view[view]);
    c.clock = c.t < 1.0f && now->clock - before->clock == 1 ? (float)now->clock - 1.0f + c.t : (float)now->clock;
    n2o_walls_prepare(&c);
    n2o_shapes_begin(&c);
    n2o_light_begin(&c);
    n2o_draw_ship(&c, 0);                   /* first: n2o_ship_lit */
    n2o_draw_ship(&c, 1);
    n2o_prof(N2O_PROF_SHIPS);
    n2o_draw_objects(&c);
    n2o_prof(N2O_PROF_OBJECTS);
    n2o_draw_effects(&c);
    n2o_prof(N2O_PROF_EFFECTS);
    walls_of[view].first = out->world_count[view];
    n2o_draw_walls(&c);
    n2o_shapes_rest();
    n2o_prof(N2O_PROF_WALLS);
    n2o_draw_stars(&c);
    walls_of[view].end = out->world_count[view];
    walls_of[view].end += (uint32_t)n2o_shapes_end(&c);
    n2o_prof(N2O_PROF_FLUSH);
}

/* Half of the screen for each player when it is split, else all of it. */
static void set_viewport(n2o_view *v, int view, bool split)
{
    int w = 0, h = 0;
    rd_size(&w, &h);
    v->viewport[0] = split && view ? w / 2 : 0;
    v->viewport[1] = 0;
    v->viewport[2] = split ? w / 2 : 0;
    v->viewport[3] = split ? h : 0;
}

void n2o_scene_draw(const n2o_scene *out)
{
    static n2o_view shown[2][4];            /* the renderer reads them until the end of the frame */
    const bool split = out->world_count[1] != 0;
    uint32_t base = 0;
    for (int view = 0; view < 2; view++) {
        const uint32_t count = out->world_count[view];
        uint32_t at = 0;
        for (int who = 0; who < 2 && count; who++) {
            const uint32_t end = ship_light[view][who].end;
            if (end <= at || end > count)
                continue;
            shown[view][who] = ship_light[view][who].view;
            set_viewport(&shown[view][who], view, split);
            rd_draw_3d(&shown[view][who], out->world + base + at, end - at);
            at = end;
        }
        /* Walls first: what is blended with them must come after, and each call draws the solid things before the others. */
        shown[view][2] = out->view[view];
        set_viewport(&shown[view][2], view, split);
        shown[view][3] = shown[view][2];
        shown[view][3].z_near *= WALLS_NEAR;
        shown[view][3].z_far = WALLS_FAR;
        const uint32_t first = walls_of[view].first, last = walls_of[view].end;
        const uint32_t cut[3][2] = { { first, last }, { at, first }, { last, count } };
        for (int i = 0; i < 3; i++)
            if (cut[i][1] > cut[i][0] && cut[i][1] <= count)
                rd_draw_3d(&shown[view][i ? 2 : 3], out->world + base + cut[i][0], cut[i][1] - cut[i][0]);
        base += count;
    }
    n2o_flat_draw(out);
}
