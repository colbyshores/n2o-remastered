/* Module 6: legs and wings. The original moved single vertices of SHIP.TMD; here each moving part is found once, by its
 * place in the model, and then moved as a whole. Coordinates below are the original's: y down, angles 4096 = a turn. */
#include "view_local.h"

#define LEG_REACH 34.0f                     /* a leg's end holds two to four vertices within this distance */
#define STEPS_TO_SPIN 5.0f                  /* the menu clock at 2C0 runs five units a step */

typedef struct { int16_t x, y, z; } spot;

/* ---------------------------------------------------------------- legs */

/* Pairs: where a leg meets the body, where it stands. Right side front to back, then left. */
static const spot k_ant[12] = {             /* 80035050, model 46 */
    { 78, -37, -122 }, { 114, 80, -178 }, { 94, -36, -63 }, { 137, 80, -112 }, { 88, -38, 60 }, { 128, 80, 116 },
    { -85, -36, -122 }, { -124, 80, -176 }, { -99, -36, -60 }, { -146, 80, -108 }, { -95, -36, 63 }, { -134, 80, 120 } };
static const spot k_leader[12] = {          /* model 75 */
    { 94, -88, -142 }, { 128, 80, -214 }, { 108, -92, -74 }, { 155, 79, -132 }, { 101, -88, 71 }, { 142, 79, 140 },
    { -96, -87, -142 }, { -142, 78, -210 }, { -112, -88, -71 }, { -164, 80, -128 }, { -106, -90, 76 }, { -150, 79, 143 } };
static const spot k_termite[12] = {         /* model 55 */
    { 78, -24, -96 }, { 118, 88, -158 }, { 88, -24, -56 }, { 145, 88, -102 }, { 82, -24, 42 }, { 128, 88, 101 },
    { -84, -24, -97 }, { -126, 88, -152 }, { -97, -24, -53 }, { -150, 88, -98 }, { -94, -24, 46 }, { -141, 88, 104 } };
static const spot k_widow[16] = {           /* 800351B8, model 4A */
    { 113, -29, -132 }, { 185, 80, -299 }, { 102, -30, -32 }, { 265, 80, -81 }, { 82, -30, 44 }, { 233, 80, 147 },
    { 70, -48, 148 }, { 113, 80, 303 }, { -110, -29, -120 }, { -187, 75, -295 }, { -92, -30, -32 }, { -263, 81, -81 },
    { -77, -29, 51 }, { -235, 78, 145 }, { -68, -47, 148 }, { -112, 77, 303 } };
static const spot k_tarantula[16] = {       /* 800352B0, model 4B */
    { 122, -44, -132 }, { 180, 65, -290 }, { 117, -44, -50 }, { 237, 71, -131 }, { 84, -46, 46 }, { 226, 69, 138 },
    { 72, -44, 146 }, { 125, 72, 303 }, { -127, -45, -122 }, { -200, 65, -276 }, { -125, -46, -40 }, { -272, 72, -110 },
    { -88, -44, 44 }, { -225, 68, 133 }, { -72, -45, 147 }, { -116, 72, 302 } };
/* 800333E4: six legs in three pairs that move alike; the phase of each is third * 1/3 turn. */
static const spot k_beetle[6] = { { -172, 42, 111 }, { 163, 42, 111 }, { 198, 42, -3 }, { 205, 42, -111 }, { -212, 42, -3 }, { -211, 42, -111 } };
static const uint8_t k_beetle_third[6] = { 0, 2, 1, 0, 2, 1 };

static void walk(int legs, float phase, float swing_most, float second_side, float far_lift, anim_move *out)
{
    for (int i = 0; i < legs * 2; i++) {
        const float at = phase + 1365.0f * (float)i + (i >= legs ? second_side - 1365.0f : 0.0f);
        const float lift = n2o_fast_cos(at) * 64.0f, up = lift > 0.0f ? 0.0f : -lift, swing = n2o_fast_sin(at) * swing_most;
        out[2 * i] = (anim_move){ 0.0f, up, -swing };
        out[2 * i + 1] = (anim_move){ 0.0f, up * far_lift, -2.0f * swing };
    }
}

/* ---------------------------------------------------------------- wings */

/* The tips of the outer and the inner wing circle a shoulder: x = shoulder.x + cos * outer, y = shoulder.y + sin * outer. */
typedef struct {
    uint8_t model;
    spot tip[4];                            /* outer right, outer left, inner right, inner left */
    float beat, middle, outer, inner, shoulder_x, outer_y, inner_y;
} wings;
static const wings k_wings[] = {
    { 0x4C, { { 413, -229, 99 }, { -406, -223, 105 }, { 285, -192, -140 }, { -290, -193, -123 } }, 34, 2112, 400, 240, 44, -112, -112 }, /* 8005A404 */
    { 0x4D, { { 413, -229, 99 }, { -406, -223, 105 }, { 285, -192, -140 }, { -290, -193, -123 } }, 34, 2112, 400, 240, 44, -112, -112 },
    { 0x4E, { { 413, -229, 99 }, { -406, -223, 105 }, { 285, -192, -140 }, { -290, -193, -123 } }, 34, 2112, 400, 240, 44, -112, -112 },
    { 0x48, { { 271, -120, 69 }, { -281, -120, 69 }, { 207, -156, -69 }, { -209, -156, -69 } }, 64, 2312, 240, 170, 34, -73, -73 },     /* 8005A540 */
    { 0x49, { { 204, -143, 32 }, { -210, -143, 32 }, { 157, -157, -47 }, { -156, -157, -49 } }, 64, 2312, 256, 192, 30, -23, -23 },     /* 8005A674 */
    { 0x7A, { { 182, -249, -46 }, { -203, -249, -61 }, { 167, -238, -141 }, { -170, -238, -132 } }, 16, 2312, 256, 256, 30, -43, -23 }, /* 8005A788 */
};

static const wings *wings_of(int model)
{
    for (size_t i = 0; i < sizeof k_wings / sizeof *k_wings; i++)
        if (k_wings[i].model == model)
            return &k_wings[i];
    return NULL;
}

/* y down in the table, up in the result. */
static anim_move to(const spot *from, float x, float y) { return (anim_move){ x - (float)from->x, (float)from->y - y, 0.0f }; }

static float beat_wings(const wings *w, float timer, anim_move *out)
{
    const float phase = timer * w->beat;
    const float a = w->middle + 512.0f * n2o_fast_sin(phase), b = w->middle + 512.0f * n2o_fast_sin(phase - 400.0f);
    const float ax = w->shoulder_x + n2o_fast_cos(a) * w->outer, ay = w->outer_y + n2o_fast_sin(a) * w->outer;
    const float bx = w->shoulder_x + n2o_fast_cos(b) * w->inner, by = w->inner_y + n2o_fast_sin(b) * w->inner;
    out[0] = to(&w->tip[0], -ax, ay);
    out[1] = to(&w->tip[1], ax, ay);
    out[2] = to(&w->tip[2], -bx, by);
    out[3] = to(&w->tip[3], bx, by);
    return w->model == 0x7A ? 0.0f : by * -0.125f;
}

/* 8005A8A4: both wings fold up and down; `timer` is the angle here. */
static const spot k_butterfly[4] = { { 44, -172, -370 }, { 83, -349, 50 }, { -43, -172, -370 }, { -90, -347, 50 } };
static void fold_wings(float angle, anim_move *out)
{
    float p = angle - 4096.0f * floorf(angle / 4096.0f);
    p = p > 2048.0f ? 4095.0f - p : p;
    p = p > 1024.0f ? 2048.0f - p : p;
    const float x = n2o_fast_cos(p - 128.0f) * 370.0f, y = n2o_fast_sin(p - 128.0f) * -370.0f;
    out[0] = to(&k_butterfly[0], x * 0.5f, y * 0.5f);
    out[1] = to(&k_butterfly[1], x, y);
    out[2] = to(&k_butterfly[2], x * -0.5f, y * 0.5f);
    out[3] = to(&k_butterfly[3], -x, y);
}

/* 8005A9A8: the Colorado beetle opens its shell, wider at the top than at the sides. */
static const spot k_shell[10] = { { 0, -113, 2 }, { 0, -98, -98 }, { 48, -103, 2 }, { 39, -89, -98 }, { 82, -83, 2 }, { 70, -69, -98 },
                                  { 118, -43, 2 }, { 103, -36, -98 }, { 136, 17, 2 }, { 119, 16, -98 } };
static bool open_shell(float timer, anim_move *out)
{
    const float open = timer < 5.0f ? 11.0f : timer < 16.0f ? 16.0f - timer : 0.0f;
    float wide = (open + 4.0f) * 32.0f;
    for (int row = 0; row < 5; row++) {
        wide = (wide - 128.0f) * (float)(8 - row) * 0.125f + 128.0f;
        const float f = wide / 128.0f;
        for (int z = 0; z < 2; z++) {
            const spot *s = &k_shell[row * 2 + z];
            const float x = (float)s->x * (f - 1.0f), y = ((float)s->y - 17.0f) * (f - 1.0f);
            out[row * 2 + z] = (anim_move){ x, -y, 0.0f };
            out[10 + row * 2 + z] = (anim_move){ -x, -y, 0.0f };
        }
    }
    return open > 0.0f;
}

/* 8005AB20: the light an egg hangs on ends on the wall: at its lane, and 32 lanes to both sides. */
static const spot k_beam[2][3] = { { { 81, 790, -1 }, { -57, 782, 0 }, { 5, 805, 0 } }, { { 70, 800, 0 }, { -90, 790, 0 }, { 0, 820, 0 } } };
void n2o_anim_beam(int model, const float length[3], anim_move out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = (anim_move){ 0.0f, (float)k_beam[model != 3][i].y - length[i], 0.0f };
}

/* ---------------------------------------------------------------- which vertex moves with what */

static bool is_butterfly(int model) { return model >= 0x32 && model <= 0x34; }
static bool is_beetle(int model) { return model == 0x04 || model == 0x08 || model == 0x09; }

static int spots_of(int model, const spot **spots, float *reach)
{
    *reach = LEG_REACH;
    switch (model) {
    case 0x46: *spots = k_ant; return 12;
    case 0x75: *spots = k_leader; return 12;
    case 0x55: *spots = k_termite; return 12;
    case 0x4A: *spots = k_widow; return 16;
    case 0x4B: *spots = k_tarantula; return 16;
    case 0x03: case 0x14: *spots = k_beam[model != 3]; *reach = 4.0f; return 3;
    case 0x54: *spots = k_shell; *reach = 8.0f; return 10;
    case 0x22: { static const spot k_tail = { -1, 0, -342 }; *spots = &k_tail; *reach = 8.0f; return 1; }
    default: break;
    }
    if (is_beetle(model)) { *spots = k_beetle; *reach = 56.0f; return 6; }
    if (is_butterfly(model)) { *spots = k_butterfly; *reach = 8.0f; return 4; }
    const wings *w = wings_of(model);
    if (!w)
        return 0;
    *spots = w->tip;
    *reach = 10.0f;
    return 4;
}

static bool within(const n2o_vertex *v, float x, float y, float z, float reach)
{
    const float dx = v->pos[0] - x, dy = -v->pos[1] - y, dz = v->pos[2] - z;
    return dx * dx + dy * dy + dz * dz < reach * reach;
}

bool n2o_anim_groups(int model, const n2o_vertex *vertices, uint32_t count, uint8_t *out)
{
    const spot *s = NULL;
    float reach;
    const int spots = spots_of(model, &s, &reach);
    bool any = false;
    for (uint32_t v = 0; v < count; v++)
        for (int i = 0; i < spots; i++) {
            const float x = (float)s[i].x, y = (float)s[i].y, z = (float)s[i].z;
            if (within(&vertices[v], x, y, z, reach))
                out[v] = (uint8_t)(i + 1);
            else if (model == 0x54 && i > 1 && within(&vertices[v], -x, y, z, reach))
                out[v] = (uint8_t)(i + 11);
            any |= out[v] != 0;
        }
    return any;
}

float n2o_anim_pose(int model, float clock, float timer, anim_move out[ART_GROUPS], bool *moves)
{
    const float spin = clock * STEPS_TO_SPIN;
    *moves = true;
    switch (model) {
    case 0x46: walk(3, spin * 32.0f, 42.7f, 3413.0f, 1.0f, out); return 0.0f;
    case 0x75: walk(3, spin * 32.0f, 42.7f, 3413.0f, 1.0f, out); return 0.0f;
    case 0x55: walk(3, spin * 32.0f, 42.7f, 3413.0f, 1.0f, out); return 0.0f;
    case 0x4A: walk(4, spin * -32.0f, 64.0f, 2047.0f, 2.0f, out); return 0.0f;
    case 0x4B: walk(4, spin * 16.0f, 64.0f, 2047.0f, 2.0f, out); return 0.0f;
    case 0x54: *moves = open_shell(timer, out); return 0.0f;
    case 0x22: {                            /* 8005A86C: the homing shot's flame */
        float length = timer * 64.0f > 800.0f ? 800.0f : timer * 64.0f;
        length = (int)timer & 8 ? length * 0.5f : length;
        out[0] = (anim_move){ 0.0f, 0.0f, 342.0f - length };
        return 0.0f;
    }
    default: break;
    }
    if (is_beetle(model)) {
        for (int i = 0; i < 6; i++)
            out[i] = (anim_move){ 0.0f, n2o_fast_sin(clock * 341.0f + 1365.0f * (float)k_beetle_third[i]) * -32.0f, 0.0f };
        return 0.0f;
    }
    if (is_butterfly(model)) {
        fold_wings(timer, out);
        return 0.0f;
    }
    const wings *w = wings_of(model);
    if (w)
        return beat_wings(w, timer, out);
    *moves = false;
    return 0.0f;
}
