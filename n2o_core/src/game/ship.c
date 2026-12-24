/* Module 2: a ship's step, its contact with things, crashes and the places it starts from. */
#include "n2o/game/ship.h"
#include "n2o/game/events.h"
#include "n2o/game/rules.h"
#include "n2o/game/weapon.h"
#include "ship_local.h"

enum {
    ZOOM_STEP = 16, ZOOM_COCKPIT = 256, ZOOM_NEAREST = 512, ZOOM_NEAREST_TWO = 768, ZOOM_FARTHEST = 1792,
    KICK = 100, KICK_DECAY = 24, LEAN_MAX = 20, ROLL_MAX = 16,
    CRASH_STEPS = 25, CRASH_BACK = 5 * N2O_SEGMENT, CRASH_SHIELD = 750, SHIELD = 4500, SHIELD_LEFT_BY_BOSS = 500,
    PUSH_LANES = 180, PUSH_LAG = 400,
    MORPH_LOW = 0x7F9, MORPH_HIGH = 0x8CD,  /* tube mode 1: the lanes between are blocked while the shape is changed */
    LASER_REPEAT = 19
};

int n2o_ship_brake_limit(int ship)          /* 80090448 */
{
    static const int16_t k_limit[N2O_SHIPS] = { 4000, 5000, 3500, 2500, 5000 };
    return ship >= 0 && ship < N2O_SHIPS ? k_limit[ship] : k_limit[0];
}

/* ---------------------------------------------------------------- parts of 80030108 */

static void cockpit(n2o_game *g, bool on)
{
    g->camera_mode = on ? N2O_CAMERA_COCKPIT : N2O_CAMERA_CHASE;
    g->centre_y = on ? 180 : 130;
    g->objects[0].flags = (uint16_t)(on ? g->objects[0].flags | N2O_F_HIDDEN : g->objects[0].flags & ~N2O_F_HIDDEN);
    g->camera[0].cut++;
}

/* Not for two ships in one view, whose distance the camera sets, nor while the computer flies. */
static void zoom(n2o_game *g, int who, uint16_t held)
{
    n2o_player *p = &g->player[who];
    int32_t *target = &g->camera[who].dist_target;
    if (g->players == N2O_TWO_SHARED || g->autopilot)
        return;
    bool in = held & N2O_ACT_ZOOM_IN, out = held & N2O_ACT_ZOOM_OUT;
    if (p->auto_zoom && *target == p->zoom_target)
        p->auto_zoom = 0;
    else if (p->auto_zoom) {
        in = *target > p->zoom_target;
        out = !in;
    }
    if (in) {
        const bool may_enter = g->players == N2O_ONE_PLAYER && !g->bonus;
        *target -= ZOOM_STEP;
        if (*target > (may_enter ? ZOOM_NEAREST : 1024))
            return;
        *target = may_enter ? ZOOM_COCKPIT : ZOOM_NEAREST_TWO;
        p->auto_zoom = 0;
        if (may_enter)
            cockpit(g, true);
    } else if (out) {
        if (*target == ZOOM_COCKPIT) {
            *target = ZOOM_NEAREST;
            cockpit(g, false);
        } else if (*target <= ZOOM_FARTHEST)
            *target += ZOOM_STEP;
        else
            p->auto_zoom = 0;
    }
}

static void settle_kick(n2o_player *p)
{
    const int kick = p->camera_kick & 0xFFF;
    if (!kick)
        return;
    if (kick > 2048)
        p->camera_kick = kick + KICK_DECAY < 4096 ? kick + KICK_DECAY : 0;
    else
        p->camera_kick = kick > KICK_DECAY ? kick - KICK_DECAY : 0;
}

static void count_down(n2o_player *p, n2o_object *o)
{
    for (int i = 0; i < 4; i++)
        if (p->cooldown[i])
            p->cooldown[i]--;
    if (p->shield_time) {
        const int left = (uint16_t)p->shield_time - 5;
        p->shield_time = (int16_t)(left > 0 ? left : 0);
        if (left <= 0)
            o->flags = (uint16_t)(o->flags & ~N2O_F_SHIELDED);
    }
}

/* Lanes to move, positive to the right, and in `strength` (-100 .. 100) how hard the ship leans. */
static int steering(const n2o_player *p, const n2o_input *in, int *strength)
{
    *strength = 0;
    if (p->jump)
        return 0;
    if (in->steer) {
        if (in->steer > 64)
            *strength = in->steer - 64;
        else if (in->steer < -64)
            *strength = in->steer + 64;
        return (in->steer * p->turn) >> 7;
    }
    if (in->held & N2O_ACT_RIGHT) {
        *strength = 100;
        return p->turn;
    }
    if (in->held & N2O_ACT_LEFT) {
        *strength = -100;
        return -p->turn;
    }
    return 0;
}

static void bank(n2o_player *p, int strength)
{
    if (strength > 0 && p->roll > -ROLL_MAX)
        p->roll--;
    else if (strength < 0 && p->roll < ROLL_MAX)
        p->roll++;
    else if (!strength && p->roll)
        p->roll += p->roll < 0 ? 1 : -1;

    if (strength)
        p->lean = (int16_t)(p->lean - (strength >> 5));
    else if (p->lean)
        p->lean = (int16_t)(p->lean + (p->lean < 0 ? 1 : -1));
    /* The original limits it while it draws the ship (8005AF88). */
    p->lean = (int16_t)(p->lean > LEAN_MAX ? LEAN_MAX : p->lean < -LEAN_MAX ? -LEAN_MAX : p->lean);
}

/* Two ships in one view push each other apart, one extra `turn` each, unless the other one jumps. */
static int pushed(const n2o_game *g, int who, int move)
{
    const n2o_player *p = &g->player[who], *other = &g->player[who ^ 1];
    if (g->ships_in_view != 2 || other->jump)
        return move;
    const int32_t behind = p->crash_lag + p->brake_lag - (other->crash_lag + other->brake_lag);
    if (behind >= PUSH_LAG || (behind <= 0 && !move))       /* the one in front and at rest is not moved */
        return move;
    const int gap = (g->objects[who ^ 1].lane - (g->objects[who].lane - move)) & 0xFFF;
    if (gap < PUSH_LANES)
        move += p->turn;
    if (gap > 4095 - PUSH_LANES)
        move -= p->turn;
    return move;
}

/* An open bonus tube has edges. */
static void move_between_edges(n2o_game *g, int who, int move)
{
    n2o_player *p = &g->player[who];
    int lane = (p->lane & 0xFFF) - move;
    if (lane < g->range_min) {
        n2o_ship_wall(g, who, true);
        lane = g->range_min;
    }
    if ((uint32_t)lane > (uint32_t)g->range_max) {
        n2o_ship_wall(g, who, false);
        lane = g->range_max;
    }
    p->lane = g->objects[who].lane = (uint16_t)lane;
}

static void move_round(n2o_game *g, int who, int move)
{
    n2o_player *p = &g->player[who];
    n2o_object *o = &g->objects[who];
    const int before = p->lane & 0xFFF;
    o->lane = p->lane = (uint16_t)(p->lane - pushed(g, who, move));
    if (g->tube_mode != N2O_TUBE_MORPH)
        return;
    o->lane &= 0xFFF;
    if (g->morph_shape < 2)
        return;
    const int lane = p->lane = o->lane;
    if (before >= MORPH_HIGH) {
        if (lane > 1000 && lane < MORPH_HIGH) {
            p->lane = o->lane = MORPH_HIGH;
            n2o_ship_wall(g, who, true);
        }
    } else if (before <= MORPH_LOW) {
        if (lane > MORPH_LOW && lane < 3000) {
            p->lane = o->lane = MORPH_LOW;
            n2o_ship_wall(g, who, false);
        }
    } else
        p->lane = o->lane = MORPH_LOW;      /* the shape changed round the ship */
}

static void jump(n2o_player *p, bool pressed)
{
    if (p->jump) {
        p->jump += p->jump + 83 > 1024 ? 63 : 83;           /* up in 13 steps, down in 16 */
        if (p->jump > 2048)
            p->jump = 0;
    } else if (pressed)
        p->jump = 1;
}

static void shield(n2o_game *g, int who)
{
    n2o_object *o = &g->objects[who];
    if ((o->flags & N2O_F_SHIELDED) || !n2o_fire(g, who, N2O_FIRE_SHIELD))
        return;
    o->flags |= N2O_F_SHIELDED;
    g->player[who].shield_time = SHIELD;
}

/* Everything the option "hold fire" switches off; in the original that is the jump as well. */
static void act(n2o_game *g, int who, const n2o_input *in)
{
    n2o_player *p = &g->player[who];
    int32_t *early = n2o_early_buttons(g, who);
    const uint16_t pressed = in->held & (uint16_t)(in->pressed | *early);
    *early = 0;
    if (g->options.hold_fire)
        return;
    if (pressed & N2O_ACT_SPECIAL) {
        if (p->cooldown[N2O_COOL_SPECIAL])
            *early |= N2O_ACT_SPECIAL;
        else
            n2o_fire(g, who, N2O_FIRE_SPECIAL);
    }
    /* Unlike the special weapon the firewall forgets a held button too: held down, it fires again and again. */
    if (in->held & N2O_ACT_FIREWALL && p->cooldown[N2O_COOL_FIREWALL])
        *early |= N2O_ACT_FIREWALL;
    else if (pressed & N2O_ACT_FIREWALL)
        n2o_fire(g, who, N2O_FIRE_WALL);
    if (pressed & N2O_ACT_SWAP)
        n2o_fire(g, who, N2O_FIRE_SWAP);
    jump(p, pressed & N2O_ACT_JUMP);
    if (in->held & N2O_ACT_LASER) {
        if (!(pressed & N2O_ACT_LASER) && ++p->laser_repeat < LASER_REPEAT)
            return;
        n2o_fire(g, who, N2O_FIRE_LASER);
        p->laser_repeat = 0;
    }
}

/* Braking lets the ship fall behind its path position, at most by three quarters of the speed; letting go turns the
 * rate round until it has caught up. A crash gives its distance back a quarter at a time. */
static void brake(n2o_player *p, int32_t speed, bool held)
{
    if (p->crash_lag) {
        int32_t back = (p->crash_lag + 3) >> 2;
        if (back > 100)
            back = 100;
        speed += back;
        p->crash_lag -= back;
    }
    bool braking = false;
    if (held) {
        if ((uint32_t)p->brake_lag < (uint32_t)p->brake_limit)
            braking = !p->brake_locked;
        else
            p->brake_locked = 1;
    }
    if (braking) {
        const int32_t most = (int32_t)((uint32_t)(speed * 3) >> 2);
        int32_t rate = (p->brake_rate < 0 ? 0 : p->brake_rate) + 4;
        if (rate > most)
            rate = most;
        if ((uint32_t)rate > (uint32_t)speed)
            rate = speed;
        p->brake_lag += rate;
        p->brake_rate = rate;
        speed -= rate;
    } else if (p->brake_lag) {
        int32_t most = (int32_t)((uint32_t)p->brake_lag >> 2), forward = speed - p->brake_rate;
        if (most < speed + 32)
            most = speed + 32;
        if (most > speed * 2)
            most = speed * 2;
        if (forward > most)
            forward = most;
        p->brake_rate -= 10;
        const int32_t behind = speed - forward;
        if (behind > 0)
            p->brake_lag += behind;
        else {
            forward = speed + (-behind >> 2);               /* only what is shown and the engine's glow */
            p->brake_lag += behind;
            if (p->brake_lag <= 0)
                p->brake_lag = p->brake_locked = 0;
        }
        speed = forward;
    }
    p->step = speed;
}

void n2o_ship_step(n2o_game *g, int who, const n2o_input *in)       /* 80030108 */
{
    n2o_player *p = &g->player[who];
    n2o_object *o = &g->objects[who];
    if (!n2o_object_active(o))
        return;
    zoom(g, who, in->held);
    settle_kick(p);
    const int32_t speed = g->split ? g->speed_split[who] : g->speed;
    p->z = n2o_wrap(g, p->z + speed);
    if (o->timer) {                         /* out of action after a crash: stands still while its place moves on */
        if (--o->timer == 0)
            o->flags = (uint16_t)(o->flags & ~N2O_F_CRASHED);
        p->crash_lag += speed;
        *n2o_early_buttons(g, who) = 0;
        return;
    }
    count_down(p, o);
    int strength;
    const int move = steering(p, in, &strength);
    bank(p, strength);
    p->engine = (uint8_t)(p->engine - 106);
    if (g->bonus)
        move_between_edges(g, who, move);
    else
        move_round(g, who, move);
    if (in->pressed & N2O_ACT_SHIELD)
        shield(g, who);
    act(g, who, in);
    brake(p, speed, in->held & N2O_ACT_BRAKE);
    const int32_t z = n2o_wrap(g, p->z - p->crash_lag - p->brake_lag);
    if (g->bonus)
        g->advance[who] = n2o_ahead(g, o->z, z);
    o->z = z;
}

/* ---------------------------------------------------------------- contact */

/* While a ship jumps these pass below it. */
static bool jumped_over(int type)
{
    switch (type) {
    case N2O_T_ENEMY_SHOT: case N2O_T_COCOON_LOOSE: case N2O_T_WASP_SHOT: case N2O_T_BEETLE_YELLOW: case N2O_T_BEETLE_RED:
    case N2O_T_BEETLE_BLUE: case N2O_T_WIDOW: case N2O_T_TARANTULA: case N2O_T_TERMITE: case N2O_T_LOUSE:
    case N2O_T_LAST_BOSS_SHOT: case N2O_T_ACID: case N2O_T_CATERPILLAR: case N2O_T_CATERPILLAR_BODY: case N2O_T_CATERPILLAR_LOOSE:
        return true;
    default:
        return false;
    }
}

n2o_touch n2o_ship_touch(n2o_game *g, int who, const n2o_object *o)     /* 80039BC0 */
{
    const n2o_object *ship = &g->objects[who];
    if ((ship->flags & (N2O_F_ACTIVE | N2O_F_CRASHED)) != N2O_F_ACTIVE)
        return N2O_MISS;
    uint32_t half = 128, length = 256;      /* around a point 200 units ahead of the ship */
    if (o->type == N2O_T_TERMITE)
        length = (uint32_t)((int16_t)o->state * 32 + 256);
    else if (o->type == N2O_T_CLOUD) {
        half = 512;
        length = 1024;
    }
    const int32_t half_tube = g->tube_length >> 1;
    int32_t ahead = o->z - ship->z - 200;
    if (ahead < -half_tube)
        ahead += g->tube_length;
    if (ahead > half_tube)
        ahead -= g->tube_length;
    if ((uint32_t)ahead + half >= length)
        return N2O_MISS;

    const uint32_t reach = 2u * g->ship_width;              /* of a graze, to either side */
    uint32_t across = (uint32_t)(o->lane - ship->lane) + reach;
    if (o->type == N2O_T_WEB) {
        const uint32_t sector = across >> 9, bit = 1u << ((8u - sector) & 7);
        if (o->sub & bit)
            return N2O_MISS;
        across &= 0x1FF;
        g->web_hit = bit | sector << 16;
    }
    across &= 0xFFF;
    if (across >= 2 * reach)
        return N2O_MISS;
    const uint32_t inner = 2 * across - reach;
    if (inner < 2 * reach)
        return g->player[who].jump && jumped_over(o->type) ? N2O_GRAZE : N2O_DIRECT;
    g->graze_side = (int16_t)inner;
    return N2O_GRAZE;
}

/* ---------------------------------------------------------------- hits */

/* The number is what the original's spark carries in `sub`. It drew a new random number for a wall's spark; an effect
 * must not move the stream of play, so the last one is used, as 800397EC does. */
static void spark(n2o_game *g, int who, int lane)
{
    n2o_emit_effect_at(g, N2O_T_FX_WALL_SPARK, g->objects[who].z, lane, who, 0x8B + (g->rng & 15));
    n2o_emit_rumble(g, who, 1, 8);
}

/* `right`: the limit lies towards smaller lanes. */
void n2o_ship_wall(n2o_game *g, int who, bool right)                    /* 8002FFD8 */
{
    spark(g, who, g->objects[who].lane + (right ? -40 : 40));
    n2o_emit_sound(g, N2O_SND_WALL, right ? N2O_HOW_RIGHT : N2O_HOW_LEFT, who);
}

void n2o_ship_grazed(n2o_game *g, int who, const n2o_object *o)         /* 800397EC */
{
    const int own = g->objects[who].lane & 0xFFF;
    int across = (o->lane & 0xFFF) - own;
    across = across < -2048 ? across + 4096 : across > 2048 ? across - 4096 : across;
    const bool left = g->graze_side >= 0;   /* larger lanes */
    spark(g, who, own + (across >> 1));
    n2o_emit_sound(g, N2O_SND_WALL, left ? N2O_HOW_LEFT : N2O_HOW_RIGHT, who);
    g->player[who].camera_kick += left ? -KICK : KICK;
}

static void show_crash(n2o_game *g, int who)
{
    const n2o_object *ship = &g->objects[who];
    const int32_t step = g->player[who].step;               /* the wreck flies on as fast as the ship */
    n2o_emit_rumble(g, who, 2, 63);
    n2o_emit_sound(g, N2O_SND_CRASH, N2O_HOW_SHIP, who);
    n2o_emit_effect_at(g, N2O_T_FX_CRASH_RING, ship->z + 768, ship->lane, who, step);
    n2o_emit_effect(g, N2O_T_FX_CRASH_BLAST, ship, who, step);
    n2o_emit_effect(g, N2O_T_FX_CRASH_DEBRIS, ship, who, step + 200);
    n2o_emit(g, (n2o_event){ .kind = N2O_EV_CRASH, .who = (uint8_t)who, .slot = (uint8_t)who, .z = ship->z,
                             .lane = ship->lane & 0xFFF });
    g->shake = 100;
    *n2o_blast_left(g, who) = N2O_BLAST_STEPS;
}

/* The rules' part comes first: it looks at the shield and at the bonus stage itself, and puts a ship without lives out
 * of play. `o` is the object as it was when it touched the ship: n2o_kill may have changed its type. */
void n2o_ship_hit(n2o_game *g, int who, const n2o_object *o)            /* 8003C8B8 */
{
    n2o_player *p = &g->player[who];
    n2o_object *ship = &g->objects[who];
    const bool shielded = p->shield_time != 0;
    n2o_life_lost(g, who);
    if (shielded) {
        const bool boss = o && (o->type == N2O_T_LAST_BOSS || o->type == N2O_T_LAST_BOSS_SHOT);
        if (boss && (uint16_t)p->shield_time > SHIELD_LEFT_BY_BOSS)
            p->shield_time = SHIELD_LEFT_BY_BOSS;
        n2o_emit_rumble(g, who, 1, 8);
        return;
    }
    if (g->bonus)
        return;                             /* the stage ends instead */
    show_crash(g, who);
    ship->timer = CRASH_STEPS;
    p->shield_time = CRASH_SHIELD;
    if (g->tally[who].lives)
        ship->flags |= N2O_F_CRASHED | N2O_F_SHIELDED;
    if (!g->split && g->camera_mode == N2O_CAMERA_SHARED)
        return;
    /* Five segments back, and the camera's distance with it, so that the view does not jump. */
    const int own = g->split ? who : 0;
    ship->z = n2o_wrap(g, ship->z - CRASH_BACK);
    n2o_object_jumped(ship);
    g->camera[own].dist -= CRASH_BACK;
    g->player[own].z = ship->z;
}

/* ---------------------------------------------------------------- starts */

void n2o_ships_place(n2o_game *g)                                       /* 800608D4, 800608F4 */
{
    for (int i = 0; i < 2; i++) {
        g->player[i].lane = g->objects[i].lane = (uint16_t)(g->floor_lane + 2048 * i);
        g->player[i].z = g->objects[i].z = 0;
        n2o_object_jumped(&g->objects[i]);
    }
}

void n2o_ships_reset(n2o_game *g, int fly)                              /* 8003BD24, 80060484, 8003BC10 */
{
    for (int i = 0; i < 2; i++) {
        n2o_player *p = &g->player[i];
        n2o_object *o = &g->objects[i];
        p->step = p->roll = 0;
        p->lean = 0;
        p->brake_limit = n2o_ship_brake_limit(p->ship);
        g->advance[i] = 0;
        *n2o_early_buttons(g, i) = *n2o_blast_left(g, i) = 0;
        if (!(fly & N2O_FLY_KEEP)) {
            p->brake_lag = p->brake_rate = p->brake_locked = p->crash_lag = p->jump = p->camera_kick = 0;
            p->shield_time = 0;
            p->laser_repeat = 0;
            for (int c = 0; c < 4; c++)
                p->cooldown[c] = 0;
            o->timer = 0;
            o->flags = 0;
        }
        o->type = (uint8_t)(N2O_T_SHIP1 + i);
        o->flags = (uint16_t)(o->flags & ~(N2O_F_CRASHED | N2O_F_HIDDEN | N2O_F_ACTIVE));
        if (fly >> i & 1)
            o->flags |= N2O_F_ACTIVE;
    }
}
