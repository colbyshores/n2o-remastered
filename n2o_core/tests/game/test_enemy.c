/* Module 4: against the original where the disc is, plain tests and a long run of full pools that need nothing. */
#include "diff.h"
#include "n2o/game/enemy.h"
#include "n2o/game/events.h"
#include "n2o/game/lane.h"
#include "n2o/game/rules.h"

#include <stdlib.h>
#include <string.h>

/* Module 5's, as 8003CF7C and 80039E50 do it; its own function wins as soon as it exists. */
__attribute__((weak)) void n2o_population_add(n2o_game *g, int count)
{
    g->population = (uint16_t)(g->population + count);
    g->enemies_left = (uint16_t)(g->enemies_left + count);
}

/* ---------------------------------------------------------------- the original's objects and calls */

enum { OBJECTS = 0x252C, FIRST_FREE = 22, LAST_FREE = 135 };
static const struct { uint8_t at, bytes, to; } k_old[] = {     /* where each field of an object is in both programs */
    { 0x04, 1, offsetof(n2o_object, type) }, { 0x05, 1, offsetof(n2o_object, sub) }, { 0x06, 2, offsetof(n2o_object, flags) },
    { 0x08, 2, offsetof(n2o_object, timer) }, { 0x0A, 2, offsetof(n2o_object, state) }, { 0x0C, 2, offsetof(n2o_object, model) },
    { 0x0E, 1, offsetof(n2o_object, boss) }, { 0x0F, 1, offsetof(n2o_object, health) }, { 0x10, 2, offsetof(n2o_object, a10) },
    { 0x12, 1, offsetof(n2o_object, a12) }, { 0x13, 1, offsetof(n2o_object, view) }, { 0x14, 4, offsetof(n2o_object, z) },
    { 0x18, 2, offsetof(n2o_object, lane) }, { 0x1A, 2, offsetof(n2o_object, link) }
};
static uint32_t old_before(int slot, int at, int bytes) { return n2o_diff_before((uint32_t)(OBJECTS + 32 * slot + at), bytes); }
static uint32_t old_after(int slot, int at, int bytes) { return n2o_diff_after((uint32_t)(OBJECTS + 32 * slot + at), bytes); }
static int old_type(int slot) { return (int)old_after(slot, 4, 1); }
static bool old_active(int slot) { return old_after(slot, 6, 2) & 16; }
static bool old_was_active(int slot) { return old_before(slot, 6, 2) & 16; }

static int complaints;
static void complain(const char *what, int slot, int a, int b)
{
    if (complaints++ < 12)
        printf("    %s: slot %d, %d, original %d\n", what, slot, a, b);
}

/* Takes a field from the original so that it is not compared: only where the port differs on purpose. */
static void take(n2o_game *g, int slot, int k)
{
    const uint32_t v = old_after(slot, k_old[k].at, k_old[k].bytes);
    memcpy((uint8_t *)&g->objects[slot] + k_old[k].to, &v, k_old[k].bytes);
}

static bool taken_event[N2O_EVENTS_MAX];
static bool effect_event(const n2o_game *g, int slot)
{
    /* The opening of a web was stepped once already if its slot came later in the loop. */
    const int moved = old_type(slot) != N2O_T_FX_WEB_OPEN ? 0 : g->speed - 40 < 10 ? 10 : g->speed - 40;
    for (int i = 0; i < g->event_count; i++) {
        const n2o_event *e = &g->events[i];
        const int32_t z = (int32_t)old_after(slot, 0x14, 4);
        if (!taken_event[i] && e->kind == N2O_EV_EFFECT && e->a == old_type(slot) &&
            (e->z == z || n2o_wrap(g, e->z + moved) == z) && e->lane == (old_after(slot, 0x18, 2) & 4095))
            return taken_event[i] = true;
    }
    return false;
}

/* Whether the original had a slot left for an effect, in the part of the pool where it looks for one. */
static bool room_for(int effect)
{
    const int first = effect == N2O_T_FX_WEB_OPEN || effect == N2O_T_FX_LOUSE_DUST ? 32 : 22;
    const int last = effect == N2O_T_FX_SPRAY ? 31 : effect == N2O_T_FX_LOUSE_DUST ? 129 : LAST_FREE;
    for (int i = first; i <= last; i++)
        if (!old_active(i))
            return true;
    return false;
}

/* Every effect object of the original must be an event here, and every event an object unless there was no room. */
static void compare_effects(n2o_game *g)
{
    memset(taken_event, 0, sizeof taken_event);
    for (int i = FIRST_FREE; i < N2O_OBJECTS; i++) {
        if (old_active(i) && n2o_type_is_effect(old_type(i)) && !(old_was_active(i) && (int)old_before(i, 4, 1) == old_type(i))) {
            if (!effect_event(g, i))
                complain("no event for the effect", i, 0, old_type(i));
            if (n2o_object_active(&g->objects[i]))
                complain("an object where the original has an effect", i, g->objects[i].type, old_type(i));
            for (int k = 0; k < (int)(sizeof k_old / sizeof *k_old); k++)
                take(g, i, k);
        }
    }
    for (int i = 0; i < g->event_count; i++) {
        const n2o_event *e = &g->events[i];
        if (e->kind != N2O_EV_EFFECT || taken_event[i] || e->a == N2O_T_FX_FIREFLY_LIGHT)
            continue;
        if (room_for(e->a))
            complain("an effect the original did not show", e->slot, e->a, 0);
        else if (e->a == N2O_T_FX_SPRAY)            /* a wasp counts its shots only when the spray found a slot too */
            g->objects[e->slot].state = (uint16_t)(g->objects[e->slot].state - 0x100);
    }
}

/* A new object: fields the original did not write hold what was in the slot; here they are clear. A cloud adds to such
 * a field, `state`, in the same loop when its slot is still to come. */
static void compare_new(n2o_game *g)
{
    for (int i = FIRST_FREE; i < N2O_OBJECTS; i++) {
        if (old_was_active(i) || !old_active(i))
            continue;
        for (int k = 0; k < (int)(sizeof k_old / sizeof *k_old); k++) {
            uint32_t mine = 0;
            memcpy(&mine, (uint8_t *)&g->objects[i] + k_old[k].to, k_old[k].bytes);
            if (mine == 0 && old_after(i, k_old[k].at, k_old[k].bytes) == old_before(i, k_old[k].at, k_old[k].bytes))
                take(g, i, k);
        }
        if (g->objects[i].type == N2O_T_CLOUD && g->objects[i].timer == 40 &&
            old_after(i, 0x0A, 2) == ((old_before(i, 0x0A, 2) + 40) & 0xFFFF))
            g->objects[i].state = (uint16_t)old_after(i, 0x0A, 2);
    }
}

static int column_of(const n2o_game *g, int lane)
{
    for (int i = 0; i < 17; i++)
        if (g->ring[0].lane[i] >= ((lane - 127) & 4095))
            return i & 15;
    return 0;
}

static bool same_call(const n2o_game *g, const n2o_event *e, const n2o_diff_call *c)
{
    static const int k_how[4] = { N2O_HOW_AT, N2O_HOW_AT_NEAR, N2O_HOW_AT_WIDE, N2O_HOW_AT_NEAR_WIDE };
    const int32_t slot = e->slot == N2O_NO_SLOT ? 0 : n2o_diff_address(g, &g->objects[e->slot]);
    const int how = e->b & N2O_HOW_MASK, sound = (int)(c->arg[1] & 0xFF);
    switch (c->address) {
    case 0x8004DB58: return e->kind == N2O_EV_SOUND && e->a == sound && how == k_how[c->arg[3] & 3] && slot == (int32_t)c->arg[2];
    case 0x8004D72C:
        return e->kind == N2O_EV_SOUND && e->a == sound && how == N2O_HOW_FOLLOW && slot == (int32_t)c->arg[2] &&
               (e->b & N2O_SOUND_SOFT) == (int32_t)(c->arg[1] & 0x200);
    case 0x8004D9D0: return e->kind == N2O_EV_SOUND && e->a == sound && how == N2O_HOW_SHOT && slot == (int32_t)c->arg[2];
    case 0x8004C504: return e->kind == N2O_EV_SOUND && e->a == (int)c->arg[0] && how == N2O_HOW_PLAIN;
    case 0x8004C3DC: return e->kind == N2O_EV_SOUND && e->a == (int)c->arg[0] && how == N2O_HOW_NOTE;
    case 0x8004D2EC: return e->kind == N2O_EV_SOUND_STOP && slot == (int32_t)c->arg[0];
    case 0x800357E4: {
        const int view = c->arg[1] >> 4 & 3, who = view == 2 ? 0 : view == 1 ? 1 : N2O_BOTH;
        const int point = (int)(c->arg[1] & 15);
        return e->kind == N2O_EV_STRIPE && e->a == (int)(c->arg[2] & 0xFF) && e->who == who &&
               (column_of(g, e->lane) == point || e->lane == (g->ring[0].lane[point] & 4095));
    }
    default: return false;
    }
}

/* Sounds and stripes in the order of the original's calls. A dead termite is silent there when no slot is free. */
static void compare_calls(const n2o_game *g, const n2o_diff_case *c)
{
    int next = 0;
    for (int i = 0; i < g->event_count && next < 32; i++) {
        const n2o_event *e = &g->events[i];
        if (e->kind != N2O_EV_SOUND && e->kind != N2O_EV_SOUND_STOP && e->kind != N2O_EV_STRIPE)
            continue;
        if (next < c->calls && same_call(g, e, &c->call[next]))
            next++;
        else if (e->a != N2O_SND_TERMITE_BURST)
            complain("another sound or stripe", e->slot, e->a, next < c->calls ? (int)(c->call[next].address & 0xFFFF) : 0);
    }
    if (next < c->calls)
        complain("a sound or stripe is missing", -1, next, c->calls);
}

static void settle(n2o_game *g, const n2o_diff_case *c)
{
    compare_effects(g);
    compare_new(g);
    compare_calls(g, c);
}

/* ---------------------------------------------------------------- against the original */

/* The object loop of 80033690 without the types of the other modules, except the drill a boss scorpion lays. */
static void object_loop(n2o_game *g)
{
    int alive = 0;
    bool ants = false;
    g->ticks++;
    g->larvae = g->caterpillars = 0;
    for (int i = 2; i < N2O_OBJECTS; i++) {
        n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        if (o->type == N2O_T_DRILL)
            o->state = (uint16_t)(o->state + 25);
        const bool ant = o->type == N2O_T_ANT;
        alive += n2o_enemy_step(g, o);
        ants |= ant;
    }
    g->alive = (int16_t)(alive || ants ? (alive & 127) + 1 : 0);
}

static int32_t step(n2o_game *g, const n2o_diff_case *c)
{
    n2o_events_clear(g);
    n2o_level_animate(g);
    g->spare[4][0] = g->ticks;                      /* the larvae of the step before: enemy.c, larvae() */
    g->spare[4][1] = g->larvae;
    object_loop(g);
    g->wave_clock += 2;
    g->drill_timer--;
    settle(g, c);
    for (int i = FIRST_FREE; i <= LAST_FREE; i++) { /* a butterfly may stand before the tube's start for a step there */
        const int32_t z = (int32_t)old_after(i, 0x14, 4);
        if ((z < 0 || z >= g->tube_length) && g->objects[i].z == n2o_wrap(g, z))
            g->objects[i].z = z;
    }
    return 0;
}

static int32_t spawn(n2o_game *g, const n2o_diff_case *c)
{
    static uint8_t rows[30][16];
    const uint8_t (*disc)[16] = g->data->tables.classes;
    for (uint32_t i = 0; i < 480; i++)
        rows[i / 16][i % 16] = (uint8_t)n2o_diff_before(0x8008EFC0 + i, 1);
    if (c->arg[4] < 0)
        CHECK(memcmp(rows, disc, sizeof rows) == 0);
    g->data->tables.classes = rows;
    n2o_events_clear(g);
    n2o_enemy_spawn(g, n2o_diff_object(g, c->arg[2]));
    g->data->tables.classes = disc;
    settle(g, c);
    return 0;
}

static int32_t ahead(n2o_game *g, const n2o_diff_case *c) { return n2o_spawn_ahead(g, c->arg[1]); }
static int32_t behind(n2o_game *g, const n2o_diff_case *c) { return n2o_spawn_behind(g, c->arg[1]); }
static int32_t split(n2o_game *g, const n2o_diff_case *c) { n2o_caterpillar_split(g, c->arg[1]); return 0; }

/* The window of 80039E50 for one view: 0-24 rings, 25 behind, 26 out of sight, 27 just passed. */
static int window(const n2o_game *g, int view, const n2o_object *o)
{
    const int32_t d = o->z - g->camera[view].next_z + 512, at = d < 0 ? d + g->tube_length : d;
    if (at < 25 * 512)
        return at / 512;
    return at < g->tube_length - 2048 ? 26 : at < g->tube_length - 1024 ? 25 : 27;
}

static bool comes_back(int type)
{
    return (type >= 0x09 && type <= 0x1C) || type == 0x20 || type == 0x22 || type == 0x26 || (type >= 0x2B && type <= 0x2E);
}
static bool ends_behind(int type)
{
    return (type >= 0x05 && type <= 0x07) || type == 0x21 || type == 0x27 || (type >= 0x31 && type <= 0x34);
}

/* 8003A528 after its second view, for the types of this module. */
static void settle_split(n2o_game *g, n2o_object *o)
{
    int v = o->view;
    if (!(v & 12))
        return;
    if ((v & 1) && !g->tally[0].lives)
        v -= 1;
    if ((v & 2) && !g->tally[1].lives)
        v -= 2;
    if (v & 3)
        return;
    if (o->type == N2O_T_TERMITE_DEAD) {
        n2o_object_free(o);
        o->boss = 0;
    } else {
        n2o_enemy_passed(g, o);
    }
}

static void view_split(n2o_game *g, int view)
{
    for (int i = 0; i < N2O_OBJECTS; i++) {
        n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        if (view == 0)
            o->view = 0;
        const int ring = window(g, view, o), type = o->type;
        if (ring < 25) {
            n2o_enemy_seen(g, o, ring);
            o->view |= (uint8_t)(1 << view);
        } else if (ring == 25 && (comes_back(type) || ends_behind(type))) {
            const int how = comes_back(type) ? N2O_RECYCLE : type < 8 || type == N2O_T_ACID ? N2O_SOUND_OFF : 0;
            o->view |= (uint8_t)(4 << view | how);
        } else if (ring == 26 && type == N2O_T_TERMITE_DEAD) {
            o->view |= (uint8_t)(4 << view);
        }
        if (view == 1)
            settle_split(g, o);
    }
}

static void view_single(n2o_game *g)
{
    for (int i = 0; i < N2O_OBJECTS; i++) {
        n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        const int ring = window(g, 0, o);
        if (ring < 25)
            n2o_enemy_seen(g, o, ring);
        else if (ring == 25)
            n2o_enemy_passed(g, o);
        else if (ring == 26 && o->type == N2O_T_TERMITE_DEAD)
            n2o_object_free(o);
    }
}

static int32_t seen_and_drawn(n2o_game *g, const n2o_diff_case *c)
{
    n2o_events_clear(g);
    n2o_enemy_seen(g, &g->objects[c->arg[0]], c->arg[1]);
    settle(g, c);
    return 0;
}

/* In these cases nothing was drawn, so the 12 that drawing adds to a swing is taken off again. */
static int32_t views(n2o_game *g, const n2o_diff_case *c)
{
    n2o_events_clear(g);
    if (c->arg[0]) {
        view_split(g, 0);
        view_split(g, 1);
    } else {
        view_single(g);
    }
    settle(g, c);
    for (int i = FIRST_FREE; i <= LAST_FREE; i++) {
        n2o_object *o = &g->objects[i];
        const int swing = o->flags & 15, by = (int16_t)(o->timer - (int)old_after(i, 8, 2));
        if (n2o_object_active(o) && (swing == 9 || swing == 10) && (by == 12 || by == 24))
            o->timer = (int16_t)(o->timer - by);
    }
    return 0;
}

static void original(void)
{
    const char *not_mine = "spare dazzle[0] dazzle[1] life_flash";
    n2o_diff_run("enemy_step", step, N2O_DIFF_NO_RESULT, not_mine);
    n2o_diff_run("enemy_crowd", step, N2O_DIFF_NO_RESULT, not_mine);
    n2o_diff_run("enemy_spawn", spawn, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("spawn_ahead", ahead, N2O_DIFF_S32, "");
    n2o_diff_run("spawn_behind", behind, N2O_DIFF_S32, "");
    n2o_diff_run("enemy_seen", views, N2O_DIFF_NO_RESULT, not_mine);
    n2o_diff_run("enemy_drawn", seen_and_drawn, N2O_DIFF_NO_RESULT, not_mine);
    n2o_diff_run("caterpillar_split", split, N2O_DIFF_NO_RESULT, "");
    if (complaints)
        printf("FAIL  events and new objects: %d differ\n", complaints);
    n2o_failures += complaints;
}

/* ---------------------------------------------------------------- plain tests */

enum { LAP = 192 * 512 };
static n2o_data plain_data;
static uint8_t plain_classes[30][16];

/* A round tube with one player at z 20000, lane 0, and the camera where it would be. */
static void place_camera(n2o_game *g, int view)
{
    n2o_camera *c = &g->camera[view];
    c->z = n2o_wrap(g, g->objects[view].z - 1280);
    c->next_z = n2o_wrap(g, (c->z / 512 + 1) * 512);
}

static void plain_game(n2o_game *g, uint16_t rng)
{
    static const uint8_t k_order[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 16, 17, 19 };
    if (!plain_data.tables.sine[1024])
        n2o_data_init(&plain_data, NULL);
    for (int stage = 0; stage < 30; stage++)
        for (int i = 0; i < 16; i++)
            plain_classes[stage][i] = k_order[(i + stage) & 15];
    plain_data.tables.classes = plain_classes;
    n2o_game_init(g, &plain_data, rng);
    g->tube_length = LAP;
    g->segments = LAP / 512;
    for (int i = 0; i < 16; i++) {
        g->shape[0][i][0] = (int16_t)(n2o_sin(&plain_data.tables, 256 * i) >> 3);
        g->shape[0][i][1] = (int16_t)(n2o_cos(&plain_data.tables, 256 * i) >> 3);
    }
    g->perimeter = n2o_ring_base(&plain_data.tables, &g->ring[0], g->shape[0]);
    g->speed = g->speed_target = g->speed_target_split[0] = g->speed_target_split[1] = 70;
    g->tally[0].lives = 3;
    for (int who = 0; who < 2; who++) {
        g->objects[who] = (n2o_object){ .type = (uint8_t)(1 + who), .flags = who ? 0 : N2O_F_ACTIVE, .z = 20000 };
        place_camera(g, who);
    }
    g->mushroom_a = g->mushroom_b = g->boss_countdown = 1000;
    g->seed = rng;
}

static n2o_object *put(n2o_game *g, int slot, int type, int flags, int32_t z, int lane)
{
    n2o_object *o = &g->objects[slot];
    *o = (n2o_object){ .type = (uint8_t)type, .flags = (uint16_t)flags, .z = z, .lane = (uint16_t)lane };
    return o;
}

static int count_type(const n2o_game *g, int type)
{
    int n = 0;
    for (int i = 0; i < N2O_OBJECTS; i++)
        n += n2o_object_active(&g->objects[i]) && g->objects[i].type == type;
    return n;
}

static void test_single_steps(void)
{
    static n2o_game g;
    plain_game(&g, 7);
    n2o_object *o = put(&g, 40, N2O_T_ENEMY_SHOT, 0x812, 20, 5);
    CHECK(!n2o_enemy_step(&g, o) && o->z == LAP - 33 && o->timer == 590);
    o = put(&g, 41, N2O_T_COCOON_FALLING, 0x830, 100, 5);
    CHECK(n2o_enemy_step(&g, o) && o->z == 54);
    o = put(&g, 42, N2O_T_BEETLE_YELLOW, 0x83A, 1000, 5);
    for (int i = 0; i < 18; i++)
        n2o_enemy_step(&g, o);
    CHECK(o->z == 1000 && g.rng == 7);              /* it waits, then rolls once */
    n2o_enemy_step(&g, o);
    CHECK(o->z > 1000 && g.rng == n2o_random(7) && (o->state & 0xFF) == 20);
    o = put(&g, 43, N2O_T_MUSHROOM, 0x830, 1000, 5);
    CHECK(!n2o_enemy_step(&g, o) && o->z == 1000);
    o = put(&g, 44, N2O_T_LASER1, 0x11, 1000, 5);
    CHECK(!n2o_enemy_step(&g, o) && o->z == 1000);  /* not this module's */
}

static void test_beetle_colours(void)
{
    static n2o_game g;
    plain_game(&g, 9);
    n2o_object *o = put(&g, 40, N2O_T_BEETLE_YELLOW, 0x83A, LAP - 100, 5);
    const uint8_t serial = o->serial;
    n2o_enemy_passed(&g, o);
    CHECK(o->type == N2O_T_BEETLE_RED && o->z == 36 * 512 - 100 && o->serial != serial);
    CHECK(g.event_count == 1 && g.events[0].kind == N2O_EV_STRIPE && g.events[0].a == N2O_T_BEETLE_YELLOW);
    n2o_enemy_passed(&g, o);
    CHECK(o->type == N2O_T_BEETLE_BLUE);
    n2o_enemy_passed(&g, o);
    CHECK(o->type == N2O_T_BEETLE_BLUE);
}

static void test_colorado_sleeps(void)
{
    static n2o_game g;
    plain_game(&g, 9);
    n2o_object *o = put(&g, 40, N2O_T_COLORADO, 0x830, 20100, 0);
    o->timer = 50;
    n2o_enemy_seen(&g, o, 5);
    n2o_enemy_step(&g, o);
    CHECK(o->type == N2O_T_COLORADO && o->timer == 50);     /* right in front of the ship, yet asleep */
    n2o_enemy_seen(&g, o, 21);
    n2o_enemy_step(&g, o);
    CHECK(!n2o_object_active(o) && count_type(&g, N2O_T_CLOUD) == 2);
}

static void test_blue_beetle_shoots(void)
{
    static n2o_game g;
    plain_game(&g, 6);                              /* 6 & 6 == 6: it may */
    n2o_object *o = put(&g, 40, N2O_T_BEETLE_BLUE, 0x83A, 24000, 100);
    n2o_enemy_seen(&g, o, 10);
    CHECK(count_type(&g, N2O_T_ENEMY_SHOT) == 1 && o->sub == 20);
    g.rng = 6;
    n2o_enemy_seen(&g, o, 10);
    CHECK(count_type(&g, N2O_T_ENEMY_SHOT) == 1 && o->sub == 19);
    o->sub = 0;
    o->lane = 2000;                                 /* far round the wall */
    n2o_enemy_seen(&g, o, 10);
    CHECK(count_type(&g, N2O_T_ENEMY_SHOT) == 1 && g.rng == 6);
}

static void test_widow_weaves(void)
{
    static n2o_game g;
    plain_game(&g, 6);
    n2o_object *o = put(&g, 40, N2O_T_WIDOW, 0x83A, 24000, 100);
    for (int i = 0; i < 300; i++) {
        n2o_enemy_seen(&g, o, 7);
        n2o_enemy_step(&g, o);
    }
    CHECK(count_type(&g, N2O_T_WEB) == 0);          /* too near */
    for (int i = 0; i < 300; i++) {
        n2o_enemy_seen(&g, o, 8);
        n2o_enemy_step(&g, o);
    }
    CHECK(count_type(&g, N2O_T_WEB) == 1);          /* one, until it has been near again */
}

/* A mosquito in the first slot, before all larvae, must still see how many there were a step ago. */
static void test_five_larvae(void)
{
    for (int larvae = 3; larvae < 7; larvae++) {
        static n2o_game g;
        plain_game(&g, 8);                          /* bit 3 set: it may */
        n2o_object *o = put(&g, 32, N2O_T_MOSQUITO, 0x830, 24000, 0);
        for (int i = 0; i < larvae; i++)
            put(&g, 50 + i, N2O_T_LARVA, 0x830, 24000, 2000);
        object_loop(&g);                            /* here it still moves */
        g.rng = 8;
        o->timer = 100;
        o->lane = 0;
        object_loop(&g);
        CHECK(count_type(&g, N2O_T_LARVA) == (larvae < 5 ? larvae + 1 : larvae));
    }
}

static void test_caterpillar_grows(void)
{
    static n2o_game g;
    plain_game(&g, 6);
    memset(plain_classes, N2O_C_CATERPILLAR, sizeof plain_classes);
    n2o_object *head = put(&g, 40, N2O_T_EGG_HATCHING, 0x210, 24000, 100);
    n2o_enemy_spawn(&g, head);
    CHECK(head->type == N2O_T_CATERPILLAR && count_type(&g, N2O_T_CATERPILLAR_BODY) == 5 && g.caterpillar_id == 1);
    for (int i = 0; i < 30; i++) {
        g.caterpillars = 1 + count_type(&g, N2O_T_CATERPILLAR_BODY);
        n2o_enemy_passed(&g, head);
    }
    CHECK(count_type(&g, N2O_T_CATERPILLAR_BODY) == 16);
    const int before = g.population;
    n2o_caterpillar_split(&g, head->state);
    CHECK(count_type(&g, N2O_T_CATERPILLAR_LOOSE) == 17 && g.population == before + 16);
}

static void test_spawn_without_room(void)
{
    static n2o_game g;
    plain_game(&g, 6);
    memset(plain_classes, N2O_C_ANTS, sizeof plain_classes);
    for (int i = 2; i < N2O_OBJECTS; i++)
        put(&g, i, N2O_T_MUSHROOM, 0x830, 1000, 0);
    g.eggs_left = 5;
    n2o_enemy_spawn(&g, &g.objects[40]);
    CHECK(count_type(&g, N2O_T_ANT) == 1 && g.eggs_left == 4);
    g.boss_countdown = 0;
    g.allow_boss = 1;
    n2o_enemy_spawn(&g, &g.objects[41]);
    CHECK(g.boss_active && g.boss_health == 10 && g.objects[41].boss == 1);
}

static void test_lane_clear_of_lasers(void)
{
    static n2o_game g;
    plain_game(&g, 6);
    for (int i = 0; i < 6; i++)                     /* columns 0-29 of 32 are taken */
        put(&g, 2 + i, N2O_T_LASER1, 0x11, 1000, 128 * (2 + 5 * i));
    for (int i = 0; i < 200; i++) {
        n2o_object *o = put(&g, 40, N2O_T_FLY, 0x830, 1000, 0);
        n2o_enemy_passed(&g, o);
        const int column = ((o->lane + 64) >> 7) & 31;
        CHECK(column == 30 || column == 31);
    }
}

/* ---------------------------------------------------------------- a long run */

static bool met[N2O_T_COUNT];                       /* types that turned up in any run, and the fullest pool */
static int fullest;
typedef struct { uint32_t age[N2O_OBJECTS]; uint8_t type[N2O_OBJECTS]; uint16_t player_rng; } run;
static int chance(run *r, int one_in) { r->player_rng = n2o_random(r->player_rng); return (r->player_rng >> 4) % one_in == 0; }

/* What n2o_kill does to the state this module relies on, without the points. */
static void kill(n2o_game *g, n2o_object *o)
{
    if (o->type == N2O_T_MINE)
        g->mines--;
    if (o->type == N2O_T_CATERPILLAR)
        n2o_caterpillar_split(g, o->state);
    const int slot = n2o_object_slot(g, o);
    const bool leader = o->type == N2O_T_ANT && o->link == 0;
    n2o_object_free(o);
    n2o_object *next = NULL;
    for (int i = 32; leader && i < 136; i++) {
        n2o_object *a = &g->objects[i];
        if (!n2o_object_active(a) || a->type != N2O_T_ANT || a->link != 32 * slot)
            continue;
        if (!next) {
            next = a;
            a->timer &= 0xFF;
        }
        a->link = (uint16_t)(a == next ? 0 : 32 * n2o_object_slot(g, next));
    }
}

static bool stays_for_ever(int type)
{
    return type == N2O_T_MINE || type == N2O_T_MUSHROOM || type <= N2O_T_SHIP2;
}
static bool is_insect(int type) { return comes_back(type) || type == N2O_T_BUTTERFLY_FLYING || type == N2O_T_FIREFLY_FLYING; }

/* Nothing impossible in any slot, and the counts agree with the pool. */
static bool sound_state(const n2o_game *g, const run *r)
{
    int mines = 0, taken = 0;
    for (int i = 0; i < N2O_OBJECTS; i++) {
        const n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        mines += o->type == N2O_T_MINE;
        if (o->type >= N2O_T_COUNT)
            return false;
        met[o->type] = true;
        fullest += ++taken > fullest;
        const bool follower = o->type == N2O_T_ANT && o->link;
        if (o->z < 0 || o->z >= g->tube_length || o->type == 0 || n2o_type_is_effect(o->type) ||
            (follower && (o->link % 32 || o->link < 32 * 32 || o->link > 32 * 135)) ||
            (!is_insect(o->type) && !stays_for_ever(o->type) && r->age[i] > 8000)) {
            printf("    slot %d: type %02X, z %d, link %d, age %u\n", i, o->type, o->z, o->link, r->age[i]);
            return false;
        }
    }
    for (int i = 0; i < g->event_count; i++) {
        const n2o_event *e = &g->events[i];
        if (e->lane > 4095 || (e->slot != N2O_NO_SLOT && e->slot >= N2O_OBJECTS) || (e->kind == N2O_EV_EFFECT && !n2o_type_is_effect(e->a)))
            return false;
    }
    return mines == g->mines && mines <= 50 && g->caterpillars <= 104 && g->larvae <= count_type(g, N2O_T_LARVA) + 1;
}

/* The ships fly on, turn a little, and the cameras follow. */
static void fly(n2o_game *g, run *r)
{
    for (int who = 0; who < 2; who++) {
        n2o_object *ship = &g->objects[who];
        ship->z = n2o_wrap(g, ship->z + g->speed);
        ship->lane = (uint16_t)((ship->lane + (chance(r, 2) ? 40 : 4096 - 40)) & 4095);
        place_camera(g, who);
    }
}

static int mosquitoes_from_larvae(const n2o_game *g, const uint8_t *before)
{
    int n = 0;
    for (int i = 32; i < 136; i++)
        n += before[i] == N2O_T_LARVA && g->objects[i].type == N2O_T_MOSQUITO;
    return n;
}

static bool one_step(n2o_game *g, run *r, int spawns, int kills)
{
    n2o_events_clear(g);
    int32_t was[N2O_OBJECTS];
    uint8_t serial[N2O_OBJECTS], before[N2O_OBJECTS] = { 0 };
    for (int i = 0; i < spawns; i++) {
        n2o_object *egg = n2o_object_new(g, N2O_POOL_EGG);
        if (!egg)
            break;
        put(g, n2o_object_slot(g, egg), N2O_T_EGG_HATCHING, 0x210, n2o_spawn_ahead(g, g->spawn_turn & 2), n2o_rand(g) & 4095);
        g->spawn_turn += 2;
        n2o_enemy_spawn(g, egg);
    }
    for (int i = 0; i < N2O_OBJECTS; i++) {
        was[i] = g->objects[i].z;
        serial[i] = g->objects[i].serial;
    }
    fly(g, r);
    object_loop(g);
    for (int i = 32; i < 136; i++)
        if (n2o_object_active(&g->objects[i]))
            before[i] = g->objects[i].type;
    const int population = g->population;
    if (g->split) {
        view_split(g, 0);
        view_split(g, 1);
    } else {
        view_single(g);
    }
    const bool counted = g->population == population + mosquitoes_from_larvae(g, before);
    bool smooth = true;
    for (int i = 0; i < N2O_OBJECTS; i++) {         /* what moved far must say so, or the renderer would draw the way */
        const n2o_object *o = &g->objects[i];
        const bool same = o->type == r->type[i] && n2o_object_active(o);
        r->age[i] = same ? r->age[i] + 1 : 0;
        r->type[i] = n2o_object_active(o) ? o->type : 0;
        if (n2o_object_active(o) && o->serial == serial[i] && abs(n2o_gap(g, was[i], o->z)) > 512)
            smooth = false;
    }
    for (int i = 0; i < kills; i++) {
        n2o_object *o = &g->objects[32 + r->player_rng % 104];
        if (n2o_object_active(o) && chance(r, 3))
            kill(g, o);
    }
    if (!counted || !smooth)
        printf("    counted %d, smooth %d\n", counted, smooth);
    return counted && smooth && sound_state(g, r);
}

/* Fills the pool, shoots it empty again, and then lets what is left drain away. */
static void soak(int seed, int steps, n2o_game *g)
{
    static run r;
    memset(&r, 0, sizeof r);
    r.player_rng = (uint16_t)seed;
    plain_game(g, (uint16_t)(seed * 77));
    g->stage = seed % 30;
    g->players = seed % 3;
    g->split = g->players == 2;
    g->objects[1].flags = g->players ? N2O_F_ACTIVE : 0;
    g->tally[1].lives = g->players ? 3 : 0;
    g->allow_boss = 1;
    g->boss_countdown = 20;
    g->speed = g->speed_target = 70 + seed % 59;
    for (int i = 0; i < steps; i++) {
        const bool rush = i / 1000 % 2 == 0;
        if (!one_step(g, &r, chance(&r, rush ? 5 : 40), rush ? 0 : 4)) {
            printf("    soak %d, step %d\n", seed, i);
            CHECK(!"soak");
            return;
        }
    }
    for (int i = 0; i < 6000; i++) {
        for (int k = 32; k < 136; k++)
            if (n2o_object_active(&g->objects[k]) && (is_insect(g->objects[k].type) || g->objects[k].type == N2O_T_MINE))
                kill(g, &g->objects[k]);
        if (!one_step(g, &r, 0, 0)) {
            CHECK(!"drain");
            return;
        }
    }
    int left = 0;
    for (int i = 22; i < N2O_OBJECTS; i++)
        left += n2o_object_active(&g->objects[i]) && g->objects[i].type != N2O_T_MUSHROOM;
    CHECK(left == 0 && g->mines == 0);              /* no slot leaked */
}

static void test_soak(void)
{
    static n2o_game a, b;
    for (int seed = 1; seed <= 12; seed++)
        soak(seed, 6000, &a);
    soak(5, 3000, &a);
    soak(5, 3000, &b);
    CHECK(memcmp(&a, &b, sizeof a) == 0);           /* nothing outside the game was used */
    static const uint8_t k_all[] = { 0x05, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x16,
                                     0x17, 0x18, 0x19, 0x1B, 0x1C, 0x20, 0x21, 0x23, 0x26, 0x27, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x32,
                                     0x34, 0x37 };
    for (int i = 0; i < (int)sizeof k_all; i++)
        if (!met[k_all[i]]) {
            printf("    type %02X never appeared\n", k_all[i]);
            CHECK(!"soak covers every type");
        }
    CHECK(fullest >= 100);
    printf("ok    soak                 12 runs of 12000 steps, up to %d objects\n", fullest);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    test_single_steps();
    test_beetle_colours();
    test_colorado_sleeps();
    test_blue_beetle_shoots();
    test_widow_weaves();
    test_five_larvae();
    test_caterpillar_grows();
    test_spawn_without_room();
    test_lane_clear_of_lasers();
    test_soak();
    if (n2o_diff_available())
        original();
    else
        printf("no disc: only the plain tests\n");
    printf(n2o_failures ? "enemy: %d FAILED\n" : "enemy: all passed\n", n2o_failures);
    return n2o_failures != 0;
}
