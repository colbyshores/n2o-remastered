/* A small triangle rasteriser with the shading of n2o/render.h, for the picture sheets and the silhouette checks.
 * Compiled on demand by view.py. Single-threaded and deterministic. */
#include <math.h>
#include <stdint.h>

typedef struct { float x, y, iw, u, v, r, g, b, a; } corner;    /* screen, 1/w, texture, lit colour */
typedef struct { int size, levels; const uint8_t *level[12]; } texture;

static void sample(const texture *t, float u, float v, int level, float out[4])
{
    const int n = t->size >> level;
    const uint8_t *p = t->level[level];
    const float x = u * (float)n - 0.5f, y = v * (float)n - 0.5f, fx = x - floorf(x), fy = y - floorf(y);
    const int x0 = (int)floorf(x), y0 = (int)floorf(y);
    for (int c = 0; c < 4; c++)
        out[c] = 0;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            int xi = x0 + i, yi = y0 + j;
            xi = xi < 0 ? 0 : xi >= n ? n - 1 : xi;
            yi = yi < 0 ? 0 : yi >= n ? n - 1 : yi;
            const float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            for (int c = 0; c < 4; c++)
                out[c] += w * (float)p[(yi * n + xi) * 4 + c] / 255.0f;
        }
}

/* blend: n2o_blend 0-6. Front faces are clockwise on screen with y down. ids: which triangle won, or NULL. */
void draw(const corner *k, int triangles, const texture *t, int blend, int two_sided, int nearest,
          float *rgb, float *depth, int32_t *ids, int first_id, int w, int h)
{
    for (int i = 0; i < triangles; i++, k += 3) {
        const corner *a = k, *b = k + 1, *c = k + 2;
        const float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
        if (fabsf(area) < 1e-7f || (area < 0 && !two_sided) || a->iw <= 0 || b->iw <= 0 || c->iw <= 0)
            continue;
        int x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))), x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
        int y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))), y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
        x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > w ? w : x1; y1 = y1 > h ? h : y1;
        int level = 0;
        if (t && !nearest) {                /* one mip level for the whole triangle */
            const float ta = fabsf((b->u - a->u) * (c->v - a->v) - (c->u - a->u) * (b->v - a->v)) * (float)t->size * (float)t->size;
            const float lod = 0.5f * log2f(fmaxf(ta / fabsf(area), 1e-6f));
            level = lod > 0.3f ? (int)(lod + 0.5f) : 0;
            level = level >= t->levels ? t->levels - 1 : level;
        }
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) {
                const float px = (float)x + 0.5f, py = (float)y + 0.5f;
                const float wb = ((px - a->x) * (c->y - a->y) - (c->x - a->x) * (py - a->y)) / area;
                const float wc = ((b->x - a->x) * (py - a->y) - (px - a->x) * (b->y - a->y)) / area, wa = 1 - wb - wc;
                if (wa < 0 || wb < 0 || wc < 0)
                    continue;
                const float iw = wa * a->iw + wb * b->iw + wc * c->iw;
                const int at = y * w + x;
                if (iw < depth[at])
                    continue;
                const float pa = wa * a->iw / iw, pb = wb * b->iw / iw, pc = wc * c->iw / iw;
                float col[4] = { pa * a->r + pb * b->r + pc * c->r, pa * a->g + pb * b->g + pc * c->g,
                                 pa * a->b + pb * b->b + pc * c->b, pa * a->a + pb * b->a + pc * c->a };
                if (t) {
                    float texel[4];
                    const float u = pa * a->u + pb * b->u + pc * c->u, v = pa * a->v + pb * b->v + pc * c->v;
                    if (nearest) {
                        int xi = (int)(u * (float)t->size), yi = (int)(v * (float)t->size);
                        xi = xi < 0 ? 0 : xi >= t->size ? t->size - 1 : xi;
                        yi = yi < 0 ? 0 : yi >= t->size ? t->size - 1 : yi;
                        for (int c4 = 0; c4 < 4; c4++)
                            texel[c4] = (float)t->level[0][(yi * t->size + xi) * 4 + c4] / 255.0f;
                    } else
                        sample(t, u, v, level, texel);
                    for (int c4 = 0; c4 < 4; c4++)
                        col[c4] *= texel[c4] * 2;
                }
                const float alpha = fminf(col[3], 1);
                if (blend == 1 && alpha < 0.5f)
                    continue;
                static const float k_old[7] = { 0, 0, 0.5f, 0, 0, 0, 1 }, k_new[7] = { 1, 1, 0.5f, 1, -1, 0.25f, 1 };
                for (int c3 = 0; c3 < 3; c3++) {
                    float *q = &rgb[at * 3 + c3];
                    const float v = blend < 2 ? col[c3] : *q * (1 - k_old[blend] * alpha) + k_new[blend] * alpha * col[c3];
                    *q = v < 0 ? 0 : v > 1 ? 1 : v;
                }
                if (blend < 2)
                    depth[at] = iw;
                if (ids)
                    ids[at] = first_id + i;
            }
    }
}
