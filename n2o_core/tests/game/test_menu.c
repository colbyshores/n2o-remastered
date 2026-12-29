/* Module 7: the pages against the original's (gen_menu.py), then every page driven with a controller, the save, the
 * layout and the sound of every event. */
#include "diff.h"
#include "../../src/game/json.h"
#include "../../src/game/menu_local.h"
#include "../../src/game/view_local.h"

#include "n2o/audio.h"
#include "n2o/game/camera.h"
#include "n2o/game/rules.h"
#include "n2o/game/sound.h"

#include <stdlib.h>
#include <string.h>

static n2o_game game;
static n2o_menu menu;
static n2o_scene scene;
static n2o_pack pack;                       /* only the words */

/* ---------------------------------------------------------------- the other side of the seams */

enum { FILE_ROOM = 16384, FILES = 6 };
static struct { char name[32]; uint8_t data[FILE_ROOM]; size_t size; } files[FILES];
static int saves;

static int file_of(const char *name)
{
    for (int i = 0; i < FILES; i++)
        if (files[i].size && !strcmp(files[i].name, name))
            return i;
    return -1;
}

bool plat_save_write(const char *name, const void *data, size_t size)
{
    int i = file_of(name);
    for (int k = 0; i < 0 && k < FILES; k++)
        if (!files[k].size)
            i = k;
    CHECK(i >= 0 && size > 0 && size <= FILE_ROOM);
    snprintf(files[i].name, sizeof files[i].name, "%s", name);
    memcpy(files[i].data, data, size);
    files[i].size = size;
    saves++;
    return true;
}

/* That a file has this in it. */
static bool has(const char *file, const char *text)
{
    const int f = file_of(file);
    char all[FILE_ROOM + 1];
    if (f < 0)
        return false;
    memcpy(all, files[f].data, files[f].size);
    all[files[f].size] = '\0';
    return strstr(all, text) != NULL;
}

void plat_log(const char *format, ...) { (void)format; }        /* damaged saves are talked about hundreds of times */

void *plat_save_load(const char *name, size_t *size)
{
    const int i = file_of(name);
    void *data = i < 0 ? NULL : malloc(files[i].size);
    *size = 0;
    if (data)
        memcpy(data, files[i].data, *size = files[i].size);
    return data;
}

/* As both targets do it: the size must be exact. */
bool plat_save_read(const char *name, void *data, size_t size)
{
    const int i = file_of(name);
    if (i < 0 || files[i].size != size)
        return false;
    memcpy(data, files[i].data, size);
    return true;
}

static n2o_vertex sent[N2O_MAX_DYNAMIC_VERTICES];
static uint32_t sent_count, sent_first;     /* the last mesh is the flat list */
n2o_mesh rd_mesh_dynamic(const n2o_vertex *v, uint32_t nv, const uint16_t *i, uint32_t ni)
{
    (void)i;
    CHECK(nv % 4 == 0 && ni == nv / 4 * 6 && sent_count + nv <= N2O_MAX_DYNAMIC_VERTICES);
    sent_first = sent_count;
    memcpy(&sent[sent_count], v, nv * sizeof *v);
    sent_count += nv;
    return 1;
}

static struct { int plays, updates, stops, last_sfx, music, music_calls; bool loop; float volume, pan, pitch, music_volume; } audio;
static n2o_voice voices;
static bool good_values(float volume, float pan, float pitch)
{
    return volume >= 0.0f && volume <= 1.0f && pan >= -1.0f && pan <= 1.0f && pitch >= 0.0f && pitch < 16.0f;
}
n2o_voice au_play(int sfx, float volume, float pan, float pitch)
{
    CHECK(sfx >= 0 && sfx < 71 && good_values(volume, pan, pitch));
    audio.plays++;
    audio.last_sfx = sfx;
    audio.volume = volume;
    audio.pan = pan;
    audio.pitch = pitch;
    return ++voices;
}
void au_update(n2o_voice voice, float volume, float pan, float pitch)
{
    CHECK(voice && good_values(volume, pan, pitch));
    audio.updates++;
}
void au_stop(n2o_voice voice) { audio.stops += voice != 0; }
void au_music_play(int track, bool loop)
{
    CHECK(track >= 0 && track < 10);
    audio.music = track;
    audio.loop = loop;
    audio.music_calls++;
}
void au_music_volume(float volume) { audio.music_volume = volume; }
static int music_missing;                       /* a bit for each track */
uint32_t au_music_bytes(int track) { return music_missing >> track & 1 ? 0 : 96 + 32000 / 14 * 8; }     /* a second of music */

/* ---------------------------------------------------------------- against the original */

static void wheel(void)
{
    int count, wrong = 0;
    const int32_t *r = n2o_diff_rows("menu_wheel", 4, &count);
    memset(&menu, 0, sizeof menu);
    menu.wheel_last = -1;
    for (int i = 0; i < count; i++, r += 4) {
        n2o_wheel_step(&menu, 0, 8, r[0] == N2O_PAD_UP, r[0] == N2O_PAD_DOWN);
        wrong += menu.wheel[0] != r[1] || menu.wheel_move != r[2];
    }
    CHECK(count > 500 && !wrong);
    printf("ok    menu wheel      %d steps, %d differ\n", count, wrong);
}

static void fades(void)
{
    int count, wrong = 0;
    const int32_t *r = n2o_diff_rows("menu_fades", 2, &count);
    static const n2o_input none[2];
    memset(&menu, 0, sizeof menu);
    n2o_game_init(&game, NULL, 1);
    menu.page = N2O_PAGE_CREDITS;
    n2o_menu_go(&menu, N2O_PAGE_HIGH_SCORES, 0);
    for (int i = 0; i < count; i++, r += 2) {
        n2o_menu_step(&menu, &game, none);
        wrong += menu.page != r[0] || menu.fade != r[1];
    }
    CHECK(count == 60 && !wrong);
    printf("ok    menu fades      %d steps, %d differ\n", count, wrong);
}

static menu_keys key(uint16_t pressed) { return (menu_keys){ { pressed, 0 }, { pressed, 0 } }; }

static void exchange(void)
{
    int count, cases = 0, wrong = 0;
    const int32_t *r = n2o_diff_rows("menu_exchange", 6, &count);
    int firewalls = 0, coins = 0;
    int32_t score = 0;
    for (int i = 0; i < count; i++, r += 6) {
        if (r[0] < 0) {
            memset(&menu, 0, sizeof menu);
            coins = menu.coins[0] = r[1];
            menu.skip_bonus[0] = r[2];
            menu.kill_bonus[0] = r[3];
            menu.buy[0] = (uint16_t)(r[4] | 0x400);
            firewalls = 0;
            score = 0;
            cases++;
            continue;
        }
        const menu_pay pay = n2o_bonus_count(&menu, 0);
        firewalls += pay.firewalls;
        coins += pay.coins;
        score += pay.score;
        wrong += (menu.buy[0] & 0x1FF) != r[0] || coins != r[1] || menu.coins[0] != r[1] || menu.skip_bonus[0] != r[2] ||
                 menu.kill_bonus[0] != r[3] || firewalls != r[4] || score != r[5];
        if (i + 1 == count || r[6] < 0)
            CHECK(menu.buy[0] & 0x800);     /* done in the same step */
    }
    CHECK(cases == 24 && !wrong);
    printf("ok    menu exchange   %d levels, %d steps, %d differ\n", cases, count - cases, wrong);
}

static void scores(void)
{
    static const int32_t k_first[8] = { 10000, 7000, 6000, 5000, 4000, 3000, 2000, 1000 };
    int count, wrong = 0;
    const int32_t *r = n2o_diff_rows("menu_scores", 10, &count);
    memset(&menu, 0, sizeof menu);
    for (int i = 0; i < 8; i++)
        menu.scores[i].score = k_first[i];
    for (int i = 0; i < count; i++, r += 10) {
        wrong += n2o_score_insert(&menu, r[0]) != r[1];
        for (int k = 0; k < 8; k++)
            wrong += menu.scores[k].score != r[2 + k];
    }
    CHECK(count == 60 && !wrong);
    r = n2o_diff_rows("menu_ranks", 2, &count);
    for (int i = 0; i < count; i++, r += 2)
        CHECK(n2o_score_rank(r[0]) == r[1]);
    r = n2o_diff_rows("menu_kills", 22, &count);
    for (int i = 0; i < count; i++, r += 22) {
        uint8_t kills[21][2];
        for (int k = 0; k < 21; k++) {
            kills[k][0] = (uint8_t)r[k];
            kills[k][1] = (uint8_t)(r[k] >> 8);
        }
        CHECK(n2o_kill_bonus((const uint8_t (*)[2])kills) == r[21]);
    }
    printf("ok    menu scores     60 scores, %d differ; ranks and kill bonus\n", wrong);
}

static void names(void)
{
    static const struct { int32_t pad; uint16_t key; } k_key[5] = {
        { N2O_PAD_UP, KEY_UP }, { N2O_PAD_DOWN, KEY_DOWN }, { N2O_PAD_LEFT, KEY_LEFT }, { N2O_PAD_RIGHT, KEY_RIGHT }, { N2O_PAD_CROSS, KEY_YES } };
    int count, wrong = 0;
    const int32_t *r = n2o_diff_rows("menu_names", 6, &count);
    for (int i = 0; i < count; i++, r += 6) {
        if (r[0]) {
            memset(&menu, 0, sizeof menu);
            menu.score_entry = 1;
            menu.name_rank[0] = 2;
        }
        menu.page = N2O_PAGE_NAME;
        menu.score_entry = 1;
        menu_keys k = key(0);
        for (int b = 0; b < 5; b++)
            if (r[1] == k_key[b].pad)
                k = key(k_key[b].key);
        n2o_page_step(&menu, &game, N2O_PAGE_NAME, &k);
        uint32_t name = 0;
        for (int c = 0; c < 4; c++)
            name |= (uint32_t)(uint8_t)menu.scores[1].name[c] << 8 * c;
        wrong += menu.name_at[0] != r[2] || menu.name_length[0] != r[3] || name != (uint32_t)r[4] || (menu.page == N2O_PAGE_FADE_OUT) != r[5];
    }
    CHECK(count == 500 && !wrong);
    printf("ok    menu names      %d keys, %d differ\n", count, wrong);
}

static void placed_sounds(void)
{
    int count, wrong = 0;
    const int32_t *r = n2o_diff_rows("menu_sounds", 8, &count);
    for (int i = 0; i < count; i++, r += 8) {
        int32_t ahead = r[3] - r[2];
        ahead = ahead < -256 * 256 ? ahead + 256 * 512 : ahead;
        int level = n2o_sound_near(ahead, r[0] == 1);
        level = r[5] ? level >> 1 : level;
        sound_level s = r[0] == 3 ? n2o_sound_sides(528 * 32, 184 - r[4], r[1], r[1]) : n2o_sound_sides(level, 184 - r[4], r[1], r[1]);
        if (r[0] == 2)
            s.left = s.right = level * r[1] >> 5;
        wrong += s.left != r[6] || s.right != r[7];
    }
    CHECK(count == 400 && !wrong);
    printf("ok    menu sounds     %d placed sounds, %d differ\n", count, wrong);
}

/* ---------------------------------------------------------------- a controller */

static uint8_t level_serial;

static void frame(uint32_t held0, uint32_t held1)
{
    const n2o_pad pads[2] = { { held0, 0.0f, 0.0f }, { held1, 0.0f, 0.0f } };
    n2o_input in[2];
    n2o_menu_input(&menu, pads, n2o_menu_active(&menu), in);
    n2o_menu_step(&menu, &game, in);
    if (menu.level_serial != level_serial) {
        level_serial = menu.level_serial;
        n2o_sound_reset();
    }
    n2o_step(&game, in);
    n2o_sound_step(&game, game.events, game.event_count);
}

static void idle(int steps)
{
    while (steps-- > 0)
        frame(0, 0);
}

static void press_by(int who, uint32_t button)
{
    frame(who ? 0 : button, who ? button : 0);
    frame(who ? 0 : button, who ? button : 0);
    idle(60);                               /* a fade takes 52 */
}
static void press(uint32_t button) { press_by(0, button); }

/* Pushes the wheel to a line, as a player does. */
static void wheel_to(int which, int lines, int line)
{
    for (int tries = 0; tries < 20 && n2o_wheel_line(&menu, which, lines) != line; tries++) {
        frame(N2O_PAD_DOWN, 0);
        idle(80);
    }
    CHECK(n2o_wheel_line(&menu, which, lines) == line);
}

#define ON(p) do { if (menu.page != (p)) { printf("FAILED %s:%d on page %02X, not %s\n", __FILE__, __LINE__, menu.page, #p); n2o_failures++; } } while (0)

/* ---------------------------------------------------------------- the picture */

static int looked;

static int screen_wide = 400;
void rd_size(int *width, int *height) { *width = screen_wide; *height = 240; }

/* Everything but the backdrop and the white must lie on the screen, be it 320 or 400 wide. What slides in and out while pages
 * change may pass its sides. */
static void look_at(const char *where, int wide)
{
    screen_wide = wide;
    sent_count = sent_first = 0;
    n2o_scene_clear(&scene);
    n2o_menu_build(&menu, &scene);
    const uint32_t before = sent_count;
    n2o_scene_flush(&scene);
    CHECK(scene.flat_count < N2O_SCENE_FLAT && sent_count < N2O_MAX_DYNAMIC_VERTICES);
    const bool slides = menu.page == N2O_PAGE_FADE_IN || menu.page == N2O_PAGE_FADE_OUT;
    const float side = (float)(wide - 320) * 0.5f;
    for (uint32_t i = before; i < sent_count; i++) {
        const float x = sent[i].pos[0], y = sent[i].pos[1];
        const bool white = x < -199.0f || x > 519.0f;
        if (!white && !(((x >= -side && x <= 320.0f + side) || slides) && y >= 0.0f && y <= 240.0f)) {
            printf("FAILED %s, %d wide: something at %d, %d\n", where, wide, (int)floorf(x), (int)floorf(y));
            n2o_failures++;
            return;
        }
    }
    if (sent_count <= before && menu.page != N2O_PAGE_NONE && menu.page != N2O_PAGE_PAUSED && menu.page != N2O_PAGE_CREDITS) {      /* "Paused" blinks, the credits come from below */
        printf("FAILED %s, %d wide: page %02X shows nothing\n", where, wide, menu.page);
        n2o_failures++;
    }
}
static void look(const char *where)
{
    looked++;
    look_at(where, 320);
    look_at(where, 400);
}

/* ---------------------------------------------------------------- every page */

static void fresh(void)
{
    memset(files, 0, sizeof files);
    n2o_game_init(&game, n2o_diff_available() ? n2o_diff_data() : NULL, 77);
    n2o_menu_init(&menu, &pack);
    level_serial = 0;
    n2o_menu_open(&menu, N2O_PAGE_TITLE);
    n2o_sound_options(&menu);
    idle(30);
}

static void to_main(void)
{
    fresh();
    ON(N2O_PAGE_TITLE);
    idle(20);
    look("title");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_MAIN);
}

static void option_page(int line, n2o_page page, const char *name)
{
    wheel_to(1, 8, line);
    press(N2O_PAD_CROSS);
    ON(page);
    look(name);
    press(N2O_PAD_CIRCLE);                  /* help over it, if it has some */
    look(name);
    if (menu.message)
        press(N2O_PAD_CROSS);
    CHECK(!menu.message);
}

/* The page of looks, opened from the port options. */
static void looks(void)
{
    ON(N2O_PAGE_LOOK);
#define LOOKS(t, m, w, s) (menu.old_textures == (t) && menu.old_models == (m) && menu.old_walls == (w) && menu.old_motion == (s))
    look("look, new");                      /* no pack of pictures here: two rows say that their set is missing */
    CHECK(n2o_look_missing() == (N2O_LOOK_NO_OLD_TEXTURES | N2O_LOOK_NO_DETAILED_MODELS) && LOOKS(0, 0, 0, 0));
    press(N2O_PAD_RIGHT);
    CHECK(LOOKS(1, 1, 1, 1));
    look("look, original");
    press(N2O_PAD_RIGHT);
    CHECK(LOOKS(0, 0, 0, 0));
    for (int row = 1; row < 5; row++) {     /* each row alone, and back */
        press(N2O_PAD_DOWN);
        CHECK(menu.row == row);
        press(N2O_PAD_LEFT);
        CHECK(LOOKS(row == 1, row == 2, row == 3, row == 4));
        look("look, custom");
        press(N2O_PAD_RIGHT);
        CHECK(LOOKS(0, 0, 0, 0));
    }
    press(N2O_PAD_LEFT);
    press(N2O_PAD_DOWN);
    CHECK(menu.row == 0 && LOOKS(0, 0, 0, 1));
    press(N2O_PAD_LEFT);                    /* from a mixture to the new look first */
    CHECK(LOOKS(0, 0, 0, 0));
    press(N2O_PAD_LEFT);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_RIGHT);
    CHECK(LOOKS(0, 1, 1, 1));
    const int written = saves;
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_PORT);
    CHECK(saves > written);
    static n2o_menu back;
    n2o_menu_init(&back, &pack);
    CHECK(!back.old_textures && back.old_models && back.old_walls && back.old_motion);
    menu.old_models = menu.old_walls = menu.old_motion = 0;
#undef LOOKS
}

/* Every switch alone, all off at once, and what of them is kept. The ship that was found stays without its cheat. */
static void cheat_page(void)
{
    enum { SWITCHES = 8 };
    const uint8_t *const at[SWITCHES] = { &menu.options.cheat_lives, &menu.options.cheat_weapons, &menu.options.cheat_firewalls, &menu.options.cheat_no_reset,
                                          &menu.options.cheat_levels, &menu.options.cheat_bonus, &menu.options.cheat_water, &menu.cheat_ship };
    static n2o_menu back;
    option_page(6, N2O_PAGE_CHEATS, "cheats");
    for (int row = 0; row < SWITCHES; row++) {
        CHECK(menu.row == row);
        for (int i = 0; i < SWITCHES; i++)
            CHECK(*at[i] == (i < row));     /* off at first, and only the one that is meant changes */
        press(N2O_PAD_RIGHT);
        CHECK(*at[row] == 1);
        press(N2O_PAD_LEFT);
        CHECK(*at[row] == 0);
        press(N2O_PAD_LEFT);
        look("cheats");
        press(N2O_PAD_DOWN);
    }
    CHECK(menu.ship_count == 5 && !menu.fifth_found);
    menu.ship[0] = 4;
    menu.start_stage = 20;
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);
    CHECK(has("settings.json", "\"infinite_lives\": true") && has("saves.json", "\"fifth_ship\": false"));
    n2o_menu_init(&back, &pack);
    CHECK(back.options.cheat_lives && back.options.cheat_weapons && back.options.cheat_firewalls && back.options.cheat_no_reset && back.options.cheat_levels &&
          back.options.cheat_bonus && back.options.cheat_water && back.cheat_ship && back.ship_count == 5 && back.ship[0] == 4 && !back.fifth_found);
    option_page(6, N2O_PAGE_CHEATS, "cheats");
    press(N2O_PAD_UP);
    CHECK(menu.row == SWITCHES);
    look("cheats, off");
    press(N2O_PAD_RIGHT);
    CHECK(*at[0] == 1);
    press(N2O_PAD_CROSS);
    for (int i = 0; i < SWITCHES; i++)
        CHECK(!*at[i]);
    CHECK(menu.ship_count == 4 && menu.ship[0] == 0 && menu.start_stage == 0);
    menu.fifth_found = 1;
    press(N2O_PAD_UP);                      /* on and off again: what was found stays */
    press(N2O_PAD_RIGHT);
    press(N2O_PAD_RIGHT);
    CHECK(!menu.cheat_ship && menu.ship_count == 5);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);
    n2o_menu_init(&back, &pack);
    CHECK(back.ship_count == 5 && back.fifth_found && !back.cheat_ship && !back.options.cheat_lives);
}

static void option_pages(void)
{
    to_main();
    look("main menu");
    press(N2O_PAD_CIRCLE);
    CHECK(menu.message == 7);
    look("main menu, help");
    press(N2O_PAD_CIRCLE);
    CHECK(!menu.message);
    ON(N2O_PAGE_MAIN);
    wheel_to(0, 8, 5);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_OPTIONS);
    look("options");

    option_page(1, N2O_PAGE_SOUND, "sound");
    const int before = menu.effect_volume;
    press(N2O_PAD_DOWN);
    for (int i = 0; i < 40; i++)
        frame(N2O_PAD_LEFT, 0);             /* held: it repeats */
    CHECK(menu.effect_volume < before - 5);
    for (int i = 0; i < 5; i++) {
        press(N2O_PAD_DOWN);
        press(N2O_PAD_RIGHT);
        look("sound");
    }
    const int written = saves;
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);
    CHECK(saves > written);

    option_page(2, N2O_PAGE_FEATURES, "features");
    for (int i = 0; i < 4; i++) {
        press(N2O_PAD_RIGHT);
        look("features");
        press(N2O_PAD_DOWN);
    }
    CHECK(menu.options.lens == 1 && menu.options.roll_locked == 1 && menu.options.random_eggs == 1 && menu.options.selectable == 1);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);

    cheat_page();
    option_page(5, N2O_PAGE_PORT, "port options");
    press(N2O_PAD_DOWN);
    press(N2O_PAD_DOWN);
    CHECK(!menu.flat_3d);
    press(N2O_PAD_RIGHT);
    CHECK(menu.flat_3d);
    press(N2O_PAD_DOWN);
    CHECK(menu.depth == 10 && menu.music_volume == 31);
    press(N2O_PAD_LEFT);
    CHECK(menu.depth == 9);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_RIGHT);
    CHECK(!menu.rumble);
    press(N2O_PAD_DOWN);
    for (int i = 1; i <= N2O_SIGNS_COUNT; i++) {        /* each set of signs, and round to the controller's own */
        press(N2O_PAD_RIGHT);
        CHECK(menu.signs == i % N2O_SIGNS_COUNT && n2o_signs_shown(&menu) != N2O_SIGNS_AUTO);
        look("port options, signs");
    }
    look("port options");
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    looks();
    for (int i = 0; i < 7; i++)
        press(N2O_PAD_DOWN);
    CHECK(n2o_menu_running(&menu));
    press(N2O_PAD_CROSS);
    CHECK(!n2o_menu_running(&menu));
    press(N2O_PAD_TRIANGLE);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_TITLE);
}

/* The 800px row: no row where the screen cannot do it, a switch where it can, and kept in the save. */
static void wide_row(void)
{
    static n2o_menu back;
    n2o_test_wide = false;
    to_main();
    wheel_to(0, 8, 5);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_OPTIONS);
    option_page(5, N2O_PAGE_PORT, "port options");
    CHECK(!menu.wide_800);
    for (int i = 0; i < 4; i++)
        press(N2O_PAD_DOWN);                  /* past the depth: the next row is the rumble's, there is no 800px row */
    press(N2O_PAD_RIGHT);
    CHECK(!menu.rumble && !menu.wide_800);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);

    n2o_test_wide = true;
    option_page(5, N2O_PAGE_PORT, "port options, 800px");
    for (int i = 0; i < 4; i++)
        press(N2O_PAD_DOWN);                  /* the row after the depth is the 800px one now */
    CHECK(!menu.wide_800);
    const int plays = audio.plays;
    press(N2O_PAD_RIGHT);
    CHECK(menu.wide_800 && audio.plays > plays);
    press(N2O_PAD_LEFT);
    CHECK(!menu.wide_800);
    press(N2O_PAD_RIGHT);
    CHECK(menu.wide_800);
    const int written = saves;
    press(N2O_PAD_TRIANGLE);                  /* leaving keeps it */
    ON(N2O_PAGE_OPTIONS);
    CHECK(saves > written && has("settings.json", "\"wide_800\": true"));
    n2o_menu_init(&back, &pack);
    CHECK(back.wide_800 == 1 && back.rumble == 0);
    n2o_test_wide = false;
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_TITLE);
}

/* The 2x AA row: no row where the target has no display-transfer supersampling, a switch where it has,
 * its own row after the 800px one when both are there, and kept in the save. */
static void aa_row(void)
{
    static n2o_menu back;
    n2o_test_aa = false;
    to_main();
    wheel_to(0, 8, 5);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_OPTIONS);
    option_page(5, N2O_PAGE_PORT, "port options");
    CHECK(!menu.aa_2x);
    for (int i = 0; i < 4; i++)
        press(N2O_PAD_DOWN);                  /* past the depth: the next row is the rumble's, there is no 2x AA row */
    press(N2O_PAD_RIGHT);
    CHECK(!menu.rumble && !menu.aa_2x);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);

    n2o_test_aa = true;
    option_page(5, N2O_PAGE_PORT, "port options, 2x AA");
    for (int i = 0; i < 4; i++)
        press(N2O_PAD_DOWN);                  /* the row after the depth is the 2x AA one now */
    CHECK(!menu.aa_2x);
    const int plays = audio.plays;
    press(N2O_PAD_RIGHT);
    CHECK(menu.aa_2x && audio.plays > plays);
    press(N2O_PAD_LEFT);
    CHECK(!menu.aa_2x);
    press(N2O_PAD_RIGHT);
    CHECK(menu.aa_2x);
    const int written = saves;
    press(N2O_PAD_TRIANGLE);                  /* leaving keeps it */
    ON(N2O_PAGE_OPTIONS);
    CHECK(saves > written && has("settings.json", "\"aa_2x\": true"));
    n2o_menu_init(&back, &pack);
    CHECK(back.aa_2x == 1 && back.wide_800 == 0);

    /* Both rows at once: the 2x AA row follows the 800px one, and the two switches keep each other alone. */
    n2o_test_wide = true;
    option_page(5, N2O_PAGE_PORT, "port options, 800px and 2x AA");
    for (int i = 0; i < 4; i++)
        press(N2O_PAD_DOWN);                  /* the 800px row, with the AA row below it */
    CHECK(menu.aa_2x && !menu.wide_800);     /* the AA switch kept its value */
    press(N2O_PAD_RIGHT);
    CHECK(menu.aa_2x && menu.wide_800);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_LEFT);
    CHECK(menu.aa_2x == 0 && menu.wide_800); /* the row below the 800px one is the AA one */
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);
    n2o_menu_init(&back, &pack);
    CHECK(back.aa_2x == 0 && back.wide_800 == 1);         /* both kept, each on its own line */
    n2o_test_wide = false;
    n2o_test_aa = false;
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_TITLE);
}

/* The page of the network with nothing behind it: this test plays the part of src/net. */
static void network_page(void)
{
    to_main();
    wheel_to(0, 8, 7);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_NET);
    look("network");
    CHECK(menu.net.want == N2O_NET_WANT_NOTHING && menu.net.role == N2O_NET_ALONE);
    press(N2O_PAD_CROSS);
    CHECK(menu.net.want == N2O_NET_WANT_HOST);
    menu.net.state = N2O_NET_HOSTING;
    menu.net.own_known = 1;
    memset(menu.net.own, 255, 4);
    look("network, waiting");
    menu.net.want = N2O_NET_WANT_NOTHING;               /* the network gives up */
    menu.net.state = N2O_NET_OFF;
    idle(2);
    for (int why = 0; why < N2O_NET_WHYS; why++) {
        menu.net.why = (uint8_t)why;
        look("network, a reason");
    }
    press(N2O_PAD_DOWN);
    CHECK(menu.net.why == N2O_NET_FINE);
    press(N2O_PAD_CROSS);
    CHECK(menu.net.want == N2O_NET_WANT_SEARCH);
    look("network, looking");
    menu.net.state = N2O_NET_SEARCHING;
    menu.net.found_count = N2O_NET_FOUND;
    for (int i = 0; i < N2O_NET_FOUND; i++)
        menu.net.found[i] = (n2o_net_found){ .ip = { 192, 168, 100, (uint8_t)(200 + i) }, .port = (uint16_t)(100 + i), .open = i != 1, .same = i != 2 };
    look("network, four games");
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);                               /* that one is full */
    CHECK(menu.net.want == N2O_NET_WANT_SEARCH);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);                               /* and that one a different version */
    CHECK(menu.net.want == N2O_NET_WANT_SEARCH);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    CHECK(menu.net.want == N2O_NET_WANT_JOIN && menu.net.address[3] == 203 && menu.net.port == 103);
    look("network, calling");
    press(N2O_PAD_TRIANGLE);
    CHECK(menu.net.want == N2O_NET_WANT_NOTHING);
    ON(N2O_PAGE_NET);
    menu.net.state = N2O_NET_OFF;

    /* The address with the buttons alone: 203 becomes 25x, never more than 255. */
    press(N2O_PAD_DOWN);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    look("network, address");
    CHECK(menu.net.digit == 9 && menu.net.port == 0);
    press(N2O_PAD_RIGHT);
    for (int i = 0; i < 5; i++)
        press(N2O_PAD_UP);
    CHECK(menu.net.address[3] == 253);
    press(N2O_PAD_UP);
    CHECK(menu.net.address[3] == 203);
    press(N2O_PAD_LEFT);
    press(N2O_PAD_DOWN);
    CHECK(menu.net.address[3] == 103);
    press(N2O_PAD_LEFT);
    press(N2O_PAD_DOWN);
    CHECK(menu.net.address[2] == 109);
    press(N2O_PAD_CROSS);
    CHECK(menu.net.want == N2O_NET_WANT_JOIN);
    press(N2O_PAD_TRIANGLE);
    for (int note = 1; note <= N2O_NOTE_CUT; note++) {
        menu.net.note = (uint8_t)note;
        look("network, a note");
    }
    menu.net.note = N2O_NOTE_NONE;
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    printf("ok    menu network    host, find, type an address\n");
}

static void controller(void)
{
    static const uint16_t k_mine[11] = { N2O_PAD_LEFT, N2O_PAD_RIGHT, N2O_PAD_SQUARE, N2O_PAD_CROSS, N2O_PAD_TRIANGLE, N2O_PAD_CIRCLE,
                                         N2O_PAD_L1, N2O_PAD_R1, N2O_PAD_UP, N2O_PAD_DOWN, N2O_PAD_L2 };
    to_main();
    CHECK(menu.buttons[0][0] == N2O_PAD_CROSS && menu.buttons[0][6] == N2O_PAD_L1 && menu.buttons[1][10] == N2O_PAD_RIGHT);
    wheel_to(0, 8, 5);
    press(N2O_PAD_CROSS);
    option_page(3, N2O_PAGE_CONTROLS, "controller");
    press(N2O_PAD_LEFT);
    CHECK(menu.setup[0] == 5);
    look("controller");
    press(N2O_PAD_START);
    CHECK(menu.redefine[0] == 1);
    press(N2O_PAD_LEFT);
    press(N2O_PAD_LEFT);                    /* taken already */
    CHECK(menu.redefine[0] == 2);
    press(N2O_PAD_SELECT);
    CHECK(!menu.redefine[0] && menu.own_setup[0][11] == 11);
    press(N2O_PAD_START);
    for (int i = 0; i < 11; i++) {
        look("controller, asking");
        press(k_mine[i]);
    }
    CHECK(!menu.redefine[0]);
    press_by(1, N2O_PAD_CROSS);
    CHECK(menu.column == 1);
    look("controller of player two");
    press_by(1, N2O_PAD_RIGHT);
    CHECK(menu.setup[1] == 1);
    press_by(1, N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);
    CHECK(menu.buttons[0][0] == N2O_PAD_SQUARE && menu.buttons[0][1] == N2O_PAD_CROSS && menu.buttons[0][7] == N2O_PAD_L2);
    const n2o_pad pads[2] = { { N2O_PAD_SQUARE | N2O_PAD_RIGHT, 0.5f, 0.0f }, { 0, 0.0f, 0.0f } };
    n2o_input in[2];
    n2o_menu_input(&menu, pads, false, in);
    CHECK(in[0].held == (N2O_ACT_LASER | N2O_ACT_RIGHT) && in[0].steer == 63 && !in[1].held);
}

/* The title says so when there is a newer version, and locks itself while that is on its way. */
static void update_note(void)
{
    fresh();
    idle(20);
    press(N2O_PAD_SQUARE);                  /* nothing there: nothing happens */
    ON(N2O_PAGE_TITLE);
    CHECK(n2o_test_wish != N2O_UPDATE_INSTALL);
    n2o_test_update.state = N2O_UPDATE_OFFERED;
    for (int i = 0; i < 40; i++) {
        idle(17);
        sent_count = sent_first = 0;
        n2o_scene_clear(&scene);
        n2o_menu_build(&menu, &scene);
        CHECK(menu.page == N2O_PAGE_TITLE && scene.flat_count > 0 && scene.flat_count < N2O_SCENE_FLAT);
    }
    press(N2O_PAD_SQUARE);
    CHECK(n2o_test_wish == N2O_UPDATE_INSTALL);
    for (int state = N2O_UPDATE_LOADING; state <= N2O_UPDATE_INSTALLING; state++) {
        n2o_test_update = (n2o_update){ (n2o_update_state)state, 40 };
        n2o_test_wish = -1;
        press(N2O_PAD_START);
        look("title, update");
        press(N2O_PAD_CROSS);
        ON(N2O_PAGE_TITLE);                 /* locked; cross breaks the download off, but never the installation */
        CHECK(n2o_test_wish == (state == N2O_UPDATE_LOADING ? N2O_UPDATE_CANCEL : -1));
    }
    n2o_test_update = (n2o_update){ N2O_UPDATE_FAILED, 0 };
    idle(5);
    look("title, update failed");
    CHECK(menu.update_told > 1);
    idle(700);
    CHECK(menu.update_told == 1);
    n2o_test_update = (n2o_update){ N2O_UPDATE_READY, 100 };
    idle(2);
    look("title, update ready");
    CHECK(n2o_menu_running(&menu));
    press(N2O_PAD_CROSS);
    CHECK(n2o_test_wish == N2O_UPDATE_RESTART && !n2o_menu_running(&menu));
    n2o_test_update = (n2o_update){ N2O_UPDATE_NONE, 0 };
    to_main();
    n2o_test_update = (n2o_update){ N2O_UPDATE_OFFERED, 0 };    /* who does not want it goes on, and a level takes its memory */
    wheel_to(0, 8, 0);
    for (int i = 0; i < 3; i++)
        press(N2O_PAD_CROSS);
    CHECK(n2o_test_wish == N2O_UPDATE_DROP);
    n2o_test_update = (n2o_update){ N2O_UPDATE_NONE, 0 };
}

/* The last line of the options ends the program. */
static void quit_line(void)
{
    to_main();
    wheel_to(0, 8, 5);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_OPTIONS);
    wheel_to(1, 8, 7);
    look("options, quit");
    CHECK(n2o_menu_running(&menu));
    press(N2O_PAD_CROSS);
    CHECK(!n2o_menu_running(&menu));
}

/* One set of buttons (a 3DS): no games for two on one screen, and Quit N2O is in the main menu, not the options. */
static void one_machine(void)
{
    n2o_test_local = false;
    to_main();
    CHECK(n2o_wheel_lines(0) == 7 && n2o_wheel_lines(1) == 7);
    wheel_to(0, 7, 1);
    look("main, one set of buttons");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_LOAD);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    wheel_to(0, 7, 3);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_OPTIONS);
    wheel_to(1, 7, 6);
    look("options, one set of buttons");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_CHEATS);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_OPTIONS);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    wheel_to(0, 7, 6);
    look("main, quit");
    CHECK(n2o_menu_running(&menu));
    press(N2O_PAD_CROSS);
    CHECK(!n2o_menu_running(&menu));
    n2o_test_local = true;
}

static void credits(void)
{
    to_main();
    wheel_to(0, 8, 5);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_OPTIONS);
    wheel_to(1, 8, 4);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_CREDITS);
    int steps = 0;
    for (; menu.page == N2O_PAGE_CREDITS && steps < 20000; steps++) {
        frame(0, 0);
        if (steps % 50 == 0)
            look("credits");
    }
    CHECK(!n2o_diff_available() || (steps > 2000 && steps < 20000));
    idle(60);
    ON(N2O_PAGE_OPTIONS);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    wheel_to(0, 8, 4);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_HIGH_SCORES);
    idle(80);
    look("high scores");
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
}

/* ---------------------------------------------------------------- a whole game */

/* The rules have their own tests; here a level ends because we say so. */
static void end_level(int coins, int stars)
{
    game.pause_flags = 0;
    game.tally[0].coins = coins;
    game.tally[0].stars = (uint8_t)stars;
    for (int i = 1; i <= 20; i++) {
        game.insects[0][i][0] = (uint8_t)i;
        game.insects[0][i][1] = (uint8_t)(i % 5);
        game.insects[1][i][0] = (uint8_t)(i % 3);
    }
    game.state = N2O_STATE_FADE;
    game.next_state = N2O_STATE_BETWEEN;
    game.fade = 120;
    idle(40);
}

static void begin_play(int steps)
{
    for (int i = 0; i < steps && game.state != N2O_STATE_PLAY; i++) {
        frame(0, 0);
        if (game.pause_flags & N2O_PAUSE_HELP) {
            idle(30);
            frame(N2O_PAD_CROSS, 0);
        }
    }
    CHECK(game.state == N2O_STATE_PLAY);
    ON(N2O_PAGE_NONE);
}

static void wait_for(n2o_page page, int most)
{
    for (int i = 0; i < most && menu.page != page; i++) {
        frame(0, 0);
        if (i % 64 == 0)
            look("on the way");
    }
    ON(page);
}

/* The port's own menu over a stopped game. The game stands still, and what is chosen is kept. */
static void paused_options(void)
{
    static n2o_menu back;
    const int32_t clock = game.clock;
    const uint8_t signs = menu.signs, depth = menu.depth;
    press(N2O_PAD_START);
    CHECK(menu.pause_menu == N2O_PAUSE_MENU_LIST && menu.row == 0);
    press(N2O_PAD_DOWN);
    look("paused, options");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_PAUSED);
    CHECK(menu.pause_menu == N2O_PAUSE_MENU_PORT && menu.row == 0 && (game.pause_flags & N2O_PAUSE_OPTIONS));
    for (int motor = 1; motor >= 0; motor--) {          /* with and without the row for rumble; the end of the program is no choice here */
        n2o_test_rumble = motor != 0;
        for (int i = 0; i < 6 + motor; i++) {
            look("port options in play");
            press(N2O_PAD_DOWN);
        }
        CHECK(menu.row == 0);
    }
    for (int i = 0; i < 3; i++)
        press(N2O_PAD_DOWN);
    press(N2O_PAD_LEFT);
    CHECK(menu.depth == depth - 1);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_RIGHT);
    CHECK(menu.signs == signs + 1 && menu.rumble);      /* the row after the depth is that of the buttons */
    press(N2O_PAD_LEFT);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    CHECK(menu.pause_menu == N2O_PAUSE_MENU_LOOK && menu.row == 0);
    look("look in play");
    press(N2O_PAD_RIGHT);
    CHECK(menu.old_textures && menu.old_motion);
    press(N2O_PAD_RIGHT);
    press(N2O_PAD_TRIANGLE);
    CHECK(menu.pause_menu == N2O_PAUSE_MENU_PORT && menu.row == 5);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_PAUSED);
    CHECK(menu.pause_menu == N2O_PAUSE_MENU_LIST && menu.row == 1 && game.clock - clock < 5 && !(game.pause_flags & N2O_PAUSE_OPTIONS));
    n2o_menu_init(&back, &pack);
    CHECK(back.depth == depth - 1);
    menu.depth = depth;
    n2o_test_rumble = true;
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    CHECK(menu.pause_mode == N2O_PAUSE_QUIT_SURE);
    press(N2O_PAD_CROSS);                   /* no */
    ON(N2O_PAGE_NONE);
    press(N2O_PAD_START);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_START);                   /* straight back into the game */
    ON(N2O_PAGE_NONE);
    press(N2O_PAD_START);
    press(N2O_PAD_CROSS);                   /* continue */
    ON(N2O_PAGE_NONE);
}

static void pauses(void)
{
    const int32_t clock = game.clock;
    press(N2O_PAD_START);
    ON(N2O_PAGE_PAUSED);
    look("paused");
    CHECK(audio.music_volume <= 0.0f);
    idle(50);
    CHECK(game.clock - clock < 5);
    press(N2O_PAD_START);
    ON(N2O_PAGE_NONE);
    CHECK(game.clock - clock > 40 && !(game.pause_flags & N2O_PAUSE_FROZEN & ~N2O_PAUSE_HELP) && audio.music_volume > 0.0f);
    press(N2O_PAD_SELECT);
    ON(N2O_PAGE_PAUSED);
    for (int i = 0; i < 7; i++) {
        look("options in play");
        press(N2O_PAD_RIGHT);
        press(N2O_PAD_LEFT);
        press(N2O_PAD_DOWN);
    }
    CHECK(menu.row == 0 && menu.help);
    press(N2O_PAD_SELECT);
    ON(N2O_PAGE_NONE);
    press(N2O_PAD_START);
    press(N2O_PAD_SELECT);
    look("quit?");
    press(N2O_PAD_CROSS);                   /* continue */
    ON(N2O_PAGE_NONE);
    paused_options();
}

/* From the page of the next level: the game's own save, one in a slot, over it, and back from the main menu. Ends on that page. */
static void saved_games(void)
{
    look("next level, to save");
    const n2o_tally was = game.tally[0];
    const n2o_player ship = game.player[0];
    CHECK(menu.saved[0].used && menu.saved[0].level == 3 && menu.saved[0].player[0].score == was.score && !menu.saved[1].used && has("saves.json", "\"auto\": {"));
    press(N2O_PAD_SQUARE);
    ON(N2O_PAGE_SAVE);
    CHECK(menu.row == 1);
    look("save, all empty");
    press(N2O_PAD_CROSS);
    CHECK(menu.asking == 3 && menu.saved[1].used && has("saves.json", "\"slot1\": {\n      \"used\": true"));
    look("saved");
    wait_for(N2O_PAGE_NEXT_LEVEL, 200);
    press(N2O_PAD_SQUARE);
    ON(N2O_PAGE_SAVE);
    CHECK(menu.row == 2);                   /* the next empty one */
    press(N2O_PAD_UP);
    press(N2O_PAD_CROSS);
    CHECK(menu.asking == 2);
    look("save, overwrite");
    press(N2O_PAD_LEFT);
    look("save, overwrite, no");
    press(N2O_PAD_CROSS);
    CHECK(menu.asking == 0);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_NEXT_LEVEL);

    n2o_menu_open(&menu, N2O_PAGE_MAIN);
    idle(60);
    game.tally[0] = (n2o_tally){ 0 };
    game.player[0].firewalls = 77;
    wheel_to(0, 8, 3);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_LOAD);
    look("load");
    press(N2O_PAD_DOWN);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);                   /* an empty one: nothing */
    CHECK(menu.asking == 0 && menu.row == 2);
    look("load, empty");
    press(N2O_PAD_UP);
    press(N2O_PAD_CROSS);
    look("load, sure");
    press(N2O_PAD_CROSS);
    wait_for(N2O_PAGE_NEXT_LEVEL, 200);
    idle(60);
    CHECK(menu.next_stage == 2 && menu.taking_part == 1 && game.tally[0].score == was.score && game.tally[0].coins == was.coins && game.tally[0].lives == was.lives);
    CHECK(game.player[0].firewalls == ship.firewalls && game.player[0].weapon == ship.weapon && game.player[0].ammo == ship.ammo && !game.tally[1].lives && !game.skip_bonus[0]);
}

static void one_game(void)
{
    to_main();
    wheel_to(0, 8, 0);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_ONE_PLAYER);
    look("ship");
    press(N2O_PAD_LEFT);
    CHECK(menu.ship[0] == N2O_SHIP_COBRA);
    look("ship");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_START_LEVEL);
    look("start level");
    press(N2O_PAD_RIGHT);
    CHECK(menu.start_stage == 0);           /* nothing opened yet */
    press(N2O_PAD_SQUARE);
    CHECK(menu.difficulty == N2O_HARD);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_ONE_PLAYER);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    CHECK(game.players == N2O_ONE_PLAYER && game.stage == 0 && game.difficulty == N2O_HARD && game.player[0].ship == N2O_SHIP_COBRA);
    begin_play(300);
    pauses();

    end_level(95, 6);                       /* with six awards into the bonus stage */
    ON(N2O_PAGE_ENTER_BONUS);
    look("bonus stage");
    wait_for(N2O_PAGE_NONE, 400);
    CHECK(game.bonus == 1 && game.tally[0].stars == 0);
    begin_play(300);
    end_level(95, 0);
    ON(N2O_PAGE_KILL_BONUS);
    look("kills");
    for (int i = 0; i < 200; i++)
        frame(N2O_PAD_DOWN, 0);
    look("kills, below");
    CHECK(menu.scroll[0] == 19 * 32 + 8);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_LEVEL_BONUS);
    CHECK(menu.kill_bonus[0] == 500 * 36);
    look("level bonus");
    press(N2O_PAD_LEFT);
    press(N2O_PAD_LEFT);
    look("level bonus");
    const int walls = game.player[0].firewalls;
    const int32_t score = game.tally[0].score;
    press(N2O_PAD_CROSS);
    wait_for(N2O_PAGE_NEXT_LEVEL, 3000);
    CHECK(game.player[0].firewalls == walls + 2 && game.tally[0].coins == 0 && game.tally[0].score == score + 35 * 800 + 36 * 500);
    look("next level");
    press(N2O_PAD_CROSS);
    CHECK(game.stage == 1);
    begin_play(300);

    end_level(0, 0);                        /* the second level opens itself */
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    wait_for(N2O_PAGE_NEXT_LEVEL, 3000);
    CHECK(menu.best_stage == 2 && menu.next_stage == 2);
    saved_games();
    press(N2O_PAD_CROSS);
    begin_play(300);
    game.tally[0].score = 8000;
    game.pause_flags |= N2O_PAUSE_GAME_OVER;
    game.over_time = 200;
    press(N2O_PAD_START);
    idle(80);
    ON(N2O_PAGE_NAME);
    CHECK(menu.name_rank[0] == 2);
    look("name");
    press(N2O_PAD_CROSS);
    press(N2O_PAD_RIGHT);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    look("name");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_HIGH_SCORES);
    CHECK(!strcmp(menu.scores[1].name, "ABB") && menu.scores[1].score == 8000 && menu.scores[1].stage == 2);
    idle(80);
    look("high scores");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_TITLE);
    CHECK(game.state == N2O_STATE_TITLE);
}

/* 1000 points are not more than the last line's: straight to the title, no page of names and no fade. */
static void no_place(void)
{
    to_main();
    wheel_to(0, 8, 0);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    begin_play(300);
    game.tally[0].score = 1000;
    game.pause_flags |= N2O_PAUSE_GAME_OVER;
    game.over_time = 3;
    idle(6);
    CHECK(n2o_menu_shown(&menu) == N2O_PAGE_TITLE && game.state == N2O_STATE_TITLE);
    idle(60);
    ON(N2O_PAGE_TITLE);
}

/* The switches reach the game, and the secret of the first level is noticed with the cheat for its ship on, too. */
static void cheat_game(void)
{
    to_main();
    menu.options.cheat_lives = menu.options.cheat_water = menu.cheat_ship = 1;
    menu.ship_count = 5;
    menu.ship[0] = 4;
    wheel_to(0, 8, 0);
    press(N2O_PAD_CROSS);
    look("ship of the cheat");
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    begin_play(300);
    CHECK(game.options.cheat_lives && game.options.cheat_water && !game.options.cheat_weapons && game.player[0].ship == 4 && !menu.fifth_found);
    game.ship_count = 5;
    frame(0, 0);
    CHECK(menu.fifth_found && menu.ship_count == 5);
}

static void last_level(void)
{
    to_main();
    menu.options.cheat_levels = 1;
    menu.start_stage = 29;
    wheel_to(0, 8, 0);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    look("the last level");
    press(N2O_PAD_CROSS);
    CHECK(game.stage == 29);
    begin_play(300);
    end_level(0, 0);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    wait_for(N2O_PAGE_COMPLETE, 5000);
    look("complete");
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_NAME);
}

static void two_players(void)
{
    for (int split = 0; split < 2; split++) {
        to_main();
        wheel_to(0, 8, 1 + split);
        press(N2O_PAD_CROSS);
        ON(N2O_PAGE_SHIP);
        press_by(1, N2O_PAD_RIGHT);
        CHECK(menu.ship[1] == 1 && menu.ship[0] == 0);
        press_by(1, N2O_PAD_CROSS);
        ON(N2O_PAGE_SHIP);
        look("ships, one ready");
        press_by(1, N2O_PAD_TRIANGLE);
        CHECK(menu.reading == 3);
        press_by(1, N2O_PAD_CROSS);
        press_by(0, N2O_PAD_CROSS);
        ON(N2O_PAGE_START_LEVEL_2);
        press_by(1, N2O_PAD_CROSS);
        CHECK(game.players == (split ? N2O_TWO_SPLIT : N2O_TWO_SHARED) && game.split == split);
        begin_play(300);
        press_by(1, N2O_PAD_START);
        ON(N2O_PAGE_PAUSED);
        press_by(0, N2O_PAD_START);         /* only who paused goes on */
        ON(N2O_PAGE_PAUSED);
        press_by(1, N2O_PAD_START);
        ON(N2O_PAGE_NONE);
        game.tally[1].coins = 200;
        game.skip_bonus[1] = 5000;
        end_level(31, 0);
        ON(N2O_PAGE_KILL_BONUS);
        look("kills of two");
        press_by(0, N2O_PAD_CROSS);
        ON(N2O_PAGE_KILL_BONUS);
        press_by(1, N2O_PAD_CROSS);
        ON(N2O_PAGE_LEVEL_BONUS);
        look("level bonus of two");
        press_by(1, N2O_PAD_RIGHT);
        look("level bonus of two");
        press_by(0, N2O_PAD_CROSS);
        press_by(1, N2O_PAD_CROSS);
        wait_for(N2O_PAGE_NEXT_LEVEL, 3000);
        CHECK(!game.skip_bonus[1] && !game.tally[1].coins);
        press_by(1, N2O_PAD_CROSS);
        begin_play(300);
        game.tally[0].score = 9000;
        game.tally[1].score = 9000;
        game.pause_flags |= N2O_PAUSE_GAME_OVER;
        game.over_time = 2;
        idle(120);
        ON(N2O_PAGE_NAME);
        CHECK(menu.score_entry == 1 && menu.name_rank[0] == 3 && menu.name_rank[1] == 2);
        press(N2O_PAD_TRIANGLE);
        ON(N2O_PAGE_NAME);
        CHECK(menu.score_entry == 2);
        look("name of player two");
        press_by(1, N2O_PAD_TRIANGLE);
        ON(N2O_PAGE_HIGH_SCORES);
    }
}

static void tutorial_and_quit(void)
{
    to_main();
    wheel_to(0, 8, 6);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_NONE);
    CHECK(game.stage == 4 && game.options.tutorial == 2);
    int shown = 0;
    for (int i = 0; i < 1500 && shown < 2; i++) {
        frame(0, 0);
        if (game.pause_flags & N2O_PAUSE_HELP) {
            idle(30);
            CHECK(menu.play_message);
            look("tutorial, help");
            frame(N2O_PAD_CROSS, 0);
            CHECK(!(game.pause_flags & N2O_PAUSE_HELP));
            shown++;
        }
    }
    CHECK(shown == 2);
    press(N2O_PAD_TRIANGLE);
    ON(N2O_PAGE_MAIN);
    CHECK(!game.options.tutorial);
    wheel_to(0, 8, 0);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    begin_play(300);
    press(N2O_PAD_START);
    press(N2O_PAD_SELECT);
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    look("ok to quit?");
    press(N2O_PAD_DOWN);
    press(N2O_PAD_CROSS);
    ON(N2O_PAGE_TITLE);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    begin_play(300);
    for (int i = 0; i < 110; i++)
        frame(N2O_PAD_SELECT | N2O_PAD_START, 0);
    ON(N2O_PAGE_PAUSED);                    /* the first of the two buttons paused; as in the original it holds the clock */
}

/* ---------------------------------------------------------------- text */

static void words(void)
{
    char out[32];
    const int32_t n[2] = { 12, -3 };
    CHECK(!strcmp(n2o_text_fill(out, sizeof out, "a %d%% b %d %s", n, "x"), "a 12%% b -3 x"));
    CHECK(!strcmp(n2o_text_fill(out, sizeof out, "Press % to start", NULL, NULL), "Press % to start"));
    CHECK(!strcmp(n2o_text_fill(out, 6, "%d abcdef", n, NULL), "12 ab"));
    CHECK(!strcmp(n2o_text(9999), "") && !strcmp(n2o_text(-1), ""));
    menu_line line[40];
    CHECK(n2o_text_wrap("one two\\0\\5three \\4 four", 1000.0f, line, 40) == 2 && !strcmp(line[0].text, "one two") && !line[0].narrow);
    CHECK(!strcmp(line[1].text, "three % four") && line[1].narrow);
    if (!n2o_diff_available())
        return;
    CHECK(!strcmp(n2o_text(101), "Press % to start") && !strcmp(n2o_text(102), "Paused"));
    for (int number = 601; number <= 647; number++) {
        const int count = n2o_text_wrap(n2o_text(number), 268.0f / 0.75f, line, 40);
        CHECK(count <= 13);                 /* all fit the box */
        for (int i = 0; i < count; i++)
            CHECK(n2o_text_measure(line[i].text, 0.75f) <= 268.0f);
    }
    printf("ok    menu words      every help text fits its box\n");
}

/* Every line of the disc, however long, in every kind of box. */
static void boxes(void)
{
    for (int number = 101; number < 1000; number++) {
        const char *t = n2o_text(number);
        if (!*t || (number >= 601 && number <= 647))
            continue;
        sent_count = 0;
        n2o_scene_clear(&scene);
        const menu_ink ink = { &scene, 1.0f };
        n2o_ink_box(&ink, t, 0.0f, 10.0f, 0x808080);
        n2o_ink_box(&ink, t, 90.0f, 40.0f, 0x808080);
        n2o_ink_left(&ink, t, -24.0f, 70.0f, 0x808080);
        n2o_ink_right(&ink, t, -36.0f, 100.0f, 0x808080);
        n2o_ink_big(&ink, t, 60.0f, 130.0f, 1);
        n2o_ink_heading(&ink, t);
        n2o_scene_flush(&scene);
        for (uint32_t i = 0; i < sent_count; i++)
            CHECK(sent[i].pos[0] >= 0.0f && sent[i].pos[0] <= 320.0f && sent[i].pos[1] >= 0.0f && sent[i].pos[1] <= 240.0f);
    }
}

/* ---------------------------------------------------------------- the save */

static bool same_saved(const n2o_menu *a, const n2o_menu *b)
{
    bool same = !memcmp(&a->options.lens, &b->options.lens, 4) && a->difficulty == b->difficulty && a->ship_count == b->ship_count &&
                !memcmp(a->ship, b->ship, 2) && a->music_volume == b->music_volume && a->effect_volume == b->effect_volume &&
                a->ambient_volume == b->ambient_volume && a->mono == b->mono && a->rumble == b->rumble && a->wide_800 == b->wide_800 && a->aa_2x == b->aa_2x &&
                a->music_choice == b->music_choice &&
                a->help == b->help && a->depth == b->depth && a->best_stage == b->best_stage && !memcmp(a->setup, b->setup, 2) &&
                !memcmp(a->own_setup, b->own_setup, sizeof a->own_setup) && a->old_textures == b->old_textures &&
                a->old_models == b->old_models && a->old_walls == b->old_walls && a->old_motion == b->old_motion;
    for (int i = 0; i < MENU_SCORES; i++)
        same &= a->scores[i].score == b->scores[i].score && !strcmp(a->scores[i].name, b->scores[i].name) &&
                a->scores[i].stage == b->scores[i].stage && a->scores[i].ship == b->scores[i].ship;
    return same;
}

/* The save of the program before settings.json, version 1: everything in it counts, once, and stays where it is. */
static void old_saves(void)
{
    static const uint8_t k_old[124] = {
        0x4E, 0x32, 0x4F, 0x53, 0x01, 0x00, 0x74, 0x00, 0x02, 0x00, 0x01, 0x00, 0x01, 0x03, 0x04, 0x05, 0x07, 0x1F, 0x03, 0x01,
        0x00, 0x09, 0x00, 0x08, 0x05, 0x02, 0x11, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0xE2, 0x01, 0x00, 0x10, 0x04, 0x4F, 0x4C,
        0x44, 0x58, 0x1B, 0x00, 0x00, 0x00, 0x00, 0x50, 0x44, 0x00, 0x70, 0x17, 0x00, 0x00, 0x00, 0x00, 0x49, 0x52, 0x41, 0x88,
        0x13, 0x00, 0x00, 0x00, 0x00, 0x4E, 0x49, 0x4B, 0xA0, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x50, 0x41, 0x54, 0xB8, 0x0B, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xD0, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE8, 0x03, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00 };
    static const uint8_t k_sum[4] = { 0x04, 0x6F, 0x2C, 0x47 };
    static n2o_menu back;
    memset(files, 0, sizeof files);
    strcpy(files[0].name, "n2o.sav");
    memcpy(files[0].data, k_old, sizeof k_old);
    memcpy(files[0].data + 508, k_sum, sizeof k_sum);
    files[0].size = 512;
    for (int i = 0; i < 2; i++) {           /* first from the old file, then from the new ones */
        n2o_menu_init(&back, &pack);
        CHECK(back.save_problem == N2O_SAVE_GOOD && back.best_stage == 17 && back.music_volume == 7 && back.depth == 8 && back.ship_count == 5 && back.ship[0] == 3);
        CHECK(back.scores[0].score == 123456 && !strcmp(back.scores[0].name, "OLD") && back.own_setup[0][11] == 11 && back.setup[1] == 2 && !back.rumble);
        CHECK(!back.old_textures && !back.old_models && !back.old_walls && !back.old_motion && !back.flat_3d);
        CHECK(file_of("settings.json") >= 0 && file_of("saves.json") >= 0 && file_of("n2o.sav") == 0);
        files[0].data[100] ^= 1;            /* nobody looks at it any more */
    }
    memset(files, 0, sizeof files);         /* and a broken one is as good as none */
    strcpy(files[0].name, "n2o.sav");
    memcpy(files[0].data, k_old, sizeof k_old);
    files[0].size = 512;
    n2o_menu_init(&back, &pack);
    CHECK(back.save_problem == N2O_SAVE_NONE && back.best_stage == 1);
}

static void any_value_taken(void *to, const json_value *v) { (void)to; CHECK(strlen(v->path) < JSON_PATH && v->word); }

static void put_file(const char *name, const char *text)
{
    int f = file_of(name);
    for (int i = 0; f < 0 && i < FILES; i++)
        if (!files[i].size)
            f = i;
    snprintf(files[f].name, sizeof files[f].name, "%s", name);
    files[f].size = strlen(text);
    memcpy(files[f].data, text, files[f].size);
}

static void saving(void)
{
    static n2o_menu first, changed, back;
    memset(files, 0, sizeof files);
    n2o_menu_init(&first, &pack);
    CHECK(first.save_problem == N2O_SAVE_NONE && file_of("settings.json") >= 0 && file_of("saves.json") >= 0);
    n2o_menu_init(&back, &pack);
    CHECK(back.save_problem == N2O_SAVE_GOOD && same_saved(&back, &first));
    changed = first;
    changed.options.lens = 2;
    changed.options.selectable = 1;
    changed.options.roll_locked = changed.options.random_eggs = 1;
    changed.difficulty = N2O_EASY;
    changed.ship_count = 5;
    changed.fifth_found = 1;
    changed.ship[1] = 4;
    changed.music_volume = 3;
    changed.effect_volume = 0;
    changed.ambient_volume = 31;
    changed.mono = 1;
    changed.music_choice = 7;
    changed.depth = 9;
    changed.flat_3d = 1;
    changed.signs = N2O_SIGNS_XBOX;
    changed.wide_800 = changed.aa_2x = 1;
    changed.help = changed.rumble = 0;
    changed.best_stage = 17;
    changed.setup[1] = 5;
    changed.own_setup[1][3] = 6;
    changed.old_models = changed.old_motion = 1;
    memcpy(changed.net.address, (const uint8_t[4]){ 10, 1, 2, 203 }, 4);
    memcpy(changed.paint[1], (const uint8_t[4]){ 5, 63, 0, 0x80 | 9 }, 4);
    changed.saved[0] = (n2o_saved_game){ 1, 12, N2O_TWO_SPLIT, N2O_HARD, { { 9999999, 999, 255, 13, 4, 1, 2, 3, 8, 5, 6 }, { 12, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0 } } };
    changed.saved[8] = (n2o_saved_game){ 1, 30, N2O_ONE_PLAYER, N2O_NORMAL, { { 77, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0 } } };
    CHECK(n2o_score_insert(&changed, 1234567) == 1);
    strcpy(changed.scores[0].name, "XYZ");
    changed.scores[0].stage = 29;
    CHECK(n2o_save_write(&changed, NULL));
    /* What a player finds in the files. */
    CHECK(has("settings.json", "\"stereo_3d\": {\n    \"style\": \"classic\",\n    \"depth\": 9\n  },") && has("settings.json", "\"button_signs\": \"xbox\""));
    CHECK(has("settings.json", "\"display\": {\n    \"wide_800\": true,\n    \"aa_2x\": true\n  }"));
    CHECK(has("settings.json", "\"address\": \"10.1.2.203\"") && has("settings.json", "\"left\": \"jump\"") && has("saves.json", "\"name\": \"XYZ\",\n      \"score\": 1234567,\n      \"level\": 30"));
    n2o_menu_init(&back, &pack);
    CHECK(back.save_problem == N2O_SAVE_GOOD && same_saved(&back, &changed) && back.buttons[1][9] == 0);
    CHECK(!memcmp(back.saved, changed.saved, sizeof back.saved) && !memcmp(n2o_paint_of(1), (const uint8_t[4]){ 5, 63, 0, 9 }, 4));
    const int written = saves;
    CHECK(n2o_save_write(&back, NULL) && saves == written);         /* nothing new: the card is left alone */

    /* Cut off anywhere: the file is put aside, its values are the defaults, the other file still counts. */
    static uint8_t good[FILE_ROOM];
    int f = file_of("settings.json"), cut = 0;
    const size_t size = files[f].size;
    memcpy(good, files[f].data, size);
    for (size_t at = 1; at < size - 2; at += 37, cut++) {
        memcpy(files[f].data, good, size);
        files[f].size = at;
        n2o_menu_init(&back, &pack);
        CHECK(back.save_problem == N2O_SAVE_DAMAGED && back.music_volume == first.music_volume && back.best_stage == 17 && file_of("settings.json.bad") >= 0);
        n2o_menu_init(&back, &pack);
        CHECK(back.save_problem == N2O_SAVE_GOOD && back.music_volume == first.music_volume && back.best_stage == 17);
    }
    f = file_of("saves.json");
    files[f].data[files[f].size / 2] = '\0';
    n2o_menu_init(&back, &pack);
    CHECK(back.save_problem == N2O_SAVE_DAMAGED && same_saved(&back, &first) && !back.saved[0].used);
    n2o_menu_open(&back, N2O_PAGE_TITLE);
    menu = back;
    menu.page = N2O_PAGE_TITLE;
    menu.page_timer = 60;                   /* the logo has slid in */
    look("title, damaged save");

    /* From before the number of the version: what nobody had changed follows the new first values. */
    put_file("settings.json", "{\"sound\": {\"music\": 22, \"effects\": 9}, \"stereo_3d\": {\"depth\": 7}}");
    n2o_menu_init(&back, &pack);
    CHECK(back.music_volume == 31 && back.effect_volume == 9 && back.depth == 10);
    put_file("settings.json", "{\"version\": 2, \"sound\": {\"music\": 22}, \"stereo_3d\": {\"depth\": 7}}");
    n2o_menu_init(&back, &pack);
    CHECK(back.music_volume == 22 && back.effect_volume == first.effect_volume && back.depth == 7);

    /* Changed by hand: any order, unknown names, nonsense. What makes sense counts. */
    put_file("settings.json", "\t{ \"look\": { \"motion\": \"original\", \"textures\": \"blue\" }, \"new\": [1, {\"a\": -2.5e3}, null, \"\\u00e9\\\"\"],\r\n"
             "\"sound\": { \"effects\": 5, \"music\": 900, \"output\": 1 }, \"stereo_3d\": { \"depth\": -1, \"style\": \"deep\" }, \"network\": { \"address\": \"300.1.1.1\" } }");
    put_file("saves.json", "{\"progress\": {\"open_levels\": 900}, \"high_scores\": {\"3\": {\"name\": \"A%BCDEF\", \"score\": 9000000}}, \"games\": {\"slot1\": {\"used\": true, \"level\": 0}}}");
    n2o_menu_init(&back, &pack);
    CHECK(back.save_problem == N2O_SAVE_GOOD && back.old_motion && !back.old_textures && back.effect_volume == 5 && back.music_volume == first.music_volume);
    CHECK(!back.mono && back.depth == first.depth && !back.net.address[0] && back.best_stage == 1 && back.scores[2].score <= back.scores[1].score && !back.scores[2].name[1]);
    static const char *const k_bad[] = { "", "[]", "{", "{}}", "{\"a\"}", "{\"a\": tru}", "{\"a\": 1,}", "{\"a\": \"b}", "{\"a\": -}", "{a: 1}",
                                         "{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":1}}}}}}}}}}" };
    for (size_t i = 1; i < sizeof k_bad / sizeof *k_bad; i++) {
        put_file("settings.json", k_bad[i]);
        n2o_menu_init(&back, &pack);
        CHECK(back.save_problem == N2O_SAVE_DAMAGED);
    }
    for (int i = 0; i < 20000; i++) {       /* a good file with some wrong letters: never more than another setting */
        static uint32_t x = 1;
        memcpy(files[f = file_of("settings.json")].data, good, size);
        files[f].size = size;
        for (int k = 0; k < 3; k++) {
            x = x * 1664525u + 1013904223u;
            files[f].data[(x >> 8) % size] = (uint8_t)(x >> 24);
        }
        if (i % 40)
            json_read((const char *)files[f].data, size, any_value_taken, NULL);
        else
            n2o_menu_init(&back, &pack);
        CHECK(back.depth <= 10 && back.music_volume <= 31 && back.setup[0] < 6 && back.ship[1] < 5);
    }
    old_saves();
    printf("ok    menu save       round trip, %d cuts, nonsense, the save of older versions\n", cut);
    memset(files, 0, sizeof files);
}

/* ---------------------------------------------------------------- sound */

/* Every number events.h names, in every way it can be played, is heard; the rest of the events are for others. */
static void every_sound(void)
{
    static const uint8_t k_sound[] = {
        0x00, 0x01, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
        0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2A, 0x2B, 0x2D, 0x2E, 0x2F, 0x30,
        0x31, 0x32, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3D, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46 };
    n2o_game_init(&game, NULL, 1);
    sound_call call;
    n2o_menu_init(&menu, &pack);
    n2o_sound_options(&menu);
    for (size_t i = 0; i < sizeof k_sound; i++)
        for (int how = 0; how <= N2O_HOW_CHAIN; how++) {
            const n2o_event e = { .kind = N2O_EV_SOUND, .a = k_sound[i], .slot = N2O_NO_SLOT, .b = how | 5 << 16 };
            CHECK(n2o_sound_of(&game, &e, &call) && call.sfx == k_sound[i] && good_values(call.volume, call.pan, call.pitch) && call.volume > 0.01f);
        }
    for (int kind = 0; kind < N2O_EV_COUNT; kind++) {
        const n2o_event e = { .kind = (uint8_t)kind, .a = 1 };
        CHECK(n2o_sound_of(&game, &e, &call) == (kind == N2O_EV_SOUND));       /* EFFECT, POPUP, STRIPE, KILL, CRASH: silent */
    }
    const n2o_event left = { .kind = N2O_EV_SOUND, .a = N2O_SND_WALL, .b = N2O_HOW_LEFT, .slot = N2O_NO_SLOT };
    CHECK(n2o_sound_of(&game, &left, &call) && call.pan < -0.4f && call.pan > -0.6f);
    const n2o_event fall = { .kind = N2O_EV_SOUND, .a = N2O_SND_FALL, .b = N2O_HOW_PLAIN | 0x400 << 16, .slot = N2O_NO_SLOT };
    CHECK(n2o_sound_of(&game, &fall, &call) && call.pitch > 0.49f && call.pitch < 0.51f);
    n2o_event chain = { .kind = N2O_EV_SOUND, .a = N2O_SND_CHAIN_UP, .b = N2O_HOW_CHAIN | 1 << 16, .slot = N2O_NO_SLOT };
    n2o_sound_of(&game, &chain, &call);
    CHECK(!n2o_sound_of(&game, &chain, &call));
    chain.b = N2O_HOW_CHAIN | 27 << 16;
    CHECK(n2o_sound_of(&game, &chain, &call) && call.pitch > 6.7f);
    menu.mono = 1;
    n2o_sound_options(&menu);
    CHECK(n2o_sound_of(&game, &left, &call) && call.pan <= 0.0f && call.pan >= 0.0f);
    menu.mono = 0;
    menu.effect_volume = 0;
    n2o_sound_options(&menu);
    CHECK(!n2o_sound_of(&game, &left, &call));
}

static void music(void)
{
    n2o_menu_init(&menu, &pack);
    menu.music_choice = 5;
    n2o_sound_options(&menu);
    CHECK(audio.music == 3 && audio.loop);
    menu.music_choice = 0;
    n2o_sound_options(&menu);
    CHECK(audio.music == 0 && !audio.loop);
    n2o_game_init(&game, NULL, 1);
    const int calls = audio.music_calls;
    for (int i = 0; i < 95 * 11; i++)
        n2o_sound_step(&game, NULL, 0);
    CHECK(audio.music_calls >= calls + 10);         /* about 90 steps each, and round again */
    menu.music_choice = 1;
    n2o_sound_options(&menu);
    int seen = 0;
    for (int i = 0; i < 95 * 20; i++) {              /* what is left of one shuffle, and a whole one */
        seen |= 1 << audio.music;
        n2o_sound_step(&game, NULL, 0);
    }
    CHECK(seen == 0x3FF);
}

/* What the game really asks for, flown by the computer. */
static void real_sounds(void)
{
    fresh();
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    press(N2O_PAD_CROSS);
    begin_play(300);
    game.attract = 2;
    game.options.cheat_lives = 1;
    game.help_code = -1;
    menu.help = 0;
    const int before = audio.plays;
    int events = 0, sideways = 0;
    for (int i = 0; i < 4000 && menu.page == N2O_PAGE_NONE; i++) {
        frame(0, 0);
        for (int e = 0; e < game.event_count; e++) {
            sound_call call;
            events += game.events[e].kind == N2O_EV_SOUND;
            if (n2o_sound_of(&game, &game.events[e], &call))
                sideways += call.pan > 0.2f || call.pan < -0.2f;
        }
    }
    CHECK(events > 100 && audio.plays > before + 60 && sideways > 5 && audio.updates > 1000);
    printf("ok    menu real sound %d sound events, %d played, %d to a side\n", events, audio.plays - before, sideways);
}

/* The side a sound comes from agrees with where the camera's own arithmetic puts the ship. */
static void sides(void)
{
    if (!n2o_level_load(&game, 0, 0, N2O_NORMAL))
        return;
    game.camera[0].z = 5000;
    game.camera[0].turn = 0.0f;
    game.camera[0].eye[0] = game.camera[0].eye[1] = 0.0f;
    game.camera[0].eye[2] = -224.0f;
    game.focus = 320;
    int right = 0, left = 0;
    for (int d = 200; d <= 900; d += 100) {             /* right makes the lane smaller */
        n2o_event e = { .kind = N2O_EV_SOUND, .a = 1, .b = N2O_HOW_AT, .slot = 40, .z = 6500, .lane = (uint16_t)(game.floor_lane - d) };
        sound_call call;
        right += n2o_sound_of(&game, &e, &call) && call.pan > 0.0f;
        e.lane = (uint16_t)((game.floor_lane + d) & 4095);
        left += n2o_sound_of(&game, &e, &call) && call.pan < 0.0f;
    }
    CHECK(right == 8 && left == 8);
}

/* ---------------------------------------------------------------- */

static void open_words(void)
{
    static const char k_small[] = "\1\0\0\0" "\145\0\0\0" "\14\0\0\0" "Press % to start";
    static struct { n2o_pack_header header; n2o_pack_entry entry; uint8_t room[60]; _Alignas(128) uint8_t data[32768]; } p;
    size_t size = sizeof k_small;
    memcpy(p.data, k_small, size);
    if (n2o_diff_available()) {
        FILE *f = fopen("build-test/game/menu_text.bin", "rb");
        CHECK(f != NULL);
        if (f) {
            size = fread(p.data, 1, sizeof p.data, f);
            fclose(f);
        }
    }
    const uint32_t at = (uint32_t)((uint8_t *)p.data - (uint8_t *)&p);
    p.header = (n2o_pack_header){ N2O_PACK_MAGIC, N2O_PACK_VERSION, 1, at + (uint32_t)size };
    strcpy(p.entry.name, "text/english");
    p.entry.offset = at;
    p.entry.size = (uint32_t)size;
    CHECK(n2o_pack_open(&pack, &p, at + size));
}

int main(void)
{
    open_words();
    n2o_text_open(&pack);
    words();
    boxes();
    saving();
    option_pages();
    wide_row();
    aa_row();
    cheat_game();
    update_note();
    quit_line();
    one_machine();
    network_page();
    controller();
    credits();
    every_sound();
    music();
    if (n2o_diff_available()) {
        wheel();
        fades();
        exchange();
        scores();
        names();
        placed_sounds();
        one_game();
        no_place();
        last_level();
        two_players();
        tutorial_and_quit();
        real_sounds();
        sides();
    } else
        printf("no disc: only the plain tests of the menus\n");
    printf("%s: menu, %d pictures looked at, %d failed\n", n2o_failures ? "FAIL" : "PASS", looked, n2o_failures);
    return n2o_failures != 0;
}
