/* The core's life cycle: start, one frame, end. A frame runs the game's steps that are due, 60 a second and never a
 * doubled one, then draws the moment between the last two (SPEC.md 4.2). */
#include "game/rules_local.h"
#include "game/view_local.h"
#include "n2o/audio.h"
#include "n2o/bench.h"
#include "n2o/game/menu.h"
#include "n2o/game/rules.h"
#include "n2o/game/sound.h"
#include "n2o/net.h"
#include "n2o/platform.h"
#include "n2o/prof.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STEP_SECONDS (1.0f / 60.0f)
#define STEP_NS 16666667u
#define MAX_CATCH_UP 5
#define PACK "n2o.pak"
#define SCRIPT_LINES 256
#define LOOK_WAIT 20                        /* steps without a change on the page of looks before the new one is loaded */
#define TOUR_SKIP 900                       /* steps of each stage of a tour that nobody sees: its opening is empty */
#define NET_LOG 600                         /* steps between two lines about the network */
#define FLY_SPEED 92                        /* units per step of the fly-through */

/* What a frame number of a script holds down until the next line. */
typedef struct { int step; uint32_t held; } script_line;

static struct {
    n2o_config config;
    void *pack_data;
    n2o_pack pack;
    n2o_data data;
    n2o_game before, now;
    n2o_menu menu;
    n2o_scene scene;
    bool has_menu;                          /* module 7 is linked in and set the buttons */
    bool playing, paused;
    bool fly;                               /* no game, only a tube to fly through: tests, and packs without the game */
    n2o_tube fly_tube;
    n2o_texture fly_texture[ART_TEXTURES];
    int32_t fly_z[2];
    int level_key, level_serial;            /* what the walls were built from */
    uint64_t last_step;
    float test_time;
    int frames, steps;
    uint32_t held;
    n2o_players players;
    n2o_look look, look_asked;              /* shown; chosen, since step look_since */
    int look_since;
    int stereo_depth;                       /* the menu's setting, as last given to the renderer */
    int wide_800;                           /* the menu's 800px switch as given to the renderer, -1 before the first */
    int aa_2x;                              /* the menu's 2x AA switch as given to the renderer, -1 before the first */
    int tour_stages, tour_left;             /* begun; steps still to show of this one */
    int bonus;                              /* a script starts in the bonus version of its level, flown by player 1 or 2 */
    script_line script[SCRIPT_LINES];
    int script_count;
    n2o_net *net;
    n2o_game seen_before, seen;             /* a network game as one player sees it: n2o_net_show */
    int net_steps, net_level;
    bool net_begun;
} app;

/* ---------------------------------------------------------------- scripts */

/* "cross+left", or a number as in platform.h. */
static uint32_t buttons_of(const char *text)
{
    static const struct { const char *name; uint32_t bit; } k_names[] = {
        { "select", N2O_PAD_SELECT }, { "start", N2O_PAD_START }, { "up", N2O_PAD_UP }, { "right", N2O_PAD_RIGHT }, { "down", N2O_PAD_DOWN },
        { "left", N2O_PAD_LEFT }, { "l2", N2O_PAD_L2 }, { "r2", N2O_PAD_R2 }, { "l1", N2O_PAD_L1 }, { "r1", N2O_PAD_R1 },
        { "triangle", N2O_PAD_TRIANGLE }, { "circle", N2O_PAD_CIRCLE }, { "cross", N2O_PAD_CROSS }, { "square", N2O_PAD_SQUARE } };
    if (*text >= '0' && *text <= '9')
        return (uint32_t)strtoul(text, NULL, 0);
    uint32_t held = 0;
    while (*text) {
        const size_t length = strcspn(text, "+");
        for (size_t i = 0; i < sizeof k_names / sizeof *k_names; i++)
            if (strlen(k_names[i].name) == length && !strncmp(text, k_names[i].name, length))
                held |= k_names[i].bit;
        text += length + (text[length] == '+');
    }
    return held;
}

/* Lines of "frame buttons": from that step on these are held, "-" for none. Also "fly", "players 0-2" and
 * "bonus 1-2". # starts a comment. */
static void read_script(const char *path)
{
    static char file[8192];                 /* opened here: plat_read_file only looks among the converted assets */
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) {
        if (path)
            plat_log("script %s not found", path);
        return;
    }
    const size_t size = fread(file, 1, sizeof file, f);
    fclose(f);
    for (size_t at = 0; at < size;) {
        char line[96], word[2][40] = { "", "" };
        size_t n = 0;
        for (; at < size && file[at] != '\n'; at++)
            if (n + 1 < sizeof line)
                line[n++] = file[at];
        at++;
        line[n] = 0;
        if (line[0] == '#' || sscanf(line, "%39s %39s", word[0], word[1]) < 1)
            continue;
        if (!strcmp(word[0], "fly"))
            app.fly = true;
        else if (!strcmp(word[0], "players"))
            app.players = (n2o_players)(strtol(word[1], NULL, 10) % 3);
        else if (!strcmp(word[0], "bonus"))
            app.bonus = (int)(strtol(word[1], NULL, 10) % 3);
        else if (app.script_count < SCRIPT_LINES)
            app.script[app.script_count++] = (script_line){ (int)strtol(word[0], NULL, 10), buttons_of(word[1]) };
    }
}

static uint32_t scripted(int step)
{
    uint32_t held = 0;
    for (int i = 0; i < app.script_count && app.script[i].step <= step; i++)
        held = app.script[i].held;
    return held;
}

/* ---------------------------------------------------------------- the fly-through */

static n2o_texture load_texture(int number)
{
    char name[24];
    snprintf(name, sizeof name, "tex/%03d", number);
    const n2o_pack_entry *e = n2o_pack_entry_of(&app.pack, name);
    void *blob = e ? malloc(e->size) : NULL;
    const n2o_texture texture = blob && plat_read_range(PACK, e->offset, blob, e->size) ? rd_texture_create(blob, e->size, true) : 0;
    free(blob);
    return texture;
}

static bool fly_level(int level)
{
    char name[24];
    uint32_t size = 0, walls_size = 0;
    snprintf(name, sizeof name, "walls/%02d", level);
    const n2o_image_ref *walls = n2o_pack_find(&app.pack, name, &walls_size);
    snprintf(name, sizeof name, "level/%02d", level);
    const uint8_t *data = n2o_pack_find(&app.pack, name, &size);
    if (!data || !walls || walls_size != N2O_TUBE_TILES * sizeof *walls) {
        plat_log("level %d is not in the pack", level);
        return false;
    }
    for (int i = 0; i < N2O_TUBE_TILES; i++)
        if (walls[i].texture < ART_TEXTURES && !app.fly_texture[walls[i].texture])
            app.fly_texture[walls[i].texture] = load_texture(walls[i].texture);
    if (!n2o_level_parse(&app.data.level, &app.data.tables, data, size, level, false, N2O_NORMAL) ||
        !n2o_tube_build_detail(&app.fly_tube, &app.data.level, walls, app.fly_texture, 2, NULL)) {
        plat_log("level %d did not build", level);
        return false;
    }
    plat_log("level %d: %d segments, %d ranges", level, app.data.level.segments, app.fly_tube.range_count);
    return true;
}

static void fly_step(void)
{
    const int32_t lap = app.data.level.segments * N2O_SEGMENT;
    app.fly_z[0] = app.fly_z[1];
    app.fly_z[1] += FLY_SPEED;
    if (app.fly_z[1] >= 2 * lap)            /* both together, so nothing is drawn between two laps */
        for (int i = 0; i < 2; i++)
            app.fly_z[i] -= lap;
}

static void fly_draw(float t)
{
    const float lap = (float)(app.data.level.segments * N2O_SEGMENT);
    float place = n2o_lerp((float)app.fly_z[0], (float)app.fly_z[1], t);
    place = (place >= lap ? place - lap : place) / (float)N2O_SEGMENT;
    const int segment = (int)place;
    const n2o_frame eye = n2o_level_frame(&app.data.level, segment, place - (float)segment);
    const n2o_tube_place at = { .origin = eye.pos };
    static n2o_view view;
    view = (n2o_view){ .view = n2o_mat_view(eye.right, eye.up, eye.fwd, n2o_v3(0.0f, 0.0f, 0.0f)), .tan_half_fov_y = 0.375f,
        .z_near = 32.0f, .z_far = 16384.0f, .fade_a = 1.0f, .fade_b = -7680.0f,
        .tube_fade = { 2140.0f / 4096.0f, -670.0f / 4096.0f, (130.0f - 660.0f) / 4096.0f, 220.0f / 4096.0f }, .tube_first = -1.0f, .convergence = 1536.0f };
    static const float black[3] = { 0.0f, 0.0f, 0.0f };
    const uint32_t n = n2o_tube_draws_at(&app.fly_tube, &at, segment, place - (float)segment, N2O_TUBE_VIEW, app.steps / 3 & 3, app.scene.world, N2O_SCENE_DRAWS);
    rd_frame_begin(black);
    rd_draw_3d(&view, app.scene.world, n);
    rd_frame_end();
}

/* ---------------------------------------------------------------- play */

static bool in_network(void) { return n2o_net_host(app.net) || n2o_net_client(app.net); }

/* The game as this screen shows it; `before` is what the last step left. */
static const n2o_game *seen(void)
{
    if (!in_network())
        return &app.now;
    n2o_net_show(app.net, &app.now, &app.seen);
    return &app.seen;
}

/* The tube in memory; when it is another one its walls are built, between two frames. */
static bool follow_level(void)
{
    const n2o_level *l = &app.data.level;
    const int key = l->segments ? l->number << 4 | (int)l->reversed << 2 | (int)l->difficulty : -1;
    if (key < 0 || (key == app.level_key && app.menu.level_serial == app.level_serial))
        return key >= 0;
    const bool same = key == app.level_key;     /* the same tube flown again */
    app.level_key = key;
    app.level_serial = app.menu.level_serial;
    app.before = app.now;
    n2o_view_reset();
    n2o_sound_reset();
    const n2o_game *shown = seen();
    if (in_network())
        app.seen_before = app.seen;
    return same || n2o_art_level(shown);
}

/* What the controller means while module 7 has not said so: FLOW.md section 5, the original's first set-up. */
static n2o_input default_input(const n2o_pad *pad, uint32_t before)
{
    static const uint32_t k_button[11] = { N2O_PAD_CROSS, N2O_PAD_CIRCLE, N2O_PAD_SQUARE, N2O_PAD_TRIANGLE, N2O_PAD_UP, N2O_PAD_R1,
                                           N2O_PAD_L1, N2O_PAD_L2, N2O_PAD_R2, N2O_PAD_LEFT, N2O_PAD_RIGHT };
    n2o_input in = { .steer = (int16_t)(pad->stick_x * 127.0f) };
    for (int i = 0; i < 11; i++) {
        if (pad->held & k_button[i])
            in.held |= (uint16_t)(1 << i);
        if (pad->held & ~before & k_button[i])
            in.pressed |= (uint16_t)(1 << i);
    }
    return in;
}

/* Without menus one level follows the other. */
static void go_on(uint32_t pressed)
{
    if (pressed & N2O_PAD_START) {
        app.paused = !app.paused;
        n2o_pause_set(&app.now, N2O_PAUSE_PAUSED, app.paused);
    }
    if ((app.now.pause_flags & N2O_PAUSE_HELP) != 0)        /* nobody shows the text */
        n2o_help_done(&app.now);
    switch (n2o_play_result(&app.now)) {
    case N2O_LEVEL_DONE: app.playing = n2o_play_next(&app.now, (app.now.stage + 1) % N2O_LEVELS, 0); break;
    case N2O_BONUS_DONE: app.playing = n2o_play_next(&app.now, app.now.stage, 0); break;
    case N2O_GAME_OVER: app.playing = n2o_play_start(&app.now, app.now.stage, app.players); break;
    default: break;
    }
}

/* What a step has left, seen, heard and felt. */
static bool perceive(void)
{
    const n2o_game *g = seen();
    n2o_view_events(g);
    n2o_sound_step(g, g->events, g->event_count);
    const int me = n2o_net_client(app.net) ? 1 : 0;
    plat_rumble(0, n2o_sound_rumble(me));
    plat_rumble(1, in_network() ? 0 : n2o_sound_rumble(1));
    return follow_level();
}

/* ---- a network game (n2o/net.h) */

/* Only in tests: a line of the log is a write to the 3DS's card. */
static void net_report(void)
{
    if (app.net_steps++ % NET_LOG || !app.config.net_pilot)
        return;
    const n2o_net_stats s = n2o_net_statistics(app.net);
    plat_log("net: round trip %d ms, sent %u, received %u bytes, states %u, lost %u, refused %u, starved %u, skipped %u, waited %u, corrected %u, cut %u, lead %d",
             s.round_trip, (unsigned)s.bytes_sent, (unsigned)s.bytes_received, (unsigned)s.states, (unsigned)s.states_lost, (unsigned)s.rejected, (unsigned)s.starved,
             (unsigned)s.skipped, (unsigned)s.stalled, (unsigned)s.corrections, (unsigned)s.cuts, (int)s.lead);
}

/* The settings press what a player would on the network page, once, and in a test they fly. False: the test is over. */
static bool net_test(n2o_pad *pad)
{
    n2o_net_menu *p = &app.menu.net;
    if (!app.config.net)
        return true;
    if (app.config.net_pilot && !in_network() && (app.net_steps || p->why != N2O_NET_FINE))
        return false;
    if (!app.net_begun && app.menu.page == N2O_PAGE_NET && app.menu.page_timer > 1) {
        app.net_begun = true;
        unsigned ip[4] = { 127, 0, 0, 1 };
        if (app.config.net_address && sscanf(app.config.net_address, "%3u.%3u.%3u.%3u", &ip[0], &ip[1], &ip[2], &ip[3]) == 4)
            for (int i = 0; i < 4; i++)
                p->address[i] = (uint8_t)ip[i];
        p->want = app.config.net == 1 ? N2O_NET_WANT_HOST : N2O_NET_WANT_JOIN;
        p->screen = app.config.net == 1 ? 1 : 4;
    }
    if (!in_network() || !app.config.net_pilot)
        return true;
    *pad = n2o_net_pilot(n2o_net_pages(app.net, &app.menu), &app.menu, &app.now, n2o_net_client(app.net) ? 1 : 0);
    if (n2o_net_host(app.net) && app.config.net_pilot == 2 && app.now.state == N2O_STATE_PLAY) {
        app.net_level = app.net_level ? app.net_level : app.now.stage + 1;
        if (app.net_level != app.now.stage + 1 && app.now.clock % 1000 == 999) {
            app.menu.net.leave = N2O_NET_LEAVE_OURS;
            n2o_menu_open(&app.menu, N2O_PAGE_TITLE);
        }
    }
    return true;
}

static void report_tally(const char *when)
{
    const n2o_game *g = &app.now;
    plat_log("net: %s: stage %d, kills %u, score %d %d, lives %d %d, coins %d %d", when, (int)g->stage + 1, (unsigned)g->kills, (int)g->tally[0].score, (int)g->tally[1].score,
             g->tally[0].lives, g->tally[1].lives, (int)g->tally[0].coins, (int)g->tally[1].coins);
}

/* The client's step: everything comes from the host but its own ship. */
static bool client_step(const n2o_pad *pad)
{
    const int stage = app.now.stage;
    n2o_net_client_step(app.net, &app.menu, &app.now, pad);
    if (app.now.stage != stage)
        report_tally("next");
    net_report();
    n2o_sound_listen(1);
    if (follow_level())
        perceive();
    else
        seen();
    return true;
}

/* False: the host has to wait, or this machine is a client; the step is done. */
static bool net_step(n2o_pad pads[2], bool *more)
{
    const bool was = in_network();
    *more = true;
    if (was)
        app.seen_before = app.seen;
    n2o_net_update(app.net, &app.menu, &app.now);
    if (was && !in_network()) {
        report_tally("over");
        n2o_sound_listen(0);
    }
    if (!net_test(&pads[0])) {
        *more = false;
        return false;
    }
    if (n2o_net_client(app.net)) {
        *more = client_step(&pads[0]);
        return false;
    }
    if (!n2o_net_host(app.net))
        return true;
    net_report();
    if (n2o_net_host_begin(app.net, &app.menu, &app.now, &pads[1]))
        return true;
    n2o_net_host_end(app.net, &app.menu, &app.now, false);
    seen();
    return false;
}

static bool play_step(const n2o_pad held_pads[2])
{
    n2o_pad pads[2] = { held_pads[0], held_pads[1] };
    n2o_input in[2] = { { 0 } };
    bool more;
    memcpy(&app.before, &app.now, offsetof(n2o_game, events));
    if (app.net && !net_step(pads, &more))
        return more;
    const uint32_t pressed = pads[0].held & ~app.held;
    if (app.has_menu) {
        n2o_menu_input(&app.menu, pads, n2o_menu_active(&app.menu), in);
        n2o_menu_step(&app.menu, &app.now, in);
        if (!n2o_menu_running(&app.menu))
            return false;
    } else {
        in[0] = default_input(&pads[0], app.held);
        in[1] = default_input(&pads[1], 0);
        go_on(pressed);
    }
    n2o_level_run_request(&app.now);
    const bool tube = follow_level();
    if (tube)
        n2o_step(&app.now, in);
    if (n2o_net_host(app.net))
        n2o_net_host_end(app.net, &app.menu, &app.now, true);
    return tube ? perceive() : app.has_menu;    /* a menu may stand without a tube */
}

/* ---- a tour of the stages, for measuring and to see that each can be drawn */

static void pilot_step(void)
{
    n2o_input in[2] = { { 0 } };
    memcpy(&app.before, &app.now, offsetof(n2o_game, events));
    if (n2o_play_result(&app.now) == 0)
        in[0].held = in[0].pressed = n2o_pilot(&app.now, 0);
    n2o_prof(N2O_PROF_OTHER);
    n2o_step(&app.now, in);
    n2o_prof(N2O_PROF_STEP);
    n2o_view_events(&app.now);
    n2o_prof(N2O_PROF_EVENTS);
}

static bool tour_step(void)
{
    if (!app.tour_left) {
        const int first = app.config.start_level > 0 ? app.config.start_level : 0, stage = first + app.tour_stages;
        if (stage >= N2O_LEVELS)
            return false;
        if (app.tour_stages++ && !(n2o_play_start(&app.now, stage, app.players) && follow_level()))
            return false;
        app.now.help_code = -1;
        for (int i = 0; i < TOUR_SKIP; i++)
            pilot_step();
        plat_log("tour: stage %d, result %d, %d alive, %d killed", stage + 1, (int)n2o_play_result(&app.now), (int)app.now.alive, (int)app.now.kills);
        app.tour_left = app.config.tour;
        app.last_step = plat_time_ns();
    }
    app.tour_left--;
    pilot_step();
    n2o_sound_step(&app.now, app.now.events, app.now.event_count);
    n2o_prof(N2O_PROF_SOUND);
    return true;
}

/* ---- the look the player chose */

static n2o_look chosen_look(void)
{
    const char *set = app.config.look;
    if (set && strlen(set) == 4)
        return (n2o_look){ set[0] == '1', set[1] == '1', set[2] == '1', set[3] == '1' };
    return app.has_menu ? (n2o_look){ app.menu.old_textures, app.menu.old_models, app.menu.old_walls, app.menu.old_motion } : (n2o_look){ 0 };
}

/* Between two frames. On its page the player may still be on the way to the choice he wants, and loading takes a moment. */
static void follow_look(void)
{
    const n2o_look now = chosen_look();
    if (memcmp(&now, &app.look_asked, sizeof now)) {
        app.look_asked = now;
        app.look_since = app.steps;
    }
    if (!memcmp(&now, &app.look, sizeof now) ||
        (app.has_menu && (app.menu.page == N2O_PAGE_LOOK || (app.menu.page == N2O_PAGE_PAUSED && app.menu.pause_menu == N2O_PAUSE_MENU_LOOK)) &&
         app.steps - app.look_since < LOOK_WAIT))
        return;
    const uint64_t begin = plat_time_ns();
    app.look = now;
    if (n2o_art_look(&now) && app.level_key >= 0)
        n2o_art_level(seen());
    plat_log("look: textures %d, models %d, walls %d, motion %d (1: the original's), %ld ms", now.textures, now.models, now.walls, now.motion,
             (long)((plat_time_ns() - begin) / 1000000u));
    app.last_step = plat_time_ns();             /* the game waited meanwhile */
}

static void play_draw(float t)
{
    n2o_scene *s = &app.scene;
    follow_look();
    t = app.look_asked.motion ? 1.0f : t;       /* one picture for each step: the original's motion */
    n2o_view_stereo(!app.has_menu || !app.menu.flat_3d);
    if (app.has_menu && app.menu.depth != app.stereo_depth) {
        app.stereo_depth = app.menu.depth;
        rd_stereo_depth((float)app.stereo_depth / 5.0f);
    }
    if (app.has_menu) {
        const int wide = app.menu.wide_800 && plat_has_wide_mode();
        if (wide != app.wide_800) {
            app.wide_800 = wide;
            rd_wide_mode(wide != 0);
        }
        const int aa = app.menu.aa_2x && plat_has_aa_2x();
        if (aa != app.aa_2x) {
            app.aa_2x = aa;
            rd_aa_2x(aa != 0);
        }
    }
    n2o_scene_clear(s);
    rd_frame_begin(s->clear);
    const n2o_game *now = in_network() ? &app.seen : &app.now, *before = in_network() ? &app.seen_before : &app.before;
    if (app.level_key >= 0 && (!app.has_menu || n2o_menu_world(now))) {
        for (int view = 0; view < (now->split ? 2 : 1); view++)
            n2o_view_build(before, now, t, view, s);
        n2o_hud_build(now, s);
    }
    if (app.has_menu)
        n2o_menu_build(n2o_net_pages(app.net, &app.menu), s);
    n2o_prof(N2O_PROF_HUD);
    n2o_scene_flush(s);
    n2o_scene_draw(s);
    n2o_prof(N2O_PROF_FLUSH);
    rd_frame_end();
    n2o_prof(N2O_PROF_RECORD);
}

static void set_lods(void)
{
    int width, height;
    rd_size(&width, &height);
    n2o_lods lods = n2o_lod_default(height <= 240);
    if (app.config.lod && !n2o_lod_parse(app.config.lod, &lods))
        plat_log("lod: \"%s\" is not understood", app.config.lod);
    n2o_lod_set(&lods);
}

static bool start_play(int stage)
{
    n2o_game_init(&app.now, &app.data, 0x3D1);
    n2o_menu_init(&app.menu, &app.pack);        /* before the art: the save knows the look */
    app.has_menu = app.menu.buttons[0][0] != 0;
    app.look = app.look_asked = chosen_look();
    set_lods();
    n2o_art_look(&app.look);
    if (!n2o_art_load(&app.pack))
        return false;
    if (app.config.bench)
        return n2o_bench_start(&app.now, app.config.bench > 1 ? app.config.bench : 0);
    n2o_sound_options(&app.menu);
    app.net = app.has_menu ? n2o_net_new(&app.pack, app.config.net_local != 0, (uint16_t)app.config.net_port) : NULL;
    if (app.has_menu && (stage < 0 || app.config.net)) {
        app.menu.start_stage = (int16_t)(app.config.net && stage > 0 ? stage : app.menu.start_stage);
        n2o_menu_open(&app.menu, app.config.net ? N2O_PAGE_NET : N2O_PAGE_TITLE);
        return true;
    }
    app.menu.page = N2O_PAGE_NONE;
    app.now.help_code = -1;                 /* no lessons in a level started by hand */
    app.playing = n2o_play_start(&app.now, stage < 0 ? 0 : stage, app.players);
    if (app.playing && app.bonus)
        app.playing = n2o_play_next(&app.now, app.now.stage, app.bonus);
    return app.playing && follow_level();
}

/* ---------------------------------------------------------------- calls of the targets */

bool n2o_app_init(const n2o_config *config)
{
    memset(&app, 0, sizeof app);
    app.config = *config;
    n2o_walls_by_cpu = config->cpu_walls;
    app.level_key = app.stereo_depth = app.wide_800 = app.aa_2x = -1;
    app.pack_data = n2o_pack_load(&app.pack, PACK);
    if (!app.pack_data) {
        plat_log("n2o.pak is missing or invalid: run tools/assets/n2o_convert.py");
        return false;
    }
    read_script(config->script_path);
    if (!n2o_data_init(&app.data, &app.pack)) {
        plat_log("n2o.pak has no game tables: only flying through its tubes");
        app.fly = true;
    }
    if (!rd_init())
        return false;
    if (!au_init(&app.pack))
        plat_log("audio unavailable; running silent");
    const int stage = config->start_level < 30 ? config->start_level : 0;
    if (!(app.fly ? fly_level(stage < 0 ? 0 : stage) : start_play(stage)))
        return false;
    if (!app.has_menu || app.config.bench)
        au_music_play(0, true);
    app.last_step = plat_time_ns();
    return true;
}

static int run_steps(void)
{
    if (app.config.fixed_dt > 0.0f) {
        int steps = 0;
        for (app.test_time += app.config.fixed_dt; app.test_time >= STEP_SECONDS - 1e-5f; steps++)
            app.test_time -= STEP_SECONDS;
        return steps;
    }
    const uint64_t now = plat_time_ns();
    int steps = 0;
    while (now - app.last_step >= STEP_NS && steps < MAX_CATCH_UP) {
        app.last_step += STEP_NS;
        steps++;
    }
    if (now - app.last_step >= STEP_NS)          /* do not bank a fast-forward */
        app.last_step = now;
    return steps;
}

static void report(void)
{
    uint32_t most = 0;
    for (uint32_t i = 0; i < app.scene.world_count[0] + app.scene.world_count[1]; i++)
        most += app.scene.world[i].index_count;
    plat_log("done: %d frames, %d steps, %u + %u draws, %u indices, %u vertices made", app.frames, app.steps,
             (unsigned)(app.scene.world_count[0] + app.scene.world_count[1]), (unsigned)app.scene.flat_count, (unsigned)most, (unsigned)n2o_shapes_sent());
}

bool n2o_app_frame(const n2o_pad pads[2])
{
    if (app.config.bench) {
        const bool more = n2o_bench_frame();
        const bool last = app.config.max_frames && ++app.frames >= app.config.max_frames;
        if (last && app.config.capture_path && !rd_capture(app.config.capture_path))
            plat_log("capture to %s failed", app.config.capture_path);
        return more && !last;
    }
    for (int steps = run_steps(); steps > 0; steps--, app.steps++) {
        n2o_pad pad[2] = { pads[0], pads[1] };
        if (app.script_count)
            pad[0].held |= scripted(app.steps);
        if (app.fly)
            fly_step();
        else if (!(app.config.tour ? tour_step() : play_step(pad)))
            return false;
        app.held = pad[0].held;
    }
    const float t = n2o_clamp(app.config.fixed_dt > 0.0f ? app.test_time / STEP_SECONDS : (float)(plat_time_ns() - app.last_step) / (float)STEP_NS, 0.0f, 1.0f);
    if (app.fly)
        fly_draw(t);
    else
        play_draw(t);
    app.frames++;
    if (app.config.max_frames && app.frames >= app.config.max_frames) {
        if (app.config.capture_path && !rd_capture(app.config.capture_path))
            plat_log("capture to %s failed", app.config.capture_path);
        report();
        return false;
    }
    return true;
}

void n2o_app_shutdown(void)
{
    n2o_net_free(app.net);
    au_shutdown();
    n2o_tube_free(&app.fly_tube);
    n2o_art_free();
    rd_shutdown();
    free(app.pack_data);
}
