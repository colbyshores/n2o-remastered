/* Module 5: what a hit does. Bosses, points, chains, awards, what is dropped, the speed of the tube; and the other
 * side of it, a player losing a life. */
#include "n2o/game/enemy.h"
#include "rules_local.h"

typedef enum { BY_LASER = 0, BY_WALL = 2, BY_SPECIAL = 4 } weapon_kind;

/* ---------------------------------------------------------------- small parts */

void n2o_burst(n2o_game *g, n2o_object *o, int effect, int who, int32_t number)
{
    n2o_emit_effect(g, effect, o, who, number);
    n2o_object_free(o);
    o->type = N2O_T_NONE;
    o->boss = 0;
}

void n2o_population_add(n2o_game *g, int count)
{
    g->population = (uint16_t)(g->population + count);
    g->enemies_left = (uint16_t)(g->enemies_left + count);
}

bool n2o_award(n2o_game *g, int who, uint8_t *count)
{
    if (g->tally[who].stars >= N2O_STARS_MAX)
        return false;
    if (!g->autopilot)
        g->tally[who].stars++;
    (*count)++;
    return true;
}

/* Points of an award: `each` for the first, twice that for the second. The number, its sound and the points. */
static void award_points(n2o_game *g, int who, int count, int each, n2o_popup popup, int sound)
{
    n2o_popup_number(g, popup, count * each, who);
    n2o_score_add(g, who, count * each);
    n2o_emit_sound(g, sound, N2O_HOW_AWARD, who);
}

static void sound_at(n2o_game *g, int sound, const n2o_object *o) { n2o_emit_sound_at(g, sound, N2O_HOW_AT, o); }

/* One more of the same insect, or the first of another. */
static void chain_count(n2o_game *g, int who, int type)
{
    if (g->chain_type[who] != type) {
        g->chain_type[who] = (uint16_t)type;
        g->chain[who] = 0;
    }
    g->chain[who]++;
    g->chain_show[who] = (uint16_t)(g->chain[who] << 8 | 1);
}

static void chain_sound(n2o_game *g, int who)
{
    n2o_emit(g, (n2o_event){ .kind = N2O_EV_SOUND, .who = (uint8_t)who, .a = N2O_SND_CHAIN_UP, .slot = N2O_NO_SLOT,
                             .b = N2O_HOW_CHAIN | g->chain[who] << 16 });
}

/* ---------------------------------------------------------------- bosses */

/* True: it took the hit and lives on. A louse in its ball and a caterpillar's body cannot be hurt at all. */
static bool boss_survives(n2o_game *g, n2o_object *o, weapon_kind how)
{
    if (o->type == N2O_T_CATERPILLAR_BODY || o->type == N2O_T_LOUSE_BALL)
        return false;
    const int hits = how == BY_SPECIAL ? 5 : 1;
    if (o->health < 2 || o->health <= hits) {
        g->boss_damage += o->health < 2 ? 1 : o->health;
        return false;
    }
    g->boss_damage += hits;
    o->health = (uint8_t)(o->health - hits);
    o->boss = 7;
    sound_at(g, N2O_SND_BOSS_HIT, o);
    return true;
}

/* ---------------------------------------------------------------- drops */

static n2o_object *drop_coin(n2o_game *g, const n2o_object *o, int speed, int model)
{
    n2o_object *c = n2o_object_new(g, N2O_POOL_COIN);
    if (!c)
        return NULL;
    c->type = N2O_T_COIN;
    c->flags = 0x830;
    c->boss = 0;
    c->model = (int16_t)model;
    c->state = (uint16_t)speed;
    c->lane = o->lane;
    c->z = o->z;
    c->sub = g->rng >> 1 & 1;               /* the way it drifts; the stream is read, not advanced */
    return c;
}

/* One coin worth 1. The last boss of a level leaves five worth 4, each a little faster. */
static void drop_coins(n2o_game *g, const n2o_object *o, bool five)
{
    const int speed = g->speed > 180 ? 180 : g->speed;
    n2o_object *c = drop_coin(g, o, speed, five ? 0x8F : 0x8C);
    if (!c || !five)
        return;
    c->sub += 6;
    for (int i = 1; i < 5; i++) {
        c = drop_coin(g, o, speed + 10 * i, 0x8F);
        if (c)
            c->sub = (uint8_t)((n2o_rand(g) >> 1 & 1) + 6);
    }
}

/* Every tenth kill: a crate that starts three rings behind the camera and flies ahead. No room: at the next kill. */
static void drop_crate(n2o_game *g)
{
    if (g->kills_to_crate != 9) {
        g->kills_to_crate++;
        return;
    }
    n2o_object *o = n2o_object_new(g, N2O_POOL_ENEMY);
    if (!o)
        return;
    int32_t z = g->camera[0].z;
    if (g->split) {
        z = n2o_spawn_behind(g, g->spawn_turn & 2);
        g->spawn_turn += 2;
    }
    o->type = N2O_T_CRATE;
    o->sub = (uint8_t)(g->rng >> 13);
    o->boss = 0;
    o->flags = g->options.selectable ? 0x830 : 0x810;
    o->timer = 0;
    o->state = (uint16_t)(g->speed + 150);
    o->model = 0;
    o->lane = (uint16_t)(g->objects[0].lane + (g->rng & 0x7FF) + 0x400);
    o->z = n2o_wrap(g, z - 3 * N2O_SEGMENT);
    g->kills_to_crate = -5;
}

/* ---------------------------------------------------------------- insects with rules of their own */

/* 8003CCFC. Points, and the time of it for the scorpion's award. */
static void mine_killed(n2o_game *g, n2o_object *o, int who)
{
    n2o_mine_kills *m = &g->mine_kills[who];
    m->time[m->index] = g->ticks;
    m->index = (uint16_t)(m->index >= 3 ? 0 : m->index + 1);
    m->count++;
    g->mines--;
    const uint16_t look = n2o_rand(g);      /* only the effect's look, but the original takes it from the stream of play */
    n2o_score_add(g, who, 20);
    sound_at(g, N2O_SND_MINE, o);
    n2o_burst(g, o, N2O_T_FX_MINE, who, look);
}

/* Four mines, then a scorpion within 115 steps of the oldest of them. */
static void scorpion_award(n2o_game *g, int who)
{
    n2o_mine_kills *m = &g->mine_kills[who];
    if (m->count < 4)
        return;
    m->count = 0;
    if ((uint16_t)(g->ticks - m->time[m->index]) < 115 && n2o_award(g, who, &m->bonus))
        award_points(g, who, m->bonus, 5000, N2O_POPUP_SCORPION, N2O_SND_AWARD_SCORPION);
}

/* Two within 300 steps. The two times are set far back afterwards, so a third does not count with the second. */
static void cocoon_award(n2o_game *g, int who)
{
    n2o_player *p = &g->player[who];
    const int turn = p->cocoon_turn & 1;
    const uint16_t now = (uint16_t)g->clock, before = p->cocoon_time[turn];
    p->cocoon_turn = (uint8_t)(turn + 1);
    p->cocoon_time[turn] = now;
    if ((uint16_t)(now - before) >= 300)
        return;
    p->cocoon_time[0] = p->cocoon_time[1] = (uint16_t)(now - 420);
    if (n2o_award(g, who, &p->cocoon_bonus))
        award_points(g, who, p->cocoon_bonus, 2000, N2O_POPUP_COCOON, N2O_SND_AWARD_COCOON);
}

/* A cocoon bursts into two beetles: red, on easy yellow. When there is no room for the second, that counts as a kill. */
static void cocoon_killed(n2o_game *g, n2o_object *o, int who)
{
    cocoon_award(g, who);
    n2o_emit_effect(g, N2O_T_FX_COCOON, o, who, 0);
    n2o_emit_sound_at(g, N2O_SND_COCOON, N2O_HOW_FOLLOW, o);
    const int health = g->stage >= 15 ? 20 : 10;
    const bool easy = (g->difficulty & 3) == N2O_EASY;
    if (g->boss_active) {
        g->boss_health = health * 2;
        g->boss_damage = 0;
    }
    o->type = easy ? N2O_T_BEETLE_YELLOW : N2O_T_BEETLE_RED;
    o->model = easy ? 4 : 8;
    o->flags = 0x83A;
    o->timer = 0x41;
    o->health = (uint8_t)health;
    o->sub = 0;
    n2o_object *twin = n2o_object_new(g, N2O_POOL_EGG);
    if (twin) {
        const uint8_t serial = twin->serial;
        *twin = *o;
        twin->serial = serial;
        twin->state = 0x302;
        twin->lane = (uint16_t)(o->lane + 0x80);
        g->population++;
    } else {
        g->enemies_left--;
        g->kills++;
    }
    o->state = 0;
    o->lane = (uint16_t)(o->lane - 0x80);
    n2o_score_add(g, who, 150);
}

/* A butterfly on the wall that is not yet worn down (model 0x34) flies up again. */
static void butterfly_hurt(n2o_game *g, n2o_object *o, int who, weapon_kind how)
{
    o->state = 0;
    o->sub++;
    o->model++;
    n2o_emit_effect(g, N2O_T_FX_BUTTERFLY_HURT, o, who, 0);
    o->type = N2O_T_BUTTERFLY_FLYING;
    o->flags = 0x5B;
    o->timer = 0;
    if (how == BY_LASER) {
        chain_count(g, who, N2O_T_BUTTERFLY);
        chain_sound(g, who);
    }
    sound_at(g, N2O_SND_BUTTERFLY_HURT, o);
}

/* 8003C5D0. The others of its group follow a new leader. The last one: true, and an award when only leaders were shot. */
static bool ant_killed(n2o_game *g, n2o_object *o, int who)
{
    enum { LEADER = 0x75, FOLLOWER = 0x46 };
    const bool leader = o->model == LEADER;
    n2o_object *others[4];
    int count = 0;
    sound_at(g, N2O_SND_ANT, o);
    for (int i = 32; i < 136 && count < 4; i++) {
        n2o_object *a = &g->objects[i];
        if (a != o && n2o_object_active(a) && a->type == N2O_T_ANT && ((a->timer ^ o->timer) & 0xFF) == 0)
            others[count++] = a;
    }
    if (!count) {
        /* The number is shown, but the original's object_killed only tests it: the points are never given. */
        if (leader && n2o_award(g, who, &g->player[who].ant_bonus)) {
            n2o_popup_number(g, N2O_POPUP_ANTS, g->player[who].ant_bonus * 10000, who);
            n2o_emit_sound(g, N2O_SND_AWARD_ANTS, N2O_HOW_AWARD, who);
        }
        return true;
    }
    /* Only the death of the leader makes a leader with that model: after any other the award is gone. */
    for (int i = 0; i < count; i++) {
        others[i]->link = (uint16_t)(n2o_object_slot(g, others[0]) * 32);
        others[i]->timer = (int16_t)((others[i]->timer & ~0xF00) | i << 8);
        others[i]->model = leader && i == 0 ? LEADER : FOLLOWER;
    }
    return false;
}

/* 8003CE88. Points for a loose segment; the last of its caterpillar (`timer` holds the number) gives the award. */
static int loose_segment_killed(n2o_game *g, const n2o_object *o, int who)
{
    int left = 0;
    if (!o->timer)
        return 0;
    for (int i = 32; i < 136; i++)
        left += n2o_object_active(&g->objects[i]) && g->objects[i].type == N2O_T_CATERPILLAR_LOOSE && g->objects[i].timer == o->timer;
    if (left != 1)                          /* itself */
        return 0;
    uint8_t *count = &g->player[who].caterpillar_bonus;
    if (!n2o_award(g, who, count))
        return 6000;
    n2o_popup_number(g, N2O_POPUP_CATERPILLAR, *count * 6000, who);
    n2o_emit_sound(g, N2O_SND_AWARD_CATERPILLAR, N2O_HOW_AWARD, who);
    return *count * 6000;
}

static void colorado_clouds(n2o_game *g, const n2o_object *o)
{
    for (int i = 0; i < 2; i++) {
        n2o_object *c = n2o_object_new(g, N2O_POOL_HAZARD);
        if (!c)
            return;
        c->type = N2O_T_CLOUD;
        c->sub = (uint8_t)i;
        c->flags = 0x81B;
        c->boss = 0;
        c->model = 0;
        c->timer = 0;
        c->a10 = (int16_t)g->speed_target;
        c->z = o->z;
        c->lane = o->lane;
    }
}

static void widow_offspring(n2o_game *g, const n2o_object *o)
{
    n2o_object *c = n2o_object_new(g, N2O_POOL_SHOT);
    if (!c)
        return;
    c->type = N2O_T_OFFSPRING_BORN;
    c->sub = 0;
    c->flags = 0x10;
    c->boss = 0;
    c->model = 0;
    c->timer = 0x54;
    c->state = (uint16_t)(g->speed_target * 2);
    c->z = o->z;
    c->lane = o->lane;
}

/* ---------------------------------------------------------------- things that are not insects */

/* Every fifth hit or so changes it: a shield (0x74), at the 16th three (0x7F), at the 36th a life (0x92). */
static void mushroom_hit(n2o_game *g, n2o_object *o, int who)
{
    const uint16_t hits = (uint16_t)o->timer;
    const int model = o->model;
    const bool grows = hits >= 4 && (model == 0x52 || (hits >= 15 && (model != 0x7F || hits >= 35)));
    o->timer++;
    if (!grows) {
        sound_at(g, N2O_SND_MUSHROOM_HIT, o);
        return;
    }
    o->model = model == 0x52 ? 0x74 : model != 0x7F ? 0x7F : 0x92;
    sound_at(g, N2O_SND_MUSHROOM, o);
    n2o_emit_effect(g, N2O_T_FX_MUSHROOM, o, who, model);
}

static void coin_hit(n2o_game *g, n2o_object *o)
{
    if (o->sub < 6)
        o->sub += 2;
    if (o->model != 0x8F)
        o->model++;
    sound_at(g, N2O_SND_COIN_SHOT, o);
}

static void crate_hit(n2o_game *g, n2o_object *o, int who)
{
    if (o->timer)
        return;
    o->sub = o->sub + 1 > 7 ? 0 : (uint8_t)(o->sub + 1);
    o->timer = 5;
    n2o_emit_effect(g, N2O_T_FX_CRATE, o, who, g->rng);
    sound_at(g, N2O_SND_CRATE_SHOT, o);
}

/* Drills and the spinners of a bonus stage: lasers only ring, everything stronger shatters them. */
static void hard_hit(n2o_game *g, n2o_object *o, int who, weapon_kind how, int sound)
{
    sound_at(g, sound, o);
    if (how != BY_LASER)
        n2o_burst(g, o, N2O_T_FX_SHATTER, who, 2);
}

/* web_hit names the sector (n2o_hit_test, n2o_ship_touch). All eight open: an award. */
static void web_hit(n2o_game *g, n2o_object *o, int who, weapon_kind how)
{
    const int sector = (int)(g->web_hit >> 16);
    n2o_emit_effect_at(g, N2O_T_FX_SHATTER, o->z, o->lane + ((8 - sector) & 7) * 0x200, who, 1);
    if (o->sub != 0xFF) {
        o->sub |= (uint8_t)g->web_hit;
        uint8_t *count = &g->player[who].web_bonus;
        if (o->sub == 0xFF && n2o_award(g, who, count)) {
            /* The original adds a special weapon's points to a third player who does not exist, so they are lost. */
            if (how == BY_LASER)
                n2o_score_add(g, who, *count * 8000);
            n2o_popup_number(g, N2O_POPUP_WEB, *count * 8000, who);
            n2o_emit_sound(g, N2O_SND_AWARD_WEB, N2O_HOW_AWARD, who);
        }
    }
    sound_at(g, N2O_SND_WEB_HIT, o);
    n2o_score_add(g, who, 40);
}

/* ---------------------------------------------------------------- speed */

/* Behind by nothing: both a little faster than the common target. The leader is held back, but not below 70. */
void n2o_split_targets(n2o_game *g, int32_t target)
{
    g->speed_target_split[0] = g->speed_target_split[1] = target + 11;
    if (!g->lead)
        return;
    const int32_t held = target - 11 * (g->lead < 0 ? -g->lead : g->lead);
    g->speed_target_split[g->lead > 0 ? 1 : 0] = held < N2O_SPEED_MIN ? N2O_SPEED_MIN : held;
}

/* The tube gets faster with the share of the wave that is dead. */
static void speed_by_kills(n2o_game *g, int who)
{
    uint32_t left = (uint32_t)(g->population - g->kills);
    if (left > 400) {                       /* also when more died than were counted */
        g->population = (uint16_t)(g->kills + 1);
        left = 0;
    }
    const uint32_t share = left < 2 ? 0x74 : left == 2 ? 0x5B : g->kills * 83u / g->population;
    g->speed_target = N2O_SPEED_MIN + (int32_t)(share >> 1);
    if (!g->split)
        return;
    g->lead += who ? -1 : 1;
    g->lead = g->lead > 4 ? 4 : g->lead < -4 ? -4 : g->lead;
    n2o_split_targets(g, g->speed_target);
}

/* ---------------------------------------------------------------- insects */

/* The secret of the first level: 37 of a kind give 31,000 points and the fifth ship. */
static int secret(n2o_game *g, int who)
{
    if (g->stage != 0 || g->chain[who] != 37 || g->split || g->state != N2O_STATE_PLAY)
        return 0;
    n2o_popup_number(g, N2O_POPUP_SECRET, 31000, who);
    g->ship_count = 5;
    g->player[who].ship = N2O_SHIP_SPEEDCORE;
    return 31000;
}

/* A laser makes the chain longer and gets its multiple; a special weapon only uses it; the firewall does neither. */
static int32_t chained(n2o_game *g, int who, int type, int32_t points, weapon_kind how)
{
    if (how == BY_LASER) {
        const bool again = g->chain_type[who] == type;
        chain_count(g, who, type);
        if (again) {
            n2o_help_ask(g, 3, -1);         /* it points at the chain's number on the screen */
            points = points * g->chain[who] + secret(g, who);
        }
        chain_sound(g, who);
    } else if (how == BY_SPECIAL && g->chain[who]) {
        points *= g->chain[who];
    }
    return points;
}

/* For the page after the level: how many of insect `n`, and the longest chain. */
static void tally_insect(n2o_game *g, int who, int n, int type)
{
    uint8_t *line = g->insects[who][n];
    line[0]++;
    if (g->chain_type[who] == type && g->chain[who] > line[1])
        line[1] = (uint8_t)g->chain[who];
}

/* number: its line on the kill page, 0 none. fx: what it leaves. how: of the sound. */
typedef struct { uint8_t type, number, fx, sound, how; int16_t points; uint8_t look; } insect;
static const insect k_insects[] = {
    { N2O_T_BEETLE_YELLOW, 1, N2O_T_FX_BEETLE, N2O_SND_BEETLE, N2O_HOW_BANG, 100, 0x1D },
    { N2O_T_BEETLE_RED, 2, N2O_T_FX_BEETLE, N2O_SND_BEETLE, N2O_HOW_BANG, 200, 0x1E },
    { N2O_T_BEETLE_BLUE, 3, N2O_T_FX_BEETLE, N2O_SND_BEETLE, N2O_HOW_BANG, 300, 0x1F },
    { N2O_T_COLORADO, 4, N2O_T_FX_COLORADO, N2O_SND_COLORADO, N2O_HOW_AT, 1000, 0 },
    { N2O_T_LADYBUG, 5, N2O_T_FX_LADYBUG, N2O_SND_LADYBUG, N2O_HOW_AT, 250, 0 },
    { N2O_T_LOUSE, 7, N2O_T_FX_LOUSE, N2O_SND_LOUSE, N2O_HOW_AT, 500, 0 },
    { N2O_T_ANT, 8, N2O_T_FX_ANT, 0, 0, 200, 0 },
    { N2O_T_TERMITE, 9, 0, N2O_SND_TERMITE, N2O_HOW_AT, 800, 0 },
    { N2O_T_SCORPION, 10, N2O_T_FX_SCORPION, N2O_SND_SCORPION, N2O_HOW_BANG, 400, 0x10 },
    { N2O_T_WIDOW, 11, N2O_T_FX_WIDOW, N2O_SND_WIDOW, N2O_HOW_AT, 400, 0 },
    { N2O_T_TARANTULA, 12, N2O_T_FX_TARANTULA, N2O_SND_TARANTULA, N2O_HOW_BANG, 400, 0 },
    { N2O_T_BUTTERFLY, 13, N2O_T_FX_BUTTERFLY, N2O_SND_BUTTERFLY, N2O_HOW_AT, 600, 0 },
    { N2O_T_FLY, 14, N2O_T_FX_FLY, N2O_SND_FLY, N2O_HOW_AT, 500, 0 },
    { N2O_T_WASP, 15, N2O_T_FX_WASP, N2O_SND_WASP, N2O_HOW_BANG, 800, 0 },
    { N2O_T_FIREFLY, 16, N2O_T_FX_BIG_BURST, 0, 0, 750, 0 },
    { N2O_T_FIREFLY_FLYING, 16, N2O_T_FX_BIG_BURST, 0, 0, 750, 0 },
    { N2O_T_MOSQUITO, 17, N2O_T_FX_MOSQUITO, N2O_SND_MOSQUITO, N2O_HOW_BANG, 100, 0 },
    { N2O_T_LARVA, 18, N2O_T_FX_EGG, N2O_SND_LARVA, N2O_HOW_AT, 600, 1 },
    { N2O_T_CATERPILLAR, 19, N2O_T_FX_CATERPILLAR, N2O_SND_CATERPILLAR, N2O_HOW_AT, 400, 0 },
    { N2O_T_CATERPILLAR_LOOSE, 20, N2O_T_FX_CATERPILLAR, N2O_SND_CATERPILLAR, N2O_HOW_AT, 150, 0 },
    { N2O_T_LAST_BOSS, 0, N2O_T_FX_BIG_BURST, N2O_SND_LAST_BOSS, N2O_HOW_AT, 0, 1 },
    { N2O_T_BONUS_EGG, 0, N2O_T_FX_EGG, N2O_SND_BONUS_EGG, N2O_HOW_AT, 0, 0 },
};

static const insect *insect_of(int type)
{
    for (size_t i = 0; i < sizeof k_insects / sizeof k_insects[0]; i++)
        if (k_insects[i].type == type)
            return &k_insects[i];
    return NULL;
}

/* It tumbles on, dropping explosions, and still counts as alive. */
static void termite_falls(n2o_game *g, n2o_object *o)
{
    o->type = N2O_T_TERMITE_DEAD;
    o->flags = 0x18;
    o->model = 0;
    o->timer = -200;
    o->state = 0;
    o->sub = (uint8_t)g->rng;
}

/* What only one kind does when it dies, before it is gone. Returns points on top of the table's. */
static int32_t last_act(n2o_game *g, n2o_object *o, int who)
{
    switch (o->type) {
    case N2O_T_SCORPION: scorpion_award(g, who); break;
    case N2O_T_BUTTERFLY: g->boss_damage += o->boss ? 2 : 0; break;
    case N2O_T_MOSQUITO: n2o_emit_effect(g, N2O_T_FX_SPRAY, o, who, 1); break;
    case N2O_T_COLORADO: colorado_clouds(g, o); break;
    case N2O_T_WIDOW: widow_offspring(g, o); break;
    case N2O_T_LAST_BOSS: n2o_score_add(g, who, 2000); break;
    case N2O_T_CATERPILLAR: n2o_caterpillar_split(g, (int16_t)o->state); break;
    case N2O_T_CATERPILLAR_LOOSE: return loose_segment_killed(g, o, who);
    case N2O_T_ANT:
        if (ant_killed(g, o, who))
            n2o_population_add(g, 1);       /* the group was planned as one */
        break;
    case N2O_T_LARVA: n2o_population_add(g, 1); break;      /* it was never counted */
    default: break;
    }
    return 0;
}

static void insect_killed(n2o_game *g, n2o_object *o, int who, weapon_kind how)
{
    const insect *k = insect_of(o->type);
    const n2o_object seen = *o;
    const int slot = n2o_object_slot(g, o), type = o->type == N2O_T_FIREFLY_FLYING ? N2O_T_FIREFLY : o->type;
    const bool shot = type >= N2O_T_ENEMY_SHOT && type <= N2O_T_WASP_SHOT;
    int32_t points = 0;
    if (shot) {                             /* gone, but not a kill */
        if (type != N2O_T_WASP_SHOT)
            n2o_emit_sound_stop(g, o);
    } else {
        g->enemies_left--;
        g->kills++;
    }
    if (k) {
        points = k->points + last_act(g, o, who);
        if (k->sound)
            n2o_emit_sound_at(g, k->sound, (n2o_sound_how)k->how, o);
        const int look = type == N2O_T_ANT ? o->model : k->fx == N2O_T_FX_CATERPILLAR ? g->rng : k->look;
        if (k->fx)
            n2o_burst(g, o, k->fx, who, look);
        else
            termite_falls(g, o);
    } else {
        n2o_object_free(o);
        o->boss = 0;
    }
    if (g->bonus) {
        const int32_t fives = g->kills * 5;
        g->speed_target = N2O_SPEED_MIN + (fives >> 1) + (fives >> 2);
    } else {
        if (!shot)
            drop_crate(g);
        speed_by_kills(g, who);
    }
    if (points) {
        points = chained(g, who, type, points, how);
        n2o_score_add(g, who, points);
    }
    if (k && k->number)
        tally_insect(g, who, k->number, type);
    if (k)
        n2o_emit(g, (n2o_event){ .kind = N2O_EV_KILL, .who = (uint8_t)who, .a = (uint8_t)type, .b = points,
                                 .slot = (uint8_t)slot, .z = seen.z, .lane = seen.lane & 4095 });
}

/* ---------------------------------------------------------------- 8003CF7C */

static void kill(n2o_game *g, n2o_object *o, int who, weapon_kind how)
{
    bool five_coins = false;
    if (o->boss) {
        if (boss_survives(g, o, how))
            return;
        if (o->type != N2O_T_BUTTERFLY) {
            if (o->type != N2O_T_CATERPILLAR_BODY && o->type != N2O_T_LOUSE_BALL)
                n2o_emit_effect(g, N2O_T_FX_BOSS_HIT, o, who, 0);
            five_coins = g->alive < 3 || o->type == N2O_T_MOSQUITO;
        }
    }
    switch (o->type) {
    case N2O_T_LOUSE_BALL: sound_at(g, N2O_SND_NO_EFFECT, o); return;
    case N2O_T_CATERPILLAR_BODY: sound_at(g, N2O_SND_CATERPILLAR_BODY, o); return;
    case N2O_T_MUSHROOM: mushroom_hit(g, o, who); return;
    case N2O_T_MINE: mine_killed(g, o, who); return;
    case N2O_T_COIN: coin_hit(g, o); return;
    case N2O_T_CRATE: crate_hit(g, o, who); return;
    case N2O_T_SPINNER: hard_hit(g, o, who, how, N2O_SND_NO_EFFECT); return;
    case N2O_T_DRILL: hard_hit(g, o, who, how, N2O_SND_DRILL_HIT); return;
    case N2O_T_WEB: web_hit(g, o, who, how); return;
    default: break;
    }
    drop_coins(g, o, five_coins);
    if (o->type == N2O_T_COCOON || o->type == N2O_T_COCOON_FALLING)
        cocoon_killed(g, o, who);
    else if (o->type == N2O_T_BUTTERFLY && o->model != 0x34)
        butterfly_hurt(g, o, who, how);
    else
        insect_killed(g, o, who, how);
}

void n2o_kill(n2o_game *g, n2o_object *o, int who, bool special) { kill(g, o, who & 1, special ? BY_SPECIAL : BY_LASER); }
void n2o_kill_wall(n2o_game *g, n2o_object *o, int who) { kill(g, o, who & 1, BY_WALL); }

/* ---------------------------------------------------------------- losing a life */

void n2o_lead_reset(n2o_game *g, int who)
{
    const int other = who ? 0 : 1;
    g->lead = who ? -4 : 4;
    if (g->tally[other].lives)
        g->lead = -g->lead;
    if (g->boss_health)
        g->lead = 0;
    n2o_split_targets(g, g->speed_target);
}

/* The bookkeeping of 8003C8B8, for every direct hit. A shield saves the ship but not its chain and awards. Must be
 * called before the ship's shield_time is set for the crash, or with N2O_F_CRASHED already on. */
void n2o_life_lost(n2o_game *g, int who)
{
    n2o_player *p = &g->player[who];
    n2o_object *ship = &g->objects[who];
    if (g->split)
        n2o_lead_reset(g, who);
    if (!g->options.cheat_no_reset)
        g->chain_type[who] = g->chain[who] = g->chain_show[who] = 0;
    g->mine_kills[who].bonus = 0;
    p->cocoon_bonus = p->wasp_bonus = p->ant_bonus = p->caterpillar_bonus = p->web_bonus = 0;
    if (p->shield_time && !(ship->flags & N2O_F_CRASHED))
        return;
    if (g->bonus) {                         /* no life lost, but the stage is over */
        g->state = N2O_STATE_FADE;
        g->next_state = N2O_STATE_BETWEEN;
        g->fall_timer = 1;
        g->fall_note = 0x800;
        return;
    }
    /* Outside play (title, fade) the count is taken as 2: it never ends there, but the fade can cost more than one. */
    int lives = g->state != N2O_STATE_PLAY ? 2 : g->tally[who].lives;
    if (!g->options.cheat_lives && !g->options.tutorial)
        lives--;
    g->tally[who].lives = (uint8_t)lives;
    if (lives)
        return;
    n2o_popup_crash(g, who);
    ship->flags = 0;
    if (!g->tally[0].lives && !g->tally[1].lives) {         /* 8003C5B8 */
        g->over_time = 200;
        g->pause_flags |= N2O_PAUSE_GAME_OVER;
    }
}
