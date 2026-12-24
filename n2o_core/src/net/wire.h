/* Private to src/net: the messages. Every field is written by itself, little-endian, in the order given here; no struct
 * goes on the wire. What comes in is not trusted: a reader never leaves its buffer, and each message is refused as a
 * whole when a length or a value is not possible.
 *
 *   type        direction    channel      bytes
 *   HELLO       to the host  reliable     36
 *   WELCOME     to the client reliable    10
 *   REFUSE      to the client reliable    4
 *   LEVEL       to the client reliable    14
 *   READY       to the host  reliable     2
 *   EVENTS      to the client reliable    7 + 14 each, 80 at most
 *   BYE         both         reliable     2
 *   INPUT       to the host  unsequenced  10 + 4 each, 12 at most
 *   STATE       to the client unsequenced 17, then what changed; at most NET_BYTES, in up to NET_PARTS parts
 *   ANNOUNCE    broadcast, no ENet        14 */
#ifndef N2O_NET_WIRE_H
#define N2O_NET_WIRE_H

#include "n2o/net.h"

enum { NET_BYTES = 1100, NET_PARTS = 8, NET_INPUTS = 12, NET_EVENTS = 80 };
#define NET_MAGIC 0x4E4F324Eu               /* "N2ON" */
#define NET_FIND_MAGIC 0x464F324Eu          /* "N2OF" */

typedef enum { NET_HELLO = 1, NET_WELCOME, NET_REFUSE, NET_LEVEL, NET_READY, NET_EVENTS_SENT, NET_BYE, NET_INPUT, NET_STATE } net_type;

typedef struct { uint8_t *at, *end; bool full; } net_out;
typedef struct { const uint8_t *at, *end; bool bad; } net_in;
void net_put(net_out *o, uint32_t value, int bytes);
uint32_t net_get(net_in *i, int bytes);     /* 0 and `bad` past the end */
/* All was read and all was good. */
static inline bool net_done(const net_in *i) { return !i->bad && i->at == i->end; }

typedef struct { uint16_t protocol, rules, buttons[11]; uint32_t data; uint8_t ship; } net_hello;
typedef struct { uint16_t protocol, rules; uint32_t data; uint8_t interval; } net_welcome;
typedef struct { uint8_t reason; uint16_t protocol; } net_refuse;
typedef struct { uint8_t serial, stage, bonus, difficulty, ship[2]; uint16_t rules; uint32_t tick; uint8_t players; } net_level;
typedef struct { uint8_t serial; } net_ready;
typedef struct { uint8_t reason; } net_bye;
typedef struct { uint16_t held; int8_t x, y; } net_pad;                     /* the stick in 127ths */
typedef struct { uint32_t newest, seen; uint8_t count; net_pad pad[NET_INPUTS]; } net_input;    /* pad[0] is input newest - count + 1 */
typedef struct { uint8_t ago; n2o_event e; } net_event;
typedef struct { uint32_t tick; uint8_t serial, count; net_event event[NET_EVENTS]; } net_events;
typedef struct { uint16_t protocol, port; uint32_t data; uint8_t open; } net_announce;

typedef struct {
    int type;
    union {
        net_hello hello; net_welcome welcome; net_refuse refuse; net_level level; net_ready ready; net_bye bye; net_input input; net_events events;
    } u;
} net_message;

/* The length, 0 if it does not fit. Everything but STATE. */
int net_write(const net_message *m, uint8_t *out, int size);
bool net_read(net_message *m, const uint8_t *data, int size);
int net_write_announce(const net_announce *a, uint8_t *out, int size);
bool net_read_announce(net_announce *a, const uint8_t *data, int size);

/* The options that are rules, as bits; the host's count. */
uint16_t net_rules_of(const n2o_options *o);
void net_rules_set(n2o_options *o, uint16_t rules);

#endif
