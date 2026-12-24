/* The host: the whole game runs here as in split screen, with the other player's controller coming over the network. After
 * each second step the client is told what changed since the last image it is known to have; what happened goes to it
 * reliably and in order. */
#include "net_local.h"

#include "../game/menu_local.h"
#include "../game/rules_local.h"

#include <string.h>

enum { QUEUE_MOST = 12, QUEUE_WANTED = 2, WINDOW = 64, LET_GO = 30, NOTE_STEPS = 240 };

/* ---------------------------------------------------------------- the other player's controller */

static void inputs_came(net_host_side *h, const net_input *in, uint32_t tick)
{
    if (in->seen <= tick && in->seen > h->seen)
        h->seen = in->seen;
    if (in->newest <= h->newest)
        return;                                         /* overtaken by a later one, or a copy */
    if (in->newest - h->newest > NET_PADS / 2)          /* a long gap: go on from here */
        h->used = in->newest - in->count;
    for (int i = 0; i < in->count; i++) {
        const uint32_t number = in->newest - in->count + 1 + (uint32_t)i;
        if (number <= h->used)
            continue;
        h->input[number % NET_PADS].number = number;
        h->input[number % NET_PADS].pad = in->pad[i];
    }
    h->newest = in->newest;
}

/* One input for each step. Where none has come the last one is held; when they pile up, because the two clocks differ or
 * the network hiccuped, one is passed over, but what it pressed is not. */
static net_pad next_input(n2o_net *net)
{
    net_host_side *h = &net->host;
    uint16_t pressed = 0;
    int left = (int)(h->newest - h->used);
    if (left > QUEUE_MOST) {
        net->stats.skipped += (uint32_t)(left - QUEUE_WANTED);
        h->used = h->newest - QUEUE_WANTED;
        left = QUEUE_WANTED;
    }
    h->least_left = left < h->least_left ? left : h->least_left;
    if (++h->window >= WINDOW) {
        if (h->least_left > QUEUE_WANTED) {
            h->used++;
            left--;
            net->stats.skipped++;
            if (h->input[h->used % NET_PADS].number == h->used)
                pressed = h->input[h->used % NET_PADS].pad.held;
        }
        h->least_left = QUEUE_MOST;
        h->window = 0;
    }
    if (left <= 0) {
        net->stats.starved++;
        if (net->quiet > LET_GO)
            h->last = (net_pad){ 0 };
        return h->last;
    }
    h->used++;
    if (h->input[h->used % NET_PADS].number == h->used)
        h->last = h->input[h->used % NET_PADS].pad;
    net_pad now = h->last;
    now.held |= pressed;
    return now;
}

/* He has left while pages waited for him: he agrees to everything. */
static uint32_t absent(const n2o_menu *m)
{
    if (m->clock & 31)
        return 0;
    if (m->page == N2O_PAGE_NAME && m->score_entry == 2)
        return N2O_PAD_TRIANGLE;
    return m->page == N2O_PAGE_KILL_BONUS || m->page == N2O_PAGE_LEVEL_BONUS ? N2O_PAD_CROSS : 0;
}

/* ---------------------------------------------------------------- beginning and end */

void net_host_meet(n2o_net *net, n2o_menu *m, const net_hello *hello)
{
    net_host_side *h = &net->host;
    memset(h, 0, sizeof *h);
    memset(net->image, 0, sizeof net->image);
    h->own_ship = m->ship[1];
    h->serial = m->level_serial;
    h->least_left = QUEUE_MOST;
    net->role = N2O_NET_IS_HOST;
    net->connected = true;
    net->tick = 0;
    m->net.role = N2O_NET_IS_HOST;
    m->net.state = N2O_NET_PLAYING;
    m->net.leave = 0;
    m->net.note = N2O_NOTE_NONE;
    m->players = N2O_TWO_SPLIT;
    m->reading = 3;
    m->ship[1] = hello->ship < m->ship_count ? hello->ship : 0;
    memcpy(m->buttons[1], hello->buttons, sizeof m->buttons[1]);
    n2o_menu_go(m, N2O_PAGE_SHIP, SOUND_YES);
    plat_log("net: a player has joined");
}

static void host_over(n2o_net *net, n2o_menu *m, n2o_net_why why)
{
    net_close(net, m, why);
    net->role = N2O_NET_ALONE;
    m->net.role = N2O_NET_ALONE;
    m->net.leave = 0;
    m->net.note = N2O_NOTE_NONE;
    m->ship[1] = net->host.own_ship;
    n2o_setup_apply(m, 1);
}

static bool before_a_game(const n2o_menu *m)
{
    const int page = n2o_menu_shown(m);
    return page == N2O_PAGE_NET || page == N2O_PAGE_SHIP || page == N2O_PAGE_START_LEVEL_2;
}

/* As if he had lost his last life, without the crash. */
static void take_out_second(n2o_menu *m, n2o_game *g)
{
    const bool flying = g->state == N2O_STATE_PLAY || g->state == N2O_STATE_FADE || g->state == N2O_STATE_MENU;
    if (m->page == N2O_PAGE_PAUSED && m->pause_owner)
        n2o_pause_end(m, g);
    g->tally[1].lives = 0;
    m->taking_part &= 1;
    m->reading &= 1;
    if (g->bonus == 2 && flying && g->state != N2O_STATE_FADE) {
        g->player[1].shield_time = 0;
        n2o_life_lost(g, 1);                /* a bonus stage only ends */
    } else if (!g->bonus)
        g->objects[1].flags = 0;
    if (g->tally[0].lives) {
        if (m->bonus_for == 2 && n2o_menu_active(m)) {
            m->bonus_for = 0;
            n2o_menu_show(m, N2O_PAGE_KILL_BONUS);
        }
        if (g->split)
            n2o_lead_reset(g, 1);
        return;
    }
    if (n2o_menu_active(m)) {               /* the host had no life left either: that was the game */
        if (m->taking_part == 0 && n2o_menu_shown(m) != N2O_PAGE_NAME && n2o_menu_shown(m) != N2O_PAGE_HIGH_SCORES)
            n2o_menu_after_game(m, g);
    } else if (!(g->pause_flags & N2O_PAUSE_GAME_OVER)) {
        g->over_time = 200;
        g->pause_flags |= N2O_PAUSE_GAME_OVER;
    }
}

/* Before a game there is nothing to go on with. In a game the host flies on alone. */
void net_host_left(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_net_why why)
{
    if (why == N2O_NET_YOU_LEFT)
        why = N2O_NET_LEFT;
    if (before_a_game(m)) {
        host_over(net, m, why);
        m->players = N2O_ONE_PLAYER;
        n2o_menu_show(m, N2O_PAGE_NET);
        return;
    }
    net_close(net, m, N2O_NET_FINE);
    net->host.loading = false;
    net->host.note_steps = NOTE_STEPS;
    m->net.note = why == N2O_NET_LEFT ? N2O_NOTE_LEFT : N2O_NOTE_CUT;
    plat_log("net: the other player is gone, reason %d; going on alone", (int)why);
    take_out_second(m, g);
}

/* `leave` comes from the pages. Who quits from the pause is the only one to go; a page's way back ends it for both. */
void net_host_update(n2o_net *net, n2o_menu *m, n2o_game *g)
{
    net_host_side *h = &net->host;
    const int leave = m->net.leave;
    if (h->note_steps && !--h->note_steps)
        m->net.note = N2O_NOTE_NONE;
    if (!leave)
        return;
    m->net.leave = N2O_NET_STAY;
    if (net->connected) {
        const bool his = leave == N2O_NET_LEAVE_HIS || (leave == N2O_NET_LEAVE_PAGE && (h->last.held & N2O_PAD_TRIANGLE));
        net_say(net, &(net_message){ .type = NET_BYE, .u.bye.reason = his ? N2O_NET_YOU_LEFT : N2O_NET_LEFT }, true);
        net_link_drop(&net->link, 0);
    }
    if (leave == N2O_NET_LEAVE_HIS)
        net_host_left(net, m, g, N2O_NET_LEFT);
    else
        host_over(net, m, N2O_NET_FINE);
}

/* ---------------------------------------------------------------- hearing */

void net_host_hear(n2o_net *net, const net_message *message)
{
    if (message->type == NET_INPUT)
        inputs_came(&net->host, &message->u.input, net->tick);
    else if (message->type == NET_READY && message->u.ready.serial == net->host.serial && net->host.loading) {
        net->host.loading = false;
        net->host.used = net->host.newest;              /* what he pressed meanwhile was not for this */
    }
}

/* ---------------------------------------------------------------- a step */

bool n2o_net_host_begin(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_pad *pad)
{
    net_host_side *h = &net->host;
    *pad = (n2o_pad){ 0 };
    if (!net->connected) {
        pad->held = absent(m);
        return true;
    }
    if (h->loading && ++h->loading_steps > NET_LOADING) {
        net_link_drop(&net->link, 0);
        net_host_left(net, m, g, N2O_NET_CUT);
        return true;
    }
    if (!h->note_steps)
        m->net.note = h->loading ? N2O_NOTE_WAIT : net->quiet > NET_QUIET ? N2O_NOTE_WEAK : N2O_NOTE_NONE;
    if (h->loading || net->quiet > NET_QUIET) {
        net->stats.stalled++;
        return false;
    }
    const net_pad now = next_input(net);
    *pad = (n2o_pad){ .held = now.held, .stick_x = (float)now.x / 127.0f, .stick_y = (float)now.y / 127.0f };
    return true;
}

static void send_events(n2o_net *net)
{
    net_events *out = &net->host.out;
    if (!out->count)
        return;
    net_message message = { .type = NET_EVENTS_SENT, .u.events = *out };
    for (int i = 0; i < out->count; i++)                /* until now `ago` counted from the first */
        message.u.events.event[i].ago = (uint8_t)(net->tick - out->tick - out->event[i].ago);
    message.u.events.tick = net->tick;
    net_say(net, &message, true);
    out->count = 0;
}

/* All that the client cannot know. What its own ship does it has seen before we did. */
static void collect(n2o_net *net, const n2o_game *g)
{
    net_events *out = &net->host.out;
    const int32_t own = g->spare[5][0];                 /* n2o_ship2_events */
    const bool flown_there = g->state == N2O_STATE_PLAY || g->state == N2O_STATE_FADE;
    for (int i = 0; i < g->event_count; i++) {
        if (flown_there && i >= own >> 16 && i < (own & 0xFFFF))
            continue;
        if (out->count == NET_EVENTS)
            send_events(net);
        if (!out->count)
            out->tick = net->tick;
        out->serial = net->host.serial;
        net_event *e = &out->event[out->count++];
        *e = (net_event){ .ago = (uint8_t)(net->tick - out->tick), .e = g->events[i] };
        e->e.z = e->e.z < 0 ? 0 : e->e.z;
        e->e.lane &= 4095;
        e->e.who = e->e.who > N2O_BOTH ? N2O_BOTH : e->e.who;
    }
}

static void send_state(n2o_net *net, const n2o_game *g, const n2o_menu *m, bool stepped)
{
    int size[NET_PARTS];
    net_image *now = &net->image[net->tick / NET_INTERVAL % NET_IMAGES];
    const net_image *base = net_image_of(net, net->host.seen);
    if (!base || base == now)
        base = &net->nothing;
    net_image_take(now, g, m);
    now->tick = net->tick;
    now->input = net->host.used;
    now->serial = net->host.serial;
    now->stalled = !stepped;
    const int parts = net_state_write(now, base, net->part, size);
    for (int i = 0; i < parts; i++) {
        net_note_length(net, size[i]);
        net_link_send(&net->link, net->part[i], size[i], false);
    }
}

void n2o_net_host_end(n2o_net *net, n2o_menu *m, const n2o_game *g, bool stepped)
{
    net_host_side *h = &net->host;
    if (!net->connected)
        return;
    net->tick++;
    net->stats.input = h->used;
    if (m->level_serial != h->serial) {
        send_events(net);
        h->serial = m->level_serial;
        h->loading = true;
        h->loading_steps = 0;
        net_say(net, &(net_message){ .type = NET_LEVEL, .u.level = { .serial = h->serial, .stage = (uint8_t)g->stage, .bonus = (uint8_t)g->bonus,
            .difficulty = (uint8_t)g->difficulty, .players = (uint8_t)((g->tally[0].lives != 0) | (g->tally[1].lives != 0) << 1), .rules = net_rules_of(&g->options),
            .ship = { g->player[0].ship, g->player[1].ship }, .tick = net->tick } }, true);
    }
    if (stepped)
        collect(net, g);
    if (net->tick % NET_INTERVAL == 0) {
        send_events(net);
        send_state(net, g, m, stepped);
    }
    net_link_flush(&net->link);
}
