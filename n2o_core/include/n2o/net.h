/* Two players over a network (SPEC.md 8). The host plays the whole game as in the original's split screen and is always
 * right; the client flies its own ship at once and is told everything else. Neither knows what machine the other is.
 *
 * What app.c does with it in every step of 1/60 s:
 *
 *     n2o_net_update(net, m, g);                    connections, and what the network page asked for
 *     if (n2o_net_client(net)) { n2o_net_client_step(net, m, g, &pads[0]); events, sound }
 *     else {
 *         if (n2o_net_host(net)) go = n2o_net_host_begin(net, m, g, &pads[1]);
 *         if (go) the usual step;
 *         if (n2o_net_host(net)) n2o_net_host_end(net, m, g, go);
 *     }
 *
 * and for the picture n2o_net_show() makes one full screen out of a split-screen game, n2o_net_pages() says whose pages
 * to show. Nothing here waits: a machine that has nothing new goes on with what it has. No thread, no memory after
 * a connection is open except ENet's packets. Files: src/net. */
#ifndef N2O_NET_H
#define N2O_NET_H

#include "n2o/game/menu.h"
#include "n2o/game/state.h"
#include "n2o/pack.h"
#include "n2o/platform.h"

#define N2O_NET_PROTOCOL 1                  /* goes up with any change of what is sent or of what it means */
#define N2O_NET_PORT 27100                  /* UDP, the game */
#define N2O_NET_FIND_PORT 27101             /* UDP, hosts announcing themselves */

typedef struct n2o_net n2o_net;

/* One for each game; `pack` must outlive it. NULL: no memory. local: only this machine, 127.0.0.1, in both directions
 * and for announcements too (tests). port 0: N2O_NET_PORT. */
n2o_net *n2o_net_new(const n2o_pack *pack, bool local, uint16_t port);
void n2o_net_free(n2o_net *net);            /* tells the other player */

void n2o_net_update(n2o_net *net, n2o_menu *m, n2o_game *g);
bool n2o_net_host(const n2o_net *net);      /* a game with another player, or one he has left */
bool n2o_net_client(const n2o_net *net);

/* pad: the other player's controller for this step. False: wait, he is loading a level or not heard from. */
bool n2o_net_host_begin(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_pad *pad);
void n2o_net_host_end(n2o_net *net, n2o_menu *m, const n2o_game *g, bool stepped);
/* Loads levels (m->level_serial changes, as with the menus). g->events holds what is to be seen and heard now. */
void n2o_net_client_step(n2o_net *net, n2o_menu *m, n2o_game *g, const n2o_pad *pad);

/* The pages to draw: `m` itself, or on the client the host's. */
const n2o_menu *n2o_net_pages(const n2o_net *net, const n2o_menu *m);
/* A copy for the renderer and the sound: the view of this machine's player as a whole screen. Who has no lives left
 * sees the other one's. Returns the player whose view it is. */
int n2o_net_show(const n2o_net *net, const n2o_game *g, n2o_game *out);

/* What the computer presses as player `who`: `shown` are the pages on this screen, `own` holds this machine's buttons. */
n2o_pad n2o_net_pilot(const n2o_menu *shown, const n2o_menu *own, n2o_game *g, int who);

/* For tests and the log. Bytes and packets are UDP payloads as ENet sent them. */
typedef struct n2o_net_stats {
    uint32_t bytes_sent, bytes_received, packets_sent, packets_received;
    uint32_t states, states_lost;           /* client: whole ones received; missing between them */
    uint32_t rejected;                      /* messages that did not make sense */
    uint32_t starved, skipped;              /* host: steps without a new input; inputs passed over */
    uint32_t stalled;                       /* host: steps it waited */
    uint32_t corrections, cuts;             /* client: own ship moved by the host, smoothly; at once */
    uint32_t largest;                       /* longest message */
    int32_t shown_tick, newest_tick, lead;  /* client */
    uint32_t input;                         /* client: last sent; host: last used */
    int round_trip;                         /* ms */
} n2o_net_stats;
n2o_net_stats n2o_net_statistics(const n2o_net *net);

#endif
