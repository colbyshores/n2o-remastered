/* Private to src/net: what the client is told of the host's game. An image is everything that is seen or shown at one
 * step, as plain numbers; STATE messages carry only what differs from an image the client is known to have. */
#ifndef N2O_NET_IMAGE_H
#define N2O_NET_IMAGE_H

#include "wire.h"

enum { NET_VALUES = 320, NET_HEAD = 17 };

typedef struct net_image {
    uint32_t tick;                          /* 0: none */
    uint32_t input;                         /* the client's last input that is in it */
    uint8_t serial;                         /* of the level */
    uint8_t stalled;                        /* the host waited */
    int32_t value[NET_VALUES];              /* the fields of image.c, in its order */
    n2o_object object[N2O_OBJECTS];
} net_image;

/* STATE's first 17 bytes. */
typedef struct { uint32_t tick, base, input; uint8_t part, parts, serial, stalled; } net_state_head;

int net_value_count(void);                  /* at most NET_VALUES; a test looks */
/* The image both sides have without a word: no objects, every value 0 or the nearest that it may have. */
void net_image_clear(net_image *out);
void net_image_take(net_image *out, const n2o_game *g, const n2o_menu *m);

/* `base` is what the client has, or the cleared one. Returns the number of parts, 0 if it does not fit. */
int net_state_write(const net_image *now, const net_image *base, uint8_t out[NET_PARTS][NET_BYTES], int size[NET_PARTS]);
/* The head alone, to find the base; false: nonsense. */
bool net_state_head_read(net_state_head *h, const uint8_t *data, int size);
/* One part, over a copy of the base. False: nonsense, and `out` must be given up. */
bool net_state_read(net_image *out, const uint8_t *data, int size);

/* The values into the client's game and pages. `own`: only what the client works out for its ship itself, else only the
 * rest. Between a and b at `at` of `of` steps; b NULL: a. g NULL: only the pages. */
void net_image_give(const net_image *a, const net_image *b, int at, int of, bool own, n2o_game *g, n2o_menu *m);
/* The host's ships were being flown in it: play, and nobody had stopped it. */
bool net_image_flying(const net_image *i);
/* An object between two images. */
n2o_object net_object_between(const n2o_object *a, const n2o_object *b, int at, int of, int32_t tube_length);
/* The slots of the client's own laser: he makes them himself. */
static inline bool net_own_laser(int slot) { return slot >= 12 && slot < 22; }

#endif
