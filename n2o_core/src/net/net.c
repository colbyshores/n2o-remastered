/* Connections: opening, greeting, hearing, closing. The game itself is in host.c and client.c. */
#include "net_local.h"

#include "../game/rules_local.h"

#include <stdlib.h>
#include <string.h>

enum { ANNOUNCE_EVERY = 60, FORGET = 300, NONSENSE = 200, HEARD_MOST = 256 };

/* ---------------------------------------------------------------- the data both must have */

/* FNV-1a over the names and bytes of all levels and tables, which are the same in every target's pack. */
static uint32_t data_number(const n2o_pack *pack)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; pack && i < pack->count; i++) {
        const char *name = pack->entries[i].name;
        if (strncmp(name, "level/", 6) && strncmp(name, "table/", 6))
            continue;
        uint32_t size = 0;
        const uint8_t *data = n2o_pack_find(pack, name, &size);
        for (const char *c = name; *c; c++)
            h = (h ^ (uint8_t)*c) * 16777619u;
        for (uint32_t k = 0; data && k < size; k++)
            h = (h ^ data[k]) * 16777619u;
    }
    return h;
}

/* ---------------------------------------------------------------- life */

n2o_net *n2o_net_new(const n2o_pack *pack, bool local, uint16_t port)
{
    n2o_net *net = calloc(1, sizeof *net);
    if (!net)
        return NULL;
    net->pack = pack;
    net->local = local;
    net->port = port ? port : N2O_NET_PORT;
    net->link.finder = -1;
    net_image_clear(&net->nothing);
    return net;
}

void n2o_net_free(n2o_net *net)
{
    if (!net)
        return;
    if (net->connected)
        net_say(net, &(net_message){ .type = NET_BYE, .u.bye.reason = N2O_NET_LEFT }, true);
    net_find_close(&net->link);
    net_link_close(&net->link, N2O_NET_LEFT);
    net_link_close(&net->parting, 0);
    if (net->services)
        plat_net_stop();
    free(net);
}

bool n2o_net_host(const n2o_net *net) { return net && net->role == N2O_NET_IS_HOST; }
bool n2o_net_client(const n2o_net *net) { return net && net->role == N2O_NET_IS_CLIENT; }

n2o_net_stats n2o_net_statistics(const n2o_net *net)
{
    n2o_net_stats s = net->stats;
    uint32_t t[4];
    if (net_link_totals(&net->link, t)) {
        s.bytes_sent = t[0];
        s.bytes_received = t[1];
        s.packets_sent = t[2];
        s.packets_received = t[3];
        s.round_trip = net_link_round_trip(&net->link);
    }
    return s;
}

void net_close(n2o_net *net, n2o_menu *m, n2o_net_why why)
{
    net->stats = n2o_net_statistics(net);
    net_find_close(&net->link);
    net_link_drop(&net->link, 0);
    net_link_close(&net->parting, 0);
    net->parting = net->link;
    net->parting_steps = NET_PARTING;
    net->link = (net_link){ .finder = -1 };
    net->connected = net->greeted = false;
    m->net.state = N2O_NET_OFF;
    m->net.want = N2O_NET_WANT_NOTHING;
    m->net.why = (uint8_t)why;
    m->net.found_count = 0;
    if (why != N2O_NET_FINE)
        plat_log("net: closed, reason %d", (int)why);
}

net_image *net_image_of(n2o_net *net, uint32_t tick)
{
    if (!tick)
        return &net->nothing;
    net_image *i = &net->image[tick / NET_INTERVAL % NET_IMAGES];
    return i->tick == tick ? i : NULL;
}

/* ---------------------------------------------------------------- talking */

void net_note_length(n2o_net *net, int size)
{
    if ((uint32_t)size > net->stats.largest)
        net->stats.largest = (uint32_t)size;
}

void net_say(n2o_net *net, const net_message *m, bool reliable)
{
    uint8_t data[NET_LINK_BYTES];
    const int size = net_write(m, data, (int)sizeof data);
    net_note_length(net, size);
    net_link_send(&net->link, data, size, reliable);
}

/* The sockets go when the last word is through. */
static void part(n2o_net *net)
{
    int size;
    if (!net->parting_steps)
        return;
    while (net_link_next(&net->parting, net->packet, (int)sizeof net->packet, &size) != NET_NOTHING)
        ;
    net_link_flush(&net->parting);
    if (--net->parting_steps)
        return;
    net_link_close(&net->parting, 0);
    if (net->services && !net->link.host && net->link.finder < 0) {
        plat_net_stop();
        net->services = false;
    }
}

static bool begin(n2o_net *net, n2o_menu *m)
{
    net_link_close(&net->parting, 0);                      /* the port may be wanted again */
    net->parting_steps = 0;
    net->services = net->services || plat_net_start();
    if (!net->services) {
        net_close(net, m, N2O_NET_NO_SOCKET);
        return false;
    }
    if (!net->data_known)
        net->data = data_number(net->pack);
    net->data_known = true;
    net->quiet = net->waited = 0;
    net->tick = 0;
    memset(&net->stats, 0, sizeof net->stats);
    return true;
}

static void begin_host(n2o_net *net, n2o_menu *m)
{
    if (!begin(net, m))
        return;
    if (!net_link_host(&net->link, net->port, net->local)) {
        net_close(net, m, N2O_NET_NO_SOCKET);
        return;
    }
    net_find_open(&net->link, false, net->local);       /* without it he can still type the address */
    m->net.own_known = net->local || plat_net_address(m->net.own);
    if (net->local)
        memcpy(m->net.own, (const uint8_t[4]){ 127, 0, 0, 1 }, 4);
    m->net.state = N2O_NET_HOSTING;
    m->net.why = N2O_NET_FINE;
    plat_log("net: waiting for a player on port %d%s", net->port, net->local ? ", this machine only" : "");
}

static void begin_search(n2o_net *net, n2o_menu *m)
{
    if (!begin(net, m))
        return;
    if (!net_find_open(&net->link, true, net->local)) {
        net_close(net, m, N2O_NET_NO_SOCKET);
        return;
    }
    m->net.state = N2O_NET_SEARCHING;
    m->net.found_count = 0;
}

static void begin_join(n2o_net *net, n2o_menu *m)
{
    if (m->net.state == N2O_NET_SEARCHING) {
        net_find_close(&net->link);
        net->waited = 0;
    } else if (!begin(net, m))
        return;
    const uint8_t *ip = m->net.address;
    if (!net_link_join(&net->link, ip, m->net.port ? m->net.port : net->port, net->local)) {
        net_close(net, m, N2O_NET_NO_SOCKET);
        return;
    }
    m->net.state = N2O_NET_CONNECTING;
    m->net.why = N2O_NET_FINE;
    plat_log("net: calling a host");
}

/* What the page wants against what there is. */
static void follow_page(n2o_net *net, n2o_menu *m)
{
    n2o_net_menu *p = &m->net;
    const bool open = p->state != N2O_NET_OFF;
    switch (p->want) {
    case N2O_NET_WANT_HOST:
        if (!open)
            begin_host(net, m);
        break;
    case N2O_NET_WANT_SEARCH:
        if (!open)
            begin_search(net, m);
        break;
    case N2O_NET_WANT_JOIN:
        if (!open || p->state == N2O_NET_SEARCHING)
            begin_join(net, m);
        break;
    default:
        if (open)
            net_close(net, m, N2O_NET_FINE);
    }
}

/* ---------------------------------------------------------------- finding */

static void announce(n2o_net *net, const n2o_menu *m)
{
    uint8_t data[32];
    if (net->waited % ANNOUNCE_EVERY != 1 || m->net.state != N2O_NET_HOSTING)
        return;
    const net_announce a = { .protocol = N2O_NET_PROTOCOL, .data = net->data, .port = net->port, .open = !net->link.peer };
    net_find_send(&net->link, data, net_write_announce(&a, data, (int)sizeof data));
}

static void found(n2o_net *net, n2o_net_menu *p, const net_announce *a, const uint8_t ip[4])
{
    int at = 0;
    while (at < p->found_count && (memcmp(p->found[at].ip, ip, 4) || p->found[at].port != a->port))
        at++;
    if (at == N2O_NET_FOUND)
        return;
    if (at == p->found_count)
        p->found_count++;
    p->found[at] = (n2o_net_found){ .port = a->port, .open = a->open, .same = a->protocol == N2O_NET_PROTOCOL && a->data == net->data };
    memcpy(p->found[at].ip, ip, 4);
}

static void search(n2o_net *net, n2o_menu *m)
{
    n2o_net_menu *p = &m->net;
    uint8_t data[64], ip[4];
    for (int i = 0; i < 16; i++) {
        net_announce a;
        const int size = net_find_next(&net->link, data, (int)sizeof data, ip);
        if (!size)
            break;
        if (net_read_announce(&a, data, size))
            found(net, p, &a, ip);
        else
            net->stats.rejected++;
    }
    for (int i = 0; i < p->found_count; i++)
        if (++p->found[i].age > FORGET) {
            memmove(&p->found[i], &p->found[i + 1], (size_t)(p->found_count - i - 1) * sizeof p->found[0]);
            p->found_count--;
            i--;
        }
}

/* ---------------------------------------------------------------- hearing */

static void greet(n2o_net *net, const n2o_menu *m)
{
    net_message hello = { .type = NET_HELLO, .u.hello = { .protocol = N2O_NET_PROTOCOL, .data = net->data, .rules = net_rules_of(&m->options), .ship = m->ship[0] } };
    memcpy(hello.u.hello.buttons, m->buttons[0], sizeof hello.u.hello.buttons);
    net_say(net, &hello, true);
}

/* Protocol and data must be the same. The rules need not: the host's are used by both, and the client is told them. */
static void answer(n2o_net *net, n2o_menu *m, const net_hello *h)
{
    const n2o_net_why no = h->protocol != N2O_NET_PROTOCOL ? N2O_NET_OTHER_VERSION : h->data != net->data ? N2O_NET_OTHER_DATA : N2O_NET_FINE;
    if (no != N2O_NET_FINE) {
        net_say(net, &(net_message){ .type = NET_REFUSE, .u.refuse = { .reason = (uint8_t)no, .protocol = N2O_NET_PROTOCOL } }, true);
        net_link_drop(&net->link, 0);
        plat_log("net: refused a player, reason %d", (int)no);
        return;
    }
    const uint16_t rules = net_rules_of(&m->options);
    net_say(net, &(net_message){ .type = NET_WELCOME, .u.welcome = { .protocol = N2O_NET_PROTOCOL, .data = net->data, .rules = rules, .interval = NET_INTERVAL } }, true);
    if (h->rules != rules)
        plat_log("net: his options are %04x, ours %04x are used", h->rules, rules);
    net_find_close(&net->link);
    net_host_meet(net, m, h);
}

static void hear_reply(n2o_net *net, n2o_menu *m, n2o_game *g, const net_message *r)
{
    if (r->type == NET_WELCOME) {
        const net_welcome *w = &r->u.welcome;
        if (w->protocol != N2O_NET_PROTOCOL || w->interval != NET_INTERVAL)
            net_close(net, m, N2O_NET_OTHER_VERSION);
        else if (w->data != net->data)
            net_close(net, m, N2O_NET_OTHER_DATA);
        else
            net_client_meet(net, m, g);
    } else if (r->type == NET_REFUSE)
        net_close(net, m, r->u.refuse.reason ? (n2o_net_why)r->u.refuse.reason : N2O_NET_NO_ANSWER);
}

static void lost(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_net_why why)
{
    if (net->role == N2O_NET_IS_CLIENT)
        net_client_over(net, m, g, why);
    else if (net->role == N2O_NET_IS_HOST)
        net_host_left(net, m, g, why);
    else if (m->net.state == N2O_NET_CONNECTING)
        net_close(net, m, net->greeted ? N2O_NET_CUT : N2O_NET_NO_ANSWER);
}

static void hear(n2o_net *net, n2o_menu *m, n2o_game *g, int size)
{
    net_message message;
    if (size > 0 && net->packet[0] == NET_STATE) {
        if (net->role == N2O_NET_IS_CLIENT)         /* else it has overtaken the greeting */
            net_client_state(net, net->packet, size);
        return;
    }
    if (!net_read(&message, net->packet, size)) {
        if (++net->stats.rejected > NONSENSE) {
            net_link_drop(&net->link, 0);
            lost(net, m, g, N2O_NET_OTHER_VERSION);
        }
        return;
    }
    net->quiet = 0;
    if (message.type == NET_BYE && net->role != N2O_NET_ALONE)
        lost(net, m, g, message.u.bye.reason == N2O_NET_YOU_LEFT ? N2O_NET_YOU_LEFT : N2O_NET_LEFT);
    else if (net->role == N2O_NET_IS_HOST)
        net_host_hear(net, &message);
    else if (net->role == N2O_NET_IS_CLIENT)
        net_client_hear(net, m, g, &message);
    else if (m->net.state == N2O_NET_HOSTING && message.type == NET_HELLO)
        answer(net, m, &message.u.hello);
    else if (m->net.state == N2O_NET_CONNECTING)
        hear_reply(net, m, g, &message);
}

static void listen(n2o_net *net, n2o_menu *m, n2o_game *g)
{
    for (int i = 0; i < HEARD_MOST; i++) {
        int size = 0;
        switch (net_link_next(&net->link, net->packet, (int)sizeof net->packet, &size)) {
        case NET_MET:
            net->waited = 0;
            net->greeted = true;
            if (m->net.state == N2O_NET_CONNECTING)
                greet(net, m);
            break;
        case NET_LOST:
            lost(net, m, g, net->link.parting == N2O_NET_LEFT ? N2O_NET_LEFT : N2O_NET_CUT);
            break;
        case NET_DATA: hear(net, m, g, size); break;
        default: return;
        }
    }
}

void n2o_net_update(n2o_net *net, n2o_menu *m, n2o_game *g)
{
    if (!net)
        return;
    part(net);
    if (net->role == N2O_NET_ALONE)
        follow_page(net, m);
    if (m->net.state != N2O_NET_OFF || net->link.host) {
        net->waited++;
        net->quiet++;
        listen(net, m, g);
    }
    if (m->net.state == N2O_NET_HOSTING) {
        announce(net, m);
        if (net->link.peer && net->waited > NET_ANSWER) {       /* connected, but says nothing */
            net_link_drop(&net->link, 0);
            net->waited = 0;
        }
    } else if (m->net.state == N2O_NET_SEARCHING)
        search(net, m);
    else if (m->net.state == N2O_NET_CONNECTING && net->waited > NET_ANSWER)
        net_close(net, m, N2O_NET_NO_ANSWER);
    if (net->connected && net->quiet > NET_GONE)
        lost(net, m, g, N2O_NET_CUT);
    if (net->role == N2O_NET_IS_HOST)
        net_host_update(net, m, g);
    net_link_flush(&net->link);
}
