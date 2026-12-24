/* Module 3: against the original where the disc is, and plain tests that need nothing. The sources are included here under
 * other names, so that what they call in modules 4 and 5 can be written down instead. */
#define n2o_kill note_kill
#define n2o_kill_wall note_kill_wall
#define n2o_caterpillar_split note_split
#define n2o_fire tested_fire
#define n2o_shot_step tested_shot_step
#define n2o_firewall_step tested_firewall_step
#define n2o_weapon_give tested_weapon_give
#define n2o_weapon_shots tested_weapon_shots
#define n2o_weapon_reset tested_weapon_reset
#define n2o_stock_add tested_stock_add
#define n2o_hit_test tested_hit_test
#include "../../src/game/weapon.c"
#include "../../src/game/shot.c"
#include "../../src/game/firewall.c"

#include "play_check.h"

typedef struct { int split, slot, mode; } noted;
static noted notes[N2O_OBJECTS * 2];
static int note_count;

static void note(int split, int slot, int mode)
{
    if (note_count < N2O_OBJECTS * 2)
        notes[note_count++] = (noted){ split, slot, mode };
}
/* As gen_weapon.py's stand-in. */
static void killed(n2o_game *g, n2o_object *o, int mode)
{
    note(0, n2o_object_slot(g, o), mode);
    if (o->boss && o->health > 1)
        o->health--;
    else
        n2o_object_free(o);
}
void note_kill(n2o_game *g, n2o_object *o, int who, bool special) { killed(g, o, who | (special ? 4 : 0)); }
void note_kill_wall(n2o_game *g, n2o_object *o, int who) { killed(g, o, who | 2); }
void note_split(n2o_game *g, int id) { (void)g; note(1, id, 0); }

static void check_kills(const n2o_game *g, const n2o_diff_case *c)
{
    int at = 0;
    for (int i = 0; i < c->calls; i++) {
        const n2o_diff_call *call = &c->call[i];
        const bool split = call->address == 0x8003CE00;
        if (!split && call->address != 0x8003CF7C)
            continue;
        const noted *n = &notes[at++];
        const bool same = at <= note_count && n->split == split &&
                          (split ? (int16_t)n->slot == (int16_t)call->arg[1]
                                 : n2o_diff_address(g, &g->objects[n->slot]) == (int32_t)call->arg[1] && n->mode == (int)call->arg[2]);
        if (!same && play_differences++ < 5)
            printf("    kill %d differs: slot %d mode %d\n", at, n->slot, n->mode);
    }
    if (at != note_count && c->calls < 32 && play_differences++ < 5)
        printf("    %d kills, original %d\n", note_count, at);
}

static void read_targets(n2o_game *g)
{
    for (int i = 0; i < 4; i++) {
        const uint32_t p = n2o_diff_before(0x8008EEE8u + 4 * (uint32_t)i, 4);
        g->spare[3][i] = p ? n2o_object_slot(g, n2o_diff_object(g, (int32_t)p)) : 0;
    }
}
static void check_targets(const n2o_game *g)
{
    for (int i = 0; i < 4; i++) {
        const int32_t ours = g->spare[3][i] ? n2o_diff_address(g, &g->objects[g->spare[3][i]]) : 0;
        if (ours != (int32_t)n2o_diff_after(0x8008EEE8u + 4 * (uint32_t)i, 4) && play_differences++ < 5)
            printf("    homing target %d differs\n", i);
    }
}

static void begin(n2o_game *g)
{
    n2o_events_clear(g);
    note_count = 0;
    read_targets(g);
}
static int hits;
static int32_t finish(n2o_game *g, const n2o_diff_case *c)
{
    check_kills(g, c);
    check_sounds(g, c);
    check_targets(g);
    check_effects(g);
    hits += note_count > 0;
    return 0;
}

static int32_t step(n2o_game *g, const n2o_diff_case *c)
{
    begin(g);
    CHECK(tested_shot_step(g, &g->objects[c->arg[c->count - 1]]));
    return finish(g, c);
}
static int32_t special(n2o_game *g, const n2o_diff_case *c)
{
    begin(g);
    g->options.cheat_weapons = 1;           /* the stock is the caller's in the original */
    CHECK(tested_fire(g, c->arg[2], N2O_FIRE_SPECIAL));
    g->options.cheat_weapons = (uint8_t)n2o_diff_before(0x315, 1);
    return finish(g, c);
}
static int32_t laser_fired(n2o_game *g, const n2o_diff_case *c)
{
    const int who = c->arg[2] == 26;
    begin(g);
    tested_fire(g, who, N2O_FIRE_LASER);
    CHECK(g->player[who].cooldown[N2O_COOL_LASER] == 2 && g->dazzle[g->split ? who : 0] == 5);
    return finish(g, c);
}
static int32_t hit_laser(n2o_game *g, const n2o_diff_case *c)
{
    return n2o_diff_address(g, tested_hit_test(g, &g->objects[5], 200, 700, c->arg[3], (uint16_t)c->arg[4], false));
}
static int32_t hit_special(n2o_game *g, const n2o_diff_case *c)
{
    const int behind = c->arg[3] >> 16 << 1;
    return n2o_diff_address(g, tested_hit_test(g, &g->objects[5], behind, behind + 300, c->arg[3] & 0xFFFF, (uint16_t)c->arg[4], c->arg[5] != 0));
}
static int32_t give(n2o_game *g, const n2o_diff_case *c)
{
    const int32_t *a = &c->arg[c->count - 3];
    tested_weapon_give(g, a[0], a[1], a[2] ? a[2] : tested_weapon_shots(g->player[a[0]].ship, a[1]));
    return 0;
}

static void against_the_original(void)
{
    static const int k_kind[] = { 3, 4, 0x42, 0x43, 0x48, 0x4A, 0x51, 0x5A, 0x5E, 0x66, 0x6B, 0x74 };
    char name[16];
    n2o_diff_run("hit_laser", hit_laser, N2O_DIFF_OBJECT, "");
    n2o_diff_run("hit_special", hit_special, N2O_DIFF_OBJECT, "");
    n2o_diff_run("laser_fire", laser_fired, N2O_DIFF_NO_RESULT, "cooldown dazzle[0] dazzle[1]");
    n2o_diff_run("special_fire", special, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("weapon_give", give, N2O_DIFF_NO_RESULT, "object rng flash");
    for (size_t i = 0; i < sizeof k_kind / sizeof *k_kind; i++) {
        /* 48 and 6B are stepped inside the loop over all objects, whose own clocks belong to the rules. */
        const bool in_loop = k_kind[i] == 0x48 || k_kind[i] == 0x6B;
        snprintf(name, sizeof name, "shot_%02x", (unsigned)k_kind[i]);
        hits = 0;
        n2o_diff_run(name, step, N2O_DIFF_NO_RESULT, in_loop ? "ticks alive wave_clock drill_timer larvae caterpillars tile_timer" : "");
        printf("      %d of them hit something\n", hits);
        CHECK(hits > 0 || k_kind[i] == 0x66);
    }
    if (play_differences)
        printf("FAIL  %d kills, sounds or effects differ\n", play_differences);
    n2o_failures += play_differences;
}

/* ---------------------------------------------------------------- without the disc */

static n2o_game *empty(void)
{
    static n2o_game g;
    n2o_game_init(&g, NULL, 7);
    g.tube_length = 192 * 512;
    g.hit_width = 193;
    g.speed = g.speed_target = 70;
    g.objects[0].type = N2O_T_SHIP1;
    g.objects[1].type = N2O_T_SHIP2;
    g.objects[0].flags = g.objects[1].flags = N2O_F_ACTIVE;
    g.objects[0].z = 5000;
    g.objects[0].lane = 1000;
    note_count = 0;
    return &g;
}
static n2o_object *put(n2o_game *g, int slot, int type, int32_t z, int lane)
{
    n2o_object *o = &g->objects[slot];
    *o = (n2o_object){ .type = (uint8_t)type, .flags = 0x83B, .z = n2o_wrap(g, z), .lane = (uint16_t)(lane & 4095) };
    return o;
}
static void all_shots(n2o_game *g)
{
    for (int i = 2; i < N2O_OBJECTS; i++)
        if (n2o_object_active(&g->objects[i]))
            tested_shot_step(g, &g->objects[i]);
}

static void stock(void)
{
    n2o_game *g = empty();
    n2o_player *p = &g->player[0];
    tested_weapon_give(g, 0, N2O_W_BEAM, 10);
    tested_weapon_give(g, 0, N2O_W_FAN, 8);
    CHECK(p->weapon == N2O_W_FAN && p->ammo == 8 && p->weapon2 == N2O_W_BEAM && p->ammo2 == 10);
    CHECK(tested_fire(g, 0, N2O_FIRE_SWAP) && p->weapon == N2O_W_BEAM && p->ammo2 == 8);
    tested_weapon_give(g, 0, N2O_W_BEAM, 95);
    CHECK(p->ammo == 99);
    p->ammo = 1;
    CHECK(tested_fire(g, 0, N2O_FIRE_SPECIAL) && p->weapon == N2O_W_FAN && p->ammo == 8 && p->ammo2 == 0);  /* the last one */
    CHECK(!tested_fire(g, 0, N2O_FIRE_SPECIAL) && p->cooldown[N2O_COOL_SPECIAL] == 57 && !tested_fire(g, 0, N2O_FIRE_SWAP));
    CHECK(!tested_fire(g, 0, N2O_FIRE_WALL) && !tested_fire(g, 0, N2O_FIRE_SHIELD));
    tested_stock_add(g, 0, 3, 1);
    CHECK(tested_fire(g, 0, N2O_FIRE_WALL) && p->firewalls == 0 && p->cooldown[N2O_COOL_FIREWALL] == 80);
    CHECK(tested_fire(g, 0, N2O_FIRE_SHIELD) && p->shields == 2);
    tested_stock_add(g, 0, -9, 0);
    CHECK(p->shields == 0);
    CHECK(tested_weapon_shots(N2O_SHIP_SPEEDCORE, N2O_W_ORBIT) == 22 && tested_weapon_shots(0, N2O_W_ORBIT) == 15);
    for (int i = 22; i < 136; i++)
        g->objects[i].flags = N2O_F_ACTIVE;
    p->cooldown[N2O_COOL_SPECIAL] = p->cooldown[N2O_COOL_FIREWALL] = 0;
    p->firewalls = 1;
    CHECK(!tested_fire(g, 0, N2O_FIRE_WALL) && p->firewalls == 1);              /* a full pool keeps the firewall */
    CHECK(tested_fire(g, 0, N2O_FIRE_SPECIAL) && p->ammo == 7);                 /* but not the shot */
    tested_weapon_reset(g, 0);
    CHECK(!p->ammo && !p->ammo2 && !p->firewalls);
}

/* Every weapon, from the button to the last trace of it, across the seam. */
static void lives_of_shots(void)
{
    static const int16_t k_last[N2O_WEAPONS] = { 108, 0, 0, 0, 174, 0, 0, 72, 72 };    /* steps until it ends by itself */
    for (int weapon = 0; weapon < N2O_WEAPONS; weapon++) {
        n2o_game *g = empty();
        g->objects[0].z = g->tube_length - 900;
        tested_weapon_give(g, 0, weapon, 5);
        CHECK(tested_fire(g, 0, N2O_FIRE_SPECIAL));
        int steps = 0, left = 1;
        for (; steps < 400 && left; steps++) {
            n2o_events_clear(g);
            all_shots(g);
            left = 0;
            for (int i = 2; i < N2O_OBJECTS; i++) {
                CHECK(g->objects[i].z >= 0 && g->objects[i].z < g->tube_length);
                left += n2o_object_active(&g->objects[i]);
            }
        }
        CHECK(k_last[weapon] ? !left && steps <= k_last[weapon] + 1 : left > 0);
    }
    n2o_game *g = empty();
    CHECK(tested_fire(g, 0, N2O_FIRE_LASER) && n2o_object_active(&g->objects[2]) && g->objects[2].timer == 80);
    for (int i = 0; i < 80; i++)
        all_shots(g);
    CHECK(n2o_object_active(&g->objects[2]) && g->objects[2].z == 5000 + 80 * 195);
    all_shots(g);
    CHECK(!n2o_object_active(&g->objects[2]));
}

static void hits_and_misses(void)
{
    n2o_game *g = empty();
    n2o_object *web = put(g, 40, N2O_T_WEB, 5300, 0);
    web->sub = 0x08;                                                            /* one open sector */
    int closed = 0;
    for (int lane = 0; lane < 4096; lane += 512) {
        g->objects[0].lane = (uint16_t)(lane + 193);
        closed += tested_hit_test(g, &g->objects[0], 200, 700, 193, N2O_F_LASER, false) == web;
    }
    CHECK(closed == 7);
    web->flags = 0;
    put(g, 41, N2O_T_COIN, 5300, 1000);
    g->objects[0].lane = 1000;
    CHECK(tested_hit_test(g, &g->objects[0], 200, 700, 193, N2O_F_LASER, false) == &g->objects[41]);
    CHECK(tested_hit_test(g, &g->objects[0], 200, 700, 193, N2O_F_LASER, true) == NULL);
    g->objects[41].type = N2O_T_BEETLE_BLUE;
    CHECK(tested_hit_test(g, &g->objects[0], 200, 700, 193, N2O_F_SPECIAL, true) == NULL);
    g->objects[41].lane = 1193;
    CHECK(tested_hit_test(g, &g->objects[0], 200, 700, 193, N2O_F_LASER, true) == NULL);
    g->objects[41].lane = 1000 - 193;
    CHECK(tested_hit_test(g, &g->objects[0], 200, 700, 193, N2O_F_LASER, true) == &g->objects[41]);

    /* The firewall takes everything round it, spares coins, and a boss ends its harm. */
    g = empty();
    tested_stock_add(g, 1, 0, 1);
    g->objects[1].z = 100;
    put(g, 40, N2O_T_SCORPION, 100, 3000);
    put(g, 41, N2O_T_COIN, 100, 0);
    put(g, 42, N2O_T_ENEMY_SHOT, -200, 0)->flags = 0x810;
    put(g, 43, N2O_T_SCORPION, 100 + 1200, 0);
    n2o_object *boss = put(g, 44, N2O_T_LAST_BOSS, 100, 0);
    boss->boss = 1;
    boss->health = 9;
    CHECK(tested_fire(g, 1, N2O_FIRE_WALL));
    all_shots(g);
    CHECK(!g->objects[40].flags && g->objects[41].flags && !g->objects[42].flags && g->objects[43].flags);
    CHECK(note_count == 2 && notes[0].mode == 3 && boss->health == 8);
    all_shots(g);
    CHECK(note_count == 2);

    /* The chain stops when nothing more can be removed. */
    g = empty();
    for (int i = 40; i < 90; i++)
        put(g, i, N2O_T_SCORPION, 5300 - 100 * (i - 40), 1000);
    tested_weapon_give(g, 0, N2O_W_CHAIN, 5);
    CHECK(tested_fire(g, 0, N2O_FIRE_SPECIAL));
    all_shots(g);
    CHECK(note_count == 50);
    /* A stationary disc can be touched by a ship. */
    g = empty();
    put(g, 40, N2O_T_SCORPION, 5300, 1000);
    tested_weapon_give(g, 0, N2O_W_DISC, 5);
    tested_fire(g, 0, N2O_FIRE_SPECIAL);
    all_shots(g);
    CHECK(note_count == 1 && g->objects[22].type == N2O_T_DISC_RESTING && (g->objects[22].flags & N2O_F_TOUCH));
}

int main(void)
{
    stock();
    lives_of_shots();
    hits_and_misses();
    printf("%s  plain tests\n", n2o_failures ? "FAIL" : "ok  ");
    if (n2o_diff_available())
        against_the_original();
    else
        printf("SKIP  comparison with the original: no disc (disc/n2o.cue)\n");
    printf("%s: weapon, %d failed\n", n2o_failures ? "FAIL" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
