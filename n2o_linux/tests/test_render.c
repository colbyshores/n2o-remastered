/* Draws known scenes offscreen and compares pixels with values worked out here from render.h.
 * No game data is needed. Usage: test_render SCRATCH_DIR */
#include "render_vk.h"
#include "n2o/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 320
#define H 240

typedef struct { float r, g, b; } rgb;

static char picture_path[4096];
static uint8_t* picture;
static int picture_w, picture_h, checks, failures;
static const char* test_name;

/* ---- helpers ---- */

static bool grab(void)
{
    free(picture);
    picture = NULL;
    FILE* f = rd_capture(picture_path) ? fopen(picture_path, "rb") : NULL;
    if (!f || fscanf(f, "P6 %d %d 255", &picture_w, &picture_h) != 2 || fgetc(f) != '\n')
        goto fail;
    const size_t size = (size_t)picture_w * (size_t)picture_h * 3u;
    picture = malloc(size);
    if (!picture || fread(picture, 1, size, f) != size)
        goto fail;
    fclose(f);
    return true;
fail:
    if (f)
        fclose(f);
    printf("FAIL %s: no capture\n", test_name);
    exit(1);
}

static int byte_of(float v) { return (int)(n2o_clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

static void expect(int x, int y, rgb want, const char* what)
{
    const uint8_t* p = picture + 3 * (y * picture_w + x);
    const int w[3] = { byte_of(want.r), byte_of(want.g), byte_of(want.b) };
    checks++;
    if (abs(p[0] - w[0]) <= 2 && abs(p[1] - w[1]) <= 2 && abs(p[2] - w[2]) <= 2)
        return;
    failures++;
    printf("FAIL %s, %s at %d,%d: got %d %d %d, want %d %d %d\n", test_name, what, x, y, p[0], p[1], p[2], w[0], w[1], w[2]);
}

static void expect_true(bool ok, const char* what)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s: %s\n", test_name, what);
    }
}

typedef struct { uint8_t r, g, b, a; } rgba;
static const rgba k_white = { 255, 255, 255, 255 }, k_plain = { 128, 128, 128, 128 };
static const uint16_t k_quad[6] = { 0, 1, 2, 0, 2, 3 };

/* Corners given in the order they are listed; `top` and `bottom` are pos.y of uv v = 0 and 1. */
static void quad(n2o_vertex v[4], float left, float top, float right, float bottom, float z, rgba c)
{
    const float at[4][4] = { { left, top, 0.0f, 0.0f }, { right, top, 1.0f, 0.0f },
                             { right, bottom, 1.0f, 1.0f }, { left, bottom, 0.0f, 1.0f } };
    for (int i = 0; i < 4; i++)
        v[i] = (n2o_vertex){ { at[i][0], at[i][1], z }, { at[i][2], at[i][3] }, { c.r, c.g, c.b, c.a }, { 0, 0, -127, 0 } };
}

static n2o_mesh quad_mesh(float left, float top, float right, float bottom, float z, rgba c)
{
    n2o_vertex v[4];
    quad(v, left, top, right, bottom, z, c);
    return rd_mesh_create(v, 4, k_quad, 6);
}

static n2o_draw draw_of(n2o_mesh mesh, n2o_texture texture, n2o_blend blend, uint8_t flags)
{
    return (n2o_draw){ .mesh = mesh, .texture = texture, .index_count = 6, .blend = (uint8_t)blend, .flags = flags,
                       .color = { 1.0f, 1.0f, 1.0f, 1.0f }, .model = n2o_mat_identity() };
}

/* At eye z = 100 one unit is 1.6 pixels, with 0,0 at pixel 160,120. */
static n2o_view plain_view(void)
{
    return (n2o_view){ .view = n2o_mat_identity(), .tan_half_fov_y = 0.75f, .z_near = 1.0f, .z_far = 1000.0f };
}

static n2o_texture make_texture_of(uint16_t w, uint16_t h, uint16_t mips, const rgba* texels, uint32_t count, bool repeat, bool plain)
{
    uint8_t blob[4096];
    const n2o_image image = { w, h, mips, 1 };
    memcpy(blob, &image, sizeof image);
    memcpy(blob + sizeof image, texels, count * sizeof *texels);
    return (plain ? rd_texture_create_plain : rd_texture_create)(blob, (uint32_t)(sizeof image + count * sizeof *texels), repeat);
}

static n2o_texture make_texture(uint16_t w, uint16_t h, uint16_t mips, const rgba* texels, uint32_t count, bool repeat)
{
    return make_texture_of(w, h, mips, texels, count, repeat, false);
}

static void frame_3d(rgb clear, const n2o_view* view, const n2o_draw* draws, uint32_t count)
{
    const float c[3] = { clear.r, clear.g, clear.b };
    rd_frame_begin(c);
    rd_draw_3d(view, draws, count);
    rd_frame_end();
    grab();
}

/* ---- tests ---- */

static void test_blend_modes(void)
{
    test_name = "blend";
    /* Seven patches of F over a background B; the texture's alpha is 1 and 2*128/255 is about 1. */
    const rgb b = { 0.6f, 0.4f, 0.2f }, f = { 0.8f, 0.2f, 0.4f };
    const rgba texel = { 204, 51, 102, 255 };
    const n2o_texture texture = make_texture(1, 1, 1, &texel, 1, false);
    const n2o_view view = plain_view();
    n2o_draw draws[N2O_BLEND_COUNT];
    n2o_mesh meshes[N2O_BLEND_COUNT];
    for (int i = 0; i < N2O_BLEND_COUNT; i++) {
        const float x = -90.0f + 25.0f * (float)i;
        meshes[i] = quad_mesh(x, 20.0f, x + 20.0f, -20.0f, 100.0f, k_plain);
        draws[i] = draw_of(meshes[i], texture, (n2o_blend)i, 0);
    }
    draws[N2O_BLEND_ALPHA].color[3] = 0.25f;
    frame_3d(b, &view, draws, N2O_BLEND_COUNT);
    const rgb want[N2O_BLEND_COUNT] = {
        f, f,
        { 0.5f * b.r + 0.5f * f.r, 0.5f * b.g + 0.5f * f.g, 0.5f * b.b + 0.5f * f.b },
        { b.r + f.r, b.g + f.g, b.b + f.b },
        { b.r - f.r, b.g - f.g, b.b - f.b },
        { b.r + 0.25f * f.r, b.g + 0.25f * f.g, b.b + 0.25f * f.b },
        { 0.75f * b.r + 0.25f * f.r, 0.75f * b.g + 0.25f * f.g, 0.75f * b.b + 0.25f * f.b },
    };
    static const char* const names[N2O_BLEND_COUNT] = { "opaque", "cutout", "mix", "add", "sub", "add quarter", "alpha" };
    for (int i = 0; i < N2O_BLEND_COUNT; i++)
        expect(160 + (int)((-80.0f + 25.0f * (float)i) * 1.6f), 120, want[i], names[i]);
    expect(4, 120, b, "clear colour");

    /* A clear texel leaves the background alone in every blended mode. */
    const rgba clear_texel = { 255, 255, 255, 0 };
    const n2o_texture hole = make_texture(1, 1, 1, &clear_texel, 1, false);
    for (int i = N2O_BLEND_CUTOUT; i < N2O_BLEND_COUNT; i++)
        draws[i].texture = hole;
    frame_3d(b, &view, draws, N2O_BLEND_COUNT);
    for (int i = N2O_BLEND_CUTOUT; i < N2O_BLEND_COUNT; i++)
        expect(160 + (int)((-80.0f + 25.0f * (float)i) * 1.6f), 120, b, "clear texel");
    for (int i = 0; i < N2O_BLEND_COUNT; i++)
        rd_mesh_destroy(meshes[i]);
    rd_texture_destroy(texture);
    rd_texture_destroy(hole);
}

static void test_cutout_and_orientation(void)
{
    test_name = "cut-out";
    enum { N = 8 };
    rgba texels[N * N];         /* top left red, top right clear, bottom left green, bottom right blue */
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++)
            texels[y * N + x] = y < N / 2 ? (x < N / 2 ? (rgba){ 255, 0, 0, 255 } : (rgba){ 255, 255, 255, 0 })
                                          : (x < N / 2 ? (rgba){ 0, 255, 0, 255 } : (rgba){ 0, 0, 255, 255 });
    const n2o_texture texture = make_texture(N, N, 1, texels, N * N, false);
    const n2o_mesh front = quad_mesh(-50.0f, 50.0f, 50.0f, -50.0f, 100.0f, k_plain);
    const n2o_mesh behind = quad_mesh(-60.0f, 60.0f, 60.0f, -60.0f, 110.0f, (rgba){ 51, 51, 51, 255 });
    const n2o_view view = plain_view();
    /* The nearer one first: a discarded pixel must not write depth. */
    const n2o_draw draws[2] = { draw_of(front, texture, N2O_BLEND_CUTOUT, 0), draw_of(behind, 0, N2O_BLEND_OPAQUE, 0) };
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, draws, 2);
    expect(110, 70, (rgb){ 1.0f, 0.0f, 0.0f }, "u=0 v=0 is top left");
    expect(110, 170, (rgb){ 0.0f, 1.0f, 0.0f }, "v grows down");
    expect(210, 170, (rgb){ 0.0f, 0.0f, 1.0f }, "u grows right");
    expect(210, 70, (rgb){ 0.2f, 0.2f, 0.2f }, "hole shows what is behind");
    rd_mesh_destroy(front);
    rd_mesh_destroy(behind);
    rd_texture_destroy(texture);
}

static void test_fade(void)
{
    test_name = "fade";
    n2o_view view = plain_view();
    view.far_color[0] = 0.1f; view.far_color[1] = 0.5f; view.far_color[2] = 0.9f;
    view.fade_a = 1.0f; view.fade_b = -50.0f;           /* f = 1 - 50 / z */
    const float depth[3] = { 40.0f, 100.0f, 200.0f }, f[3] = { 0.0f, 0.5f, 0.75f };
    for (int i = 0; i < 3; i++) {
        const n2o_mesh mesh = quad_mesh(-10.0f, 10.0f, 10.0f, -10.0f, depth[i], k_white);
        n2o_draw draw = draw_of(mesh, 0, N2O_BLEND_OPAQUE, N2O_DRAW_FADE);
        draw.color[1] = 0.6f;
        frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
        expect(160, 120, (rgb){ n2o_lerp(1.0f, 0.1f, f[i]), n2o_lerp(0.6f, 0.5f, f[i]), n2o_lerp(1.0f, 0.9f, f[i]) }, "faded");
        rd_mesh_destroy(mesh);
    }
    /* A floor that runs behind the eye must not pick up the far colour near the eye. */
    view.far_color[0] = view.far_color[1] = view.far_color[2] = 0.0f;
    const n2o_vertex floor[4] = {
        { { -100.0f, -10.0f, 50.0f }, { 0.0f, 0.0f }, { 255, 255, 255, 255 }, { 0 } },
        { { 100.0f, -10.0f, 50.0f }, { 0.0f, 0.0f }, { 255, 255, 255, 255 }, { 0 } },
        { { 100.0f, -10.0f, -50.0f }, { 0.0f, 0.0f }, { 255, 255, 255, 255 }, { 0 } },
        { { -100.0f, -10.0f, -50.0f }, { 0.0f, 0.0f }, { 255, 255, 255, 255 }, { 0 } } };
    const n2o_mesh mesh = rd_mesh_create(floor, 4, k_quad, 6);
    const n2o_draw draw = draw_of(mesh, 0, N2O_BLEND_OPAQUE, N2O_DRAW_FADE);
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
    expect(160, 230, (rgb){ 1.0f, 1.0f, 1.0f }, "wall crossing the near plane");
    rd_mesh_destroy(mesh);
}

static void test_tube_fade(void)
{
    test_name = "tunnel fade";
    n2o_view view = plain_view();
    view.tube_fade[0] = 0.5f; view.tube_fade[1] = -0.125f; view.tube_fade[2] = -0.25f; view.tube_fade[3] = 0.0625f;
    const float path[4] = { 0.0f, 2.0f, 12.0f, 40.0f }, f[4] = { 0.5f, 0.25f, 0.5f, 1.0f };
    for (int i = 0; i < 4; i++) {
        n2o_vertex v[4];
        static const float corner[4][2] = { { -10.0f, 10.0f }, { 10.0f, 10.0f }, { 10.0f, -10.0f }, { -10.0f, -10.0f } };
        for (int c = 0; c < 4; c++)                     /* ring 200 of the tube, seen from ring 200 - path */
            v[c] = (n2o_vertex){ { corner[c][0], corner[c][1], 100.0f }, { 0.0f, 0.0f }, { 255, 255, 255, 255 }, { 200 & 127, 200 >> 7, 0, 0 } };
        const n2o_mesh mesh = rd_mesh_create(v, 4, k_quad, 6);
        n2o_draw draw = draw_of(mesh, 0, N2O_BLEND_OPAQUE, N2O_DRAW_FADE_TUBE | N2O_DRAW_TWO_SIDED);
        draw.path = path[i] - 200.0f;
        frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
        expect(160, 120, (rgb){ 1.0f - f[i], 1.0f - f[i], 1.0f - f[i] }, "by ring");
        view.tube_first = 12.0f;
        frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
        expect(160, 120, i < 3 ? (rgb){ 0.5f, 0.5f, 0.5f } : (rgb){ 0.0f, 0.0f, 0.0f }, "as the first ring that counts");
        view.tube_first = 0.0f;
        rd_mesh_destroy(mesh);
    }
}

static void test_lighting(void)
{
    test_name = "lighting";
    const n2o_mesh mesh = quad_mesh(-20.0f, 20.0f, 20.0f, -20.0f, 0.0f, (rgba){ 128, 128, 128, 255 });
    n2o_view view = plain_view();
    view.light_dir[0][2] = -1.0f;                                   /* towards the eye */
    view.light_color[0][0] = 0.5f; view.light_color[0][1] = 0.25f;
    view.light_dir[1][0] = 1.0f; view.light_color[1][2] = 1.0f;     /* from the right */
    view.light_dir[2][2] = 1.0f; view.light_color[2][1] = 1.0f;     /* from behind: adds nothing */
    view.ambient[0] = view.ambient[1] = view.ambient[2] = 0.2f;
    const float base = 128.0f / 255.0f;
    n2o_draw draw = draw_of(mesh, 0, N2O_BLEND_OPAQUE, N2O_DRAW_LIT);
    draw.model.m[2][3] = 100.0f;
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
    expect(160, 120, (rgb){ base * 0.7f, base * 0.45f, base * 0.2f }, "facing the light");

    /* Turned so its normal has 0.6 to the right, and scaled by 2, which must not change the light. */
    const float c = 0.8f * 2.0f, s = 0.6f * 2.0f;
    draw.model = (n2o_mat34){ { { c, 0.0f, -s, 0.0f }, { 0.0f, 2.0f, 0.0f, 0.0f }, { s, 0.0f, c, 100.0f } } };
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
    expect(160, 120, (rgb){ base * (0.2f + 0.4f), base * (0.2f + 0.2f), base * (0.2f + 0.6f) }, "turned and scaled");

    draw.flags = 0;
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, &draw, 1);
    expect(160, 120, (rgb){ base, base, base }, "unlit");
    rd_mesh_destroy(mesh);
}

static void test_culling(void)
{
    test_name = "culling";
    const rgb none = { 0.0f, 0.0f, 0.0f }, white = { 1.0f, 1.0f, 1.0f };
    const n2o_mesh clockwise = quad_mesh(-60.0f, 20.0f, -20.0f, -20.0f, 100.0f, k_white);
    const n2o_mesh counter = quad_mesh(60.0f, 20.0f, 20.0f, -20.0f, 100.0f, k_white);
    const n2o_view view = plain_view();
    n2o_draw draws[2] = { draw_of(clockwise, 0, N2O_BLEND_OPAQUE, 0), draw_of(counter, 0, N2O_BLEND_OPAQUE, 0) };
    frame_3d(none, &view, draws, 2);
    expect(96, 120, white, "clockwise is the front");
    expect(224, 120, none, "counter-clockwise is culled");
    draws[1].flags = N2O_DRAW_TWO_SIDED;
    frame_3d(none, &view, draws, 2);
    expect(224, 120, white, "two-sided");
    rd_mesh_destroy(clockwise);
    rd_mesh_destroy(counter);
}

static void test_depth(void)
{
    test_name = "depth";
    const n2o_mesh near = quad_mesh(-20.0f, 20.0f, 20.0f, -20.0f, 100.0f, (rgba){ 255, 0, 0, 255 });
    const n2o_mesh far = quad_mesh(-40.0f, 40.0f, 40.0f, -40.0f, 101.0f, (rgba){ 0, 0, 255, 255 });
    const n2o_mesh glow = quad_mesh(-10.0f, 10.0f, 10.0f, -10.0f, 50.0f, (rgba){ 0, 51, 0, 255 });
    const n2o_mesh cut = quad_mesh(-10.0f, 10.0f, 10.0f, -10.0f, 0.5f, k_white);
    const n2o_view view = plain_view();
    n2o_draw draws[3] = { draw_of(near, 0, N2O_BLEND_OPAQUE, 0),
                          draw_of(far, 0, N2O_BLEND_OPAQUE, 0), draw_of(cut, 0, N2O_BLEND_OPAQUE, 0) };
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, draws, 3);
    expect(160, 120, (rgb){ 1.0f, 0.0f, 0.0f }, "near over far; nearer than z_near is cut");
    expect(110, 120, (rgb){ 0.0f, 0.0f, 1.0f }, "far beside near");
    draws[0] = draw_of(glow, 0, N2O_BLEND_ADD, 0);
    draws[1] = draw_of(near, 0, N2O_BLEND_ADD, 0);
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, draws, 2);
    expect(160, 120, (rgb){ 1.0f, 0.2f, 0.0f }, "blended writes no depth");
    draws[0] = draw_of(near, 0, N2O_BLEND_OPAQUE, 0);
    draws[1] = draw_of(far, 0, N2O_BLEND_ADD, 0);
    draws[2] = draw_of(glow, 0, N2O_BLEND_ADD, 0);
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, draws, 3);
    expect(160, 120, (rgb){ 1.0f, 0.2f, 0.0f }, "blended is depth tested");
    draws[0] = draw_of(glow, 0, N2O_BLEND_ADD, 0);
    draws[1] = draw_of(near, 0, N2O_BLEND_OPAQUE, 0);
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, draws, 2);
    expect(160, 120, (rgb){ 1.0f, 0.2f, 0.0f }, "solid surfaces go under blended ones listed before them");
    rd_mesh_destroy(near);
    rd_mesh_destroy(far);
    rd_mesh_destroy(glow);
    rd_mesh_destroy(cut);
}

static void test_2d(void)
{
    test_name = "2D";
    const float black[3] = { 0.0f, 0.0f, 0.0f };
    const rgb none = { 0.0f, 0.0f, 0.0f }, white = { 1.0f, 1.0f, 1.0f };
    const n2o_view view = plain_view();
    const n2o_mesh scene = quad_mesh(-200.0f, 200.0f, 200.0f, -200.0f, 100.0f, (rgba){ 51, 0, 0, 255 });
    const n2o_mesh box = quad_mesh(10.0f, 20.0f, 50.0f, 40.0f, -7.0f, k_white);     /* y down: top is 20 */
    const n2o_draw wall = draw_of(scene, 0, N2O_BLEND_OPAQUE, 0);
    n2o_draw hud = draw_of(box, 0, N2O_BLEND_OPAQUE, N2O_DRAW_LIT | N2O_DRAW_FADE);  /* both ignored in 2D */
    rd_frame_begin(black);
    rd_draw_3d(&view, &wall, 1);
    rd_draw_2d(&hud, 1);
    rd_frame_end();
    grab();
    const rgb back = { 0.2f, 0.0f, 0.0f };
    expect(11, 21, white, "top left inside");
    expect(48, 38, white, "bottom right inside");
    expect(8, 30, back, "left of it");
    expect(52, 30, back, "right of it");
    expect(30, 18, back, "above it");
    expect(30, 42, back, "below it");

    rdvk_resize(640, 240);                              /* wide: centred, so x starts at pixel 160 */
    hud.model.m[0][3] = 100.0f;
    rd_frame_begin(black);
    rd_draw_2d(&hud, 1);
    rd_frame_end();
    grab();
    int w, h;
    rd_size(&w, &h);
    expect_true(w == 640 && h == 240 && picture_w == 640, "rd_size follows a resize");
    expect(160 + 112, 30, white, "centred on a wide screen");
    expect(160 + 108, 30, none, "left of it on a wide screen");
    expect(160 + 152, 30, none, "right of it on a wide screen");
    rdvk_resize(0, 0);
    rd_size(&w, &h);
    expect_true(w == 640 && h == 240, "minimising keeps the size");
    rdvk_resize(W, H);
    rd_mesh_destroy(scene);
    rd_mesh_destroy(box);
}

static void test_viewports(void)
{
    test_name = "viewport";
    const float black[3] = { 0.0f, 0.0f, 0.0f };
    const rgb none = { 0.0f, 0.0f, 0.0f };
    const n2o_mesh mesh = quad_mesh(-30.0f, 30.0f, 30.0f, -30.0f, 100.0f, k_white);
    n2o_draw red = draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0), green = red;
    red.color[1] = red.color[2] = green.color[0] = green.color[2] = 0.0f;
    n2o_view top = plain_view(), bottom = plain_view();
    top.viewport[2] = bottom.viewport[2] = W;
    top.viewport[3] = bottom.viewport[3] = bottom.viewport[1] = H / 2;
    rd_frame_begin(black);
    rd_draw_3d(&top, &red, 1);
    rd_draw_3d(&bottom, &green, 1);
    rd_frame_end();
    grab();
    /* 60 pixels stand for 75 units, across as well as down. */
    expect(160, 60, (rgb){ 1.0f, 0.0f, 0.0f }, "top half");
    expect(160, 180, (rgb){ 0.0f, 1.0f, 0.0f }, "bottom half");
    expect(160 + 22, 60, (rgb){ 1.0f, 0.0f, 0.0f }, "square stays square, inside");
    expect(160 + 27, 60, none, "square stays square, outside");
    expect(160, 60 + 27, none, "below the square");
    rd_mesh_destroy(mesh);
}

static void test_dynamic(void)
{
    test_name = "dynamic";
    const float black[3] = { 0.0f, 0.0f, 0.0f };
    const n2o_view view = plain_view();
    n2o_vertex a[4], b[4];
    quad(a, -60.0f, 20.0f, -20.0f, -20.0f, 100.0f, (rgba){ 255, 0, 0, 255 });
    quad(b, 20.0f, 20.0f, 60.0f, -20.0f, 100.0f, (rgba){ 0, 255, 0, 255 });
    expect_true(!rd_mesh_dynamic(a, 4, k_quad, 6), "none outside a frame");
    for (int frame = 0; frame < 5; frame++) {           /* more than the frames in flight */
        rd_frame_begin(black);
        const n2o_draw draws[2] = { draw_of(rd_mesh_dynamic(a, 4, k_quad, 6), 0, N2O_BLEND_OPAQUE, 0),
                                    draw_of(rd_mesh_dynamic(b, 4, k_quad, 6), 0, N2O_BLEND_OPAQUE, 0) };
        expect_true(draws[0].mesh && draws[1].mesh, "handles");
        rd_draw_3d(&view, draws, 2);
        rd_frame_end();
    }
    grab();
    expect(96, 120, (rgb){ 1.0f, 0.0f, 0.0f }, "first mesh");
    expect(224, 120, (rgb){ 0.0f, 1.0f, 0.0f }, "second mesh");

    static n2o_vertex many[N2O_MAX_DYNAMIC_VERTICES];
    rd_frame_begin(black);
    expect_true(rd_mesh_dynamic(many, N2O_MAX_DYNAMIC_VERTICES, k_quad, 6) != 0, "the whole budget fits");
    expect_true(!rd_mesh_dynamic(a, 4, k_quad, 6), "0 when the budget is spent");
    rd_frame_end();
}

static void test_sampling(void)
{
    test_name = "sampling";
    const rgb red = { 1.0f, 0.0f, 0.0f }, green = { 0.0f, 1.0f, 0.0f }, none = { 0.0f, 0.0f, 0.0f };
    /* A red 16x16 level over green smaller ones: large on screen it is red, tiny it is green. */
    rgba chain[16 * 16 + 8 * 8 + 4 * 4 + 2 * 2 + 1];
    const uint32_t count = sizeof chain / sizeof *chain;
    for (uint32_t i = 0; i < count; i++)
        chain[i] = i < 256 ? (rgba){ 255, 0, 0, 255 } : (rgba){ 0, 255, 0, 255 };
    const n2o_texture mipped = make_texture(16, 16, 5, chain, count, false);
    /* Left half red, right half green, drawn with u from 0 to 2. */
    rgba halves[16 * 16];
    for (int i = 0; i < 256; i++)
        halves[i] = i % 16 < 8 ? (rgba){ 255, 0, 0, 255 } : (rgba){ 0, 255, 0, 255 };
    const n2o_texture wrapped = make_texture(16, 16, 1, halves, 256, true);
    const n2o_texture clamped = make_texture(16, 16, 1, halves, 256, false);
    n2o_vertex v[4];
    quad(v, -50.0f, 20.0f, 50.0f, -20.0f, 100.0f, k_plain);
    v[1].uv[0] = v[2].uv[0] = 2.0f;
    const n2o_mesh twice = rd_mesh_create(v, 4, k_quad, 6);
    const n2o_mesh large = quad_mesh(-50.0f, 50.0f, 50.0f, -50.0f, 100.0f, k_plain);
    const n2o_mesh tiny = quad_mesh(-2.0f, 2.0f, 2.0f, -2.0f, 100.0f, k_plain);
    const n2o_view view = plain_view();
    n2o_draw draw = draw_of(large, mipped, N2O_BLEND_OPAQUE, 0);
    frame_3d(none, &view, &draw, 1);
    expect(160, 120, red, "largest level close up");
    draw.mesh = tiny;
    frame_3d(none, &view, &draw, 1);
    expect(160, 120, green, "smaller level far away");
    draw.mesh = twice;
    draw.texture = wrapped;
    frame_3d(none, &view, &draw, 1);
    expect(100, 120, red, "first copy");
    expect(180, 120, red, "repeats");
    draw.texture = clamped;
    frame_3d(none, &view, &draw, 1);
    expect(180, 120, green, "clamps");

    const n2o_image lie = { 64, 64, 1, 0 };             /* a header without its pixels */
    expect_true(!rd_texture_create(&lie, sizeof lie, false), "short image refused");
    rd_mesh_destroy(twice);
    rd_mesh_destroy(large);
    rd_mesh_destroy(tiny);
    rd_texture_destroy(mipped);
    rd_texture_destroy(wrapped);
    rd_texture_destroy(clamped);
}

static void test_moving(void)
{
    test_name = "moving parts";
    const rgb none = { 0.0f, 0.0f, 0.0f }, white = { 1.0f, 1.0f, 1.0f };
    const n2o_view view = plain_view();
    n2o_vertex v[4];
    n2o_hd_vertex m[4];
    quad(v, -10.0f, 10.0f, 10.0f, -10.0f, 100.0f, k_white);
    for (int i = 0; i < 4; i++)             /* left side: handle 0, right side: half of 0 and all of 19 */
        m[i] = (n2o_hd_vertex){ v[i], { 0, i == 1 || i == 2 ? 19 : 255 }, { i == 1 || i == 2 ? 128 : 255, 255 } };
    const n2o_mesh mesh = rd_mesh_create_moving(m, 4, k_quad, 6);
    n2o_draw draws[3] = { draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0) };
    frame_3d(none, &view, draws, 1);        /* without handles it stands as it was made */
    expect(160, 120, white, "at rest");
    expect(160 + 20, 120, none, "beside it");

    n2o_vec3 by[N2O_MAX_HANDLES] = { { 40.0f, 0.0f, 0.0f } }, other[N2O_MAX_HANDLES] = { { 0.0f, 0.0f, 0.0f } };
    by[19] = n2o_v3(20.0f, 30.0f, 0.0f);
    draws[0].handles = by;
    draws[0].handle_count = N2O_MAX_HANDLES;
    frame_3d(none, &view, draws, 1);        /* left edge at 30, right edge at 10 + 20 + 20 = 50, 30 higher */
    expect(160 + 35 * 8 / 5, 120 - 7 * 8 / 5, white, "the left edge follows its handle");
    expect(160 + 48 * 8 / 5, 120 - 30 * 8 / 5, white, "the right edge follows two, by weight");
    expect(160, 120, none, "nothing is left behind");
    expect(160 + 48 * 8 / 5, 120, none, "the right edge is higher");

    /* Two draws of one mesh with handles of their own, an ordinary one between, and the matrix after the handles. */
    const n2o_mesh still = quad_mesh(-10.0f, -40.0f, 10.0f, -60.0f, 100.0f, k_white);
    by[0] = n2o_v3(0.0f, 10.0f, 0.0f);
    by[19] = n2o_v3(0.0f, 5.0f, 0.0f);
    draws[0].model.m[0][0] = draws[0].model.m[1][1] = 2.0f;
    draws[1] = draw_of(still, 0, N2O_BLEND_OPAQUE, 0);
    draws[2] = draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0);
    draws[2].handles = other;
    draws[2].handle_count = N2O_MAX_HANDLES;
    draws[2].model.m[0][3] = -60.0f;
    frame_3d(none, &view, draws, 3);
    expect(160, 120 - 35 * 8 / 5, white, "scaled after it was moved");
    expect(160, 120 + 4, none, "all of it was moved");
    expect(160, 120 + 50 * 8 / 5, white, "the ordinary mesh between them");
    expect(160 - 60 * 8 / 5, 120, white, "the second draw has its own handles");

    /* More handles than a frame has room for: those models stand still, nothing else is lost. */
    enum { MANY = 1000 };
    static n2o_draw crowd[MANY];
    static n2o_vec3 far_away[MANY][N2O_MAX_HANDLES];
    for (int i = 0; i < MANY; i++) {
        crowd[i] = draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0);
        for (int h = 0; h < (int)N2O_MAX_HANDLES; h++)
            far_away[i][h] = n2o_v3(0.0f, 500.0f, 0.0f);
        crowd[i].handles = far_away[i];
        crowd[i].handle_count = N2O_MAX_HANDLES;
    }
    frame_3d(none, &view, crowd, MANY);
    expect(160, 120, white, "past the budget: at rest");
    draws[0] = draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0);
    draws[0].handles = far_away[0];
    draws[0].handle_count = N2O_MAX_HANDLES + 1;
    frame_3d(none, &view, draws, 1);
    expect(160, 120, white, "too many handles: at rest");
    rd_mesh_destroy(mesh);
    rd_mesh_destroy(still);
}

static void test_walls(void)
{
    test_name = "walls that move";
    const rgb none = { 0.0f, 0.0f, 0.0f }, white = { 1.0f, 1.0f, 1.0f };
    n2o_view view = plain_view();
    n2o_wall_vertex w[4];
    n2o_vertex v[4];
    quad(v, -10.0f, 10.0f, 10.0f, -10.0f, 100.0f, k_white);
    for (int i = 0; i < 4; i++)             /* left side: place 0, right side: place 31 and half of the movement; axes turned */
        w[i] = (n2o_wall_vertex){ v[i], { 0, i == 1 || i == 2 ? 8192 : 16384, 0, i == 1 || i == 2 ? 31 : 0 },
                                  { i == 1 || i == 2 ? 8192 : 16384, 0, 0, i < 2 ? 0 : 24 } };
    const n2o_mesh mesh = rd_mesh_create_walls(w, 4, k_quad, 6);
    n2o_draw draw = draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0);
    frame_3d(none, &view, &draw, 1);
    expect(160, 120, white, "at rest");
    n2o_vec3 by[N2O_WALL_PLACES] = { { 10.0f, 30.0f, 0.0f } };
    by[31] = n2o_v3(20.0f, 80.0f, 0.0f);
    draw.handles = by;
    draw.handle_count = N2O_WALL_PLACES;
    frame_3d(none, &view, &draw, 1);        /* 10 up; the left edge to -10 + 30, the right one to 10 + 40 */
    expect(160 + 22 * 8 / 5, 120 - 10 * 8 / 5, white, "along the axes of the ring");
    expect(160 + 48 * 8 / 5, 120 - 18 * 8 / 5, white, "by its share");
    expect(160, 120, none, "nothing is left behind");

    n2o_mat34 rows[2 * N2O_WALL_ROWS];      /* the upper edge stands on the first row, the lower one on the last */
    for (int i = 0; i < 2 * N2O_WALL_ROWS; i++) {
        rows[i] = n2o_mat_identity();
        rows[i].m[1][3] = i == 0 ? 20.0f : i == N2O_WALL_ROWS - 1 ? -30.0f : 500.0f;
    }
    n2o_draw both[2] = { draw, draw };
    both[0].handles = NULL;
    both[0].rows = rows;
    both[1].rows = rows + N2O_WALL_ROWS;    /* another block: far away */
    frame_3d(none, &view, both, 2);
    expect(160, 120 - 28 * 8 / 5, white, "the first row");
    expect(160, 120 + 38 * 8 / 5, white, "the last row");
    expect(160, 120 - 35 * 8 / 5, none, "no higher");
    rd_mesh_destroy(mesh);

    /* Light: only where it was put, only in the set that is asked for, only in its own frame. */
    for (int i = 0; i < 4; i++)
        w[i].v.color[0] = w[i].v.color[1] = w[i].v.color[2] = 128;
    const n2o_mesh lit = rd_mesh_create_walls(w, 4, k_quad, 6);
    const float half = 128.0f / 255.0f;
    draw = draw_of(lit, 0, N2O_BLEND_OPAQUE, N2O_DRAW_FADE_TUBE);
    const float clear[3] = { 0.0f, 0.0f, 0.0f };
    for (int frame = 0; frame < 6; frame++) {
        rd_frame_begin(clear);
        int16_t (*to)[4] = frame % 3 == 0 ? rd_mesh_light(lit, frame / 3, 0, 4) : NULL;
        for (int i = 0; to && i < 4; i++) {
            to[i][0] = (int16_t)(N2O_LIGHT_ONE * 0.25f);
            to[i][1] = (int16_t)(N2O_LIGHT_ONE * -0.25f);
            to[i][2] = 32767;
            to[i][3] = 0;
        }
        rd_draw_3d(&view, &draw, 1);
        rd_frame_end();
        grab();
        expect(160, 120, frame == 0 ? (rgb){ half + 0.25f, half - 0.25f, 1.0f } : (rgb){ half, half, half }, frame ? "without light" : "with light");
    }
    rd_frame_begin(clear);
    expect_true(!rd_mesh_light(lit, 0, 2, 3) && !rd_mesh_light(lit, N2O_LIGHT_SETS, 0, 1) && !rd_mesh_light(0, 0, 0, 1), "light past the mesh");
    rd_frame_end();
    rd_mesh_destroy(lit);
}

/* A quarter of a turn: eight pixels of 240 at h = 160, which is 5 units at 100. */
static void test_wave(void)
{
    test_name = "wobble";
    const rgb none = { 0.0f, 0.0f, 0.0f }, white = { 1.0f, 1.0f, 1.0f };
    n2o_view view = plain_view();
    n2o_vertex v[4];
    quad(v, -40.0f, 40.0f, 0.0f, -40.0f, 200.0f, k_white);
    v[0].normal[3] = v[1].normal[3] = v[2].normal[3] = v[3].normal[3] = 127;
    const n2o_mesh mesh = rd_mesh_create(v, 4, k_quad, 6);
    n2o_draw draw = draw_of(mesh, 0, N2O_BLEND_OPAQUE, N2O_DRAW_WAVE);
    view.wave[1] = -0.25f;
    view.wave[3] = 0.05f;                   /* 200 * 0.05 = 10 units to the right, 8 pixels here */
    frame_3d(none, &view, &draw, 1);
    expect(160 + 6, 120, white, "to the right");
    expect(160 + 11, 120, none, "by eight pixels");
    draw.flags = 0;
    frame_3d(none, &view, &draw, 1);
    expect(160 + 6, 120, none, "only when asked");
    draw.flags = N2O_DRAW_WAVE;
    draw.model.m[2][3] = -100.0f;
    frame_3d(none, &view, &draw, 1);
    expect(160 + 6, 120, none, "nothing that is near");
    rd_mesh_destroy(mesh);
}

static void test_plain_texture(void)
{
    test_name = "plain texture";
    const rgb red = { 1.0f, 0.0f, 0.0f }, green = { 0.0f, 1.0f, 0.0f }, none = { 0.0f, 0.0f, 0.0f };
    const rgba texels[5] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 255, 0, 255 }, { 255, 0, 0, 255 }, { 0, 0, 255, 255 } };
    const n2o_texture plain = make_texture_of(2, 2, 2, texels, 5, false, true), smooth = make_texture_of(2, 2, 2, texels, 5, false, false);
    const n2o_mesh large = quad_mesh(-50.0f, 50.0f, 50.0f, -50.0f, 100.0f, k_plain), tiny = quad_mesh(-0.5f, 0.5f, 0.5f, -0.5f, 100.0f, k_plain);
    const n2o_view view = plain_view();
    n2o_draw draw = draw_of(large, plain, N2O_BLEND_OPAQUE, 0);
    frame_3d(none, &view, &draw, 1);
    expect(156, 60, red, "hard edge, left of it");
    expect(164, 60, green, "hard edge, right of it");
    expect(100, 124, green, "hard edge below");
    draw.texture = smooth;
    frame_3d(none, &view, &draw, 1);
    expect(160, 60, (rgb){ 0.5f, 0.5f, 0.0f }, "the other is smooth there");
    draw.mesh = tiny;
    draw.texture = plain;
    frame_3d(none, &view, &draw, 1);
    const uint8_t* p = picture + 3 * (120 * picture_w + 160);
    expect_true(p[2] < 8, "the small level is never used");
    rd_mesh_destroy(large);
    rd_mesh_destroy(tiny);
    rd_texture_destroy(plain);
    rd_texture_destroy(smooth);
}

static void test_bad_draws(void)
{
    test_name = "bad draws";
    const n2o_mesh mesh = quad_mesh(-20.0f, 20.0f, 20.0f, -20.0f, 100.0f, k_white);
    const n2o_view view = plain_view();
    n2o_draw draws[4];
    for (int i = 0; i < 4; i++)
        draws[i] = draw_of(mesh, 0, N2O_BLEND_OPAQUE, 0);
    draws[0].mesh = 0;
    draws[1].mesh = 0x8005;             /* a dynamic handle from an earlier frame */
    draws[2].first_index = 3;           /* runs past the end */
    draws[3].blend = N2O_BLEND_COUNT;
    frame_3d((rgb){ 0.0f, 0.0f, 0.0f }, &view, draws, 4);
    expect(160, 120, (rgb){ 0.0f, 0.0f, 0.0f }, "skipped");
    rd_mesh_destroy(mesh);
}

int main(int argc, char** argv)
{
    snprintf(picture_path, sizeof picture_path, "%s/test_render.ppm", argc > 1 ? argv[1] : ".");
    rdvk_configure(NULL, W, H);
    if (!rd_init()) {
        rd_shutdown();
        return 1;
    }
    test_blend_modes();
    test_cutout_and_orientation();
    test_fade();
    test_tube_fade();
    test_lighting();
    test_culling();
    test_depth();
    test_2d();
    test_viewports();
    test_dynamic();
    test_sampling();
    test_moving();
    test_walls();
    test_wave();
    test_plain_texture();
    test_bad_draws();
    free(picture);
    const bool lost = rdvk_failed();
    rd_shutdown();
    remove(picture_path);
    const uint32_t messages = rdvk_validation_errors();
    printf("test_render: %d checks, %d failures, %u validation messages%s\n", checks, failures, messages,
           lost ? ", device lost" : "");
    return failures || messages || lost;
}
