/* Module 4, enemies: what an egg becomes (800321F0), and the places where things appear (80039150, 8003908C). */
#include "enemy_private.h"

enum { STRIPE_WHITE = 0x1A, SPAWN_AHEAD = 26 * N2O_SEGMENT, COCOONS_UNTIL = 48 };

/* 15 classes share their start: a type, a model, the flags, and a random number in one or two fields. */
typedef enum { ROLL_NONE, ROLL_STATE_5BIT, ROLL_TIMER_5BIT, ROLL_TIMER, ROLL_BOTH } roll_kind;
typedef struct { uint8_t type, model; uint16_t flags; uint8_t roll, boss_health; } birth;

/* boss_health 0: the 10 every boss starts with. */
static const birth k_birth[21] = {
    [N2O_C_BEETLE] = { N2O_T_BEETLE_YELLOW, 0x04, 0x83A, ROLL_STATE_5BIT, 0 },
    [N2O_C_SCORPION] = { N2O_T_SCORPION, 0x0B, 0x839, ROLL_NONE, 20 },
    [N2O_C_BUTTERFLY] = { N2O_T_BUTTERFLY_FLYING, 0x32, 0x05B, ROLL_NONE, 0 },
    [N2O_C_MOSQUITO] = { N2O_T_MOSQUITO, 0x49, 0x830, ROLL_BOTH, 0 },
    [N2O_C_WIDOW] = { N2O_T_WIDOW, 0x00, 0x83A, ROLL_STATE_5BIT, 25 },
    [N2O_C_WASP] = { N2O_T_WASP, 0x4C, 0x050, ROLL_TIMER_5BIT, 0 },
    [N2O_C_TARANTULA] = { N2O_T_TARANTULA, 0x4B, 0x83A, ROLL_STATE_5BIT, 0 },
    [N2O_C_FLY] = { N2O_T_FLY, 0x48, 0x830, ROLL_BOTH, 0 },
    [N2O_C_COLORADO] = { N2O_T_COLORADO, 0x54, 0x830, ROLL_STATE_5BIT, 0 },
    [N2O_C_TERMITE] = { N2O_T_TERMITE, 0x00, 0x830, ROLL_TIMER, 0 },
    [N2O_C_LADYBUG] = { N2O_T_LADYBUG, 0x56, 0x83B, ROLL_STATE_5BIT, 0 },
    [N2O_C_MUSHROOM] = { N2O_T_MUSHROOM, 0x52, 0x830, ROLL_STATE_5BIT, 0 },
    [N2O_C_LOUSE] = { N2O_T_LOUSE, 0x69, 0x830, ROLL_TIMER, 15 },
    [N2O_C_FIREFLY] = { N2O_T_FIREFLY, 0x00, 0x83B, ROLL_TIMER_5BIT, 5 },
    [N2O_C_LAST_BOSS] = { N2O_T_LAST_BOSS, 0x00, 0x8830, ROLL_STATE_5BIT, 25 },
};

static void roll_start(n2o_game *g, n2o_object *o, roll_kind kind)
{
    if (kind == ROLL_NONE)
        return;
    const uint16_t r = n2o_rand(g);
    if (kind == ROLL_STATE_5BIT || kind == ROLL_BOTH)
        o->state = kind == ROLL_BOTH ? r : r & 31;
    if (kind != ROLL_STATE_5BIT)
        o->timer = (int16_t)(kind == ROLL_TIMER_5BIT ? r & 31 : r);
}

/* It keeps what the egg had in the fields that are not set here: the widow, for one, starts from the egg's timer. */
static void hatch(n2o_game *g, n2o_object *o, const birth *b)
{
    o->type = b->type;
    o->model = b->model;
    o->flags = b->flags;
    roll_start(g, o, (roll_kind)b->roll);
}

static int hatch_cocoon(n2o_game *g, n2o_object *o, int health)
{
    const bool falling = (g->rng & 0x14) == 0;      /* looks at the random stream without moving it on */
    o->type = falling ? N2O_T_COCOON_FALLING : N2O_T_COCOON;
    o->model = falling ? 0x37 : 0x17;
    o->flags = falling ? 0x830 : 0x832;
    o->health = (uint8_t)health;
    o->timer = (int16_t)g->rng;
    g->enemies_left++;                              /* it will burst into two; population does not know yet */
    return health;
}

/* The leader and four that follow it. `link` is the leader's slot x 32. Returns the health of all together. */
static int hatch_ants(n2o_game *g, n2o_object *leader, bool boss, int each)
{
    const int group = g->ant_group & 0xFF;
    int health = boss ? each : 0;
    g->ant_group = (uint16_t)(group + 1);
    leader->type = N2O_T_ANT;
    leader->model = 0x75;
    leader->flags = 0x83B;
    leader->state = leader->link = 0;
    leader->timer = (int16_t)group;
    for (int i = 1; i < 5; i++) {
        n2o_object *o = n2o_enemy_new(g, N2O_POOL_ENEMY, N2O_T_ANT, 0x46, 0x83B, leader);
        if (!o)
            break;
        o->link = (uint16_t)(32 * n2o_object_slot(g, leader));
        o->timer = (int16_t)(group | i << 8);
        if (boss) {
            o->boss = 1;
            o->health = (uint8_t)each;
            health += each;
        }
    }
    return health;
}

/* The head and five segments, each a little further along the same track. A head has 5 health even when it is no boss. */
static int hatch_caterpillar(n2o_game *g, n2o_object *head, bool boss, bool last_egg, int lap)
{
    head->type = N2O_T_CATERPILLAR;
    head->model = 0x1B;
    head->flags = 0x830;
    head->timer = 0x1000;
    head->a10 = 0;
    head->sub = 64;
    head->health = (uint8_t)(5 << lap);
    head->state = ++g->caterpillar_id;
    n2o_object *o = NULL;
    for (int i = 1; i <= 5; i++) {
        o = n2o_enemy_new(g, N2O_POOL_ENEMY, N2O_T_CATERPILLAR_BODY, 0x1C, 0x830, head);
        if (!o)
            return boss ? 15 << lap : 0;
        o->boss = last_egg;                         /* the original does not ask here whether bosses are allowed */
        o->sub = (uint8_t)(10 * i);
        o->timer = 0x4000;
        o->state = head->state;
        o->health = (uint8_t)(2 << lap);
    }
    o->model = 0x6D;                                /* the tail */
    return boss ? 15 << lap : 0;
}

/* Fields one class alone sets. */
static void hatch_extra(n2o_game *g, n2o_object *o, int class)
{
    switch (class) {
    case N2O_C_SCORPION:
        o->timer = 0;
        o->state = 0;
        break;
    case N2O_C_BUTTERFLY:                           /* sub: which way it turns; a12: which ship it lands for */
        o->state = 0;
        o->timer = 0;
        o->sub = o->a12 = (uint8_t)g->rng;
        break;
    case N2O_C_COLORADO: o->timer = 50; break;      /* asleep, see n2o_enemy_seen */
    case N2O_C_TERMITE: o->state = 0; break;
    case N2O_C_MUSHROOM:                            /* a target, not an insect */
        o->timer = 0;
        g->enemies_left--;
        break;
    case N2O_C_LOUSE: o->state = (uint16_t)((o->timer & 15) + 7); break;
    case N2O_C_FIREFLY: o->state = 0; break;
    case N2O_C_LAST_BOSS:
        o->a12 = 25;
        o->timer = o->a10 = 0;
        break;
    default: break;
    }
}

static void boss_stripes(n2o_game *g)
{
    for (int point = 2; point < 16; point += 4)
        n2o_emit_stripe(g, g->ring[0].lane[point], STRIPE_WHITE, N2O_BOTH);
}

/* Which class, from the stage's row and the level's own random stream. *last_egg: this one is the boss's. */
static int choose(n2o_game *g, bool *last_egg)
{
    const int stage = g->stage < N2O_LEVELS ? g->stage : 15 + (g->stage - 15) % 15;
    const uint8_t *row = g->data->tables.classes ? g->data->tables.classes[stage] : NULL;
    const int roll = n2o_seed_next(g) >> 10 & 15;
    int class = row ? row[roll] : N2O_C_BEETLE;     /* no table without the player's disc */
    if (class == N2O_C_COCOON && g->enemies_left >= COCOONS_UNTIL)
        class = N2O_C_BEETLE;
    if (g->mushroom_a == 0 || g->mushroom_b == 0)
        class = N2O_C_MUSHROOM;
    *last_egg = g->boss_countdown == 0;
    g->mushroom_a--;
    g->mushroom_b--;
    g->boss_countdown--;
    if (*last_egg && g->allow_boss) {
        class = row ? row[0] : N2O_C_BEETLE;
        if (class == N2O_C_COLORADO)
            class = N2O_C_LAST_BOSS;
    }
    return class;
}

/* 800321F0 */
void n2o_enemy_spawn(n2o_game *g, n2o_object *egg)
{
    bool last_egg;
    const int class = choose(g, &last_egg), lap = g->stage > 14;
    const bool boss = last_egg && g->allow_boss;
    int health = boss ? 10 << lap : 0;              /* of the boss as a whole, for the bar */
    egg->boss = boss;
    egg->sub = 0;
    if (boss) {
        g->boss_active = 1;
        g->boss_damage = 0;
        boss_stripes(g);
    }
    egg->health = (uint8_t)health;
    if (class == N2O_C_COCOON) {
        health = hatch_cocoon(g, egg, boss ? 5 << lap : 0);
    } else if (class == N2O_C_ANTS) {
        health = hatch_ants(g, egg, boss, 10 << lap);
    } else if (class == N2O_C_CATERPILLAR) {
        health = hatch_caterpillar(g, egg, boss, last_egg, lap);
    } else if (class < 21 && k_birth[class].type) {
        hatch(g, egg, &k_birth[class]);
        hatch_extra(g, egg, class);
        if (boss && k_birth[class].boss_health)
            egg->health = (uint8_t)(health = k_birth[class].boss_health << lap);
        if (boss && class == N2O_C_BUTTERFLY)
            health += 2;                            /* its first two hits only wake it: n2o_kill */
    }
    g->eggs_left--;
    if (health)
        g->boss_health = health;
}

/* The two cameras, moved by a lap where needed so that they can be compared. */
static void cameras(const n2o_game *g, int32_t *one, int32_t *two)
{
    const int32_t half = g->tube_length >> 1;
    if (*two < *one) {
        if (*one - *two > half)
            *two += g->tube_length;
    } else if (*two - *one > half) {
        *one += g->tube_length;
    }
}

static int32_t onto_tube(const n2o_game *g, int32_t z)
{
    while (z >= g->tube_length)
        z -= g->tube_length;
    return z;
}

/* 80039150. If the other view would see the thing appear, it goes in front of that one too: spawn_view 2 and 3. */
int32_t n2o_spawn_ahead(n2o_game *g, int turn)
{
    int32_t one = g->camera[0].z, two = g->camera[1].z;
    int view;
    if (turn == 2) {
        view = g->tally[0].lives == 0;
        if (view)
            one = two;
    } else {
        view = g->tally[1].lives != 0;
        if (!view)
            two = one;
    }
    cameras(g, &one, &two);
    const int32_t mine = view ? two : one, other = view ? one : two;
    const bool both = mine < other && other < mine + SPAWN_AHEAD;
    g->spawn_view = view | (both ? 2 : 0);
    return onto_tube(g, (both ? other : mine) + SPAWN_AHEAD);
}

/* 8003908C: the camera furthest back, when the two are close; else the one that `turn` names. */
int32_t n2o_spawn_behind(const n2o_game *g, int turn)
{
    int32_t one = g->camera[0].z, two = g->camera[1].z;
    if (g->tally[0].lives == 0)
        return two;
    if (g->tally[1].lives == 0)
        return one;
    cameras(g, &one, &two);
    if (two < one) {
        if (one < two + SPAWN_AHEAD)
            one = two;
    } else if (one < two && two < one + SPAWN_AHEAD) {
        two = one;
    }
    return onto_tube(g, turn ? two : one);
}
