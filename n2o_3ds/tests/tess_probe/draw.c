#include "draw.h"

#include "n2o/platform.h"

#include <citro3d.h>
#include <stdio.h>
#include <string.h>
#include <tex3ds.h>

#include "arms_shbin.h"

#define COMMAND_BYTES (1024u * 1024u)
#define TRANSFER_FLAGS (GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8))

enum { P_GAME, P_PATCH2, P_PATCH4, P_WAVE, P_WAVE2, P_COUNT };
enum { U_MV, U_PROJ, U_ORIGIN, U_TINT, U_TUBEFADE, U_RING, U_INTUBE, U_LIT, U_FADED, U_BULGE, U_WAVEMUL, U_WAVEADD, U_WAVEAMP,
       U_FARCOL, U_FADE, U_GLASS, U_SIDE, U_COUNT };

typedef struct { const DVLB_s* dvlb; shaderProgram_s program; int corners, at[U_COUNT]; } program;     /* corners: of one primitive */

static struct {
    DVLB_s* arms;                           /* the binary of all of them */
    program programs[P_COUNT];
    C3D_RenderTarget* target[2];
    C3D_AttrInfo plain, corner;
    C3D_Tex texture[128];                   /* [0] unused */
    n2o_vertex* rebuilt_vertices;
    uint16_t* rebuilt_indices;
    u8* capture;
    float peak;
#ifdef TESS_LADDER
    const program* last;                    /* what the frame before was drawn with */
    int leave;                              /* DR_LEAVE_* */
#endif
} dr;

void* tess_alloc(size_t bytes) { return linearSpaceFree() > bytes + 65536u ? linearAlloc(bytes) : NULL; }
void tess_free(void* memory) { linearFree(memory); }

/* `registers`: how many make one panel for the geometry shader; 0: there is none. */
static bool load_stages(program* p, DVLB_s* dvlb, int vertex, int geometry, int registers, const char* name)
{
    static const char* const k_names[U_COUNT] = { "mv", "proj", "origin", "tint", "tubefade", "ring", "intube", "lit", "faded",
                                                  "bulge", "wavemul", "waveadd", "waveamp", "farcol", "fade", "glass", "side" };
    p->dvlb = dvlb;
    p->corners = registers / 4;
    if (!dvlb || R_FAILED(shaderProgramInit(&p->program)) || (int)dvlb->numDVLE <= (registers ? geometry : vertex) ||
        R_FAILED(shaderProgramSetVsh(&p->program, &dvlb->DVLE[vertex])) ||
        (registers && R_FAILED(shaderProgramSetGsh(&p->program, &dvlb->DVLE[geometry], (u8)registers)))) {
        plat_log("shader %s did not load", name);
        return false;
    }
    for (int i = 0; i < U_COUNT; i++) {
        p->at[i] = shaderInstanceGetUniformLocation(p->program.vertexShader, k_names[i]);
        if (p->at[i] < 0 && i <= U_INTUBE) {
            plat_log("shader %s has no uniform %s", name, k_names[i]);
            return false;
        }
    }
    return true;
}

bool dr_init(void)
{
    if (!C3D_Init(COMMAND_BYTES))
        return false;
    for (int eye = 0; eye < 2; eye++) {
        dr.target[eye] = C3D_RenderTargetCreate(DR_H, DR_W, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        if (!dr.target[eye])
            return false;
        C3D_RenderTargetSetOutput(dr.target[eye], GFX_TOP, eye ? GFX_RIGHT : GFX_LEFT, TRANSFER_FLAGS);
    }
    dr.arms = DVLB_ParseFile((u32*)(uintptr_t)arms_shbin, arms_shbin_size);
    program* p = dr.programs;
    if (!load_stages(&p[P_GAME], dr.arms, STAGE_GAME, 0, 0, "n2o") ||
        !load_stages(&p[P_PATCH2], dr.arms, STAGE_PATCH2, STAGE_PATCH2_CUT, 16, "patch2") ||
        !load_stages(&p[P_PATCH4], dr.arms, STAGE_PATCH4, STAGE_PATCH4_CUT, 16, "patch4") ||
        !load_stages(&p[P_WAVE], dr.arms, STAGE_WAVE, 0, 0, "wave") ||
        !load_stages(&p[P_WAVE2], dr.arms, STAGE_WAVE2, STAGE_WAVE2_CUT, 16, "wave2"))
        return false;
    AttrInfo_Init(&dr.plain);
    AttrInfo_AddLoader(&dr.plain, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(&dr.plain, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&dr.plain, 2, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(&dr.plain, 3, GPU_BYTE, 4);
    dr.corner = dr.plain;
    AttrInfo_AddLoader(&dr.corner, 4, GPU_SHORT, 4);
    dr.rebuilt_vertices = linearAlloc(TESS_REBUILD_VERTICES * sizeof *dr.rebuilt_vertices);
    dr.rebuilt_indices = linearAlloc(TESS_REBUILD_INDICES * sizeof *dr.rebuilt_indices);
    dr.capture = linearAlloc(DR_W * DR_H * 3);
    return dr.rebuilt_vertices && dr.rebuilt_indices && dr.capture;
}

void dr_exit(void) { C3D_Fini(); }

void dr_abandon(void)
{
    svcBreak(USERBREAK_PANIC);
    for (;;)
        svcSleepThread(1000000000);
}

/* render_c3d.c, rd_texture_create. */
n2o_texture tess_texture(const n2o_pack* pack, int number)
{
    static n2o_texture made[512];
    if (made[number])
        return made[number];
    char name[24];
    uint32_t size = 0, slot = 1;
    snprintf(name, sizeof name, "tex/%03d", number);
    const void* blob = n2o_pack_find(pack, name, &size);
    while (slot < 128 && dr.texture[slot].data)
        slot++;
    if (!blob || slot == 128 || linearSpaceFree() < size + 65536u) {
        plat_log("%s: not in the pack, or no room", name);
        return 0;
    }
    C3D_Tex* t = &dr.texture[slot];
    Tex3DS_Texture info = Tex3DS_TextureImport(blob, size, t, NULL, false);
    if (!info) {
        plat_log("%s is not a texture", name);
        memset(t, 0, sizeof *t);
        return 0;
    }
    Tex3DS_TextureFree(info);
    C3D_TexFlush(t);
    C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetFilterMipmap(t, GPU_LINEAR);
    C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    return made[number] = (n2o_texture)slot;
}

bool dr_begin(void)
{
    for (const u64 end = svcGetSystemTick() + 3ull * SYSCLOCK_ARM11; !C3D_FrameBegin(C3D_FRAME_NONBLOCK);) {
        if (svcGetSystemTick() > end)
            return false;
        svcSleepThread(10000);
    }
    return true;
}

static int program_of(tess_arm arm)
{
    switch (arm) {
    case ARM_D: return P_PATCH2;
    case ARM_E: return P_PATCH4;
    case ARM_G: return P_WAVE;
    case ARM_H: return P_WAVE2;
    default: return P_GAME;
    }
}

static void set(int at, const float v[4]) { C3D_FVUnifSet(GPU_VERTEX_SHADER, at, v[0], v[1], v[2], v[3]); }

/* `corner_limit`: at most so many corners a draw, for the ladder; 0: all. */
static void walls(const tess_scene* s, const program* p, int corner_limit, const tess_camera* c, const tess_list* list, float disparity)
{
    const bool corners = p->program.geometryShader != NULL;
    const n2o_draw* model_of = NULL;
    const void* mesh_now = NULL;
    int texture = -1, in_tube = -1;
    for (uint32_t i = 0; i < list->count; i++) {
        const n2o_draw* d = &list->draw[i];
        if (!model_of || memcmp(&model_of->model, &d->model, sizeof d->model)) {
            tess_uniforms u;
            tess_uniforms_of(s, c, d, disparity, &u);
            if (!model_of) {                /* what one eye keeps for all its draws */
                for (int n = 0; n < 4; n++)
                    set(p->at[U_PROJ] + n, u.proj[n]);
                set(p->at[U_TINT], u.tint);
                set(p->at[U_TUBEFADE], u.tubefade);
                set(p->at[U_RING], u.ring);
                static const float k_black[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
                static const float k_all_rings[4] = { 0.0f, 0.0f, 0.0f, -1.0f };     /* render.h's tube_first */
                if (p->at[U_FARCOL] >= 0) set(p->at[U_FARCOL], k_black);
                if (p->at[U_FADE] >= 0) set(p->at[U_FADE], k_all_rings);
                if (p->at[U_GLASS] >= 0) set(p->at[U_GLASS], k_black);          /* the shift is in proj here */
                if (p->at[U_SIDE] >= 0) set(p->at[U_SIDE], k_black);
                if (p->at[U_BULGE] >= 0) set(p->at[U_BULGE], u.bulge);
                if (p->at[U_WAVEMUL] >= 0) {
                    set(p->at[U_WAVEMUL], u.wavemul);
                    set(p->at[U_WAVEADD], u.waveadd);
                    set(p->at[U_WAVEAMP], u.waveamp);
                }
            }
            for (int n = 0; n < 3; n++)
                set(p->at[U_MV] + n, u.mv[n]);
            set(p->at[U_ORIGIN], u.origin);
            model_of = d;
        }
        const int fades = (d->flags & N2O_DRAW_FADE_TUBE) != 0;
        if (fades != in_tube)
            C3D_BoolUnifSet(GPU_VERTEX_SHADER, p->at[U_INTUBE], (in_tube = fades) != 0);
        if (d->texture != texture)
            C3D_TexBind(0, &dr.texture[texture = d->texture]);
        const tess_mesh* mesh = corners ? &s->corners : tess_mesh_of(d->mesh);
        const void* vertices = d->mesh == TESS_REBUILT ? dr.rebuilt_vertices : mesh->vertices;
        const uint16_t* indices = d->mesh == TESS_REBUILT ? dr.rebuilt_indices : mesh->indices;
        if (vertices != mesh_now) {
            mesh_now = vertices;
            C3D_BufInfo* buffers = C3D_GetBufInfo();
            BufInfo_Init(buffers);
            if (corners)
                BufInfo_Add(buffers, vertices, sizeof(tess_corner), 5, 0x43210);
            else
                BufInfo_Add(buffers, vertices, sizeof(n2o_vertex), 4, 0x3210);
        }
        if (corners) {
            int count = corner_limit && corner_limit < (int)d->index_count ? corner_limit : (int)d->index_count;
            count -= count % p->corners;
            if (count)
                C3D_DrawArrays(GPU_GEOMETRY_PRIM, (int)d->first_index, count);
#ifdef TESS_LADDER
            if (dr.leave & DR_LEAVE_PRIMITIVE)
                for (int n = 0; n < 2; n++)
                    GPUCMD_AddMaskedWrite(GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
#endif
        }
        else
            C3D_DrawElements(GPU_TRIANGLES, (int)d->index_count, C3D_UNSIGNED_SHORT, indices + d->first_index);
    }
}

/* Going back from a geometry shader to a plain program needs two things on a console, or the GPU stops: a new command list
 * (measured by mdk-sdl's gstest; here every frame is one and has one program only) and no new shader code (ladder.c). */
#ifdef TESS_LADDER
/* libctru's GPU_SendShaderCode and GPU_SendOperandDescriptors for the geometry port, which it keeps to itself. */
static void send_to_geometry_unit(const DVLB_s* b)
{
    GPUCMD_AddWrite(GPUREG_GSH_CODETRANSFER_CONFIG, 0);
    for (u32 i = 0; i < b->DVLP.codeSize; i += 0x80)
        GPUCMD_AddWrites(GPUREG_GSH_CODETRANSFER_DATA, b->DVLP.codeData + i, b->DVLP.codeSize - i < 0x80 ? b->DVLP.codeSize - i : 0x80);
    GPUCMD_AddWrite(GPUREG_GSH_CODETRANSFER_END, 1);
    GPUCMD_AddWrite(GPUREG_GSH_OPDESCS_CONFIG, 0);
    GPUCMD_AddWrites(GPUREG_GSH_OPDESCS_DATA, b->DVLP.opcdescData, b->DVLP.opdescSize);
}
#endif

static void draw_with(program* p, int corner_limit, const tess_scene* s, tess_arm arm, const tess_camera* c, const tess_list* list,
                      bool stereo, float slider, u32 clear)
{
    if (arm == ARM_F || arm == ARM_F_FINE) {
        tess_rebuild_copy(dr.rebuilt_vertices, dr.rebuilt_indices);
        GSPGPU_FlushDataCache(dr.rebuilt_vertices, list->vertices * sizeof(n2o_vertex));
        GSPGPU_FlushDataCache(dr.rebuilt_indices, list->indices * sizeof(uint16_t));
    }
#ifdef TESS_LADDER
    if (dr.last && dr.last->program.geometryShader && !p->program.geometryShader) {
        if (dr.leave & DR_LEAVE_CODE) {
            send_to_geometry_unit(p->dvlb);
            C3D_FrameSplit(0);
        }
        if (dr.leave & DR_LEAVE_SETTLE) {
            shaderProgramConfigure(&p->program, true, false);
            C3D_FrameSplit(0);
        }
    }
    dr.last = p;
#endif
    C3D_BindProgram(&p->program);
    /* The fourth vertex unit is the geometry unit in between and forgets its uniforms. Here every one that a program
     * reads is set again in every frame, and binding sends its constants. */
    if (p->at[U_LIT] >= 0) C3D_BoolUnifSet(GPU_VERTEX_SHADER, p->at[U_LIT], false);
    if (p->at[U_FADED] >= 0) C3D_BoolUnifSet(GPU_VERTEX_SHADER, p->at[U_FADED], false);
    C3D_SetAttrInfo(p->program.geometryShader ? &dr.corner : &dr.plain);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    C3D_AlphaTest(false, GPU_GREATER, 0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    C3D_TexEnvScale(env, C3D_Both, GPU_TEVSCALE_2);
    C3D_TexEnvInit(C3D_GetTexEnv(1));

    const float disparity = slider * DR_FAR_PIXELS / (float)DR_W;
    for (int eye = 0; eye < (stereo ? 2 : 1); eye++) {
        C3D_RenderTargetClear(dr.target[eye], C3D_CLEAR_ALL, clear, 0);
        C3D_FrameDrawOn(dr.target[eye]);
        walls(s, p, corner_limit, c, list, !stereo ? 0.0f : eye ? disparity : -disparity);
    }
}

void dr_walls(const tess_scene* s, tess_arm arm, const tess_camera* c, const tess_list* list, bool stereo, float slider, u32 clear)
{
    draw_with(&dr.programs[program_of(arm)], 0, s, arm, c, list, stereo, slider, clear);
}

#ifdef TESS_LADDER
static program s_ladder[16];

DVLB_s* dr_ladder_arms(void) { return dr.arms; }

bool dr_ladder_load(int at, DVLB_s* dvlb, int vertex, int geometry, int registers, const char* name)
{
    return load_stages(&s_ladder[at], dvlb, vertex, geometry, registers, name);
}

void dr_ladder_walls(int at, int corner_limit, const tess_scene* s, const tess_camera* c, const tess_list* list)
{
    draw_with(&s_ladder[at], corner_limit, s, ARM_D, c, list, false, 0.0f, 0x000000FF);
}

void dr_ladder_leave(int how) { dr.leave = how; }
#endif

void dr_end(void)
{
    C3D_FrameEnd(0);
    const float used = C3D_GetCmdBufUsage();
    if (used > dr.peak)
        dr.peak = used;
}

float dr_command_peak(void) { return dr.peak; }

bool dr_capture(int eye, u8* rgb)
{
    if (!dr_begin())                        /* the frame may still be drawing */
        return false;
    C3D_FrameEnd(0);
    if (!dr_begin())
        return false;
    C3D_FrameEnd(0);
    const u32 dim = GX_BUFFER_DIM(DR_H, DR_W);
    C3D_SyncDisplayTransfer(dr.target[eye]->frameBuf.colorBuf, dim, (u32*)(void*)dr.capture, dim, TRANSFER_FLAGS);
    GSPGPU_InvalidateDataCache(dr.capture, DR_W * DR_H * 3);
    for (int y = 0; y < DR_H; y++)
        for (int x = 0; x < DR_W; x++, rgb += 3) {
            const u8* p = dr.capture + 3 * (x * DR_H + (DR_H - 1 - y));
            rgb[0] = p[2]; rgb[1] = p[1]; rgb[2] = p[0];
        }
    return true;
}
