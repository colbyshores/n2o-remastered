/* Module 6: which version of a detailed model is drawn: by its size on the screen, with a margin so that it does not
 * change to and fro, and with a limit on how many are near at once (SPEC.md 5.7). */
#include "view_local.h"

#include <stdlib.h>
#include <string.h>

#define MARGIN 1.15f                        /* a size must pass its threshold by this much before the version changes */

static n2o_lods lods;
static bool lods_set;
static struct { uint8_t serial, level, known; } memory[2][N2O_OBJECTS];

/* ---------------------------------------------------------------- the setting */

/* On the 3DS a usual insect is 64 pixels wide six rings ahead, 32 at thirteen, and 20 where the tunnel is black. */
n2o_lods n2o_lod_default(bool small_screen)
{
    return small_screen ? (n2o_lods){ { { 1200, 600, 300 }, { 64, 32 }, 8 }, { { 1200, 600, 300 }, { 64, 32 }, 4 } }
                        : (n2o_lods){ { { 1200, 1200, 600 }, { 200, 100 }, 255 }, { { 1200, 1200, 600 }, { 200, 100 }, 255 } };
}

/* A number at *at; `most` is the largest that is sensible. */
static bool number(const char **at, long most, uint16_t *out)
{
    char *end;
    if (**at < '0' || **at > '9')
        return false;
    const long v = strtol(*at, &end, 10);
    *at = end;
    *out = (uint16_t)v;
    return v <= most;
}

static bool read_chain(const char **at, n2o_lod_chain *c)
{
    if (**at >= '0' && **at <= '9') {
        int n = 0;
        do
            if (n == 3 || !number(at, 20000, &c->triangles[n++]))
                return false;
        while (**at == '/' && (*at)++);
        for (; n < 3; n++)
            c->triangles[n] = c->triangles[n - 1];
    }
    if (**at == ':') {
        (*at)++;
        if (!number(at, 4096, &c->pixels[0]) || *(*at)++ != '/' || !number(at, 4096, &c->pixels[1]) || c->pixels[1] > c->pixels[0])
            return false;
    }
    if (**at == 'x') {
        uint16_t most;
        (*at)++;
        if (!number(at, 255, &most))
            return false;
        c->most_near = (uint8_t)most;
    }
    return true;
}

bool n2o_lod_parse(const char *text, n2o_lods *out)
{
    n2o_lods read = *out;
    if (!text || !read_chain(&text, &read.normal) || (*text == ',' && (text++, !read_chain(&text, &read.boss))) || *text)
        return false;
    *out = read;
    return true;
}

void n2o_lod_set(const n2o_lods *now)
{
    lods = *now;
    lods_set = true;
}
void n2o_lod_start(bool small_screen)
{
    if (!lods_set)
        lods = n2o_lod_default(small_screen);
}
const n2o_lods *n2o_lod_now(void) { return &lods; }
void n2o_lod_forget(void) { memset(memory, 0, sizeof memory); }

/* ---------------------------------------------------------------- near, middle or far */

static int level_of(const n2o_lod_chain *c, float pixels) { return pixels >= (float)c->pixels[0] ? LOD_NEAR : pixels >= (float)c->pixels[1] ? LOD_MIDDLE : LOD_FAR; }

uint8_t n2o_lod_alone(bool boss, float pixels) { return LOD_CODE(boss, level_of(boss ? &lods.boss : &lods.normal, pixels)); }

/* `wanted` from the nearest to the farthest. Those that are near already stay so before others may join them. */
void n2o_lod_choose(int view, const lod_wish *wanted, int count, uint8_t *code)
{
    int left[2] = { lods.normal.most_near, lods.boss.most_near };
    uint8_t level[N2O_OBJECTS];
    for (int i = 0; i < count; i++) {
        const lod_wish *w = &wanted[i];
        const n2o_lod_chain *c = w->boss ? &lods.boss : &lods.normal;
        const bool known = memory[view][w->slot].known && memory[view][w->slot].serial == w->serial;
        level[i] = (uint8_t)level_of(c, w->pixels);
        if (known) {
            const int old = memory[view][w->slot].level, least = level_of(c, w->pixels * MARGIN), most = level_of(c, w->pixels / MARGIN);
            level[i] = (uint8_t)(old < least ? least : old > most ? most : old);
            if (level[i] == LOD_NEAR && old == LOD_NEAR && left[w->boss]) {
                left[w->boss]--;
                level[i] = LOD_NEAR_KEPT;
            }
        }
    }
    for (int i = 0; i < count; i++) {
        const lod_wish *w = &wanted[i];
        if (level[i] == LOD_NEAR && !left[w->boss])
            level[i] = LOD_MIDDLE;
        else if (level[i] == LOD_NEAR)
            left[w->boss]--;
        else if (level[i] == LOD_NEAR_KEPT)
            level[i] = LOD_NEAR;
        memory[view][w->slot].serial = w->serial;
        memory[view][w->slot].level = level[i];
        memory[view][w->slot].known = 1;
        code[i] = LOD_CODE(w->boss, level[i]);
    }
}

/* ---------------------------------------------------------------- the version for it */

static float ratio(float a, float b) { return a > b ? a / b : b / a; }

const art_lod *n2o_lod_mesh(const art_model *m, uint8_t code)
{
    const int level = (code - 1) % 3;
    const n2o_lod_chain *c = code > 3 ? &lods.boss : &lods.normal;
    if (!m->hd || !code || !c->triangles[level])
        return NULL;
    /* The versions are made for whole insects of 1200, 600 and 300. A part of one, such as a leg, has the same steps with
     * fewer triangles, so its numbers are read as if it were whole. */
    const art_hd *hd = m->hd;
    const float wanted = (float)c->triangles[level], third = hd->lods >= 3 ? (float)hd->lod[hd->lods - 3].index_count / 3.0f : 0.0f;
    const float whole = third > 0.0f && third < 900.0f ? 1200.0f / third : 1.0f;
    const art_lod *best = NULL;
    float least = ratio(wanted, (float)m->index_count / 3.0f * whole);          /* the original mesh is one of them */
    for (int i = 0; i < hd->lods; i++) {
        const float r = hd->lod[i].mesh ? ratio(wanted, (float)hd->lod[i].index_count / 3.0f * whole) : 1e9f;
        if (r <= least) {
            least = r;
            best = &hd->lod[i];
        }
    }
    return best;
}
