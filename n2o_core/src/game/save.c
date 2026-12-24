/* Module 7: the one save, "n2o.sav", in place of the original's memory-card pages. It holds the options, the high
 * scores, the opened levels, the ships with their paint and the controller set-ups; no game in progress.
 *
 * Little-endian, field by field, never a struct: "N2OS", u16 version, u16 size of the fields, the fields in the order of
 * `fields`, zeros, and at byte 508 the CRC-32 of everything before it. Always 512 bytes, because platform.h can only read
 * a file whose size is known. It also cannot tell a missing file from one cut short, so "n2o.has", one byte, says that
 * there should be a save. */
#include "menu_local.h"

#include <string.h>

#define NAME "n2o.sav"
#define MARK "n2o.has"
enum { MAGIC = 0x534F324E, VERSION = 4, HEAD = 8, NAME_LETTERS = 3, FIELDS = 132, SIZE = 512, BODY = SIZE - 4 };
_Static_assert(HEAD + FIELDS <= BODY, "room for the fields");
/* The size of the fields of each version. New ones go to the end of `fields`, and the version goes up: an older save then
 * leaves them at their defaults, and an older program says that the save is a newer one instead of throwing it away. */
static const uint16_t k_fields[VERSION + 1] = { 0, 116, 120, 124, FIELDS };

/* Reads or writes, so both always agree. */
typedef struct { uint8_t *at; bool writing; } stream;

static uint32_t number(stream *s, uint32_t value, int bytes)
{
    uint32_t read = 0;
    for (int i = 0; i < bytes; i++) {
        if (s->writing)
            s->at[i] = (uint8_t)(value >> 8 * i);
        read |= (uint32_t)s->at[i] << 8 * i;
    }
    s->at += bytes;
    return read;
}
static void byte(stream *s, uint8_t *v) { *v = (uint8_t)number(s, *v, 1); }

static void fields(stream *s, n2o_menu *m, uint32_t version)
{
    uint8_t *const options[] = { &m->options.lens, &m->options.roll_locked, &m->options.random_eggs, &m->options.selectable,
        &m->difficulty, &m->ship[0], &m->ship[1], &m->ship_count, &m->music_volume, &m->effect_volume, &m->ambient_volume,
        &m->mono, &m->rumble, &m->music_choice, &m->help, &m->depth, &m->setup[0], &m->setup[1] };
    for (size_t i = 0; i < sizeof options / sizeof options[0]; i++)
        byte(s, options[i]);
    m->best_stage = (int16_t)number(s, (uint32_t)m->best_stage, 2);
    for (int who = 0; who < 2; who++)
        for (int b = 0; b < 12; b++)
            byte(s, &m->own_setup[who][b]);
    for (int i = 0; i < MENU_SCORES; i++) {
        n2o_score_line *line = &m->scores[i];
        line->score = (int32_t)number(s, (uint32_t)line->score, 4);
        byte(s, &line->stage);
        byte(s, &line->ship);
        for (int c = 0; c < NAME_LETTERS; c++)
            line->name[c] = (char)number(s, (uint8_t)line->name[c], 1);
    }
    if (version < 2)
        return;
    uint8_t *const look[] = { &m->old_textures, &m->old_models, &m->old_walls, &m->old_motion };
    for (size_t i = 0; i < sizeof look / sizeof look[0]; i++)
        byte(s, look[i]);
    if (version < 3)
        return;
    for (int i = 0; i < 4; i++)
        byte(s, &m->net.address[i]);        /* the last one a network game was looked for at */
    if (version < 4)
        return;
    for (int who = 0; who < 2; who++)
        for (int i = 0; i < 4; i++)
            byte(s, &m->paint[who][i]);
}

static uint32_t crc32(const uint8_t *data, size_t size)
{
    uint32_t crc = ~0u;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
    }
    return ~crc;
}

static uint8_t at_most(uint8_t v, uint8_t most, uint8_t otherwise) { return v <= most ? v : otherwise; }

/* A good checksum does not make a value sensible: an older program may have written it. */
static void tidy(n2o_menu *m)
{
    m->options.lens = at_most(m->options.lens, N2O_LENS_WIDE, 0);
    m->options.roll_locked = m->options.roll_locked != 0;
    m->options.random_eggs = m->options.random_eggs != 0;
    m->options.selectable = m->options.selectable != 0;
    m->difficulty = at_most(m->difficulty, N2O_EASY, 0);
    m->ship_count = m->ship_count == 5 ? 5 : 4;
    m->music_volume = at_most(m->music_volume, MENU_VOLUME_MAX, MENU_VOLUME_MAX);
    m->effect_volume = at_most(m->effect_volume, MENU_VOLUME_MAX, MENU_VOLUME_MAX);
    m->ambient_volume = at_most(m->ambient_volume, MENU_VOLUME_MAX, MENU_VOLUME_MAX);
    m->mono = m->mono != 0;
    m->rumble = m->rumble != 0;
    m->help = m->help != 0;
    m->old_textures = m->old_textures != 0;
    m->old_models = m->old_models != 0;
    m->old_walls = m->old_walls != 0;
    m->old_motion = m->old_motion != 0;
    m->music_choice = at_most(m->music_choice, 11, 0);
    m->depth = at_most(m->depth, MENU_DEPTH_MAX, MENU_DEPTH_MAX / 2);
    m->best_stage = m->best_stage < 1 ? 1 : m->best_stage > MENU_STAGES ? MENU_STAGES : m->best_stage;
    for (int who = 0; who < 2; who++) {
        m->ship[who] = at_most(m->ship[who], (uint8_t)(m->ship_count - 1), 0);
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

bool n2o_save_write(const n2o_menu *m, const n2o_game *g)
{
    (void)g;
    uint8_t data[SIZE] = { 0 }, mark = 0;
    n2o_menu copy = *m;
    stream s = { data, true };
    number(&s, MAGIC, 4);
    number(&s, VERSION, 2);
    number(&s, FIELDS, 2);
    fields(&s, &copy, VERSION);
    if (s.at != data + HEAD + FIELDS) {
        plat_log("%s: %d bytes of fields, not %d", NAME, (int)(s.at - data) - HEAD, FIELDS);
        return false;
    }
    s.at = data + BODY;
    number(&s, crc32(data, BODY), 4);
    const bool good = plat_save_write(NAME, data, sizeof data);
    if (good && !plat_save_read(MARK, &mark, 1)) {
        mark = 1;
        plat_save_write(MARK, &mark, 1);
    }
    if (!good)
        plat_log("%s could not be written: options and scores will be lost", NAME);
    return good;
}

/* What is wrong with the first bytes of the file. */
static n2o_save_state look(const uint8_t *data, uint32_t *version_out)
{
    stream s = { (uint8_t *)(uintptr_t)data, false };
    const uint32_t magic = number(&s, 0, 4), version = number(&s, 0, 2), size = number(&s, 0, 2);
    *version_out = version;
    if (magic != MAGIC || !version)
        return N2O_SAVE_DAMAGED;
    s.at = (uint8_t *)(uintptr_t)data + BODY;
    if (number(&s, 0, 4) != crc32(data, BODY))
        return N2O_SAVE_DAMAGED;
    return version > VERSION ? N2O_SAVE_NEWER : size == k_fields[version] ? N2O_SAVE_GOOD : N2O_SAVE_DAMAGED;
}

/* False: nothing usable. The defaults stay, and a damaged file is replaced at once; one of a newer program is left
 * alone until something new is worth saving. */
bool n2o_save_read(n2o_menu *m, n2o_game *g)
{
    (void)g;
    uint8_t data[SIZE], mark;
    uint32_t version = 0;
    if (!plat_save_read(NAME, data, sizeof data))
        m->save_problem = plat_save_read(MARK, &mark, 1) ? N2O_SAVE_DAMAGED : N2O_SAVE_NONE;
    else
        m->save_problem = (uint8_t)look(data, &version);
    if (m->save_problem == N2O_SAVE_GOOD) {
        stream s = { data + HEAD, false };
        fields(&s, m, version);
        tidy(m);
        n2o_page_ship_paint(m);
        return true;
    }
    if (m->save_problem == N2O_SAVE_DAMAGED) {
        plat_log("%s is damaged: starting with a new one", NAME);
        n2o_save_write(m, g);
    } else if (m->save_problem == N2O_SAVE_NEWER)
        plat_log("%s was made by a newer version and is not used", NAME);
    return false;
}
