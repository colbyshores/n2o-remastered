/* Module 7: what is kept between two runs, in place of the original's memory card and its codes. Two files that a player can
 * read and change, in the folder that the target makes (plat_save_write):
 *
 *   settings.json   all that is set on the pages of options, the ships and their paint, the controllers, the last network address
 *   saves.json      the levels that are open, the high scores, and the saved games: "auto" and slots 1 to 8
 *
 * One table says where each value is, what it is called and what it may be. A name that is missing leaves the default, one
 * that is unknown or out of range is passed over. A file that is no JSON is put aside as NAME.bad, and a new one is written. */
#include "json.h"
#include "menu_local.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETTINGS "settings.json"
#define SAVES "saves.json"
/* 1: before 2026-12-24, without the number. 2: louder and deeper at first. */
enum { SETTINGS_VERSION = 2, NAME_LETTERS = 3, FIELDS_MOST = 400, FILE_MOST = 32 * 1024 };

/* ---------------------------------------------------------------- the table */

typedef enum { NUMBER, TRUTH, WORD_OF, TEXT } kind;
typedef struct { char path[48]; uint8_t kind, bytes; int32_t least, most; const char *const *words; void *at; } field;
typedef struct { field *f; int count, next; } table;

static void add(table *t, kind of, void *at, size_t bytes, int32_t least, int32_t most, const char *const *words, const char *form, ...) __attribute__((format(printf, 8, 9)));
static void add(table *t, kind of, void *at, size_t bytes, int32_t least, int32_t most, const char *const *words, const char *form, ...)
{
    va_list values;
    if (t->count == FIELDS_MOST)
        return;
    field *f = &t->f[t->count++];
    *f = (field){ .kind = (uint8_t)of, .bytes = (uint8_t)bytes, .least = least, .most = most, .words = words, .at = at };
    va_start(values, form);
    vsnprintf(f->path, sizeof f->path, form, values);
    va_end(values);
}
#define ADD_NUMBER(what, least, most, ...) add(t, NUMBER, &(what), sizeof(what), least, most, NULL, __VA_ARGS__)
#define ADD_TRUTH(what, ...) add(t, TRUTH, &(what), sizeof(what), 0, 1, NULL, __VA_ARGS__)
#define ADD_WORD(what, words, ...) add(t, WORD_OF, &(what), sizeof(what), 0, (int32_t)(sizeof(words) / sizeof *(words)) - 1, words, __VA_ARGS__)
#define ADD_TEXT(what, ...) add(t, TEXT, what, sizeof(what), 0, 0, NULL, __VA_ARGS__)

/* What the menus keep in another form than a file should have. */
typedef struct { uint8_t version; char address[16]; uint8_t painted[2], pattern[2], fifth_ship, level[MENU_SCORES]; } other;

static const char *const k_ship[] = { "mantis", "angel", "trident", "cobra", "speedcore" };
static const char *const k_difficulty[] = { "normal", "hard", "easy" };
static const char *const k_players[] = { "one", "two", "two split" };

static void settings(table *t, n2o_menu *m, other *o)
{
    static const char *const k_output[] = { "stereo", "mono" }, *const k_style[] = { "deep", "classic" };
    static const char *const k_track[] = { "in order", "random", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" };
    static const char *const k_signs[] = { "automatic", "playstation", "3ds", "xbox" };
    static const char *const k_look[] = { "new", "original" }, *const k_lens[] = { "normal", "narrow", "wide" }, *const k_roll[] = { "follow player", "locked" };
    static const char *const k_eggs[] = { "preset", "random" }, *const k_weapons[] = { "fixed", "selectable" };
    static const char *const k_button[12] = { "l2", "l1", "up", "left", "right", "down", "r2", "r1", "triangle", "square", "circle", "cross" };
    static const char *const k_action[12] = { "nothing", "brake", "zoom out", "swap weapon", "left", "right", "jump", "zoom in", "shield", "firewall", "special weapon", "laser" };
    ADD_NUMBER(o->version, 1, 255, "version");
    ADD_NUMBER(m->music_volume, 0, MENU_VOLUME_MAX, "sound.music");
    ADD_NUMBER(m->effect_volume, 0, MENU_VOLUME_MAX, "sound.effects");
    ADD_NUMBER(m->ambient_volume, 0, MENU_VOLUME_MAX, "sound.engine");
    ADD_WORD(m->mono, k_output, "sound.output");
    ADD_WORD(m->music_choice, k_track, "sound.track");
    ADD_WORD(m->flat_3d, k_style, "stereo_3d.style");
    ADD_NUMBER(m->depth, 0, MENU_DEPTH_MAX, "stereo_3d.depth");
    ADD_TRUTH(m->wide_800, "display.wide_800");
    ADD_TRUTH(m->aa_2x, "display.aa_2x");
    ADD_WORD(m->old_textures, k_look, "look.textures");
    ADD_WORD(m->old_models, k_look, "look.enemy_models");
    ADD_WORD(m->old_walls, k_look, "look.tunnel_walls");
    ADD_WORD(m->old_motion, k_look, "look.motion");
    ADD_WORD(m->difficulty, k_difficulty, "game.difficulty");
    ADD_WORD(m->options.lens, k_lens, "game.lens");
    ADD_WORD(m->options.roll_locked, k_roll, "game.camera_roll");
    ADD_WORD(m->options.random_eggs, k_eggs, "game.hatching_order");
    ADD_WORD(m->options.selectable, k_weapons, "game.bonus_weapons");
    ADD_TRUTH(m->help, "game.help");
    ADD_TRUTH(m->options.cheat_lives, "cheats.infinite_lives");
    ADD_TRUTH(m->options.cheat_weapons, "cheats.infinite_weapons");
    ADD_TRUTH(m->options.cheat_firewalls, "cheats.infinite_firewalls");
    ADD_TRUTH(m->options.cheat_no_reset, "cheats.keep_chain");
    ADD_TRUTH(m->options.cheat_levels, "cheats.all_levels");
    ADD_TRUTH(m->options.cheat_bonus, "cheats.bonus_levels");
    ADD_TRUTH(m->options.cheat_water, "cheats.underwater");
    ADD_TRUTH(m->cheat_ship, "cheats.speedcore");
    ADD_WORD(m->signs, k_signs, "controllers.button_signs");
    ADD_TRUTH(m->rumble, "controllers.rumble");
    for (int who = 0; who < 2; who++) {
        add(t, NUMBER, &m->setup[who], 1, 0, MENU_SETUPS - 1, NULL, "controllers.player%d.configuration", who + 1);
        for (int b = 0; b < 12; b++)
            ADD_WORD(m->own_setup[who][b], k_action, "controllers.player%d.own.%s", who + 1, k_button[b]);
    }
    for (int who = 0; who < 2; who++) {
        ADD_WORD(m->ship[who], k_ship, "ships.player%d.ship", who + 1);
        ADD_TRUTH(o->painted[who], "ships.player%d.painted", who + 1);
        for (int i = 0; i < 3; i++)
            ADD_NUMBER(m->paint[who][i], 0, 63, "ships.player%d.color%d", who + 1, i + 1);
        ADD_NUMBER(o->pattern[who], 0, 15, "ships.player%d.pattern", who + 1);
    }
    ADD_TEXT(o->address, "network.address");
}

static void saves(table *t, n2o_menu *m, other *o)
{
    ADD_NUMBER(m->best_stage, 1, MENU_STAGES, "progress.open_levels");
    ADD_TRUTH(o->fifth_ship, "progress.fifth_ship");
    for (int i = 0; i < MENU_SCORES; i++) {
        n2o_score_line *line = &m->scores[i];
        add(t, TEXT, line->name, NAME_LETTERS + 1, 0, 0, NULL, "high_scores.%d.name", i + 1);
        ADD_NUMBER(line->score, 0, 9999999, "high_scores.%d.score", i + 1);
        ADD_NUMBER(o->level[i], 1, MENU_STAGES, "high_scores.%d.level", i + 1);
        ADD_WORD(line->ship, k_ship, "high_scores.%d.ship", i + 1);
    }
    for (int i = 0; i < N2O_SAVED_GAMES; i++) {
        n2o_saved_game *g = &m->saved[i];
        char slot[16] = "auto";
        if (i)
            snprintf(slot, sizeof slot, "slot%d", i);
        ADD_TRUTH(g->used, "games.%s.used", slot);
        if (!g->used && t->next < 0)        /* writing: nothing more to say about it */
            continue;
        ADD_NUMBER(g->level, 1, MENU_STAGES, "games.%s.level", slot);
        ADD_WORD(g->players, k_players, "games.%s.players", slot);
        ADD_WORD(g->difficulty, k_difficulty, "games.%s.difficulty", slot);
        for (int who = 0; who < 2; who++) {
            n2o_saved_player *p = &g->player[who];
            const int n = who + 1;
            ADD_NUMBER(p->score, 0, 9999999, "games.%s.player%d.score", slot, n);
            ADD_NUMBER(p->coins, 0, 999, "games.%s.player%d.coins", slot, n);
            ADD_NUMBER(p->lives, 0, 255, "games.%s.player%d.lives", slot, n);
            ADD_NUMBER(p->stars, 0, 13, "games.%s.player%d.awards", slot, n);
            ADD_WORD(p->ship, k_ship, "games.%s.player%d.ship", slot, n);
            ADD_NUMBER(p->shields, 0, 255, "games.%s.player%d.shields", slot, n);
            ADD_NUMBER(p->firewalls, 0, 255, "games.%s.player%d.firewalls", slot, n);
            ADD_NUMBER(p->weapon, 0, 8, "games.%s.player%d.weapon", slot, n);
            ADD_NUMBER(p->ammo, 0, 255, "games.%s.player%d.shots", slot, n);
            ADD_NUMBER(p->weapon2, 0, 8, "games.%s.player%d.second_weapon", slot, n);
            ADD_NUMBER(p->ammo2, 0, 255, "games.%s.player%d.second_shots", slot, n);
        }
    }
}

/* ---------------------------------------------------------------- one value */

static int32_t value_of(const field *f)
{
    uint16_t two;
    int32_t four;
    if (f->bytes == 1)
        return *(const uint8_t *)f->at;
    memcpy(&two, f->at, sizeof two);
    if (f->bytes == 2)
        return two;
    memcpy(&four, f->at, sizeof four);
    return four;
}

static void set_value(const field *f, int32_t v)
{
    const uint8_t one = (uint8_t)v;
    const uint16_t two = (uint16_t)v;
    memcpy(f->at, f->bytes == 1 ? (const void *)&one : f->bytes == 2 ? (const void *)&two : (const void *)&v, f->bytes);
}

static void take(void *to, const json_value *v)
{
    table *t = to;
    int i = 0;
    while (i < t->count && strcmp(t->f[(t->next + i) % t->count].path, v->path))      /* mostly the next one */
        i++;
    if (i == t->count)
        return;
    const field *f = &t->f[(t->next + i) % t->count];
    t->next = (t->next + i + 1) % t->count;
    if (f->kind == TEXT) {
        if (v->kind == JSON_WORD)
            snprintf(f->at, f->bytes, "%s", v->word);
    } else if (f->kind == WORD_OF) {
        for (int32_t k = 0; v->kind == JSON_WORD && k <= f->most; k++)
            if (!strcmp(f->words[k], v->word))
                set_value(f, k);
    } else if (v->kind == (f->kind == TRUTH ? JSON_TRUTH : JSON_NUMBER) && v->number >= f->least && v->number <= f->most)
        set_value(f, v->number);
}

static size_t to_json(const table *t, char *out, size_t size)
{
    json_out j;
    json_begin(&j, out, size);
    for (int i = 0; i < t->count; i++) {
        const field *f = &t->f[i];
        if (f->kind == TEXT)
            json_word(&j, f->path, f->at);
        else if (f->kind == TRUTH)
            json_truth(&j, f->path, value_of(f) != 0);
        else if (f->kind == WORD_OF)
            json_word(&j, f->path, f->words[value_of(f) <= f->most ? value_of(f) : 0]);
        else
            json_number(&j, f->path, value_of(f));
    }
    return json_end(&j);
}

/* ---------------------------------------------------------------- both forms */

static uint8_t at_most(uint8_t v, uint8_t most, uint8_t otherwise) { return v <= most ? v : otherwise; }

/* Every value is in its range already, or was in the old save; what is left is what they mean together. */
static void tidy(n2o_menu *m)
{
    m->options.lens = at_most(m->options.lens, N2O_LENS_WIDE, 0);
    m->options.roll_locked = m->options.roll_locked != 0;
    m->options.random_eggs = m->options.random_eggs != 0;
    m->options.selectable = m->options.selectable != 0;
    m->difficulty = at_most(m->difficulty, N2O_EASY, 0);
    m->fifth_found = m->ship_count == 5;    /* so far only what the files say was found */
    n2o_ships_count(m);
    m->music_volume = at_most(m->music_volume, MENU_VOLUME_MAX, MENU_VOLUME_MAX);
    m->effect_volume = at_most(m->effect_volume, MENU_VOLUME_MAX, MENU_VOLUME_MAX);
    m->ambient_volume = at_most(m->ambient_volume, MENU_VOLUME_MAX, MENU_VOLUME_MAX);
    m->mono = m->mono != 0;
    m->rumble = m->rumble != 0;
    m->wide_800 = m->wide_800 != 0;
    m->aa_2x = m->aa_2x != 0;
    m->help = m->help != 0;
    m->old_textures = m->old_textures != 0;
    m->old_models = m->old_models != 0;
    m->old_walls = m->old_walls != 0;
    m->old_motion = m->old_motion != 0;
    m->music_choice = at_most(m->music_choice, 11, 0);
    m->depth = at_most(m->depth, MENU_DEPTH_MAX, MENU_DEPTH_MAX / 2);
    m->best_stage = m->best_stage < 1 ? 1 : m->best_stage > MENU_STAGES ? MENU_STAGES : m->best_stage;
    for (int who = 0; who < 2; who++) {
        m->setup[who] = at_most(m->setup[who], MENU_SETUPS - 1, 0);
        for (int b = 0; b < 12; b++)
            m->own_setup[who][b] = at_most(m->own_setup[who][b] & 15, 11, 0);
        for (int i = 0; i < 4; i++)
            m->paint[who][i] &= i < 3 ? 63 : 0x8F;
    }
    for (int i = 0; i < MENU_SCORES; i++) {
        n2o_score_line *line = &m->scores[i];
        const int32_t above = i ? m->scores[i - 1].score : 9999999;
        line->score = line->score < 0 ? 0 : line->score > above ? above : line->score;
        line->name[NAME_LETTERS] = '\0';
        for (int c = 0; c < NAME_LETTERS; c++)
            if (line->name[c] && (line->name[c] < 'A' || line->name[c] > 'Z'))
                line->name[c] = '\0';
    }
}

static void to_other(const n2o_menu *m, other *o)
{
    const uint8_t *a = m->net.address;
    memset(o, 0, sizeof *o);
    o->version = SETTINGS_VERSION;
    snprintf(o->address, sizeof o->address, "%d.%d.%d.%d", a[0], a[1], a[2], a[3]);
    o->fifth_ship = m->fifth_found;
    for (int i = 0; i < MENU_SCORES; i++)
        o->level[i] = (uint8_t)(m->scores[i].stage < MENU_STAGES ? m->scores[i].stage + 1 : 1);
    for (int who = 0; who < 2; who++) {
        o->painted[who] = (m->paint[who][3] & 0x80) != 0;
        o->pattern[who] = m->paint[who][3] & 15;
    }
}

static void from_other(n2o_menu *m, const other *o)
{
    unsigned a[4];
    char more;
    if (sscanf(o->address, "%3u.%3u.%3u.%3u%c", &a[0], &a[1], &a[2], &a[3], &more) == 4 && a[0] < 256 && a[1] < 256 && a[2] < 256 && a[3] < 256)
        for (int i = 0; i < 4; i++)
            m->net.address[i] = (uint8_t)a[i];
    m->ship_count = o->fifth_ship ? 5 : 4;
    for (int i = 0; i < MENU_SCORES; i++)
        m->scores[i].stage = (uint8_t)(o->level[i] - 1);
    for (int who = 0; who < 2; who++)
        m->paint[who][3] = (uint8_t)((o->painted[who] ? 0x80 : 0) | o->pattern[who]);
}

/* ---------------------------------------------------------------- the files */

static uint32_t kept[2];                    /* what is in each file, so that nothing is written twice; 0: not known */

static uint32_t sum_of(const char *text, size_t size)
{
    uint32_t sum = 2166136261u;
    for (size_t i = 0; i < size; i++)
        sum = (sum ^ (uint8_t)text[i]) * 16777619u;
    return sum ? sum : 1;
}

typedef void (*lister)(table *, n2o_menu *, other *);
static const struct { const char *name, *bad; lister list; } k_file[2] = { { SETTINGS, SETTINGS ".bad", settings }, { SAVES, SAVES ".bad", saves } };

static bool write_file(int which, const n2o_menu *m, char *text)
{
    static n2o_menu copy;                   /* the lists point into it; too large for the 3DS's stack */
    other o;
    table t = { .f = malloc(FIELDS_MOST * sizeof(field)), .next = -1 };
    if (!t.f)
        return false;
    copy = *m;
    to_other(&copy, &o);
    k_file[which].list(&t, &copy, &o);
    const size_t size = to_json(&t, text, FILE_MOST);
    free(t.f);
    const uint32_t sum = size ? sum_of(text, size) : 0;
    if (size && sum == kept[which])
        return true;
    const bool good = size && plat_save_write(k_file[which].name, text, size);
    kept[which] = good ? sum : 0;
    if (!good)
        plat_log("%s could not be written: what is in it will be lost", k_file[which].name);
    return good;
}

bool n2o_save_write(const n2o_menu *m, const n2o_game *g)
{
    (void)g;
    char *text = malloc(FILE_MOST);
    const bool one = text && write_file(0, m, text), two = text && write_file(1, m, text);
    free(text);
    return one && two;
}

static n2o_save_state read_file(int which, n2o_menu *m, other *o)
{
    size_t size = 0;
    char *text = plat_save_load(k_file[which].name, &size);
    table t = { .f = text ? malloc(FIELDS_MOST * sizeof(field)) : NULL };
    n2o_save_state state = N2O_SAVE_NONE;
    kept[which] = 0;
    if (t.f) {
        k_file[which].list(&t, m, o);
        state = json_read(text, size, take, &t) ? N2O_SAVE_GOOD : N2O_SAVE_DAMAGED;
        if (state == N2O_SAVE_GOOD)
            kept[which] = sum_of(text, size);
        else {
            plat_log("%s cannot be read: put aside as %s", k_file[which].name, k_file[which].bad);
            plat_save_write(k_file[which].bad, text, size);
        }
    }
    free(t.f);
    free(text);
    return state;
}

/* What nobody had changed follows the new first values. */
static void new_defaults(n2o_menu *m)
{
    enum { OLD_VOLUME = 22, OLD_DEPTH = 7 };
    m->music_volume = m->music_volume == OLD_VOLUME ? MENU_MUSIC : m->music_volume;
    m->effect_volume = m->effect_volume == OLD_VOLUME ? MENU_EFFECTS : m->effect_volume;
    m->depth = m->depth == OLD_DEPTH ? MENU_DEPTH_MAX : m->depth;
}

/* False: nothing was there, and the defaults stay. */
bool n2o_save_read(n2o_menu *m, n2o_game *g)
{
    other o;
    (void)g;
    to_other(m, &o);
    o.version = 1;                          /* a file without it is older */
    const n2o_save_state one = read_file(0, m, &o), two = read_file(1, m, &o);
    if (one == N2O_SAVE_GOOD && o.version < 2)
        new_defaults(m);
    from_other(m, &o);
    const bool old = one == N2O_SAVE_NONE && two == N2O_SAVE_NONE && n2o_save_read_old(m);
    m->save_problem = one == N2O_SAVE_DAMAGED || two == N2O_SAVE_DAMAGED ? N2O_SAVE_DAMAGED : one == N2O_SAVE_NONE && two == N2O_SAVE_NONE && !old ? N2O_SAVE_NONE : N2O_SAVE_GOOD;
    tidy(m);
    n2o_page_ship_paint(m);
    if (old)
        plat_log("the save of an older version was taken over");
    if (old || m->save_problem != N2O_SAVE_GOOD)            /* also at the first start: there is something to look at */
        n2o_save_write(m, g);
    return m->save_problem != N2O_SAVE_NONE;
}
