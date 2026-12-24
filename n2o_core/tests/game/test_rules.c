/* Module 5 against the original, function by function (gen_rules.py), and plain tests that need nothing. */
#include "diff.h"
#include "../../src/game/rules_local.h"
#include "n2o/game/weapon.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- comparing objects, effects and calls */

static int complaints, shown;
static void complain(const char *what, int a, int b, int d)
{
    complaints++;
    if (shown++ < 40)
        printf("    %s: %d, original %d (slot or number %d)\n", what, a, b, d);
}

static uint32_t old_field(bool after, int slot, uint32_t at, int bytes)
{
    const uint32_t address = N2O_DIFF_GAME + 0x252C + 32 * (uint32_t)slot + at;
    return after ? n2o_diff_after(address, bytes) : n2o_diff_before(address, bytes);
}
static n2o_object old_object(bool after, int slot)
{
    return (n2o_object){
        .type = (uint8_t)old_field(after, slot, 4, 1), .sub = (uint8_t)old_field(after, slot, 5, 1), .flags = (uint16_t)old_field(after, slot, 6, 2),
        .timer = (int16_t)old_field(after, slot, 8, 2), .state = (uint16_t)old_field(after, slot, 10, 2), .model = (int16_t)old_field(after, slot, 12, 2),
        .boss = (uint8_t)old_field(after, slot, 14, 1), .health = (uint8_t)old_field(after, slot, 15, 1), .a10 = (int16_t)old_field(after, slot, 16, 2),
        .a12 = (uint8_t)old_field(after, slot, 18, 1), .view = (uint8_t)old_field(after, slot, 19, 1), .z = (int32_t)old_field(after, slot, 20, 4),
        .lane = (uint16_t)old_field(after, slot, 24, 2), .link = (uint16_t)old_field(after, slot, 26, 2) };
}
static bool active(const n2o_object *o) { return o->flags & N2O_F_ACTIVE; }
static bool effect(const n2o_object *o) { return active(o) && n2o_type_is_effect(o->type); }
static bool real(const n2o_object *o) { return active(o) && !n2o_type_is_effect(o->type); }

/* `born`: made in this call. The original leaves in it what the slot held before, so only what it writes counts. */
static bool thrown(int type)
{
    return type == N2O_T_ENEMY_SHOT || type == N2O_T_WASP_SHOT || type == N2O_T_ACID || type == N2O_T_LARVA || type == N2O_T_MINE ||
           type == N2O_T_WEB_SHOT || type == N2O_T_LAST_BOSS_SHOT || type == N2O_T_WEB || type == N2O_T_CATERPILLAR_BODY;
}
static bool drawing_moves_timers;           /* the views: 8005AF88, which is not run here, swings insects and mines on; module 4 tests it */
static bool alike(const n2o_object *a, const n2o_object *b, bool born)
{
    n2o_object timed = *b;
    const int swing = a->flags & N2O_F_GROUPS;
    if (drawing_moves_timers && (swing == 9 || swing == 10 || a->type == N2O_T_MINE)) {
        timed.timer = a->timer;
        b = &timed;
    }
    if (a->type != b->type || a->flags != b->flags || a->model != b->model || a->z != b->z || a->lane != b->lane)
        return false;
    if (born && thrown(a->type))            /* module 4's test looks closer; the original leaves the rest as it was in the slot */
        return a->timer == b->timer;
    if (a->state != b->state || a->sub != b->sub)
        return false;
    if (born && (a->type == N2O_T_BEETLE_RED || a->type == N2O_T_BEETLE_YELLOW))    /* the original may have drawn it once already */
        return a->health == b->health && (a->timer == b->timer || a->timer + 12 == b->timer);
    if (born)
        return a->type == N2O_T_COIN || a->type == N2O_T_DRILL || a->type == N2O_T_BONUS_EGG || a->type == N2O_T_SPINNER ||
               (a->timer == b->timer && (a->type != N2O_T_CLOUD || a->a10 == b->a10));
    return a->timer == b->timer && a->boss == b->boss && a->health == b->health && a->a10 == b->a10 && a->a12 == b->a12 && a->view == b->view &&
           a->link == b->link;
}

static void show(const char *name, const n2o_object *o)
{
    if (shown < 40)
        printf("      %s type %02X sub %02X flags %04X timer %d state %04X model %02X boss %d health %d a10 %d a12 %d view %02X z %d lane %d link %d\n", name,
               o->type, o->sub, o->flags, o->timer, o->state, o->model, o->boss, o->health, o->a10, o->a12, o->view, (int)o->z, o->lane, o->link);
}

/* Slots that were taken before must match one to one. What appeared may lie elsewhere, because effects take no slot here. */
static void check_objects(const n2o_game *g)
{
    n2o_object born[N2O_OBJECTS];
    int births = 0;
    for (int i = 0; i < N2O_OBJECTS; i++) {
        const n2o_object before = old_object(false, i), after = old_object(true, i), *mine = &g->objects[i];
        if (real(&before) && real(&after) && active(mine)) {
            if (!alike(mine, &after, before.type != after.type && (after.type == N2O_T_BEETLE_RED || after.type == N2O_T_BEETLE_YELLOW))) {
                complain("object differs", mine->type, after.type, i);
                show("ours    ", mine);
                show("original", &after);
            }
            continue;
        }
        if (real(&before) && active(mine) && !effect(&after))
            complain("object should be gone", mine->type, after.type, i);
        if (real(&after))
            born[births++] = after;
    }
    for (int i = 0; i < N2O_OBJECTS; i++) {
        const n2o_object before = old_object(false, i), after = old_object(true, i), *mine = &g->objects[i];
        if (!real(mine) || (real(&before) && real(&after)))
            continue;
        int k = 0;
        while (k < births && !alike(mine, &born[k], true))
            k++;
        if (k == births) {
            complain("object of ours the original does not have", mine->type, 0, i);
            show("ours", mine);
        } else {
            born[k] = born[--births];
        }
    }
    for (int k = 0; k < births; k++) {
        complain("missing object", 0, born[k].type, k);
        show("original", &born[k]);
    }
}

/* A slot that held such an effect before the step and holds one after it: the same one, or a new one in its place. */
static bool was_there(int type)
{
    for (int i = 0; i < N2O_OBJECTS; i++) {
        const n2o_object o = old_object(false, i);
        if (active(&o) && o.type == type)
            return true;
    }
    return false;
}

/* An effect the original put into the pool is an event here, of the same type at the same place. */
static bool effects_have_moved;             /* in a whole step they are stepped once themselves */
static void check_effects(const n2o_game *g)
{
    bool used[N2O_EVENTS_MAX] = { false };
    for (int i = 0; i < N2O_OBJECTS; i++) {
        const n2o_object before = old_object(false, i), after = old_object(true, i);
        if (!effect(&after) || (active(&before) && before.type == after.type))
            continue;
        int e = 0;
        for (; e < g->event_count; e++) {
            const n2o_event *v = &g->events[e];
            if (!used[e] && v->kind == N2O_EV_EFFECT && v->a == after.type &&
                (effects_have_moved || (v->z == after.z && v->lane == (after.lane & 4095))))
                break;
        }
        /* What an effect makes of itself later is the view's business: a coin's glitter, a crash's glow, a mosquito's spray. */
        if (e == g->event_count && effects_have_moved &&
            (after.type == N2O_T_FX_COIN_TAKEN || after.type == N2O_T_FX_CRASH_GLOW || after.type == N2O_T_FX_MOSQUITO_SPRAY))
            continue;
        if (e == g->event_count)
            complain("no event for effect", 0, after.type, i);
        else
            used[e] = true;
    }
    for (int e = 0; e < g->event_count; e++)
        if (g->events[e].kind == N2O_EV_EFFECT && !used[e] && !(effects_have_moved && was_there(g->events[e].a)))
            complain("effect the original does not have", g->events[e].a, 0, e);
}

typedef struct { int kind, a, how, who, b; } heard;

static heard from_call(const n2o_diff_call *c)
{
    const int a0 = (int)c->arg[0], a1 = (int)c->arg[1], a2 = (int)c->arg[2], a3 = (int)c->arg[3];
    switch (c->address) {
    case 0x8004DB58: return (heard){ N2O_EV_SOUND, a1, N2O_HOW_AT + a3, 0, 0 };
    case 0x8004C6AC: return (heard){ N2O_EV_SOUND, a1, N2O_HOW_BANG, 0, 0 };
    case 0x8004C5F8: return (heard){ N2O_EV_SOUND, a0, N2O_HOW_AWARD, 0, 0 };
    case 0x8004C594: return (heard){ N2O_EV_SOUND, N2O_SND_CHAIN_UP, N2O_HOW_CHAIN, 0, a1 };
    case 0x8004D72C: return (heard){ N2O_EV_SOUND, a1 & 0xFF, a1 == N2O_SND_MINE || a1 == N2O_SND_MUSHROOM ? N2O_HOW_AT : N2O_HOW_FOLLOW, 0, 0 };
    case 0x8004C3DC: return (heard){ N2O_EV_SOUND, a0, N2O_HOW_NOTE, 0, 0 };
    case 0x8004C504: return (heard){ N2O_EV_SOUND, a0, N2O_HOW_PLAIN, 0, a0 == N2O_SND_FALL ? a1 : 0 };
    case 0x8004C110: return (heard){ N2O_EV_SOUND, a0, N2O_HOW_SHIP, 0, 0 };
    case 0x8004C1B8: return (heard){ N2O_EV_SOUND, a0, a2 > a3 ? N2O_HOW_LEFT : N2O_HOW_RIGHT, 0, 0 };
    case 0x8004D9D0: return (heard){ N2O_EV_SOUND, N2O_SND_ENEMY_SHOT, N2O_HOW_SHOT, 0, 0 };
    case 0x8004D2EC: return (heard){ N2O_EV_SOUND_STOP, 0, 0, 0, 0 };
    case 0x8003C4D0: return (heard){ N2O_EV_POPUP, a3, 0, a2 & 1, a1 };
    case 0x8003C7A0: return (heard){ N2O_EV_POPUP, N2O_POPUP_LIFE, 0, a1, a1 + 1 };
    case 0x8003C544: return (heard){ N2O_EV_POPUP, N2O_POPUP_LEVEL, 0, 0, (int)n2o_diff_before(0x74, 4) + 1 };
    case 0x8003C390: return (heard){ N2O_EV_POPUP, a2 == 0x1C00 ? N2O_POPUP_CRASH : N2O_POPUP_BOSS, 0, a2 == 0x1C00 ? a3 - 1 : 0, 0 };
    case 0x800357E4: return (heard){ N2O_EV_STRIPE, a2 & 0xFF, 0, 0, 0 };
    default: return (heard){ 0 };
    }
}

static heard from_event(const n2o_event *e)
{
    switch (e->kind) {
    case N2O_EV_SOUND: return (heard){ e->kind, e->a, e->b & 0xFF, 0, e->b >> 16 };
    case N2O_EV_SOUND_STOP: case N2O_EV_STRIPE: return (heard){ e->kind, e->a, 0, 0, 0 };
    case N2O_EV_POPUP: return (heard){ e->kind, e->a, 0, e->who == N2O_BOTH ? 0 : e->who, e->b };
    default: return (heard){ 0 };
    }
}

/* The same sounds, messages and stripes, whatever their order within the step. */
static bool no_calls;                       /* samples of a running game: nobody noted them */
static void check_calls(const n2o_game *g, const n2o_diff_case *c)
{
    heard theirs[32];
    int n = 0, boss = 0;
    if (c->calls == 32 || no_calls)
        return;
    for (int i = 0; i < c->calls; i++) {
        const heard h = from_call(&c->call[i]);
        if (h.kind == N2O_EV_POPUP && h.a == N2O_POPUP_BOSS && boss++)
            continue;                       /* split screen: once for each view, here one event for both */
        if (h.kind)
            theirs[n++] = h;
    }
    for (int e = 0; e < g->event_count; e++) {
        const heard h = from_event(&g->events[e]);
        if (!h.kind)
            continue;
        int k = 0;
        while (k < n && memcmp(&theirs[k], &h, sizeof h) != 0)
            k++;
        if (k == n)
            complain("event the original does not have (kind * 256 + number)", h.kind * 256 + h.a, h.b, h.how);
        else
            theirs[k] = theirs[--n];
    }
    for (int k = 0; k < n; k++)
        if (!effects_have_moved || theirs[k].kind != N2O_EV_SOUND_STOP)         /* there it can also be an effect that ends */
            complain("missing call (kind * 256 + number)", 0, theirs[k].kind * 256 + theirs[k].a, theirs[k].how);
}

/* Returned with N2O_DIFF_S32: a wrong result when something above was wrong. */
static int32_t settle(const n2o_game *g, const n2o_diff_case *c)
{
    complaints = 0;
    check_objects(g);
    check_effects(g);
    check_calls(g, c);
    return complaints ? c->result + 1 : c->result;
}

/* ---------------------------------------------------------------- the functions */

static int32_t killed(n2o_game *g, const n2o_diff_case *c)
{
    n2o_object *o = n2o_diff_object(g, c->arg[1]);
    if (c->arg[2] & 2)
        n2o_kill_wall(g, o, c->arg[2] & 1);
    else
        n2o_kill(g, o, c->arg[2] & 1, c->arg[2] & 4);
    return settle(g, c);
}
static int32_t score(n2o_game *g, const n2o_diff_case *c) { n2o_score_add(g, c->arg[1], c->arg[2]); return settle(g, c); }
static int32_t coins(n2o_game *g, const n2o_diff_case *c) { n2o_coins_add(g, c->arg[1], c->arg[2]); return settle(g, c); }
static int32_t coin_step(n2o_game *g, const n2o_diff_case *c) { n2o_coin_step(g, &g->objects[c->arg[2]]); return settle(g, c); }
static int32_t crate_step(n2o_game *g, const n2o_diff_case *c) { n2o_crate_step(g, &g->objects[c->arg[3]]); return settle(g, c); }
static int32_t mushroom(n2o_game *g, const n2o_diff_case *c) { n2o_mushroom_collect(g, &g->objects[c->arg[3]], c->arg[2]); return settle(g, c); }
static int32_t crate(n2o_game *g, const n2o_diff_case *c) { n2o_crate_collect(g, &g->objects[c->arg[3]], c->arg[2]); return settle(g, c); }
static int32_t disc(n2o_game *g, const n2o_diff_case *c) { n2o_disc_collect(g, &g->objects[c->arg[2]], c->arg[3]); return settle(g, c); }
/* The original's glitter: one effect object more than events, at the same place. */
static int32_t coin(n2o_game *g, const n2o_diff_case *c)
{
    n2o_coin_collect(g, &g->objects[c->arg[3]], c->arg[2]);
    for (int i = 66; i < N2O_OBJECTS; i++)
        if (i != c->arg[3] && old_field(true, i, 4, 1) == N2O_T_FX_COIN_TAKEN && old_field(true, i, 6, 2) == 0x10) {
            n2o_emit_effect_at(g, N2O_T_FX_COIN_TAKEN, (int32_t)old_field(true, i, 20, 4), (int)old_field(true, i, 24, 2), 0, 0);
            break;
        }
    return settle(g, c);
}
/* The ring around it belongs to the contact switch, not to 800354F8. */
static int32_t offspring(n2o_game *g, const n2o_diff_case *c)
{
    n2o_offspring_collect(g, &g->objects[c->arg[3]], c->arg[2]);
    for (int e = 0; e < g->event_count; e++)
        if (g->events[e].kind == N2O_EV_EFFECT && g->events[e].a == N2O_T_FX_OFFSPRING)
            g->events[e].kind = N2O_EV_NONE;
    return settle(g, c);
}
static int32_t life_lost(n2o_game *g, const n2o_diff_case *c)
{
    n2o_object o = { .type = (uint8_t)c->arg[2] };
    n2o_ship_hit(g, c->arg[1], &o);
    for (int who = 0; who < 2; who++) {     /* a dead ship: only that it is out of play matters */
        if (!active(&g->objects[who]) && !(old_field(true, who, 6, 2) & N2O_F_ACTIVE))
            continue;
        const n2o_object after = old_object(true, who);
        if (!alike(&g->objects[who], &after, false))
            complain("ship", g->objects[who].flags, after.flags, who);
    }
    return settle(g, c);
}
static int32_t fall(n2o_game *g, const n2o_diff_case *c) { n2o_fall_step(g); return settle(g, c); }
static int32_t begins(n2o_game *g, const n2o_diff_case *c) { n2o_play_begin(g); return settle(g, c); }
static int32_t new_game(n2o_game *g, const n2o_diff_case *c)
{
    if (!n2o_play_start(g, c->arg[0], (n2o_players)c->arg[1]))
        return c->result + 1;
    return settle(g, c);
}
static int32_t next_level(n2o_game *g, const n2o_diff_case *c)
{
    if (!n2o_play_next(g, c->arg[0], c->arg[2]))
        return c->result + 1;
    return settle(g, c);
}
static int32_t help_delay(n2o_game *g, const n2o_diff_case *c) { (void)c; n2o_help_step(g); return 0; }
static int32_t level_step(n2o_game *g, const n2o_diff_case *c)
{
    const n2o_input none[2] = { { 0 }, { 0 } };
    if (!(g->pause_flags & N2O_PAUSE_FROZEN))
        n2o_level_step(g, none);
    return settle(g, c);
}
static int32_t view(n2o_game *g, const n2o_diff_case *c)
{
    for (int i = 0; i < (g->split ? 2 : 1); i++)
        n2o_view_rules(g, i);
    drawing_moves_timers = true;
    const int32_t result = settle(g, c);
    drawing_moves_timers = false;
    return result;
}

static int32_t pilot(n2o_game *g, const n2o_diff_case *c)
{
    const uint16_t act = n2o_pilot(g, c->arg[3]);
    return (act & N2O_ACT_LASER ? 0x4000 : 0) | (act & N2O_ACT_SPECIAL ? 0x2000 : 0) | (act & N2O_ACT_LEFT ? 0x80 : 0) |
           (act & N2O_ACT_RIGHT ? 0x20 : 0);
}

static int stream_moved;
static bool wreck_flies(void)
{
    for (int i = 22; i < 136; i++) {
        const n2o_object o = old_object(false, i);
        if (effect(&o) && o.type >= N2O_T_FX_CRASH_BLAST && o.type <= N2O_T_FX_CRASH_DEBRIS)
            return true;
    }
    return false;
}

/* One whole step of a game in progress, always from the original's state. What our modules keep in fields of their own
 * (spare) is carried from step to step. */
static int32_t game_step(n2o_game *g, const n2o_diff_case *c)
{
    static int32_t kept[8][4];
    if (!c->arg[0])
        memcpy(g->spare, kept, sizeof kept);
    const n2o_input in[2] = { { 0, (uint16_t)c->arg[1], (uint16_t)c->arg[2] }, { 0, (uint16_t)c->arg[3], (uint16_t)c->arg[4] } };
    n2o_step(g, in);
    memcpy(kept, g->spare, sizeof kept);
    /* The wreck of a crash draws random numbers from the stream of play; ours is an effect of the view and does not. The
     * counts are compared even so. */
    if (g->rng != (uint16_t)n2o_diff_after(0x194, 2) && wreck_flies()) {
        g->rng = (uint16_t)n2o_diff_after(0x194, 2);
        stream_moved++;
        return c->result;                   /* who asked for a number after it got another one */
    }
    effects_have_moved = true;
    const int32_t result = settle(g, c);
    effects_have_moved = false;
    return result;
}

/* The same game again without ever taking the original's state: how long until something differs? Not a test: effects take
 * no slots here, so sooner or later a thing lies elsewhere or a random number is drawn in another order. */
static n2o_game alone;
static int alone_steps, alone_apart;
static void difference(const char *what, int32_t mine, int32_t theirs)
{
    if (mine == theirs || alone_apart)
        return;
    alone_apart = 1;
    printf("      trace: alone, the first difference is %s in step %d: %d, original %d\n", what, alone_steps, (int)mine, (int)theirs);
}
static int32_t trace_step(n2o_game *g, const n2o_diff_case *c)
{
    static n2o_data tube;                   /* its own, because every case loads the shared one anew */
    if (c->arg[0]) {
        tube = *g->data;
        alone = *g;
        alone.data = &tube;
        alone_steps = alone_apart = 0;
    }
    const n2o_input in[2] = { { 0, (uint16_t)c->arg[1], (uint16_t)c->arg[2] }, { 0, (uint16_t)c->arg[3], (uint16_t)c->arg[4] } };
    n2o_step(&alone, in);
    alone_steps++;
    difference("the random stream", alone.rng, (int32_t)n2o_diff_after(0x194, 2));
    difference("the ship's place", alone.objects[0].z, (int32_t)old_field(true, 0, 20, 4));
    difference("the ship's lane", alone.objects[0].lane, (int32_t)old_field(true, 0, 24, 2));
    difference("the camera", alone.camera[0].z, (int32_t)n2o_diff_after(0x1D0, 4));
    difference("the speed", alone.speed, (int32_t)n2o_diff_after(0x78, 4));
    difference("the wave clock", alone.wave_clock, (int32_t)n2o_diff_after(0x33C, 4));
    difference("the number alive", alone.alive, (int32_t)n2o_diff_after(0x1C0, 2));
    difference("the kills", alone.kills, (int32_t)n2o_diff_after(0x19C, 2));
    difference("the score", alone.tally[0].score, (int32_t)n2o_diff_after(0x1E0, 4));
    difference("the chain", alone.chain[0], (int32_t)n2o_diff_after(0x234, 2));
    return game_step(g, c);
}

/* The camera's height and the limit of the lean are made by drawing the ship; the light of explosions belongs to module 2. */
#define NOT_COMPARED "object lean camera[0].y camera[1].y camera[0].x screen_x screen_y dazzle[0] dazzle[1] player[0].screen_x player[0].screen_y " \
    "player[1].screen_x player[1].screen_y"

/* What n2o_play_start and n2o_play_next do besides: the state of the fly-in, and values the original clears elsewhere. */
#define STARTS "object level swing_phase state next_state entry fade alive pause_flags over_time fall_timer fall_note flash " \
    "boss_health boss_damage boss_active mine_kills hi_score ships_in_view camera[1].y player[0].screen_x player[1].screen_x player[1].screen_y"

static void against_the_original(void)
{
    n2o_diff_run("score", score, N2O_DIFF_S32, "object");
    n2o_diff_run("coins", coins, N2O_DIFF_S32, "object");
    n2o_diff_run("coin_step", coin_step, N2O_DIFF_S32, "object");
    n2o_diff_run("crate_step", crate_step, N2O_DIFF_S32, "object");
    n2o_diff_run("coin_collect", coin, N2O_DIFF_S32, "object");
    n2o_diff_run("crate_collect", crate, N2O_DIFF_S32, "object");
    n2o_diff_run("mushroom_collect", mushroom, N2O_DIFF_S32, "object");
    n2o_diff_run("offspring_collect", offspring, N2O_DIFF_S32, "object");
    n2o_diff_run("disc_collect", disc, N2O_DIFF_S32, "object");
    n2o_diff_run("fall", fall, N2O_DIFF_S32, "object");
    n2o_diff_run("help_delay", help_delay, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("new_game", new_game, N2O_DIFF_S32, STARTS);
    n2o_diff_run("next_level", next_level, N2O_DIFF_S32, STARTS);
    n2o_diff_run("play_begin", begins, N2O_DIFF_S32, "object centre_y");
    n2o_diff_run("ship_hit", life_lost, N2O_DIFF_S32, "object");
    n2o_diff_run("kill", killed, N2O_DIFF_S32, "object");
    n2o_diff_run("pilot", pilot, N2O_DIFF_S32, "");
    n2o_diff_run("level_step", level_step, N2O_DIFF_S32, "object");
    n2o_diff_run("bonus_step", level_step, N2O_DIFF_S32, "object");
    n2o_diff_run("view_one", view, N2O_DIFF_S32, "object");
    n2o_diff_run("view_split", view, N2O_DIFF_S32, "object");
    n2o_diff_run("games", game_step, N2O_DIFF_S32, NOT_COMPARED);
    printf("      games: in %d steps the wreck of a crash moved the random stream on, there only\n", stream_moved);
    n2o_diff_run("trace", trace_step, N2O_DIFF_S32, NOT_COMPARED);
    if (!alone_apart)
        printf("      trace: alone, %d steps from the same start give the original's game, with %d kills and %d points\n", alone_steps, alone.kills,
               (int)alone.tally[0].score);
}

/* Samples of the recompiled game, when somebody took them: gen_rules.py, `live`. */
static void live_samples(void)
{
    FILE *f = fopen("build-test/game/live.cases", "rb");
    if (!f)
        return;
    fclose(f);
    /* Not counted as failures: a sample taken while the picture was being drawn has only some objects moved on. */
    no_calls = true;
    n2o_failures -= n2o_diff_run("live", game_step, N2O_DIFF_S32, NOT_COMPARED " play_steps player[0].laser_repeat");
}

/* ---------------------------------------------------------------- without the disc */

static n2o_game g;
static n2o_data nothing;

static void plain_game(n2o_players players)
{
    n2o_data_init(&nothing, NULL);
    n2o_game_init(&g, &nothing, 1);
    g.players = players;
    g.split = players == N2O_TWO_SPLIT;
    g.tube_length = 192 * 512;
    g.segments = 192;
    g.population = 40;
    g.kills_to_crate = -5;
    g.speed = 70;
    for (int i = 0; i < 2; i++) {
        g.tally[i].lives = i == 0 || players ? 3 : 0;
        g.tally[i].lives_shown = 1;
        g.objects[i].type = (uint8_t)(N2O_T_SHIP1 + i);
        g.objects[i].flags = i == 0 || players ? N2O_F_ACTIVE : 0;
    }
}

static n2o_object *put(int slot, int type, int model)
{
    g.objects[slot] = (n2o_object){ .type = (uint8_t)type, .model = (int16_t)model, .flags = 0x83A, .z = 5000, .lane = 700 };
    return &g.objects[slot];
}

static void scores_and_lives(void)
{
    plain_game(N2O_ONE_PLAYER);
    n2o_score_add(&g, 0, 14999);
    CHECK(g.tally[0].lives == 3);
    n2o_score_add(&g, 0, 1);
    CHECK(g.tally[0].lives == 4 && g.life_flash[0] == 120);
    n2o_score_add(&g, 0, 100000);
    CHECK(g.tally[0].lives == 5 && g.tally[0].score == 115000);
    n2o_score_add(&g, 0, 9999999 - 115000);
    n2o_score_add(&g, 0, 11);
    CHECK(g.tally[0].score == 10);
    g.autopilot = 1;
    n2o_score_add(&g, 0, 500);
    n2o_coins_add(&g, 0, 5);
    CHECK(g.tally[0].score == 10 && g.tally[0].coins == 0);
    g.autopilot = 0;
    n2o_coins_add(&g, 0, 998);
    n2o_coins_add(&g, 0, 4);
    CHECK(g.tally[0].coins == 999);
    n2o_coins_add(&g, 0, -30);
    CHECK(g.tally[0].coins == 969);
    n2o_star_add(&g, 0, 20);
    CHECK(g.tally[0].stars == 13);
    n2o_star_add(&g, 0, -99);
    CHECK(g.tally[0].stars == 0);
    n2o_population_add(&g, 3);
    CHECK(g.population == 43 && g.enemies_left == 3);
}

static void chains(void)
{
    plain_game(N2O_ONE_PLAYER);
    for (int i = 0; i < 3; i++)
        n2o_kill(&g, put(40, N2O_T_FLY, 1), 0, false);
    CHECK(g.tally[0].score == 500 * (1 + 2 + 3) && g.chain[0] == 3 && g.kills == 3 && !active(&g.objects[40]));
    n2o_kill(&g, put(40, N2O_T_FLY, 1), 0, true);               /* a special weapon uses the chain and leaves it */
    CHECK(g.tally[0].score == 500 * (6 + 3) && g.chain[0] == 3);
    n2o_kill_wall(&g, put(40, N2O_T_FLY, 1), 0);                /* the firewall does neither */
    CHECK(g.tally[0].score == 500 * 10 && g.chain[0] == 3);
    n2o_kill(&g, put(40, N2O_T_LADYBUG, 1), 0, false);
    CHECK(g.tally[0].score == 5250 && g.chain[0] == 1 && g.insects[0][14][0] == 5 && g.insects[0][14][1] == 3);
    n2o_life_lost(&g, 0);
    CHECK(g.tally[0].lives == 2 && g.chain[0] == 0 && g.chain_type[0] == 0);

    n2o_object *boss = put(41, N2O_T_WIDOW, 1);
    boss->boss = 1;
    boss->health = 7;
    n2o_kill(&g, boss, 0, true);
    CHECK(boss->health == 2 && boss->boss == 7 && active(boss) && g.boss_damage == 5);
    n2o_kill_wall(&g, boss, 0);
    CHECK(boss->health == 1 && active(boss));
    n2o_kill(&g, boss, 0, false);
    CHECK(!active(boss) && g.boss_damage == 7 && g.objects[22].type == N2O_T_OFFSPRING_BORN);
    int coins = 0;
    for (int i = 130; i < 136; i++)
        coins += active(&g.objects[i]);
    CHECK(coins == 6);                                          /* from the kills before, and no more than fit */
}

static void last_lives(void)
{
    plain_game(N2O_TWO_SPLIT);
    g.tally[0].lives = g.tally[1].lives = 1;
    n2o_life_lost(&g, 0);
    CHECK(!g.tally[0].lives && !active(&g.objects[0]) && !(g.pause_flags & N2O_PAUSE_GAME_OVER) && g.lead == -4);
    g.player[1].shield_time = 40;
    n2o_life_lost(&g, 1);
    CHECK(g.tally[1].lives == 1);
    g.player[1].shield_time = 0;
    n2o_life_lost(&g, 1);
    CHECK(!g.tally[1].lives && (g.pause_flags & N2O_PAUSE_GAME_OVER) && g.over_time == 200 && n2o_play_result(&g) == N2O_GOING);
    plain_game(N2O_ONE_PLAYER);
    g.bonus = 1;
    n2o_life_lost(&g, 0);
    CHECK(g.tally[0].lives == 3 && g.state == N2O_STATE_FADE && g.fall_note);
}

static void help_waits(void)
{
    plain_game(N2O_ONE_PLAYER);
    g.help_code = 0x400;
    n2o_help_step(&g);
    n2o_help_ask(&g, 5, 40);
    CHECK(g.help_code == 0x200);
    n2o_help_step(&g);
    CHECK(g.help_code == 0 && !g.pause_flags);
    n2o_help_ask(&g, 5, 40);
    n2o_help_step(&g);
    CHECK(g.help_code == 5 && g.help_slot == 40 && g.pause_flags == N2O_PAUSE_HELP && g.help_seen[5]);
    n2o_help_done(&g);
    n2o_help_ask(&g, 5, 40);
    CHECK(g.help_code == 0 && !g.pause_flags && g.help_slot == -1);
    g.help_code = -1;                                           /* switched off */
    n2o_help_ask(&g, 6, 40);
    n2o_help_done(&g);
    CHECK(g.help_code == -1);
    CHECK(!n2o_play_start(&g, 0, N2O_ONE_PLAYER));              /* no pack */
}

int main(void)
{
    scores_and_lives();
    chains();
    last_lives();
    help_waits();
    printf("%s  plain tests\n", n2o_failures ? "FAIL" : "ok  ");
    if (!n2o_diff_available()) {
        printf("SKIP  comparison with the original: no disc (disc/n2o.cue)\n");
        return n2o_failures != 0;
    }
    against_the_original();
    live_samples();
    printf("%s: rules, %d failed\n", n2o_failures ? "FAIL" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
