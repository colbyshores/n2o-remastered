/* Private to src/net: the state of a connection, and what net.c, host.c and client.c ask of each other. */
#ifndef N2O_NET_LOCAL_H
#define N2O_NET_LOCAL_H

#include "image.h"
#include "link.h"
#include "n2o/net.h"

enum {
    NET_INTERVAL = 2,                       /* steps between two states, and between two inputs: 30 a second */
    NET_IMAGES = 32,                        /* kept to be compared with: about a second */
    NET_PADS = 64, NET_QUEUE = 512,
    NET_QUIET = 90,                         /* steps without a word: the game waits and says so */
    NET_GONE = 480,                         /* so long that the other one is taken for gone */
    NET_PARTING = 120,                      /* an old connection is kept to get its last word through */
    NET_ANSWER = 300,                       /* for a greeting */
    NET_LOADING = 1200                      /* for a level */
};

/* What the host keeps of a client. */
typedef struct net_host_side {
    uint32_t seen;                          /* the newest image the client is known to have */
    uint32_t newest, used;                  /* inputs: last that came, last that was flown */
    struct { uint32_t number; net_pad pad; } input[NET_PADS];
    net_pad last;
    int least_left, window;
    uint8_t serial, own_ship;               /* level the client was told of; what player 2's ship was in the menus */
    bool loading;
    int loading_steps, note_steps;
    net_events out;                         /* since the last ones sent */
} net_host_side;

typedef struct net_client_side {
    net_image build;                        /* the state whose parts are arriving */
    uint8_t parts, got;                     /* 0: none; bit per part */
    uint32_t newest;                        /* the last whole one */
    uint32_t shown;                         /* the host's step that is on the screen, a little in the past */
    int least_left, window;
    uint32_t input;                         /* number of the last input */
    net_pad pad[NET_PADS];
    n2o_input flown[NET_PADS];
    uint8_t level, own_serial;
    uint8_t ready;                          /* steps until the host is told that the level is loaded */
    bool loaded, live;                      /* live: the ship is flown here, not only shown */
    uint32_t settled;                       /* the image the ship was last set from */
    int32_t own_z, off_z, off_lane;         /* where it is; how far beside that it is shown, going to 0 */
    uint16_t own_lane;
    int32_t lead;                           /* 1/16 steps from `shown` to the ship's own time */
    struct { int32_t z, lane, speed_z, speed_lane; uint8_t serial; bool known; } shift[N2O_OBJECTS];     /* 1/16 */
    struct { uint32_t tick; n2o_event e; } queue[NET_QUEUE];
    int queue_first, queue_count, flashes, hold;
    n2o_menu pages;
    bool has_pages;
} net_client_side;

struct n2o_net {
    const n2o_pack *pack;
    bool local, services, data_known, greeted;
    uint16_t port;
    uint32_t data;                          /* the levels and tables, as one number */
    net_link link, parting;
    int parting_steps;
    n2o_net_role role;
    bool connected;                         /* false with a role: the host flies on alone */
    uint32_t tick;                          /* steps of this connection */
    int quiet, waited;
    net_image image[NET_IMAGES], nothing;
    net_host_side host;
    net_client_side client;
    n2o_net_stats stats;
    uint8_t packet[NET_LINK_BYTES], part[NET_PARTS][NET_BYTES];
};

/* net.c */
void net_say(n2o_net *net, const net_message *m, bool reliable);
void net_note_length(n2o_net *net, int size);
void net_close(n2o_net *net, n2o_menu *m, n2o_net_why why);     /* the connection and the sockets; the page is told why */
net_image *net_image_of(n2o_net *net, uint32_t tick);           /* NULL: no longer kept */

/* host.c */
void net_host_meet(n2o_net *net, n2o_menu *m, const net_hello *h);              /* a client was accepted */
void net_host_hear(n2o_net *net, const net_message *message);
void net_host_update(n2o_net *net, n2o_menu *m, n2o_game *g);
void net_host_left(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_net_why why);    /* the other player is gone */

/* client.c */
void net_client_meet(n2o_net *net, n2o_menu *m, n2o_game *g);
void net_client_hear(n2o_net *net, n2o_menu *m, n2o_game *g, const net_message *message);
void net_client_state(n2o_net *net, const uint8_t *data, int size);
void net_client_over(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_net_why why);

#endif
