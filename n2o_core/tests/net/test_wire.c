/* The messages of a network game by themselves: the bytes they must have, there and back, and rubbish. Needs no disc and
 * no network. test_wire [N]: N rounds of rubbish instead of 200,000. */
#include "../../src/net/image.h"
#include "n2o/game/events.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool plat_net_start(void) { return false; }             /* linked with the rest, but there is no network here */
void plat_net_stop(void) {}
bool plat_net_address(uint8_t ip[4]) { (void)ip; return false; }

enum { ROOM = 1200 };
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static uint32_t stream = 0x2F6E2B1u;
static uint32_t any(void) { stream ^= stream << 13; stream ^= stream >> 17; return stream ^= stream << 5; }
static uint32_t below(uint32_t n) { return any() % n; }
static void fill(void *p, size_t size) { for (size_t i = 0; i < size; i++) ((uint8_t *)p)[i] = (uint8_t)(any() >> 11); }

/* ---------------------------------------------------------------- the bytes: changing any of these needs a new N2O_NET_PROTOCOL */

static void golden_one(const char *name, const uint8_t *got, int size, const char *want)
{
    char text[512] = "";
    for (int i = 0; i < size && i < 200; i++)
        snprintf(text + 2 * i, 3, "%02x", got[i]);
    if (strcmp(text, want)) {
        printf("FAILED %s: %s, not %s\n", name, text, want);
        failures++;
    }
}

static net_image one, two, three;

static void golden(void)
{
    uint8_t out[NET_BYTES], parts[NET_PARTS][NET_BYTES];
    int size[NET_PARTS];
    const net_message hello = { .type = NET_HELLO, .u.hello = { 0x0102, 0x0304, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0xB0A }, 0x05060708, 4 } };
    golden_one("HELLO", out, net_write(&hello, out, sizeof out), "014e324f4e020108070605040304" "0100020003000400050006000700080009000a000a0b");
    const net_message welcome = { .type = NET_WELCOME, .u.welcome = { 0x0102, 0x0304, 0x05060708, 2 } };
    golden_one("WELCOME", out, net_write(&welcome, out, sizeof out), "02020108070605040302");
    const net_message refuse = { .type = NET_REFUSE, .u.refuse = { N2O_NET_FULL, 0x0102 } };
    golden_one("REFUSE", out, net_write(&refuse, out, sizeof out), "03050201");
    const net_message level = { .type = NET_LEVEL, .u.level = { 9, 29, 2, 1, { 3, 4 }, 0x0302, 0x07060504, 3 } };
    golden_one("LEVEL", out, net_write(&level, out, sizeof out), "04091d0201030203030404050607");
    const net_message ready = { .type = NET_READY, .u.ready.serial = 9 };
    golden_one("READY", out, net_write(&ready, out, sizeof out), "0509");
    net_message events = { .type = NET_EVENTS_SENT, .u.events = { .tick = 0x01020304, .serial = 5, .count = 1 } };
    events.u.events.event[0] = (net_event){ 6, { .kind = N2O_EV_KILL, .who = 1, .a = 0x0C, .slot = 77, .b = -2, .z = 0x012345, .lane = 0x0ABC } };
    golden_one("EVENTS", out, net_write(&events, out, sizeof out), "0604030201050106070" "10c4dfeffffff452301bc0a");
    const net_message bye = { .type = NET_BYE, .u.bye.reason = N2O_NET_LEFT };
    golden_one("BYE", out, net_write(&bye, out, sizeof out), "0706");
    const net_message input = { .type = NET_INPUT, .u.input = { .newest = 0x01020304, .seen = 0x05060708, .count = 2, .pad = { { 0x4001, 127, -127 }, { 0x8000, 0, -1 } } } };
    golden_one("INPUT", out, net_write(&input, out, sizeof out), "0804030201080706050201407f81008000ff");
    const net_announce announce = { .protocol = 0x0102, .port = 0x0304, .data = 0x05060708, .open = 1 };
    golden_one("ANNOUNCE", out, net_write_announce(&announce, out, sizeof out), "4e324f460201080706050403" "0100");

    /* A state: the ship one step on, and one insect. */
    net_image_clear(&one);
    one.tick = 0x100;
    two = one;
    two.tick = 0x102;
    two.input = 0x01020304;
    two.serial = 7;
    two.value[0] = 0x012345;
    two.object[40] = (n2o_object){ .type = N2O_T_WASP, .flags = 0x833, .z = 0x654, .lane = 0x321, .timer = -2 };
    CHECK(net_state_write(&two, &one, parts, size) == 1);
    golden_one("STATE", parts[0], size[0], "090201000000010000" "0001070004030201" "010001452301" "0128c7005406002103feff330810");

    /* The order and width of every field. */
    for (int i = 0; i < NET_VALUES; i++)
        two.value[i] = 1 + i % 2;
    memset(&two.object[40], 1, sizeof two.object[40]);
    uint32_t h = 2166136261u;
    const int n = net_state_write(&two, &one, parts, size);
    for (int p = 0; p < n; p++)
        for (int i = 0; i < size[p]; i++)
            h = (h ^ parts[p][i]) * 16777619u;
    if (net_value_count() != 275 || h != 0xAD804B9Du) {
        printf("FAILED the fields of a state: %d values, number %08x: other fields need a new N2O_NET_PROTOCOL and new numbers here\n", net_value_count(), h);
        failures++;
    }
    printf("%s  the bytes of nine messages and the announcement\n", failures ? "FAIL" : "ok  ");
}

/* ---------------------------------------------------------------- there and back */

static n2o_game game;
static n2o_menu menu;

/* A game no host would have, but every value is one it might send. */
static void wild_image(net_image *out)
{
    fill((uint8_t *)&game + offsetof(n2o_game, stage), sizeof game - offsetof(n2o_game, stage));
    fill(&menu, sizeof menu);
    for (int i = 0; i < N2O_OBJECTS; i++) {
        n2o_object *o = &game.objects[i];
        o->type = i == 0 ? N2O_T_SHIP1 : i == 1 ? N2O_T_SHIP2 : (uint8_t)(3 + below(N2O_T_COUNT - 3));
        o->z = (int32_t)below(1 << 17);
        if (!below(3))
            o->flags = 0;
    }
    net_image_take(out, &game, &menu);
}

static bool same_image(const net_image *a, const net_image *b)
{
    return a->tick == b->tick && a->input == b->input && a->serial == b->serial && a->stalled == b->stalled &&
           !memcmp(a->value, b->value, (size_t)net_value_count() * sizeof a->value[0]) && !memcmp(a->object, b->object, sizeof a->object);
}

static void round_trips(void)
{
    static uint8_t parts[NET_PARTS][NET_BYTES];
    int size[NET_PARTS], most = 0, longest = 0;
    const int before = failures;
    CHECK(net_value_count() <= NET_VALUES);
    net_image_clear(&one);
    for (int i = 0; i < 2000; i++) {
        wild_image(&two);
        two.tick = one.tick + 1 + below(100);
        two.input = any();
        two.serial = (uint8_t)any();
        two.stalled = any() & 1;
        if (i & 1)                                      /* a little changed, as in play */
            for (int k = 0; k < N2O_OBJECTS; k++)
                if (below(4))
                    two.object[k] = one.object[k];
        const int n = net_state_write(&two, &one, parts, size);
        CHECK(n > 0);
        most = n > most ? n : most;
        three = one;
        for (int p = n - 1; p >= 0; p--) {              /* in any order */
            net_state_head h;
            longest = size[p] > longest ? size[p] : longest;
            CHECK(net_state_head_read(&h, parts[p], size[p]) && h.tick == two.tick && h.base == one.tick && h.part == p && h.parts == n);
            CHECK(net_state_read(&three, parts[p], size[p]));
        }
        CHECK(same_image(&two, &three));
        one = two;
    }
    for (int i = 0; i < 20000; i++) {
        uint8_t a[ROOM], b[ROOM];
        net_message m, back;
        memset(&m, 0, sizeof m);
        fill(&m.u, sizeof m.u);
        m.type = 1 + (int)below(NET_INPUT);
        m.u.events.count = m.type == NET_EVENTS_SENT ? (uint8_t)below(NET_EVENTS + 1) : m.u.events.count;
        if (m.type == NET_INPUT)
            m.u.input.count = (uint8_t)(1 + below(NET_INPUTS));
        const int length = net_write(&m, a, sizeof a);
        CHECK(length > 0);
        if (net_read(&back, a, length)) {               /* what makes sense comes out as it went in */
            CHECK(net_write(&back, b, sizeof b) == length && !memcmp(a, b, (size_t)length));
        }
    }
    n2o_options o = { 0 };
    for (uint32_t rules = 0; rules < 1024; rules++) {
        net_rules_set(&o, (uint16_t)rules);
        CHECK(net_rules_of(&o) == rules);
    }
    printf("%s  there and back; the largest state took %d parts, the longest %d bytes\n", failures == before ? "ok  " : "FAIL", most, longest);
}

/* ---------------------------------------------------------------- rubbish */

/* Every field of an accepted image must be one that a host could have sent: taking it again changes nothing. */
static void check_accepted(const net_image *i)
{
    for (int slot = 0; slot < N2O_OBJECTS; slot++) {
        const n2o_object *o = &i->object[slot];
        CHECK(o->z >= 0 && o->z < 1 << 17);
        CHECK(!n2o_object_active(o) || (o->type < N2O_T_COUNT && !n2o_type_is_effect(o->type)));
    }
    memset(&game, 0, sizeof game);
    memset(&menu, 0, sizeof menu);
    net_image_give(i, NULL, 0, 1, false, &game, &menu);
    net_image_give(i, NULL, 0, 1, true, &game, &menu);
    memcpy(game.objects, i->object, sizeof game.objects);
    static net_image again;
    net_image_take(&again, &game, &menu);
    CHECK(!memcmp(again.value, i->value, (size_t)net_value_count() * sizeof again.value[0]));
}

static void rubbish(int rounds)
{
    static uint8_t parts[NET_PARTS][NET_BYTES];
    int size[NET_PARTS], states = 0, messages = 0, announcements = 0;
    const int before = failures;
    int n = 0;
    for (int i = 0; i < rounds; i++) {
        if (i % 500 == 0) {
            wild_image(&two);
            two.tick = 2;
            net_image_clear(&one);
            n = net_state_write(&two, &one, parts, size);
        }
        /* Exactly as long as it says, so that reading one byte too far is seen. */
        const int kind = (int)below(5), length = kind == 3 ? (int)below(1400) : 0;
        uint8_t *data;
        int bytes;
        if (kind == 0) {
            const int p = (int)below((uint32_t)n);
            bytes = size[p];
            data = malloc((size_t)bytes + 1);
            memcpy(data, parts[p], (size_t)bytes);
        } else if (kind < 3) {
            uint8_t whole[ROOM];
            net_message m;
            fill(&m, sizeof m);
            m.type = 1 + (int)below(NET_INPUT);
            if (m.type == NET_EVENTS_SENT) {
                m.u.events.count = (uint8_t)below(6);
                for (int e = 0; e < 6; e++)
                    m.u.events.event[e].e = (n2o_event){ .kind = (uint8_t)(1 + below(8)), .who = (uint8_t)below(3), .a = (uint8_t)below(12), .slot = (uint8_t)below(150), .b = 1, .z = 5 };
            }
            bytes = net_write(&m, whole, sizeof whole);
            data = malloc((size_t)bytes + 1);
            memcpy(data, whole, (size_t)bytes);
        } else if (kind == 4) {
            const net_announce one_more = { .protocol = (uint16_t)any(), .port = (uint16_t)any(), .data = any(), .open = any() & 1 };
            data = malloc(ROOM);
            bytes = net_write_announce(&one_more, data, ROOM);
        } else {
            bytes = length;
            data = malloc((size_t)bytes + 1);
            fill(data, (size_t)bytes);
            if (bytes)
                data[0] = (uint8_t)below(12);
        }
        for (uint32_t k = below(4); k > 0 && bytes; k--)
            data[below((uint32_t)bytes)] ^= (uint8_t)(1u << below(8));
        if (!below(4) && bytes)
            bytes = (int)below((uint32_t)bytes);
        uint8_t *exact = malloc(bytes ? (size_t)bytes : 1);
        memcpy(exact, data, (size_t)bytes);
        free(data);

        net_message m;
        net_announce a;
        net_state_head h;
        messages += net_read(&m, exact, bytes);
        announcements += net_read_announce(&a, exact, bytes);
        net_state_head_read(&h, exact, bytes);
        net_image_clear(&three);
        if (net_state_read(&three, exact, bytes)) {
            states++;
            check_accepted(&three);
        }
        free(exact);
    }
    CHECK(states > 0 && messages > 0);
    printf("%s  %d pieces of rubbish: %d still made a state, %d a message, %d an announcement\n", failures == before ? "ok  " : "FAIL", rounds, states, messages, announcements);
}

int main(int argc, char **argv)
{
    golden();
    round_trips();
    rubbish(argc > 1 ? atoi(argv[1]) : 200000);
    printf("%s: messages, %d failed\n", failures ? "FAIL" : "PASS", failures);
    return failures != 0;
}
