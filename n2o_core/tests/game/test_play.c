/* Whole games without a screen: every module together. The computer's pilot (attract.c) flies, or a script does, and
 * after every step the state is checked. Needs the disc's levels. N2O_PLAY=all plays every stage at every difficulty
 * with every number of players (minutes); N2O_PLAY=v tells about each game. */
#include "diff.h"
#include "../../src/game/rules_local.h"

#include "n2o/game/weapon.h"

#include <stdlib.h>
#include <string.h>

typedef enum { FLY_PILOT, FLY_SCRIPT, FLY_STILL } flyer;
typedef struct { int stage, bonus; n2o_players players; n2o_difficulty difficulty; flyer flyer; bool lives, wild, endless; uint16_t rng; } plan;
typedef struct { n2o_result result; int steps, kills, crashes, extra, events, types; int32_t score; uint32_t hash; } report;

static bool verbose;
static uint8_t seen_types[256];             /* every type that lived in any game */

/* ---------------------------------------------------------------- input */

/* Presses everything at odd times. A stream of its own. */
static uint16_t script(uint16_t *r, int step, int who)
{
    uint16_t held = 0;
    if ((step + 40 * who) % 90 < 50)
        held |= (step / 90 + who) & 1 ? N2O_ACT_LEFT : N2O_ACT_RIGHT;
    if (step % 23 < 12)
        held |= N2O_ACT_LASER;
    *r = n2o_random(*r);
    if (*r % 97 == 0)
        held |= (uint16_t)(1u << (*r / 97 % 11));
    if (step % 700 > 660)
        held |= N2O_ACT_BRAKE;
    if (step % 400 < 40)
        held |= step / 400 & 1 ? N2O_ACT_ZOOM_IN : N2O_ACT_ZOOM_OUT;
    return held;
}

typedef struct { uint16_t before[2], r; } hands;

static void press(n2o_game *g, const plan *p, hands *h, int step, n2o_input in[2])
{
    memset(in, 0, 2 * sizeof in[0]);
    for (int who = 0; who < 2; who++) {
        if (!n2o_object_active(&g->objects[who]) || p->flyer == FLY_STILL)
            continue;
        uint16_t held = p->flyer == FLY_SCRIPT ? script(&h->r, step, who) : n2o_pilot(g, who);
        /* In split screen both ships can end up at the same speed with every insect between their views, where nothing
         * ever moves again. A player brakes; the pilot never does. */
        if (g->split && who == 0 && p->flyer == FLY_PILOT && step % 2500 > 2400)
            held |= N2O_ACT_BRAKE;
        if (p->wild && step % 150 == 149)
            held |= N2O_ACT_SPECIAL;
        if (p->wild && step % 1100 == 1000)
            held |= N2O_ACT_FIREWALL;
        in[who].held = held;
        in[who].pressed = p->flyer == FLY_PILOT ? held : held & (uint16_t)~h->before[who];
        h->before[who] = held;
    }
}

/* ---------------------------------------------------------------- checks */

#define SURE(x) do { if (!(x)) { printf("FAILED %s:%d %s (stage %d, clock %d, slot %d type %02X)\n", __FILE__, __LINE__, #x, \
    (int)g->stage, (int)g->clock, i, i >= 0 ? g->objects[i].type : 0); n2o_failures++; return false; } } while (0)

static bool sound_state(const n2o_game *g, report *r)
{
    int i = -1, mines = 0, eggs = 0, room = 0;
    const int most = g->bonus ? 1000 : 129;
    SURE(g->speed >= 0 && g->speed <= most && g->speed_target >= 0 && g->speed_target <= most);
    /* A web or cloud shot down counts as a kill that nobody planned, so enemies_left may end below 0, there as here. */
    SURE(g->alive >= 0 && g->alive <= 128 && (int16_t)g->enemies_left > -200 && (int16_t)g->enemies_left < 400);
    SURE(g->bonus || g->kills <= g->population);
    SURE(g->events_lost == 0 && g->event_count <= N2O_EVENTS_MAX);
    SURE(g->state == N2O_STATE_PLAY || g->state == N2O_STATE_MENU || g->state == N2O_STATE_FADE || g->state == N2O_STATE_BETWEEN || g->state == N2O_STATE_TITLE);
    SURE(g->lead >= -4 && g->lead <= 4 && g->fade < 128 && g->help_slot >= -1 && g->help_slot < N2O_OBJECTS);
    for (int who = 0; who < 2; who++) {
        const n2o_tally *t = &g->tally[who];
        SURE(t->stars <= 13 && t->coins >= 0 && t->coins <= 999 && t->score >= 0 && t->score < 10000000 && t->lives <= 60);
        SURE(g->player[who].weapon < N2O_WEAPONS && g->player[who].weapon2 < N2O_WEAPONS && g->player[who].ammo <= 100);
        SURE(g->player[who].z >= 0 && g->player[who].z < g->tube_length);
        SURE(g->camera[who].z >= 0 && g->camera[who].z < g->tube_length && isfinite(g->camera[who].eye[0]) && isfinite(g->camera[who].turn));
        SURE(g->dazzle[who] >= 0 && g->mine_kills[who].index < 4);
    }
    for (i = 0; i < N2O_OBJECTS; i++) {
        const n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        seen_types[o->type] = 1;
        room++;
        SURE(o->type != N2O_T_NONE && o->type < N2O_T_COUNT && !n2o_type_is_effect(o->type));
        SURE(o->z >= 0 && o->z < g->tube_length);
        SURE((i < 2) == (o->type == N2O_T_SHIP1 || o->type == N2O_T_SHIP2) && i < 136);
        mines += o->type == N2O_T_MINE;
        eggs += o->type == N2O_T_EGG || o->type == N2O_T_EGG_OPENING || o->type == N2O_T_EGG_HATCHING;
    }
    i = -1;
    SURE(mines == g->mines && eggs == g->eggs_left);
    for (int e = 0; e < g->event_count; e++) {
        const n2o_event *v = &g->events[e];
        SURE(v->kind > N2O_EV_NONE && v->kind < N2O_EV_COUNT && v->who <= N2O_BOTH && v->lane < 4096);
        SURE(v->kind != N2O_EV_EFFECT || (n2o_type_is_effect(v->a) && v->z >= 0 && v->z < g->tube_length));
        r->kills += v->kind == N2O_EV_KILL;
        r->crashes += v->kind == N2O_EV_CRASH;
    }
    r->events += g->event_count;
    (void)room;
    return true;
}

/* Everything that matters; not the pointer. */
static uint32_t mix(uint32_t h, const n2o_game *g)
{
    const uint32_t *w = (const uint32_t *)(const void *)&g->stage;
    const size_t n = (offsetof(n2o_game, events) - offsetof(n2o_game, stage)) / 4 + (size_t)g->event_count * sizeof(n2o_event) / 4;
    for (size_t i = 0; i < n; i++)
        h = (h ^ w[i]) * 16777619u;
    return h;
}

/* ---------------------------------------------------------------- one game */

static bool begin(n2o_game *g, const plan *p)
{
    n2o_game_init(g, n2o_diff_data(), p->rng);
    g->difficulty = (int32_t)p->difficulty;
    g->help_code = -1;
    g->options.cheat_lives = p->lives;
    g->options.selectable = 1;
    g->player[0].ship = (uint8_t)(p->rng % 5);
    g->player[1].ship = (uint8_t)(p->rng / 5 % 5);
    if (!n2o_play_start(g, p->stage, p->players) || (p->bonus && !n2o_play_next(g, p->stage, p->bonus)))
        return false;
    for (int who = 0; p->wild && who < 2; who++) {
        n2o_weapon_give(g, who, (p->stage + who) % 9, 40);
        n2o_weapon_give(g, who, (p->stage + who + 4) % 9, 40);
        n2o_stock_add(g, who, 2, 5);
    }
    return true;
}

static n2o_game g, copy;

/* Half-way the game is copied, played on for a while, and put back: that must change nothing. */
static report fly(const plan *p, int limit, int copy_at)
{
    report r = { .result = N2O_GOING, .hash = 2166136261u };
    hands h = { .r = 77 }, kept;
    if (!begin(&g, p)) {
        printf("FAILED stage %d does not load\n", p->stage);
        n2o_failures++;
        return r;
    }
    for (r.steps = 0; r.steps < limit && r.result == N2O_GOING; r.steps++) {
        n2o_input in[2];
        press(&g, p, &h, r.steps, in);
        n2o_step(&g, in);
        if (!sound_state(&g, &r))
            break;
        r.hash = mix(r.hash, &g);
        r.result = n2o_play_result(&g);
        if (r.steps == copy_at) {
            uint32_t one = 1, two = 1;
            copy = g;
            kept = h;
            for (int pass = 0; pass < 2; pass++) {
                for (int i = 1; i <= 300; i++) {
                    press(&g, p, &h, r.steps + i, in);
                    n2o_step(&g, in);
                    if (pass) two = mix(two, &g); else one = mix(one, &g);
                }
                g = copy;
                h = kept;
            }
            CHECK(one == two);
        }
    }
    r.score = g.tally[0].score + g.tally[1].score;
    if (verbose) {
        static const char *const k_result[] = { "going on", "level done", "bonus done", "game over" };
        printf("  stage %2d%s players %d difficulty %d: %-10s after %5d steps, %3d kills, %2d crashes, %7d points, stars %d %d, kills %d of %d, alive %d, eggs %d\n",
               p->stage, p->bonus ? "b" : " ", p->players, p->difficulty, k_result[r.result], r.steps, r.kills, r.crashes, r.score,
               g.tally[0].stars, g.tally[1].stars, g.kills, g.population, g.alive, g.eggs_left);
    }
    if (r.result == N2O_GOING && !p->endless)
        for (int i = 0; i < N2O_OBJECTS; i++)
            if (n2o_object_active(&g.objects[i]))
                printf("    slot %d type %02X sub %02X flags %04X timer %d state %04X boss %d health %d z %d lane %d\n", i, g.objects[i].type,
                       g.objects[i].sub, g.objects[i].flags, g.objects[i].timer, g.objects[i].state, g.objects[i].boss,
                       g.objects[i].health, (int)g.objects[i].z, g.objects[i].lane);
    return r;
}

static int games, completed;

static report whole(plan p, int limit)
{
    const report r = fly(&p, limit, 900 + p.stage * 37);
    games++;
    completed += r.result == N2O_LEVEL_DONE;
    return r;
}

/* Every stage, players and difficulty by turns; the full run takes all combinations. */
static void every_stage(bool all)
{
    for (int stage = 0; stage < 30; stage++)
        for (int k = 0; k < 9; k++) {
            if (!all && k != (stage + stage / 9) % 9)
                continue;
            const plan p = { .stage = stage, .players = (n2o_players)(k % 3), .difficulty = (n2o_difficulty)(k / 3), .lives = true,
                             .rng = (uint16_t)(stage * 9 + k + 1) };
            const report r = whole(p, 60000);
            if (r.result != N2O_LEVEL_DONE) {
                printf("FAILED stage %d, players %d, difficulty %d: not finished after %d steps\n", stage, p.players, p.difficulty, r.steps);
                n2o_failures++;
            }
        }
}

/* Buttons at odd times, special weapons, no help from the pilot: only the checks count, and what it leads to. */
static void scripts(void)
{
    int over = 0;
    for (int k = 0; k < 12; k++) {
        const plan p = { .stage = k * 5 % 30, .players = (n2o_players)(k % 3), .difficulty = (n2o_difficulty)(k / 3 % 3), .flyer = FLY_SCRIPT,
                         .wild = true, .endless = true, .rng = (uint16_t)(1000 + k) };
        over += fly(&p, 8000, 700).result == N2O_GAME_OVER;
    }
    CHECK(over > 0);
    int done = 0;
    for (int k = 0; k < 6; k++) {
        const plan p = { .stage = k * 7 % 30, .players = (n2o_players)(k % 3), .difficulty = (n2o_difficulty)(k / 2), .flyer = FLY_SCRIPT, .lives = true,
                         .endless = !verbose, .rng = (uint16_t)(2000 + k) };
        done += fly(&p, 60000, 3000).result == N2O_LEVEL_DONE;
    }
    CHECK(done == 6);
    printf("%s  scripted buttons: 12 games, %d ended with the last life; %d of 6 levels completed without one\n", n2o_failures ? "FAIL" : "ok  ",
           over, done);
}

/* Special weapons of every kind in the pilot's hands. */
static void weapons(void)
{
    for (int k = 0; k < 9; k++) {
        const plan p = { .stage = k * 3 + 2, .players = (n2o_players)(k % 3), .lives = true, .wild = true, .rng = (uint16_t)(500 + k) };
        CHECK(fly(&p, 60000, 1000).result == N2O_LEVEL_DONE);
    }
    printf("%s  special weapons: 9 games\n", n2o_failures ? "FAIL" : "ok  ");
}

/* Nobody at the controls: three lives, then 200 steps and the fade. */
static void ends(void)
{
    for (int k = 0; k < 6; k++) {
        const plan p = { .stage = 6 + 4 * k, .players = (n2o_players)(k % 3), .difficulty = N2O_HARD, .flyer = FLY_STILL, .rng = (uint16_t)(9 + k) };
        const report r = fly(&p, 60000, -1);
        CHECK(r.result == N2O_GAME_OVER && r.crashes == (p.players == N2O_ONE_PLAYER ? 3 : 6));
        CHECK(!g.tally[0].lives && !g.tally[1].lives && (g.pause_flags & N2O_PAUSE_GAME_OVER));
    }
    printf("%s  six games to the last life\n", n2o_failures ? "FAIL" : "ok  ");
}

static void bonus_stages(void)
{
    int kills = 0;
    for (int k = 0; k < 30; k++) {
        const plan p = { .stage = k, .players = (n2o_players)(k % 3), .bonus = k % 3 ? 1 + k / 3 % 2 : 1, .flyer = k & 1 ? FLY_STILL : FLY_PILOT,
                         .rng = (uint16_t)(70 + k) };
        const report r = fly(&p, 60000, 400);
        kills += r.kills;
        CHECK(r.result == N2O_BONUS_DONE && r.crashes == 0 && g.tally[p.bonus - 1].lives == 3);
        CHECK(!n2o_object_active(&g.objects[2 - p.bonus]));
    }
    printf("%s  30 bonus stages, %d eggs shot\n", n2o_failures ? "FAIL" : "ok  ", kills);
}

/* One game through both laps, with the bonus stages its stars open. */
static void whole_game(n2o_players players)
{
    const plan p = { .players = players, .lives = true, .rng = 4321 };
    hands h = { .r = 5 };
    report r = { 0 };
    int stages = 0, bonus_stages = 0, steps = 0;
    CHECK(begin(&g, &p));
    while (stages < 30) {
        n2o_input in[2];
        int left = 60000;
        for (; left && n2o_play_result(&g) == N2O_GOING; left--, steps++) {
            press(&g, &p, &h, steps, in);
            n2o_step(&g, in);
            if (!sound_state(&g, &r))
                return;
        }
        CHECK(left);
        if (!left)
            return;
        const int stage = g.stage;
        int bonus = 0;
        if (n2o_play_result(&g) == N2O_LEVEL_DONE) {
            stages++;
            for (int who = 1; who >= 0; who--)
                if (g.tally[who].lives && g.tally[who].stars >= N2O_STARS_BONUS)
                    bonus = who + 1;
        }
        const int32_t score = g.tally[0].score;
        if (bonus) {
            n2o_star_add(&g, bonus - 1, -N2O_STARS_MAX);
            bonus_stages++;
            CHECK(n2o_play_next(&g, stage, bonus));
        } else if (stage < 29) {
            CHECK(n2o_play_next(&g, stage + 1, 0));
        }
        CHECK(g.tally[0].score == score);
    }
    printf("%s  a whole game, players %d: 30 stages and %d bonus stages in %d steps, %d points\n", n2o_failures ? "FAIL" : "ok  ", players,
           bonus_stages, steps, (int)(g.tally[0].score + g.tally[1].score));
}

/* Behind the title: no score, no end, the level starts again. */
static void title(void)
{
    const plan p = { .rng = 3 };
    const n2o_input none[2] = { { 0 }, { 0 } };
    report r = { 0 };
    int restarts = 0, eggs = 0;
    CHECK(begin(&g, &p));
    n2o_attract_set(&g, true);
    for (int i = 0; i < 30000; i++) {
        n2o_step(&g, none);
        if (!sound_state(&g, &r))
            return;
        restarts += g.eggs_left > eggs;
        eggs = g.eggs_left;
        CHECK(g.state == N2O_STATE_TITLE && g.tally[0].score == 0 && g.tally[0].stars == 0 && g.tally[0].lives);
    }
    CHECK(restarts > 1 && r.kills > 50);
    n2o_attract_set(&g, false);
    n2o_step(&g, none);
    CHECK(g.state == N2O_STATE_MENU && n2o_play_result(&g) == N2O_GOING);
    printf("%s  the title's tube: %d kills, started %d times\n", n2o_failures ? "FAIL" : "ok  ", r.kills, restarts);
}

/* What freezes the game, and the help that waits for things to come into view. */
static void pausing(void)
{
    const plan p = { .rng = 8, .lives = true };
    n2o_input in[2] = { { 0 }, { 0 } };
    int popups = 0;
    CHECK(begin(&g, &p));
    g.help_code = 0;
    memset(g.help_seen, 0, sizeof g.help_seen);
    for (int i = 0; i < 6000 && n2o_play_result(&g) == N2O_GOING; i++) {
        in[0].held = in[0].pressed = n2o_pilot(&g, 0);
        n2o_step(&g, in);
        if (!(g.pause_flags & N2O_PAUSE_HELP))
            continue;
        const int32_t clock = g.clock, z = g.objects[0].z;
        CHECK(g.help_code > 0 && g.help_code < 44 && g.help_seen[g.help_code] && g.help_slot >= -1);
        n2o_step(&g, in);
        CHECK(g.state == N2O_STATE_MENU || (g.clock == clock && g.objects[0].z == z && g.event_count == 0));    /* the fly-in goes on */
        n2o_help_done(&g);
        CHECK(g.help_code == 0 && g.pause_flags == 0);
        popups++;
    }
    CHECK(popups > 3);
    CHECK(begin(&g, &p));
    n2o_pause_set(&g, N2O_PAUSE_PAUSED, true);
    copy = g;
    n2o_step(&g, in);
    CHECK(memcmp(&g, &copy, offsetof(n2o_game, events)) == 0);
    n2o_pause_set(&g, N2O_PAUSE_PAUSED, false);
    n2o_step(&g, in);
    CHECK(g.clock == copy.clock + 1);
    printf("%s  pause and %d help popups\n", n2o_failures ? "FAIL" : "ok  ", popups);
}

int main(int argc, char **argv)
{
    const char *how = argc > 1 ? argv[1] : getenv("N2O_PLAY");
    verbose = how && strchr(how, 'v');
    if (!n2o_diff_available()) {
        printf("SKIP  whole games: no disc (disc/n2o.cue)\n");
        return 0;
    }
    every_stage(how && strstr(how, "all"));
    printf("%s  %d games, %d levels completed\n", n2o_failures ? "FAIL" : "ok  ", games, completed);
    weapons();
    scripts();
    ends();
    bonus_stages();
    whole_game(N2O_ONE_PLAYER);
    whole_game(N2O_TWO_SPLIT);
    title();
    pausing();
    {
        printf("      kinds of object that never appeared:");
        for (int t = 1; t < N2O_T_COUNT; t++)
            if (!seen_types[t] && !n2o_type_is_effect(t))
                printf(" %02X", t);
        printf("\n");
    }
    printf("%s: play, %d failed\n", n2o_failures ? "FAIL" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
