/* Private to src/net: ENet and the datagrams that find a game, behind a few calls. Nothing here blocks. */
#ifndef N2O_NET_LINK_H
#define N2O_NET_LINK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct _ENetHost ENetHost;
typedef struct _ENetPeer ENetPeer;

typedef struct net_link {
    ENetHost *host;
    ENetPeer *peer;                         /* the other player */
    int finder;                             /* socket for announcements, -1 none */
    bool local;                             /* only 127.0.0.1 */
    uint32_t parting;                       /* after NET_LOST: the word the other side went with, 0 if it just went silent */
} net_link;

typedef enum { NET_NOTHING, NET_MET, NET_LOST, NET_DATA } net_happening;
enum { NET_LINK_BYTES = 1200 };             /* a datagram's most, ENet's own part included */

/* A host takes one player; a second one is told so and sent away. False: no socket (the port is taken, no network). */
bool net_link_host(net_link *l, uint16_t port, bool local);
bool net_link_join(net_link *l, const uint8_t ip[4], uint16_t port, bool local);
/* At once. `word` goes with it, if that datagram arrives. */
void net_link_close(net_link *l, uint32_t word);
/* The other player goes, the link stays open. What was sent reliably still gets to him while net_link_next is called. */
void net_link_drop(net_link *l, uint32_t word);

/* What is sent goes out with the next net_link_flush. */
void net_link_send(net_link *l, const uint8_t *data, int size, bool reliable);
void net_link_flush(net_link *l);
/* The next thing that happened. DATA: a message of at most `most` bytes is in `data`; longer ones are never passed on. */
net_happening net_link_next(net_link *l, uint8_t *data, int most, int *size);
int net_link_round_trip(const net_link *l);
/* Bytes sent, received, packets sent, received, since the link was opened. False: it is closed. */
bool net_link_totals(const net_link *l, uint32_t out[4]);

/* Announcements. listen: for a client that looks for games. */
bool net_find_open(net_link *l, bool listen, bool local);
void net_find_close(net_link *l);
void net_find_send(net_link *l, const uint8_t *data, int size);
/* Bytes received, 0 nothing. */
int net_find_next(net_link *l, uint8_t *data, int most, uint8_t ip[4]);

#endif
