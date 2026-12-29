/* render.h on Citro3D. The core's draw lists are kept by pointer and drawn once per eye at
 * rd_frame_end; vertices are transformed, lit and faded in shaders/n2o.v.pica. */
#include "n2o/platform.h"
#include "n2o/prof.h"
#include "n2o/render.h"
#include "port_3ds.h"

#include <3ds.h>
#include <citro3d.h>
#include <tex3ds.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "n2o_shbin.h"

#define SCREEN_W 400
#define SCREEN_H 240
#define MAX_MESHES 1024u
#define MAX_TEXTURES 1024u
#define MAX_PASSES 16u
#define MAX_DYNAMIC 1024u
#define DYNAMIC_FLAG 0x8000u

/* Both eyes share this buffer and overflowing it is a silent svcBreak. A draw that changes every
 * piece of state, handles and rows included, needs under 500 words; draws are dropped and counted once less than
 * COMMAND_RESERVE words are left. */
#define COMMAND_BYTES (1024u * 1024u)
#define COMMAND_RESERVE 1024u

/* libctru rebuilds the whole linear heap over live data if an allocation empties it exactly. */
#define LINEAR_MARGIN (64u * 1024u)

/* Total left/right disparity of something infinitely far away, slider at the top. Small on purpose:
 * bright walls on black ghost. To be tuned on a console. */
#define STEREO_FAR_PIXELS 10.0f

#define TRANSFER_FLAGS (GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8))

/* What a mesh's vertices are; attributes[] and vertex_size[] by this. HANDLES has NO_HANDLE for 255. */
enum { PLAIN, HANDLES, WALLS, KINDS };      /* n2o_vertex, n2o_hd_vertex, n2o_wall_vertex */
/* Light beside the vertices of walls: two copies, as of everything rewritten each frame, and what of each is not zero. */
#define MAX_LIT 512u
typedef struct {
    int16_t (*at[2])[4];
    struct { uint16_t first, count; } lit[2][MAX_LIT];
    uint32_t lit_count[2], frame, low, high;    /* frame: the last with light; low, high: vertices to flush */
} wall_light;
typedef struct { void* vertices; uint16_t* indices; uint32_t vertex_count, index_count; int kind; wall_light* light; } gpu_mesh;
#define MAX_HANDLES 32                  /* the shader's array */
#define NO_HANDLE MAX_HANDLES           /* its last entry, always zero */
_Static_assert(N2O_WALL_PLACES <= MAX_HANDLES && N2O_MAX_HANDLES <= MAX_HANDLES, "handles of the shader");
typedef struct { bool flat; n2o_view view; const n2o_draw* draws; uint32_t count; } draw_pass;

/* The top screen's three looks: one 400x240 picture, the two eyes' pair, or one 800x240 picture across the
 * whole panel (800px mode). Only the wide boundary rebuilds the targets — mono and stereo share the 400x240
 * pair and only move the mode — and a change waits MODE_STEADY frames at the new wish; targets a failed change
 * left missing come back with the next confirmed one. 2x AA is a size, not a fourth look: it rebuilds the
 * targets of whichever look is current, and a change of it is a change of the wish like a change of the look. */
enum { DISPLAY_MONO, DISPLAY_STEREO, DISPLAY_WIDE };
enum { MODE_STEADY = 3 };

static struct {
    bool ready, in_frame, gpu_busy, stereo;
    int mode;                               /* which of the three the targets are made for */
    int out_w;                              /* their physical width: 800 in wide mode, else the logical 400 */
    bool aa;                                /* the targets are the 2x1 supersampled size: the sideways 240 axis doubled */
    bool mode_known;                        /* the first frame sets its mode at once; after that it is debounced */
    DVLB_s* dvlb;
    shaderProgram_s program;
    C3D_RenderTarget* target[2];
    C3D_AttrInfo attributes[KINDS];
    struct {
        int mv, proj, glass, side, origin, tint, light_dir, light_color, ambient, far_color, fade, tube_fade, ring, lit, faded, in_tube, handles, moving,
            wave, waving, rows, walls, bent, glowing;
    } u;
    gpu_mesh meshes[MAX_MESHES];            /* [0] unused */
    C3D_Tex textures[MAX_TEXTURES];         /* [0] unused; free when data is NULL */
    /* Two of each: the GPU draws the last frame from one while the core fills the other. */
    n2o_vertex* dynamic_vertices[2];
    uint16_t* dynamic_indices[2];
    int filling;
    uint32_t frame;                         /* number of the one being filled, from 1 */
    gpu_mesh* lit_mesh;                     /* the one with light in this frame: there is one tube */
    uint32_t dynamic_vertex_count, dynamic_index_count, dynamic_count;
    gpu_mesh dynamic[MAX_DYNAMIC];
    draw_pass passes[MAX_PASSES];
    uint32_t pass_count;
    u32 clear_color;
    rd_c3d_totals totals;
} rd;

/* What the command list being recorded has already set. */
static struct {
    const n2o_draw* model_of;               /* draw whose model matrix is loaded */
    const gpu_mesh* mesh;
    const n2o_vec3* handles;                /* whose movement is loaded */
    int handle_count, handles_loaded;       /* loaded: entries that may not be zero */
    const n2o_mat34* rows;
    int texture, blend, cull, lit, faded, in_tube, waving, bent, glowing, moving, walls, kind;
    float tint[4], path;
} bound;

/* ---- the top screen's mode: what the frame, the harness and the core have to say about it ---- */

static float depth_factor = 1.0f;
static int forced_stereo = -1;
void rd_c3d_force_stereo(int on) { forced_stereo = on; }
void rd_stereo_depth(float factor) { depth_factor = n2o_clamp(factor, 0.0f, 2.0f); }

static bool wide_asked;                     /* what the core asked for with rd_wide_mode */
static int forced_wide = -1;                /* the hardware harness's override */
static bool wide_failed;                    /* the wide target or gfxIsWide did not come up: no retry storm */
static bool aa_asked;                       /* what the core asked for with rd_aa_2x */
static int forced_aa = -1;                  /* the hardware harness's override */
static bool aa_failed;                      /* the oversized target did not come up: no retry storm */
static int mode_wanted, mode_steady;        /* the debouncer: frames the wanted mode and AA state have held */
static bool mode_aa_wanted;

void rd_c3d_force_wide(int on) { forced_wide = on; }
void rd_c3d_force_aa(int on)
{
    if (forced_aa == on)
        return;
    forced_aa = on;
    aa_failed = false;                            /* a fresh forcing may try the oversized target again */
    mode_steady = 0;
}

/* The PICA display transfer box-downscales an oversized target to the panel: 2x1 supersampling, the
 * framebuffer's sideways 240 axis doubled. Every 3DS model has it (plat_has_aa_2x); a target that did not
 * fit in video memory puts it out for good, until the option is touched again. */
static bool aa_wanted(void) { return (aa_asked || forced_aa > 0) && plat_has_aa_2x() && !aa_failed; }

/* ---- life cycle ---- */

/* The scale bits the display transfer needs for 2x1 supersampling, or none. */
static u32 transfer_flags(bool aa)
{
    return TRANSFER_FLAGS | (aa ? GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_X) : GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
}

/* The two eyes' 400x240 targets, or 480x400 each with 2x AA (the sideways 240 axis doubled).
 * Not inside a Citro3D frame. */
static void drop_targets(void);
static bool make_normal_targets(bool aa)
{
    const u32 flags = transfer_flags(aa);
    for (int eye = 0; eye < 2; eye++) {
        rd.target[eye] = C3D_RenderTargetCreate(aa ? SCREEN_H * 2 : SCREEN_H, SCREEN_W, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        if (!rd.target[eye]) {
            drop_targets();                       /* transactional: nothing half-made is left behind */
            return false;
        }
        C3D_RenderTargetSetOutput(rd.target[eye], GFX_TOP, eye ? GFX_RIGHT : GFX_LEFT, flags);
    }
    return true;
}

/* The one 800x240 target of wide mode, or 480x800 with 2x AA. */
static bool make_wide_target(bool aa)
{
    rd.target[0] = C3D_RenderTargetCreate(aa ? SCREEN_H * 2 : SCREEN_H, SCREEN_W * 2, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (!rd.target[0])
        return false;
    C3D_RenderTargetSetOutput(rd.target[0], GFX_TOP, GFX_LEFT, transfer_flags(aa));
    return true;
}

static void drop_targets(void)
{
    for (int eye = 0; eye < 2; eye++)
        if (rd.target[eye]) {
            C3D_RenderTargetDelete(rd.target[eye]);
            rd.target[eye] = NULL;
        }
}

bool rd_init(void)
{
    memset(&rd, 0, sizeof rd);
    if (!C3D_Init(COMMAND_BYTES)) {
        plat_log("render: C3D_Init failed (%lu bytes of linear memory free)", (unsigned long)linearSpaceFree());
        return false;
    }
    rd.ready = true;
    rd.out_w = SCREEN_W;
    rd.aa = false;
    rd.mode = -1;                                 /* unknown: the first frame sets and confirms its mode at once */
    rd.mode_known = false;
    wide_asked = wide_failed = false;
    aa_asked = aa_failed = false;
    mode_wanted = mode_steady = 0;
    mode_aa_wanted = false;
    forced_stereo = forced_wide = forced_aa = -1;
    depth_factor = 1.0f;
    if (!make_normal_targets(false))
        return false;
    rd.dvlb = DVLB_ParseFile((u32*)(uintptr_t)n2o_shbin, n2o_shbin_size);
    if (!rd.dvlb || R_FAILED(shaderProgramInit(&rd.program)) ||
        R_FAILED(shaderProgramSetVsh(&rd.program, &rd.dvlb->DVLE[0]))) {
        plat_log("render: the vertex shader did not load");
        return false;
    }
    struct { const char* name; int* at; } const names[] = {
        { "mv", &rd.u.mv }, { "proj", &rd.u.proj }, { "glass", &rd.u.glass }, { "side", &rd.u.side },
        { "origin", &rd.u.origin }, { "tint", &rd.u.tint },
        { "lightdir", &rd.u.light_dir }, { "lightcol", &rd.u.light_color }, { "ambient", &rd.u.ambient },
        { "farcol", &rd.u.far_color }, { "fade", &rd.u.fade }, { "lit", &rd.u.lit }, { "faded", &rd.u.faded },
        { "tubefade", &rd.u.tube_fade }, { "ring", &rd.u.ring }, { "intube", &rd.u.in_tube },
        { "handles", &rd.u.handles }, { "moving", &rd.u.moving }, { "wave", &rd.u.wave }, { "waving", &rd.u.waving },
        { "rows", &rd.u.rows }, { "walls", &rd.u.walls }, { "bent", &rd.u.bent }, { "glowing", &rd.u.glowing },
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        *names[i].at = shaderInstanceGetUniformLocation(rd.program.vertexShader, names[i].name);
        if (*names[i].at < 0) {
            plat_log("render: shader uniform %s is missing", names[i].name);
            return false;
        }
    }
    for (int kind = 0; kind < KINDS; kind++) {
        C3D_AttrInfo* a = &rd.attributes[kind];
        AttrInfo_Init(a);
        AttrInfo_AddLoader(a, 0, GPU_FLOAT, 3);
        AttrInfo_AddLoader(a, 1, GPU_FLOAT, 2);
        AttrInfo_AddLoader(a, 2, GPU_UNSIGNED_BYTE, 4);
        AttrInfo_AddLoader(a, 3, GPU_BYTE, 4);
        if (kind == HANDLES)
            AttrInfo_AddLoader(a, 4, GPU_UNSIGNED_BYTE, 4);
        if (kind == WALLS) {
            AttrInfo_AddLoader(a, 5, GPU_SHORT, 4);
            AttrInfo_AddLoader(a, 6, GPU_SHORT, 4);
            AttrInfo_AddLoader(a, 7, GPU_SHORT, 4);     /* from the second buffer */
        }
    }

    for (int i = 0; i < 2; i++) {
        rd.dynamic_vertices[i] = linearAlloc(N2O_MAX_DYNAMIC_VERTICES * sizeof *rd.dynamic_vertices[i]);
        rd.dynamic_indices[i] = linearAlloc(N2O_MAX_DYNAMIC_INDICES * sizeof *rd.dynamic_indices[i]);
        if (!rd.dynamic_vertices[i] || !rd.dynamic_indices[i]) {
            plat_log("render: no linear memory for the dynamic mesh buffers");
            return false;
        }
    }
    plat_log("render: citro3d ready, %lu KB linear, %lu KB video memory free",
             (unsigned long)linearSpaceFree() / 1024u, (unsigned long)vramSpaceFree() / 1024u);
    return true;
}

/* The last frame may still be drawing from memory about to be freed. Citro3D is only inside a frame while
 * rd_frame_end records, so this also works between rd_frame_begin and there. */
static void wait_for_gpu(void)
{
    /* After HOME -> Close the GPU belongs to the menu and this would never return. */
    if (rd.gpu_busy && !aptShouldClose()) {
        C3D_FrameBegin(0);
        C3D_FrameEnd(0);
    }
    rd.gpu_busy = false;
}

void rd_shutdown(void)
{
    if (!rd.ready)
        return;
    wait_for_gpu();
    for (uint32_t i = 1; i < MAX_MESHES; i++)
        rd_mesh_destroy((n2o_mesh)i);
    for (uint32_t i = 1; i < MAX_TEXTURES; i++)
        rd_texture_destroy((n2o_texture)i);
    for (int i = 0; i < 2; i++) {
        linearFree(rd.dynamic_vertices[i]);
        linearFree(rd.dynamic_indices[i]);
    }
    if (rd.dvlb) {
        shaderProgramFree(&rd.program);
        DVLB_Free(rd.dvlb);
    }
    drop_targets();
    /* Back to the standard 2D look before the services go, with the GPU queue empty: a wide or stereo
     * mode left set would be handed to whatever starts after us. */
    if (rd.mode == DISPLAY_WIDE)
        gfxSetWide(false);
    else if (rd.mode == DISPLAY_STEREO)
        gfxSet3D(false);
    rd.mode = -1;
    rd.mode_known = false;
    C3D_Fini();
    rd.ready = false;
}


void rd_wide_mode(bool enable)
{
    if (wide_asked == enable)
        return;
    wide_asked = enable;
    wide_failed = false;                    /* a fresh asking may try the wide target again */
    mode_steady = 0;
}

void rd_aa_2x(bool enable)
{
    if (aa_asked == enable)
        return;
    aa_asked = enable;
    aa_failed = false;                      /* a fresh asking may try the oversized target again */
    mode_steady = 0;
}

/* The top screen's mode: one 800x240 target when wide, the two eyes' 400x240 otherwise. gfxSetWide and gfxSet3D
 * write the same libctru mode, and libctru presents asynchronously: the mode is read when the next picture is
 * swapped in, so every change — the mode byte alone as much as a target rebuild — waits for the GPU queue to be
 * empty and runs outside a Citro3D frame. Only a change of the look or of the AA state rebuilds targets — and a
 * change that finds targets missing, as a failed one may leave them —; mono and stereo share their pair and just
 * move the mode. The gfx mode byte moves only when the look changes: entering wide calls gfxSetWide(true) once,
 * with its target; leaving wide calls gfxSetWide(false), then gfxSet3D(true) if stereo; stereo to mono, and the
 * first mono, call gfxSet3D(false); mono to stereo, and the first stereo, gfxSet3D(true). An AA-only rebuild —
 * the look unchanged — rebuilds the targets after wait_for_gpu and touches neither gfxSetWide nor gfxSet3D.
 * Leaving wide with gfxSetWide(false) already lands in plain 2D, so mono after wide needs no second call, and
 * gfxSet3D(false) is never called while wide. gfxIsWide confirms libctru's mode, not what a panel can do: a
 * console has not judged the wide picture yet. The mode is committed even when its targets failed — a black
 * frame that says so once, not a retry every frame; the next confirmed change makes targets again.
 *
 * 2x AA makes the targets of the wanted look oversized (the sideways 240 axis doubled) and puts the display
 * transfer's 2x1 box-downscale on their output. An oversized target that does not fit in video memory is
 * dropped whole, said once, and the same look is made again without AA (aa_failed: no retry storm); wide
 * failing even without AA still falls back to mono as before — and a fallback that changes the look moves the
 * gfx mode byte like any other change of look. */
static void set_display_mode(int mode)
{
    if (aptShouldClose())
        return;                                   /* after HOME the GPU belongs to the menu: wait_for_gpu would never return */
    wait_for_gpu();                               /* before any mode change, not only before a reallocation */
    const int old = rd.mode;                      /* -1 before the first: that one is the initial look */
    const bool old_wide = old == DISPLAY_WIDE;
    const bool look_wanted = mode != old;                /* the look asked for differs from the one in force */
    bool aa = aa_wanted();
    if (mode == DISPLAY_WIDE) {
        /* The target first, the mode after it: a wide screen with no target to show is a black panel. */
        drop_targets();
        bool made = make_wide_target(aa);
        if (!made && aa) {
            plat_log("render: 800x240 with 2x AA did not come up (no video memory): making it without AA");
            aa_failed = true;
            aa = false;
            made = make_wide_target(false);
        }
        bool wide_set = false;
        if (made && look_wanted) {
            gfxSetWide(true);                     /* entering wide: once, with its target */
            wide_set = true;
        }
        if (!made || !gfxIsWide()) {
            plat_log("render: 800x240 did not come up (%s): staying at 400x240",
                     made ? "libctru did not take the wide mode" : "no video memory");
            if (wide_set)
                gfxSetWide(false);                /* undo what this call just set: the panel stays as it was */
            drop_targets();
            wide_failed = true;
            mode = DISPLAY_MONO;
        }
    }
    if (mode != DISPLAY_WIDE) {
        if (old_wide || aa != rd.aa || !rd.target[0] || (mode == DISPLAY_STEREO && !rd.target[1])) {
            drop_targets();
            if (!make_normal_targets(aa)) {
                if (!aa)
                    plat_log("render: no video memory for the 400x240 targets");
                else {
                    plat_log("render: the 480x400 pair did not come up (no video memory): making the 400x240 pair");
                    aa_failed = true;
                    aa = false;
                    if (!make_normal_targets(false))
                        plat_log("render: no video memory for the 400x240 targets");
                }
            }
        }
    }
    /* The gfx byte moves with the look the panel ends in, counted after any fallback: a wide ask that fell
     * back to mono moves it even when only AA was asked for. An AA-only rebuild that kept its look: no calls. */
    if (mode != old && mode != DISPLAY_WIDE) {
        if (old_wide) {
            gfxSetWide(false);                    /* the plain 2D mode comes back with it */
            if (mode == DISPLAY_STEREO)
                gfxSet3D(true);                   /* wide to stereo: the two eyes asked for again */
        } else if (mode == DISPLAY_STEREO)
            gfxSet3D(true);                       /* mono to stereo, and the first stereo */
        else if (old == DISPLAY_STEREO || old < 0)
            gfxSet3D(false);                      /* stereo to mono, and the first mono: never while wide */
    }
    rd.mode = mode;
    rd.out_w = mode == DISPLAY_WIDE ? SCREEN_W * 2 : SCREEN_W;
    rd.aa = aa;
    rd.stereo = mode == DISPLAY_STEREO && rd.target[0] && rd.target[1];
    plat_log("render: display mode %s%s%s, video memory %lu KB free", mode == DISPLAY_WIDE ? "800x240 (wide)"
               : mode == DISPLAY_STEREO ? "400x240 stereo" : "400x240 mono",
             rd.aa ? ", 2x AA" : "",
             rd.target[0] ? "" : ", no targets: black until the next change",
             (unsigned long)vramSpaceFree() / 1024u);
}

void rd_size(int* width, int* height)
{
    *width = SCREEN_W;
    *height = SCREEN_H;
}

/* ---- meshes and textures ---- */

static bool linear_room(uint32_t bytes, const char* what)
{
    const u32 left = linearSpaceFree();
    if (left > bytes + LINEAR_MARGIN)
        return true;
    plat_log("render: no linear memory for a %s of %lu bytes (%lu free)", what, (unsigned long)bytes, (unsigned long)left);
    return false;
}

static const uint8_t vertex_size[KINDS] = { sizeof(n2o_vertex), sizeof(n2o_hd_vertex), sizeof(n2o_wall_vertex) };

static bool make_light(gpu_mesh* m)
{
    const uint32_t bytes = m->vertex_count * 4 * sizeof(int16_t);
    m->light = linear_room(2 * bytes, "wall's light") ? calloc(1, sizeof *m->light) : NULL;
    for (int i = 0; m->light && i < 2; i++) {
        m->light->at[i] = linearAlloc(bytes);
        if (!m->light->at[i])
            return false;
        memset(m->light->at[i], 0, bytes);
        GSPGPU_FlushDataCache(m->light->at[i], bytes);
    }
    return m->light != NULL;
}

static void free_mesh(gpu_mesh* m)
{
    if (m->light) {
        linearFree(m->light->at[0]);
        linearFree(m->light->at[1]);
        free(m->light);
    }
    linearFree(m->vertices);
    linearFree(m->indices);
    *m = (gpu_mesh){ 0 };
}

int16_t (*rd_mesh_light(n2o_mesh mesh, int set, uint32_t first, uint32_t count))[4]
{
    gpu_mesh* m = mesh < MAX_MESHES ? &rd.meshes[mesh] : NULL;
    if (!rd.in_frame || set || !m || !m->light || (rd.lit_mesh && rd.lit_mesh != m) || first > m->vertex_count || count > m->vertex_count - first)
        return NULL;
    wall_light* l = m->light;
    const int f = rd.filling;
    if (l->frame != rd.frame) {                 /* put out what was lit when this copy was last used */
        l->frame = rd.frame;
        rd.lit_mesh = m;
        l->low = m->vertex_count;
        l->high = 0;
        for (uint32_t i = 0; i < l->lit_count[f]; i++) {
            const uint32_t from = l->lit[f][i].first, n = l->lit[f][i].count;
            memset(l->at[f][from], 0, n * sizeof *l->at[f]);
            l->low = from < l->low ? from : l->low;
            l->high = from + n > l->high ? from + n : l->high;
        }
        l->lit_count[f] = 0;
    }
    if (l->lit_count[f] == MAX_LIT)
        return NULL;
    l->lit[f][l->lit_count[f]].first = (uint16_t)first;
    l->lit[f][l->lit_count[f]++].count = (uint16_t)count;
    l->low = first < l->low ? first : l->low;
    l->high = first + count > l->high ? first + count : l->high;
    return l->at[f] + first;
}

static n2o_mesh create_mesh(const void* vertices, uint32_t vertex_count, int kind, const uint16_t* indices, uint32_t index_count)
{
    const uint32_t vertex_bytes = vertex_count * vertex_size[kind], index_bytes = index_count * sizeof *indices;
    uint32_t slot = 1;
    while (slot < MAX_MESHES && rd.meshes[slot].vertices)
        slot++;
    if (slot == MAX_MESHES || !vertex_count || !index_count || !linear_room(vertex_bytes + index_bytes, "mesh"))
        return 0;
    gpu_mesh* m = &rd.meshes[slot];
    m->vertices = linearAlloc(vertex_bytes);
    m->indices = linearAlloc(index_bytes);
    m->vertex_count = vertex_count;
    if (!m->vertices || !m->indices || (kind == WALLS && !make_light(m))) {
        free_mesh(m);
        return 0;
    }
    memcpy(m->vertices, vertices, vertex_bytes);
    memcpy(m->indices, indices, index_bytes);
    m->kind = kind;
    n2o_hd_vertex* v = m->vertices;
    for (uint32_t i = 0; kind == HANDLES && i < vertex_count; i++)
        for (int h = 0; h < 2; h++)
            if (v[i].handle[h] >= N2O_MAX_HANDLES)
                v[i].handle[h] = NO_HANDLE;
    GSPGPU_FlushDataCache(m->vertices, vertex_bytes);
    GSPGPU_FlushDataCache(m->indices, index_bytes);
    m->index_count = index_count;
    return (n2o_mesh)slot;
}

n2o_mesh rd_mesh_create(const n2o_vertex* vertices, uint32_t vertex_count,
                        const uint16_t* indices, uint32_t index_count)
{
    return create_mesh(vertices, vertex_count, PLAIN, indices, index_count);
}

n2o_mesh rd_mesh_create_moving(const n2o_hd_vertex* vertices, uint32_t vertex_count,
                               const uint16_t* indices, uint32_t index_count)
{
    return create_mesh(vertices, vertex_count, HANDLES, indices, index_count);
}

n2o_mesh rd_mesh_create_walls(const n2o_wall_vertex* vertices, uint32_t vertex_count,
                              const uint16_t* indices, uint32_t index_count)
{
    return create_mesh(vertices, vertex_count, WALLS, indices, index_count);
}

void rd_mesh_destroy(n2o_mesh mesh)
{
    if (!mesh || mesh >= MAX_MESHES || !rd.meshes[mesh].vertices)
        return;
    wait_for_gpu();
    free_mesh(&rd.meshes[mesh]);
}

/* The console misreads the mip levels of a non-square ETC1 texture below a short side of 16 (the
 * emulator does not), so sampling stops there. ETC1A4 and square textures are fine. */
static int sampled_mip_limit(const C3D_Tex* t)
{
    if (t->fmt != GPU_ETC1 || t->width == t->height)
        return t->maxLevel;
    const unsigned side = t->width < t->height ? t->width : t->height;
    int limit = 0;
    while (limit < t->maxLevel && side >> (limit + 1) >= 16u)
        limit++;
    return limit;
}

static n2o_texture load_texture(const void* blob, uint32_t size, bool repeat, bool plain)
{
    uint32_t slot = 1;
    while (slot < MAX_TEXTURES && rd.textures[slot].data)
        slot++;
    if (slot == MAX_TEXTURES || !blob || !linear_room(size, "texture"))
        return 0;
    C3D_Tex* t = &rd.textures[slot];
    Tex3DS_Texture info = Tex3DS_TextureImport(blob, size, t, NULL, false);
    if (!info) {
        memset(t, 0, sizeof *t);
        return 0;
    }
    Tex3DS_TextureFree(info);
    C3D_TexFlush(t);
    const GPU_TEXTURE_WRAP_PARAM wrap = repeat ? GPU_REPEAT : GPU_CLAMP_TO_EDGE;
    const GPU_TEXTURE_FILTER_PARAM filter = plain ? GPU_NEAREST : GPU_LINEAR;
    C3D_TexSetFilter(t, filter, filter);
    C3D_TexSetFilterMipmap(t, filter);
    C3D_TexSetWrap(t, wrap, wrap);
    t->maxLevel = plain ? 0 : (u8)sampled_mip_limit(t);
    return (n2o_texture)slot;
}

n2o_texture rd_texture_create(const void* blob, uint32_t size, bool repeat) { return load_texture(blob, size, repeat, false); }
n2o_texture rd_texture_create_plain(const void* blob, uint32_t size, bool repeat) { return load_texture(blob, size, repeat, true); }

void rd_texture_destroy(n2o_texture texture)
{
    if (!texture || texture >= MAX_TEXTURES || !rd.textures[texture].data)
        return;
    wait_for_gpu();
    C3D_TexDelete(&rd.textures[texture]);
    memset(&rd.textures[texture], 0, sizeof rd.textures[texture]);
}

n2o_mesh rd_mesh_dynamic(const n2o_vertex* vertices, uint32_t vertex_count,
                         const uint16_t* indices, uint32_t index_count)
{
    if (!rd.in_frame || !vertex_count || !index_count || rd.dynamic_count == MAX_DYNAMIC ||
        vertex_count > N2O_MAX_DYNAMIC_VERTICES - rd.dynamic_vertex_count ||
        index_count > N2O_MAX_DYNAMIC_INDICES - rd.dynamic_index_count)
        return 0;
    gpu_mesh* m = &rd.dynamic[rd.dynamic_count];
    m->vertices = rd.dynamic_vertices[rd.filling] + rd.dynamic_vertex_count;
    m->indices = rd.dynamic_indices[rd.filling] + rd.dynamic_index_count;
    m->index_count = index_count;
    m->kind = PLAIN;
    memcpy(m->vertices, vertices, vertex_count * sizeof *vertices);
    memcpy(m->indices, indices, index_count * sizeof *indices);
    rd.dynamic_vertex_count += vertex_count;
    rd.dynamic_index_count += index_count;
    return (n2o_mesh)(DYNAMIC_FLAG | rd.dynamic_count++);
}

/* ---- recording one eye ---- */

static void set_uniform(int at, float x, float y, float z, float w)
{
    C3D_FVUnifSet(GPU_VERTEX_SHADER, at, x, y, z, w);
}

static void set_viewport(const int v[4])
{
    /* The panel is mounted sideways: framebuffer x runs up the screen, y from right to left. The viewport always
     * comes in logical 400x240 numbers; in 800px mode the framebuffer's y axis has twice the columns, so the
     * mapping stretches along y alone, and with 2x AA its x axis has twice the rows, so it stretches along x
     * by two. The projections keep the logical shape, so nothing is distorted: the physical pixels are simply
     * half as wide, or half as tall, or both. */
    const int aa = rd.aa ? 2 : 1;
    const int scale = rd.out_w / SCREEN_W;
    if (v[2] <= 0)
        C3D_SetViewport(0, 0, SCREEN_H * aa, (u32)rd.out_w);
    else
        C3D_SetViewport((u32)((SCREEN_H - v[1] - v[3]) * aa), (u32)((SCREEN_W - v[0] - v[2]) * scale),
                        (u32)(v[3] * aa), (u32)(v[2] * scale));
}

/* Clip space for the sideways panel: clip.x = screen up, clip.y = -(screen right). Depth runs from
 * -1 at z_near to 0 at z_far, which citro3d's depth map turns into 1 .. 0 (nearer is greater).
 *
 * The shader adds the eye's horizontal shift: `side` is that of a point infinitely far away, as a fraction
 * of half the viewport's width. A point at `convergence` does not shift. That is an off-axis pair of cameras
 * whose separation is given in pixels, so a change of field of view cannot blow it up. */
static void set_view(const n2o_view* v)
{
    const int w = v->viewport[2] > 0 ? v->viewport[2] : SCREEN_W;
    const int h = v->viewport[2] > 0 ? v->viewport[3] : SCREEN_H;
    const float sy = 1.0f / v->tan_half_fov_y, sx = sy * (v->squeeze > 0.0f ? v->squeeze : 1.0f) * (float)h / (float)w;
    const float n = v->z_near, f = v->z_far, d = 1.0f / (f - n);
    set_viewport(v->viewport);
    set_uniform(rd.u.proj + 0, 0.0f, sy, 0.0f, 0.0f);
    set_uniform(rd.u.proj + 1, -sx, 0.0f, 0.0f, 0.0f);
    const bool deep = v->convergence > 0.0f;
    const float apart = !deep ? 0.0f : v->parallax > 0.0f ? v->parallax : 1.0f;
    set_uniform(rd.u.glass, 0.0f, 0.0f, -apart, apart * v->convergence);
    set_uniform(rd.u.proj + 2, 0.0f, 0.0f, n * d, -n * f * d);
    set_uniform(rd.u.proj + 3, 0.0f, 0.0f, 1.0f, 0.0f);

    for (int i = 0; i < 3; i++) {               /* lights go to eye space, where the normals are */
        const float* l = v->light_dir[i];
        const float (*m)[4] = v->view.m;
        set_uniform(rd.u.light_dir + i, m[0][0] * l[0] + m[0][1] * l[1] + m[0][2] * l[2],
                    m[1][0] * l[0] + m[1][1] * l[1] + m[1][2] * l[2],
                    m[2][0] * l[0] + m[2][1] * l[1] + m[2][2] * l[2], 0.0f);
        set_uniform(rd.u.light_color + i, v->light_color[i][0], v->light_color[i][1], v->light_color[i][2], 0.0f);
    }
    set_uniform(rd.u.ambient, v->ambient[0], v->ambient[1], v->ambient[2], 0.0f);
    set_uniform(rd.u.far_color, v->far_color[0], v->far_color[1], v->far_color[2], 0.0f);
    set_uniform(rd.u.fade, v->fade_a, v->fade_b, n, v->tube_first);
    set_uniform(rd.u.tube_fade, v->tube_fade[0], v->tube_fade[1], v->tube_fade[2], v->tube_fade[3]);
    set_uniform(rd.u.wave, v->wave[0], v->wave[1], v->wave[2], v->wave[3]);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
}

/* The virtual 320x240 screen, y down, centred. Depth sits inside [-1,0]: 0 is a clip plane. */
static void set_view_2d(void)
{
    static const int whole[4] = { 0, 0, 0, 0 };
    set_viewport(whole);
    set_uniform(rd.u.proj + 0, 0.0f, -2.0f / (float)SCREEN_H, 0.0f, 1.0f);
    set_uniform(rd.u.proj + 1, -2.0f / (float)SCREEN_W, 0.0f, 0.0f, 320.0f / (float)SCREEN_W);
    set_uniform(rd.u.glass, 0.0f, 0.0f, 0.0f, 0.0f);
    set_uniform(rd.u.proj + 2, 0.0f, 0.0f, 0.0f, -0.5f);
    set_uniform(rd.u.proj + 3, 0.0f, 0.0f, 0.0f, 1.0f);
}

static float snap16(float v)                    /* to a multiple of 16, exact in the shader's 24 bits */
{
    const float big = 201326592.0f;             /* 1.5 * 2^27: one unit in the last place is 16 */
    return (v + big) - big;
}

static void set_model(const draw_pass* pass, const n2o_draw* draw)
{
    if (bound.model_of && !bound.model_of->rows == !draw->rows && !memcmp(&bound.model_of->model, &draw->model, sizeof draw->model))
        return;
    bound.model_of = draw;
    n2o_mat34 mv = draw->model;
    n2o_vec3 origin = { 0.0f, 0.0f, 0.0f };
    if (!pass->flat) {
        mv = n2o_mat_mul(&pass->view.view, &draw->model);
        const float (*m)[4] = mv.m;
        const float scale2 = m[0][0] * m[0][0] + m[0][1] * m[0][1] + m[0][2] * m[0][2];
        /* The eye in model space; any origin is correct. On rows the vertices are small numbers already, and turned first. */
        if (scale2 > 0.0f && !draw->rows) {
            const float k = -1.0f / scale2;
            origin = n2o_v3(snap16((m[0][0] * m[0][3] + m[1][0] * m[1][3] + m[2][0] * m[2][3]) * k),
                            snap16((m[0][1] * m[0][3] + m[1][1] * m[1][3] + m[2][1] * m[2][3]) * k),
                            snap16((m[0][2] * m[0][3] + m[1][2] * m[1][3] + m[2][2] * m[2][3]) * k));
            const n2o_vec3 t = n2o_mat_point(&mv, origin);
            mv.m[0][3] = t.x; mv.m[1][3] = t.y; mv.m[2][3] = t.z;
        }
    }
    for (int i = 0; i < 3; i++)
        set_uniform(rd.u.mv + i, mv.m[i][0], mv.m[i][1], mv.m[i][2], mv.m[i][3]);
    set_uniform(rd.u.origin, origin.x, origin.y, origin.z, 0.0f);
}

static void set_blend(int blend, bool flat)
{
    if (blend == bound.blend)
        return;
    bound.blend = blend;
    const bool opaque = blend <= N2O_BLEND_CUTOUT;
    if (flat)
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    else
        C3D_DepthTest(true, GPU_GEQUAL, opaque ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
    if (blend == N2O_BLEND_CUTOUT)
        C3D_AlphaTest(true, GPU_GEQUAL, 128);
    else                                        /* the console can draw alpha 0 as solid when blending */
        C3D_AlphaTest(!opaque, GPU_GREATER, 0);
    const GPU_BLENDEQUATION equation = blend == N2O_BLEND_SUB ? GPU_BLEND_REVERSE_SUBTRACT : GPU_BLEND_ADD;
    const bool over = blend == N2O_BLEND_MIX || blend == N2O_BLEND_ALPHA;
    const GPU_BLENDFACTOR src = opaque ? GPU_ONE : GPU_SRC_ALPHA;
    const GPU_BLENDFACTOR dst = opaque ? GPU_ZERO : over ? GPU_ONE_MINUS_SRC_ALPHA : GPU_ONE;
    C3D_AlphaBlend(equation, GPU_BLEND_ADD, src, dst, GPU_ONE, GPU_ZERO);

    /* MIX draws half of the source and ADD_QUARTER a quarter: a second stage, because the first one's
     * alpha saturates and the fraction is taken after that. */
    const u32 weight = blend == N2O_BLEND_MIX ? 128u : blend == N2O_BLEND_ADD_QUARTER ? 64u : 255u;
    C3D_TexEnv* env = C3D_GetTexEnv(1);
    C3D_TexEnvInit(env);
    if (weight != 255u) {
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_PREVIOUS, GPU_CONSTANT, GPU_CONSTANT);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
        C3D_TexEnvColor(env, weight << 24);
    }
}

static void set_texture(int texture)
{
    if (texture == bound.texture)
        return;
    if ((texture != 0) != (bound.texture > 0) || bound.texture < 0) {
        C3D_TexEnv* env = C3D_GetTexEnv(0);
        C3D_TexEnvInit(env);
        if (texture) {                          /* texel * colour * 2 */
            C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
            C3D_TexEnvScale(env, C3D_Both, GPU_TEVSCALE_2);
        } else {
            C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        }
    }
    bound.texture = texture;
    if (texture)
        C3D_TexBind(0, &rd.textures[texture]);
}

static void set_flag(int at, int* now, bool on)
{
    if (*now != (int)on) {
        *now = on;
        C3D_BoolUnifSet(GPU_VERTEX_SHADER, at, on);
    }
}

static void set_handles(const n2o_draw* d, int most)
{
    const n2o_vec3* handles = d->handle_count <= most && d->handle_count ? d->handles : NULL;
    const int count = handles ? d->handle_count : 0;
    if (handles == bound.handles && count == bound.handle_count)
        return;                                 /* the next material of the same model */
    bound.handles = handles;
    bound.handle_count = count;
    const int write = count > bound.handles_loaded ? count : bound.handles_loaded;
    C3D_FVec* to = C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, rd.u.handles, write);
    for (int i = 0; i < write; i++)             /* what the last model used beyond this one's goes back to zero */
        to[i] = i < count ? FVec4_New(handles[i].x, handles[i].y, handles[i].z, 0.0f) : FVec4_New(0.0f, 0.0f, 0.0f, 0.0f);
    bound.handles_loaded = count;
}

static void set_rows(const n2o_mat34* rows)
{
    if (rows == bound.rows)
        return;                                 /* the next picture on the same walls */
    bound.rows = rows;
    C3D_FVec* to = C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, rd.u.rows, 3 * N2O_WALL_ROWS);
    for (int i = 0; i < 3 * N2O_WALL_ROWS; i++) {
        const float* m = rows[i / 3].m[i % 3];
        to[i] = FVec4_New(m[0], m[1], m[2], m[3]);
    }
}

static const gpu_mesh* find_mesh(n2o_mesh mesh)
{
    if (mesh & DYNAMIC_FLAG)
        return (mesh & ~DYNAMIC_FLAG) < rd.dynamic_count ? &rd.dynamic[mesh & ~DYNAMIC_FLAG] : NULL;
    return mesh && mesh < MAX_MESHES && rd.meshes[mesh].vertices ? &rd.meshes[mesh] : NULL;
}

static bool record_draw(const draw_pass* pass, const n2o_draw* d)
{
    const gpu_mesh* mesh = find_mesh(d->mesh);
    if (!mesh || !d->index_count || d->blend >= N2O_BLEND_COUNT || d->first_index > mesh->index_count ||
        d->index_count > mesh->index_count - d->first_index || gpuCmdBufSize - gpuCmdBufOffset < COMMAND_RESERVE) {
        rd.totals.dropped++;
        return false;
    }
    set_model(pass, d);
    set_blend(d->blend, pass->flat);
    set_texture(d->texture < MAX_TEXTURES && rd.textures[d->texture].data ? d->texture : 0);
    const int flags = pass->flat ? 0 : d->flags & N2O_DRAW_FADE_TUBE ? N2O_DRAW_FADE_TUBE : d->flags;
    set_flag(rd.u.lit, &bound.lit, flags & N2O_DRAW_LIT);
    set_flag(rd.u.faded, &bound.faded, flags & N2O_DRAW_FADE);
    set_flag(rd.u.in_tube, &bound.in_tube, flags & N2O_DRAW_FADE_TUBE);
    set_flag(rd.u.waving, &bound.waving, !pass->flat && d->flags & N2O_DRAW_WAVE);
    if (flags & N2O_DRAW_FADE_TUBE && !(d->path == bound.path)) {       /* true for the initial NaN too */
        bound.path = d->path;
        set_uniform(rd.u.ring, 1.0f, 128.0f, 1.0f / 127.0f, d->path);
    }

    /* PICA names the winding it culls as counter-clockwise only; clockwise is the front here. */
    const int cull = pass->flat || d->flags & N2O_DRAW_TWO_SIDED ? GPU_CULL_NONE : GPU_CULL_FRONT_CCW;
    if (cull != bound.cull) {
        bound.cull = cull;
        C3D_CullFace((GPU_CULLMODE)cull);
    }
    if (memcmp(d->color, bound.tint, sizeof bound.tint)) {
        memcpy(bound.tint, d->color, sizeof bound.tint);
        set_uniform(rd.u.tint, d->color[0], d->color[1], d->color[2], d->color[3]);
    }
    if (mesh != bound.mesh) {
        bound.mesh = mesh;
        C3D_BufInfo* buffers = C3D_GetBufInfo();    /* every time: the getter is what marks it dirty */
        BufInfo_Init(buffers);
        BufInfo_Add(buffers, mesh->vertices, vertex_size[mesh->kind], 4 + mesh->kind, 0x543210ull & ((1ull << (16 + 4 * mesh->kind)) - 1));
        if (mesh->kind == WALLS)
            BufInfo_Add(buffers, mesh->light->at[rd.filling], sizeof *mesh->light->at[0], 1, 0x6);
    }
    if (bound.kind != mesh->kind) {
        bound.kind = mesh->kind;
        set_flag(rd.u.moving, &bound.moving, mesh->kind == HANDLES);
        C3D_SetAttrInfo(&rd.attributes[mesh->kind]);
    }
    const bool walls = mesh->kind == WALLS && (d->handle_count || d->rows);     /* the others stand still or only wave */
    set_flag(rd.u.walls, &bound.walls, walls);
    if (mesh->kind == HANDLES || walls)
        set_handles(d, walls ? N2O_WALL_PLACES : N2O_MAX_HANDLES);
    set_flag(rd.u.glowing, &bound.glowing, mesh == rd.lit_mesh && !d->light);
    if (walls) {
        set_flag(rd.u.bent, &bound.bent, d->rows != NULL);
        if (d->rows)
            set_rows(d->rows);
    }
    C3D_DrawElements(GPU_TRIANGLES, (int)d->index_count, C3D_UNSIGNED_SHORT, mesh->indices + d->first_index);
    rd.totals.draws++;
    rd.totals.vertices += d->index_count;
    return true;
}

static const u32* recorded_to(void) { return gpuCmdBuf + gpuCmdBufOffset; }

/* All draws of the frame, or only the first. Returns where the commands of the first one end; NULL: nothing was drawn. */
static const u32* record_draws(bool only_first)
{
    const u32* first_end = NULL;
    for (uint32_t p = 0; p < rd.pass_count; p++) {
        const draw_pass* pass = &rd.passes[p];
        bound.model_of = NULL;
        bound.blend = -1;
        if (pass->flat)
            set_view_2d();
        else
            set_view(&pass->view);
        /* Solid surfaces first, whatever the list's order; blended ones keep theirs. A flat list keeps it for all. */
        for (int blended = 0; blended < (pass->flat ? 1 : 2); blended++)
            for (uint32_t i = 0; i < pass->count; i++) {
                if (!pass->flat && (pass->draws[i].blend > N2O_BLEND_CUTOUT) != blended)
                    continue;
                if (!record_draw(pass, &pass->draws[i]) || first_end)
                    continue;
                first_end = recorded_to();
                if (only_first)
                    return first_end;
            }
    }
    return first_end;
}

static void begin_eye(int eye, float shift)
{
    C3D_RenderTargetClear(rd.target[eye], C3D_CLEAR_ALL, rd.clear_color, 0);
    C3D_FrameDrawOn(rd.target[eye]);
    memset(&bound, 0xFF, sizeof bound);         /* nothing is known: every field reads as "set it" */
    bound.model_of = NULL;
    bound.mesh = NULL;
    bound.handles = NULL;                       /* handle_count is -1 */
    bound.handles_loaded = MAX_HANDLES;
    bound.rows = NULL;
    set_uniform(rd.u.side, shift, 0.0f, 0.0f, 0.0f);
}

/* Both eyes draw the same things with the same state; only the target and `side` differ. An eye starts knowing nothing, so
 * its first draw sends those two and all else that it needs, and the commands after it send whatever they rely on
 * themselves. They are therefore right for the other eye too, and copying them costs next to nothing. */
static void record_eyes(bool stereo, float shift)
{
    const uint32_t draws = rd.totals.draws, vertices = rd.totals.vertices;
    if (!rd.target[0])
        return;                             /* the mode change ran out of video memory: a black frame, not a crash */
    begin_eye(0, stereo ? -shift : 0.0f);
    const u32* from = record_draws(false);
    const u32* to = recorded_to();
    if (!stereo)
        return;
    const uint32_t left_draws = rd.totals.draws - draws, left_vertices = rd.totals.vertices - vertices;
    begin_eye(1, shift);
    if (!from)
        return;
    const u32 words = (u32)(to - from);
    if (gpuCmdBufSize - gpuCmdBufOffset < words + 2u * COMMAND_RESERVE) {
        record_draws(false);                    /* it drops what has no room */
        return;
    }
    record_draws(true);
    GPUCMD_AddRawCommands(from, words);
    rd.totals.draws = draws + 2 * left_draws;
    rd.totals.vertices = vertices + 2 * left_vertices;
}

/* ---- the frame ---- */

static u32 color_byte(float v) { return (u32)(n2o_clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

/* Nothing here waits for the GPU: the core builds this frame while the last one is still being drawn. */
void rd_frame_begin(const float clear_color[3])
{
    rd.in_frame = true;
    rd.frame++;
    rd.lit_mesh = NULL;
    rd.clear_color = color_byte(clear_color[0]) << 24 | color_byte(clear_color[1]) << 16 |
                     color_byte(clear_color[2]) << 8 | 0xFFu;
    rd.pass_count = rd.dynamic_count = rd.dynamic_vertex_count = rd.dynamic_index_count = 0;
}

/* Citro3D has one command buffer, so recording has to wait until the GPU has finished the last frame. */
static void begin_recording(void)
{
    n2o_prof(N2O_PROF_RECORD);
    const u64 before = svcGetSystemTick();
#ifdef N2O_HW_SECONDS                           /* unattended: say that the GPU is stuck instead of waiting forever */
    static uint32_t begun;
    begun++;
    while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        if (svcGetSystemTick() - before > 5ull * SYSCLOCK_ARM11) {
            plat_log("GPU HUNG: frame %lu never finished: %lu draws, %lu vertices", (unsigned long)begun - 1,
                     (unsigned long)rd.totals.draws, (unsigned long)rd.totals.vertices);
            svcBreak(USERBREAK_PANIC);          /* the console's crash handler brings the loader back */
        }
        gspWaitForVBlank();
    }
#else
    C3D_FrameBegin(0);
#endif
    rd.totals.wait_ticks += svcGetSystemTick() - before;
    n2o_prof(N2O_PROF_WAIT);
    rd.totals.gpu_us += (uint32_t)(C3D_GetDrawingTime() * 1000.0f);
}

static void add_pass(const n2o_view* view, const n2o_draw* draws, uint32_t count)
{
    if (!rd.in_frame || !count)
        return;
    if (rd.pass_count == MAX_PASSES) {
        rd.totals.dropped += count;
        return;
    }
    draw_pass* p = &rd.passes[rd.pass_count++];
    p->flat = !view;
    p->draws = draws;
    p->count = count;
    if (view)
        p->view = *view;
}

void rd_draw_3d(const n2o_view* view, const n2o_draw* draws, uint32_t count) { add_pass(view, draws, count); }
void rd_draw_2d(const n2o_draw* draws, uint32_t count) { add_pass(NULL, draws, count); }

void rd_frame_end(void)
{
    if (!rd.in_frame)
        return;
    /* The slider as the hand left it, apart from the depth setting: it alone chooses the display mode, so a
     * depth of nothing cannot pin the panel in wide mode. Nobody can move the appliance's slider from here, so
     * the hardware harness forces it: HW_STEREO=1 up, 2 down, 0 reads the console's. */
#if N2O_HW_STEREO == 1
    float raw_slider = 1.0f;
#elif N2O_HW_STEREO == 2
    float raw_slider = 0.0f;
#else
    float raw_slider = osGet3DSliderState();
#endif
    if (forced_stereo >= 0)
        raw_slider = (float)forced_stereo;      /* 1: stereo whatever the slider is, 0: as if it lay down */
    if (!(raw_slider > 0.02f))                  /* the bottom's jitter, and the emulator's NaN */
        raw_slider = 0.0f;
    else if (raw_slider > 1.0f)
        raw_slider = 1.0f;
    /* What the eyes get: the slider times the depth setting, which may go past the slider's top. */
    float slider = raw_slider * depth_factor;
    if (!(slider > 0.02f))
        slider = 0.0f;
    else if (slider > 2.0f)
        slider = 2.0f;
    /* The wanted mode: wide when it is asked for, the model can do it and the slider is down; else the slider's
     * own. A change waits MODE_STEADY frames at the new wish, so a slider brushing the cutoff does not rebuild
     * the targets every other frame; the first mode after the start goes through at once. set_display_mode
     * commits what it achieved, so a confirmed change is never retried frame by frame. */
    const bool wide_wanted = (wide_asked || forced_wide > 0) && plat_has_wide_mode() && !wide_failed;
    const bool aa_w = aa_wanted();
    const int wanted = wide_wanted && raw_slider == 0.0f ? DISPLAY_WIDE
                       : raw_slider > 0.0f ? DISPLAY_STEREO : DISPLAY_MONO;
    /* The wish is the look and the AA state together: a change of either debounces and rebuilds alike. */
    if (wanted == rd.mode && aa_w == rd.aa) {
        mode_steady = 0;
    } else {
        mode_steady = wanted == mode_wanted && aa_w == mode_aa_wanted ? mode_steady + 1 : 1;
        mode_wanted = wanted;
        mode_aa_wanted = aa_w;
        if (mode_steady >= MODE_STEADY || !rd.mode_known) {
            rd.mode_known = true;
            set_display_mode(wanted);
            mode_steady = 0;
        }
    }
    const bool stereo = rd.stereo;
    begin_recording();
    if (rd.dynamic_count) {
        GSPGPU_FlushDataCache(rd.dynamic_vertices[rd.filling], rd.dynamic_vertex_count * sizeof(n2o_vertex));
        GSPGPU_FlushDataCache(rd.dynamic_indices[rd.filling], rd.dynamic_index_count * sizeof(uint16_t));
    }
    if (rd.lit_mesh) {
        const wall_light* l = rd.lit_mesh->light;
        GSPGPU_FlushDataCache(l->at[rd.filling] + l->low, (l->high - l->low) * sizeof *l->at[0]);
    }
    if (rd.dynamic_vertex_count > rd.totals.dynamic_vertices_peak)
        rd.totals.dynamic_vertices_peak = rd.dynamic_vertex_count;

    C3D_BindProgram(&rd.program);
    set_uniform(rd.u.handles + (int)NO_HANDLE, 0.0f, 0.0f, 0.0f, 0.0f);

    /* Far things go behind the glass: the left eye sees them further left. */
    record_eyes(stereo, slider * STEREO_FAR_PIXELS / (float)SCREEN_W);

    rd.totals.eyes = stereo ? 2 : 1;
    rd.totals.command_words = COMMAND_BYTES / 4u;
    C3D_FrameEnd(0);
    const uint32_t used = (uint32_t)(C3D_GetCmdBufUsage() * (float)(COMMAND_BYTES / 4u));
    if (used > rd.totals.command_words_peak)
        rd.totals.command_words_peak = used;
    rd.in_frame = false;
    rd.filling ^= 1;
    rd.gpu_busy = true;
}

void rd_c3d_stats(rd_c3d_totals* out)
{
    *out = rd.totals;
    memset(&rd.totals, 0, sizeof rd.totals);
}

/* ---- tests ---- */

/* The last finished frame of one eye as a PPM of the physical size — 400x240, or 800x240 in wide mode —
 * whatever the target's own size. With 2x AA the target is 480 rows across instead of 240: the same transfer
 * takes it whole, and each output pixel is the average of the two it stands for, the box the display
 * transfer would have taken. Geometry and size stay the ones a non-AA capture has, so the two compare. */
static bool capture_eye(int eye, const char* path)
{
    if (!rd.target[eye])                          /* wide mode has no right eye; a failed mode change has none at all */
        return false;
    const u32 aa = rd.aa ? 2u : 1u;
    const u32 rows = SCREEN_H * aa;               /* the sideways axis the target may have doubled */
    const u32 out_w = (u32)rd.out_w;              /* 800 in wide mode: the header and every row follow the target */
    const u32 bytes = out_w * rows * 3;
    u8* raw = linearAlloc(bytes);
    u8* row = malloc(out_w * 3);
    FILE* file = raw && row ? fopen(path, "wb") : NULL;
    bool ok = file != NULL;
    if (ok) {
        const u32 dim = GX_BUFFER_DIM(rows, out_w);
        GSPGPU_FlushDataCache(raw, bytes);
        C3D_SyncDisplayTransfer(rd.target[eye]->frameBuf.colorBuf, dim, (u32*)(void*)raw, dim, TRANSFER_FLAGS);
        GSPGPU_InvalidateDataCache(raw, bytes);
        ok = fprintf(file, "P6\n%d %d\n255\n", (int)out_w, SCREEN_H) > 0;
        for (int y = 0; ok && y < SCREEN_H; y++) {
            for (u32 x = 0; x < out_w; x++) {          /* columns, bottom pixel first, stored B G R */
                const u8* p = raw + 3 * (x * rows + (rows - 1 - (u32)y * aa));
                const u8* q = rd.aa ? p - 3 : p;       /* the second of the pair, or the pixel itself without AA */
                row[3 * x] = (u8)((p[2] + q[2] + 1) / 2);
                row[3 * x + 1] = (u8)((p[1] + q[1] + 1) / 2);
                row[3 * x + 2] = (u8)((p[0] + q[0] + 1) / 2);
            }
            ok = fwrite(row, 3, out_w, file) == out_w;
        }
    }
    if (file && fclose(file) != 0)
        ok = false;
    free(row);
    linearFree(raw);
    return ok;
}

bool rd_capture(const char* path)
{
    if (!rd.ready || rd.in_frame || !path)
        return false;
    wait_for_gpu();
    char right[256];
    snprintf(right, sizeof right, "%s.right.ppm", path);
    return capture_eye(0, path) && (!rd.stereo || capture_eye(1, right));
}
