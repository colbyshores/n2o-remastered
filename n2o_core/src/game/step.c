/* Module 5: one step of the game, in the original's order, and the way from level to level. */
#include "n2o/game/camera.h"
#include "n2o/game/enemy.h"
#include "n2o/game/lane.h"
#include "n2o/game/weapon.h"
#include "rules_local.h"

#include <string.h>

/* ---------------------------------------------------------------- objects, 80033690 */

/* What the original gathers while it goes through the slots. */
typedef struct {
    int alive;                              /* insects, hatching eggs, larvae */
    bool more;                              /* waiting eggs and coins keep the level going without being counted */
    uint32_t clock;                         /* the wave clock of this step */
} wave;

enum { WARNING_FIRST = 720, WARNING_SHOWN = 0x4000, WARNING_LAST = 0x42D0 };

/* The boss's egg has the tube to itself: when all others are dead it waits 144 steps, warns, and waits 144 more. */
static bool boss_may_hatch(n2o_game *g)
{
    if (g->alive >= 2)
        return false;
    if (g->boss_warning & WARNING_SHOWN) {
        if (g->boss_warning >= WARNING_LAST)
            return true;
        g->boss_warning += 5;
    } else if (g->boss_warning < WARNING_FIRST) {
        g->boss_warning += 5;
    } else {
        for (int column = 0; column < 16; column += 4)      /* all round the wall, in white */
            n2o_emit_stripe(g, column * 256, 0x1A, N2O_BOTH);
        n2o_emit_sound(g, N2O_SND_BOSS_WARNING, N2O_HOW_PLAIN, N2O_BOTH);
        n2o_popup_boss(g);
        g->boss_warning = WARNING_SHOWN;
    }
    return false;
}

/* An egg hatches at its time if there is room. While it has to wait it holds the clock back, so eggs never bunch up. */
static void egg_waits(n2o_game *g, n2o_object *o, wave *w)
{
    o->sub += 3;
    o->model = w->clock & 4 ? 3 : 0x14;
    w->more = true;
    if (o->state >= w->clock)
        return;
    const bool room = (uint32_t)g->alive <= g->max_enemies;
    const bool boss = !g->boss_countdown && g->allow_boss;
    if (!room || (boss && !boss_may_hatch(g))) {
        w->clock -= 3;
        return;
    }
    o->type = N2O_T_EGG_OPENING;
    o->model = 0x15;
    o->state = 5;
    g->alive++;                             /* the next egg in line sees it at once */
}

static void egg_opens(n2o_game *g, n2o_object *o)
{
    if (--o->state)
        return;
    o->type = N2O_T_EGG_HATCHING;
    o->model = 0x16;
    o->state = 30;
    o->timer = 0x10;
    o->flags = 0x210;
    n2o_emit_sound_at(g, N2O_SND_HATCH, N2O_HOW_AT_NEAR_WIDE, o);
}

/* An egg too far away to be seen hatches at once, just out of sight, and a stripe down its lane announces it. */
static void egg_comes_near(n2o_game *g, n2o_object *o)
{
    if (g->split) {
        o->state = 1;
        if (o->view & (N2O_BEHIND1 | N2O_BEHIND2))
            return;
        o->z = n2o_spawn_ahead(g, g->spawn_turn & 2);
        g->spawn_turn += 2;
        const int who = g->spawn_view == 0 ? 0 : g->spawn_view == 1 ? 1 : N2O_BOTH;
        n2o_emit_stripe(g, o->lane, o->type, who);
    } else {
        if (n2o_ahead(g, g->camera[0].z, o->z) <= 26 * N2O_SEGMENT)
            return;
        o->z = n2o_wrap(g, g->camera[0].z + 32 * N2O_SEGMENT);
        o->state = 1;
        n2o_emit_stripe(g, o->lane, o->type, N2O_BOTH);
    }
    n2o_object_jumped(o);
}

static void egg_hatches(n2o_game *g, n2o_object *o)
{
    egg_comes_near(g, o);
    o->state--;
    o->timer += 2;
    if (!o->state)
        n2o_enemy_spawn(g, o);
}

static void object_step(n2o_game *g, n2o_object *o, wave *w, const n2o_input in[2])
{
    switch (o->type) {
    case N2O_T_SHIP1: n2o_ship_step(g, 0, &in[0]); return;
    case N2O_T_SHIP2: {
        const int first = g->event_count;
        n2o_ship_step(g, 1, &in[1]);
        *n2o_ship2_events(g) = first << 16 | g->event_count;
        return;
    }
    case N2O_T_COIN:
        w->more = true;
        n2o_coin_step(g, o);
        return;
    case N2O_T_CRATE: n2o_crate_step(g, o); return;
    case N2O_T_SPINNER: o->state += 10; return;
    case N2O_T_DRILL: o->state += 25; return;
    case N2O_T_EGG: egg_waits(g, o, w); return;
    case N2O_T_EGG_OPENING:
        w->alive++;
        egg_opens(g, o);
        return;
    case N2O_T_EGG_HATCHING:
        w->alive++;
        egg_hatches(g, o);
        return;
    case N2O_T_ANT:                         /* only every other one counts, but each keeps the level going */
        w->more = true;
        w->alive += n2o_enemy_step(g, o);
        return;
    default:
        if (!n2o_shot_step(g, o) && n2o_enemy_step(g, o))
            w->alive++;
    }
}

/* From stage 6 on, once their time has come: 26 rings ahead in the lane of a ship, the two by turns. */
static void drills(n2o_game *g)
{
    if (g->drill_timer) {
        g->drill_timer--;
        return;
    }
    if (!g->allow_drills)
        return;
    n2o_object *o = n2o_object_new(g, N2O_POOL_ENEMY);
    if (!o)
        return;
    g->drill_turn = (uint16_t)(g->drill_turn + 1);
    int who = g->drill_turn & 1;
    if (!n2o_object_active(&g->objects[who]))
        who = !who;
    o->type = N2O_T_DRILL;
    o->model = 0x7D;
    o->boss = 0;
    o->flags = 0x83B;
    o->state = 0;
    o->lane = g->objects[who].lane;
    o->z = g->split ? n2o_spawn_ahead(g, who ? 1 : 2) : n2o_wrap(g, g->camera[0].z + 26 * N2O_SEGMENT);
    g->drills_on = 1;
    g->drill_timer = g->drill_gap;
    if (g->drill_gap - 10 > 60)
        g->drill_gap -= 10;
}

void n2o_objects_step(n2o_game *g, const n2o_input in[2])
{
    wave w = { 0, false, (uint32_t)g->wave_clock + 2 };
    n2o_level_animate(g);
    g->ticks++;
    g->caterpillars = 0;
    g->larvae = 0;
    for (int i = 0; i < N2O_OBJECTS; i++)
        if (n2o_object_active(&g->objects[i]))
            object_step(g, &g->objects[i], &w, in);
    g->wave_clock = (int32_t)w.clock;
    if (w.alive || w.more)
        g->alive = (int16_t)(w.alive + 1);
    else                                    /* 0 would end the level, but not when the game is over anyway */
        g->alive = g->pause_flags & N2O_PAUSE_GAME_OVER;
    drills(g);
}

/* ---------------------------------------------------------------- speed and the end of a level, 8003F758 */

static int32_t toward(int32_t from, int32_t to, int32_t by)
{
    return from < to ? (to - from < by ? to : from + by) : (from - to < by ? to : from - by);
}

/* 8003F6EC: twice as fast, because that screen shows half as many frames; no view outruns the common speed. */
static void split_speeds(n2o_game *g, int32_t speed)
{
    g->speed = toward(speed, g->speed_target, 2);
    for (int i = 0; i < 2; i++) {
        const int32_t v = toward(g->speed_split[i], g->speed_target_split[i], 2);
        g->speed_split[i] = v > speed ? speed : v;
    }
}

static void level_end(n2o_game *g, int32_t speed)
{
    if (g->alive)
        return;
    if (g->speed_target)
        g->speed_target = g->speed_target_split[0] = g->speed_target_split[1] = 0;
    if (speed)
        return;
    if (g->autopilot) {                     /* behind the title the same level starts again, always at normal */
        const int32_t difficulty = g->difficulty;
        g->difficulty = N2O_NORMAL;
        n2o_level_reset(g);
        g->difficulty = difficulty;
    } else {
        g->state = N2O_STATE_FADE;
        g->next_state = N2O_STATE_BETWEEN;
    }
}

void n2o_speeds_step(n2o_game *g)
{
    if (g->split && !g->bonus)
        split_speeds(g, g->speed);
    else
        g->speed = toward(g->speed, g->speed_target, 1);
}

void n2o_level_step(n2o_game *g, const n2o_input in[2])
{
    n2o_objects_step(g, in);
    g->play_steps++;
    const int32_t speed = g->speed;
    n2o_speeds_step(g);
    if (g->bonus) {
        g->alive = 1;                       /* only contact ends a bonus stage */
        n2o_bonus_step(g);
        return;
    }
    level_end(g, speed);
}

/* ---------------------------------------------------------------- a step */

/* What the original did while it drew: cameras, then contact, shooting and recycling, one view after the other. */
static void views(n2o_game *g)
{
    if (g->flash)
        g->flash--;
    for (int view = 0; view < (g->split ? 2 : 1); view++) {
        n2o_camera_step(g, view);
        n2o_view_rules(g, view);
    }
}

/* The computer's buttons go over the player's. They count as pressed in every step, as in the original. */
static void attract(n2o_game *g, n2o_input in[2])
{
    const uint16_t own = N2O_ACT_LASER | N2O_ACT_JUMP | N2O_ACT_BRAKE | N2O_ACT_LEFT | N2O_ACT_RIGHT;
    const int who = g->camera_mode == N2O_CAMERA_SHARED ? 1 : 0;
    if (g->state == N2O_STATE_TITLE)
        memset(in, 0, 2 * sizeof in[0]);
    if (!n2o_object_active(&g->objects[who]))
        return;
    const uint16_t act = n2o_pilot(g, who);
    in[who].steer = 0;
    in[who].held = (uint16_t)((in[who].held & ~own) | act);
    in[who].pressed = (uint16_t)((in[who].pressed & ~own) | act);
}

/* 8002AA54: 200 steps of an empty tube, then the fade. */
static void game_over(n2o_game *g)
{
    if (!(g->pause_flags & N2O_PAUSE_GAME_OVER) || g->over_time <= 0 || --g->over_time)
        return;
    if (g->state != N2O_STATE_FADE) {
        g->state = N2O_STATE_FADE;
        g->next_state = N2O_STATE_BETWEEN;
    }
}

static void play(n2o_game *g, const n2o_input in[2])
{
    n2o_input now[2] = { in[0], in[1] };
    game_over(g);
    if (g->state == N2O_STATE_TITLE || g->attract)
        attract(g, now);
    n2o_level_step(g, now);
    views(g);
    n2o_help_step(g);
}

/* 800440DC: the ship comes out of the tunnel at a steady 70. The tube is alive already, unless a help popup is shown: the
 * flight goes on behind it, but nothing else, and play then begins paused. */
static void fly_in(n2o_game *g, const n2o_input in[2])
{
    enum { DISTANCE = 1280, BEGINS = 400 };
    if (!(g->pause_flags & N2O_PAUSE_HELP)) {
        g->clock++;
        n2o_level_step(g, in);
    }
    const int32_t before = g->entry;
    g->entry += 5;
    g->speed = g->speed_target = N2O_SPEED_MIN;
    for (int i = 0; i < 2; i++) {
        g->speed_split[i] = g->speed_target_split[i] = N2O_SPEED_MIN;
        g->camera[i].dist = DISTANCE;
        g->player[i].z = g->objects[i].z = n2o_wrap(g, N2O_SPEED_MIN * ((g->entry - 1) / 5));
    }
    views(g);
    if (before >= BEGINS)
        n2o_play_begin(g);
    n2o_help_step(g);
}

/* 80021C9C, state 6: play goes on under a growing white. */
static bool faded(n2o_game *g)
{
    n2o_fall_step(g);
    if (g->fade + 2 < 128) {
        g->fade = (uint8_t)(g->fade + 2);
        return false;
    }
    g->fade = 0;
    g->state = g->next_state;
    if (!g->bonus)                          /* 80065090: the next level starts with this distance */
        for (int i = 0; i < 2; i++)
            if (i == 0 ? g->players != N2O_TWO_SHARED : g->players == N2O_TWO_SPLIT)
                g->player[i].zoom_target = (uint16_t)g->camera[i].dist_target;
    return true;
}

void n2o_step(n2o_game *g, const n2o_input in[2])
{
    n2o_events_clear(g);
    *n2o_ship2_events(g) = 0;
    const bool flying_in = g->state == N2O_STATE_MENU && g->entry;
    if (flying_in && (g->pause_flags & N2O_PAUSE_FROZEN & ~N2O_PAUSE_HELP) == 0) {
        fly_in(g, in);
        return;
    }
    if (g->pause_flags & N2O_PAUSE_FROZEN)
        return;
    g->clock++;
    switch (g->state) {
    case N2O_STATE_MENU: break;
    case N2O_STATE_BETWEEN: n2o_fall_step(g); break;
    case N2O_STATE_FADE:
        if (!faded(g))
            play(g, in);
        break;
    default: play(g, in);
    }
}

/* ---------------------------------------------------------------- from level to level */

/* 80060208 */
void n2o_play_begin(n2o_game *g)
{
    g->boss_health = g->boss_damage = g->boss_active = 0;
    n2o_wave_reset(g);
    g->boss_warning = 0;
    g->entry = 0;
    g->state = N2O_STATE_PLAY;
    g->autopilot = 0;
    if (g->help_code == -2)
        g->help_code = 0x1400;              /* ten steps without help */
    if (g->players == N2O_ONE_PLAYER && g->options.tutorial == 2)
        g->attract = 2;
    n2o_popup_level(g);
}

static int flying(const n2o_game *g)
{
    if (g->bonus)
        return g->bonus;
    return (g->tally[0].lives ? 1 : 0) | (g->players != N2O_ONE_PLAYER && g->tally[1].lives ? 2 : 0);
}

/* 80060484, the start of a level, and the entry the menus gave it. */
bool n2o_play_next(n2o_game *g, int stage, int bonus)
{
    if (!n2o_level_load(g, stage, bonus, (n2o_difficulty)g->difficulty))
        return false;
    g->split = g->players == N2O_TWO_SPLIT && !bonus;
    g->max_enemies = g->players == N2O_TWO_SPLIT || (g->difficulty & 3) == N2O_HARD ? 6
                   : g->players == N2O_ONE_PLAYER && (g->difficulty & 3) == N2O_EASY && stage < 4 ? 3 : 4;
    n2o_level_reset(g);
    g->life_flash[0] = g->life_flash[1] = 0;
    g->lead = 0;
    g->flash = 0;
    g->boss_health = g->boss_damage = g->boss_active = 0;
    if (!bonus)
        memset(g->insects, 0, sizeof g->insects);
    n2o_ships_place(g);
    n2o_ships_reset(g, flying(g) | N2O_FLY_KEEP);
    if (bonus)                              /* 8006761C, page 16: in the middle of the open tube */
        for (int i = 0; i < 2; i++)
            g->player[i].lane = g->objects[i].lane = (uint16_t)((g->range_min + g->range_max) >> 1);
    n2o_camera_reset(g);
    for (int i = 0; i < 2; i++)             /* flies back to the distance chosen in the last level */
        if (i == 0 ? g->players != N2O_TWO_SHARED : g->players == N2O_TWO_SPLIT)
            if (!bonus || g->player[i].zoom_target != 256)
                g->player[i].auto_zoom = 1;
    g->alive = 1;
    g->state = N2O_STATE_MENU;
    g->next_state = N2O_STATE_PLAY;
    g->fade = 0;
    g->entry = 1;
    g->fall_note = 0;
    g->fall_timer = 0;
    g->over_time = 0;
    g->pause_flags = 0;
    return true;
}

/* 80063C14 and 8003BD24 */
bool n2o_play_start(n2o_game *g, int stage, n2o_players players)
{
    g->players = players;
    g->autopilot = 0;
    g->attract = 0;
    memset(g->mine_kills, 0, sizeof g->mine_kills);
    for (int i = 0; i < 2; i++) {
        n2o_player *p = &g->player[i];
        g->tally[i] = (n2o_tally){ .lives = i && players == N2O_ONE_PLAYER ? 0 : 3, .lives_shown = 1 };
        g->chain_type[i] = g->chain[i] = g->chain_show[i] = 0;
        g->skip_bonus[i] = 5000 * (stage < 30 ? stage : 30);        /* 800909F4 */
        p->cocoon_time[0] = p->cocoon_time[1] = (uint16_t)(g->clock - 420);
        p->cocoon_bonus = p->wasp_bonus = p->ant_bonus = p->caterpillar_bonus = p->web_bonus = 0;
        p->zoom_target = 1280;
        n2o_weapon_reset(g, i);
    }
    n2o_ships_reset(g, 0);
    if (g->help_code == 0)
        g->help_code = 0x2800;              /* twenty steps without help */
    return n2o_play_next(g, stage, 0);
}

n2o_result n2o_play_result(const n2o_game *g)
{
    if (g->state != N2O_STATE_BETWEEN)
        return N2O_GOING;
    if (g->pause_flags & N2O_PAUSE_GAME_OVER)
        return N2O_GAME_OVER;
    return g->bonus ? N2O_BONUS_DONE : N2O_LEVEL_DONE;
}

/* On: after n2o_play_start, the tube behind the title. The computer flies, nothing is scored and nobody dies.
 * Off: back to the menus with nothing flying. */
void n2o_attract_set(n2o_game *g, bool on)
{
    g->entry = 0;
    g->attract = 0;
    g->fade = 0;
    if (on) {
        n2o_wave_reset(g);
        g->state = N2O_STATE_TITLE;
        g->autopilot = 1;
        g->pause_flags = N2O_PAUSE_ATTRACT;
        if (g->help_code != -1)
            g->help_code = -2;
    } else {
        g->state = N2O_STATE_MENU;
        g->autopilot = 0;
        g->pause_flags = 0;
    }
}
