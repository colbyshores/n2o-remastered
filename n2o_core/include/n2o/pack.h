/* n2o.pak: every converted asset except music, one file per target and texture tier.
 * Made by tools/assets/n2o_convert.py from the player's own disc; never distributed.
 *
 * Little-endian. n2o_pack_header, then `count` n2o_pack_entry sorted by name (strcmp order),
 * then blobs, each at a multiple of 128 bytes from the start of the file. All tex/ and old/ blobs come last:
 * a game keeps only the part before them in memory and reads textures from the file when needed.
 *
 *   level/NN    00-29  decompressed PSXMAP.TRM block, unchanged
 *   model/NNN          n2o_model_header + ranges + vertices + u16 indices
 *   hd/NNN             optional: a detailed version of model/NNN with levels of detail (n2o_hd_header)
 *   tex/NNN            one texture: .t3x bytes on 3DS, n2o_image + RGBA8 mips on Linux
 *   old/NNN            the same texture from the disc's own pixels: identical layout and UVs, native size,
 *                      no mips, unfiltered; .t3x (RGBA5551) on 3DS
 *   images             n2o_image_ref[]: SHIP.TIM image number -> texture and UV rectangle
 *   walls/NN           n2o_image_ref[256]: a level's panel tile number -> wall tile; 224-255 are
 *                      animated in groups of four
 *   table/NAME         constant tables from N2O.EXE (n2o_core/src/game/tables.py lists them)
 *   text/english       every line of LANG\ELANG.TXT by number (tools/assets/FORMATS.md, section 6)
 *   sfx/NN      00-70  one standard .dsp file (96-byte header + DSP-ADPCM): 52 samples, then 19
 *                      the game replays at other pitches (tools/assets/FORMATS.md)
 */
#ifndef N2O_PACK_H
#define N2O_PACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define N2O_PACK_MAGIC 0x504F324Eu /* "N2OP" */
#define N2O_PACK_VERSION 1u
#define N2O_NO_TEXTURE 0xFFFFu

typedef struct { uint32_t magic, version, count, data_size; } n2o_pack_header;
typedef struct { char name[24]; uint32_t offset, size; } n2o_pack_entry;

typedef struct {
    uint16_t texture;           /* tex/NNN, or N2O_NO_TEXTURE */
    uint16_t alpha;             /* 1: has transparent texels (draw as cut-out) */
    float u0, v0, u1, v1;       /* rectangle inside the texture; v grows downwards in the image */
} n2o_image_ref;

typedef struct { uint16_t width, height, mips, alpha; } n2o_image; /* then RGBA8 levels, largest first */

typedef struct {
    float pos[3];
    float uv[2];
    uint8_t color[4];           /* 128 = unchanged for textured surfaces (PS1 convention) */
    int8_t normal[4];           /* unit normal * 127; w unused */
} n2o_vertex;

typedef struct { uint32_t vertex_count, index_count, range_count; float radius; } n2o_model_header;
typedef struct {
    uint32_t first_index, index_count;
    uint16_t image;             /* index into `images`, or N2O_NO_TEXTURE */
    uint8_t blend;              /* n2o_blend */
    uint8_t flags;              /* n2o_draw_flags that belong to the material */
} n2o_model_range;

/* hd/NNN. Moving parts follow "handles": points the animation displaces, numbered as in the game's
 * animation of that model (n2o_core/src/game/view_anim.c), at most N2O_MAX_HANDLES. A vertex is
 *   pos + weight[0] / 255 * offset(handle[0]) + weight[1] / 255 * offset(handle[1])
 * in model space, before the model matrix. handle 255 = none. Its normal does not change.
 * After the header, for each level at its offset (from the header, multiple of 4): n2o_model_header,
 * ranges, n2o_hd_vertex[], u16 indices. Level 0 is the most detailed. */
#define N2O_MAX_HANDLES 20
#define N2O_MAX_LODS 4
typedef struct {
    n2o_vertex v;
    uint8_t handle[2], weight[2];
} n2o_hd_vertex;
typedef struct { uint32_t lod_count, handle_count; float radius; uint32_t offset[N2O_MAX_LODS]; } n2o_hd_header;

typedef struct {
    const uint8_t* base;
    const n2o_pack_entry* entries;
    uint32_t count;
    uint32_t resident;          /* bytes held at `base`; entries past them must be read from the file */
} n2o_pack;

_Static_assert(sizeof(n2o_pack_entry) == 32, "pack entry layout");
_Static_assert(sizeof(n2o_image_ref) == 20, "image ref layout");
_Static_assert(sizeof(n2o_vertex) == 28, "vertex layout");
_Static_assert(sizeof(n2o_model_range) == 12, "model range layout");
_Static_assert(sizeof(n2o_hd_vertex) == 32, "detailed vertex layout");
_Static_assert(sizeof(n2o_hd_header) == 28, "detailed model layout");

/* `data` stays owned by the caller and must outlive the pack. False if it is not a valid pack. */
bool n2o_pack_open(n2o_pack* pack, const void* data, size_t size);
/* How many bytes from the start to load, given the header and entry table: everything before tex/. */
uint32_t n2o_pack_resident_size(const n2o_pack_header* header, const n2o_pack_entry* entries);
/* The same as n2o_pack_open for a file of `file_size` bytes of which only `resident` are at `data`. */
bool n2o_pack_open_partial(n2o_pack* pack, const void* data, size_t resident, size_t file_size);
/* Opens a pack file through platform.h, keeping only its resident part. Returns the memory to free()
 * once the pack is no longer used, or NULL. */
void* n2o_pack_load(n2o_pack* pack, const char* path);
/* The entry itself, or NULL if absent. */
const n2o_pack_entry* n2o_pack_entry_of(const n2o_pack* pack, const char* name);
/* NULL if absent or not resident. */
const void* n2o_pack_find(const n2o_pack* pack, const char* name, uint32_t* size);

#endif
