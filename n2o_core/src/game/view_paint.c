/* Module 6: the ships in the colours of their players. The disc's ships are painted in pure red, pure yellow and pure
 * blue-green, which are only marks for three colours that the player chooses, and carry a picture that is one of 16 patterns
 * (8006CF4C). A painted ship is a model of its own here, made when a player needs it and again when he chooses other paint. */
#include "view_local.h"

#include <stdlib.h>
#include <string.h>

enum { COLORS = 64, PATTERNS = 16, SHIP_PICTURE = 204 };                         /* the picture that a pattern replaces */
/* 800909EC, 800909F0: for the marks blue-green, red and yellow, then the pattern. */
static const uint8_t k_paint[2][4] = { { 0x02, 0x1E, 0x2E, 0 }, { 0x3C, 0x0B, 0x32, 0 } };
/* Patterns of 64 x 64, at 576,0 to 703,127 of the video memory. The disc's models name one of 32 x 32, which the original
 * used only where 800903C4 is 0, and it is 1. */
static const uint16_t k_pattern[PATTERNS] = { 26, 34, 35, 36, 37, 38, 39, 40, 41, 27, 28, 29, 30, 31, 32, 33 };
static const uint8_t k_ship[N2O_SHIPS] = { 0x02, 0x5B, 0x5C, 0x5D, 0x82 };       /* 80090020 */

static struct { uint8_t wanted[2][4], made[2][N2O_SHIPS][4]; bool chosen; } paint;

const uint8_t *n2o_paint_of(int who)
{
    if (!paint.chosen)
        memcpy(paint.wanted, k_paint, sizeof paint.wanted);
    paint.chosen = true;
    return paint.wanted[who & 1];
}

void n2o_paint_choose(int who, const uint8_t colors[4])
{
    n2o_paint_of(who);
    for (int i = 0; i < 3; i++)
        paint.wanted[who & 1][i] = colors[i] & (COLORS - 1);
    paint.wanted[who & 1][3] = colors[3] & (PATTERNS - 1);
}

uint32_t n2o_paint_color(int number)        /* 80083F20, 0xBBGGRR; the paint shop counts from the end */
{
    const uint32_t *colors = n2o_the_art.ship_colors;
    return colors ? colors[(COLORS - 1 - number) & (COLORS - 1)] & 0xFFFFFFu : 0x808080u;
}

int n2o_paint_pattern(int number) { return k_pattern[number & (PATTERNS - 1)]; }

int n2o_ship_model(int who, int ship)
{
    const int base = k_ship[ship >= 0 && ship < N2O_SHIPS ? ship : 0], own = ART_SHIPS + (who & 1) * N2O_SHIPS + (ship >= 0 && ship < N2O_SHIPS ? ship : 0);
    return n2o_the_art.model[own].mesh ? own : base;
}

/* 8006CF4C from 8006D24C on: how bright a mark is stays, 128 is the chosen colour itself. */
static void paint_vertex(uint8_t c[4], const uint32_t colors[3])
{
    const int r = c[0], g = c[1], b = c[2];
    const int mark = !r && g == b ? 0 : r && !g && !b ? 1 : r && !b && r == g ? 2 : -1, by = r ? r : g;
    for (int i = 0; mark >= 0 && i < 3; i++) {
        const int v = (int)(colors[mark] >> 8 * i & 255u) * by >> 7;
        c[i] = (uint8_t)(v > 255 ? 255 : v);
    }
}

static void free_ship(art_model *m)
{
    if (m->mesh)
        rd_mesh_destroy(m->mesh);
    free((void *)(uintptr_t)m->vertices);
    free((void *)(uintptr_t)m->ranges);
    memset(m, 0, sizeof *m);
}

static void make_ship(const art_model *from, art_model *to, const uint8_t with[4])
{
    n2o_vertex *v = from->mesh ? malloc(from->vertex_count * sizeof *v) : NULL;
    n2o_model_range *ranges = v ? malloc(from->range_count * sizeof *ranges) : NULL;
    if (!ranges) {
        free(v);
        return;
    }
    const uint32_t colors[3] = { n2o_paint_color(with[0]), n2o_paint_color(with[1]), n2o_paint_color(with[2]) };
    memcpy(v, from->vertices, from->vertex_count * sizeof *v);
    memcpy(ranges, from->ranges, from->range_count * sizeof *ranges);
    for (int i = 0; i < from->vertex_count; i++)
        paint_vertex(v[i].color, colors);
    for (int r = 0; r < from->range_count; r++)
        if (ranges[r].image == SHIP_PICTURE)
            ranges[r].image = (uint16_t)n2o_paint_pattern(with[3]);
    *to = *from;                            /* the indices stay in the pack; a ship has no lines and no moving parts */
    to->hd = NULL;
    to->group = NULL;
    to->lines = NULL;
    to->line_count = 0;
    to->vertices = v;
    to->ranges = ranges;
    to->mesh = rd_mesh_create(v, from->vertex_count, to->indices, to->index_count);
}

void n2o_paint_ship(int who, int ship)
{
    if (!n2o_the_art.ship_colors || ship < 0 || ship >= N2O_SHIPS)
        return;
    const uint8_t *with = n2o_paint_of(who);
    art_model *own = &n2o_the_art.model[ART_SHIPS + (who & 1) * N2O_SHIPS + ship];
    if (own->mesh && !memcmp(paint.made[who & 1][ship], with, 4))
        return;
    free_ship(own);
    make_ship(&n2o_the_art.model[k_ship[ship]], own, with);
    memcpy(paint.made[who & 1][ship], with, 4);
}

void n2o_paint_free(void)
{
    for (int i = ART_SHIPS; i < ART_ALL; i++)
        free_ship(&n2o_the_art.model[i]);
}
