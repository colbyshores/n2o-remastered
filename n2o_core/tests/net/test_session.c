/* Whole network games in one process: a host and a client, each with a game, menus and levels of its own, talking through
 * ENet over real sockets on 127.0.0.1. Between them sits a relay that loses, delays, reorders and doubles datagrams. The
 * computer flies both. ENet's clock is set by hand, so minutes of play take seconds. Needs the disc's levels.
 * test_session [v] [all]: v tells more, all plays every stage as well (minutes). Nothing here sends to any address but 127.0.0.1. */
#include "../game/diff.h"
#include "../../src/game/menu_local.h"
#include "../../src/game/rules_local.h"
#include "../../src/net/net_local.h"
#include "n2o/game/sound.h"
#include "n2o/game/view.h"
#include "../../src/game/view_local.h"

#include <arpa/inet.h>
#include <enet/enet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

bool plat_net_start(void) { return true; }
void plat_net_stop(void) {}
bool plat_net_address(uint8_t ip[4]) { (void)ip; return false; }
/* The converted pack; its textures are not needed. */
#define PACK_PATH "build-assets/linux/n2o.pak"
static bool verbose;
bool plat_read_range(const char *path, uint32_t offset, void *data, uint32_t size)
{
    FILE *f = fopen(path, "rb");
    if (!f) {                               /* the art asks for textures by the pack's name in the game: grey will do */
        memset(data, 0, size);
        return true;
    }
    const bool good = !fseek(f, (long)offset, SEEK_SET) && fread(data, 1, size, f) == size;
    fclose(f);
    return good;
}
uint32_t plat_file_size(const char *path)
{
    FILE *f = fopen(path, "rb");
    const long size = f && !fseek(f, 0, SEEK_END) ? ftell(f) : 0;
    if (f)
        fclose(f);
    return size > 0 ? (uint32_t)size : 0;
}
void plat_log(const char *format, ...)
{
    va_list args;
    if (!verbose)
        return;
    va_start(args, format);
    printf("      ");
    vprintf(format, args);
    printf("\n");
    va_end(args);
}

/* ---------------------------------------------------------------- the relay */

typedef struct { int loss, twice; uint32_t delay, jitter; } weather;            /* per thousand; milliseconds one way */
typedef struct { uint32_t due; int size; uint8_t data[1500]; } letter;
enum { LETTERS = 512 };
typedef struct { letter list[LETTERS]; int count; uint32_t bytes, packets, lost, second, most; } road;     /* most: bytes in the busiest second */

static struct {
    int near, far;                          /* sockets: towards the client, towards the host */
    struct sockaddr_in client, host;
    road to[2];                             /* to the client, to the host */
    weather w;
    bool cut;                               /* nothing gets through */
    uint32_t random;
} relay;
static uint32_t now_ms;
static int steps_run;

static uint32_t chance(uint32_t most)
{
    relay.random = relay.random * 1664525u + 1013904223u;
    return (uint32_t)((uint64_t)(relay.random >> 8) * most >> 24);
}

static int open_socket(uint16_t port, uint16_t *got)
{
    struct sockaddr_in at = { .sin_family = AF_INET, .sin_port = htons(port) };
    socklen_t length = sizeof at;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0 || bind(s, (struct sockaddr *)&at, sizeof at) || getsockname(s, (struct sockaddr *)&at, &length) || fcntl(s, F_SETFL, O_NONBLOCK)) {
        perror("socket");
        exit(1);
    }
    *got = ntohs(at.sin_port);
    return s;
}

static void take_in(int s, road *r, struct sockaddr_in *from)
{
    letter l;
    struct sockaddr_in at;
    for (;;) {
        socklen_t length = sizeof at;
        const ssize_t size = recvfrom(s, l.data, sizeof l.data, 0, (struct sockaddr *)&at, &length);
        if (size <= 0)
            return;
        if (from)
            *from = at;
        r->bytes += (uint32_t)size + 28;    /* with IP and UDP */
        r->packets++;
        l.size = (int)size;
        for (int copies = 1 + (chance(1000) < (uint32_t)relay.w.twice); copies > 0; copies--) {
            if (relay.cut || chance(1000) < (uint32_t)relay.w.loss) {
                r->lost++;
                continue;
            }
            l.due = now_ms + relay.w.delay + (relay.w.jitter ? chance(relay.w.jitter) : 0);
            if (r->count < LETTERS)
                r->list[r->count++] = l;
        }
    }
}

static void give_out(int s, road *r, const struct sockaddr_in *to)
{
    for (int i = 0; i < r->count;) {
        if ((int32_t)(now_ms - r->list[i].due) < 0 || !to->sin_port) {
            i++;
            continue;
        }
        sendto(s, r->list[i].data, (size_t)r->list[i].size, 0, (const struct sockaddr *)to, sizeof *to);
        memmove(&r->list[i], &r->list[i + 1], (size_t)(r->count - i - 1) * sizeof r->list[0]);
        r->count--;
    }
}

static void relay_step(void)
{
    take_in(relay.near, &relay.to[1], &relay.client);
    take_in(relay.far, &relay.to[0], NULL);
    give_out(relay.far, &relay.to[1], &relay.host);
    give_out(relay.near, &relay.to[0], &relay.client);
}

/* ---------------------------------------------------------------- two machines */

typedef struct { n2o_data data; n2o_game g, seen; n2o_menu m; n2o_net *net; bool pilot, careless; uint32_t hold; int crashes, kills; } machine;
static machine host, client;

static void machine_open(machine *a, const n2o_pack *pack, uint16_t port)
{
    n2o_net_free(a->net);
    memset(&a->g, 0, sizeof a->g);
    memset(&a->m, 0, sizeof a->m);
    CHECK(n2o_data_init(&a->data, pack));
    n2o_game_init(&a->g, &a->data, 0x3D1);
    n2o_menu_init(&a->m, pack);
    a->net = n2o_net_new(pack, true, port);
    a->pilot = true;
    a->careless = false;
    a->hold = 0;
    a->crashes = a->kills = 0;
    n2o_menu_open(&a->m, N2O_PAGE_NET);
}

/* app.c's play_step without pictures. */
static void machine_step(machine *a)
{
    n2o_pad pads[2] = { { .held = a->hold } };
    n2o_input in[2] = { { 0 } };
    enet_time_set(now_ms);
    n2o_net_update(a->net, &a->m, &a->g);
    const bool playing = n2o_net_host(a->net) || n2o_net_client(a->net);
    bool stepped = true;
    if (playing && a->pilot && !a->hold)
        pads[0] = n2o_net_pilot(n2o_net_pages(a->net, &a->m), &a->m, &a->g, n2o_net_client(a->net) ? 1 : 0);
    if (a->careless && a->g.state == N2O_STATE_PLAY && a->pilot)
        pads[0] = (n2o_pad){ .held = steps_run % 40 < 20 ? N2O_PAD_CROSS : 0, .stick_x = steps_run % 400 < 100 ? 0.7f : 0.0f };
    if (n2o_net_client(a->net))
        n2o_net_client_step(a->net, &a->m, &a->g, &pads[0]);
    else {
        stepped = !n2o_net_host(a->net) || n2o_net_host_begin(a->net, &a->m, &a->g, &pads[1]);
        if (stepped) {
            n2o_menu_input(&a->m, pads, n2o_menu_active(&a->m), in);
            n2o_menu_step(&a->m, &a->g, in);
            n2o_level_run_request(&a->g);
            n2o_step(&a->g, in);
        }
        if (n2o_net_host(a->net))
            n2o_net_host_end(a->net, &a->m, &a->g, stepped);
    }
    if (!playing || !stepped)
        return;
    n2o_net_show(a->net, &a->g, &a->seen);
    CHECK(a->seen.event_count <= N2O_EVENTS_MAX && a->g.events_lost == 0);
    for (int i = 0; i < a->g.event_count; i++) {
        a->crashes += a->g.events[i].kind == N2O_EV_CRASH;
        a->kills += a->g.events[i].kind == N2O_EV_KILL;
    }
}

/* ---- how far what the client showed was from what the host had when it used that input */

enum { KEPT = 128, BANDS = 5 };
static struct {
    n2o_object shown[KEPT][N2O_OBJECTS];
    uint32_t number[KEPT], last;
    uint32_t lane[BANDS], z[BANDS], own[BANDS], all, all_own;
} drift;

static int band(int v, int unit)
{
    v = v < 0 ? -v : v;
    return v == 0 ? 0 : v <= unit ? 1 : v <= 4 * unit ? 2 : v <= 16 * unit ? 3 : 4;
}

static void drift_step(void)
{
    if (!n2o_net_client(client.net) || !n2o_net_host(host.net))
        return;
    const uint32_t input = n2o_net_statistics(client.net).input, used = n2o_net_statistics(host.net).input;
    if (client.g.state == N2O_STATE_PLAY && !client.g.pause_flags) {
        memcpy(drift.shown[input % KEPT], client.g.objects, sizeof drift.shown[0]);
        drift.number[input % KEPT] = input;
    }
    if (used == drift.last || drift.number[used % KEPT] != used || host.g.state != N2O_STATE_PLAY || host.g.pause_flags)
        return;
    drift.last = used;
    for (int slot = 0; slot < N2O_OBJECTS; slot++) {
        const n2o_object *a = &drift.shown[used % KEPT][slot], *b = &host.g.objects[slot];
        if (net_own_laser(slot) || !n2o_object_active(a) || !n2o_object_active(b) || a->serial != b->serial || a->type != b->type || b->type == N2O_T_EGG)
            continue;
        const int z = n2o_gap(&host.g, a->z, b->z), lane = n2o_lane_gap(a->lane, b->lane);
        if (slot == 1) {
            drift.own[band(z, 64) > band(lane, 16) ? band(z, 64) : band(lane, 16)]++;
            drift.all_own++;
            continue;
        }
        drift.z[band(z, 64)]++;
        drift.lane[band(lane, 16)]++;
        drift.all++;
    }
}

/* `v` * `times` / `by` with one decimal place, for "%u.%u". */
#define TENTHS(v, by, times) (unsigned)((uint64_t)(v) * (times) / (by)), (unsigned)((uint64_t)(v) * (times) * 10 / (by) % 10)

static void tell_drift(void)
{
    printf("      shown against true, percent of %u looks: same, <1/8 segment, <1/2, <2, more\n", drift.all);
    const uint32_t *const row[3] = { drift.z, drift.lane, drift.own };
    static const char *const name[3] = { "along the tube", "round the wall", "own ship" };
    for (int r = 0; r < 3; r++) {
        const uint32_t all = r == 2 ? drift.all_own : drift.all;
        printf("        %-15s", name[r]);
        for (int b = 0; b < BANDS; b++)
            printf(" %3u.%u", TENTHS(row[r][b], all ? all : 1, 100));
        printf("\n");
    }
}

static void run(int steps)
{
    for (int i = 0; i < steps; i++) {
        steps_run++;
        now_ms = (uint32_t)((uint64_t)steps_run * 1000 / 60) + 1000;
        relay_step();
        machine_step(&host);
        relay_step();
        machine_step(&client);
        relay_step();
        drift_step();
        for (int way = 0; way < 2 && steps_run % 60 == 0; way++) {
            road *r = &relay.to[way];
            r->most = r->bytes - r->second > r->most ? r->bytes - r->second : r->most;
            r->second = r->bytes;
        }
    }
}

static bool playing(void) { return n2o_net_host(host.net) && host.m.net.state == N2O_NET_PLAYING && n2o_net_client(client.net); }

/* Opens both, and lets them meet as players would. */
static bool meet(const n2o_pack *pack, weather w, uint32_t seed)
{
    static uint16_t port, near, far;
    uint16_t probe;
    n2o_net_free(client.net);
    n2o_net_free(host.net);
    client.net = host.net = NULL;
    if (relay.near) {
        close(relay.near);
        close(relay.far);
    }
    memset(&relay, 0, sizeof relay);
    memset(&drift, 0, sizeof drift);
    relay.random = seed;
    relay.w = w;
    close(open_socket(0, &probe));                      /* a port that was free a moment ago */
    port = probe;
    relay.near = open_socket(0, &near);
    relay.far = open_socket(0, &far);
    relay.host = (struct sockaddr_in){ .sin_family = AF_INET, .sin_port = htons(port) };
    relay.host.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    machine_open(&host, pack, port);
    machine_open(&client, pack, port);
    client.m.ship[0] = 2;
    run(30);
    host.m.net.want = N2O_NET_WANT_HOST;
    host.m.net.screen = 1;
    run(5);
    CHECK(host.m.net.state == N2O_NET_HOSTING);
    memcpy(client.m.net.address, (const uint8_t[4]){ 127, 0, 0, 1 }, 4);
    client.m.net.port = near;
    client.m.net.screen = 4;
    client.m.net.want = N2O_NET_WANT_JOIN;
    for (int i = 0; i < 600 && !playing(); i++)
        run(1);
    CHECK(playing());
    return playing();
}

/* ---------------------------------------------------------------- do they agree */

/* Everything the host counts, at a moment when it stands still. */
static bool agree(const char *when)
{
    const n2o_game *a = &host.g, *b = &client.g;
    const int before = n2o_failures;
    CHECK(a->stage == b->stage && a->bonus == b->bonus && a->kills == b->kills && a->state == b->state && a->alive == b->alive);
    CHECK(a->eggs_left == b->eggs_left && a->population == b->population && a->speed == b->speed && a->pause_flags == b->pause_flags);
    CHECK(!memcmp(a->tally, b->tally, sizeof a->tally));
    CHECK(!memcmp(a->chain, b->chain, sizeof a->chain));
    for (int who = 0; who < 2; who++) {
        const n2o_player *p = &a->player[who], *q = &b->player[who];
        CHECK(p->ammo == q->ammo && p->weapon == q->weapon && p->shields == q->shields && p->firewalls == q->firewalls && p->lane == q->lane && p->z == q->z);
    }
    for (int slot = 0; slot < N2O_OBJECTS; slot++) {
        const n2o_object *o = &a->objects[slot], *q = &b->objects[slot];
        if (net_own_laser(slot))
            continue;
        const bool same = n2o_object_active(o) == n2o_object_active(q) &&
            (!n2o_object_active(o) || (o->type == q->type && o->z == q->z && ((o->lane ^ q->lane) & 4095) == 0 && o->serial == q->serial));
        if (!same)
            printf("      slot %d: type %02X %02X, z %d %d, lane %d %d\n", slot, o->type, q->type, (int)o->z, (int)q->z, o->lane, q->lane);
        CHECK(same);
    }
    if (n2o_failures != before)
        printf("      at %s: stage %d %d, state %d %d, kills %d %d, score %d %d\n", when, (int)a->stage, (int)b->stage, a->state, b->state, a->kills, b->kills,
               (int)a->tally[0].score, (int)b->tally[0].score);
    return n2o_failures == before;
}

/* One player stops the game, both wait until all has arrived, and it goes on. */
static void stop_and_compare(machine *who, const char *when)
{
    for (int i = 0; i < 8 && !(host.g.pause_flags & N2O_PAUSE_PAUSED); i++) {
        /* The level may end at any moment, and its pages pay out one coin at a time. */
        host.pilot = client.pilot = true;
        for (int k = 0; k < 10000 && !(host.g.state == N2O_STATE_PLAY && !host.g.pause_flags && host.m.page == N2O_PAGE_NONE); k++)
            run(1);
        host.pilot = client.pilot = false;
        who->hold = N2O_PAD_START;
        run(12);
        who->hold = 0;
        run(60);
    }
    CHECK(host.g.pause_flags & N2O_PAUSE_PAUSED);
    CHECK(host.m.pause_owner == (who == &client));
    run(240);
    agree(when);
    CHECK(n2o_net_pages(client.net, &client.m)->page == N2O_PAGE_PAUSED);
    for (int i = 0; i < 5 && (host.g.pause_flags & N2O_PAUSE_PAUSED); i++) {
        who->hold = N2O_PAD_START;
        run(12);
        who->hold = 0;
        run(60);
    }
    CHECK(!(host.g.pause_flags & N2O_PAUSE_PAUSED));
    host.pilot = client.pilot = true;
}

/* ---------------------------------------------------------------- the games */

typedef struct { const char *name; weather w; int stage, levels, most; bool careless, bonus; } plan;      /* careless: the client only shoots */

static void whole_game(const n2o_pack *pack, const plan *p, uint32_t seed)
{
    const int before = n2o_failures;
    if (!meet(pack, p->w, seed))
        return;
    host.m.options.cheat_lives = host.m.options.cheat_levels = 1;
    host.m.start_stage = (int16_t)p->stage;
    client.careless = p->careless;
    const int first = steps_run;
    int stage = -1, passed = 0, stops = 0, bonus = 0;
    int32_t was_bonus = 0;
    while (steps_run - first < p->most && passed < p->levels && playing()) {
        run(1);
        if (host.g.state == N2O_STATE_PLAY && !host.g.bonus && host.g.stage != stage) {
            passed += stage >= 0;
            stage = host.g.stage;
        }
        if (p->bonus && host.g.state == N2O_STATE_FADE && !host.g.bonus)
            host.g.tally[(bonus & 1) ^ 1].stars = 5;      /* first the client's bonus stage, then the host's */
        bonus += host.g.bonus && !was_bonus;
        was_bonus = host.g.bonus;
        if ((steps_run - first) % 4000 == 3999 && host.g.state == N2O_STATE_PLAY)
            stop_and_compare(stops++ & 1 ? &client : &host, "a pause");
    }
    CHECK(playing());
    CHECK(passed >= p->levels);
    stop_and_compare(&host, "the end");
    const n2o_net_stats h = n2o_net_statistics(host.net), c = n2o_net_statistics(client.net);
    const uint32_t seconds = (uint32_t)(steps_run - first) / 60;
    CHECK(h.rejected == 0 && c.rejected == 0);
    CHECK(h.largest <= NET_BYTES && c.largest <= NET_BYTES);
    /* Every event arrives, but what has not been shown when the next level is loaded is forgotten with the old one. */
    const int forgotten = host.kills - client.kills + host.crashes - client.crashes;
    if (forgotten)
        printf("      kills %d %d, crashes %d %d\n", host.kills, client.kills, host.crashes, client.crashes);
    CHECK(client.kills <= host.kills && client.crashes <= host.crashes && forgotten <= 3 * (passed + bonus));
    printf("%s  %s: %d levels, %d bonus stages, %u s, kills %d, crashes %d, score %d + %d\n", n2o_failures == before ? "ok  " : "FAIL", p->name, passed, bonus, seconds,
           host.kills, host.crashes, (int)host.g.tally[0].score, (int)host.g.tally[1].score);
    printf("      with UDP and IP: to the client %u.%u kB/s in %u packets/s, busiest second %u.%u kB; to the host %u.%u kB/s in %u, busiest %u.%u; longest message %u bytes\n",
           TENTHS(relay.to[0].bytes, 1000 * seconds, 1), relay.to[0].packets / seconds, TENTHS(relay.to[0].most, 1000, 1),
           TENTHS(relay.to[1].bytes, 1000 * seconds, 1), relay.to[1].packets / seconds, TENTHS(relay.to[1].most, 1000, 1), h.largest);
    CHECK(relay.to[0].bytes / seconds < 20000 && relay.to[1].bytes / seconds < 6000);
    CHECK(p->w.loss > 50 || (drift.z[0] + drift.z[1] + drift.z[2] > drift.all / 2 && drift.own[4] < drift.all_own / 50));      /* loosely: no two runs are the same */
    printf("      round trip %d ms; states %u, missing %u; inputs missed %u, passed over %u; host waited %u steps; ship corrected %u, moved at once %u; lead %d steps\n",
           h.round_trip, c.states, c.states_lost, h.starved, h.skipped, h.stalled, c.corrections, c.cuts, (int)c.lead);
    tell_drift();
}

/* ---------------------------------------------------------------- how it ends */

static void until(bool (*done)(void), int most)
{
    for (int i = 0; i < most && !done(); i++)
        run(1);
}
static bool both_fly(void) { return host.g.state == N2O_STATE_PLAY && client.g.state == N2O_STATE_PLAY; }
static bool client_out(void) { return !n2o_net_client(client.net); }
static bool host_out(void) { return !n2o_net_host(host.net); }
static bool host_alone(void) { return n2o_net_host(host.net) && host.m.net.state == N2O_NET_OFF; }
static bool one_dead(void) { return !host.g.tally[1].lives && !client.g.tally[1].lives; }
static bool over(void) { return n2o_menu_shown(&host.m) == N2O_PAGE_SHIP && host.m.page == N2O_PAGE_SHIP; }

static bool fly(const n2o_pack *pack, int stage)
{
    static const weather w = { 20, 10, 15, 10 };
    if (!meet(pack, w, 5))
        return false;
    host.m.options.cheat_levels = 1;
    host.m.start_stage = (int16_t)stage;
    until(both_fly, 3000);
    CHECK(both_fly());
    run(200);
    return true;
}

static void press(machine *a, uint32_t buttons)
{
    a->pilot = false;
    a->hold = buttons;
    run(12);
    a->hold = 0;
    run(40);
}

static void told(int before, const char *what) { printf("%s  %s\n", n2o_failures == before ? "ok  " : "FAIL", what); }

/* The client loses his last life and watches; then the host does, and both are back at the ships and play again. */
static void game_over(const n2o_pack *pack)
{
    const int before = n2o_failures;
    if (!fly(pack, 8))
        return;
    host.g.tally[1].lives = 1;
    client.careless = true;
    until(one_dead, 20000);
    CHECK(one_dead() && playing());
    run(60);
    CHECK(n2o_net_show(client.net, &client.g, &client.seen) == 0 && n2o_net_show(host.net, &host.g, &host.seen) == 0);
    CHECK(client.seen.camera[0].z == client.g.camera[0].z);
    host.g.tally[0].lives = 1;
    host.careless = true;
    until(over, 40000);
    CHECK(over() && playing());
    CHECK(!host.g.tally[0].lives && host.g.tally[0].score == client.g.tally[0].score && host.g.tally[1].score == client.g.tally[1].score);
    host.careless = client.careless = false;
    until(both_fly, 5000);
    CHECK(both_fly() && playing() && host.g.tally[0].lives == 3 && client.g.tally[1].lives == 3);
    run(300);
    stop_and_compare(&client, "the second game");
    told(before, "one player out of lives, game over, and another game");
}

static void leaving(const n2o_pack *pack)
{
    int before = n2o_failures;
    if (!fly(pack, 0))
        return;
    press(&client, N2O_PAD_START);
    CHECK(host.m.page == N2O_PAGE_PAUSED && host.m.pause_owner == 1);
    press(&client, N2O_PAD_SELECT);
    press(&client, N2O_PAD_DOWN);
    press(&client, N2O_PAD_CROSS);
    press(&client, N2O_PAD_DOWN);
    press(&client, N2O_PAD_CROSS);
    until(client_out, 600);
    CHECK(client_out() && host_alone() && client.m.net.why == N2O_NET_FINE);
    run(60);
    CHECK(client.m.page == N2O_PAGE_MAIN && host.m.page == N2O_PAGE_NONE && !host.g.pause_flags && host.g.tally[0].lives && !host.g.tally[1].lives);
    const int stage = host.g.stage;
    for (int i = 0; i < 40000 && host.g.stage == stage; i++)
        run(1);
    CHECK(host.g.stage == stage + 1 && n2o_net_host(host.net));
    told(before, "the client quits, the host flies on alone into the next level");

    before = n2o_failures;
    if (!fly(pack, 0))
        return;
    host.g.tally[0].stars = 0;
    press(&host, N2O_PAD_START);
    press(&host, N2O_PAD_SELECT);
    press(&host, N2O_PAD_DOWN);
    press(&host, N2O_PAD_CROSS);
    press(&host, N2O_PAD_DOWN);
    press(&host, N2O_PAD_CROSS);
    until(client_out, 600);
    run(60);
    CHECK(client_out() && host_out() && client.m.net.why == N2O_NET_LEFT && client.m.page == N2O_PAGE_NET && host.m.page == N2O_PAGE_TITLE);
    CHECK(host.m.ship[1] == 0 && host.m.buttons[1][0] == host.m.buttons[0][0]);
    told(before, "the host quits, the client is told");

    before = n2o_failures;
    if (!fly(pack, 0))
        return;
    client.pilot = false;
    client.hold = N2O_PAD_START | N2O_PAD_SELECT;
    until(client_out, 300);
    client.hold = 0;
    CHECK(client_out());
    until(host_alone, 600);
    CHECK(host_alone() && host.m.net.note == N2O_NOTE_LEFT);
    told(before, "the client holds Select and Start");
}

static void cutting(const n2o_pack *pack)
{
    int before = n2o_failures;
    if (!fly(pack, 0))
        return;
    relay.cut = true;
    run(150);
    CHECK(host.m.net.note == N2O_NOTE_WEAK && n2o_net_pages(client.net, &client.m)->net.note == N2O_NOTE_WEAK);
    const int32_t clock = host.g.clock;
    run(30);
    CHECK(host.g.clock == clock);                       /* it waits for him */
    relay.cut = false;
    run(200);
    CHECK(playing() && host.g.clock > clock && host.m.net.note == N2O_NOTE_NONE);
    stop_and_compare(&host, "after three seconds of nothing");
    told(before, "three seconds without a connection, and on");

    before = n2o_failures;
    relay.cut = true;
    const int from = steps_run;
    int host_knew = 0, client_knew = 0;
    for (int i = 0; i < 2000 && !(host_knew && client_knew); i++) {
        run(1);
        if (!host_knew && host_alone()) {
            host_knew = steps_run - from;
            CHECK(host.m.net.note == N2O_NOTE_CUT);
        }
        client_knew = client_knew ? client_knew : client_out() ? steps_run - from : 0;
    }
    CHECK(host_knew && client_knew && client.m.net.why == N2O_NET_CUT);
    run(60);
    CHECK(client.m.page == N2O_PAGE_NET && host.g.tally[0].lives && !host.g.tally[1].lives);
    printf("%s  a cut connection: the host goes on alone after %u.%u s, the client is told after %u.%u s\n", n2o_failures == before ? "ok  " : "FAIL",
           TENTHS(host_knew, 60, 1), TENTHS(client_knew, 60, 1));
}

/* Who may not play. */
static void refusing(const n2o_pack *pack)
{
    static machine third;
    int before = n2o_failures;
    if (!fly(pack, 0))
        return;
    machine_open(&third, pack, 1);
    third.pilot = false;
    memcpy(third.m.net.address, (const uint8_t[4]){ 127, 0, 0, 1 }, 4);
    for (int i = 0; i < 40; i++) {
        run(1);
        machine_step(&third);
    }
    third.m.net.port = ntohs(relay.host.sin_port);
    third.m.net.want = N2O_NET_WANT_JOIN;
    third.m.net.screen = 4;
    for (int i = 0; i < 400 && third.m.net.why == N2O_NET_FINE; i++) {
        run(1);
        machine_step(&third);
    }
    CHECK(third.m.net.why == N2O_NET_FULL && playing());
    told(before, "a third player is told that the game is full");

    before = n2o_failures;
    n2o_net_free(client.net);
    client.net = NULL;
    until(host_alone, 600);
    CHECK(host_alone() && host.m.net.note == N2O_NOTE_LEFT);        /* closing the program says goodbye */
    machine_open(&host, pack, ntohs(relay.host.sin_port));
    run(40);
    host.m.net.want = N2O_NET_WANT_HOST;
    host.m.net.screen = 1;
    run(5);
    third.net->data ^= 1;                               /* other levels */
    third.m.net.why = N2O_NET_FINE;
    third.m.net.want = N2O_NET_WANT_JOIN;
    third.m.net.screen = 4;
    for (int i = 0; i < 400 && third.m.net.why == N2O_NET_FINE; i++) {
        run(1);
        machine_step(&third);
    }
    CHECK(third.m.net.why == N2O_NET_OTHER_DATA && host.m.net.state == N2O_NET_HOSTING && host_out());
    third.net->data ^= 1;

    /* Announcements on this machine only. The port may belong to another program. */
    third.m.net.why = N2O_NET_FINE;
    third.m.net.want = N2O_NET_WANT_SEARCH;
    third.m.net.screen = 2;
    for (int i = 0; i < 150; i++) {
        run(1);
        machine_step(&third);
    }
    if (third.m.net.state == N2O_NET_SEARCHING) {
        CHECK(third.m.net.found_count == 1 && third.m.net.found[0].same && third.m.net.found[0].open && third.m.net.found[0].port == ntohs(relay.host.sin_port));
        CHECK(third.m.net.found[0].ip[0] == 127);
        third.m.net.port = third.m.net.found[0].port;
        third.m.net.want = N2O_NET_WANT_JOIN;
        for (int i = 0; i < 200 && !n2o_net_client(third.net); i++) {
            run(1);
            machine_step(&third);
        }
        CHECK(n2o_net_client(third.net) && n2o_net_host(host.net));
    } else
        printf("      port %d is taken: finding a game was not tested\n", N2O_NET_FIND_PORT);
    n2o_net_free(third.net);
    third.net = NULL;
    told(before, "other levels are refused; a game is found by its announcement, on 127.0.0.1");
}

/* ---------------------------------------------------------------- a host and a client that send rubbish */

static uint32_t stream = 0x1234567u;
static uint32_t any(void) { stream ^= stream << 13; stream ^= stream >> 17; return stream ^= stream << 5; }
static uint32_t below(uint32_t n) { return any() % n; }
static void fill(void *p, size_t size) { for (size_t i = 0; i < size; i++) ((uint8_t *)p)[i] = (uint8_t)(any() >> 11); }

static n2o_game drawn;                      /* the step before, for the renderer */

/* What the client draws, plays and shows after a step, with the renderer that only counts. */
static void look_at_it(bool pictures)
{
    static n2o_scene scene;
    const n2o_menu *pages = n2o_net_pages(client.net, &client.m);
    n2o_net_show(client.net, &client.g, &client.seen);
    n2o_view_events(&client.seen);
    n2o_sound_step(&client.seen, client.seen.events, client.seen.event_count);
    if (pictures) {
        n2o_scene_clear(&scene);
        if (n2o_menu_world(&client.seen)) {
            n2o_view_build(&drawn, &client.seen, 0.5f, 0, &scene);
            n2o_hud_build(&client.seen, &scene);
        }
        n2o_menu_build(pages, &scene);
        n2o_scene_flush(&scene);
    }
    drawn = client.seen;
}

/* The client gets images of values any host might send, but none would, and messages with wrong bits. It must neither
 * read nor write where it should not (the sanitizers watch), nor get stuck. */
static void hostile_host(const n2o_pack *pack, bool pictures)
{
    static n2o_game wild;
    static n2o_menu pages;
    static net_image image;
    static uint8_t parts[NET_PARTS][NET_BYTES];
    int size[NET_PARTS], levels = 0;
    const int before = n2o_failures;
    if (!fly(pack, 0))
        return;
    if (pictures)
        CHECK(n2o_art_load(pack) && n2o_art_level(&client.seen));
    drawn = client.seen;
    n2o_net *net = client.net;
    for (int i = 0; i < 12000 && n2o_net_client(net); i++) {
        const uint32_t tick = (net->client.newest + 2) & ~1u;
        wild = client.g;
        pages = net->client.pages;
        fill((uint8_t *)&wild + offsetof(n2o_game, stage), offsetof(n2o_game, objects) - offsetof(n2o_game, stage));
        fill(&pages, offsetof(n2o_menu, net));
        if (below(3))
            wild.state = (uint8_t)(below(4) ? N2O_STATE_PLAY : N2O_STATE_FADE);
        wild.split = below(8) != 0;
        wild.bonus = wild.split ? 0 : (uint16_t)below(3);
        if (below(4))
            wild.pause_flags = 0;
        for (int k = 0; k < N2O_OBJECTS; k++)
            if (!below(6)) {
                n2o_object *o = &wild.objects[k];
                fill(o, sizeof *o);
                o->type = k == 0 ? N2O_T_SHIP1 : k == 1 ? N2O_T_SHIP2 : (uint8_t)(3 + below(N2O_T_COUNT - 3));
                o->z = (int32_t)below(1 << 17);
            }
        net_image_take(&image, &wild, &pages);
        image.tick = tick;
        image.input = net->client.input - below(20);
        image.serial = below(30) ? net->client.level : (uint8_t)any();
        image.stalled = !below(20);
        const int n = net_state_write(&image, &net->nothing, parts, size);
        for (int p = 0; p < n; p++) {
            for (uint32_t k = below(20) ? 0 : 3; k > 0; k--)
                parts[p][13 + below((uint32_t)size[p] - 13)] ^= (uint8_t)(1u << below(8));
            net_client_state(net, parts[p], size[p]);
        }
        net_message m;
        memset(&m, 0, sizeof m);
        fill(&m.u, sizeof m.u);
        m.type = 1 + (int)below(NET_INPUT);
        if (m.type == NET_EVENTS_SENT) {
            m.u.events.tick = tick;
            m.u.events.serial = net->client.level;
            m.u.events.count = (uint8_t)below(NET_EVENTS + 1);
            for (int e = 0; e < m.u.events.count; e++) {
                n2o_event *v = &m.u.events.event[e].e;
                v->kind = (uint8_t)(1 + below(N2O_EV_COUNT - 1));
                v->who = (uint8_t)below(3);
                v->slot = (uint8_t)(below(4) ? below(N2O_OBJECTS) : N2O_NO_SLOT);
                v->a = (uint8_t)below(v->kind == N2O_EV_POPUP ? 12 : v->kind == N2O_EV_RUMBLE ? 3 : N2O_T_COUNT);
                v->z = (int32_t)below(1 << 17);
                v->lane = (uint16_t)below(4096);
                m.u.events.event[e].ago = (uint8_t)below(8);
                if (below(3) && v->kind == N2O_EV_EFFECT)
                    v->a = N2O_T_FX_CRATE;
            }
        }
        uint8_t data[NET_LINK_BYTES];
        net_message back;
        if (i % 400 == 399)
            m = (net_message){ .type = NET_LEVEL, .u.level = { (uint8_t)any(), (uint8_t)below(30), (uint8_t)below(3), (uint8_t)below(3),
                { (uint8_t)below(5), (uint8_t)below(5) }, (uint16_t)any(), tick, (uint8_t)below(4) } };
        const int length = net_write(&m, data, (int)sizeof data);
        if (length && net_read(&back, data, length)) {
            const bool level = back.type == NET_LEVEL;
            net_client_hear(net, &client.m, &client.g, &back);
            levels += level;
            if (level && pictures && n2o_net_client(net)) {
                n2o_net_show(net, &client.g, &client.seen);
                drawn = client.seen;
                n2o_view_reset();
                n2o_sound_reset();
                CHECK(n2o_art_level(&client.seen));
            }
        }
        const n2o_pad pad = { .held = below(3) ? any() & 0xFFF6 : 0, .stick_x = (float)(int)below(3) - 1.0f };
        net->quiet = 0;
        n2o_net_client_step(net, &client.m, &client.g, &pad);
        if (n2o_net_client(net))
            look_at_it(pictures && i % 4 == 0);
        for (int k = 0; k < 2; k++)
            CHECK(client.g.objects[k].z >= 0 && client.g.objects[k].z < client.g.tube_length && client.g.camera[k].z >= 0 && client.g.camera[k].z < client.g.tube_length);
    }
    CHECK(levels > 5);
    printf("%s  a host that sends rubbish: %u states taken, %u refused, %d levels%s\n", n2o_failures == before ? "ok  " : "FAIL", net->stats.states,
           net->stats.rejected, levels, pictures ? "" : "; nothing was drawn, no converted pack");
}

/* The same towards the host, whose rules must go on as ever. */
static void hostile_client(const n2o_pack *pack)
{
    const int before = n2o_failures;
    if (!fly(pack, 0))
        return;
    host.careless = true;
    host.g.options.cheat_lives = 1;         /* else the game may be over before the test is */
    for (int i = 0; i < 20000 && n2o_net_host(host.net); i++) {
        net_message m;
        memset(&m, 0, sizeof m);
        fill(&m.u, sizeof m.u);
        m.type = below(6) ? NET_INPUT : below(2) ? NET_READY : NET_HELLO;
        if (m.type == NET_INPUT) {
            m.u.input.count = (uint8_t)(1 + below(NET_INPUTS));
            m.u.input.newest = below(10) ? host.net->host.newest + below(9) : any();
            m.u.input.seen = below(2) ? any() : below(host.net->tick + 5);
        }
        net_host_hear(host.net, &m);
        run(1);
        const n2o_game *g = &host.g;
        CHECK(g->events_lost == 0 && g->objects[1].z >= 0 && g->objects[1].z < g->tube_length);
        CHECK(n2o_failures < before + 5);
    }
    CHECK(n2o_net_host(host.net));
    told(before, "a client that sends rubbish: the host plays on");
}


/* test_session [v] [all] [part N OF]: only every OF-th piece, from N; run.sh runs the parts side by side. The pieces do not
 * depend on each other: each opens its own machines, on ports of its own. */
static int piece, part, parts_of = 1;
static bool mine(void) { return piece++ % parts_of == part; }

int main(int argc, char **argv)
{
    bool every = false;
    for (int i = 1; i < argc; i++) {
        verbose |= !strcmp(argv[i], "v");
        every |= !strcmp(argv[i], "all");
        if (!strcmp(argv[i], "part") && i + 2 < argc) {
            part = atoi(argv[i + 1]);
            parts_of = atoi(argv[i + 2]);
            i += 2;
        }
    }
    if (parts_of < 1 || part < 0 || part >= parts_of) {
        fprintf(stderr, "part N OF: N from 0, less than OF\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!n2o_diff_available()) {
        printf("SKIP  network games: no disc (disc/n2o.cue)\n");
        return 0;
    }
    const n2o_pack *pack = n2o_diff_data()->pack;
    static n2o_pack converted;                          /* with models and texts, if the disc was converted */
    void *all = n2o_pack_load(&converted, PACK_PATH);
    if (all)
        pack = &converted;
    static const plan k_plan[] = {
        { "clear line", { 0, 0, 2, 0 }, 0, 1, 40000, false, true },
        { "5% lost, 100 ms round trip, jitter 20 ms, 2% doubled", { 50, 20, 40, 20 }, 0, 1, 40000, false, false },
        { "the same from stage 9, and the client flies carelessly", { 50, 20, 40, 20 }, 8, 1, 40000, true, true },
        { "15% lost, 200 ms, jitter 60 ms, stage 12", { 150, 50, 70, 60 }, 11, 1, 40000, false, false },
    };
    for (size_t i = 0; i < sizeof k_plan / sizeof *k_plan; i++)
        if (mine())
            whole_game(pack, &k_plan[i], 77u + (uint32_t)i);
    for (int stage = 0; every && stage < 29; stage++) {
        if (!mine())
            continue;
        char name[24];
        snprintf(name, sizeof name, "stage %d", stage + 1);
        const plan p = { name, { 50, 20, 40, 20 }, stage, 1, 60000, stage % 3 == 2, stage % 4 == 1 };
        whole_game(pack, &p, 900u + (uint32_t)stage);
    }
    if (mine())
        game_over(pack);
    if (mine())
        leaving(pack);
    if (mine())
        cutting(pack);
    if (mine())
        refusing(pack);
    if (mine())
        hostile_client(pack);
    if (mine())
        hostile_host(pack, all != NULL);
    n2o_net_free(client.net);
    n2o_net_free(host.net);
    printf("%s: network games, %d failed\n", n2o_failures ? "FAIL" : "PASS", n2o_failures);
    return n2o_failures != 0;
}
