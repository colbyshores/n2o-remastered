#include "n2o/game/level.h"
#include "n2o/game/path.h"

#include <stdio.h>
#include <string.h>

enum { AT_TUBE = 8, AT_SHAPES = 4, AT_SEGMENTS = 0x1608 };      /* offsets in a level block */
enum { BREATHING = 14, BREATH_END = 15 };                       /* cross-sections of tube modes 2 and 5 */

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

bool n2o_data_init(n2o_data *d, const n2o_pack *pack)
{
    memset(d, 0, sizeof *d);
    d->pack = pack;
    return n2o_tables_init(&d->tables, pack);
}

/* ---------------------------------------------------------------- loading */

static void read_segments(n2o_level *l, const uint8_t *in)
{
    const int n = l->segments;
    for (int k = 0; k < n; k++) {
        const uint8_t *p = in + 8 * k;
        l->segment[l->reversed ? n - 1 - k : k] = (n2o_segment){
            .turn_x = (int8_t)p[0], .turn_y = (int8_t)p[1], .roll = (int8_t)p[2], .scale = p[3], .shapes = p[4],
            .unused = { p[5], p[6], l->reversed && p[7] == 0x80 ? 0 : p[7] } };
    }
    for (int k = 0; k < n; k++)
        l->segment[k].shapes = (uint8_t)(l->segment[k].shapes | l->segment[k + 1 < n ? k + 1 : 0].shapes << 4);
}

/* Reversed: a colour belongs to a ring, but tile and flags to the space between two, so those move by one row. */
static void read_panels(n2o_level *l, const uint8_t *in)
{
    const int n = l->segments;
    for (int k = 0; k < n; k++) {
        const int ring = l->reversed ? n - 1 - k : k, space = l->reversed ? (2 * n - 2 - k) % n : k;
        for (int i = 0; i < 16; i++, in += 8) {
            n2o_panel *of_space = &l->panel[space][i];
            memcpy(l->panel[ring][i].color, in, 3);
            of_space->flags = in[3];
            of_space->tile = in[4];
            of_space->flip = l->reversed ? in[5] ^ 2 : in[5];
            memcpy(of_space->unused, in + 6, 2);
        }
    }
}

static int8_t divided(int8_t turn, int shift)
{
    const int v = turn >> shift;
    return (int8_t)(v < 0 ? v + 1 : v);
}

/* Easier levels bend less. Whole numbers: a negative turn also moves by one when only the other shift is set. */
static void divide_turns(n2o_level *l)
{
    static const uint8_t k_bend[15] = { 3, 2, 2, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0 };
    static const uint8_t k_roll[15] = { 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0 };
    int bend = 0, roll = 0;
    if (l->difficulty == N2O_HARD)
        return;
    if (!l->reversed && l->number < 15) {
        bend = k_bend[l->number];
        roll = k_roll[l->number];
    }
    if (l->difficulty == N2O_EASY && (l->reversed || l->number >= 12 || (l->number >= 5 && l->number <= 9)))
        bend = 2;
    if (!bend && !roll)
        return;
    for (int k = 0; k < l->segments; k++) {
        n2o_segment *s = &l->segment[k];
        s->turn_x = divided(s->turn_x, bend);
        s->turn_y = divided(s->turn_y, bend);
        s->roll = divided(s->roll, roll);
    }
}

static int floor_point(const int16_t shape[16][2])
{
    int best = 0, narrowest = 16000, lowest = -16000;
    for (int i = 0; i < 16; i++) {
        const int side = shape[i][0] < 0 ? -shape[i][0] : shape[i][0];
        if (side < narrowest && shape[i][1] - side > lowest) {
            lowest = shape[i][1] - side;
            narrowest = side;
            best = i;
        }
    }
    return best;
}

bool n2o_level_parse(n2o_level *l, const n2o_tables *t, const uint8_t *block, uint32_t size, int number, bool reversed,
                     n2o_difficulty difficulty)
{
    memset(l, 0, sizeof *l);
    if (!block || size < 12 || number < 0 || number >= N2O_LEVELS)
        return false;
    const uint32_t at = rd32(block + AT_TUBE);
    if (at > size || size - at < AT_SEGMENTS)
        return false;
    const uint8_t *tube = block + at;
    const uint32_t count = rd32(tube);
    if (count < 2 || count > N2O_SEGMENTS_MAX || size - at < AT_SEGMENTS + count * (8 + 16 * 8))
        return false;
    l->number = number;
    l->reversed = reversed;
    l->difficulty = difficulty;
    l->segments = (int)count;
    const uint8_t *shape = tube + AT_SHAPES;
    for (int s = 0; s < 16; s++)
        for (int i = 0; i < 16; i++, shape += 2) {
            l->shape[s][i][0] = (int16_t)((int8_t)shape[0] * 8);
            l->shape[s][i][1] = (int16_t)((int8_t)shape[1] * 8);
        }
    read_segments(l, tube + AT_SEGMENTS);
    read_panels(l, tube + AT_SEGMENTS + 8 * count);
    divide_turns(l);
    l->perimeter = n2o_ring_base(t, &l->ring[0], l->shape[0]);
    for (int s = 1; s < 16; s++)
        n2o_ring_other(t, &l->ring[s], l->shape[s], &l->ring[0]);
    l->floor_lane = (int16_t)l->ring[0].lane[floor_point(l->shape[0])];
    n2o_path_trace(l);
    return true;
}

/* The points where an open bonus tube ends: point 0 and this one. */
static int bonus_edge(int number)
{
    switch (number) {
    case 18: return 6;
    case 21: return 5;
    case 25: case 26: return 8;
    case 27: case 28: return 10;
    case 29: return 3;
    default: return 11;
    }
}

static n2o_tube_mode mode_of(const n2o_game *g, const n2o_level *l)
{
    switch (l->number) {
    case 11: return N2O_TUBE_SWING;
    case 9: return N2O_TUBE_LIQUID_FLOOR;
    case 6: return N2O_TUBE_BREATHE;
    case 10: return N2O_TUBE_MORPH;
    case 12: return N2O_TUBE_STILL;
    case 3: return N2O_TUBE_WATER;
    default: return g->options.cheat_water && !l->reversed ? N2O_TUBE_WATER : N2O_TUBE_STILL;
    }
}

bool n2o_level_load(n2o_game *g, int stage, int bonus, n2o_difficulty difficulty)
{
    n2o_level *l = &g->data->level;
    if (!g->data->pack || stage < 0)
        return false;
    const int number = stage % 15 + (bonus ? 15 : 0);
    char name[24];
    uint32_t size;
    snprintf(name, sizeof name, "level/%02d", number);
    const uint8_t *block = n2o_pack_find(g->data->pack, name, &size);
    if (!n2o_level_parse(l, &g->data->tables, block, size, number, stage / 15 % 2 == 1, difficulty))
        return false;

    g->stage = stage;
    g->bonus = (uint16_t)bonus;
    g->difficulty = (int32_t)difficulty;
    g->segments = l->segments;
    g->tube_length = l->segments * N2O_SEGMENT;
    g->perimeter = l->perimeter;
    g->floor_lane = l->floor_lane;
    memcpy(g->shape, l->shape, sizeof g->shape);
    memcpy(g->ring, l->ring, sizeof g->ring);
    if (bonus) {
        const int a = l->ring[0].lane[0], b = l->ring[0].lane[bonus_edge(number)];
        g->range_min = a < b ? a : b;
        g->range_max = a < b ? b : a;
    }
    g->tube_mode = (int16_t)mode_of(g, l);
    g->starfield = number == 10 || number == 12;
    g->tile_phase = 0;
    for (int i = 0; i < 2; i++) {
        g->objects[i].z = 0;
        n2o_object_jumped(&g->objects[i]);
        g->camera[i].z = 0;
        g->camera[i].cut++;
    }
    n2o_level_animate_reset(g);
    return true;
}

void n2o_level_request(n2o_game *g, int stage) { g->request = (uint32_t)stage | 0x8000u; }

bool n2o_level_run_request(n2o_game *g)
{
    const uint32_t asked = g->request;
    g->request = 0;
    if (!(asked & 0x8000u) || !n2o_level_load(g, (int)(asked & 0x3FFFu), g->bonus, (n2o_difficulty)g->difficulty))
        return false;
    n2o_level_reset(g);
    return true;
}

/* ---------------------------------------------------------------- the start of a level */

void n2o_widths_update(n2o_game *g)
{
    static const int32_t k_turn[N2O_SHIPS] = { 266666, 213333, 293333, 320000, 320000 };      /* 8008F4D8 */
    if (g->perimeter <= 0)
        return;
    for (int i = 0; i < 2; i++)
        if (g->player[i].ship < N2O_SHIPS)
            g->player[i].turn = k_turn[g->player[i].ship] / g->perimeter;
    g->ship_width = (uint16_t)(740000 / g->perimeter);
    g->hit_width = (uint16_t)(990000 / g->perimeter);
}

void n2o_wave_reset(n2o_game *g)
{
    const bool shared = g->players == N2O_TWO_SHARED;
    g->wave_clock = 0;
    g->drill_timer = 1800 + (g->difficulty == N2O_HARD ? (shared ? 2700 : 3600) : (shared ? 3600 : 4800))
                   + (g->difficulty == N2O_EASY ? 240 : 0);
    g->drill_gap = 180;
    g->drills_on = 0;
    g->allow_drills = g->bonus != 0 || g->stage >= 6;
    g->allow_boss = g->stage >= 3;
    if (g->bonus) {
        g->pickup_timer = 60;
        g->pickup_gap = 240;
    }
}

void n2o_level_reset(n2o_game *g)
{
    if (!g->options.random_eggs) {
        g->seed = 0x1345;
        for (int i = 0; i < g->stage; i++)
            n2o_seed_next(g);
    }
    g->kills_to_crate = 0;
    g->mine_kills[0].count = g->mine_kills[1].count = 0;
    g->boss_warning = 0;
    g->kills = g->mines = 0;
    for (int i = 2; i < N2O_OBJECTS; i++) {
        g->objects[i].flags = 0;
        g->objects[i].boss = 0;
    }

    const int planned = g->players == N2O_TWO_SPLIT ? 48 : 40;
    int gap = g->difficulty == N2O_HARD ? 210 : 240;
    if (g->players != N2O_ONE_PLAYER)
        gap = gap * 2 / 3;
    const int eggs = g->bonus ? 0 : planned - 1;
    for (int i = 0; i < eggs; i++) {
        n2o_object *o = &g->objects[32 + i];
        const uint32_t r = n2o_seed_next(g);
        const uint32_t z = (r * (uint32_t)(g->segments - 1)) >> 7;
        o->type = N2O_T_EGG;
        o->flags = 0x113;
        o->state = (uint16_t)(gap * (i + 1));
        o->model = 3;
        o->link = 32;
        o->lane = (uint16_t)((r & 15) << 8);
        o->z = (int32_t)z;
        o->timer = (int16_t)z;
        o->serial++;
    }
    g->boss_countdown = planned - 2;
    g->enemies_left = g->eggs_total = (uint16_t)eggs;
    g->eggs_left = (int16_t)eggs;
    g->population = (uint16_t)planned;
    g->speed = g->speed_split[0] = g->speed_split[1] = 35;
    g->speed_target = g->speed_target_split[0] = g->speed_target_split[1] = 70;

    /* Two different spawns among the first 32 are mushrooms. */
    const int first = g->seed & 31;
    int second;
    do
        second = n2o_seed_next(g) & 31;
    while (second == first);
    g->mushroom_a = first;
    g->mushroom_b = second;
    n2o_widths_update(g);
    n2o_wave_reset(g);
}

/* ---------------------------------------------------------------- moving tubes */

/* `share` of 8192 of the way from a to b, rounded down as the original does. */
static void between_shapes(int16_t out[16][2], const int16_t a[16][2], const int16_t b[16][2], int share)
{
    for (int i = 0; i < 16; i++)
        for (int c = 0; c < 2; c++)
            out[i][c] = (int16_t)(a[i][c] + (((b[i][c] - a[i][c]) * share) >> 13));
}

static void breathe(n2o_game *g)            /* 80033144 */
{
    const n2o_tables *t = &g->data->tables;
    g->morph_phase += 85;
    between_shapes(g->shape[BREATHING], g->shape[BREATH_END], g->data->level.shape[BREATHING], n2o_sin(t, g->morph_phase) + 4096);
    n2o_ring_other(t, &g->ring[BREATHING], g->shape[BREATHING], &g->ring[0]);
}

static void morph(n2o_game *g)              /* 80033258 */
{
    const n2o_tables *t = &g->data->tables;
    g->morph_phase += 75;
    const int32_t way = g->morph_phase & 0x20000 ? ~g->morph_phase : g->morph_phase;     /* there and back */
    const int from = (way >> 13) & 15, to = from < 15 ? from + 1 : 15, share = way & 8191;
    g->morph_shape = (uint16_t)(from ? from : 1);
    between_shapes(g->shape[0], g->shape[g->morph_shape], g->shape[to], share);
    n2o_ring_other(t, &g->ring[0], g->shape[0], &g->ring[0]);
    if (!(share & 15)) {
        g->perimeter = n2o_shape_length(t, g->shape[0]) * 2;
        n2o_widths_update(g);
    }
}

static void swing(n2o_game *g)              /* 80033580 */
{
    g->swing_phase += 64;
    g->swing = (int8_t)(n2o_sin(&g->data->tables, g->swing_phase) >> 7);
    n2o_path_swing(g);
}

static void move_shapes(n2o_game *g)
{
    if (g->tube_mode == N2O_TUBE_MORPH)
        morph(g);
    if (g->tube_mode == N2O_TUBE_SWING)
        swing(g);
    if (g->tube_mode == N2O_TUBE_SWING || g->tube_mode == N2O_TUBE_BREATHE)
        breathe(g);
}

void n2o_level_animate_reset(n2o_game *g)
{
    g->morph_phase = 0;
    move_shapes(g);
}

void n2o_level_animate(n2o_game *g)
{
    move_shapes(g);
    g->tile_timer = (uint16_t)(g->tile_timer + 2);
    if (g->tile_timer >= 5) {
        g->tile_timer = 0;
        g->tile_phase = (g->tile_phase + 1) & 3;
    }
}
