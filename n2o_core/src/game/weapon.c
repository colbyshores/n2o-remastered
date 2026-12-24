/* Module 3: firing, the stock of weapons, and what a shot hits. */
#include "weapon_local.h"

enum { AMMO_MAX = 99, FIREWALL_WAIT = 80, LASER_STEPS = 80, MUZZLE_AHEAD = 512 };

/* ---------------------------------------------------------------- the stock */

int n2o_weapon_shots(int ship, int weapon)
{
    static const uint8_t k_shots[N2O_WEAPONS] = { 5, 8, 10, 10, 7, 6, 8, 15, 4 };       /* 8008F4AC */
    if (weapon < 0 || weapon >= N2O_WEAPONS)
        return 0;
    return ship == N2O_SHIP_SPEEDCORE ? k_shots[weapon] + k_shots[weapon] / 2 : k_shots[weapon];
}

/* 80039D94: a disc that comes back goes where discs are, or into an empty place, or is lost. */
static void take_disc_back(n2o_player *p)
{
    if (p->weapon == N2O_W_DISC)
        p->ammo++;
    else if (p->weapon2 == N2O_W_DISC)
        p->ammo2++;
    else if (!p->ammo) {
        p->weapon = N2O_W_DISC;
        p->ammo = 1;
    } else if (!p->ammo2) {
        p->weapon2 = N2O_W_DISC;
        p->ammo2 = 1;
    }
}

/* A crate never holds a single shot, so one disc is a disc that was fired. */
void n2o_weapon_give(n2o_game *g, int who, int weapon, int shots)       /* 8003B784 */
{
    n2o_player *p = &g->player[who];
    if (weapon == N2O_W_DISC && shots == 1) {
        take_disc_back(p);
        return;
    }
    if (p->weapon != weapon) {              /* the one in hand becomes the other one held; that one is lost, or comes back */
        const uint8_t left = p->weapon2 == weapon ? p->ammo2 : 0;
        p->weapon2 = p->weapon;
        p->ammo2 = p->ammo;
        p->weapon = (uint8_t)weapon;
        p->ammo = left;
    }
    shots += p->ammo;
    p->ammo = (uint8_t)(shots > AMMO_MAX ? AMMO_MAX : shots);
}

void n2o_weapon_reset(n2o_game *g, int who)
{
    n2o_player *p = &g->player[who];
    p->weapon = p->ammo = p->weapon2 = p->ammo2 = p->shields = p->firewalls = 0;
}

static uint8_t stocked(int now, int more)
{
    now += more;
    return (uint8_t)(now < 0 ? 0 : now > 255 ? 255 : now);
}

void n2o_stock_add(n2o_game *g, int who, int shields, int firewalls)
{
    n2o_player *p = &g->player[who];
    p->shields = stocked(p->shields, shields);
    p->firewalls = stocked(p->firewalls, firewalls);
}

/* ---------------------------------------------------------------- firing */

/* A shot where the ship is. As in the original `boss`, `health` and the like keep what the slot had. */
static n2o_object *shot_new(n2o_game *g, int who, int type, uint16_t flags, int model)
{
    n2o_object *o = n2o_object_new(g, N2O_POOL_SHOT);
    if (!o)
        return NULL;
    o->type = (uint8_t)type;
    o->sub = (uint8_t)who;
    o->flags = flags;
    o->timer = 0;
    o->state = 0;
    o->model = (int16_t)model;
    o->z = g->objects[who].z;
    o->lane = g->objects[who].lane;
    return o;
}

static void muzzle(n2o_game *g, int who, int look)
{
    n2o_emit_effect_at(g, N2O_T_FX_MUZZLE, g->objects[who].z + MUZZLE_AHEAD, g->objects[who].lane, who, look);
}

/* Six pieces, one behind the other. */
static void fire_lightning(n2o_game *g, int who)
{
    static const int16_t k_lane[6] = { 0, -120, -240, 0, 120, 240 };    /* 8008EEC8 */
    const int32_t apart = g->speed * 5 + 333;
    int32_t z = g->objects[who].z;
    muzzle(g, who, 1);
    for (int i = 0; i < 6; i++) {
        n2o_object *o = shot_new(g, who, N2O_T_LIGHTNING, 0x10, 65 - i);
        if (o) {
            o->timer = (int16_t)i;
            o->z = z;
            o->lane = (uint16_t)(o->lane + k_lane[i]);
        }
        z = n2o_wrap(g, z + apart);
    }
    n2o_emit_sound(g, N2O_SND_LIGHTNING, N2O_HOW_SHIP, who);
}

/* Two shots half a jump apart; every other time they start on the other side. */
static void fire_zigzag(n2o_game *g, int who)
{
    g->zigzag_turn = (g->zigzag_turn + 1) & 1;
    for (int i = 0; i < 2; i++) {
        n2o_object *o = shot_new(g, who, N2O_T_ZIGZAG_SHOT, 0x1B, 0);
        if (!o)
            return;
        o->timer = (int16_t)(3 * i);
        o->state = (uint16_t)(g->zigzag_turn ? 64 : -64);
        o->z = n2o_wrap(g, o->z + 500 * (i + 1));
    }
    n2o_emit_sound(g, N2O_SND_ZIGZAG, N2O_HOW_SHIP, who);
}

static void fire_beam(n2o_game *g, int who)
{
    if (shot_new(g, who, N2O_T_BEAM_SHOT, 0x10, 0))
        n2o_emit_sound(g, N2O_SND_BEAM, N2O_HOW_PLAIN, who);
    muzzle(g, who, 0);
}

/* It first curls to one side or the other, by chance. */
static void fire_homing(n2o_game *g, int who)
{
    n2o_object *o = shot_new(g, who, N2O_T_HOMING_SHOT, 0x10, 0x22);
    if (!o)
        return;
    g->homing_turn++;
    o->sub = (uint8_t)((unsigned)who | (g->homing_turn & 3) << 1);
    if (n2o_rand(g) & 0x200)
        o->flags = 0x13;
    n2o_emit_sound(g, N2O_SND_HOMING, N2O_HOW_SHIP, who);
}

static void fire_disc(n2o_game *g, int who)
{
    if (shot_new(g, who, N2O_T_DISC_SHOT, 0x10, 0x45))
        n2o_emit_sound(g, N2O_SND_DISC, N2O_HOW_SHIP, who);
}

static void fire_fan(n2o_game *g, int who)
{
    static const int16_t k_side[3] = { 0, -45, 45 };                    /* 8008ED8C */
    for (int i = 0; i < 3; i++) {
        n2o_object *o = shot_new(g, who, N2O_T_FAN_SHOT, 0x1B, 100);
        if (o)
            o->state = (uint16_t)k_side[i];
    }
    n2o_emit_sound(g, N2O_SND_FAN, N2O_HOW_PLAIN, who);
}

static void fire_orbit(n2o_game *g, int who)
{
    int side = 60;
    for (int i = 0; i < 2; i++) {
        n2o_object *o = shot_new(g, who, N2O_T_ORBIT_SHOT, 0x12, 0x81);
        if (o) {
            o->state = (uint16_t)side;
            side = -side;
        }
    }
    n2o_emit_sound(g, N2O_SND_FAN, N2O_HOW_SHIP, who);
}

/* 8002FA80. A shot is spent even when the pool is full. */
static bool fire_special(n2o_game *g, int who)
{
    static const uint8_t k_wait[N2O_WEAPONS] = { 108, 38, 14, 57, 88, 14, 14, 14, 14 };
    n2o_player *p = &g->player[who];
    if (p->cooldown[N2O_COOL_SPECIAL] || !p->ammo)
        return false;
    const int weapon = p->weapon;
    if (!g->options.cheat_weapons && --p->ammo == 0) {      /* the last one: on to the other weapon held */
        p->ammo = p->ammo2;
        p->weapon = p->weapon2;
        p->ammo2 = 0;
    }
    p->cooldown[N2O_COOL_SPECIAL] = k_wait[weapon < N2O_WEAPONS ? weapon : N2O_W_ORBIT];
    switch (weapon) {
    case N2O_W_LIGHTNING: fire_lightning(g, who); break;
    case N2O_W_ZIGZAG: fire_zigzag(g, who); break;
    case N2O_W_CHAIN: shot_new(g, who, N2O_T_CHAIN_SHOT, 0x10, 0x3B); break;    /* heard when it moves */
    case N2O_W_BEAM: fire_beam(g, who); break;
    case N2O_W_HOMING: fire_homing(g, who); break;
    case N2O_W_DISC: fire_disc(g, who); break;
    case N2O_W_FAN: fire_fan(g, who); break;
    default: fire_orbit(g, who); break;
    }
    return true;
}

static bool fire_laser(n2o_game *g, int who)                            /* 8002F968, 8002F9F4 */
{
    const n2o_object *ship = &g->objects[who];
    g->player[who].cooldown[N2O_COOL_LASER] = 2;
    n2o_dazzle(g, g->split ? who : 0, 5);
    n2o_object *o = who ? n2o_object_new(g, N2O_POOL_LASER2) : n2o_object_new(g, N2O_POOL_LASER1);
    if (!n2o_object_active(ship) || !o)
        return false;
    o->type = who ? N2O_T_LASER2 : N2O_T_LASER1;
    o->model = who ? 26 : 1;
    o->flags = 0x11;
    o->timer = LASER_STEPS;
    o->z = ship->z;
    o->lane = ship->lane;
    n2o_emit_sound(g, N2O_SND_LASER, N2O_HOW_SHIP, who);
    return true;
}

static bool fire_wall(n2o_game *g, int who)
{
    n2o_player *p = &g->player[who];
    if (p->cooldown[N2O_COOL_FIREWALL] || !p->firewalls || !shot_new(g, who, N2O_T_FIREWALL, 0x10, 0))
        return false;
    if (!g->options.cheat_firewalls)
        p->firewalls--;
    p->cooldown[N2O_COOL_FIREWALL] = FIREWALL_WAIT;
    n2o_emit_sound(g, N2O_SND_FIREWALL, N2O_HOW_SHIP, who);
    return true;
}

static bool swap(n2o_player *p)
{
    if (!p->ammo2)
        return false;
    const uint8_t ammo = p->ammo, weapon = p->weapon;
    p->ammo = p->ammo2;
    p->weapon = p->weapon2;
    p->ammo2 = ammo;
    p->weapon2 = weapon;
    return true;
}

bool n2o_fire(n2o_game *g, int who, n2o_trigger t)
{
    n2o_player *p = &g->player[who];
    switch (t) {
    case N2O_FIRE_LASER: return fire_laser(g, who);
    case N2O_FIRE_SPECIAL: return fire_special(g, who);
    case N2O_FIRE_WALL: return fire_wall(g, who);
    case N2O_FIRE_SWAP: return swap(p);
    case N2O_FIRE_SHIELD:                   /* the ship puts it up */
        if (!p->shields)
            return false;
        p->shields--;
        return true;
    }
    return false;
}

/* ---------------------------------------------------------------- what is hit */

n2o_object *n2o_hit_test(n2o_game *g, const n2o_object *o, int behind, int length, int half_lanes, uint16_t mask, bool skip_pickups)
{
    const int32_t from = o->z - behind < 0 ? o->z - behind + g->tube_length : o->z - behind;
    const uint32_t right = (uint32_t)(int16_t)(o->lane - half_lanes), width = 2u * (uint32_t)half_lanes;
    static const struct { int first, count; } k_pool = { N2O_POOL_ENEMY };
    for (n2o_object *hit = &g->objects[k_pool.first]; hit < &g->objects[k_pool.first + k_pool.count]; hit++) {
        if (!(hit->flags & mask) || hit->type == N2O_T_EGG)
            continue;
        int32_t ahead = hit->z - from;
        if (ahead < 0)
            ahead += g->tube_length;
        if (ahead < 0)
            ahead += g->tube_length;
        if ((uint32_t)ahead >= (uint32_t)length)
            continue;
        uint32_t across = hit->lane - right;
        if (hit->type == N2O_T_WEB) {
            const uint32_t sector = across >> 9, bit = 1u << ((8u - sector) & 7);
            if (hit->sub & bit)
                continue;
            across &= 0x1FF;
            g->web_hit = bit | sector << 16;
        }
        if ((across & 0xFFF) >= width)
            continue;
        if (skip_pickups && (hit->type == N2O_T_COIN || hit->type == N2O_T_CRATE || hit->type == N2O_T_MUSHROOM))
            continue;
        return hit;
    }
    return NULL;
}
