#include "n2o/game/lane.h"

/* A change of angle or lane, the short way. */
static int16_t short_way(int v)
{
    const int16_t d = (int16_t)v;
    return (int16_t)(d < -0x800 ? d + 0x1000 : d > 0x800 ? d - 0x1000 : d);
}

/* The part every table has of its own: distances, angles, facings. */
static void ring_points(const n2o_tables *t, n2o_ring *out, const int16_t shape[16][2])
{
    int px = shape[15][0], py = shape[15][1];
    for (int i = 0; i < 16; i++) {
        const int x = shape[i][0], y = shape[i][1];
        out->radius[i] = (uint16_t)n2o_sqrt(t, x * x + y * y);
        out->angle[i] = (uint16_t)(n2o_atan2(t, x, y) & 0xFFF);
        out->facing[i] = (uint16_t)((0x400 - n2o_atan2(t, px - x, py - y)) & 0xFFF);
        px = x;
        py = y;
    }
}

static void ring_steps(n2o_ring *r)
{
    for (int i = 0; i < 16; i++) {
        const int before = (i + 15) & 15;
        r->lane_step[i] = short_way(r->lane[i] - r->lane[before]);
        r->angle_step[i] = (int16_t)-short_way(r->angle[i] - r->angle[before]);
    }
}

int32_t n2o_ring_base(const n2o_tables *t, n2o_ring *out, const int16_t shape[16][2])
{
    uint32_t total = 0, sum = 0;
    ring_points(t, out, shape);
    for (int i = 0; i < 16; i++) {
        const int before = (i + 15) & 15, dx = shape[before][0] - shape[i][0], dy = shape[before][1] - shape[i][1];
        const int32_t half = n2o_sqrt(t, dx * dx + dy * dy) >> 1;
        out->half[i] = (uint16_t)half;
        total += (uint32_t)half;
    }
    for (int i = 0; i < 16; i++) {
        sum += out->half[i];
        out->lane[i] = (uint16_t)(total ? sum * 4096u / total : 0);
    }
    out->lane[16] = (uint16_t)(out->half[0] + 4096);
    ring_steps(out);
    return (int32_t)(total * 2);
}

void n2o_ring_other(const n2o_tables *t, n2o_ring *out, const int16_t shape[16][2], const n2o_ring *base)
{
    ring_points(t, out, shape);
    for (int i = 0; i < 16; i++) {
        out->half[i] = base->half[i];
        out->lane[i] = base->lane[i];
    }
    ring_steps(out);
}

int32_t n2o_shape_length(const n2o_tables *t, const int16_t shape[16][2])
{
    int32_t total = 0;
    for (int i = 0; i < 16; i++) {
        const int before = (i + 15) & 15, dx = shape[before][0] - shape[i][0], dy = shape[before][1] - shape[i][1];
        if (i != 9)
            total += n2o_sqrt(t, dx * dx + dy * dy) >> 1;
    }
    return total;
}

int n2o_lane_edge(const n2o_ring *ring, int lane)
{
    lane &= 0xFFF;
    for (int i = 0; i < 16; i++)
        if (ring->lane[i] >= lane)
            return i;
    return 0;
}

static int quotient(int a, int b) { return b ? a / b : 0; }

n2o_lane n2o_lane_lookup(const n2o_ring *ring, int lane)
{
    const int i = n2o_lane_edge(ring, lane), before = (i + 15) & 15, after = (i + 1) & 15;
    const int back = ring->lane[i] - (lane & 0xFFF), width = (uint16_t)ring->lane_step[i];
    const int half = width >> 1, off = back - half;         /* off: from the middle of the edge, towards point i - 1 */
    n2o_lane out;
    out.radius = (int16_t)(ring->radius[i] + quotient((ring->radius[before] - ring->radius[i]) * back, width));
    out.angle = (int16_t)-(ring->angle[i] + quotient(ring->angle_step[i] * (int16_t)back, width));
    out.facing = (int16_t)ring->facing[i];
    /* The outer quarters of an edge lean towards the neighbour; at the corner both sides meet. */
    const int16_t towards = (int16_t)(off * 2), away = (int16_t)(off * -2);
    if (half < towards || half < away) {
        const int own = ring->facing[i] * 16;
        const int turn = (int16_t)(ring->facing[half < towards ? before : after] * 16 - own);
        const int16_t beyond = (int16_t)((half < towards ? off * 2 : off * -2) - half);
        out.facing = (int16_t)(((quotient(turn * beyond, (int16_t)(half * 2)) + (own & 0xFFF0)) >> 4) & 0xFFF);
    }
    return out;
}

n2o_lane n2o_lane_blend(const n2o_ring *here, const n2o_ring *next, int lane, int to_next)
{
    const n2o_lane a = n2o_lane_lookup(here, lane);
    n2o_lane out = n2o_lane_lookup(next, lane);
    out.angle = (int16_t)(out.angle + ((to_next * (int16_t)((a.angle - out.angle) * 16)) >> 13));
    out.facing = (int16_t)(out.facing + ((to_next * (int16_t)((a.facing - out.facing) * 16)) >> 13));
    out.radius = (int16_t)(out.radius + ((to_next * (int16_t)(a.radius - out.radius)) >> 9));
    return out;
}

n2o_lane n2o_lane_at(const n2o_game *g, int32_t z, int lane)
{
    const n2o_segment *segment = g->data->level.segment;
    const int k = z >> 9, after = k + 1 < g->segments ? k + 1 : 0, to_next = (k + 1) * N2O_SEGMENT - z;
    const int here = segment[k].shapes & 15, next = segment[k].shapes >> 4;
    n2o_lane out = here == next ? n2o_lane_lookup(&g->ring[here], lane)
                                : n2o_lane_blend(&g->ring[here], &g->ring[next], lane, to_next);
    if (segment[k].scale) {
        const int far_scale = segment[after].scale ? segment[after].scale : 128;
        const int16_t scale = (int16_t)(far_scale + (((segment[k].scale - far_scale) * to_next) >> 9));
        out.radius = (int16_t)((out.radius * scale) >> 7);
    }
    return out;
}

int n2o_lane_to_angle(const n2o_ring *ring, int lane)
{
    const int i = n2o_lane_edge(ring, lane), back = (int16_t)(ring->lane[i] - (lane & 0xFFF));
    return -(int16_t)(ring->angle[i] + quotient(ring->angle_step[i] * back, ring->lane_step[i]));
}

int n2o_lane_radius(const n2o_ring *ring, int lane)
{
    const int i = n2o_lane_edge(ring, lane), back = ring->lane[i] - (lane & 0xFFF);
    return (uint16_t)(ring->radius[i] + quotient((ring->radius[(i + 15) & 15] - ring->radius[i]) * back, (uint16_t)ring->lane_step[i]));
}

/* ---------------------------------------------------------------- floats */

#define UNIT (N2O_TAU / 4096.0f)

static float short_turn(float d) { return d > 2048.0f ? d - 4096.0f : d < -2048.0f ? d + 4096.0f : d; }

/* Angles still in 4096ths; the same rules as n2o_lane_lookup without the rounding. */
static n2o_wall wall_of(const n2o_ring *r, float lane)
{
    int i = 0;
    while (i < 15 && (float)r->lane[i] < lane)
        i++;
    const int before = (i + 15) & 15, after = (i + 1) & 15;
    const float width = (float)r->lane_step[i], share = width > 0.0f ? ((float)r->lane[i] - lane) / width : 0.0f;
    const float own = (float)r->facing[i];
    n2o_wall w;
    w.radius = n2o_lerp((float)r->radius[i], (float)r->radius[before], share);
    w.angle = (float)r->angle[i] + (float)r->angle_step[i] * share;
    w.facing = own;
    if (share > 0.75f)
        w.facing += short_turn((float)r->facing[before] - own) * 2.0f * (share - 0.75f);
    else if (share < 0.25f)
        w.facing += short_turn((float)r->facing[after] - own) * 2.0f * (0.25f - share);
    w.facing = -w.facing;
    return w;
}

static float scale_of(uint8_t scale) { return scale ? (float)scale / 128.0f : 1.0f; }

n2o_wall n2o_wall_at(const n2o_game *g, float z, float lane)
{
    const n2o_segment *segment = g->data->level.segment;
    const float lap = (float)g->tube_length;
    z = z < 0.0f ? z + lap : z >= lap ? z - lap : z;
    lane = lane < 0.0f ? lane + 4096.0f : lane >= 4096.0f ? lane - 4096.0f : lane;
    int k = (int)(z / (float)N2O_SEGMENT);
    if (k >= g->segments)                   /* z + lap may round up to lap */
        k = g->segments - 1;
    const float t = n2o_clamp(z / (float)N2O_SEGMENT - (float)k, 0.0f, 1.0f);
    const int here = segment[k].shapes & 15, next = segment[k].shapes >> 4, after = k + 1 < g->segments ? k + 1 : 0;
    n2o_wall w = wall_of(&g->ring[here], lane);
    if (here != next) {
        const n2o_wall far_wall = wall_of(&g->ring[next], lane);
        w.angle += short_turn(far_wall.angle - w.angle) * t;
        w.facing += short_turn(far_wall.facing - w.facing) * t;
        w.radius = n2o_lerp(w.radius, far_wall.radius, t);
    }
    w.radius *= n2o_lerp(scale_of(segment[k].scale), scale_of(segment[after].scale), t);
    w.angle *= UNIT;
    w.facing *= UNIT;
    return w;
}
