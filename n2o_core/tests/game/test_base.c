/* Module 1: against the original where the disc is, and plain tests that need nothing. */
#include "diff.h"
#include "n2o/game/events.h"
#include "n2o/game/path.h"

#include <stdlib.h>
#include <string.h>

static bool near(float a, float b, float tolerance) { return fabsf(a - b) <= tolerance; }
static float distance(n2o_vec3 a, n2o_vec3 b) { const n2o_vec3 d = n2o_sub(a, b); return sqrtf(n2o_dot(d, d)); }
static void report(const char *name, int cases, int bad)
{
    printf("%s  %-20s %d cases, %d differ\n", bad ? "FAIL" : "ok  ", name, cases, bad);
    n2o_failures += bad;
}

/* ---------------------------------------------------------------- against the original */

static void maths(void)
{
    const n2o_tables *t = &n2o_diff_data()->tables;
    int n, bad = 0;
    const int32_t *r = n2o_diff_rows("sine", 2, &n);
    for (int i = 0; i < n; i++)
        bad += t->sine[i] != r[2 * i] || n2o_cos(t, i) != r[2 * i + 1];
    r = n2o_diff_rows("atan", 1, &n);
    for (int i = 0; i < n; i++)
        bad += t->atan[i] != r[i];
    r = n2o_diff_rows("root", 1, &n);
    for (int i = 0; i < n; i++)
        bad += t->root[i] != r[i];
    report("computed tables", 4096 + 1024 + 192, bad);
    bad = 0;
    r = n2o_diff_rows("maths", 6, &n);
    for (int i = 0; i < n; i++, r += 6)
        bad += n2o_atan2(t, r[0], r[1]) != r[2] || n2o_sqrt(t, r[3]) != r[4] || (uint16_t)n2o_sin(t, r[0]) != r[5];
    report("atan2 sqrt sin", n, bad);
    bad = 0;
    static n2o_game g;
    r = n2o_diff_rows("random", 5, &n);
    for (int i = 0; i < n; i++, r += 5) {
        g.rng = (uint16_t)r[0];
        g.seed = (uint16_t)r[2];
        bad += n2o_rand(&g) != r[1] || n2o_seed_next(&g) != r[3] || g.seed != r[4] || g.rng != r[1];
    }
    report("random", n, bad);
}

static int32_t load(n2o_game *g, const n2o_diff_case *c)
{
    return n2o_level_load(g, c->arg[0], c->arg[1], (n2o_difficulty)c->arg[2]);
}
static int32_t reset(n2o_game *g, const n2o_diff_case *c) { (void)c; n2o_level_reset(g); return 0; }
static int32_t wave(n2o_game *g, const n2o_diff_case *c) { (void)c; n2o_wave_reset(g); return 0; }
static int32_t widths(n2o_game *g, const n2o_diff_case *c) { (void)c; n2o_widths_update(g); return 0; }
static int32_t object_new(n2o_game *g, const n2o_diff_case *c)
{
    return n2o_diff_address(g, n2o_object_new(g, c->arg[2], c->arg[3]));
}
static int32_t animate(n2o_game *g, const n2o_diff_case *c)
{
    (void)c;
    n2o_level_animate(g);
    for (uint32_t tile = 224; tile < 256; tile++) {         /* the original moves the pictures, we the number */
        const uint32_t shown = (uint32_t)n2o_tile_now((int)tile, g->tile_phase), group = 0x3BEC + 8 * (tile & ~3u);
        if (n2o_diff_before(group, 4) != 0)
            CHECK(n2o_diff_after(0x3BEC + 8 * tile, 4) == n2o_diff_before(0x3BEC + 8 * shown, 4) &&
                  n2o_diff_after(0x43EC + 8 * tile, 4) == n2o_diff_before(0x43EC + 8 * shown, 4));
    }
    return 0;
}

static void places(void)
{
    static n2o_game g;
    int n, bad = 0;
    const int32_t *r = n2o_diff_rows("places", 5, &n);
    n2o_game_init(&g, n2o_diff_data(), 1);
    for (int i = 0; i < n; i++, r += 5) {
        CHECK(n2o_level_load(&g, r[0], r[1], N2O_HARD));
        bad += n2o_lane_at(&g, r[2], r[3]).radius != r[4];
    }
    report("lane_at in camera", n, bad);
}

static void lanes(void)
{
    static n2o_game g;
    int n, bad = 0, stage = -1, bonus = -1;
    const int32_t *r = n2o_diff_rows("lanes", 14, &n);
    n2o_game_init(&g, n2o_diff_data(), 1);
    for (int i = 0; i < n; i++, r += 14) {
        if (r[0] != stage || r[1] != bonus)
            CHECK(n2o_level_load(&g, stage = r[0], bonus = r[1], N2O_NORMAL));
        const n2o_ring *a = &g.ring[r[2]], *b = &g.ring[r[3]];
        const n2o_lane one = n2o_lane_lookup(a, r[4]), two = n2o_lane_blend(a, b, r[4], r[5]);
        const bool same = one.angle == r[6] && one.radius == r[7] && one.facing == r[8] && two.angle == r[9] &&
                          two.radius == r[10] && two.facing == r[11] && n2o_lane_to_angle(a, r[4]) == r[12] &&
                          n2o_lane_radius(a, r[4]) == r[13];
        if (!same && bad++ < 5)
            printf("  lanes row %d (stage %d bonus %d rings %d %d lane %d share %d): %d %d %d, original %d %d %d\n", i, r[0], r[1],
                   r[2], r[3], r[4], r[5], one.angle, one.radius, one.facing, r[6], r[7], r[8]);
    }
    report("lanes", n, bad);
}

/* The original walks 25 rings in 4.12 fixed point, rounding down at each: its axes shrink by up to two units a ring.
 * Ours may differ by that much. */
static void paths(void)
{
    static n2o_game g;
    int n, bad = 0, stage = -1, bonus = -1;
    const int32_t *r = n2o_diff_rows("paths", 17, &n);
    float turn = 0.0f, place = 0.0f;
    n2o_game_init(&g, n2o_diff_data(), 1);
    for (int i = 0; i < n; i++, r += 17) {
        if (r[0] != stage || r[1] != bonus) {
            g.swing_phase = 0;
            CHECK(n2o_level_load(&g, stage = r[0], bonus = r[1], (n2o_difficulty)r[2]));
        }
        const n2o_frame from = n2o_path_at(&g, (float)((r[3] - 1) * 512)), at = n2o_path_at(&g, (float)(r[4] * 512));
        const n2o_vec3 base[3] = { from.right, n2o_scale(from.up, -1.0f), from.fwd };       /* y down, as there */
        const n2o_vec3 axis[3] = { at.right, n2o_scale(at.up, -1.0f), at.fwd };
        float t = 0.0f, p = 0.0f;
        for (int row = 0; row < 3; row++) {
            for (int column = 0; column < 3; column++)
                t = fmaxf(t, fabsf(n2o_dot(base[row], axis[column]) * 4096.0f - (float)r[5 + 3 * row + column]));
            p = fmaxf(p, fabsf(n2o_dot(base[row], n2o_sub(at.pos, from.pos)) - (float)r[14 + row]));
        }
        turn = fmaxf(turn, t);
        place = fmaxf(place, p);
        const float rings = (float)(r[4] - r[3] + 1);
        bad += t > 12.0f + 2.0f * rings || p > 12.0f + 2.0f * rings;
    }
    printf("      paths: at most %d / 4096 of an axis and %d of 12800 units apart after up to 25 rings\n", (int)ceilf(turn), (int)ceilf(place));
    report("paths", n, bad);
}

/* ---------------------------------------------------------------- without the disc */

static void arithmetic(void)
{
    static n2o_game g;
    g.tube_length = 192 * 512;
    CHECK(n2o_wrap(&g, -1) == g.tube_length - 1 && n2o_wrap(&g, g.tube_length) == 0 && n2o_wrap(&g, 5) == 5);
    CHECK(n2o_ahead(&g, g.tube_length - 10, 10) == 20 && n2o_ahead(&g, 10, g.tube_length - 10) == g.tube_length - 20);
    CHECK(n2o_gap(&g, g.tube_length - 10, 10) == 20 && n2o_gap(&g, 10, g.tube_length - 10) == -20);
    CHECK(n2o_lane_gap(4090, 10) == 16 && n2o_lane_gap(10, 4090) == -16 && n2o_lane_gap(0, 2048) == -2048);
    CHECK(near(n2o_z_lerp(&g, g.tube_length - 10, 10, 0.25f), -5.0f, 0.01f) && n2o_z_lerp(&g, 90, 10, 1.0f) == 10.0f);
    CHECK(near(n2o_lane_lerp(4090, 10, 0.5f), 2.0f, 0.01f) && n2o_lane_lerp(4090, 10, 1.0f) == 10.0f);
    CHECK(near(n2o_near(&g, 10.0f, (float)g.tube_length - 10.0f), (float)g.tube_length + 10.0f, 0.01f));
}

static void pool_and_events(void)
{
    static n2o_game g;
    n2o_game_init(&g, NULL, 7);
    g.tube_length = 192 * 512;
    n2o_object *a = n2o_object_new(&g, N2O_POOL_COIN);
    CHECK(a == &g.objects[130] && n2o_object_new(&g, N2O_POOL_COIN) == a);      /* nothing is taken until it is active */
    const uint8_t serial = a->serial;
    a->flags = N2O_F_ACTIVE;
    CHECK(n2o_object_new(&g, N2O_POOL_COIN) == &g.objects[131]);
    for (int i = 130; i < 136; i++)
        g.objects[i].flags = N2O_F_ACTIVE;
    CHECK(n2o_object_new(&g, N2O_POOL_COIN) == NULL);
    n2o_object_free(a);
    CHECK(n2o_object_new(&g, N2O_POOL_COIN) == a && a->serial != serial);
    CHECK(n2o_type_is_effect(N2O_T_FX_WASP) && !n2o_type_is_effect(N2O_T_OFFSPRING_BORN) && !n2o_type_is_effect(N2O_T_EGG));

    a->z = 1234;
    a->lane = 4096 + 5;
    n2o_emit_sound_at(&g, N2O_SND_COIN, N2O_HOW_AT, a);
    n2o_emit_effect_at(&g, N2O_T_FX_SPRAY, -8, -1, 1, 77);
    n2o_emit_popup(&g, N2O_POPUP_ANTS, 130000, 1, 0x1E00);
    CHECK(g.event_count == 3 && g.events[0].slot == 130 && g.events[0].z == 1234 && g.events[0].lane == 5);
    CHECK(g.events[1].z == g.tube_length - 8 && g.events[1].lane == 4095 && g.events[1].slot == N2O_NO_SLOT && g.events[1].who == 1);
    CHECK(g.events[2].b == 130000 && g.events[2].z == 0x1E00);
    for (int i = 0; i < N2O_EVENTS_MAX; i++)
        n2o_emit_rumble(&g, 0, 1, 8);
    CHECK(g.event_count == N2O_EVENTS_MAX && g.events_lost == 3);
    n2o_events_clear(&g);
    CHECK(g.event_count == 0 && g.events_lost == 0);
}

/* A made-up tube: round, bending, with two cross-sections, a scaled ring and marked panels. */
enum { RINGS = 192, AT = 16, BLOCK = AT + 0x1608 + RINGS * 136 };
static uint8_t *made_up(void)
{
    uint8_t *b = calloc(1, BLOCK);
    b[8] = AT;
    b[AT] = RINGS;
    for (int s = 0; s < 16; s++)
        for (int i = 0; i < 16; i++) {      /* lanes grow to the left from the floor, as on the disc */
            const float a = N2O_TAU * (float)i / 16.0f, size = s == 14 ? 60.0f : 100.0f;
            b[AT + 4 + 32 * s + 2 * i] = (uint8_t)(int8_t)(-size * sinf(a));
            b[AT + 5 + 32 * s + 2 * i] = (uint8_t)(int8_t)(size * cosf(a));
        }
    for (int k = 0; k < RINGS; k++) {
        uint8_t *segment = b + AT + 0x1608 + 8 * k, *row = b + AT + 0x1608 + 8 * RINGS + 128 * k;
        segment[0] = (uint8_t)(k % 7 - 3);
        segment[1] = (uint8_t)(k % 5 - 1);
        segment[2] = (uint8_t)(k % 3 - 1);
        segment[3] = k == 20 ? 192 : 128;
        segment[4] = k >= 40 && k < 50 ? 14 : 0;
        for (int i = 0; i < 16; i++) {
            row[8 * i] = (uint8_t)k;        /* the ring's colour */
            row[8 * i + 3] = k == 7 ? 1 : 0;
            row[8 * i + 4] = (uint8_t)k;    /* the space's tile */
            row[8 * i + 5] = 1;
        }
    }
    return b;
}

static void made_up_tube(void)
{
    static n2o_data d, r;
    static n2o_game g;
    uint8_t *block = made_up();
    n2o_data_init(&d, NULL);
    n2o_data_init(&r, NULL);
    CHECK(n2o_sin(&d.tables, 1024) == 4096 && n2o_sin(&d.tables, -1024) == -4096 && n2o_cos(&d.tables, 4096) == 4096);
    CHECK(n2o_atan2(&d.tables, 0, 5) == 0 && n2o_atan2(&d.tables, 5, 0) == 1024 && n2o_atan2(&d.tables, 0, -5) == 2048);
    for (uint32_t cut = 0; cut < BLOCK; cut += cut < 0x1700 ? 97 : 4999)
        CHECK(!n2o_level_parse(&d.level, &d.tables, block, cut, 3, false, N2O_NORMAL));
    CHECK(!n2o_level_parse(&d.level, &d.tables, block, BLOCK, 30, false, N2O_NORMAL));
    CHECK(n2o_level_parse(&d.level, &d.tables, block, BLOCK, 12, false, N2O_NORMAL));
    CHECK(n2o_level_parse(&r.level, &r.tables, block, BLOCK, 12, true, N2O_NORMAL));
    CHECK(d.level.floor_lane == d.level.ring[0].lane[0] && d.level.segment[39].shapes == 0xE0 && d.level.segment[49].shapes == 0x0E);
    /* Reversed: colours follow the rings, tiles and flags the spaces between them, and tiles are mirrored. */
    for (int k = 0; k < RINGS; k++) {
        const n2o_panel *p = r.level.panel[k];
        CHECK(p->color[0] == RINGS - 1 - k && p->tile == (2 * RINGS - 2 - k) % RINGS && p->flags == (p->tile == 7) && p->flip == 3);
        CHECK(r.level.segment[k].turn_x == d.level.segment[RINGS - 1 - k].turn_x);
        CHECK(r.level.segment[k].shapes >> 4 == (r.level.segment[(k + 1) % RINGS].shapes & 15));
    }

    n2o_game_init(&g, &d, 1);
    CHECK(!n2o_level_load(&g, 0, 0, N2O_NORMAL));                               /* no pack */
    g.segments = RINGS;
    g.tube_length = RINGS * 512;
    memcpy(g.ring, d.level.ring, sizeof g.ring);
    memcpy(g.shape, d.level.shape, sizeof g.shape);
    for (int mode = 0; mode < 2; mode++) {
        if (mode) {
            g.tube_mode = N2O_TUBE_SWING;
            g.swing = 9;
            n2o_path_swing(&g);
        }
        n2o_vec3 last = n2o_path_at(&g, -5120.0f).pos;
        for (int s = -99; s < (RINGS + 10) * 10; s++) {                         /* even, over both seams */
            const n2o_frame f = n2o_path_at(&g, (float)s * 51.2f);
            CHECK(near(distance(f.pos, last), 51.2f, 0.4f) && near(n2o_dot(f.up, f.fwd), 0.0f, 1e-3f));
            CHECK(distance(n2o_cross(f.fwd, f.right), f.up) < 1e-3f);
            last = f.pos;
        }
        for (int k = 0; k + 1 < RINGS; k++) {                                   /* on every ring, leaving along its axis */
            const n2o_frame a = n2o_path_at(&g, (float)(k * 512)), b = n2o_path_at(&g, (float)(k * 512 + 512));
            CHECK(distance(b.pos, n2o_add(a.pos, n2o_scale(a.fwd, 512.0f))) < 0.2f);
            if (!mode || k < 115)
                CHECK(distance(a.pos, d.level.frame[k].pos) == 0.0f);
        }
    }
    CHECK(n2o_turn_y(&g, 115) == 9 && n2o_turn_y(&g, 123) == -9 && n2o_turn_y(&g, 146) == 9 && n2o_turn_y(&g, 147) == d.level.segment[147].turn_y);

    /* The wall in floats: continuous, near the whole-number answer, right side up. */
    n2o_wall before = n2o_wall_at(&g, 0.0f, 4095.99f);
    for (int s = 0; s < 4096 * 4; s++) {
        const float lane = (float)s / 4.0f, z = (float)(s % 97) * 1000.0f;
        const n2o_wall w = n2o_wall_at(&g, 0.0f, lane), w2 = n2o_wall_at(&g, z, lane);
        const n2o_lane whole = n2o_lane_at(&g, (int32_t)z, (int)lane);
        CHECK(near(n2o_lerp_angle(before.angle, w.angle, 1.0f - 1e-6f), before.angle, 0.01f) && near(w.radius, before.radius, 1.0f));
        CHECK(fabsf(n2o_lerp_angle(0.0f, w.facing - before.facing, 0.999f)) < 0.01f);
        if (s % 4 == 0) {
            CHECK(near(w2.radius, (float)whole.radius, 4.0f));
            CHECK(fabsf(n2o_lerp_angle(0.0f, w2.angle + (float)whole.angle * N2O_TAU / 4096.0f, 0.999f)) < 0.004f);
            CHECK(fabsf(n2o_lerp_angle(0.0f, w2.facing + (float)whole.facing * N2O_TAU / 4096.0f, 0.999f)) < 0.004f);
        }
        before = w;
    }
    const n2o_frame p = n2o_path_at(&g, 0.0f), floor_place = n2o_place_at(&g, 0.0f, (float)d.level.floor_lane, 100.0f);
    CHECK(n2o_dot(floor_place.up, p.up) > 0.95f && near(n2o_dot(n2o_sub(floor_place.pos, p.pos), p.up), -700.0f, 12.0f));
    const n2o_frame right = n2o_place_at(&g, 0.0f, (float)((d.level.floor_lane - 512) & 4095), 0.0f);
    CHECK(n2o_dot(n2o_sub(right.pos, p.pos), p.right) > 400.0f && n2o_dot(right.up, p.right) < -0.5f);     /* right makes a lane smaller */
    free(block);
}

static void every_level(void)
{
    static n2o_game g;
    n2o_game_init(&g, n2o_diff_data(), 1);
    for (int stage = 0; stage < 30; stage++)
        for (int bonus = 0; bonus < 2; bonus++) {
            CHECK(n2o_level_load(&g, stage, bonus, N2O_HARD));
            for (int i = 0; i < 400; i++) {
                const float z = (float)((i * 7919) % g.tube_length), lane = (float)((i * 1237) % 4096);
                const n2o_lane whole = n2o_lane_at(&g, (int32_t)z, (int)lane);
                const n2o_wall w = n2o_wall_at(&g, z, lane);
                /* The original rounds the ring scale to 1/128, and drops it altogether after a ring without one. */
                const n2o_segment *s = &g.data->level.segment[(int)z / 512];
                CHECK(s->scale == 0 || near(w.radius, (float)whole.radius, 4.0f + w.radius / 64.0f));
                CHECK(fabsf(n2o_lerp_angle(0.0f, w.angle + (float)whole.angle * N2O_TAU / 4096.0f, 0.999f)) < 0.006f);
            }
        }
    n2o_level_request(&g, 17);
    CHECK(n2o_level_run_request(&g) && g.stage == 17 && g.data->level.reversed && g.request == 0 && !n2o_level_run_request(&g));
    CHECK(!n2o_level_load(&g, -1, 0, N2O_NORMAL));
}

int main(void)
{
    arithmetic();
    pool_and_events();
    made_up_tube();
    printf("%s  plain tests\n", n2o_failures ? "FAIL" : "ok  ");
    if (!n2o_diff_available()) {
        printf("SKIP  comparison with the original: no disc (disc/n2o.cue)\n");
        return n2o_failures != 0;
    }
    maths();
    n2o_diff_run("object_new", object_new, N2O_DIFF_OBJECT, "");
    n2o_diff_run("widths", widths, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("wave_reset", wave, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("level_reset", reset, N2O_DIFF_NO_RESULT, "");
    n2o_diff_run("level_load", load, N2O_DIFF_NO_RESULT, "");
    /* What the rest of 80033690 does with an empty pool belongs to the rules. */
    n2o_diff_run("level_animate", animate, N2O_DIFF_NO_RESULT, "ticks alive wave_clock drill_timer larvae caterpillars");
    lanes();
    places();
    {
        const int before = n2o_failures;
        every_level();
        printf("%s  every level\n", n2o_failures > before ? "FAIL" : "ok  ");
    }
    paths();
    printf("%s: base, %d failed\n", n2o_failures ? "FAIL" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
