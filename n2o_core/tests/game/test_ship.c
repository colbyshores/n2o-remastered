/* Module 2: against the original where the disc is, and plain tests that need nothing. The weapons are the real ones;
 * ship.c is included here so that what it asks of module 5 can be watched. */
#define n2o_life_lost note_life_lost
#define n2o_ship_step tested_ship_step
#define n2o_ship_touch tested_ship_touch
#define n2o_ship_hit tested_ship_hit
#define n2o_ship_grazed tested_ship_grazed
#define n2o_ship_wall tested_ship_wall
#define n2o_ships_place tested_ships_place
#define n2o_ships_reset tested_ships_reset
#define n2o_ship_brake_limit tested_brake_limit
#include "../../src/game/ship.c"

#include "n2o/game/camera.h"
#include "n2o/game/path.h"
#include "play_check.h"

#include <stdlib.h>

static int lost;
/* What 8003C8B8 does about lives, as far as the ship can see it. */
void note_life_lost(n2o_game *g, int who)
{
    lost++;
    if (g->player[who].shield_time || g->bonus)
        return;
    if (--g->tally[who].lives == 0)
        g->objects[who].flags = 0;
}

/* ---------------------------------------------------------------- against the original */

static const uint16_t k_action[11] = {      /* gen_ship.py's buttons, bit 0 first */
    N2O_ACT_BRAKE, N2O_ACT_ZOOM_OUT, N2O_ACT_SWAP, N2O_ACT_LEFT, N2O_ACT_RIGHT, N2O_ACT_JUMP, N2O_ACT_ZOOM_IN, N2O_ACT_SHIELD,
    N2O_ACT_FIREWALL, N2O_ACT_SPECIAL, N2O_ACT_LASER
};
static uint16_t actions(uint32_t pad)
{
    unsigned out = 0;
    for (int i = 0; i < 11; i++)
        out |= pad >> i & 1 ? k_action[i] : 0u;
    return (uint16_t)out;
}

static int walls;
static int32_t step(n2o_game *g, const n2o_diff_case *c)
{
    const int who = c->arg[3], shift = 16 * who;
    const uint32_t pad = n2o_diff_before(0x10, 4) >> shift, old = n2o_diff_before(0x14, 4) >> shift;
    const uint32_t taken = pad & ~(n2o_diff_after(0x10, 4) >> shift);
    const n2o_input in = { .steer = (int16_t)((int)n2o_diff_before(who ? 0x1C : 0x18, 1) - 127), .held = actions(pad), .pressed = actions(pad & ~old) };
    n2o_events_clear(g);
    tested_ship_step(g, who, &in);
    /* Buttons the original takes out of its pad word are the ones we remember. */
    if ((*n2o_early_buttons(g, who) & 0xFFFF) != actions(taken) && play_differences++ < 5)
        printf("    early buttons %X, original %X\n", (unsigned)*n2o_early_buttons(g, who), actions(taken));
    for (int i = 0; i < g->event_count; i++)
        if (g->events[i].kind == N2O_EV_EFFECT && g->events[i].a == N2O_T_FX_WALL_SPARK) {
            n2o_rand(g);                    /* on purpose not done by the game: see spark() */
            walls++;
        }
    /* The original limits the lean only when it draws. */
    const int16_t lean = (int16_t)n2o_diff_after(0x80 + 128 * (uint32_t)who + 0x20, 2);
    if (g->player[who].lean == (lean > 20 ? 20 : lean < -20 ? -20 : lean))
        g->player[who].lean = lean;
    check_sounds(g, c);
    check_effects(g);
    return 0;
}

static int touched[3];
static int32_t touch(n2o_game *g, const n2o_diff_case *c)
{
    (void)c;
    for (int who = 0; who < 2; who++) {
        const n2o_touch t = tested_ship_touch(g, who, &g->objects[40]);
        touched[t]++;
        if (t != N2O_MISS)
            return who + (t == N2O_DIRECT ? 1 : 9);
    }
    return 0;
}

static int32_t grazed(n2o_game *g, const n2o_diff_case *c)
{
    n2o_events_clear(g);
    tested_ship_grazed(g, c->arg[2], &g->objects[40]);
    CHECK(g->event_count == 3 && g->events[0].a == N2O_T_FX_WALL_SPARK && g->events[1].kind == N2O_EV_RUMBLE);
    check_sounds(g, c);
    check_effects(g);
    return 0;
}

static int crashes;
static int32_t hit(n2o_game *g, const n2o_diff_case *c)
{
    const int who = c->arg[1];
    n2o_object by = { .type = (uint8_t)c->arg[2] };
    n2o_events_clear(g);
    lost = 0;
    tested_ship_hit(g, who, &by);
    CHECK(lost == 1);                       /* always: the chains go even behind a shield */
    crashes += *n2o_blast_left(g, who) != 0;
    if (!g->bonus)                          /* the original's voice for the crash is the only sound */
        check_sounds(g, c);
    check_effects(g);
    return 0;
}

static int32_t place(n2o_game *g, const n2o_diff_case *c)
{
    (void)c;
    tested_ships_place(g);
    for (int i = 0; i < 2; i++) {           /* 800608F4 sets these */
        CHECK(g->objects[i].z == 0 && g->player[i].z == 0);
        g->objects[i].z = (int32_t)n2o_diff_after(0x2540 + 32 * (uint32_t)i, 4);
        g->player[i].z = (int32_t)n2o_diff_after(0xA8 + 128 * (uint32_t)i, 4);
    }
    return 0;
}

static int32_t init(n2o_game *g, const n2o_diff_case *c)
{
    (void)c;
    const bool second = g->players != N2O_ONE_PLAYER;
    if (second) {
        g->objects[1].z = g->objects[0].z;  /* a new level: both at its start */
        g->player[1].z = g->player[0].z;
    }
    const int shield = g->player[0].shield_time;
    tested_ships_reset(g, (second ? 3 : 1) | N2O_FLY_KEEP);
    n2o_camera_reset(g);
    CHECK(g->player[0].shield_time == shield);
    CHECK(g->camera[0].dist_target == 1280 && g->camera[0].y == 170 && g->player[0].screen_y == 170);
    CHECK(!(g->objects[0].flags & (N2O_F_CRASHED | N2O_F_HIDDEN)));
    CHECK(!(g->objects[1].flags & N2O_F_ACTIVE) == !second);
    g->objects[1].flags = (uint16_t)n2o_diff_after(0x2552, 2);          /* the original leaves it old marks of crash and cockpit */
    if (g->players != N2O_TWO_SPLIT)        /* a second view that is not used */
        g->camera[1].dist_target = (int32_t)n2o_diff_after(0x3F4, 4);
    g->advance[0] = (int32_t)n2o_diff_after(0x3B8, 4);
    g->advance[1] = (int32_t)n2o_diff_after(0x3BC, 4);
    return 0;
}

static int cockpits, shared, chases;
static int32_t film(n2o_game *g, const n2o_diff_case *c)
{
    (void)c;
    g->state = N2O_STATE_PLAY;
    n2o_camera_step(g, 0);
    if (g->split)
        n2o_camera_step(g, 1);
    const int mode = g->bonus ? 0 : g->camera_mode;
    cockpits += !g->split && mode == 2;
    shared += !g->split && mode == 1;
    chases += g->split || mode == 0;
    if (g->split)                           /* only the height is used there; and each half keeps its own */
        for (int i = 0; i < 2; i++)
            g->player[i].screen_x = (int16_t)n2o_diff_after(0x2548 + 32 * (uint32_t)i, 2);
    return 0;
}

static void blast(void)
{
    static n2o_game g;
    int n, bad = 0;
    const int32_t *r = n2o_diff_rows("blast_light", 1, &n);
    n2o_game_init(&g, n2o_diff_data(), 1);
    CHECK(n2o_level_load(&g, 0, 0, N2O_NORMAL));
    *n2o_blast_left(&g, 0) = N2O_BLAST_STEPS;
    for (int i = 0; i < n; i++) {
        n2o_camera_step(&g, 0);             /* which takes one off after it was shown */
        bad += g.dazzle[0] != (r[i] ? r[i] - 1 : 0);
    }
    printf("%s  %-20s %d cases, %d differ\n", bad ? "FAIL" : "ok  ", "blast_light", n, bad);
    n2o_failures += bad;
}

static void against_the_original(void)
{
    n2o_diff_run("ship_step", step, N2O_DIFF_NO_RESULT, "");
    printf("      %d of them touched a limit\n", walls);
    n2o_diff_run("ship_flight", step, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("ship_touch", touch, N2O_DIFF_S32, "");
    printf("      %d misses, %d grazes, %d hits\n", touched[N2O_MISS], touched[N2O_GRAZE], touched[N2O_DIRECT]);
    CHECK(touched[N2O_GRAZE] > 50 && touched[N2O_DIRECT] > 50);
    n2o_diff_run("ship_grazed", grazed, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("ship_crash", hit, N2O_DIFF_NO_RESULT, "tally chain chain_show mine_kills cocoon_bonus wasp_bonus ant_bonus "
                 "caterpillar_bonus web_bonus state next_state fall_timer fall_note");
    printf("      %d of them crashed\n", crashes);
    n2o_diff_run("ships_place", place, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("ship_level_init", init, N2O_DIFF_NO_RESULT, "tally life_flash lead insects hi_score wave_clock auto_zoom max_enemies split "
                 "camera[0].dist camera[1].dist camera[0].x camera[1].y camera[0].roll camera[1].roll screen_x screen_y player[0].screen_x "
                 "player[1].screen_x player[1].screen_y shake dazzle[0] dazzle[1] ships_in_view");
    n2o_diff_run("camera_step", film, N2O_DIFF_NO_RESULT, "help_seen help_code state view");
    printf("      %d chase or split, %d shared, %d cockpit\n", chases, shared, cockpits);
    blast();
    if (play_differences)
        printf("FAIL  %d buttons, sounds or effects differ\n", play_differences);
    n2o_failures += play_differences;
}

/* ---------------------------------------------------------------- without the disc */

static n2o_game *start(void)
{
    static n2o_game g;
    static n2o_data data;
    n2o_data_init(&data, NULL);
    data.level.segments = 192;
    n2o_path_trace(&data.level);
    n2o_game_init(&g, &data, 7);
    g.segments = 192;
    g.tube_length = 192 * 512;
    g.perimeter = 5120;
    g.floor_lane = 100;
    int16_t round[16][2];
    for (int i = 0; i < 16; i++) {
        round[i][0] = (int16_t)(-n2o_sin(&data.tables, i * 256) / 5);
        round[i][1] = (int16_t)(n2o_cos(&data.tables, i * 256) / 5);
    }
    n2o_ring_base(&data.tables, &g.ring[0], round);
    n2o_widths_update(&g);
    g.speed = g.speed_target = 70;
    g.tally[0].lives = g.tally[1].lives = 3;
    tested_ships_place(&g);
    tested_ships_reset(&g, 1);
    n2o_camera_reset(&g);
    return &g;
}
static void fly(n2o_game *g, uint16_t held, uint16_t pressed, int steps)
{
    for (int i = 0; i < steps; i++) {
        const n2o_input in = { .held = held, .pressed = i ? 0 : pressed };
        n2o_events_clear(g);
        tested_ship_step(g, 0, &in);
        n2o_camera_step(g, 0);
    }
}

static void flying(void)
{
    n2o_game *g = start();
    n2o_player *p = &g->player[0];
    n2o_object *o = &g->objects[0];
    CHECK(p->turn == 52 && p->brake_limit == 4000 && g->objects[1].flags == 0 && g->objects[1].lane == 2148);
    fly(g, 0, 0, 10);
    CHECK(o->z == 700 && o->lane == 100);
    fly(g, N2O_ACT_RIGHT, N2O_ACT_RIGHT, 2);
    CHECK((o->lane & 4095) == 4092 && p->lean < 0);                             /* right makes the lane smaller */
    fly(g, N2O_ACT_RIGHT, 0, 40);
    CHECK(p->lean == -20 && p->roll == -16);
    fly(g, 0, 0, 40);
    CHECK(p->lean == 0 && p->roll == 0);

    const int lane = o->lane;
    fly(g, N2O_ACT_JUMP | N2O_ACT_LEFT, N2O_ACT_JUMP, 1);
    CHECK(p->jump == 1);
    int top = 0, steps = 0;
    for (; p->jump && steps < 100; steps++) {
        fly(g, N2O_ACT_LEFT, 0, 1);
        top = p->jump > top ? p->jump : top;
    }
    CHECK(steps == 29 && top > 1900 && o->lane == lane + 52);                   /* steers only before it leaves the wall */

    /* The brake: never more than its limit, locked there until the ship is back. */
    const int32_t z = p->z;
    fly(g, N2O_ACT_BRAKE, N2O_ACT_BRAKE, 120);
    CHECK(p->brake_locked && p->brake_lag > 0 && p->brake_lag <= 4000 + 52 && n2o_wrap(g, p->z - p->brake_lag) == o->z);
    for (steps = 0; p->brake_lag && steps < 600; steps++)
        fly(g, N2O_ACT_BRAKE, 0, 1);
    CHECK(!p->brake_lag && !p->brake_locked && p->z == z + 70 * (120 + steps));

    /* Over the seam. */
    p->z = o->z = g->tube_length - 100;
    fly(g, 0, 0, 2);
    CHECK(o->z == 40 && g->camera[0].z == g->tube_length + 40 - g->camera[0].dist + ((1280 - g->camera[0].dist) >> 4));
}

static void zooming(void)
{
    n2o_game *g = start();
    const uint8_t cut = g->camera[0].cut;
    fly(g, N2O_ACT_ZOOM_IN, 0, 60);
    CHECK(g->camera[0].dist_target == 256 && g->camera_mode == N2O_CAMERA_COCKPIT && (g->objects[0].flags & N2O_F_HIDDEN));
    CHECK(g->centre_y == 180 && g->camera[0].cut != cut);
    fly(g, N2O_ACT_ZOOM_OUT, 0, 1);
    CHECK(g->camera[0].dist_target == 512 && g->camera_mode == N2O_CAMERA_CHASE && !(g->objects[0].flags & N2O_F_HIDDEN));
    fly(g, N2O_ACT_ZOOM_OUT, 0, 300);
    CHECK(g->camera[0].dist_target == 1808);
    g->player[0].auto_zoom = 1;
    g->player[0].zoom_target = 1000;
    fly(g, 0, 0, 200);
    CHECK(g->camera[0].dist_target >= 1000 - 16 && g->camera[0].dist_target <= 1000 + 16);
}

static void firing(void)
{
    n2o_game *g = start();
    n2o_player *p = &g->player[0];
    int shots = 0;
    for (int i = 0; i < 39; i++) {                                              /* pressed, then every 19 steps */
        fly(g, N2O_ACT_LASER, i ? 0 : N2O_ACT_LASER, 1);
        for (int k = 0; k < g->event_count; k++)
            shots += g->events[k].kind == N2O_EV_SOUND && g->events[k].a == N2O_SND_LASER;
    }
    CHECK(shots == 3);
    /* A special weapon pressed too early goes off as soon as it can, if the button is still held; one held is not repeated. */
    n2o_weapon_give(g, 0, N2O_W_CHAIN, 10);
    fly(g, N2O_ACT_SPECIAL, N2O_ACT_SPECIAL, 40);
    CHECK(p->ammo == 9);
    fly(g, 0, 0, 1);
    fly(g, N2O_ACT_SPECIAL, N2O_ACT_SPECIAL, 1);
    fly(g, 0, 0, 1);
    fly(g, N2O_ACT_SPECIAL, N2O_ACT_SPECIAL, 40);
    CHECK(p->ammo == 7);
    fly(g, 0, 0, 1);
    fly(g, N2O_ACT_SPECIAL, N2O_ACT_SPECIAL, 1);
    fly(g, N2O_ACT_SPECIAL, 0, 0);
    fly(g, 0, 0, 1);
    fly(g, N2O_ACT_SPECIAL, N2O_ACT_SPECIAL, 1);                                /* let go before the time: forgotten */
    fly(g, 0, 0, 40);
    CHECK(p->ammo == 6);
    n2o_stock_add(g, 0, 1, 3);
    fly(g, N2O_ACT_FIREWALL, N2O_ACT_FIREWALL, 170);                            /* a held firewall button repeats */
    CHECK(p->firewalls == 0);
    fly(g, N2O_ACT_SHIELD, N2O_ACT_SHIELD, 1);
    CHECK(p->shield_time == 4500 && (g->objects[0].flags & N2O_F_SHIELDED) && p->shields == 0);
    fly(g, 0, 0, 899);
    CHECK(p->shield_time == 5);
    fly(g, 0, 0, 1);
    CHECK(p->shield_time == 0 && !(g->objects[0].flags & N2O_F_SHIELDED));
}

static void hurt(void)
{
    n2o_game *g = start();
    n2o_player *p = &g->player[0];
    n2o_object *o = &g->objects[0], *beetle = &g->objects[40];
    g->stage = 1;
    fly(g, 0, 0, 5);
    *beetle = (n2o_object){ .type = N2O_T_BEETLE_RED, .flags = 0x83B, .z = o->z + 200, .lane = o->lane };
    CHECK(tested_ship_touch(g, 0, beetle) == N2O_DIRECT && tested_ship_touch(g, 1, beetle) == N2O_MISS);
    p->jump = 500;
    CHECK(tested_ship_touch(g, 0, beetle) == N2O_GRAZE);
    p->jump = 0;
    beetle->lane = (uint16_t)((o->lane + g->ship_width + 20) & 4095);
    CHECK(tested_ship_touch(g, 0, beetle) == N2O_GRAZE);
    tested_ship_grazed(g, 0, beetle);
    CHECK(p->camera_kick == -100);

    const int32_t camera = n2o_wrap(g, o->z - g->camera[0].dist);
    p->shield_time = 100;
    tested_ship_hit(g, 0, beetle);
    CHECK(g->tally[0].lives == 3 && !o->timer);
    p->shield_time = 0;
    n2o_events_clear(g);
    tested_ship_hit(g, 0, beetle);
    CHECK(g->tally[0].lives == 2 && o->timer == 25 && p->shield_time == 750 && (o->flags & N2O_F_CRASHED));
    CHECK(n2o_wrap(g, o->z - g->camera[0].dist) == camera);                     /* the view does not jump */
    CHECK(tested_ship_touch(g, 0, beetle) == N2O_MISS);
    fly(g, 0, 0, 24);
    CHECK(o->flags & N2O_F_CRASHED);
    fly(g, 0, 0, 1);
    CHECK(!(o->flags & N2O_F_CRASHED) && p->crash_lag == 25 * 70);
    fly(g, 0, 0, 149);
    CHECK((o->flags & N2O_F_SHIELDED) && !p->crash_lag);
    fly(g, 0, 0, 1);
    CHECK(!(o->flags & N2O_F_SHIELDED));
    g->tally[0].lives = 1;
    tested_ship_hit(g, 0, NULL);
    CHECK(o->flags == 0);                                                       /* out of play */
    const int32_t z = p->z;
    fly(g, 0, 0, 3);
    CHECK(p->z == z);
    g = start();                                                                /* just past the seam: see move_along() */
    g->player[0].z = g->objects[0].z = 2400;
    fly(g, 0, 0, 1);
    const int32_t seen_from = g->camera[0].z;
    tested_ship_hit(g, 0, NULL);
    CHECK(g->objects[0].z > g->tube_length - 100);
    fly(g, 0, 0, 1);
    CHECK(g->camera[0].z >= 0 && g->camera[0].z < g->tube_length && abs(n2o_gap(g, seen_from, g->camera[0].z)) < 300);
    g = start();                                                                /* a bonus stage only ends */
    g->bonus = 1;
    tested_ship_hit(g, 0, NULL);
    CHECK(!o->timer && g->shake == 0);
}

/* Where the renderer's eye sees a ship must be where the whole-number projection puts it. */
static void check_eye(const n2o_game *g, int view, int who, float centre_x, float centre_y)
{
    const n2o_camera *c = &g->camera[view];
    const n2o_frame f = n2o_path_at(g, (float)c->z);
    const n2o_vec3 at = n2o_add(n2o_add(f.pos, n2o_scale(f.right, c->eye[0])), n2o_add(n2o_scale(f.up, c->eye[1]), n2o_scale(f.fwd, c->eye[2])));
    const n2o_vec3 right = n2o_add(n2o_scale(f.right, cosf(c->turn)), n2o_scale(f.up, sinf(c->turn))), level = n2o_cross(f.fwd, right);
    const n2o_vec3 fwd = n2o_sub(n2o_scale(f.fwd, cosf(c->pitch)), n2o_scale(level, sinf(c->pitch)));
    const n2o_vec3 up = n2o_add(n2o_scale(level, cosf(c->pitch)), n2o_scale(f.fwd, sinf(c->pitch)));
    const n2o_vec3 ship = n2o_sub(n2o_place_at(g, (float)g->objects[who].z, (float)(g->objects[who].lane & 4095), 100.0f).pos, at);
    const float scale = 320.0f / n2o_dot(ship, fwd);
    const float x = centre_x + scale * n2o_dot(ship, right), y = centre_y - scale * n2o_dot(ship, up);
    const n2o_player *p = &g->player[who];
    if (fabsf(x - (float)p->screen_x) > 3.0f || fabsf(y - (float)p->screen_y) > 3.0f) {
        printf("FAILED view %d ship %d: seen at %d %d, by the eye at %d %d\n", view, who, p->screen_x, p->screen_y, (int)x, (int)y);
        n2o_failures++;
    }
}

static void eye(void)
{
    static const n2o_input none;
    enum { CHASE, TITLE, SHARED_ONE, SHARED_TWO, SPLIT, COCKPIT, MODES };
    for (int mode = 0; mode < MODES; mode++) {
        n2o_game *g = start();
        const bool two = mode == SHARED_TWO || mode == SPLIT;
        g->players = mode == SPLIT ? N2O_TWO_SPLIT : mode >= SHARED_ONE && mode <= SHARED_TWO ? N2O_TWO_SHARED : N2O_ONE_PLAYER;
        g->split = mode == SPLIT;
        g->speed_split[0] = g->speed_split[1] = 70;
        g->autopilot = mode == TITLE;
        tested_ships_reset(g, two ? 3 : 1);
        n2o_camera_reset(g);
        if (mode == SHARED_TWO)
            g->player[1].lane = 700;
        const n2o_input in = { .held = mode == COCKPIT ? N2O_ACT_ZOOM_IN : 0 };
        for (int i = 0; i < 300; i++) {
            tested_ship_step(g, 0, &in);
            tested_ship_step(g, 1, &none);
            n2o_camera_step(g, 0);
            n2o_camera_step(g, 1);
        }
        if (mode == SPLIT) {
            check_eye(g, 0, 0, 128.0f, 120.0f);
            check_eye(g, 1, 1, 384.0f, 120.0f);
        } else if (mode == COCKPIT) {       /* no ship to see: the eye is a little behind its place, off the wall, level with it */
            const n2o_camera *c = &g->camera[0];
            CHECK(g->camera_mode == N2O_CAMERA_COCKPIT && c->dist == 256 && fabsf(c->eye[2] + 224.0f) < 160.0f);
            const float out = sqrtf(c->eye[0] * c->eye[0] + c->eye[1] * c->eye[1]);
            CHECK(out > 500.0f && out < 720.0f);
        } else {
            check_eye(g, 0, 0, 184.0f, (float)g->centre_y);
            if (two)
                check_eye(g, 0, 1, 184.0f, (float)g->centre_y);
        }
        if (mode == CHASE)
            CHECK(g->player[0].screen_y > 160 && g->player[0].screen_y < 180);  /* the ship is kept near line 170 */
    }
}

int main(void)
{
    flying();
    zooming();
    firing();
    hurt();
    eye();
    printf("%s  plain tests\n", n2o_failures ? "FAIL" : "ok  ");
    if (n2o_diff_available())
        against_the_original();
    else
        printf("SKIP  comparison with the original: no disc (disc/n2o.cue)\n");
    printf("%s: ship, %d failed\n", n2o_failures ? "FAIL" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
