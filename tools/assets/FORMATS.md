# How the converter reads the disc

USA disc, SLUS-00637. Addresses are in `N2O.EXE` (load address `0x80021500` at file offset
`0x800`). "From the code" means read off the game's own instructions; anything else says so.

## 1. Models: `SHIP.TMD`

A TMD (id 0x41, 147 objects, offsets from the object table). Vertices and normals are
`s16 x, y, z, pad`; normals have length 4096. Each primitive has the usual 4-byte header
`olen, ilen, flag, mode` and `ilen` words.

At load, `func_80055C2C` sorts each object's primitives by type and scales their indices by 8.
Its fixed offsets give the packet layouts below **from the code**. Drawing: `func_80045214` calls
`func_8004532C` for objects with normals and `func_8004A46C` for objects without.

`mode` bits: `0x10` one colour per vertex (or one normal), `0x08` quad, `0x04` textured, `0x02`
semi-transparent. `flag` bits: `0x02` two-sided, `0x04` one colour per vertex although lit, `0x60`
PS1 blend mode for untextured primitives. Textured ones take it from the texture page.

Words: `T` = one texture word per vertex, `C` = colour, then 16-bit indices, padded to a word.

| Mode (without bit 1) | Primitive | Words before the indices | Indices |
|---|---|---|---|
| 0x20, 0x28 | lit | C, or C per vertex with flag 4 | n, v... |
| 0x30, 0x38 | lit, smooth | C, or C per vertex with flag 4 | n v, n v... |
| 0x24, 0x2C | lit, textured | T per vertex | n, v... |
| 0x34, 0x3C | lit, textured, smooth | T per vertex | n v, n v... |
| 0x21, 0x29 | not lit | C | v... |
| 0x31, 0x39 | not lit | C per vertex | v... |
| 0x25, 0x2D | not lit, textured | T per vertex, C | v... |
| 0x35, 0x3D | not lit, textured | T per vertex, C per vertex | v... |
| **0x40, 0x48, 0x4C** | line of 2, 3, 4 points | C | v... |
| **0x50, 0x58, 0x5C** | same, shaded | C per vertex | v... |
| **0x85, 0x8D** | lit, textured, coloured | T per vertex, C | n, v... |
| **0x84, 0x8C** | same, smooth | T per vertex, C | n v, n v... |
| **0x95, 0x9D** | lit, textured, coloured | T per vertex, C per vertex | n, v... |
| **0x94, 0x9C** | same, smooth | T per vertex, C per vertex | n v, n v... |
| **0xA4** | sprite | T, T, size, C | v |

Bold modes are the game's own. The first texture word is `u, v, palette`, the second
`u, v, texture page`; later ones are `u, v`.

- **Culling:** drawn when the PS1 cross product is positive: clockwise on screen, vertices in
  order; quads are Z-shaped (0 1 2, 1 3 2). Flipping y also flips the handedness, so the picture and
  the winding stay the same.
- **Two-sided and lit:** the game lights the back with the normal negated. The converter writes a
  second, reversed face, so no renderer needs to know.
- **Light:** `vertex colour * lights` (GTE NCCS/NCCT). Lit textured primitives without a colour use
  128, 128, 128.
- **Depth fade:** only objects *without* normals fade to the far colour (GTE DPCS/DPCT), except modes
  0x21, 0x29, 0x58 and 0x5C. The converter sets `N2O_DRAW_FADE` per range accordingly.
- **Lines** are 1 pixel wide in the original. The pack holds two crossed strips per segment, 1.2% of
  the model's radius wide. **That width is a guess.**
- **Sprites** face the camera; `size` is the half width and half height in view units, not scaled by
  the model. The pack holds them as a quad in the model's xy plane, in a two-sided range of its own.
  `C` tints the picture (the mine's glow is blue only by it), unless bit 0 of its top byte is set.
  To turn one to the camera, take four consecutive corners' centre and half extents.

### In the pack

Vertices hold final texture coordinates, so `n2o_model_range.image` only names the texture: ranges
of several images on one atlas page are merged. Texel `x` maps to its centre, `(x + 0.5) / width`.
Colour alpha is 128 for textured vertices and 255 for others.

## 2. Images: `SHIP.TIM`

258 TIMs end to end: 246 with 16 colours, 3 with 256, 9 with direct 16-bit colour. None overlap in
video memory, and every textured model primitive lands inside exactly one image and uses that
image's own palette (checked for all of them at conversion).

**Colour 0x0000 is transparent.** Everything else is opaque unless the primitive is
semi-transparent.

**STP (bit 15)** matters only for semi-transparent primitives, as on any PS1: texels with the bit
blend, texels without it are drawn solid. The game relies on this: 11 of the images its
semi-transparent model polygons use have both kinds. Those polygons become two ranges, a cut-out
one with the solid texels and a blended one with the rest. Opaque primitives ignore the bit.

Blended ranges weight the source by the texture's alpha, so clear texels add nothing.

### `images`

| Number | Picture |
|---|---|
| 0-257 | the TIMs in file order |
| 258-279 | image 116 (the big font) with palette rows 0-21 of image 88 |
| 280 and up | for each mixed image drawn semi-transparently by a model, in image order: solid part, blended part |

- Image 88 is 22 palettes. The text code around `0x8005F770` draws image 116 with them (from the
  code for rows 0-5 and 7; the others are assumed to be used the same way).
- Image 121 is 256 x 16 colours of palettes for image 133, the backdrop of the pages: page n uses the
  palette n rows above the last (`0x80061EC0`), a bonus stage that of its number (`0x800624FC`). It is no
  picture itself (`N2O_NO_TEXTURE`). The pack has the backdrop in all of them: `backdrops`, 16 x u16, the
  texture of each; number 0 is image 133 as it is.
- `buttons`, u16: the image with the signs of the other controllers' buttons, drawn by `n2o_signs.py`, not from the
  disc: 4 x 4 cells, what each column and row is stands there. It has no `old/` texture.
  On the 3DS 64 x 64 RGBA8 without mipmaps, a texel for a pixel, as the logo.
- `logo`, u16: the title's logo from `art/logo.png`, made by `n2o_logo.py`, not from the disc. The only texture with a
  shape of its own: on Linux the art as it is, with mipmaps, on the 3DS RGBA8 at the size it is drawn, 160 x 90 in the
  corner of 256 x 128, without. ETC1A4 has two colours for 4 x 4 pixels and smeared its small letters. With the original
  textures the title shows image 119 instead.
- Image 23 is 16 palettes for image 22, one a step: a ring that runs outward on the dial (`0x8002B884`).
  The port draws rings instead. Image 203 looks alike; its use was not traced.

### Atlas pages

Images under 32x30 share pages, 4 texels per original texel at 512 and 2 at 256, with two original
texels of copied edge on every side. The smallest mip levels of a page still mix neighbours. In the set of
original pixels a page is 128x128, one texel each, with the same layout and the same copied edge.

## 3. Walls

Layout: `tools/trm/n2o_tubes.py`. From the code (`0x80041608`-`0x80041804`, `0x80042590`):

- A panel's texture byte indexes a 256-entry table at `T+0x204`; the quad shows the whole 64x31 tile.
- Values 224-255 are animations of four consecutive frames. `walls/NN` has an entry for every value,
  0-255. Every tile and frame that a visible panel uses exists (checked at conversion); some hidden
  panels name tiles that do not.
- Tiles are stored unflipped, v = 0 at the top row. Orientation bit 0 mirrors u and bit 1 mirrors v;
  it is not a rotation. At 0, the top row is at the panel's own ring and the left edge at side i.
- Quads are shaded between four panel colours: this panel, side i+1, and the same two one ring on.
- Two more tables, `T+0xA04` and `T+0x1204`, name a 32x14 and a 4x4 version for distance. Their
  average colours are within 12/255 of the big tile's, except level 12 (tiles 4-7), where they are up
  to about 60% darker, level 18 tile 3 and slightly level 20 tile 7 and level 21 tile 1. The pack's mips
  do not reproduce those.

## 4. Sound

`PSXSND.SND`: 52 `u32 offset, size` pairs, then PS1 ADPCM in 16-byte blocks. Flag 1 ends a sound and
the last block (flag 7) is the usual silent parking block, so 0-50 play once. Sample 51 loops from
start to end.

`func_8004BCE4` gives every sound SPU pitch 0x400 (11025 Hz), changes some, and adds sounds 52-70
that replay a sample of the file at another pitch. `n2o_sound.py` holds both tables; the pack has all
71 as `sfx/00`-`sfx/70`. Two pitches change at run time: sound 17 is 0x400-0x43F at random
(`0x80038C94`), and sound 37 steps through 28 pitches from 0x400 to 0x1AF0 at `0x8008F790`
(`func_8004C594`). Sound 61 is also set at run time (`func_8004C528`).

`.dsp`: the standard 96-byte big-endian header, then 8-byte frames of 14 samples. A looped file's
first frame is encoded from the history left by its last one, and both header histories hold it.

Music: CD tracks from INDEX 01, left and right averaged, 32000 Hz, no loop flag. One gain for all
tracks keeps their balance; it is below 1 because the resampler overshoots the CD's full-scale
master.

## 5. Textures in the pack

Every texture is there twice, with one layout, so models, images and walls need no second set of coordinates.

| | `tex/NNN`: new look | `old/NNN`: original look |
|---|---|---|
| Made from | the art upscaled by Real-ESRGAN, or only enlarged with `N2O_ART=plain` | the disc's own pixels |
| Size | square: 512 in `linux` and `3ds-512`, 256 in `3ds-256` and in a plain `linux` pack | native; atlas pages 128 |
| Mips | down to 8x8 | none |
| Linux | RGBA8 | RGBA8, only the PS1's 15-bit colours |
| 3DS | ETC1, ETC1A4 with alpha | RGBA5551 |
| Sample it with | linear filters | the nearest texel, no filter |

- 3DS textures are plain `tex3ds` output, so the image's top row is at t = 1: shaders use `1 - v`. The converter writes
  the RGBA5551 ones itself; a test compares them with `tex3ds`.
- **Sizes the 3DS does not have.** `old/` sides that are no power of two, such as a wall tile's 31 rows, are stretched
  by repeating texels to the first power of two that is at least three times as long, at most the tier's texture size.
  So a wall tile is 64x128. Nothing is mixed, every texel keeps its place, and edges between texels are off by at most
  a sixth of a texel (a third for the few images too long for that). One repeated row in 64x32 would move them by half.
- A detailed model's own picture (section 7) has no original and so no `old/` entry.

### Upscaling

`n2o_hd.py` runs Real-ESRGAN twice and keeps the result, 16 times the original's size, in `build-assets/masters`, named by
the content of the original. Then, for each pack:

1. **Colours are matched to the original.** By itself the upscaler turns greys bluish, makes grass paler and wipes off
   grain such as the road of level 10 and the cloth of level 20. `match` gives back the original's broad colours, its
   contrast and at least half of the texel-sized detail that is missing.
2. It is resized to 512; 256 is that halved. 1024 showed nothing more.
3. The upscaler draws every picture anew, so what stands still in an animated wall would flicker. Frames that only scroll
   are the first one scrolled; in others, the texels that do not change come from the first one.
4. The solid and the semi-transparent part of a picture (section 2) take their colours from the whole picture.

`n2o_hd.py --disc disc/n2o.cue` draws `build-assets/colour_sheet.png`: original, upscaler alone, and corrected.
`n2o_preview.py build-assets/linux/n2o.pak build-assets --look` draws `build-assets/look_sheet.png` from a finished pack.

**Doubtful.** Here the upscaler makes something of a blur that was never there: images 18, 57, 150, 159, 165, 182, 192, 241
and 293 (small glows and smoke), 229 and 301 (stripes with extra keys), level 6 tiles 12, 13 and 17 and level 16 tile 3
(threads), level 19 tile 6 (a brick pattern) and tiles 252-254 (cracks), level 22 tile 6 (marks on the red parts).

Finished pictures are kept in `build-assets/masters/finished-*`, a new folder whenever that code changes; old ones can be
deleted.

Level 0 tiles 1 and 4, the bricks of stage 1, are mostly only enlarged: the upscaler turned their highlights into cracked wood.
Lettering the upscaler mangles is only enlarged: images 49, 70, 71, 97, 114, 118, 120, 225, 226 and 240, and level 2 tiles
4 and 6. So is image 88, which is palettes. The logo, image 119, is upscaled except for its small "nitrous oxide", with a soft edge between the two.

## 6. Text: `LANG\ELANG.TXT`

Lines `ENG00101 "Press % to start"`; `;` starts a comment, a `-` ends the file. From the loader (`func_8006F644`): tabs
count as spaces, of several spaces in a row one is kept, a string may hold line breaks.

`text/english`: `u32 count`, then `count` pairs of `u32 number, u32 offset` sorted by number, the offset counted from the
start of the entry, then the strings, one byte a letter, each ended by a NUL. All 348 lines are kept, with their marks:

| Mark | Where | Meaning |
|---|---|---|
| `^ # @ %` | everywhere | the triangle, square, circle and cross buttons |
| `[ ]` | everywhere | what is between them is drawn in white |
| `\0` | 601-647 | new line |
| `\1`-`\4` | 601-647 | the same four buttons |
| `\5` | 601-647 | narrow margins on or off |
| `\6`-`\9` | 601-647 | arrow up, down, left, right |
| `/0` | 1001 | new line |
| `/1 /2 /3 /4 /5` | 1001 | left title, right name, centred header, title, name |

The letters' places in image 113 are in `n2o_core/src/game/flat.c`; no font table is in the pack.

## 7. Detailed models: `build-assets/hd`

Optional, made by the `models` step. The format is `hd/NNN` in `n2o_core/include/n2o/pack.h`.

| File | In the pack |
|---|---|
| `models/NNN.bin` | `hd/NNN`, as it is; NNN is the number of the original model |
| `models/NNN.top.bin` | Linux with `N2O_HD_TOP=1`: its levels go before those of `NNN.bin`. Same format, same handles |
| `textures/NNN.png`, RGBA, 512x512 | a normal texture of the tier, a new image at the end of `images`, and that image's number as a `u16` in `hdtex/NNN`; models with the same picture share one |

Ranges name the model's own picture as image `0xFFFE`, or any other image by its number. A file that breaks a rule stops
the conversion and the old pack stays: offsets, indices, at most 1,200 triangles in a level (12,000 in the first one on
Linux; 5% over is accepted), fewer in each following level, at most 20 handles, no handle that is not there, weights adding up to at most 255.
`python3 tools/assets/n2o_detail.py FILE.bin` checks files without a conversion.
