/* Module 7: "n2o.sav", the save of the versions before settings.json. It is only read, once, when there is no newer save.
 *
 * Little-endian, field by field: "N2OS", u16 version, u16 size of the fields, the fields in the order of `fields`, zeros, and at
 * byte 508 the CRC-32 of everything before it. Always 512 bytes. */
#include "menu_local.h"

enum { MAGIC = 0x534F324E, VERSION = 4, HEAD = 8, NAME_LETTERS = 3, SIZE = 512, BODY = SIZE - 4 };
/* The size of the fields of each version: later ones had more at the end. */
static const uint16_t k_fields[VERSION + 1] = { 0, 116, 120, 124, 132 };

typedef struct { const uint8_t *at; } stream;

static uint32_t number(stream *s, int bytes)
{
    uint32_t read = 0;
    for (int i = 0; i < bytes; i++)
        read |= (uint32_t)s->at[i] << 8 * i;
    s->at += bytes;
    return read;
}
static void byte(stream *s, uint8_t *v) { *v = (uint8_t)number(s, 1); }

static void fields(stream *s, n2o_menu *m, uint32_t version)
{
    uint8_t *const options[] = { &m->options.lens, &m->options.roll_locked, &m->options.random_eggs, &m->options.selectable,
        &m->difficulty, &m->ship[0], &m->ship[1], &m->ship_count, &m->music_volume, &m->effect_volume, &m->ambient_volume,
        &m->mono, &m->rumble, &m->music_choice, &m->help, &m->depth, &m->setup[0], &m->setup[1] };
    for (size_t i = 0; i < sizeof options / sizeof options[0]; i++)
        byte(s, options[i]);
    m->best_stage = (int16_t)number(s, 2);
    for (int who = 0; who < 2; who++)
        for (int b = 0; b < 12; b++)
            byte(s, &m->own_setup[who][b]);
    for (int i = 0; i < MENU_SCORES; i++) {
        n2o_score_line *line = &m->scores[i];
        line->score = (int32_t)number(s, 4);
        byte(s, &line->stage);
        byte(s, &line->ship);
        for (int c = 0; c < NAME_LETTERS; c++)
            line->name[c] = (char)number(s, 1);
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

static bool good(const uint8_t *data, uint32_t *version_out)
{
    stream s = { data };
    const uint32_t magic = number(&s, 4), version = number(&s, 2), size = number(&s, 2);
    *version_out = version;
    if (magic != MAGIC || !version || version > VERSION || size != k_fields[version])
        return false;
    s.at = data + BODY;
    return number(&s, 4) == crc32(data, BODY);
}

/* The values are as they were written: the caller puts right what makes no sense. */
bool n2o_save_read_old(n2o_menu *m)
{
    uint8_t data[SIZE];
    uint32_t version = 0;
    if (!plat_save_read("n2o.sav", data, sizeof data) || !good(data, &version))
        return false;
    stream s = { data + HEAD };
    fields(&s, m, version);
    return true;
}
