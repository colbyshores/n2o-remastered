/* What the client is told of the host's game: image.h. The two tables say which fields, how wide each is on the wire and
 * between which values it may be; everything else here only follows them. */
#include "image.h"

#include "../game/ship_local.h"

#include <string.h>

/* ---------------------------------------------------------------- the values */

typedef enum { OF_GAME, OF_MENU } owner;
typedef enum { WORLD, OWN, SECOND_OWN } side;       /* whose: the host's; the client's ship; element 1 is the client's ship's */
typedef struct {
    uint16_t at, stride;
    uint8_t native, is_signed, wire, count, of, whose;
    uint8_t smooth;                         /* most it changes in a step when it moves evenly; 0: it is never evened out */
    int32_t least, most;
} field;

#define SIGNED(type) ((type)-1 < (type)1)
#define FIELD(owner_, struct_, member, count_, stride_, wire_, whose_, smooth_, least_, most_) \
    { (uint16_t)offsetof(struct_, member), (uint16_t)(stride_), sizeof ((struct_ *)0)->member, SIGNED(__typeof__(((struct_ *)0)->member)), \
      (wire_), (count_), (owner_), (whose_), (smooth_), (least_), (most_) }
#define GAME(member, wire, least, most) FIELD(OF_GAME, n2o_game, member, 1, 0, wire, WORLD, 0, least, most)
#define EVEN(member, wire, smooth, least, most) FIELD(OF_GAME, n2o_game, member, 1, 0, wire, WORLD, smooth, least, most)
#define PAIR(array, wire, whose, least, most) FIELD(OF_GAME, n2o_game, array[0], 2, sizeof ((n2o_game *)0)->array[0], wire, whose, 0, least, most)
#define TALLY(member, wire, least, most) FIELD(OF_GAME, n2o_game, tally[0].member, 2, sizeof(n2o_tally), wire, WORLD, 0, least, most)
#define SHIP(member, wire, smooth, least, most) FIELD(OF_GAME, n2o_game, player[0].member, 2, sizeof(n2o_player), wire, SECOND_OWN, smooth, least, most)
#define VIEW(member, wire, least, most) FIELD(OF_GAME, n2o_game, camera[0].member, 2, sizeof(n2o_camera), wire, SECOND_OWN, 0, least, most)
#define MENU(member, wire, least, most) FIELD(OF_MENU, n2o_menu, member, 1, 0, wire, WORLD, 0, least, most)
#define LIST(array, count, wire, least, most) FIELD(OF_MENU, n2o_menu, array[0], count, sizeof ((n2o_menu *)0)->array[0], wire, WORLD, 0, least, most)
#define SCORE(member, wire, least, most) FIELD(OF_MENU, n2o_menu, scores[0].member, 8, sizeof(n2o_score_line), wire, WORLD, 0, least, most)

/* The game's own code takes off or adds one lap at most, so no distance may come near one. */
#define LAP_LEAST (192 * N2O_SEGMENT)

/* What changes in every step comes first, eight to a group. Order and widths are the protocol: N2O_NET_PROTOCOL. */
static const field k_field[] = {
    /* The ships. */
    SHIP(z, 3, 255, 0, (1 << 17) - 1), SHIP(step, 2, 40, -8000, 8000), SHIP(engine, 1, 0, 0, 255), SHIP(lane, 2, 0, 0, 65535),
    SHIP(roll, 1, 1, -16, 16), SHIP(lean, 1, 4, -20, 20), SHIP(jump, 2, 90, 0, 2048), SHIP(camera_kick, 2, 0, -30000, 30000),
    SHIP(brake_lag, 2, 255, 0, LAP_LEAST / 6), SHIP(brake_rate, 2, 40, -8000, 8000), SHIP(brake_locked, 1, 0, 0, 1), SHIP(crash_lag, 2, 255, 0, LAP_LEAST / 6),
    SHIP(cooldown[0], 1, 0, 0, 255), SHIP(cooldown[1], 1, 0, 0, 255), SHIP(cooldown[2], 1, 0, 0, 255), SHIP(cooldown[3], 1, 0, 0, 255),
    SHIP(laser_repeat, 2, 0, 0, 65535), SHIP(shield_time, 2, 0, -32768, 32767), SHIP(brake_limit, 2, 0, 0, 60000), SHIP(turn, 2, 0, 0, 60000),
    SHIP(zoom_target, 2, 0, 0, 65535), SHIP(auto_zoom, 1, 0, 0, 1), SHIP(ship, 1, 0, 0, N2O_SHIPS - 1),
    SHIP(shields, 1, 0, 0, 255), SHIP(firewalls, 1, 0, 0, 255), SHIP(ammo, 1, 0, 0, 255), SHIP(weapon, 1, 0, 0, 8),
    SHIP(ammo2, 1, 0, 0, 255), SHIP(weapon2, 1, 0, 0, 8),
    VIEW(dist, 2, -LAP_LEAST / 6, LAP_LEAST / 6), VIEW(dist_target, 2, 0, 8192),
    FIELD(OF_GAME, n2o_game, spare[2][0], 2, sizeof(int32_t), 2, SECOND_OWN, 0, 0, 65535),              /* n2o_early_buttons */
    /* Speeds: the client needs them all for its ship. */
    FIELD(OF_GAME, n2o_game, speed, 1, 0, 2, OWN, 0, 0, 4000), FIELD(OF_GAME, n2o_game, speed_target, 1, 0, 2, OWN, 0, 0, 4000),
    PAIR(speed_split, 2, OWN, 0, 4000), PAIR(speed_target_split, 2, OWN, 0, 4000),
    /* The level and its state. */
    EVEN(play_steps, 2, 1, 0, 65535), EVEN(morph_phase, 4, 85, 0, 0x3FFFFFFF), EVEN(swing_phase, 4, 64, 0, 0x3FFFFFFF), GAME(tile_timer, 1, 0, 6),
    GAME(tile_phase, 1, 0, 3), GAME(perimeter, 3, 1, (1 << 20)), GAME(state, 1, 0, N2O_STATE_FADE), GAME(next_state, 1, 0, N2O_STATE_FADE),
    EVEN(fade, 1, 2, 0, 128), GAME(flash, 1, 0, 2), GAME(split, 1, 0, 1), GAME(bonus, 1, 0, 2), GAME(pause_flags, 2, 0, 0x3FF),
    EVEN(entry, 2, 5, 0, 1000), GAME(over_time, 2, 0, 200), GAME(lead, 1, -4, 4),
    GAME(kills, 2, 0, 65535), GAME(population, 2, 0, 65535), GAME(enemies_left, 2, 0, 65535), GAME(alive, 2, -32768, 32767),
    GAME(eggs_left, 2, -32768, 32767), GAME(eggs_total, 2, 0, 65535), GAME(boss_health, 2, 0, 65535), GAME(boss_damage, 2, 0, 65535),
    GAME(boss_active, 2, 0, 65535), GAME(hi_score, 4, 0, 9999999),
    TALLY(score, 4, 0, 9999999), TALLY(coins, 2, 0, 999), TALLY(lives, 1, 0, 255), TALLY(lives_shown, 1, 0, 255), TALLY(stars, 1, 0, 13),
    PAIR(chain_type, 2, WORLD, 0, 65535), PAIR(chain, 2, WORLD, 0, 65535), PAIR(chain_show, 2, WORLD, 0, 65535),
    PAIR(life_flash, 1, WORLD, 0, 120), PAIR(dazzle, 1, WORLD, 0, 255),
    /* The host's pages. */
    MENU(page, 1, 0, 255), MENU(next, 1, 0, 255), MENU(previous, 1, 0, 255), MENU(fade, 2, -100, 400), MENU(row, 1, 0, 100),
    MENU(page_timer, 2, -1, 32767), LIST(page_value, 2, 2, -30000, 30000), MENU(difficulty, 1, 0, 2), MENU(players, 1, 0, 2),
    LIST(ship, 2, 1, 0, N2O_SHIPS - 1), MENU(ship_count, 1, 4, 5), MENU(options.cheat_levels, 1, 0, 1), MENU(start_stage, 1, 0, 29),
    MENU(best_stage, 1, 1, 30), MENU(reading, 1, 0, 3), MENU(taking_part, 1, 0, 3), MENU(next_stage, 1, 0, 30), MENU(bonus_for, 1, 0, 2),
    MENU(pause_mode, 1, 0, N2O_PAUSE_PANEL), MENU(pause_owner, 1, 0, 1), MENU(pause_yes, 1, 0, 1), MENU(message, 1, 0, 43),
    MENU(score_entry, 1, 0, 2), LIST(name_rank, 2, 1, 0, 8), LIST(name_length, 2, 1, 0, 3), LIST(name_at, 2, 1, 0, 31), LIST(slide, 2, 1, 0, 25),
    LIST(buy, 2, 2, 0, 65535), LIST(scroll, 2, 2, 0, 2000), LIST(coins, 2, 2, 0, 999), LIST(skip_bonus, 2, 4, 0, 9999999),
    LIST(kill_bonus, 2, 4, 0, 9999999), FIELD(OF_MENU, n2o_menu, kills[0][0][0], 84, 1, 1, WORLD, 0, 0, 255),
    SCORE(score, 4, 0, 9999999), SCORE(name[0], 1, 0, 126), SCORE(name[1], 1, 0, 126), SCORE(name[2], 1, 0, 126),
};
enum { FIELDS = sizeof k_field / sizeof *k_field };

int net_value_count(void)
{
    int n = 0;
    for (int i = 0; i < FIELDS; i++)
        n += k_field[i].count;
    return n;
}

static int32_t load(const uint8_t *p, const field *f)
{
    switch (f->native) {
    case 1: return f->is_signed ? *(const int8_t *)p : *p;
    case 2: {
        uint16_t v;
        memcpy(&v, p, 2);
        return f->is_signed ? (int16_t)v : v;
    }
    default: {
        int32_t v;
        memcpy(&v, p, 4);
        return v;
    }
    }
}

static void store(uint8_t *p, const field *f, int32_t v)
{
    const uint8_t one = (uint8_t)v;
    const uint16_t two = (uint16_t)v;
    if (f->native == 1)
        memcpy(p, &one, 1);
    else if (f->native == 2)
        memcpy(p, &two, 2);
    else
        memcpy(p, &v, 4);
}

static int32_t limited(int32_t v, int32_t least, int32_t most) { return v < least ? least : v > most ? most : v; }

/* A number of `bytes` bytes that has a sign. */
static int32_t with_sign(uint32_t v, int bytes) { return bytes > 3 ? (int32_t)v : (int32_t)(v ^ 1u << (8 * bytes - 1)) - (int32_t)(1u << (8 * bytes - 1)); }

static bool holds(const field *f, int32_t v) { return v >= f->least && v <= f->most; }

/* ---------------------------------------------------------------- the objects */

typedef struct { uint8_t at, native, is_signed, wire; } part;
#define PART(member, wire) { offsetof(n2o_object, member), sizeof ((n2o_object *)0)->member, SIGNED(__typeof__(((n2o_object *)0)->member)), wire }
static const part k_part[] = {
    PART(z, 3), PART(lane, 2), PART(timer, 2), PART(state, 2), PART(sub, 1), PART(model, 2), PART(flags, 2), PART(type, 1),
    PART(serial, 1), PART(a12, 1), PART(a10, 2), PART(link, 2), PART(boss, 1), PART(health, 1),
};
enum { OBJECT_PARTS = sizeof k_part / sizeof *k_part, OBJECT_MOST = 3 + 23 };

static uint32_t part_of(const n2o_object *o, const part *p)
{
    uint32_t v = 0;
    memcpy(&v, (const uint8_t *)o + p->at, p->native);      /* both targets are little-endian */
    return v;
}
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "part_of and set_part");

static void set_part(n2o_object *o, const part *p, uint32_t v) { memcpy((uint8_t *)o + p->at, &v, p->native); }

static bool object_makes_sense(const n2o_object *o, int slot)
{
    if (o->z < 0 || o->z >= 1 << 17)
        return false;
    if (!n2o_object_active(o))
        return true;
    if (slot < 2)
        return o->type == (slot ? N2O_T_SHIP2 : N2O_T_SHIP1);
    return o->type > N2O_T_SHIP2 && o->type < N2O_T_COUNT && !n2o_type_is_effect(o->type) && !net_own_laser(slot);
}

/* ---------------------------------------------------------------- taking one */

void net_image_clear(net_image *out)
{
    int n = 0;
    memset(out, 0, sizeof *out);
    for (int i = 0; i < FIELDS; i++)
        for (int k = 0; k < k_field[i].count; k++)
            out->value[n++] = limited(0, k_field[i].least, k_field[i].most);
}

void net_image_take(net_image *out, const n2o_game *g, const n2o_menu *m)
{
    int n = 0;
    for (int i = 0; i < FIELDS; i++) {
        const field *f = &k_field[i];
        const uint8_t *p = (f->of == OF_MENU ? (const uint8_t *)m : (const uint8_t *)g) + f->at;
        for (int k = 0; k < f->count; k++, p += f->stride)
            out->value[n++] = limited(load(p, f), f->least, f->most);       /* the client refuses anything else */
    }
    for (int slot = 0; slot < N2O_OBJECTS; slot++) {
        n2o_object *o = &out->object[slot];
        *o = g->objects[slot];
        o->view = o->unused = 0;
        o->unused2 = 0;
        o->z = limited(o->z, 0, (1 << 17) - 1);
        if (o->type == N2O_T_EGG) {         /* it only pulses: the client does that by himself */
            o->sub = 0;
            o->model = 3;
        }
        if (net_own_laser(slot) || !object_makes_sense(o, slot))
            *o = (n2o_object){ 0 };
    }
}

/* ---------------------------------------------------------------- to bytes */

static void put_head(net_out *o, const net_image *now, const net_image *base, int part_number)
{
    net_put(o, NET_STATE, 1);
    net_put(o, now->tick, 4);
    net_put(o, base->tick, 4);
    net_put(o, (uint32_t)part_number, 1);
    net_put(o, 1, 1);                       /* parts: written when they are known */
    net_put(o, now->serial, 1);
    net_put(o, now->stalled, 1);
    net_put(o, now->input, 4);
}

/* Groups of eight values: number, which of them follow, those. */
static void put_values(net_out *o, const net_image *now, const net_image *base)
{
    uint8_t *groups = o->at;
    int n = 0;
    uint8_t *mask = NULL;
    net_put(o, 0, 1);
    for (int i = 0; i < FIELDS; i++)
        for (int k = 0; k < k_field[i].count; k++, n++) {
            if (!(n & 7))
                mask = NULL;
            if (now->value[n] == base->value[n])
                continue;
            if (!mask) {
                net_put(o, (uint32_t)n >> 3, 1);
                mask = o->at;
                net_put(o, 0, 1);
                if (o->full)
                    return;
                ++*groups;
            }
            *mask |= (uint8_t)(1 << (n & 7));
            net_put(o, (uint32_t)now->value[n], k_field[i].wire);
        }
}

static bool put_object(net_out *o, const n2o_object *now, const n2o_object *base, int slot)
{
    uint32_t mask = 0;
    if (!memcmp(now, base, sizeof *now))
        return false;
    for (int i = 0; i < OBJECT_PARTS; i++)
        if (part_of(now, &k_part[i]) != part_of(base, &k_part[i]))
            mask |= 1u << i;
    if (!mask)
        return false;
    net_put(o, (uint32_t)slot, 1);
    net_put(o, mask, 2);
    for (int i = 0; i < OBJECT_PARTS; i++)
        if (mask >> i & 1)
            net_put(o, part_of(now, &k_part[i]), k_part[i].wire);
    return true;
}

int net_state_write(const net_image *now, const net_image *base, uint8_t out[NET_PARTS][NET_BYTES], int size[NET_PARTS])
{
    int parts = 0, slot = 0;
    do {
        net_out o = { out[parts], out[parts] + NET_BYTES, false };
        put_head(&o, now, base, parts);
        if (parts == 0)
            put_values(&o, now, base);
        uint8_t *count = o.at;
        net_put(&o, 0, 1);
        if (o.full)
            return 0;
        for (; slot < N2O_OBJECTS && o.end - o.at >= OBJECT_MOST; slot++)
            *count = (uint8_t)(*count + put_object(&o, &now->object[slot], &base->object[slot], slot));
        size[parts] = (int)(o.at - out[parts]);
        parts++;
    } while (slot < N2O_OBJECTS && parts < NET_PARTS);
    if (slot < N2O_OBJECTS)
        return 0;
    for (int i = 0; i < parts; i++)
        out[i][10] = (uint8_t)parts;
    return parts;
}

/* ---------------------------------------------------------------- from bytes */

static void get_head(net_in *i, net_state_head *h)
{
    if (net_get(i, 1) != NET_STATE)
        i->bad = true;
    h->tick = net_get(i, 4);
    h->base = net_get(i, 4);
    h->part = (uint8_t)net_get(i, 1);
    h->parts = (uint8_t)net_get(i, 1);
    h->serial = (uint8_t)net_get(i, 1);
    h->stalled = (uint8_t)net_get(i, 1);
    h->input = net_get(i, 4);
    if (!h->tick || h->base >= h->tick || !h->parts || h->parts > NET_PARTS || h->part >= h->parts || h->stalled > 1)
        i->bad = true;
}

bool net_state_head_read(net_state_head *h, const uint8_t *data, int size)
{
    net_in i = { data, data + size, false };
    get_head(&i, h);
    return !i.bad;
}

static void get_values(net_in *i, net_image *out)
{
    const int groups = (int)net_get(i, 1), all = net_value_count();
    int f = 0, first = 0, last = -1;        /* k_field[f] begins with value `first` */
    for (int g = 0; g < groups && !i->bad; g++) {
        const int group = (int)net_get(i, 1);
        const uint32_t mask = net_get(i, 1);
        if (group <= last || group * 8 >= all || !mask) {
            i->bad = true;
            return;
        }
        last = group;
        for (int k = 0; k < 8; k++) {
            const int n = group * 8 + k;
            if (!(mask >> k & 1))
                continue;
            if (n >= all) {
                i->bad = true;
                return;
            }
            while (n >= first + k_field[f].count)
                first += k_field[f++].count;
            const uint32_t raw = net_get(i, k_field[f].wire);
            const int32_t v = k_field[f].least < 0 ? with_sign(raw, k_field[f].wire) : (int32_t)raw;
            if (!holds(&k_field[f], v))
                i->bad = true;
            out->value[n] = v;
        }
    }
}

static void get_objects(net_in *i, net_image *out)
{
    const int count = (int)net_get(i, 1);
    int last = -1;
    for (int n = 0; n < count && !i->bad; n++) {
        const int slot = (int)net_get(i, 1);
        const uint32_t mask = net_get(i, 2);
        if (slot <= last || slot >= N2O_OBJECTS || !mask || mask >> OBJECT_PARTS) {
            i->bad = true;
            return;
        }
        last = slot;
        n2o_object *o = &out->object[slot];
        for (int k = 0; k < OBJECT_PARTS; k++)
            if (mask >> k & 1)
                set_part(o, &k_part[k], net_get(i, k_part[k].wire));
        if (!object_makes_sense(o, slot))
            i->bad = true;
    }
}

bool net_state_read(net_image *out, const uint8_t *data, int size)
{
    net_in i = { data, data + size, false };
    net_state_head h;
    get_head(&i, &h);
    if (i.bad)
        return false;
    out->tick = h.tick;
    out->input = h.input;
    out->serial = h.serial;
    out->stalled = h.stalled;
    if (h.part == 0)
        get_values(&i, out);
    get_objects(&i, out);
    return net_done(&i);
}

/* ---------------------------------------------------------------- into the client's game */

/* Even movement is filled in; a jump is not, it stays at `a` until b's time has come. */
static int32_t between(int32_t a, int32_t b, int at, int of, int32_t most)
{
    const int32_t d = b - a;
    return !most || d > most * of || d < -most * of ? a : a + d * at / of;
}

void net_image_give(const net_image *a, const net_image *b, int at, int of, bool own, n2o_game *g, n2o_menu *m)
{
    int n = 0;
    for (int i = 0; i < FIELDS; i++) {
        const field *f = &k_field[i];
        if (f->of == OF_GAME && !g) {
            n += f->count;
            continue;
        }
        uint8_t *p = (f->of == OF_MENU ? (uint8_t *)m : (uint8_t *)g) + f->at;
        for (int k = 0; k < f->count; k++, p += f->stride, n++)
            if ((f->whose == OWN || (f->whose == SECOND_OWN && k == 1)) == own)
                store(p, f, b ? between(a->value[n], b->value[n], at, of, f->smooth) : a->value[n]);
    }
}

/* The first element of one of the game's fields. */
static int32_t value_at(const net_image *i, size_t at)
{
    int n = 0;
    for (int f = 0; f < FIELDS; n += k_field[f++].count)
        if (k_field[f].of == OF_GAME && k_field[f].at == at)
            return i->value[n];
    return 0;
}

bool net_image_flying(const net_image *i)
{
    const int32_t state = value_at(i, offsetof(n2o_game, state));
    return (state == N2O_STATE_PLAY || state == N2O_STATE_FADE) && !(value_at(i, offsetof(n2o_game, pause_flags)) & N2O_PAUSE_FROZEN) && !i->stalled;
}

n2o_object net_object_between(const n2o_object *a, const n2o_object *b, int at, int of, int32_t tube_length)
{
    n2o_object o = *a;
    if (!n2o_object_active(a) || !n2o_object_active(b) || a->serial != b->serial || a->type != b->type)
        return o;
    int32_t dz = b->z - a->z;
    dz = dz < -tube_length / 2 ? dz + tube_length : dz >= tube_length / 2 ? dz - tube_length : dz;
    o.z = a->z + dz * at / of;
    o.z = o.z < 0 ? o.z + tube_length : o.z >= tube_length ? o.z - tube_length : o.z;
    o.lane = (uint16_t)(a->lane + n2o_lane_gap(a->lane, b->lane) * at / of);
    /* Phases count up evenly; where they start again the nearer picture is the better one. */
    if (at * 2 >= of) {
        o.state = b->state;
        o.timer = b->timer;
        o.sub = b->sub;
    }
    const int state = b->state - a->state, timer = b->timer - a->timer;
    if (state > 0 && state <= 40 * of)
        o.state = (uint16_t)(a->state + state * at / of);
    if (timer > -64 * of && timer < 64 * of)
        o.timer = (int16_t)(a->timer + timer * at / of);
    return o;
}
