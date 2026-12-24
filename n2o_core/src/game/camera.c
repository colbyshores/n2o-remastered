/* Module 2: the camera, and where it sees the ships. The chase camera follows the height at which the ship was last
 * SEEN, so that place is part of the rules: it is worked out here exactly as the console did, from the state alone. */
#include "n2o/game/camera.h"
#include "n2o/game/events.h"
#include "n2o/game/lane.h"
#include "n2o/game/path.h"
#include "ship_local.h"

enum {
    EYE_BACK = 224, EYE_BACK_SPLIT = 400, EYE_BACK_TITLE = 600,
    PITCH_CHASE = 25, PITCH_COCKPIT = 125, COCKPIT_RISE = 184,
    KEEP_AT = 170, KEEP_AT_TITLE = 154, WALL_CLEARANCE = 200, HOVER = 100,
    DIST_START = 1280, DIST_ONE = 1536, DIST_TWO_MAX = 3584,
    RINGS = 25, STEADY_LAST = 32
};

/* A view as the original set the console up for it: axes, then the eye's offset in the view, y down. */
typedef struct { n2o_axes turn; int32_t at[3]; } eye_space;

/* ---------------------------------------------------------------- the ships on the screen */

static void add_turned(eye_space *e, int x, int y, int z)
{
    int16_t v[3] = { (int16_t)x, (int16_t)y, (int16_t)z };
    n2o_axes_turn(&e->turn, v, v);
    for (int i = 0; i < 3; i++)
        e->at[i] += v[i];
}

/* `share` 512ths of a segment's bend. */
static void bend(const n2o_game *g, eye_space *e, int ring, int share)
{
    const n2o_segment *s = &g->data->level.segment[ring];
    const n2o_axes t = n2o_axes_xyz(&g->data->tables, (s->turn_x * share) >> 9, (n2o_turn_y(g, ring) * share) >> 9,
                                    (s->roll * 2 * share) >> 9);
    e->turn = n2o_axes_mul(&e->turn, &t);
}

/* How much bigger things look at that depth, 65536 = 1. The console's divider stops at twice. */
static uint32_t enlarged(int32_t depth, int32_t h)
{
    const uint32_t z = (uint32_t)(depth < 0 ? 0 : depth > 0xFFFF ? 0xFFFF : depth);
    if (z * 2 <= (uint32_t)h)
        return 0x1FFFF;
    const uint32_t scale = (((uint32_t)h << 17) / z + 1) >> 1;
    return scale < 0x1FFFF ? scale : 0x1FFFF;
}

static int16_t on_screen(int32_t at, uint32_t scale, int centre)
{
    const int32_t v = (int32_t)(((int64_t)centre * 65536 + (int64_t)n2o_short(at) * scale) >> 16);
    return (int16_t)(v < -1024 ? -1024 : v > 1023 ? 1023 : v);
}

/* 80040D44 and 80040AEC to the ship's ring, then the ship's part of 8005AF88. A ship that is not drawn keeps its last place. */
static void see_ship(n2o_game *g, const n2o_camera *c, const eye_space *eye, int who, int centre_x, int centre_y)
{
    const n2o_tables *t = &g->data->tables;
    const n2o_segment *segment = g->data->level.segment;
    const n2o_object *o = &g->objects[who];
    n2o_player *p = &g->player[who];
    const int32_t beyond = n2o_wrap(g, o->z - c->next_z + N2O_SEGMENT);
    if ((o->flags & (N2O_F_ACTIVE | N2O_F_CRASHED | N2O_F_HIDDEN)) != N2O_F_ACTIVE || beyond < N2O_SEGMENT ||
        beyond >= RINGS * N2O_SEGMENT)
        return;

    eye_space e = *eye;
    int ring = c->segment;
    bend(g, &e, ring, c->to_next);
    for (int left = beyond >> 9; left > 0; left--) {
        ring = ring + 1 < g->segments ? ring + 1 : 0;
        add_turned(&e, 0, 0, N2O_SEGMENT);  /* straight on along the segment behind, then its own bend */
        bend(g, &e, ring, N2O_SEGMENT);
    }
    const int past = beyond & 511, back = past - N2O_SEGMENT;       /* from the ring just reached */
    bend(g, &e, ring, back);
    add_turned(&e, 0, 0, back);

    const n2o_ring *here = &g->ring[segment[ring].shapes & 15], *next = &g->ring[segment[ring].shapes >> 4];
    const n2o_lane wall = here == next ? n2o_lane_lookup(here, o->lane) : n2o_lane_blend(here, next, o->lane, -back);
    int radius = wall.radius;
    if (segment[ring].scale) {
        const int after = segment[ring + 1 < g->segments ? ring + 1 : 0].scale, scale = segment[ring].scale;
        radius = (int16_t)((radius * (scale + ((((after ? after : 128) - scale) * past) >> 9))) >> 7);
    }
    const n2o_axes round = n2o_axes_xyz(t, 0, 0, wall.angle);
    e.turn = n2o_axes_mul(&e.turn, &round);
    add_turned(&e, 0, radius, 0);

    const int tilt = p->lean * 4, height = p->jump ? n2o_cos(t, p->jump + 1024) >> 4 : 0;    /* jumping is negative: y down */
    const n2o_axes own = n2o_axes_yz(t, p->camera_kick - 4 * p->lean * 2, wall.facing - wall.angle + 4 * tilt);
    e.turn = n2o_axes_mul(&e.turn, &own);
    add_turned(&e, 0, height - HOVER - (tilt < 0 ? -tilt : tilt), 0);
    const uint32_t scale = enlarged(e.at[2], g->focus ? g->focus : 320);
    p->screen_x = on_screen(e.at[0], scale, centre_x);
    p->screen_y = on_screen(e.at[1], scale, centre_y);
}

/* ---------------------------------------------------------------- where the camera is */

/* Sideways for the 100 steps after a crash, fading over the last 32. */
static int shaken(n2o_game *g)
{
    if (!g->shake)
        return 0;
    g->shake--;
    int x = n2o_sin(&g->data->tables, g->shake_phase) >> 8;
    if (g->shake < STEADY_LAST)
        x = (x * g->shake) >> 5;
    g->shake_phase = (int16_t)(g->shake_phase + 372);
    return x;
}

static int32_t behind_ships(n2o_game *g, int mode, int who)
{
    const n2o_object *a = &g->objects[0], *b = &g->objects[1];
    g->ships_in_view = 1;
    if (mode != N2O_CAMERA_SHARED)
        return g->objects[who].z - g->camera[who].dist;
    if (!n2o_object_active(a) && !n2o_object_active(b))
        return g->camera[0].z;
    const n2o_object *last = n2o_object_active(a) ? a : b;
    if (n2o_object_active(a) && n2o_object_active(b)) {     /* behind the one that is behind */
        const int32_t ahead = a->z - b->z, half = g->tube_length >> 1;
        g->ships_in_view = 2;
        last = ahead < 0 ? (-ahead > half ? b : a) : (ahead > half ? a : b);
    }
    return last->z - g->camera[0].dist;
}

static void move_along(n2o_game *g, n2o_camera *c, int32_t z)
{
    /* The original adds a lap instead of taking one off when z is past the end, which happens after a crash close
     * to the seam (`dist` is negative then): it read rubbish as segments. Not repeated. */
    c->z = n2o_wrap(g, z);
    c->segment = (uint16_t)(c->z >> 9);
    c->to_next = (int16_t)((c->segment + 1) * N2O_SEGMENT - c->z);
    c->next_z = n2o_wrap(g, c->z + c->to_next);
}

/* The short way from this roll to the one asked for: an eighth of it, but at least one unit. */
static int eighth(int gap)
{
    gap = ((gap + 2048) & 4095) - 2048;
    return gap && !(gap >> 3) ? 1 : gap >> 3;
}

static int least(int a, int b) { return a < b ? a : b; }

static void turn_round(n2o_game *g, n2o_camera *c, int mode, const n2o_lane *under)
{
    int by;
    if (mode == N2O_CAMERA_SHARED)
        by = eighth(-c->roll);
    else if (mode == N2O_CAMERA_COCKPIT) {
        const int turn = g->player[0].turn;
        by = least(eighth(-c->roll - under->facing), turn);
        by = by < -turn ? -turn : by;
    } else {
        by = eighth(-c->roll - under->angle);
        c->radius = under->radius;
    }
    c->roll = (int16_t)(c->roll + by);
}

/* Follows the ship's height on the screen, only half as fast upwards, and stays off the wall. */
static int chase_height(const n2o_game *g, n2o_camera *c, int who, bool title)
{
    int gap = (int16_t)((title ? KEEP_AT_TITLE : KEEP_AT) - g->player[who].screen_y);
    if (gap > 0)
        gap >>= 1;
    int16_t y = (int16_t)(c->y + gap);
    const int16_t limit = (int16_t)(WALL_CLEARANCE - c->radius);
    if (y < limit)
        y = limit;
    if (n2o_object_active(&g->objects[who]))
        c->y = y;
    return y;
}

static int outside(int v, int low, int high) { return v < low ? v - low : v > high ? v - high : 0; }

/* One ship moves the view only near its edges; two are kept in the middle, and it draws back as they part. */
static void shared_window(n2o_game *g, n2o_camera *c)
{
    const bool first = n2o_object_active(&g->objects[0]), second = n2o_object_active(&g->objects[1]);
    const n2o_player *p = &g->player[first ? 0 : 1], *q = &g->player[1];
    if (first && second) {
        const int dx = p->screen_x - q->screen_x, dy = p->screen_y - q->screen_y;
        const int32_t apart = n2o_sqrt(&g->data->tables, dx * dx + dy * dy) << 4;
        c->dist_target = apart < DIST_ONE ? DIST_ONE : apart > DIST_TWO_MAX ? DIST_TWO_MAX : apart;
        c->x = (int16_t)(c->x - ((c->x + (p->screen_x + q->screen_x - 368) * 2) >> 3));
        c->y = (int16_t)(c->y - ((c->y + (p->screen_y + q->screen_y - 240) * 2) >> 3));
    } else if (first || second) {
        c->x = (int16_t)(c->x - ((c->x + outside(p->screen_x, 128, 240) * 32) >> 4));
        c->y = (int16_t)(c->y - ((c->y + outside(p->screen_y, 64, 176) * 32) >> 4));
        c->dist_target = DIST_ONE;
    }
}

/* At the ship: on its side of the wall, risen towards the axis, and moved by a jump. */
static void sit_in_cockpit(const n2o_game *g, const n2o_camera *c, const n2o_lane *under, int32_t offset[2])
{
    const n2o_tables *t = &g->data->tables;
    const int jump = g->player[0].jump;
    int height = under->radius;
    if (jump)
        height += (n2o_cos(t, jump + 1024) >> 4) - HOVER;
    const n2o_axes off_wall = n2o_axes_xyz(t, 0, 0, under->facing + c->roll), round = n2o_axes_xyz(t, 0, 0, under->angle + c->roll);
    int16_t rise[3] = { 0, COCKPIT_RISE, 0 }, down[3] = { 0, (int16_t)-height, 0 };
    n2o_axes_turn(&off_wall, rise, rise);
    n2o_axes_turn(&round, down, down);
    offset[0] += rise[0] + down[0];
    offset[1] += rise[1] + down[1];
}

/* ---------------------------------------------------------------- for the renderer */

/* A point p of the path's frame at camera z is seen at turn * (p + EYE_BACK forward) + offset; the eye is where that is 0.
 * turn: the camera's right side is cos(turn) * right + sin(turn) * up. pitch: it then looks down by that angle. */
static void place_eye(n2o_camera *c, const n2o_axes *turn, const int32_t offset[3], int pitch)
{
    float at[3];
    for (int i = 0; i < 3; i++)
        at[i] = -((float)(turn->m[0][i] * offset[0]) + (float)(turn->m[1][i] * offset[1]) + (float)(turn->m[2][i] * offset[2])) / 4096.0f;
    c->eye[0] = at[0];
    c->eye[1] = -at[1];
    c->eye[2] = at[2] - (float)EYE_BACK;
    c->pitch = (float)pitch * (N2O_TAU / 4096.0f);
    c->turn = (float)c->roll * (N2O_TAU / 4096.0f);
}

/* ---------------------------------------------------------------- light */

/* The flicker of a crash (80031FA8); then the light fades by one, which 8003996C did while drawing. */
static void light(n2o_game *g, int view)
{
    for (int who = 0; who < 2; who++) {
        int32_t *left = n2o_blast_left(g, who);
        if (!*left || (g->split && who != view))
            continue;
        --*left;
        n2o_dazzle(g, view, ((n2o_sin(&g->data->tables, (N2O_BLAST_STEPS - *left) << 8) + 4096) * *left) >> 13);
    }
    if (g->dazzle[view])
        g->dazzle[view]--;
}

/* ---------------------------------------------------------------- the step */

void n2o_camera_step(n2o_game *g, int view)                             /* 8003F87C */
{
    n2o_camera *c = &g->camera[view];
    if ((view && !g->split) || g->tube_length <= 0)
        return;
    int who = view, mode = g->split ? N2O_CAMERA_SPLIT1 + view : g->camera_mode;
    if (g->bonus && !g->split) {
        mode = N2O_CAMERA_CHASE;
        who = g->bonus == 2;
    } else if (!g->split && g->options.roll_locked)
        mode = N2O_CAMERA_SHARED;
    const bool title = g->autopilot && g->state != N2O_STATE_MENU;      /* the fly-in is never the title's */

    int32_t offset[3] = { shaken(g), 0, 0 };
    move_along(g, c, behind_ships(g, mode, who));
    const n2o_lane under = n2o_lane_at(g, c->z, g->objects[who].lane);
    turn_round(g, c, mode, &under);
    if (mode == N2O_CAMERA_COCKPIT)
        sit_in_cockpit(g, c, &under, offset);
    if (mode != N2O_CAMERA_SPLIT2)          /* the first view moves both distances on */
        for (int i = 0; i < 2; i++)
            g->camera[i].dist += (g->camera[i].dist_target - g->camera[i].dist) >> 4;

    if (mode == N2O_CAMERA_SHARED) {
        shared_window(g, c);
        offset[0] += c->x;
        offset[1] += c->y;
    } else if (mode != N2O_CAMERA_COCKPIT)
        offset[1] += chase_height(g, c, who, title && !g->split);
    offset[2] = (title ? EYE_BACK_TITLE : 0) + (g->split ? EYE_BACK_SPLIT : 0);

    const int pitch = mode == N2O_CAMERA_COCKPIT ? PITCH_COCKPIT : mode == N2O_CAMERA_SHARED ? 0 : PITCH_CHASE;
    eye_space eye = { n2o_axes_xyz(&g->data->tables, pitch, 0, c->roll), { offset[0], offset[1], offset[2] } };
    place_eye(c, &eye.turn, offset, pitch);
    add_turned(&eye, 0, 0, c->to_next + EYE_BACK);
    if (g->split)
        see_ship(g, c, &eye, who, view ? 384 : 128, 120);
    else
        for (int i = 0; i < 2; i++)
            see_ship(g, c, &eye, i, 184, g->centre_y);

    light(g, view);
    /* The lens opens only during the fly-in, once per step and after the last view. */
    if (g->state == N2O_STATE_MENU && view == (g->split ? 1 : 0))
        g->focus += (g->focus_target - g->focus) >> 2;
}

void n2o_camera_reset(n2o_game *g)                                      /* 8003BC10, 80060484 */
{
    static const int16_t k_lens[3] = { 320, 384, 256 };
    const bool shared = g->players != N2O_ONE_PLAYER;
    for (int i = 0; i < 2; i++) {
        n2o_camera *c = &g->camera[i];
        c->dist = c->dist_target = DIST_START;
        c->roll = (int16_t)(2048 * i);
        c->x = 0;
        c->y = KEEP_AT;
        c->cut++;
        g->player[i].screen_x = 184;
        g->player[i].screen_y = KEEP_AT;
        g->dazzle[i] = 0;
    }
    g->camera_mode = shared ? N2O_CAMERA_SHARED : N2O_CAMERA_CHASE;
    g->centre_y = shared && g->players != N2O_TWO_SPLIT ? 120 : 130;
    g->ships_in_view = 1;
    g->shake = 0;
    g->focus = 320;
    g->focus_target = k_lens[g->options.lens < 3 ? g->options.lens : 0];
}
