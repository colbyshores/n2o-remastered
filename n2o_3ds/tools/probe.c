/* A scene for the renderer alone, linked instead of the game's app.c by `make probe`. It covers
 * what the fly-through does not: texture orientation, winding, every blend mode, the 2D path, a
 * sub-rectangle viewport, the dynamic buffer, near-plane straddling and stereo parallax.
 * What each part must look like is said beside it. */
#include "n2o/bench.h"
#include "n2o/platform.h"
#include "n2o/render.h"

#include <stdlib.h>
#include <string.h>

static struct {
    n2o_config config;
    n2o_mesh quad, reversed, card;
    n2o_texture texture;
    n2o_draw scene[16], corner[1], hud[24];
    int frame;
} probe;

/* Unit quad in x,y facing the eye (which looks along +z), clockwise on screen. */
static n2o_mesh make_quad(bool reversed, uint8_t shade)
{
    n2o_vertex v[4] = {
        { { -1.0f, 1.0f, 0.0f }, { 0.0f, 0.0f }, { 0 }, { 0, 0, -127, 0 } },
        { { 1.0f, 1.0f, 0.0f }, { 1.0f, 0.0f }, { 0 }, { 0, 0, -127, 0 } },
        { { 1.0f, -1.0f, 0.0f }, { 1.0f, 1.0f }, { 0 }, { 0, 0, -127, 0 } },
        { { -1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0 }, { 0, 0, -127, 0 } },
    };
    static const uint16_t cw[6] = { 0, 1, 2, 0, 2, 3 }, ccw[6] = { 0, 2, 1, 0, 3, 2 };
    for (int i = 0; i < 4; i++) {
        memset(v[i].color, shade, 3);
        v[i].color[3] = shade == 128 ? 128 : 255;
    }
    return rd_mesh_create(v, 4, reversed ? ccw : cw, 6);
}

/* main_3ds.c asks for the experiment with detailed insects; there is none here. */
bool n2o_bench_stereo(void) { return false; }
void n2o_bench_add(const n2o_bench_sample* sample) { (void)sample; }
bool n2o_bench_report(void (*line)(const char* text)) { (void)line; return false; }

bool n2o_app_init(const n2o_config* config)
{
    probe.config = *config;
    if (!rd_init())
        return false;
    probe.quad = make_quad(false, 255);
    probe.reversed = make_quad(true, 255);
    probe.card = make_quad(false, 128);
    /* tools/probe.png through tex3ds, staged where the pack would be: red top-left, green
     * top-right, blue bottom-left, clear bottom-right. */
    size_t size;
    void* blob = plat_read_file("n2o.pak", &size);
    probe.texture = rd_texture_create(blob, (uint32_t)size, true);
    free(blob);
    plat_log("probe: meshes %d %d %d, texture %d", probe.quad, probe.reversed, probe.card, probe.texture);
    return probe.quad && probe.reversed && probe.card && probe.texture;
}

static n2o_draw place(n2o_mesh mesh, n2o_vec3 at, float sx, float sy, float r, float g, float b, float a)
{
    return (n2o_draw){ .mesh = mesh, .index_count = 6, .color = { r, g, b, a },
                       .model = { { { sx, 0.0f, 0.0f, at.x }, { 0.0f, sy, 0.0f, at.y }, { 0.0f, 0.0f, 1.0f, at.z } } } };
}

bool n2o_app_frame(const n2o_pad pads[2])
{
    (void)pads;
    static const float slate[3] = { 0.10f, 0.12f, 0.20f };
    uint32_t n = 0, h = 0;
    n2o_draw* s = probe.scene;
    rd_frame_begin(slate);

    /* Far from the origin on purpose: with 24-bit shader floats this only stays steady because the
     * renderer moves the origin to the eye. */
    const n2o_vec3 eye = { 120000.0f, 300.0f, 90000.0f };
    n2o_view view = {
        .view = n2o_mat_view(n2o_v3(1.0f, 0.0f, 0.0f), n2o_v3(0.0f, 1.0f, 0.0f), n2o_v3(0.0f, 0.0f, 1.0f), eye),
        .tan_half_fov_y = 0.375f, .z_near = 32.0f, .z_far = 40000.0f,
        .light_dir = { { 0.0f, 0.0f, -1.0f } }, .light_color = { { 0.5f, 0.5f, 0.5f } }, .ambient = { 0.25f, 0.25f, 0.25f },
        .far_color = { 1.0f, 0.0f, 1.0f }, .fade_a = 1.1f, .fade_b = -2800.0f,
        .tube_fade = { 2140.0f / 4096.0f, -670.0f / 4096.0f, -530.0f / 4096.0f, 220.0f / 4096.0f }, .tube_first = -1.0f, .convergence = 1536.0f,
    };
#define AT(X, Y, Z) n2o_add(eye, n2o_v3(X, Y, Z))
    /* Left column at the convergence distance: no parallax. Top: the texture as described, clear
     * corner cut out. Middle: a white front face. Bottom: nothing, its back is towards us. */
    s[n] = place(probe.card, AT(-700.0f, 340.0f, 1536.0f), 120.0f, 120.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    s[n].texture = probe.texture; s[n++].blend = N2O_BLEND_CUTOUT;
    s[n++] = place(probe.quad, AT(-700.0f, 60.0f, 1536.0f), 120.0f, 120.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    s[n++] = place(probe.reversed, AT(-700.0f, -220.0f, 1536.0f), 120.0f, 120.0f, 1.0f, 0.0f, 0.0f, 1.0f);
    /* 0.75 grey: ambient 0.25 + light 0.5. Then the same quad half way to magenta (f = 0.5). */
    s[n] = place(probe.quad, AT(-400.0f, 340.0f, 1536.0f), 120.0f, 120.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    s[n].model.m[2][2] = 120.0f; s[n++].flags = N2O_DRAW_LIT;
    s[n] = place(probe.quad, AT(-1215.0f, 182.0f, 4666.0f), 364.0f, 364.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    s[n++].flags = N2O_DRAW_FADE;
    /* Yellow, far: in stereo it must sit deeper than the glass, the cyan one nearer. */
    s[n++] = place(probe.quad, AT(0.0f, 2600.0f, 12000.0f), 600.0f, 600.0f, 1.0f, 1.0f, 0.0f, 1.0f);
    s[n++] = place(probe.quad, AT(100.0f, 100.0f, 768.0f), 40.0f, 40.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    /* A floor from behind the eye to far ahead, rebuilt every frame: green with no holes, fading to
     * magenta in the distance and not magenta at our feet. */
    n2o_vertex floor[4] = {
        { { -900.0f, 0.0f, 6000.0f }, { 0.0f, 0.0f }, { 0, 160, 0, 255 }, { 0 } },
        { { 900.0f, 0.0f, 6000.0f }, { 1.0f, 0.0f }, { 0, 160, 0, 255 }, { 0 } },
        { { 900.0f, 0.0f, -3000.0f }, { 1.0f, 1.0f }, { 0, 160, 0, 255 }, { 0 } },
        { { -900.0f, 0.0f, -3000.0f }, { 0.0f, 1.0f }, { 0, 160, 0, 255 }, { 0 } },
    };
    static const uint16_t order[6] = { 0, 1, 2, 0, 2, 3 };
    s[n] = place(rd_mesh_dynamic(floor, 4, order, 6), AT(0.0f, -420.0f, 0.0f), 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    s[n++].flags = N2O_DRAW_FADE;
    /* Third row, second column: a tube wall 10 rings away (ring 200 = 72 + 128, camera at 190). The
     * fade is (220 * 10 - 530) / 4096 = 0.408, so 255 151 255; LIT and FADE must not count. */
    n2o_vertex wall[4];
    memcpy(wall, floor, sizeof wall);
    for (int i = 0; i < 4; i++) {
        wall[i].pos[0] = i == 0 || i == 3 ? -1.0f : 1.0f;
        wall[i].pos[1] = i < 2 ? 1.0f : -1.0f;
        wall[i].pos[2] = 0.0f;
        memset(wall[i].color, 255, 4);
        wall[i].normal[0] = 72; wall[i].normal[1] = 1;
    }
    s[n] = place(rd_mesh_dynamic(wall, 4, order, 6), AT(-400.0f, -200.0f, 1536.0f), 120.0f, 120.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    s[n].path = -190.0f;
    s[n++].flags = N2O_DRAW_FADE_TUBE | N2O_DRAW_LIT | N2O_DRAW_FADE;
    rd_draw_3d(&view, s, n);

    /* A second view in the top right corner only: a white square centred in it. */
    static n2o_view inset;
    inset = view;
    inset.viewport[0] = 330; inset.viewport[1] = 10; inset.viewport[2] = 60; inset.viewport[3] = 40;
    probe.corner[0] = place(probe.quad, AT(0.0f, 0.0f, 1000.0f), 200.0f, 200.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    rd_draw_3d(&inset, probe.corner, 1);

    /* 2D: a grey band, then one orange square per blend mode in enum order, then a red pixel-wide
     * frame on the virtual 320x240 screen (x 40..359 on the panel). */
    n2o_draw* d = probe.hud;
    d[h++] = place(probe.quad, n2o_v3(160.0f, 200.0f, 0.0f), 150.0f, 22.0f, 0.5f, 0.5f, 0.5f, 1.0f);
    for (int b = 0; b < N2O_BLEND_COUNT; b++) {
        d[h] = place(probe.quad, n2o_v3(34.0f + 42.0f * (float)b, 200.0f, 0.0f), 16.0f, 16.0f, 0.8f, 0.4f, 0.0f, b == N2O_BLEND_ALPHA ? 0.25f : 1.0f);
        d[h++].blend = (uint8_t)b;
    }
    /* Upright here too: red top-left, and the clear corner shows the scene. */
    d[h] = place(probe.card, n2o_v3(290.0f, 150.0f, 0.0f), 16.0f, -16.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    d[h].texture = probe.texture; d[h++].blend = N2O_BLEND_CUTOUT;
    d[h++] = place(probe.quad, n2o_v3(160.0f, 0.5f, 0.0f), 160.0f, 0.5f, 1.0f, 0.0f, 0.0f, 1.0f);
    d[h++] = place(probe.quad, n2o_v3(160.0f, 239.5f, 0.0f), 160.0f, 0.5f, 1.0f, 0.0f, 0.0f, 1.0f);
    d[h++] = place(probe.quad, n2o_v3(0.5f, 120.0f, 0.0f), 0.5f, 120.0f, 1.0f, 0.0f, 0.0f, 1.0f);
    d[h++] = place(probe.quad, n2o_v3(319.5f, 120.0f, 0.0f), 0.5f, 120.0f, 1.0f, 0.0f, 0.0f, 1.0f);
    rd_draw_2d(d, h);
    rd_frame_end();

    if (probe.config.max_frames && ++probe.frame >= probe.config.max_frames) {
        if (probe.config.capture_path && !rd_capture(probe.config.capture_path))
            plat_log("capture failed");
        plat_log("done: %d frames", probe.frame);
        return false;
    }
    return true;
}

void n2o_app_shutdown(void) { rd_shutdown(); }
