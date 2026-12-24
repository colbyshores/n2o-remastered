/* The probe's proof on a PC, run by every build. It executes the compiled shaders (.shbin) instruction by instruction in
 * the PICA200's 24-bit floats on the probe's own meshes and compares the triangles that come out:
 *   D with B and H with F (same surface), E with C (nearly), G with F worked out at every vertex;
 *   cracks: a side shared by two panels must have the same end points to the bit in both, in every arm.
 * It also checks that no output is left out or written twice between two vertices (a console can hang on that) and
 * writes paper.h, the instruction counts for the estimate in the probe's report.
 *
 *   host_check tess.pak SHADER_DIR paper.h */
#include "scene.h"

#include "n2o/platform.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

void plat_log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
}
void* tess_alloc(size_t bytes) { return malloc(bytes); }
void tess_free(void* memory) { free(memory); }
n2o_texture tess_texture(const n2o_pack* pack, int number) { (void)pack; return (n2o_texture)(number + 1); }

/* ---- the shader unit ---- */

typedef struct { float v[4]; } reg;
typedef struct {
    uint32_t code[4096], desc[128];
    int words;
    struct { int entry; reg constant[96]; bool is_constant[96]; char name[48][24]; int at[48], names; int outputs; } stage[2];
    int stages;
} shader;

static uint32_t word(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Sign, 7 bits of exponent, 16 of mantissa. Whether the hardware rounds or cuts is not known: both are run. */
static bool cut_bits;
static float f24(float x)
{
    if (x == 0.0f || !isfinite(x))
        return x;
    union { float f; uint32_t u; } a = { x };
    a.u = cut_bits ? a.u & ~127u : (a.u + 64u) & ~127u;
    const int e = (int)(a.u >> 23 & 255) - 127;
    return e < -62 ? 0.0f : a.f;
}
static float from24(uint32_t v)
{
    if (!(v & 0x7FFFFF))
        return 0.0f;
    union { uint32_t u; float f; } a = { (v >> 23 & 1) << 31 | ((v >> 16 & 127) + 64) << 23 | (v & 0xFFFF) << 7 };
    return a.f;
}

/* A program of arms.shbin: its vertex stage and its geometry stage, or -1. */
static bool load(shader* s, const char* dir, int vertex, int geometry)
{
    static uint8_t d[65536];
    char path[512];
    snprintf(path, sizeof path, "%s/arms.shbin", dir);
    FILE* f = fopen(path, "rb");
    const size_t size = f ? fread(d, 1, sizeof d, f) : 0;
    if (f)
        fclose(f);
    memset(s, 0, sizeof *s);
    if (size < 32 || memcmp(d, "DVLB", 4)) {
        printf("%s is not a shader\n", path);
        return false;
    }
    const int all = (int)word(d + 4), wanted[2] = { vertex, geometry };
    s->stages = geometry < 0 ? 1 : 2;
    const uint8_t* p = d + 8 + 4 * all;
    if (vertex >= all || geometry >= all || word(p + 12) > sizeof s->code / 4 || word(p + 20) > sizeof s->desc / 4)
        return false;
    s->words = (int)word(p + 12);
    for (int i = 0; i < s->words; i++)
        s->code[i] = word(p + word(p + 8) + 4 * i);
    for (uint32_t i = 0; i < word(p + 20); i++)
        s->desc[i] = word(p + word(p + 16) + 8 * i);
    for (int g = 0; g < s->stages; g++) {
        const uint8_t* e = d + word(d + 8 + 4 * wanted[g]);
        if (e[6] != g || (!g && word(e + 12) > 512)) {      /* libctru sends no more than that to a vertex unit */
            printf("arms.shbin is not in the order of scene.h, or a vertex shader lies too far back in it\n");
            return false;
        }
        s->stage[g].entry = (int)word(e + 8);
        for (uint32_t i = 0; i < word(e + 28); i++) {
            const uint8_t* c = e + word(e + 24) + 20 * i;
            if ((word(c) & 0xFFFF) != 2)
                continue;
            const int id = (int)(word(c) >> 16);
            s->stage[g].is_constant[id] = true;
            for (int n = 0; n < 4; n++)
                s->stage[g].constant[id].v[n] = from24(word(c + 4 + 4 * n));
        }
        for (uint32_t i = 0; i < word(e + 52) && s->stage[g].names < 48; i++) {
            const uint8_t* u = e + word(e + 48) + 8 * i;
            const int n = s->stage[g].names++;
            snprintf(s->stage[g].name[n], 24, "%s", (const char*)(e + word(e + 56) + word(u)));
            s->stage[g].at[n] = (int)(word(u + 4) & 0xFFFF);
        }
        s->stage[g].outputs = (int)word(e + 44);
    }
    return true;
}

typedef struct { reg out[16]; } vertex;
typedef struct {
    reg in[16], temp[16], uniform[96], out[16];
    uint32_t flags;                         /* boolean uniforms */
    int written[16];                        /* component masks since the last vertex */
    int instructions, emitted, triangles;
    int slot;
    bool primitive;
    vertex buffer[3], triangle[64][3];
    bool bad;
} unit;

static float pick(const reg* r, uint32_t sel, int n, bool minus)
{
    const float v = r->v[sel >> (6 - 2 * n) & 3];
    return minus ? -v : v;
}

static float times(float a, float b) { return a == 0.0f || b == 0.0f ? 0.0f : f24(a * b); }

static const reg* source(const unit* u, uint32_t id) { return id < 16 ? &u->in[id] : id < 32 ? &u->temp[id - 16] : &u->uniform[id - 32]; }

static void run(const shader* s, int stage, unit* u)
{
    memset(u->written, 0, sizeof u->written);
    u->instructions = u->emitted = u->triangles = 0;
    for (int pc = s->stage[stage].entry, steps = 0; steps < 4096; steps++) {
        const uint32_t w = s->code[pc++], op = w >> 26;
        u->instructions++;
        if (op == 0x22) {                                   /* end */
            for (int i = 0; stage == 0 && i < s->stage[0].outputs; i++)
                u->bad |= u->written[i] == 0;
            return;
        }
        if (op == 0x21)
            continue;
        if (op == 0x27) {                                   /* ifu */
            const int to = (int)(w >> 10 & 0xFFF);
            if (!(u->flags >> (w >> 22 & 15) & 1))
                pc = to;
            u->bad |= (w & 0xFF) != 0;                      /* no else in these shaders */
            continue;
        }
        if (op == 0x2B) {                                   /* setemit */
            u->slot = (int)(w >> 24 & 3);
            u->primitive = w >> 23 & 1;
            continue;
        }
        if (op == 0x2A) {                                   /* emit */
            for (int i = 0; i < 3; i++)
                u->bad |= u->written[i] != 15 && !(i == 2 && (u->written[i] & 12) == 12);
            memset(u->written, 0, sizeof u->written);
            memcpy(u->buffer[u->slot].out, u->out, sizeof u->out);
            u->emitted++;
            if (u->primitive)
                memcpy(u->triangle[u->triangles++], u->buffer, sizeof u->buffer);
            continue;
        }
        const bool mad = op >= 0x30, wide2 = op >= 0x38, late = op == 0x1A || op == 0x1B || op == 0x18;
        const uint32_t d = s->desc[mad ? w & 31 : w & 127];
        uint32_t id[3], to;
        if (mad) {
            id[0] = w >> 17 & 31;
            id[1] = wide2 ? w >> 10 & 127 : w >> 12 & 31;
            id[2] = wide2 ? w >> 5 & 31 : w >> 5 & 127;
            to = w >> 24 & 31;
            u->bad |= (w >> 22 & 3) != 0;
        } else {
            id[0] = late ? w >> 14 & 31 : w >> 12 & 127;
            id[1] = late ? w >> 7 & 127 : w >> 7 & 31;
            id[2] = 0;
            to = w >> 21 & 31;
            u->bad |= (w >> 19 & 3) != 0;
        }
        float a[4], b[4], c[4], r[4];
        for (int n = 0; n < 4; n++) {
            a[n] = pick(source(u, id[0]), d >> 5 & 255, n, d >> 4 & 1);
            b[n] = pick(source(u, id[1]), d >> 14 & 255, n, d >> 13 & 1);
            c[n] = pick(source(u, id[2]), d >> 23 & 255, n, d >> 22 & 1);
        }
        float dot = 0.0f;
        for (int n = 0; n < (op == 1 ? 3 : 4); n++)
            dot = f24(dot + times(a[n], b[n]));
        for (int n = 0; n < 4; n++)
            switch (mad ? 0x38 : op) {
            case 0x00: r[n] = f24(a[n] + b[n]); break;
            case 0x01: case 0x02: r[n] = dot; break;
            case 0x08: r[n] = times(a[n], b[n]); break;
            case 0x09: case 0x1A: r[n] = a[n] >= b[n] ? 1.0f : 0.0f; break;
            case 0x0A: case 0x1B: r[n] = a[n] < b[n] ? 1.0f : 0.0f; break;
            case 0x0B: r[n] = floorf(a[n]); break;
            case 0x0C: r[n] = a[n] > b[n] ? a[n] : b[n]; break;
            case 0x0D: r[n] = a[n] < b[n] ? a[n] : b[n]; break;
            case 0x0E: r[n] = f24(1.0f / a[0]); break;
            case 0x13: r[n] = a[n]; break;
            case 0x38: r[n] = f24(times(a[n], b[n]) + c[n]); break;
            default: r[n] = 0.0f; u->bad = true; break;
            }
        reg* out = to < 16 ? &u->out[to] : &u->temp[to - 16];
        for (int n = 0; n < 4; n++)
            if (d >> (3 - n) & 1)
                out->v[n] = r[n];
        if (to < 16) {
            u->bad |= (u->written[to] & d & 15) != 0;
            u->written[to] |= d & 15;
        }
    }
    u->bad = true;
}

static void give(const shader* s, unit* u, const char* name, const float (*rows)[4], int count)
{
    for (int i = 0; i < s->stage[0].names; i++)
        if (!strcmp(s->stage[0].name[i], name))
            for (int r = 0; r < count; r++)
                for (int n = 0; n < 4; n++)
                    u->uniform[s->stage[0].at[i] - 16 + r].v[n] = f24(rows[r][n]);
}

static void prepare(const shader* s, unit* v, unit* g, const tess_uniforms* t)
{
    memset(v, 0, sizeof *v);
    memset(g, 0, sizeof *g);
    const float black[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, all_rings[4] = { 0.0f, 0.0f, 0.0f, -1.0f };
    give(s, v, "mv", t->mv, 3);
    give(s, v, "proj", t->proj, 4);
    give(s, v, "origin", &t->origin, 1);
    give(s, v, "tint", &t->tint, 1);
    give(s, v, "tubefade", &t->tubefade, 1);
    give(s, v, "ring", &t->ring, 1);
    give(s, v, "farcol", &black, 1);
    give(s, v, "fade", &all_rings, 1);
    give(s, v, "bulge", &t->bulge, 1);
    give(s, v, "wavemul", &t->wavemul, 1);
    give(s, v, "waveadd", &t->waveadd, 1);
    give(s, v, "waveamp", &t->waveamp, 1);
    for (int i = 0; i < s->stage[0].names; i++)
        if (!strcmp(s->stage[0].name[i], "intube") && t->in_tube)
            v->flags |= 1u << (s->stage[0].at[i] - 0x78);
    for (int i = 0; i < 96; i++) {
        if (s->stage[0].is_constant[i])
            v->uniform[i] = s->stage[0].constant[i];
        if (s->stage[1].is_constant[i])
            g->uniform[i] = s->stage[1].constant[i];
    }
}

static void feed(unit* u, const float pos[3], const float uv[2], const uint8_t color[4], const int8_t ring[4], const int16_t* bulge)
{
    for (int n = 0; n < 4; n++) {
        u->in[0].v[n] = n < 3 ? f24(pos[n]) : 1.0f;
        u->in[1].v[n] = n < 2 ? f24(uv[n]) : n == 3 ? 1.0f : 0.0f;
        u->in[2].v[n] = (float)color[n];
        u->in[3].v[n] = (float)ring[n];
        u->in[4].v[n] = bulge ? f24((float)bulge[n]) : 0.0f;
    }
}

/* ---- the pictures as triangles ---- */

#define MAX_PANELS 400
typedef struct { vertex corner[3]; } triangle;
typedef struct { int count; triangle t[MAX_PANELS][32]; int each, panels, vertex_instructions, geometry_instructions, emitted, vertices; } drawn;

static shader game, patch2, patch4, wave, wave2;

/* The rasteriser's outputs in one order: position, colour, texture coordinates. */
static void draw(const tess_scene* s, tess_arm arm, const tess_camera* c, float disparity, drawn* out)
{
    static tess_list list;
    static unit v, g;
    static n2o_vertex rebuilt[TESS_REBUILD_VERTICES];
    static uint16_t indices[TESS_REBUILD_INDICES];
    const shader* sh = arm == ARM_D ? &patch2 : arm == ARM_E ? &patch4 : arm == ARM_G ? &wave : arm == ARM_H ? &wave2 : &game;
    const bool corners = sh->stages > 1;
    if (arm == ARM_F || arm == ARM_F_FINE) {
        tess_rebuild(s, c, arm == ARM_F_FINE, &list);
        tess_rebuild_copy(rebuilt, indices);
    } else
        tess_draws(s, arm, c, &list);
    memset(out, 0, sizeof *out);
    out->each = arm == ARM_A ? 2 : arm == ARM_C || arm == ARM_E ? 32 : 8;
    for (uint32_t i = 0; i < list.count; i++) {
        const n2o_draw* d = &list.draw[i];
        tess_uniforms t;
        tess_uniforms_of(s, c, d, disparity, &t);
        prepare(sh, &v, &g, &t);
        const uint32_t step = corners ? 4 : (uint32_t)out->each * 3;
        for (uint32_t at = 0; at < d->index_count && out->panels < MAX_PANELS; at += step, out->panels++) {
            triangle* to = out->t[out->panels];
            if (!corners) {
                const tess_mesh* mesh = tess_mesh_of(d->mesh);
                const n2o_vertex* from = d->mesh == TESS_REBUILT ? rebuilt : mesh->vertices;
                const uint16_t* index = (d->mesh == TESS_REBUILT ? indices : mesh->indices) + d->first_index + at;
                for (uint32_t n = 0; n < step; n++) {
                    const n2o_vertex* p = &from[index[n]];
                    feed(&v, p->pos, p->uv, p->color, p->normal, NULL);
                    run(sh, 0, &v);
                    memcpy(to[n / 3].corner[n % 3].out, v.out, sizeof v.out);
                }
                const int side = arm == ARM_A ? 2 : arm == ARM_C ? 5 : 3;
                out->vertices = side * side;
                out->vertex_instructions = v.instructions > out->vertex_instructions ? v.instructions : out->vertex_instructions;
                continue;
            }
            const tess_corner* from = (const tess_corner*)s->corners.vertices + d->first_index + at;
            for (int n = 0; n < 4; n++) {
                feed(&v, from[n].pos, from[n].uv, from[n].color, from[n].ring, from[n].bulge);
                run(sh, 0, &v);
                memcpy(&g.in[n * 4], v.out, 4 * sizeof(reg));
            }
            for (int n = 0; n < 4; n++)
                g.in[15].v[n] = nanf("");               /* nothing may read v15 */
            run(sh, 1, &g);
            for (int n = 0; n < g.triangles; n++)
                memcpy(to[n].corner, g.triangle[n], sizeof g.triangle[n]);
            if (g.triangles != out->each)
                g.bad = true;
            out->vertices = 4;
            out->vertex_instructions = v.instructions > out->vertex_instructions ? v.instructions : out->vertex_instructions;
            out->geometry_instructions = g.instructions;
            out->emitted = g.emitted;
        }
    }
    if (v.bad || g.bad) {
        printf("FAIL: arm %d: an output is missing or written twice, or an instruction is unknown\n", arm);
        failures++;
    }
}

static void screen(const vertex* p, float out[2])
{
    out[0] = p->out[0].v[1] / p->out[0].v[3] * 200.0f;
    out[1] = p->out[0].v[0] / p->out[0].v[3] * 120.0f;
}

/* Every triangle of a panel is looked for among the other's: the same three corners, by their texture coordinates and
 * nearest place. Pixels count only in front of the near plane and within the picture. */
static void compare(const char* name, const drawn* a, const drawn* b, float allow_pixels, float allow_color)
{
    float worst_pixel = 0.0f, worst_color = 0.0f, sum = 0.0f, sum_color = 0.0f;
    int count = 0, lost = 0;
    static bool used[MAX_PANELS];
    memset(used, 0, sizeof used);
    for (int i = 0; i < a->panels; i++) {
        int best = -1;
        float nearest = 1e30f;
        for (int j = 0; j < b->panels; j++) {
            float d = 0.0f;
            for (int n = 0; n < 4; n++) {
                float p = 0.0f, q = 0.0f;                   /* the panel's middle in clip space */
                for (int t = 0; t < a->each; t++)
                    for (int c = 0; c < 3; c++) {
                        p += a->t[i][t].corner[c].out[0].v[n];
                        q += b->t[j][t].corner[c].out[0].v[n];
                    }
                d += (p - q) * (p - q);
            }
            if (!used[j] && d < nearest) {
                nearest = d;
                best = j;
            }
        }
        if (best < 0) {
            lost++;
            continue;
        }
        used[best] = true;
        for (int t = 0; t < a->each; t++) {
            float fit = 1e30f, pixel[3] = { 0 }, color[3] = { 0 };
            bool seen[3] = { false };
            for (int o = 0; o < a->each; o++) {
                float off = 0.0f, px[3], cl[3];
                bool sn[3];
                for (int c = 0; c < 3; c++) {
                    float least = 1e30f;
                    for (int k = 0; k < 3; k++) {
                        const vertex *p = &a->t[i][t].corner[c], *q = &b->t[best][o].corner[k];
                        const float du = p->out[2].v[0] - q->out[2].v[0], dv = p->out[2].v[1] - q->out[2].v[1];
                        const float apart = du * du + dv * dv;
                        if (apart >= least)
                            continue;
                        least = apart;
                        float x[2], y[2];
                        screen(p, x);
                        screen(q, y);
                        sn[c] = p->out[0].v[3] > 33.0f && q->out[0].v[3] > 33.0f && fabsf(y[0]) < 200.0f && fabsf(y[1]) < 120.0f;
                        px[c] = sqrtf((x[0] - y[0]) * (x[0] - y[0]) + (x[1] - y[1]) * (x[1] - y[1]));
                        cl[c] = 0.0f;
                        for (int m = 0; m < 3; m++) {
                            const float e = 255.0f * fabsf(p->out[1].v[m] - q->out[1].v[m]);
                            cl[c] = e > cl[c] ? e : cl[c];
                        }
                    }
                    off += least;
                }
                if (off < fit) {
                    fit = off;
                    memcpy(pixel, px, sizeof px);
                    memcpy(color, cl, sizeof cl);
                    memcpy(seen, sn, sizeof sn);
                }
            }
            if (fit > 1e-6f)
                lost++;
            for (int c = 0; c < 3; c++)
                if (seen[c]) {
                    worst_pixel = pixel[c] > worst_pixel ? pixel[c] : worst_pixel;
                    worst_color = color[c] > worst_color ? color[c] : worst_color;
                    sum += pixel[c];
                    sum_color += color[c];
                    count++;
                }
        }
    }
    const bool ok = a->panels == b->panels && !lost && worst_pixel <= allow_pixels && worst_color <= allow_color;
    failures += !ok;
    printf("%s %s: %d panels, corners apart by mean %.5f max %.4f pixels, vertex colour by mean %.3f max %.2f of 255, %d without a partner\n",
           ok ? "ok  " : "FAIL", name, a->panels, (float)sum / (float)(count ? count : 1), worst_pixel, sum_color / (float)(count ? count : 1),
           worst_color, lost);
}

/* A side of a triangle that no other triangle shares, to the bit, is a border or a crack. The drawn rings have two borders,
 * near and far. Between two chunks of 32 rings the game's meshes change their origin, so there the same point may come out
 * one bit apart: those sides are counted apart, with the widest gap. Everywhere else a lone side is a crack. */
typedef struct { uint32_t key[8]; float at[2][2]; } side;
static int by_key(const void* a, const void* b) { return memcmp(a, b, sizeof((side*)0)->key); }

static void check_cracks(const char* name, const drawn* d, int cuts, bool one_origin, const tess_camera* c)
{
    static side all[MAX_PANELS * 32 * 3];
    int n = 0, lone = 0;
    for (int i = 0; i < d->panels; i++)
        for (int t = 0; t < d->each; t++)
            for (int k = 0; k < 3; k++, n++) {
                const vertex* p[2] = { &d->t[i][t].corner[k], &d->t[i][t].corner[(k + 1) % 3] };
                const int first = memcmp(p[0]->out[0].v, p[1]->out[0].v, 16) > 0;
                for (int e = 0; e < 2; e++) {
                    memcpy(all[n].key + 4 * e, p[e ^ first]->out[0].v, 16);
                    screen(p[e ^ first], all[n].at[e]);
                }
            }
    qsort(all, (size_t)n, sizeof *all, by_key);
    for (int i = 0; i < n;) {
        int same = 1;
        while (i + same < n && !by_key(&all[i], &all[i + same]))
            same++;
        if (same == 1)
            all[lone++] = all[i];
        i += same;
    }
    const int border = 2 * 16 * cuts, seam = !one_origin && c->segment / 32 != (c->segment + TESS_RINGS - 1) / 32 ? 2 * 16 * cuts : 0;
    float gap = 0.0f;
    int paired = 0;
    for (int i = 0; seam && i < lone; i++) {
        float nearest = 1e30f;
        for (int j = 0; j < lone; j++)
            for (int turn = 0; j != i && turn < 2; turn++) {
                float far = 0.0f;
                for (int e = 0; e < 2; e++)
                    for (int x = 0; x < 2; x++)
                        far = fmaxf(far, fabsf(all[i].at[e][x] - all[j].at[e ^ turn][x]));
                nearest = fminf(nearest, far);
            }
        if (nearest < 0.1f) {
            paired++;
            gap = fmaxf(gap, nearest);
        }
    }
    const bool ok = lone - paired == border && paired <= seam;
    failures += !ok;
    printf("%s %s: %d lone sides, %d are the two ends", ok ? "ok  " : "FAIL", name, lone, border);
    if (seam)
        printf(", %d at the change of origin, up to %.4f pixels apart", paired, gap);
    putchar('\n');
}

int main(int argc, char** argv)
{
    static tess_scene scenes[SCENE_COUNT];
    static drawn a, b;
    static uint8_t file[16 << 20];
    n2o_pack pack;
    if (argc != 4)
        return 2;
    FILE* f = fopen(argv[1], "rb");
    const size_t size = f ? fread(file, 1, sizeof file, f) : 0;
    if (f)
        fclose(f);
    if (!n2o_pack_open(&pack, file, size) || !load(&game, argv[2], STAGE_GAME, -1) || !load(&wave, argv[2], STAGE_WAVE, -1) ||
        !load(&patch2, argv[2], STAGE_PATCH2, STAGE_PATCH2_CUT) || !load(&patch4, argv[2], STAGE_PATCH4, STAGE_PATCH4_CUT) ||
        !load(&wave2, argv[2], STAGE_WAVE2, STAGE_WAVE2_CUT))
        return 2;
    for (int i = 0; i < SCENE_COUNT; i++)
        if (!tess_scene_load(&scenes[i], (tess_scene_id)i, &pack))
            return 2;
    static drawn counted[ARM_COUNT];
    for (int mode = 0; mode < 2; mode++) {
        cut_bits = mode;
        printf("24-bit floats, %s\n", mode ? "cut" : "rounded");
        for (int n = 0; n < 60; n += mode ? 41 : 17)
            for (int i = 0; i < SCENE_COUNT; i++) {
                const tess_scene* s = &scenes[i];
                const float eye = n % 2 ? 0.025f : -0.025f;
                tess_camera c;
                char name[64];
                tess_camera_at(s, n, &c);
#define PAIR(x, y, pixels, colors) do { \
                    snprintf(name, sizeof name, "%-6s frame %2d %s", s->name, n, #x " and " #y); \
                    draw(s, x, &c, eye, &a); draw(s, y, &c, eye, &b); \
                    compare(name, &a, &b, pixels, colors); \
                    snprintf(name, sizeof name, "%-6s frame %2d %s", s->name, n, #x); \
                    check_cracks(name, &a, a.each == 32 ? 4 : 2, false, &c); \
                    snprintf(name, sizeof name, "%-6s frame %2d %s", s->name, n, #y); \
                    check_cracks(name, &b, b.each == 32 ? 4 : 2, y == ARM_F || y == ARM_F_FINE, &c); \
                    if (!mode && !n) { counted[x] = a; if ((int)y < ARM_COUNT) counted[y] = b; } \
                } while (0)
                PAIR(ARM_D, ARM_B, 0.25f, 1.5f);
                PAIR(ARM_E, ARM_C, 4.0f, 2.5f);
                if (i == SCENE_ROUND && !n) {
                    draw(s, ARM_A, &c, eye, &a);
                    counted[ARM_A] = a;
                }
                if (i != SCENE_MOVING)
                    continue;
                PAIR(ARM_H, ARM_F, 0.25f, 2.5f);
                PAIR(ARM_G, ARM_F_FINE, 0.25f, 2.5f);
            }
    }
    f = fopen(argv[3], "w");
    if (!f)
        return 2;
    fprintf(f, "/* Written by host_check.c. What one panel costs the shader units, counted while running the shaders. */\n"
               "typedef struct { int vertices, vertex_instructions, geometry_instructions, emitted, triangles; } paper_panel;\n"
               "static const paper_panel k_paper[ARM_COUNT] = {\n");
    for (int arm = 0; arm < ARM_COUNT; arm++) {
        const drawn* d = &counted[arm];
        fprintf(f, "    { %d, %d, %d, %d, %d },\n", d->vertices, d->vertex_instructions, d->geometry_instructions, d->emitted, d->each);
        if (arm)
            printf("arm %c: %d vertex runs of %d instructions, %d geometry instructions, %d emitted, %d triangles\n", "-ABCDEFGH"[arm],
                   d->vertices, d->vertex_instructions, d->geometry_instructions, d->emitted, d->each);
    }
    fprintf(f, "};\n");
    fclose(f);
    printf(failures ? "%d FAILED\n" : "all checks passed\n", failures);
    return failures != 0;
}
