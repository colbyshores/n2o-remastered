/* The original's block <-> n2o_game, field by field, and the runner. */
#include "diff.h"
#include "n2o/game/path.h"

#include <stdlib.h>
#include <string.h>

#ifndef N2O_DIFF_DIR
#define N2O_DIFF_DIR "build-test/game"
#endif

int n2o_failures;

/* ---------------------------------------------------------------- fields */

typedef struct {
    const char *name;
    uint32_t at;                            /* in the block, or absolute */
    uint8_t old_size, size, is_signed;
    uint16_t count, old_step, step;
    size_t offset;
} field;

#define G0 ((n2o_game *)0)
#define O0 ((n2o_object *)0)
#define P0 ((n2o_player *)0)
#define T0 ((n2o_tally *)0)
#define M0 ((n2o_mine_kills *)0)
#define SIGNED(v) ((__typeof__(v))-1 < (__typeof__(v))1)
/* One value, and an array of n (the original's elements `step` bytes apart). */
#define ONE(base, a, bytes, m) { #m, a, bytes, sizeof(base->m), SIGNED(base->m), 1, 0, 0, (size_t)&base->m }
#define MANY(base, a, bytes, m, n, old) { #m, a, bytes, sizeof(base->m[0]), SIGNED(base->m[0]), n, old, sizeof(base->m[0]), (size_t)&base->m }
#define CAMERA(a0, a1, bytes, m) \
    { "camera[0]." #m, a0, bytes, sizeof(G0->camera[0].m), SIGNED(G0->camera[0].m), 1, 0, 0, (size_t)&G0->camera[0].m }, \
    { "camera[1]." #m, a1, bytes, sizeof(G0->camera[1].m), SIGNED(G0->camera[1].m), 1, 0, 0, (size_t)&G0->camera[1].m }

static const field k_game[] = {
    ONE(G0, 0x74, 4, stage), ONE(G0, 0x2F4, 4, difficulty), ONE(G0, 0x368, 2, bonus), ONE(G0, 0x278, 2, tube_mode),
    ONE(G0, 0x320, 4, request), ONE(G0, 0x188, 4, segments), ONE(G0, 0x1C8, 4, tube_length), ONE(G0, 0x18C, 4, perimeter),
    ONE(G0, 0x30C, 4, floor_lane), ONE(G0, 0x36C, 4, range_min), ONE(G0, 0x370, 4, range_max), ONE(G0, 0x192, 2, hit_width),
    ONE(G0, 0x1AC, 2, ship_width), ONE(G0, 0x194, 2, rng), ONE(G0, 0x3C0, 2, seed), ONE(G0, 0x3AA, 2, starfield),
    ONE(G0, 0x256, 2, tile_timer), ONE(G0, 0x8008EED4, 2, morph_shape), ONE(G0, 0x8008EFB8, 4, morph_phase),
    ONE(G0, 0x800911A4, 4, swing_phase),
    ONE(G0, 0x35F, 1, options.lens), ONE(G0, 0x35E, 1, options.roll_locked), ONE(G0, 0x3AD, 1, options.random_eggs),
    ONE(G0, 0x310, 1, options.selectable), ONE(G0, 0x0C, 4, options.hold_fire), ONE(G0, 0x34C, 4, options.tutorial),
    ONE(G0, 0x311, 1, options.cheat_no_reset), ONE(G0, 0x312, 1, options.cheat_water), ONE(G0, 0x313, 1, options.cheat_bonus),
    ONE(G0, 0x314, 1, options.cheat_firewalls), ONE(G0, 0x315, 1, options.cheat_weapons), ONE(G0, 0x316, 1, options.cheat_lives),
    ONE(G0, 0x317, 1, options.cheat_levels),
    ONE(G0, 0x288, 1, state), ONE(G0, 0x289, 1, next_state), ONE(G0, 0x28A, 1, fade), ONE(G0, 0x2D0, 4, flash),
    ONE(G0, 0x308, 4, players), ONE(G0, 0x290, 4, split), ONE(G0, 0x23C, 2, pause_flags), ONE(G0, 0x1C4, 2, attract),
    ONE(G0, 0x28C, 4, autopilot), ONE(G0, 0x2B0, 4, clock), ONE(G0, 0x254, 2, ticks), ONE(G0, 0x8008F604, 2, play_steps),
    ONE(G0, 0x2F8, 4, entry), ONE(G0, 0x1BC, 2, over_time), ONE(G0, 0x384, 2, fall_timer), ONE(G0, 0x386, 2, fall_note),
    ONE(G0, 0x37C, 4, ship_count),
    ONE(G0, 0x78, 4, speed), ONE(G0, 0x7C, 4, speed_target), MANY(G0, 0x3DC, 4, speed_split, 2, 4),
    MANY(G0, 0x3D4, 4, speed_target_split, 2, 4), ONE(G0, 0x3E4, 4, lead), MANY(G0, 0x3B8, 4, advance, 2, 4),
    ONE(G0, 0x19C, 2, kills), ONE(G0, 0x1A0, 2, population), ONE(G0, 0x1A8, 2, enemies_left), ONE(G0, 0x1A4, 2, mines),
    ONE(G0, 0x1C0, 2, alive), ONE(G0, 0x330, 2, eggs_left), ONE(G0, 0x332, 2, eggs_total), ONE(G0, 0x33C, 4, wave_clock),
    ONE(G0, 0x3FC, 4, max_enemies), ONE(G0, 0x328, 4, drill_timer), ONE(G0, 0x334, 4, drill_gap), ONE(G0, 0x338, 4, drills_on),
    ONE(G0, 0x3C8, 4, allow_drills), ONE(G0, 0x3CC, 4, allow_boss), ONE(G0, 0x39C, 4, boss_countdown),
    ONE(G0, 0x31C, 4, mushroom_a), ONE(G0, 0x184, 4, mushroom_b), ONE(G0, 0x40C, 4, boss_warning),
    ONE(G0, 0x414, 4, boss_health), ONE(G0, 0x418, 4, boss_damage), ONE(G0, 0x41C, 4, boss_active),
    ONE(G0, 0x2BC, 4, kills_to_crate), ONE(G0, 0x2E8, 4, larvae), ONE(G0, 0x324, 4, caterpillars), ONE(G0, 0x27E, 2, ant_group),
    ONE(G0, 0x8009119C, 2, caterpillar_id), ONE(G0, 0x180, 4, spawn_view), ONE(G0, 0x3F8, 4, spawn_turn),
    ONE(G0, 0x800911A8, 4, drill_turn), ONE(G0, 0x800911B0, 4, bonus_turn), ONE(G0, 0x374, 4, pickup_timer),
    ONE(G0, 0x378, 4, pickup_gap),
    MANY(G0, 0x230, 2, chain_type, 2, 2), MANY(G0, 0x234, 2, chain, 2, 2), MANY(G0, 0x238, 2, chain_show, 2, 2),
    { "insects", 0x8008F5A0, 1, 1, 0, 84, 1, 1, (size_t)&G0->insects },
    MANY(G0, 0x2EC, 4, skip_bonus, 2, 4), MANY(G0, 0x404, 2, life_flash, 2, 2), ONE(G0, 0x210, 4, hi_score),
    MANY(G0, 0x20, 1, help_seen, 44, 1), ONE(G0, 0x4C, 4, help_code),
    ONE(G0, 0x8008EEC4, 2, zigzag_turn), ONE(G0, 0x8008EEE4, 2, zigzag_step), ONE(G0, 0x80091198, 4, homing_turn),
    ONE(G0, 0x2CC, 4, web_hit),
    CAMERA(0x1D0, 0x298, 4, z), CAMERA(0x1B8, 0x2A0, 4, next_z), CAMERA(0x3E8, 0x3EC, 4, dist), CAMERA(0x3F0, 0x3F4, 4, dist_target),
    CAMERA(0x1B0, 0x29C, 2, to_next), CAMERA(0x1B2, 0x296, 2, radius), CAMERA(0x190, 0x294, 2, roll), CAMERA(0x24E, 0x2AA, 2, y),
    ONE(G0, 0x24C, 2, camera[0].x), ONE(G0, 0x1AE, 2, camera[0].segment), ONE(G0, 0x2AC, 4, camera[1].segment),
    ONE(G0, 0x228, 2, camera_mode), ONE(G0, 0x22A, 2, ships_in_view), ONE(G0, 0x3A4, 4, focus), ONE(G0, 0x3A0, 4, focus_target),
    ONE(G0, 0x252, 2, centre_y), ONE(G0, 0x280, 2, shake), ONE(G0, 0x282, 2, shake_phase), ONE(G0, 0x8008F4CE, 2, graze_side),
    ONE(G0, 0x284, 4, dazzle[0]), ONE(G0, 0x32C, 4, dazzle[1]), ONE(G0, 0x8008EB70, 4, attract_memory),
    ONE(G0, 0x8008EEC0, 2, player[0].laser_repeat), ONE(G0, 0x8008EEC2, 2, player[1].laser_repeat),
    ONE(G0, 0x2548, 2, player[0].screen_x), ONE(G0, 0x254A, 2, player[0].screen_y),
    ONE(G0, 0x2568, 2, player[1].screen_x), ONE(G0, 0x256A, 2, player[1].screen_y),
    { "shape", 0x37EC, 2, 2, 1, 512, 2, 2, (size_t)&G0->shape }, { "ring", 0x534, 2, 2, 0, 2048, 2, 2, (size_t)&G0->ring },
};
static const field k_player[] = {
    ONE(P0, 0x00, 4, step), ONE(P0, 0x04, 4, brake_lag), ONE(P0, 0x08, 4, brake_rate), ONE(P0, 0x0C, 4, brake_locked),
    ONE(P0, 0x10, 4, crash_lag), MANY(P0, 0x14, 1, cooldown, 4, 1), ONE(P0, 0x18, 4, roll), ONE(P0, 0x1C, 2, shield_time),
    ONE(P0, 0x1E, 1, ship), ONE(P0, 0x1F, 1, engine), ONE(P0, 0x20, 2, lean), ONE(P0, 0x28, 4, z), ONE(P0, 0x2C, 4, jump),
    ONE(P0, 0x31, 1, shields), ONE(P0, 0x32, 1, firewalls), ONE(P0, 0x33, 1, ammo), ONE(P0, 0x34, 1, weapon),
    ONE(P0, 0x35, 1, ammo2), ONE(P0, 0x36, 1, weapon2), ONE(P0, 0x38, 4, brake_limit), ONE(P0, 0x3C, 4, turn),
    ONE(P0, 0x6C, 1, cocoon_turn), ONE(P0, 0x6D, 1, cocoon_bonus), ONE(P0, 0x6E, 1, wasp_bonus), ONE(P0, 0x6F, 1, ant_bonus),
    ONE(P0, 0x70, 4, camera_kick), ONE(P0, 0x74, 1, caterpillar_bonus), ONE(P0, 0x75, 1, auto_zoom), ONE(P0, 0x76, 2, zoom_target),
    MANY(P0, 0x78, 2, cocoon_time, 2, 2), ONE(P0, 0x7C, 2, lane), ONE(P0, 0x7E, 1, web_bonus),
};
static const field k_tally[] = {
    ONE(T0, 0x00, 4, score), ONE(T0, 0x04, 4, coins), ONE(T0, 0x14, 1, lives), ONE(T0, 0x15, 1, lives_shown), ONE(T0, 0x16, 1, stars),
};
static const field k_mine_kills[] = {
    ONE(M0, 0, 1, count), ONE(M0, 1, 1, bonus), ONE(M0, 2, 2, index), MANY(M0, 4, 2, time, 5, 2),
};
static const field k_object[] = {
    ONE(O0, 0x04, 1, type), ONE(O0, 0x05, 1, sub), ONE(O0, 0x06, 2, flags), ONE(O0, 0x08, 2, timer), ONE(O0, 0x0A, 2, state),
    ONE(O0, 0x0C, 2, model), ONE(O0, 0x0E, 1, boss), ONE(O0, 0x0F, 1, health), ONE(O0, 0x10, 2, a10), ONE(O0, 0x12, 1, a12),
    ONE(O0, 0x13, 1, view), ONE(O0, 0x14, 4, z), ONE(O0, 0x18, 2, lane), ONE(O0, 0x1A, 2, link),
};
#define N(a) (int)(sizeof(a) / sizeof(a)[0])
static const struct { const char *name; const field *fields; int fields_count, count; uint32_t at, old_step; size_t offset, step; } k_group[] = {
    { "", k_game, N(k_game), 1, 0, 0, 0, 0 },
    { "player", k_player, N(k_player), 2, 0x80, 0x80, offsetof(n2o_game, player), sizeof(n2o_player) },
    { "tally", k_tally, N(k_tally), 2, 0x1E0, 0x18, offsetof(n2o_game, tally), sizeof(n2o_tally) },
    { "mine_kills", k_mine_kills, N(k_mine_kills), 2, 0x258, 14, offsetof(n2o_game, mine_kills), sizeof(n2o_mine_kills) },
    { "object", k_object, N(k_object), N2O_OBJECTS, 0x252C, 0x20, offsetof(n2o_game, objects), sizeof(n2o_object) },
};

/* ---------------------------------------------------------------- the original's memory */

#define STATIC_BASE 0x8008E800u
typedef struct { uint8_t block[0x16000], outside[0x2C40]; } image;
static image before, after;

static uint8_t *place(image *m, uint32_t address)
{
    if (address >= N2O_DIFF_GAME && address < N2O_DIFF_GAME + sizeof m->block)
        return m->block + (address - N2O_DIFF_GAME);
    if (address >= STATIC_BASE && address < STATIC_BASE + sizeof m->outside)
        return m->outside + (address - STATIC_BASE);
    fprintf(stderr, "diff.c: %08X is outside the recorded memory\n", address);
    exit(2);
}

static uint32_t peek(image *m, uint32_t at, int bytes)
{
    const uint8_t *p = place(m, at < 0x80000000u ? N2O_DIFF_GAME + at : at);
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++)
        v |= (uint32_t)p[i] << 8 * i;
    return v;
}
uint32_t n2o_diff_before(uint32_t address, int bytes) { return peek(&before, address, bytes); }
uint32_t n2o_diff_after(uint32_t address, int bytes) { return peek(&after, address, bytes); }

n2o_object *n2o_diff_object(n2o_game *g, int32_t address)
{
    return address ? &g->objects[((uint32_t)address - N2O_DIFF_GAME - 0x252C) / 32] : NULL;
}
int32_t n2o_diff_address(const n2o_game *g, const n2o_object *o)
{
    return o ? (int32_t)(N2O_DIFF_GAME + 0x252C + 32u * (uint32_t)n2o_object_slot(g, o)) : 0;
}

static void store(void *to, int size, uint32_t v)
{
    if (size == 1) *(uint8_t *)to = (uint8_t)v;
    else if (size == 2) memcpy(to, &(uint16_t){ (uint16_t)v }, 2);
    else memcpy(to, &v, 4);
}
static uint32_t fetch(const void *from, int size)
{
    uint32_t v = 0;
    memcpy(&v, from, (size_t)size);
    return v;
}

static uint32_t extended(uint32_t v, const field *f)
{
    const int shift = 32 - 8 * f->old_size;
    return f->is_signed ? (uint32_t)((int32_t)(v << shift) >> shift) : v;
}

static void read_state(n2o_game *g)
{
    n2o_data *d = n2o_diff_data();
    n2o_level *l = &d->level;
    n2o_game_init(g, d, 0);
    for (int k = 0; k < N(k_group); k++)
        for (int i = 0; i < k_group[k].count; i++)
            for (const field *f = k_group[k].fields; f < k_group[k].fields + k_group[k].fields_count; f++)
                for (int j = 0; j < f->count; j++)
                    store((uint8_t *)g + k_group[k].offset + (size_t)i * k_group[k].step + f->offset + (size_t)(j * f->step), f->size,
                          extended(peek(&before, f->at + k_group[k].at + (uint32_t)i * k_group[k].old_step + (uint32_t)(j * f->old_step), f->old_size), f));
    /* What a level holds. */
    l->segments = g->segments;
    memcpy(l->segment, before.block + 0x4FEC, sizeof l->segment);
    memcpy(l->panel, before.block + 0x5FEC, sizeof l->panel);
    memcpy(l->shape, g->shape, sizeof l->shape);
    memcpy(l->shape[14], place(&before, 0x8008EF70), sizeof l->shape[14]);
    memcpy(l->ring, g->ring, sizeof l->ring);
    g->swing = l->segment[115].turn_y;
    if (l->segments > 0 && l->segments <= N2O_SEGMENTS_MAX)
        n2o_path_trace(l);
}

static bool ignored(const char *ignore, const char *name)
{
    const size_t n = strlen(name);
    for (const char *p = ignore; n && p && (p = strstr(p, name)); p += n)
        if ((p == ignore || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0))
            return true;
    return false;
}

static int differences(const n2o_game *g, const char *ignore, bool print)
{
    int bad = 0;
    for (int k = 0; k < N(k_group); k++) {
        if (ignored(ignore, k_group[k].name))
            continue;
        for (int i = 0; i < k_group[k].count; i++)
            for (const field *f = k_group[k].fields; f < k_group[k].fields + k_group[k].fields_count; f++) {
                if (ignored(ignore, f->name))
                    continue;
                const int size = f->old_size < f->size ? f->old_size : f->size;
                const uint32_t mask = size == 4 ? 0xFFFFFFFFu : (1u << 8 * size) - 1u;
                for (int j = 0; j < f->count; j++) {
                    const uint32_t at = f->at + k_group[k].at + (uint32_t)i * k_group[k].old_step + (uint32_t)(j * f->old_step);
                    const uint32_t want = peek(&after, at, f->old_size) & mask;
                    const uint32_t got = fetch((const uint8_t *)g + k_group[k].offset + (size_t)i * k_group[k].step + f->offset + (size_t)(j * f->step), f->size) & mask;
                    if (got == want)
                        continue;
                    if (print && bad < 12)
                        printf("    %s%s[%d].%s[%d] (+%X): %d, original %d, before %d\n", k_group[k].name, *k_group[k].name ? "" : "game",
                               i, f->name, j, at, (int32_t)got, (int32_t)want, (int32_t)(peek(&before, at, f->old_size) & mask));
                    bad++;
                }
            }
    }
    if (!ignored(ignore, "level")) {
        const n2o_level *l = &g->data->level;
        for (int i = 0; i < g->segments; i++) {
            n2o_segment s = l->segment[i];
            s.turn_y = (int8_t)n2o_turn_y(g, i);
            if (memcmp(&s, after.block + 0x4FEC + 8 * i, 8) == 0 && memcmp(l->panel[i], after.block + 0x5FEC + 128 * i, 128) == 0)
                continue;
            if (print && bad < 12)
                printf("    level: ring %d differs\n", i);
            bad++;
        }
    }
    return bad;
}

/* ---------------------------------------------------------------- files */

static void *read_file(const char *name, const char *kind, size_t *size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s%s", N2O_DIFF_DIR, name, kind);
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    rewind(f);
    void *data = aligned_alloc(128, (*size + 255) & ~(size_t)127);
    if (!data || fread(data, 1, *size, f) != *size) {
        fprintf(stderr, "cannot read %s\n", path);
        exit(2);
    }
    fclose(f);
    return data;
}

static n2o_data *shared;

bool n2o_diff_available(void)
{
    static bool asked;
    if (!asked) {
        static n2o_data data;
        static n2o_pack pack;
        size_t size;
        void *file = read_file("disc", ".pak", &size);
        asked = true;
        if (file) {
            if (!n2o_pack_open(&pack, file, size) || !n2o_data_init(&data, &pack)) {
                fprintf(stderr, "disc.pak is damaged\n");
                exit(2);
            }
            shared = &data;
        }
    }
    return shared != NULL;
}

n2o_data *n2o_diff_data(void) { return n2o_diff_available() ? shared : NULL; }

const int32_t *n2o_diff_rows(const char *name, int width, int *count)
{
    static struct { char name[32]; uint32_t *data; } loaded[64];
    int i = 0;
    while (i < 63 && loaded[i].data && strcmp(loaded[i].name, name) != 0)
        i++;
    if (!loaded[i].data) {
        size_t size = 0;
        uint32_t *data = read_file(name, ".rows", &size);
        if (!data || size < 8 || size != 8 + 4 * (size_t)data[0] * data[1]) {
            fprintf(stderr, "%s.rows is missing or damaged\n", name);
            exit(2);
        }
        snprintf(loaded[i].name, sizeof loaded[i].name, "%s", name);
        loaded[i].data = data;
    }
    if (loaded[i].data[1] != (uint32_t)width) {
        fprintf(stderr, "%s.rows is %u wide, not %d\n", name, loaded[i].data[1], width);
        exit(2);
    }
    *count = (int)loaded[i].data[0];
    return (const int32_t *)(loaded[i].data + 2);
}

/* The chunks that changed. */
static const uint8_t *apply(const uint8_t *p, image *m)
{
    uint32_t n, at;
    memcpy(&n, p, 4);
    for (p += 4; n; n--, p += 68) {
        memcpy(&at, p, 4);
        memcpy(place(m, at), p + 4, 64);
    }
    return p;
}

int n2o_diff_run(const char *name, n2o_diff_fn fn, n2o_diff_result kind, const char *ignore)
{
    static n2o_game g;
    size_t size;
    uint8_t *data = read_file(name, ".cases", &size);
    if (!data) {
        printf("FAIL  %-20s no such cases\n", name);
        n2o_failures++;
        return 1;
    }
    int cases = 0, bad = 0;
    memset(&before, 0, sizeof before);
    for (const uint8_t *p = data; p < data + size; cases++) {
        uint32_t head[4];
        n2o_diff_case c = { 0 };
        memcpy(head, p, sizeof head);
        p += sizeof head;
        if (head[0] != 0x4E324F43u || head[1] > 16 || head[3] > 32) {
            fprintf(stderr, "%s.cases is damaged\n", name);
            exit(2);
        }
        c.count = (int)head[1];
        c.result = (int32_t)head[2];
        c.calls = (int)head[3];
        memcpy(c.arg, p, 4 * head[1]);
        p += 4 * head[1];
        memcpy(c.call, p, 20 * head[3]);
        p = apply(p + 20 * head[3], &before);
        after = before;
        p = apply(p, &after);
        read_state(&g);
        const int32_t got = fn(&g, &c);
        const uint32_t mask = kind == N2O_DIFF_U16 || kind == N2O_DIFF_S16 ? 0xFFFFu : 0xFFFFFFFFu;
        const bool wrong = kind != N2O_DIFF_NO_RESULT && (((uint32_t)got ^ (uint32_t)c.result) & mask) != 0;
        const int fields = differences(&g, ignore, false);
        if (!wrong && !fields)
            continue;
        if (bad++ < 3) {
            printf("  %s case %d (", name, cases);
            for (int i = 0; i < c.count; i++)
                printf("%s%d", i ? ", " : "", c.arg[i]);
            printf("): %d fields differ%s\n", fields, wrong ? ", and the result" : "");
            if (wrong)
                printf("    result %d, original %d\n", got, c.result);
            differences(&g, ignore, true);
        }
    }
    free(data);
    printf("%s  %-20s %d cases, %d differ\n", bad ? "FAIL" : "ok  ", name, cases, bad);
    n2o_failures += bad;
    return bad;
}
