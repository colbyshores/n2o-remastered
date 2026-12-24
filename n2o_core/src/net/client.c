/* The client. Everything but its own ship comes from the host's images, shown a little in the past so that there is always
 * a next one to move towards. Its own ship is flown here with the game's own code: when an image arrives the ship is set
 * to what the host had, and the inputs the host had not seen are flown again. What that changes is taken in smoothly.
 *
 * The ship is therefore ahead of everything else by `lead` steps. Whatever moves is shown where its speed takes it in
 * that time, so that a shot reaches the ship on the screen when it reaches it on the host. */
#include "net_local.h"

#include "../game/menu_local.h"
#include "../game/rules_local.h"
#include "../game/ship_local.h"
#include "n2o/game/camera.h"
#include "n2o/game/path.h"
#include "n2o/game/sound.h"
#include "n2o/game/weapon.h"

#include <limits.h>
#include <string.h>

enum { WINDOW = 64, BEHIND_FIRST = 4, BEHIND_LEAST = 1, BEHIND_MOST = 3, BEHIND_JUMP = 40, LEAD_MOST = 24, REPLAY_MOST = 40,
       CUT_Z = 3 * N2O_SEGMENT, CUT_LANE = 700, EVEN_Z = 600, EVEN_LANE = 128, OLD_EVENT = 45, HOLD_TO_QUIT = 100, LASER_FIRST = 12, LASERS = 10, FLASHES = 10 };

/* ---------------------------------------------------------------- hearing */

void net_client_state(n2o_net *net, const uint8_t *data, int size)
{
    net_client_side *c = &net->client;
    net_state_head h;
    if (!net_state_head_read(&h, data, size) || h.tick % NET_INTERVAL) {
        net->stats.rejected++;
        return;
    }
    net->quiet = 0;
    if (h.tick <= c->newest || (c->parts && h.tick < c->build.tick))
        return;                                         /* overtaken, or a copy */
    if (!c->parts || c->build.tick != h.tick) {
        const net_image *base = net_image_of(net, h.base);
        c->parts = 0;
        if (!base)
            return;                                     /* too old to be of use; the next one will fit */
        c->build = *base;
        c->build.tick = h.tick;
        c->parts = h.parts;
        c->got = 0;
    }
    if (h.parts != c->parts || (c->got >> h.part & 1))
        return;
    if (!net_state_read(&c->build, data, size)) {
        net->stats.rejected++;
        c->parts = 0;
        return;
    }
    c->got |= (uint8_t)(1 << h.part);
    if (c->got != (1 << c->parts) - 1)
        return;
    net->image[h.tick / NET_INTERVAL % NET_IMAGES] = c->build;
    net->stats.states_lost += c->newest ? (h.tick - c->newest) / NET_INTERVAL - 1 : 0;
    c->newest = h.tick;
    c->parts = 0;
    net->stats.states++;
}

static void keep_event(net_client_side *c, uint32_t tick, const n2o_event *e)
{
    if (c->queue_count == NET_QUEUE)
        return;
    const int at = (c->queue_first + c->queue_count++) % NET_QUEUE;
    c->queue[at].tick = tick;
    c->queue[at].e = *e;
}

/* After a hole in the line seconds of events come together. Nobody wants to hear them then, but what counts is kept. */
static bool too_old(const net_client_side *c, uint32_t tick) { return c->shown > tick + OLD_EVENT; }
static bool counts(const n2o_event *e) { return e->kind == N2O_EV_KILL || e->kind == N2O_EV_CRASH; }

static bool load_level(n2o_net *net, n2o_menu *m, n2o_game *g, const net_level *l)
{
    net_client_side *c = &net->client;
    const uint8_t roll = m->options.roll_locked, lens = m->options.lens;
    g->options = (n2o_options){ .lens = lens, .roll_locked = roll };        /* how it looks is each player's own */
    net_rules_set(&g->options, l->rules);
    g->difficulty = l->difficulty;
    g->players = N2O_TWO_SPLIT;
    g->attract = 0;
    g->autopilot = 0;
    g->help_code = -1;
    for (int i = 0; i < 2; i++) {
        g->player[i].ship = l->ship[i];
        g->tally[i].lives = l->players >> i & 1;
    }
    if (!n2o_play_next(g, l->stage, l->bonus))
        return false;
    c->loaded = true;
    c->live = false;
    c->level = l->serial;
    c->queue_count = 0;
    c->flashes = 0;
    memset(c->shift, 0, sizeof c->shift);
    m->level_serial++;
    return true;
}

void net_client_hear(n2o_net *net, n2o_menu *m, n2o_game *g, const net_message *message)
{
    net_client_side *c = &net->client;
    if (message->type == NET_LEVEL) {
        if (!load_level(net, m, g, &message->u.level)) {
            net_say(net, &(net_message){ .type = NET_BYE, .u.bye.reason = N2O_NET_NO_LEVEL }, true);
            net_client_over(net, m, g, N2O_NET_NO_LEVEL);
            return;
        }
        c->ready = 2;                                   /* app.c loads the pictures at the end of this step */
    } else if (message->type == NET_EVENTS_SENT) {
        const net_events *in = &message->u.events;
        for (int i = 0; i < in->count; i++) {
            const uint32_t tick = in->tick - in->event[i].ago;
            const n2o_event *e = &in->event[i].e;
            if (c->loaded && in->serial == c->level && in->event[i].ago < in->tick && (counts(e) || !too_old(c, tick)))
                keep_event(c, tick, e);
        }
    }
}

/* ---------------------------------------------------------------- beginning and end */

void net_client_meet(n2o_net *net, n2o_menu *m, n2o_game *g)
{
    net_client_side *c = &net->client;
    memset(c, 0, sizeof *c);
    memset(net->image, 0, sizeof net->image);
    c->least_left = INT_MAX;
    net->role = N2O_NET_IS_CLIENT;
    net->connected = true;
    net->tick = 0;
    m->net.role = N2O_NET_IS_CLIENT;
    m->net.state = N2O_NET_PLAYING;
    m->net.note = N2O_NOTE_NONE;
    n2o_attract_set(g, false);
    n2o_save_write(m, NULL);                /* the address was good */
    plat_log("net: joined");
}

void net_client_over(n2o_net *net, n2o_menu *m, n2o_game *g, n2o_net_why why)
{
    net_close(net, m, why == N2O_NET_YOU_LEFT ? N2O_NET_FINE : why);
    net->role = N2O_NET_ALONE;
    m->net.role = N2O_NET_ALONE;
    m->net.note = N2O_NOTE_NONE;
    m->players = N2O_ONE_PLAYER;
    n2o_attract_set(g, false);
    g->split = 0;
    g->players = N2O_ONE_PLAYER;
    n2o_menu_show(m, why == N2O_NET_YOU_LEFT ? N2O_PAGE_MAIN : N2O_PAGE_NET);
}

/* ---------------------------------------------------------------- the host's time */

/* One step on. Too close to the newest image: wait a step; too far behind it: catch up one. At most once a second or so,
 * except when nothing is left to show. */
static void clock_step(net_client_side *c)
{
    if (!c->newest)
        return;
    int left = (int)(c->newest - c->shown);
    if (!c->shown || left > BEHIND_JUMP) {
        c->shown = c->newest > BEHIND_FIRST ? c->newest - BEHIND_FIRST : 1;
        c->least_left = INT_MAX;
        c->window = 0;
        return;
    }
    c->least_left = left < c->least_left ? left : c->least_left;
    int by = left > 0;
    if (++c->window >= WINDOW) {
        if (c->least_left > BEHIND_MOST)
            by = 2;
        else if (c->least_left < BEHIND_LEAST)
            by = 0;
        c->least_left = INT_MAX;
        c->window = 0;
    }
    c->shown += (uint32_t)by;
}

/* The images before and after the moment shown. `after` NULL: there is none yet, or it is of another level. */
static const net_image *images_now(const n2o_net *net, const net_image **after)
{
    const uint32_t shown = net->client.shown;
    const net_image *a = NULL, *b = NULL;
    for (int i = 0; i < NET_IMAGES; i++) {
        const net_image *k = &net->image[i];
        if (k->tick && k->tick <= shown && (!a || k->tick > a->tick))
            a = k;
        if (k->tick > shown && (!b || k->tick < b->tick))
            b = k;
    }
    *after = a && b && b->serial == a->serial ? b : NULL;
    return a;
}

/* ---------------------------------------------------------------- pages */

static void page_sounds(const n2o_menu *was, const n2o_menu *now)
{
    if (now->page == N2O_PAGE_FADE_OUT && was->page != N2O_PAGE_FADE_OUT)
        n2o_sound_menu(SOUND_YES);
    else if (now->page != was->page)
        return;
    else if (memcmp(now->ship, was->ship, sizeof now->ship) || now->start_stage != was->start_stage)
        n2o_sound_menu(SOUND_CHANGE);
    else if (now->row != was->row || now->pause_yes != was->pause_yes || now->pause_mode != was->pause_mode || now->difficulty != was->difficulty ||
             memcmp(now->name_at, was->name_at, sizeof now->name_at) || now->reading != was->reading)
        n2o_sound_menu(SOUND_MOVE);
    else if (now->coins[0] < was->coins[0] || now->coins[1] < was->coins[1] || now->kill_bonus[0] < was->kill_bonus[0] || now->kill_bonus[1] < was->kill_bonus[1])
        n2o_sound_full(SOUND_PAY);
    else if (now->page == N2O_PAGE_ENTER_BONUS && now->page_value[1] < was->page_value[1])
        n2o_sound_full(SOUND_STAR);
}

/* The host's pages on this machine: its values, our clock, and none of its own volumes. */
static void pages_step(n2o_net *net, const n2o_menu *m, const n2o_menu *told, const net_image *a)
{
    net_client_side *c = &net->client;
    const n2o_menu was = c->pages;
    c->pages = *told;
    c->pages.clock = was.clock + 1;
    c->pages.spin = was.spin + 5;
    c->pages.turn = (uint16_t)((was.turn + 3) & 4095);
    if (c->pages.pause_mode == N2O_PAUSE_PANEL)
        c->pages.pause_mode = N2O_PAUSE_PLAIN;
    c->pages.net = m->net;
    c->pages.net.note = net->quiet > NET_QUIET ? N2O_NOTE_WEAK : a->stalled ? N2O_NOTE_WAIT : N2O_NOTE_NONE;
    if (c->has_pages)
        page_sounds(&was, &c->pages);
    c->has_pages = true;
}

/* ---------------------------------------------------------------- the own ship */

static bool flying(const n2o_game *g) { return g->state == N2O_STATE_PLAY || g->state == N2O_STATE_FADE; }
static bool frozen(const n2o_game *g) { return (g->pause_flags & N2O_PAUSE_FROZEN) != 0; }

/* The host's step for this ship and nothing else. */
static void fly(n2o_game *g, const n2o_input *in)
{
    n2o_ship_step(g, 1, in);
    n2o_speeds_step(g);
}

/* Again from what the host had: without a sound, a light or a shot, for those were made the first time. */
static void fly_again(net_client_side *c, n2o_game *g, uint32_t from)
{
    const int events = g->event_count;
    const int32_t lost = g->events_lost, light = g->dazzle[1];
    n2o_object shots[LASERS];
    memcpy(shots, &g->objects[LASER_FIRST], sizeof shots);
    if (c->input - from > REPLAY_MOST)
        from = c->input - REPLAY_MOST;
    for (uint32_t i = from + 1; i < c->input; i++)
        fly(g, &c->flown[i % NET_PADS]);
    memcpy(&g->objects[LASER_FIRST], shots, sizeof shots);
    g->event_count = events;
    g->events_lost = lost;
    g->dazzle[1] = light;
}

static int32_t fading(int32_t v) { return v - (v / 8 ? v / 8 : v > 0 ? 1 : v < 0 ? -1 : 0); }

/* The level is shorter than the longest one a message may speak of. */
static n2o_object in_tube(const n2o_game *g, n2o_object o)
{
    o.z = o.z < g->tube_length ? o.z : 0;
    return o;
}

static void set_from(n2o_net *net, n2o_game *g, const net_image *newest, n2o_menu *unused)
{
    net_client_side *c = &net->client;
    const n2o_object *told = &newest->object[1];
    const n2o_object was = g->objects[1];
    const int32_t dist = g->camera[1].dist, old_z = c->live ? c->own_z : was.z;
    const int old_lane = c->live ? c->own_lane : was.lane;
    net_image_give(newest, NULL, 0, 1, true, g, unused);
    const int32_t told_dist = g->camera[1].dist;
    g->camera[1].dist = dist;                           /* it follows by itself */
    g->objects[1] = in_tube(g, *told);
    g->player[1].z = g->player[1].z >= g->tube_length ? 0 : g->player[1].z;
    if (net_image_flying(newest))
        fly_again(c, g, newest->input);
    const int32_t off_z = n2o_gap(g, g->objects[1].z, old_z);
    const int off_lane = n2o_lane_gap(g->objects[1].lane, old_lane);
    const bool jumped = c->live && told->serial != c->own_serial;
    c->own_serial = told->serial;
    if (jumped || off_z > CUT_Z || off_z < -CUT_Z || off_lane > CUT_LANE || off_lane < -CUT_LANE) {
        c->off_z = c->off_lane = 0;
        g->camera[1].dist = told_dist;
        net->stats.cuts++;
    } else if (off_z || off_lane) {
        c->off_z += off_z;
        c->off_lane += off_lane;
        net->stats.corrections++;
    }
    c->settled = newest->tick;
    c->live = true;
}

static void own_ship(n2o_net *net, n2o_game *g, const net_image *a, const net_image *b, n2o_menu *unused, bool still)
{
    net_client_side *c = &net->client;
    const net_image *newest = net_image_of(net, c->newest);
    const int at = (int)(c->shown - a->tick), of = b ? (int)(b->tick - a->tick) : 1;
    if (!newest || newest->serial != c->level || !flying(g)) {
        net_image_give(a, b, at, of, true, g, unused);          /* flying in: both ships go by themselves */
        g->objects[1] = in_tube(g, b ? net_object_between(&a->object[1], &b->object[1], at, of, g->tube_length) : a->object[1]);
        g->player[1].z = g->objects[1].z;
        c->live = false;
        return;
    }
    if (c->live) {
        g->objects[1].z = c->own_z;
        g->objects[1].lane = c->own_lane;
    }
    if (!c->live || newest->tick != c->settled)
        set_from(net, g, newest, unused);
    if (!still && net_image_flying(newest))
        fly(g, &c->flown[c->input % NET_PADS]);
    c->own_z = g->objects[1].z;
    c->own_lane = g->objects[1].lane;
    c->off_z = fading(c->off_z);
    c->off_lane = fading(c->off_lane);
    g->objects[1].z = n2o_wrap(g, c->own_z + c->off_z);
    g->objects[1].lane = (uint16_t)(c->own_lane + c->off_lane);
}

/* ---------------------------------------------------------------- everything else */

static void lead_step(n2o_net *net)
{
    net_client_side *c = &net->client;
    const net_image *newest = net_image_of(net, c->newest);
    if (!newest || !newest->input)
        return;
    int32_t lead = (int32_t)(newest->tick - c->shown) + (int32_t)(c->input - newest->input);
    lead = lead < 0 ? 0 : lead > LEAD_MOST ? LEAD_MOST : lead;
    c->lead += (lead * 16 - c->lead) / 8;
}

/* From where it was to where it will be when our ship's step is due. The speed is that between the two images, taken in
 * over a few steps, because insects start and stop. What is quicker than this has jumped, like some shots do. */
static void ahead_of_time(net_client_side *c, n2o_game *g, n2o_object *o, int slot, const n2o_object *a, const n2o_object *b, int of)
{
    const bool same = b && n2o_object_active(b) && a->serial == b->serial && a->type == b->type;
    if (c->shift[slot].serial != o->serial)
        c->shift[slot].known = false;
    if (same) {
        const int32_t far = n2o_gap(g, a->z, b->z);
        const int across = n2o_lane_gap(a->lane, b->lane);
        const bool even = far <= EVEN_Z * of && far >= -EVEN_Z * of && across <= EVEN_LANE * of && across >= -EVEN_LANE * of;
        c->shift[slot].speed_z = even ? far * 16 / of : 0;
        c->shift[slot].speed_lane = even ? across * 16 / of : 0;
    } else if (!c->shift[slot].known)
        c->shift[slot].speed_z = c->shift[slot].speed_lane = 0;
    const int32_t z = c->shift[slot].speed_z * c->lead / 16, lane = c->shift[slot].speed_lane * c->lead / 16;
    if (!c->shift[slot].known) {
        c->shift[slot].z = z;
        c->shift[slot].lane = lane;
        c->shift[slot].serial = o->serial;
        c->shift[slot].known = same;
    } else {
        c->shift[slot].z += (z - c->shift[slot].z) / 4;
        c->shift[slot].lane += (lane - c->shift[slot].lane) / 4;
    }
    o->z = n2o_wrap(g, o->z + c->shift[slot].z / 16);
    o->lane = (uint16_t)(o->lane + c->shift[slot].lane / 16);
}

static void others(net_client_side *c, n2o_game *g, const net_image *a, const net_image *b)
{
    const int at = (int)(c->shown - a->tick), of = b ? (int)(b->tick - a->tick) : 1;
    for (int slot = 0; slot < N2O_OBJECTS; slot++) {
        if (slot == 1 || net_own_laser(slot))
            continue;
        const n2o_object *from = &a->object[slot], *to = b ? &b->object[slot] : NULL;
        n2o_object *o = &g->objects[slot];
        if (!n2o_object_active(from) || from->z >= g->tube_length || (to && to->z >= g->tube_length)) {
            o->flags = 0;
            c->shift[slot].known = false;
            continue;
        }
        *o = to ? net_object_between(from, to, at, of, g->tube_length) : *from;
        ahead_of_time(c, g, o, slot, from, to, of);
        if (o->type == N2O_T_EGG) {         /* step.c, egg_waits */
            o->sub = (uint8_t)(g->clock * 3);
            o->model = g->clock & 2 ? 3 : 0x14;
        }
    }
}

/* Our own shots end at the first thing they reach on this screen; whether that was a hit is the host's to say. */
static void own_lasers(net_client_side *c, n2o_game *g)
{
    for (int i = LASER_FIRST; i < LASER_FIRST + LASERS; i++) {
        n2o_object *o = &g->objects[i];
        if (!n2o_object_active(o))
            continue;
        if (--o->timer < 0) {
            n2o_object_free(o);
            continue;
        }
        o->z = n2o_wrap(g, o->z + 125 + g->speed);
        const n2o_object *hit = n2o_hit_test(g, o, 200, 700, g->hit_width, N2O_F_LASER, false);
        if (!hit)
            continue;
        o->z = hit->z;
        n2o_emit_effect(g, N2O_T_FX_LASER_HIT, o, 1, 16);
        n2o_object_free(o);
        c->flashes += c->flashes < FLASHES;
    }
}

/* The tube's movement at the moment shown: n2o_level_animate, from one step before it. */
static void tube_step(n2o_game *g)
{
    const int32_t perimeter = g->perimeter;
    const uint16_t timer = g->tile_timer;
    const uint8_t phase = g->tile_phase;
    if (g->tube_mode != N2O_TUBE_MORPH && g->tube_mode != N2O_TUBE_BREATHE && g->tube_mode != N2O_TUBE_SWING)
        return;
    g->morph_phase -= g->tube_mode == N2O_TUBE_MORPH ? 75 : 85;
    g->swing_phase -= g->tube_mode == N2O_TUBE_SWING ? 64 : 0;
    n2o_level_animate(g);
    g->tile_timer = timer;                  /* these two came with the image */
    g->tile_phase = phase;
    g->perimeter = perimeter;
    n2o_widths_update(g);
}

/* ---------------------------------------------------------------- what happened */

/* His own crash is shown as soon as it is known: the ship stops at once too. */
static bool at_once(const n2o_event *e)
{
    if (e->who != 1)
        return false;
    return e->kind == N2O_EV_CRASH || e->kind == N2O_EV_RUMBLE || (e->kind == N2O_EV_SOUND && e->a == N2O_SND_CRASH) ||
           (e->kind == N2O_EV_EFFECT && (e->a == N2O_T_FX_CRASH_RING || e->a == N2O_T_FX_CRASH_BLAST || e->a == N2O_T_FX_CRASH_DEBRIS));
}

static void happen(net_client_side *c, n2o_game *g, n2o_event e)
{
    if (e.kind == N2O_EV_CRASH) {
        g->shake = 100;
        *n2o_blast_left(g, e.who & 1) = N2O_BLAST_STEPS;
    }
    if (e.kind == N2O_EV_EFFECT && e.a == N2O_T_FX_LASER_HIT && e.who == 1 && c->flashes) {
        c->flashes--;
        return;
    }
    if (e.kind != N2O_EV_POPUP) {
        if (e.slot < N2O_OBJECTS && c->shift[e.slot].known)
            e.z += c->shift[e.slot].z / 16;
        e.z = n2o_wrap(g, e.z % g->tube_length);
    }
    n2o_emit(g, e);
}

static void events_step(net_client_side *c, n2o_game *g)
{
    const int count = c->queue_count;
    for (int i = 0; i < count; i++) {
        const uint32_t tick = c->queue[c->queue_first].tick;
        const n2o_event e = c->queue[c->queue_first].e;
        c->queue_first = (c->queue_first + 1) % NET_QUEUE;
        c->queue_count--;
        if ((tick <= c->shown || at_once(&e)) && g->event_count < N2O_EVENTS_MAX)         /* what does not fit waits a step */
            happen(c, g, e);
        else
            keep_event(c, tick, &e);
    }
}

/* ---------------------------------------------------------------- a step */

static void send_input(n2o_net *net)
{
    net_client_side *c = &net->client;
    net_message message = { .type = NET_INPUT, .u.input = { .newest = c->input, .seen = c->newest } };
    net_input *in = &message.u.input;
    in->count = (uint8_t)(c->input < NET_INPUTS ? c->input : NET_INPUTS);
    for (int i = 0; i < in->count; i++)
        in->pad[i] = c->pad[(c->input - in->count + 1 + (uint32_t)i) % NET_PADS];
    net_say(net, &message, false);
}

/* As it will arrive: the same rounding on both sides. */
static void take_pad(n2o_net *net, n2o_menu *m, const n2o_pad *pad)
{
    net_client_side *c = &net->client;
    const net_pad p = { .held = (uint16_t)pad->held, .x = (int8_t)(n2o_clamp(pad->stick_x, -1.0f, 1.0f) * 127.0f),
                        .y = (int8_t)(n2o_clamp(pad->stick_y, -1.0f, 1.0f) * 127.0f) };
    const n2o_pad same[2] = { { .held = p.held, .stick_x = (float)p.x / 127.0f, .stick_y = (float)p.y / 127.0f } };
    n2o_input in[2];
    c->input++;
    c->pad[c->input % NET_PADS] = p;
    n2o_menu_input(m, same, false, in);
    c->flown[c->input % NET_PADS] = in[0];
}

void n2o_net_client_step(n2o_net *net, n2o_menu *m, n2o_game *g, const n2o_pad *pad)
{
    net_client_side *c = &net->client;
    const uint16_t both = N2O_PAD_SELECT | N2O_PAD_START;
    net->tick++;
    take_pad(net, m, pad);
    if (c->ready && !--c->ready)
        net_say(net, &(net_message){ .type = NET_READY, .u.ready.serial = c->level }, true);
    if (net->tick % NET_INTERVAL == 0)
        send_input(net);
    net_link_flush(&net->link);
    c->hold = (pad->held & both) == both ? c->hold + 1 : 0;
    if (c->hold > HOLD_TO_QUIT) {
        net_say(net, &(net_message){ .type = NET_BYE, .u.bye.reason = N2O_NET_LEFT }, true);
        net_client_over(net, m, g, N2O_NET_YOU_LEFT);
        return;
    }

    n2o_events_clear(g);
    clock_step(c);
    lead_step(net);
    net->stats.shown_tick = (int32_t)c->shown;
    net->stats.newest_tick = (int32_t)c->newest;
    net->stats.lead = c->lead / 16;
    net->stats.input = c->input;
    const net_image *b, *a = images_now(net, &b);
    if (!a)
        return;
    const int at = (int)(c->shown - a->tick), of = b ? (int)(b->tick - a->tick) : 1;
    n2o_menu told = *m;
    if (!c->loaded || a->serial != c->level) {          /* only its pages: the game here is another one */
        net_image_give(a, b, at, of, false, NULL, &told);
        pages_step(net, m, &told, a);
        return;
    }
    const int32_t light[2] = { g->dazzle[0], g->dazzle[1] };
    net_image_give(a, b, at, of, false, g, &told);
    pages_step(net, m, &told, a);
    for (int i = 0; i < 2; i++)
        g->dazzle[i] = g->dazzle[i] > light[i] ? g->dazzle[i] : light[i];
    const bool still = frozen(g) || a->stalled || !(flying(g) || (g->state == N2O_STATE_MENU && g->entry));
    if (!still) {
        g->clock++;
        tube_step(g);
    }
    own_ship(net, g, a, b, &told, still);
    others(c, g, a, b);
    if (!still) {
        own_lasers(c, g);
        for (int view = 0; view < 2; view++)
            n2o_camera_step(g, view);
    }
    events_step(c, g);
}

const n2o_menu *n2o_net_pages(const n2o_net *net, const n2o_menu *m)
{
    return n2o_net_client(net) && net->client.has_pages ? &net->client.pages : m;
}

/* ---------------------------------------------------------------- one screen of two */

int n2o_net_show(const n2o_net *net, const n2o_game *g, n2o_game *out)
{
    const int me = n2o_net_client(net) ? 1 : 0;
    memcpy(out, g, offsetof(n2o_game, events) + (size_t)g->event_count * sizeof g->events[0]);
    if (!g->split)
        return me;
    const int who = !g->tally[me].lives && g->tally[me ^ 1].lives ? me ^ 1 : me;
    out->split = 0;
    out->centre_y = 120;
    out->camera[0] = g->camera[who];
    out->camera[0].cut = (uint8_t)(g->camera[who].cut * 2 + who);
    out->dazzle[0] = g->dazzle[who];
    out->life_flash[0] = g->life_flash[who];
    /* Each half of the split picture had its own middle, 128 and 384; the whole one has 184. */
    out->player[who].screen_x = (int16_t)(g->player[who].screen_x - (who ? 384 : 128) + 184);
    out->player[who ^ 1].screen_x = 184;
    out->event_count = 0;
    for (int i = 0; i < g->event_count; i++) {
        const n2o_event *e = &g->events[i];
        const bool his = (e->kind == N2O_EV_POPUP || e->kind == N2O_EV_STRIPE) && e->who < 2 && e->who != who;
        if (!his)
            out->events[out->event_count++] = *e;
    }
    return who;
}
