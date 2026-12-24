/* The messages of a network game, to bytes and back: wire.h. */
#include "wire.h"

#include "n2o/game/events.h"

#include <string.h>

enum { EVENT_BYTES = 14, SOUNDS = 71, POPUPS = N2O_POPUP_CRASH + 1, Z_MOST = 1 << 17 };

void net_put(net_out *o, uint32_t value, int bytes)
{
    if (o->end - o->at < bytes) {
        o->full = true;
        return;
    }
    for (int i = 0; i < bytes; i++)
        *o->at++ = (uint8_t)(value >> 8 * i);
}

uint32_t net_get(net_in *i, int bytes)
{
    uint32_t value = 0;
    if (i->bad || i->end - i->at < bytes) {
        i->bad = true;
        return 0;
    }
    for (int k = 0; k < bytes; k++)
        value |= (uint32_t)*i->at++ << 8 * k;
    return value;
}

/* A value above `most` spoils the message. */
static uint32_t limited(net_in *i, int bytes, uint32_t most)
{
    const uint32_t v = net_get(i, bytes);
    if (v > most)
        i->bad = true;
    return v;
}

/* ---------------------------------------------------------------- events */

static void put_event(net_out *o, const net_event *n)
{
    const n2o_event *e = &n->e;
    net_put(o, n->ago, 1);
    net_put(o, e->kind, 1);
    net_put(o, e->who, 1);
    net_put(o, e->a, 1);
    net_put(o, e->slot, 1);
    net_put(o, (uint32_t)e->b, 4);
    net_put(o, (uint32_t)e->z, 3);
    net_put(o, e->lane, 2);
}

static bool event_makes_sense(const n2o_event *e)
{
    if (e->slot >= N2O_OBJECTS && e->slot != N2O_NO_SLOT)
        return false;
    switch (e->kind) {
    case N2O_EV_EFFECT: return n2o_type_is_effect(e->a);
    case N2O_EV_SOUND: return e->a < SOUNDS;
    case N2O_EV_SOUND_STOP: return e->slot != N2O_NO_SLOT;
    case N2O_EV_RUMBLE: return e->a <= 2 && e->b >= 0 && e->b <= 1000;
    case N2O_EV_POPUP: return e->a < POPUPS;
    case N2O_EV_STRIPE: case N2O_EV_KILL: return e->a < N2O_T_COUNT;
    case N2O_EV_CRASH: return e->who < 2;
    default: return false;
    }
}

static void get_event(net_in *i, net_event *n)
{
    n->ago = (uint8_t)net_get(i, 1);
    n->e = (n2o_event){ .kind = (uint8_t)net_get(i, 1) };
    n->e.who = (uint8_t)limited(i, 1, N2O_BOTH);
    n->e.a = (uint8_t)net_get(i, 1);
    n->e.slot = (uint8_t)net_get(i, 1);
    n->e.b = (int32_t)net_get(i, 4);
    n->e.z = (int32_t)limited(i, 3, Z_MOST - 1);
    n->e.lane = (uint16_t)limited(i, 2, 4095);
    if (!event_makes_sense(&n->e))
        i->bad = true;
}

/* ---------------------------------------------------------------- the messages */

int net_write(const net_message *m, uint8_t *out, int size)
{
    net_out o = { out, out + size, false };
    net_put(&o, (uint32_t)m->type, 1);
    switch (m->type) {
    case NET_HELLO:
        net_put(&o, NET_MAGIC, 4);
        net_put(&o, m->u.hello.protocol, 2);
        net_put(&o, m->u.hello.data, 4);
        net_put(&o, m->u.hello.rules, 2);
        net_put(&o, m->u.hello.ship, 1);
        for (int i = 0; i < 11; i++)
            net_put(&o, m->u.hello.buttons[i], 2);
        break;
    case NET_WELCOME:
        net_put(&o, m->u.welcome.protocol, 2);
        net_put(&o, m->u.welcome.data, 4);
        net_put(&o, m->u.welcome.rules, 2);
        net_put(&o, m->u.welcome.interval, 1);
        break;
    case NET_REFUSE:
        net_put(&o, m->u.refuse.reason, 1);
        net_put(&o, m->u.refuse.protocol, 2);
        break;
    case NET_LEVEL:
        net_put(&o, m->u.level.serial, 1);
        net_put(&o, m->u.level.stage, 1);
        net_put(&o, m->u.level.bonus, 1);
        net_put(&o, m->u.level.difficulty, 1);
        net_put(&o, m->u.level.players, 1);
        net_put(&o, m->u.level.rules, 2);
        net_put(&o, m->u.level.ship[0], 1);
        net_put(&o, m->u.level.ship[1], 1);
        net_put(&o, m->u.level.tick, 4);
        break;
    case NET_READY: net_put(&o, m->u.ready.serial, 1); break;
    case NET_BYE: net_put(&o, m->u.bye.reason, 1); break;
    case NET_EVENTS_SENT:
        net_put(&o, m->u.events.tick, 4);
        net_put(&o, m->u.events.serial, 1);
        net_put(&o, m->u.events.count, 1);
        for (int i = 0; i < m->u.events.count && i < NET_EVENTS; i++)
            put_event(&o, &m->u.events.event[i]);
        break;
    case NET_INPUT:
        net_put(&o, m->u.input.newest, 4);
        net_put(&o, m->u.input.seen, 4);
        net_put(&o, m->u.input.count, 1);
        for (int i = 0; i < m->u.input.count && i < NET_INPUTS; i++) {
            net_put(&o, m->u.input.pad[i].held, 2);
            net_put(&o, (uint8_t)m->u.input.pad[i].x, 1);
            net_put(&o, (uint8_t)m->u.input.pad[i].y, 1);
        }
        break;
    default: return 0;
    }
    return o.full ? 0 : (int)(o.at - out);
}

/* -127 .. 127: -128 has no counterpart. */
static int8_t get_axis(net_in *i)
{
    const uint32_t v = net_get(i, 1);
    if (v == 128)
        i->bad = true;
    return (int8_t)(v < 128 ? (int)v : (int)v - 256);
}

static void read_hello(net_in *i, net_hello *h)
{
    if (net_get(i, 4) != NET_MAGIC)
        i->bad = true;
    h->protocol = (uint16_t)net_get(i, 2);
    h->data = net_get(i, 4);
    h->rules = (uint16_t)net_get(i, 2);
    h->ship = (uint8_t)limited(i, 1, N2O_SHIPS - 1);
    for (int b = 0; b < 11; b++)
        h->buttons[b] = (uint16_t)net_get(i, 2);
}

static void read_level(net_in *i, net_level *l)
{
    l->serial = (uint8_t)net_get(i, 1);
    l->stage = (uint8_t)limited(i, 1, 29);
    l->bonus = (uint8_t)limited(i, 1, 2);
    l->difficulty = (uint8_t)limited(i, 1, N2O_EASY);
    l->players = (uint8_t)limited(i, 1, 3);
    l->rules = (uint16_t)net_get(i, 2);
    l->ship[0] = (uint8_t)limited(i, 1, N2O_SHIPS - 1);
    l->ship[1] = (uint8_t)limited(i, 1, N2O_SHIPS - 1);
    l->tick = net_get(i, 4);
}

bool net_read(net_message *m, const uint8_t *data, int size)
{
    net_in i = { data, data + size, false };
    memset(m, 0, sizeof *m);
    m->type = (int)net_get(&i, 1);
    switch (m->type) {
    case NET_HELLO: read_hello(&i, &m->u.hello); break;
    case NET_WELCOME:
        m->u.welcome.protocol = (uint16_t)net_get(&i, 2);
        m->u.welcome.data = net_get(&i, 4);
        m->u.welcome.rules = (uint16_t)net_get(&i, 2);
        m->u.welcome.interval = (uint8_t)net_get(&i, 1);
        if (m->u.welcome.interval < 1 || m->u.welcome.interval > 10)
            i.bad = true;
        break;
    case NET_REFUSE:
        m->u.refuse.reason = (uint8_t)limited(&i, 1, N2O_NET_WHYS - 1);
        m->u.refuse.protocol = (uint16_t)net_get(&i, 2);
        break;
    case NET_LEVEL: read_level(&i, &m->u.level); break;
    case NET_READY: m->u.ready.serial = (uint8_t)net_get(&i, 1); break;
    case NET_BYE: m->u.bye.reason = (uint8_t)limited(&i, 1, N2O_NET_WHYS - 1); break;
    case NET_EVENTS_SENT:
        m->u.events.tick = net_get(&i, 4);
        m->u.events.serial = (uint8_t)net_get(&i, 1);
        m->u.events.count = (uint8_t)limited(&i, 1, NET_EVENTS);
        for (int e = 0; e < m->u.events.count && !i.bad; e++)
            get_event(&i, &m->u.events.event[e]);
        break;
    case NET_INPUT:
        m->u.input.newest = net_get(&i, 4);
        m->u.input.seen = net_get(&i, 4);
        m->u.input.count = (uint8_t)limited(&i, 1, NET_INPUTS);
        for (int p = 0; p < m->u.input.count && !i.bad; p++) {
            m->u.input.pad[p].held = (uint16_t)net_get(&i, 2);
            m->u.input.pad[p].x = get_axis(&i);
            m->u.input.pad[p].y = get_axis(&i);
        }
        if (!m->u.input.count || m->u.input.newest < m->u.input.count)      /* the first input is number 1 */
            i.bad = true;
        break;
    default: return false;
    }
    return net_done(&i);
}

/* ---------------------------------------------------------------- finding a game */

int net_write_announce(const net_announce *a, uint8_t *out, int size)
{
    net_out o = { out, out + size, false };
    net_put(&o, NET_FIND_MAGIC, 4);
    net_put(&o, a->protocol, 2);
    net_put(&o, a->data, 4);
    net_put(&o, a->port, 2);
    net_put(&o, a->open, 1);
    net_put(&o, 0, 1);
    return o.full ? 0 : (int)(o.at - out);
}

bool net_read_announce(net_announce *a, const uint8_t *data, int size)
{
    net_in i = { data, data + size, false };
    if (net_get(&i, 4) != NET_FIND_MAGIC)
        return false;
    a->protocol = (uint16_t)net_get(&i, 2);
    a->data = net_get(&i, 4);
    a->port = (uint16_t)net_get(&i, 2);
    a->open = (uint8_t)limited(&i, 1, 1);
    limited(&i, 1, 0);
    return net_done(&i) && a->port != 0;
}

/* ---------------------------------------------------------------- rules */

static uint8_t *rule(n2o_options *o, int i)
{
    uint8_t *const k_rule[] = { &o->random_eggs, &o->selectable, &o->hold_fire, &o->cheat_no_reset, &o->cheat_water, &o->cheat_bonus,
                                &o->cheat_firewalls, &o->cheat_weapons, &o->cheat_lives, &o->cheat_levels };
    return i < (int)(sizeof k_rule / sizeof *k_rule) ? k_rule[i] : NULL;
}

uint16_t net_rules_of(const n2o_options *o)
{
    n2o_options copy = *o;
    uint16_t rules = 0;
    for (int i = 0; rule(&copy, i); i++)
        rules |= (uint16_t)((*rule(&copy, i) != 0) << i);
    return rules;
}

void net_rules_set(n2o_options *o, uint16_t rules)
{
    for (int i = 0; rule(o, i); i++)
        *rule(o, i) = rules >> i & 1;
}
