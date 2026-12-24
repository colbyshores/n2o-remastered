/* ENet and the datagrams that find a game: link.h. ENet 1.3.18, third_party/enet, unmodified. */
#include "link.h"

#include "n2o/net.h"

#include <enet/enet.h>
#include <string.h>

enum { CHANNELS = 2, RELIABLE = 0, QUICK = 1, GIVE_UP = 30000, TRIES = 1 << 20, AGAIN_LEAST = 100, AGAIN_MOST = 800, FULL_HOST = 2 };

static bool started;                        /* enet_initialize: once for the program; it only sets the clock */

static bool start(void)
{
    if (!started)
        started = enet_initialize() == 0;
    return started;
}

static ENetAddress address_of(const uint8_t ip[4], uint16_t port)
{
    ENetAddress a = { .port = port };
    memcpy(&a.host, ip, 4);                 /* network order in memory, as ENet keeps it */
    return a;
}
static const uint8_t k_this_machine[4] = { 127, 0, 0, 1 }, k_everybody[4] = { 255, 255, 255, 255 };

/* Once connected: both sides compare these numbers while they connect. ENet drops unreliable packets by itself when the
 * round trip varies; the states must keep their beat instead. It also gives up when one message has been lost six
 * times over, which a bad radio does every few minutes; net.c counts the silence itself. */
static void set_up(ENetPeer *peer)
{
    enet_peer_throttle_configure(peer, ENET_PEER_PACKET_THROTTLE_INTERVAL, ENET_PEER_PACKET_THROTTLE_SCALE, 0);
    enet_peer_timeout(peer, TRIES, GIVE_UP, GIVE_UP);
}

bool net_link_host(net_link *l, uint16_t port, bool local)
{
    ENetAddress at = { .host = ENET_HOST_ANY, .port = port };
    if (local)
        at = address_of(k_this_machine, port);
    l->local = local;
    l->peer = NULL;
    l->host = start() ? enet_host_create(&at, FULL_HOST, CHANNELS, 0, 0) : NULL;
    if (l->host) {
        l->host->mtu = NET_LINK_BYTES;
        l->host->maximumPacketSize = l->host->maximumWaitingData = 64 * 1024;       /* nobody makes us keep more */
    }
    return l->host != NULL;
}

bool net_link_join(net_link *l, const uint8_t ip[4], uint16_t port, bool local)
{
    const ENetAddress own = address_of(k_this_machine, 0), to = address_of(ip, port);
    l->local = local;
    l->peer = NULL;
    if (local && ip[0] != 127)
        return false;
    l->host = start() ? enet_host_create(local ? &own : NULL, 1, CHANNELS, 0, 0) : NULL;
    if (!l->host)
        return false;
    l->host->mtu = NET_LINK_BYTES;
    l->host->maximumPacketSize = l->host->maximumWaitingData = 64 * 1024;
    l->peer = enet_host_connect(l->host, &to, CHANNELS, N2O_NET_PROTOCOL);
    if (!l->peer) {
        net_link_close(l, 0);
        return false;
    }
    return true;
}

void net_link_drop(net_link *l, uint32_t word)
{
    if (l->peer)
        enet_peer_disconnect_later(l->peer, word);
    l->peer = NULL;
}

void net_link_close(net_link *l, uint32_t word)
{
    if (!l->host)
        return;
    enet_host_flush(l->host);
    if (l->peer)
        enet_peer_disconnect_now(l->peer, word);
    enet_host_destroy(l->host);
    l->host = NULL;
    l->peer = NULL;
}

void net_link_send(net_link *l, const uint8_t *data, int size, bool reliable)
{
    if (!l->peer || size <= 0)
        return;
    ENetPacket *packet = enet_packet_create(data, (size_t)size, reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (packet && enet_peer_send(l->peer, reliable ? RELIABLE : QUICK, packet) < 0)
        enet_packet_destroy(packet);
}

/* ENet waits twice as long after each lost copy of a message, and all later ones wait behind it: at 15% loss that is ten
 * seconds and more now and then. Our few small messages may as well be repeated at an even pace. */
static void hurry(ENetPeer *peer)
{
    const enet_uint32 round_trip = 2 * peer->roundTripTime;
    const enet_uint32 most = round_trip < AGAIN_LEAST ? AGAIN_LEAST : round_trip > AGAIN_MOST ? AGAIN_MOST : round_trip;
    ENetList *sent = &peer->sentReliableCommands;
    for (ENetListIterator i = enet_list_begin(sent); i != enet_list_end(sent); i = enet_list_next(i)) {
        ENetOutgoingCommand *c = (ENetOutgoingCommand *)(void *)i;
        if (c->roundTripTimeout <= most)
            continue;
        c->roundTripTimeout = most;
        if (i == enet_list_begin(sent))
            peer->nextTimeout = c->sentTime + most;
    }
}

void net_link_flush(net_link *l)
{
    if (!l->host)
        return;
    if (l->peer)
        hurry(l->peer);
    enet_host_flush(l->host);
}

net_happening net_link_next(net_link *l, uint8_t *data, int most, int *size)
{
    ENetEvent e;
    while (l->host && enet_host_service(l->host, &e, 0) > 0) {
        switch (e.type) {
        case ENET_EVENT_TYPE_CONNECT:
            if (l->peer && l->peer != e.peer) {
                const uint8_t refuse[4] = { 3, N2O_NET_FULL, N2O_NET_PROTOCOL & 255, N2O_NET_PROTOCOL >> 8 };      /* NET_REFUSE */
                ENetPacket *packet = enet_packet_create(refuse, sizeof refuse, ENET_PACKET_FLAG_RELIABLE);
                if (packet && enet_peer_send(e.peer, RELIABLE, packet) < 0)
                    enet_packet_destroy(packet);
                enet_peer_disconnect_later(e.peer, 0);
                break;
            }
            l->peer = e.peer;
            set_up(e.peer);
            return NET_MET;
        case ENET_EVENT_TYPE_DISCONNECT:
            if (e.peer != l->peer)
                break;
            l->peer = NULL;
            l->parting = e.data;
            return NET_LOST;
        case ENET_EVENT_TYPE_RECEIVE: {
            const bool good = e.peer == l->peer && e.packet->dataLength <= (size_t)most;
            if (good) {
                *size = (int)e.packet->dataLength;
                memcpy(data, e.packet->data, e.packet->dataLength);
            }
            enet_packet_destroy(e.packet);
            if (good)
                return NET_DATA;
            break;
        }
        default: break;
        }
    }
    return NET_NOTHING;
}

int net_link_round_trip(const net_link *l) { return l->peer ? (int)l->peer->roundTripTime : 0; }

bool net_link_totals(const net_link *l, uint32_t out[4])
{
    if (!l->host)
        return false;
    out[0] = l->host->totalSentData;
    out[1] = l->host->totalReceivedData;
    out[2] = l->host->totalSentPackets;
    out[3] = l->host->totalReceivedPackets;
    return true;
}

/* ---------------------------------------------------------------- finding a game */

bool net_find_open(net_link *l, bool listen, bool local)
{
    l->local = local;
    l->finder = -1;
    if (!start())
        return false;
    const ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL)
        return false;
    ENetAddress at = { .host = ENET_HOST_ANY, .port = listen ? N2O_NET_FIND_PORT : 0 };
    if (local)
        at = address_of(k_this_machine, at.port);
    bool good = enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1) == 0;
    if (listen)
        enet_socket_set_option(s, ENET_SOCKOPT_REUSEADDR, 1);
    else if (!local)
        good = good && enet_socket_set_option(s, ENET_SOCKOPT_BROADCAST, 1) == 0;
    if (!good || enet_socket_bind(s, &at) < 0) {
        enet_socket_destroy(s);
        return false;
    }
    l->finder = s;
    return true;
}

void net_find_close(net_link *l)
{
    if (l->finder >= 0)
        enet_socket_destroy(l->finder);
    l->finder = -1;
}

void net_find_send(net_link *l, const uint8_t *data, int size)
{
    const ENetAddress to = address_of(l->local ? k_this_machine : k_everybody, N2O_NET_FIND_PORT);
    ENetBuffer b;
    b.data = (void *)(uintptr_t)data;
    b.dataLength = (size_t)size;
    if (l->finder >= 0)
        enet_socket_send(l->finder, &to, &b, 1);
}

int net_find_next(net_link *l, uint8_t *data, int most, uint8_t ip[4])
{
    ENetAddress from;
    ENetBuffer b;
    b.data = data;
    b.dataLength = (size_t)most;
    const int size = l->finder >= 0 ? enet_socket_receive(l->finder, &from, &b, 1) : 0;
    if (size <= 0)
        return 0;
    memcpy(ip, &from.host, 4);
    return size;
}
