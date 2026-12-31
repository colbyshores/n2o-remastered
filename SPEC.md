# SPEC — N2O native port: Linux (Vulkan) and 3DS (Citro3D)

Status: agreed 2026-12-23, being built. P1, P2, P3, P5 and P6 are written and tested on
Linux and in Mandarine, with the known gaps below; P4 waits for the owner to approve the
upscaled art; P7 is written and has run on one PC only (§8.5); P8 is not started.
`AGENTS.md` is the rule book; this file says what gets built and in what order.
Tags: **[measured]** checked this session, **[sibling]** seen in a sibling
port's code, **[inferred]** reasoned, needs confirming, **[open]** unknown.

---

## 1. Goal

A native port of N2O: Nitrous Oxide sharing one game core between two
first-class targets:

| Requirement | Where |
|---|---|
| Linux on Vulkan, 3DS on Citro3D | §5 |
| Smoothest motion the ARM11 can give: `float` for everything seen, never `double` | §4 |
| Transform and lighting on the GPU on both targets | §5.2 |
| ETC1 / ETC1A4 textures, GAN upscaled, mipped; 256x256 Old 3DS, 512x512 New 3DS | §6 |
| 32 kHz `.dsp` music streamed on core 1; game on core 0; DSP-native effects | §7 |
| Netplay: 3DS to 3DS on a LAN, and PC to 3DS | §8 |
| Stereoscopic 3D on the 3DS | §5.4 |

The recompiled build stays in this repository as the **reference**, not as a
dependency. The port links none of `psxrecomp/`, which is noncommercial and
built around emulated PS1 hardware.

**Not in v1:** the four full-motion videos (settled; revisit after v1), the
tube editor and launcher on 3DS, Windows and macOS builds of the port, more
than two players, internet matchmaking.

---

## 2. What we start from

### 2.1 The decompilation does not contain the game's core yet

From `decomp/names/functions.csv` **[measured]**:

| Section | Functions in C | Code bytes in C |
|---|---|---|
| boot | 209 / 224 | 83.8% |
| gameplay (`ovl_n2o`) | 562 / 813 | **33.2%** |
| front end (`ovl_new`) | 263 / 330 | 63.5% |

The missing 255 KB of gameplay code includes the main loop, the enemy spawner,
the firewall, model drawing, and the largest menu and results code. The port
therefore has to **recover** much of the game, not translate finished C.

`NEW.EXE` (`ovl_new`) turned out to be the movie player. Every menu is in
`N2O.EXE`, so with the movies left out of v1 that section can be skipped.

The code map is in `docs/port/`: `GAME_MAP.md` (functions), `STATE.md` (memory),
`FLOW.md` (rules and constants) and `WORK_SPLIT.md` (modules). `tools/re/` holds
the disassembler and an interpreter that runs original functions for tests.

The existing C is also written to match bytes, function by function, against
PS1 addresses. It is evidence of behaviour, not code to compile.

### 2.2 The disc

The working folder now holds the USA release, SLUS-00637, all 11 tracks
**[measured]**: the data track matches the pinned SHA-1, the boot file matches
its SHA-256, and the plugins' known patch sites are where they should be.

It has been converted with `psxrecomp/tools/prepare_disc.py` into `disc/`, the
layout `game.toml` expects: one cue sheet, one file per track, and the boot
executable. Every build step takes `disc/n2o.cue`. Both copies are ignored by
git and must stay that way.

**Decision D1 (settled):** the USA release at 60 Hz is the behaviour we port.
The European disc used earlier has the same tubes and sounds byte for byte, but
different programs, models and textures. European code must never be read with
USA addresses.

### 2.3 How the original keeps time

From the USA main loop **[measured]**: each pass waits for one vblank and
advances one step. If the previous frame took 259 scanlines or more, the next
update runs once with a doubled step. Split-screen always waits two vblanks and
always doubles.

So the original already updates at display rate. Its roughness comes from
whole-number positions and angles, and from doubled steps under load.

### 2.4 Asset inventory [measured, USA disc]

| Asset | Size |
|---|---|
| Tubes | 30 entries, 192 or 256 segments of 16 wall panels (at most 4,096 quads) |
| Models | 147 objects, 8,086 vertices, 7,238 primitives in total |
| `SHIP.TIM` | 253 images; 158 have transparent texels; 140 are 32x30 or larger |
| Wall tiles | 2 to 20 per level, 64x31, each with a 32x14 distant copy |
| Sound effects | 52 samples, 417 KB as PS1 ADPCM, about the same as DSP-ADPCM |
| Music | 10 CD tracks, 47 min 41 s |

This is a very small amount of geometry. Old 3DS cost will be draw calls, state
changes and fill, not vertex count **[inferred]**.

---

## 3. Architecture

```
n2o_core/     game, maths, formats, netplay protocol; no platform headers
n2o_linux/    Vulkan renderer, SDL3 window/input/audio, sockets
n2o_3ds/      Citro3D renderer, ndsp audio, soc sockets, apt lifecycle
tools/assets/ disc -> converted assets, run on the player's machine
```

- **Language: C11 throughout.** The siblings are useful as designs and measured
  values; their code is re-expressed in C, not pasted.
- The core calls a small platform interface: renderer, audio commands, clock,
  input, sockets, files. Each target supplies one implementation, chosen by the
  build, with no per-platform `#ifdef` in the core.
- The core produces a **draw list of meshes, transforms and materials**. It
  never builds PS1 packets and never projects a vertex.
- All state is preallocated. Level load is the only allocation point.

### 3.1 Recovering the game

For each function we need, by role:

| Kind | Treatment |
|---|---|
| Sony libraries (GTE, GPU, SPU, CD, pad, card) | replaced by the platform layer |
| Model, tube and effect drawing | replaced by the renderer, read to learn materials, colours, fades and animation. **Some rules run only inside drawing code** (ship contact, enemy recycling, some enemy fire); they move into the simulation step |
| Gameplay already in C | rewritten readably in float from the matched C |
| Gameplay not in C | recovered from disassembly and decompiler output, then rewritten |

Decompiler output is a hypothesis. A recovered function counts as done when it
passes a **differential test**:

1. Run the original function in the interpreter (`tools/re/n2o_emu.py`) on many
   prepared states. For whole-game questions, sample the recompiled USA build.
2. Feed the same input state to the native function.
3. Integers must match exactly. Converted quantities must match within one unit
   of the original fixed-point format, with the tolerance written in the test.

Whole-game traces are for finding problems, not for passing: one legitimate
rounding difference changes every random roll after it.

---

## 4. Simulation

### 4.1 Number formats

The aim is the smoothest motion the ARM11 can deliver, not float for its own
sake (owner, 2026-12-23). One question decides each value: **can the player see
it?**

| Value | Format |
|---|---|
| Positions, velocities, angles, scales, fades and camera that reach the screen | `float` |
| Hit windows, thresholds, AI ranges, spawn timing, and anything else never drawn | keep the original fixed point or integer when it is as cheap or cheaper |
| Random numbers, states, counters, ids, flags, score, lives, segment indices, file and network formats | integer, always |
| `double` | nowhere |

- Keeping hidden values as they were also keeps the game's exact hit tests.
- **Convert at one boundary per object per step.** Crossing between integer and
  float registers costs cycles, so a value that bounces between formats is worse
  than either. If a rule needs the integer form of a drawn position, derive it
  once and reuse it.
- A fixed-point value may drive something visible only if the drawn result is
  interpolated from it and no stepping shows.
- "Cheaper" is settled by measuring on an Old 3DS. Until then, prefer whichever
  avoids a conversion.
- Tube position is a segment index plus a `float` fraction, so precision does
  not fall as a run gets longer. Angles are radians, from shared `float` tables.

### 4.2 Time

- Fixed step of 1/60 s. **Never a doubled step.** A late frame runs two single
  steps; split-screen too.
- The clock accumulates phase (`last += step`), with a capped backlog. It never
  resets to "now".
- Rendering is separate from simulation and **interpolates between the last two
  steps**: ships, enemies, shots, pickups, effects, and the camera with them. At
  a steady 60 frames per second this changes nothing visible; at 30 on an Old
  3DS, or 144 on a PC, it is what keeps motion smooth.
- Interpolation must not draw a jump. Spawns, respawns, level changes and
  camera cuts mark the object, and a general guard drops the previous pose if
  the live position moved further than one step allows. Angles take the short
  way round.
- Timers use `<=` tests, never equality.
- Required test: render at 120 with steps at 60, and at 30 with steps at 60.
  Testing only 60/60 hides this class of bug.

---

## 5. Rendering

### 5.1 Shared rules

- One static mesh per tube, built at level load: position, wall coordinate,
  colour, tile. Sections are culled by distance along the tube.
- One static mesh per model. Per-instance transforms only.
- Effects the original animates per vertex (trails, tentacles, shock rings) use
  a preallocated dynamic buffer.
- **A real depth buffer replaces the PS1 ordering table.** Opaque first, then
  cut-out, then blended back to front. The four PS1 blend modes map to
  fixed-function blending on both GPUs.
- Texture colour is multiplied by 2, as on the PS1, where 128 means unchanged.
- Perspective-correct texturing and sub-pixel positions come free. PS1 wobble is
  not reproduced.

### 5.2 Transform and lighting on the GPU

Nothing is transformed or lit on the CPU. The vertex shader on each target
evaluates the original lighting model:

```
colour = vertex_colour * (ambient + light_colours * max(0, light_dirs * normal))
colour = mix(colour, far_colour, depth_fade)
```

Three directional lights and ambient, for models with normals; models without
fade by depth instead. The tunnel has its own darkness curve, counted in rings
from the camera: brightest three rings ahead, black near ring 21. Values come
from the game's code (`docs/port/FLOW.md` §12). Walls are not lit.

### 5.3 Targets

**Linux:** Vulkan 1.3 with dynamic rendering and synchronization2, two frames in
flight, validation-clean, with a headless mode for tests. Shaders compile with
`glslang`, which is installed here **[measured]**. Design reference: t2k's
`vk_context`, `vk_resources` and `vk_pipeline` **[sibling]**. Same converted
source textures at higher resolution, in a desktop format.

**3DS:** Citro3D with a vertex shader for §5.2 and the texture stages for the
2x multiply. Rules already paid for by the siblings:

- Depth: remap [0,1] to [-1,0]. NDC z = 0 is the far plane.
- Integer vertex attributes are not normalised; scale in the shader.
- Size the command buffer for **both eyes**. Overflow is a silent panic.
- Reject geometry with a bad `w` at the near plane; the tube surrounds the
  camera, so this case is constant here.
- Rendering stays on core 0.

### 5.4 Stereo

- Off-axis projection, zero parallax near the player's ship: the tube recedes
  behind the screen and only near things come forward. Parallel cameras look
  flat and are not acceptable.
- Separation follows the slider and is sized in **screen pixels**, then tuned by
  the owner on hardware. Bright lines on black ghost, so start small; t2k halved
  its separation for this reason **[sibling]**.
- HUD, menus and text stay flat at screen depth.
- Two styles, after Turok's port (`view.c`). *Deep*, the default: the glass is twice as far away as the ship, so
  the ship and the walls beside it stand in front of it; the far end is up to 12.8 pixels deep. *Classic*: the
  glass is at the ship and the far end up to 20 pixels deep. The depth setting, 0 to 10 and 7 by default, scales
  both. Pages are always classic. **Nobody has judged deep on a console yet.**
- Slider at zero: one eye, 2D mode, no stereo cost.
- The scene is built and culled once, with side culling widened for both eyes.
  First version: draw the list twice. Optimisation: resubmit the left eye's
  command list with the eye offset in a uniform. On an Old 3DS that took Turok's
  measured per-eye CPU cost to zero.

### 5.5 Performance targets (settled)

| | Mono | Stereo |
|---|---|---|
| Old 3DS | 60 fps | 30 fps minimum, 60 the aim |
| New 3DS | 60 fps | 60 fps |

An emulator run proves none of these.

**How stereo reaches 60 on the Old 3DS:** the core builds a frame while the GPU
still draws the last one, so dynamic vertices have two buffers and the renderer
waits for the GPU only before it records commands. Taking turns gave 31 to 33 ms
in the scenes of §5.7; overlapping gives 16.7. Citro3D has one command buffer, so
recording itself (about 1.5 to 3 ms) cannot overlap.

**All 30 stages, measured 2026-12-23** on the Old 3DS appliance (268 MHz, stereo,
default settings, music and effects on, `HW_TOUR=360`: the computer flies, five
seconds of each stage from about its 17th second), after the moving tunnels went to
the vertex shader (§5.6) and the right eye began to reuse the left eye's commands: 26
stages never missed a vblank, three missed one (21, 22, 24). Stage 30 missed 15 in one
busy second, with 15.5 ms of CPU. GPU time was at most 10.9 ms.

**The right eye costs almost nothing.** Only one shader value and the target differ
between the eyes, so the renderer records the left eye, then the right eye's first draw,
and copies the other commands. Pictures are the same to the pixel; it saves 1.0 to 1.6
ms of CPU a frame.

**Fifteen seconds of stages 12 to 30**, same day, with the light of all walls in the
mesh, every detailed model and `PROFILE=1` (`HW_LEVEL=11 HW_TOUR=900`): 4 of 15,956
frames missed their vblank, 29 before the light moved. Mean CPU 6.5 ms, 12.5 ms in the
busiest second; GPU at most 9.2 ms. Of the mean frame's CPU time, recording commands
takes 2.3 ms, walls 1.2, objects 0.9, effects 0.5 (4 when busy), the rules 0.15.

**A soak of all 30 stages, a minute each** (2026-12-24, `HW_TOUR=3600`): 23 of 106,177
frames missed their vblank, none by more than one. Mean CPU 5.5 ms, GPU at most 9.95 ms
in any second, linear memory steady at 29 to 30 MB free, nothing dropped, a clean exit.
Not covered: bosses for sure, bonus stages, special weapons, a person playing.

**With the drawing gaps closed** (2026-12-24, all 30 stages at 15 s, `HW_LEVEL=0
HW_TOUR=900 PROFILE=1`): 13 of 25,187 frames missed, ten of them in one busy moment of
stage 9. Mean CPU 6.8 ms, GPU 6.0 and at most 8.4 ms, 28.6 MB of linear memory free at
the least, nothing dropped, a clean exit. Menus and split screen were not in the tour.

**The original look holds too** (2026-12-24, Old 3DS, stereo, textures, models, walls and
motion all set to the original's, 6 s in each of the 30 stages): 20 of 8,980 frames
missed. CPU about 4.7 to 6.8 ms; GPU about 8.6 to 9.5 ms, so the old look is not the
cheaper one. 41 MB of linear memory free, a clean exit.

### 5.6 Smooth tunnels (settled 2026-12-23)

The original tunnel is 192 or 256 straight sections of 512 units, each turned a
little from the last, with a 16-point outline. The port rounds it.

**One curve for everything.** A smooth curve passes through every original ring
position, matching the ring's direction there. The camera, ships, enemies,
shots, pickups and walls all take their place from this curve, on every target.
It is unchanged at the rings, so distances, segment numbers and hit tests keep
the original's values. The curve continues across the lap seam.

**Subdivided walls**, built once at level load:

| Target | Each panel becomes | Vertices in view per eye |
|---|---|---|
| Linux | 4x4 | about 22,400 |
| New 3DS | 2x2 | about 8,100 |
| Old 3DS | 2x2, or the original panel if §5.5 cannot be held | about 8,100 or 3,600 |

These counts are estimates for 56 sections in view **[inferred]**. The original
draws 25 and is black by the 21st, so the real counts are under half of these. The Old 3DS
choice is made on a console, never from the emulator.

- Around the outline, the surface is rounded between points **only where the
  outline is smooth**. A corner sharper than a threshold stays a corner: some
  tunnels are square on purpose. The threshold is set by looking at all 30.
- Each panel keeps its own texture. Colours belong to the ring points and blend
  across the panel, as in the original; subdivided points take the same blend.
- Neighbouring panels must share exact edge positions, so no cracks show.
- Anything placed on a wall uses the rounded surface, or it would float or sink
  by up to about 2% of the tunnel's radius.
- A tunnel no longer fits one 16-bit index range at 4x4, so Linux splits it into
  several meshes.
- **Five tunnels move** while you fly: two wobble like liquid (3, 9), and others
  breathe, morph their outline or swing (6, 10, 11). They are one static mesh too,
  moved in the vertex shader; see below.
- **The PICA200's geometry shader: measured, not used.** `n2o_3ds/tests/tess_probe`
  on the Old 3DS appliance, 2026-12-23 (268 MHz, 256 textures, walls only, stereo,
  both eyes; GPU / CPU ms, error under 0.01 on the GPU):

  | Walls | Still tunnel | Wobbling tunnel (3) |
  |---|---|---|
  | 2x2 mesh | 4.49 / 0.52 | does not move |
  | 2x2 by the geometry shader | 4.32 / 0.51 | 4.19 / 0.66 |
  | 4x4 mesh | 6.10 / 0.51 | does not move |
  | 4x4 by the geometry shader | 5.50 / 0.52 | not made |
  | 2x2 rebuilt by the CPU (the game until then) | | 4.09 / **6.43** |
  | 2x2 moved in the vertex shader | | 4.32 / **0.66** |

  It works and is faster, but by 0.17 ms at 2x2, too little for its restriction
  (AGENTS.md G2). **Still tunnels keep the mesh. Moving tunnels move in the vertex
  shader**, which gives the CPU 5.8 ms back.

**How the moving tunnels move** (`n2o_core/include/n2o/render.h` has the formulas):

- *Wobble:* the picture of a vertex swings by up to eight pixels, worked out from its
  place on the screen. Each vertex carries how much it takes part, so that a liquid
  floor moves and its walls do not.
- *Breathe and morph:* only one cross-section changes at a time, by at most 32 places
  round the ring. The mesh holds the outline as loaded; each vertex carries its place
  and its ring's axes, times the ring's scale and its share where two outlines meet.
  Uniforms say how far each place has moved. The rounding is worked out by the CPU as
  before, at exactly those places, so nothing is approximated.
- *Swing:* the vertices of the 33 segments that bend are kept in the axes of their own
  row. Uniforms place nine rows, so one draw covers four segments.
- *Light* is not a layer over the walls: every tunnel's mesh has a second vertex buffer
  with what light adds or takes, and only lit panels are written each frame. The sum is
  the original's, to the rounding. A layer, as before, left clear texels unlit.
- *Holes:* half the texels of the tiles in tube 13 and in bonus tube 4 are clear. There, and
  only there, the walls are cut out, and the stars or the bonus stage's sky show through.
- *Depth:* walls are drawn first and stand about 1,000 units further back than they are, as
  the original sorted them (`0x800407E8`), so the floor never cuts what lies on it.
- *Fading* is by point, as in the original.
- A whole panel (1x1) is cut from near i + 1 to far i, as the PS1 cuts the quad that
  the original sends (`0x80041664` to `0x800416D4`).

Those that move are cut 2x2 on every target (1x1 in split screen). `n2o_walls_by_cpu` brings the
old way back for tests; `n2o_linux/tests/shoot_walls.c` compares the two. Old 3DS,
stereo, five seconds of each stage without the first (`HW_TOUR=360`), ms per frame:

| Stage | Tunnel | CPU before | CPU now | GPU before | GPU now | fps |
|---|---|---|---|---|---|---|
| 4 / 19 | wobbles | 14.4 / 13.7 | 7.9 / 7.2 | 5.6 / 5.6 | 5.8 / 5.8 | 60 |
| 7 / 22 | breathes | 12.3 / 11.3 | 7.8 / 6.9 | 5.6 / 5.4 | 5.8 / 5.7 | 60 |
| 10 / 25 | liquid floor | 13.0 / 12.7 | 7.0 / 6.7 | 5.5 / 5.9 | 5.8 / 6.3 | 60 |
| 11 / 26 | morphs | 13.5 / 15.0 | 9.2 / 10.9 | 5.1 / 5.6 | 5.4 / 5.9 | 60, 26 was 54 |
| 12 / 27 | swings | 13.4 / 13.7 | 8.7 / 9.2 | 6.4 / 6.1 | 6.4 / 6.4 | 60 |

Moved like this but with light as a layer, as on still walls, stage 26 stayed at 54 fps:
the layer cost more than the walls.

Tests: the curve passes through every ring; edges match between panels; hard
corners survive; the 1x1 setting reproduces the original mesh exactly.

### 5.7 Detailed enemies (owner, 2026-12-23)

The original insects have about 150 triangles. New models are made in Blender,
following the method proven on Turok's `hd-enemies` branch.

Every insect is modelled once in high detail and exported at 1,200, 600 and 300
triangles, plus up to 12,000 for Linux. **Which level is used when is a setting,
not part of the model**, so the sweet spot can be found on a console. Set after
the measurement below:

| | Near | Middle | Far |
|---|---|---|---|
| Old 3DS | 1,200 | 600 | 300 |
| New 3DS | 1,200 | 600 | 300 |
| Bosses on either, drawn at double size | 1,200 | 600 | 300 |
| Linux | 1,200, or 12,000 if the pilot shows a visible gain | 1,200 | 600 |

**Measured 2026-12-23** on the Old 3DS appliance (268 MHz, stereo at the baked-in
depth, 256 textures, 2x2 walls, HD insects for 5 models, the opening of stages 6
and 12, `HW_BENCH=1`). GPU ms for both eyes, CPU ms, and every chain ran at 60 fps
with a worst frame of 16.8 ms:

| Chain | Stage 6 GPU | CPU | Stage 12 GPU | CPU |
|---|---|---|---|---|
| original meshes | 7.9 | 13.4 | 7.4 | 15.1 |
| 600/300/original (default until then) | 7.9 | 13.0 | 7.5 | 15.0 |
| 1200/600/300 | 7.9 | 12.7 | 7.9 | 14.2 |
| 1200 always | 8.2 | 12.6 | 8.4 | 14.2 |

Detail costs next to nothing; the CPU is the limit, and it pays per draw. A
detailed insect needs fewer draws than an original one, so a chain that never
falls back to the original meshes is the cheapest for the CPU.

An insect is about 40 pixels wide on the 3DS screen, so 1,200 triangles would be
two or three pixels each.

- The chain is four numbers per class (levels, two size thresholds, most at the
  near level), written as `600/300/0:64/32x8,1200/600/300` (`n2o/look.h`; after
  the comma: bosses). A hardware build can set them (`HW_LOD`). `HW_BENCH=1`
  builds the experiment instead of the game: six chains over the same three
  scripted scenes, shuffled, in mono and stereo, also with flat walls. In under
  four minutes it logs each one's CPU, GPU and frame time with the error of the
  mean to `bench.txt`.
- Sizes are pixels on the screen. The first thresholds, 64 and 32 on the 3DS, are
  about six and thirteen rings ahead; the experiment may move them.
- The original models stay in the pack and behind an option, and are what the
  far distance falls back to if a detailed one is missing. Their one-pixel lines,
  camera-facing pictures and explosions are drawn for both: a detailed model
  brings its own antennae for near by, not the pictures.
- **Same silhouette, size, colours and markings**, so each insect is recognised
  at speed and hits look fair. Game rules never look at a model.
- Movement stays the original's: the few points it moves (leg and wing tips,
  shell edges) become handles that the new surface follows, blended smoothly, in
  the vertex shader. Nothing is moved per vertex on the CPU.
- The level is chosen by size on screen, with hysteresis so it does not flicker,
  and a cap on how many are near at once. Both eyes use the same level.
- Bosses are drawn at double size and get the near level.
- Their light is painted into the vertex colours, as in the original insects: lit by
  the game they turn dark red on the ceiling.
- The pilot (beetle, ant, black widow, mosquito) was approved by the owner on
  2026-12-23. It is the standard for the rest.
- All enemies, their poses and the four mushrooms are made: 51 models with 23 pictures
  (`tools/hd_models/bugs`). Not made: shots, eggs, crates, coins, ships, and the small
  insects of the panel and the menus. The owner has not seen the later ones yet.

### 5.8 New look, original look (owner, 2026-12-23)

Every change of artistic direction can be switched off by the player. The new
look is the default; nobody has to like it.

| Option | New (default) | Original |
|---|---|---|
| Textures | upscaled set | the disc's own pixels, unfiltered |
| Enemy models | detailed, §5.7 | the original meshes |
| Tunnel walls | rounded, §5.6 | the original flat panels |
| Motion | blended between steps | one picture per step |
| Title's logo | `art/logo.png` | the disc's; goes with the textures |
| **Look** | sets all four to new | sets all four to original; shows "custom" when mixed |

- With the original walls, things stand on the flat panel, not on the curve.
- They live on their own "Look" page under the port options, take effect without
  restarting (a short reload is fine), and are saved. Saves from before an option
  existed still load, with the new look.
- Each option works alone: any mix must draw correctly. The original textures use
  the same layout as the new ones, so models and tiles need no second set of
  coordinates.
- A missing set falls back to the other, and its row says so.
- Never an option: game rules, speed, hit tests. Both looks play the same game,
  so players with different looks can meet online.
- A new visual feature that changes the art ships with its row here.

### 5.9 Banner and icon in the HOME Menu (owner, 2026-12-24)

The logo of `art/logo.png` over the detailed red beetle, which crawls on the spot. `tools/banner/build.py` makes it, and
its top lists what a banner may be; the sibling ports found that out on consoles.

- The menu freezes on skinned models, so the body and the six legs are solid parts. Each leg turns at its hip so far that
  its foot goes as high and as fast as in the game: 32 units, once in 12 steps, in three groups.
- The beetle's painted light is baked into its texture and the menu's light is off.
- 245 KB of the 512 allowed. The checksum is in `tools/banner/made.sha256`.
- Its sound is "I want you to trip like I do", her voice alone from CD track 2 (owner, 2026-12-25): the one bar where the
  beat drops out, separated from the music with Demucs and faded out, 2.45 s. `tools/banner/sound.py` records how; the
  build does not run it.
- The finished files are committed in `banner/` (owner, 2026-12-25): the CIA takes `banner/banner.bnr` as it is, so
  building one needs no model, pycgfx or Demucs. Seen on the owner's New 3DS; the logo was lowered after that photo.

### 5.10 Updates (owner, 2026-12-24)

As in the sibling ports, with their library: one check a start, archive.org first (`n2o-3ds`), then GitHub
(`colbyshores/n2o-remastered`). The title shows a running line only when there is something newer; Y takes it. The core
knows only `plat_update` and `plat_update_do` (`platform.h`), and never waits for the network. The updater holds 1.1 MB of
the 12 MB main heap (a 1 MB socket arena and a 128 KB stack; a download up to 1.5 MB more) and the socket service, so it ends as soon as there is nothing to offer, before a level is loaded for
play and before a network game. Releasing: `docs/port/RELEASE.md`.

---

### 5.11 800px mode: one wide picture on the top screen (2026-12-28)

The 3DS can show one 800x240 picture across the top panel instead of the two eyes' 400x240. The port offers it as
a Port options switch, off at first, saved as `display.wide_800`; `plat_has_wide_mode()` hides the row where the
screen cannot do it — Linux, and the Old 2DS (`CFGU_GetSystemModel` says no; libctru's `gfx.h`: wide mode does not
work there, while the New 2DS XL takes it; a configuration service that does not answer says no).

- Wide only with the 3D slider all the way down; raising the slider is stereo again. The mode is chosen by the
  slider as the hand left it, never by the depth setting, so a depth of nothing cannot pin the panel in wide mode;
  the depth only scales the eye separation. The bottom two hundredths of the slider count as down, whatever the
  depth is; the separation still drops to nothing at or below two hundredths after the depth multiplies, as it
  always did. The renderer keeps one display
  mode — mono, stereo or wide — and changes it only after the wish has held three frames (the first mode after
  the start goes through at once), so a slider brushing the cutoff costs nothing.
- `gfxSetWide` and `gfxSet3D` write the same libctru mode variable, and libctru presents asynchronously: the mode
  is read when the next picture is swapped in, so every change waits for the GPU queue to empty and runs outside a
  Citro3D frame — the mode byte alone as much as a target rebuild. Only the wide boundary rebuilds the targets;
  mono and stereo share the 400x240 pair and just move the mode. Leaving wide with `gfxSetWide(false)` already
  lands in plain 2D — stereo then calls `gfxSet3D(true)`, mono needs nothing more; `gfxSet3D(false)` is never
  called while wide. Leaving the game puts the standard 2D mode back before Citro3D and the graphics end.
- Wide is one `C3D_RenderTargetCreate(240, 800, ...)` shown at `GFX_TOP, GFX_LEFT`; `gfxInit` already allocates 800
  rows per top framebuffer, so it costs no more memory than the two eye targets. The wide target is made before the
  mode is set and checked with `gfxIsWide()` — which confirms libctru's mode, not what a panel can do. If either
  fails the port logs it, puts the 400x240 pair back and does not try wide again until the option is touched.
- The picture keeps its 5:3 shape: projections and the 2D screen stay in logical 400x240 numbers (`rd_size()` says
  400x240 whatever the mode); only the viewport maps to physical pixels, stretched along the panel's long axis.
  A captured wide frame is 800x240.
- `rd_wide_mode(bool)` is the core's seam, like `rd_stereo_depth`: a no-op on Linux. `make HW=1 HW_WIDE=1` forces
  it for a console run, which can carry no settings file; a model that cannot do wide ignores it. Wide needs the
  slider down and nobody can move the appliance's from here, so an unattended wide run adds `HW_STEREO=2`, which
  forces the slider down; `HW_STEREO=1` forces it up, `0` reads the console's as a person's build does.
- **Measured once on the Old 3DS appliance (2026-12-28).** Old 3DS at 268 MHz, 256 texture tier, 256-only romfs,
  stages 12 to 30 (`HW_LEVEL=11 HW_TOUR=60`), default settings; the appliance's physical slider was up, so slider-down
  was harness-forced with `HW_STEREO=2`. Wide (`HW_WIDE=1 HW_STEREO=2`) logged `screen: model 0, 800px mode offered`
  and `render: display mode 800x240 (wide)`, held eyes 1 through the tour, `RESULT COMPLETE`, clean exit, linear
  minimum 28,065 KB. The mono control (`HW_WIDE=0 HW_STEREO=2`) logged `display mode 400x240 mono` on the same scenes,
  clean: frame mean 30.35 ms against 28.91 ms (+5%), GPU mean 5.16 ms against 3.21 ms (+61%, twice mono's pixels),
  CPU 15.83 ms against 16.38 ms, linear minimum 28,065 KB both, no dropped draws. The runs include level-load hitches:
  a first tour spot-check, not steady state, not a 60 fps claim, and there is no hardware wide-vs-stereo comparison.
  A physical slider-up run (`HW_WIDE=1 HW_STEREO=0`) logged `display mode 400x240 stereo` and exited clean, confirming
  wide waits for the slider down.
- **The picture itself is still emulator-judged only.** The emulator's window is not a judge of the wide picture — with
  the slider down our harness draws the window 400 columns wide — so judge from the captured 800x240 framebuffer,
  which matched the 400x240 5:3 control downsampled horizontally. The console returns logs only: the panel's crispness,
  5:3 and colour on the real panel, physical slider movement and runtime transitions, the fallback paths, Old 2DS
  hiding and New 3DS/New 2DS XL behaviour remain for a person to check.

### 5.12 2x AA: sideways supersampling through the display transfer (2026-12-28)

The PICA's display transfer can halve one axis of a framebuffer on the way to the panel, and the port uses it as free
2x supersampling along the top screen's sideways axis: the eye target is made 480 rows tall instead of 240 (480x800 in
800px mode), the viewport doubles along that axis, the projections and the 2D screen stay in logical 400x240 numbers,
and the transfer halves the picture back with `GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_X)`. A Port options row, off at
first, saved as `display.aa_2x`; `plat_has_aa_2x()` hides it where there is nothing to gain — Linux. Every
3DS-family model, the Old 2DS included, has the transfer: unlike the 800px mode it needs no particular panel, only
video memory for the oversized target. The technique is the banked pattern
`vault:30-architecture/patterns/3ds-hardware-aa-via-display-transfer-downscale.md`.

- The core's seam is `rd_aa_2x(bool)` (`render.h`), like `rd_wide_mode`: a no-op on Linux. The display wish carries
  the AA state with the mode, so it changes only after the wish has held three frames, as the mode does. The gfx
  mode byte moves only with a change of the look the panel ends in, counted after any fallback: entering wide calls `gfxSetWide(true)` once with its target, leaving
  wide calls `gfxSetWide(false)` and then `gfxSet3D(true)` for stereo, stereo to mono and the first mono call
  `gfxSet3D(false)`, mono to stereo and the first stereo `gfxSet3D(true)`, and a fallback that changes the look
  (wide failing to mono) moves it like any other change. An AA-only rebuild — the look unchanged — rebuilds the
  targets after the GPU queue empties and touches neither `gfxSetWide` nor `gfxSet3D`.
- The oversized target may not fit — video memory is small and shared. 2x AA doubles the target memory in every
  mode: the two-target pair — mono and stereo both allocate it — goes from 1.5 MB to 3 MB, and the wide target
  from 1.5 MB to 3 MB, so AA always costs 1.5 MB more; wide with AA draws four times the mono's pixels. When an allocation fails the port drops the partial targets, logs it, and makes the same picture
  again without AA (`aa_failed`: no retry storm); a fresh ask may try again. Wide with AA that cannot be had falls
  back to wide, then to mono, as before.
- The frame log carries it: `render: display mode 400x240 mono, 2x AA, video memory N KB free`. The ready line logs
  the free linear heap and video memory when the targets came up; the least free of both is sampled once a second
  with the stat line, from the same reads it prints — a free-list walk every frame would skew the timings a
  profile measures — so a sub-second dip between stat lines can be missed; after a run that started, once the
  shutdown has freed the targets, `memory: linear min N KB, final N KB; VRAM min N KB, final N KB` is logged
  after the `exit:` line and before `RESULT` where a hardware run prints one — in every build, not only a
  profile one, and never per frame. The stat line carries the current
  free video memory with the rest. `make HW=1 HW_AA=1` forces it for a console run, which can carry no settings
  file.
- The harness capture reads the raw oversized target and box-averages the pairs itself, so a captured frame is still
  400x240 (800x240 wide) and comparable with a non-AA frame pixel for pixel.
- **Checked in the emulator and on the Old 3DS appliance.** Mandarine presents the scaled transfer correctly: its window
  shows the same 400x240 picture as non-AA, and the captured frames match the non-AA control's geometry (mean difference
  under 1%) with hard edges measurably softer — the mean gradient at the control's hard edges falls from 87 to 71. Mono,
  stereo, wide, and wide with the slider up all logged their modes (`400x240 mono, 2x AA`, `400x240 stereo, 2x AA`,
  `800x240 (wide), 2x AA`) and exited clean; free video memory fell from 4644 KB to 3144 KB.

- **Measured on the Old 3DS appliance (2026-12-29).** Old 3DS at 268 MHz, 256 texture tier, 256-only romfs and no music,
  a clean hardware build (`HW=1`, `-O2 -ffp-contract=off -Werror`), all 30 stages (`HW_LEVEL=0 HW_TOUR=120`), one run per
  setting, the slider forced with `HW_STEREO=1` (up, stereo) or `HW_STEREO=2` (down, mono and wide). Every arm ended
  `RESULT COMPLETE` with a clean exit, 30 of 30 stages, no dropped draws, `sd: 0 writes while playing`, no target fallback
  and no out-of-video-memory error. Frame times are 1-second stat-window means; the 400 to 900 ms hitches are level-load
  hitches at each stage transition (29 to 30 a run, plus stage 1's start), identical in every arm and not AA-related, so
  the load seconds are left out of the 60 fps read; the hitch log prints at most 50 lines, so slip counts marked "+" are
  lower bounds.

  | arm | display | frame mean/min/max ms | worst ms | CPU mean | GPU mean/max ms | linear min/final KB | VRAM min/final KB |
  |---|---|---|---|---|---|---|---|
  | mono, no AA | 400x240 mono | 22.44 / 16.71 / 52.78 | 885.83 | 11.47 | 3.08 / 4.71 | 28061 / 29120 | 4644 / 6144 |
  | mono, 2x AA | 400x240 mono, 2x AA | 22.37 / 16.71 / 45.58 | 885.82 | 11.52 | 4.53 / 6.54 | 28061 / 29120 | 3144 / 6144 |
  | stereo, no AA | 400x240 stereo | 22.96 / 16.71 / 45.58 | 902.52 | 12.04 | 6.24 / 8.70 | 28061 / 29120 | 4644 / 6144 |
  | stereo, 2x AA | 400x240 stereo, 2x AA | 24.08 / 16.71 / 125.35 | 902.54 | 12.18 | 9.05 / 13.69 | 28061 / 29120 | 3144 / 6144 |
  | wide 800px, no AA | 800x240 wide | 25.52 / 16.71 / 143.25 | 902.56 | 11.68 | 4.99 / 7.10 | 28061 / 29120 | 4644 / 6144 |
  | wide 800px, 2x AA | 800x240 wide, 2x AA | 25.85 / 16.71 / 143.26 | 902.54 | 11.95 | 8.03 / 13.30 | 28061 / 29120 | 3144 / 6144 |
  | stereo, 2x AA, 800px option on (wide inactive, slider up) | 400x240 stereo, 2x AA | 24.20 / 16.71 / 125.35 | 902.55 | 12.18 | 9.05 / 13.52 | 28061 / 29120 | 3144 / 6144 |

  Steady frames run at 16.71 ms in every arm. Clean 16.71 ms stat seconds and single-vblank (33 ms) gameplay slips, with
  the level-load hitches counted apart: mono no AA 33 clean seconds and 0 slips; mono 2x AA 34 clean and 0 slips, so mono
  holds 60 fps with AA; stereo no AA 37 clean and 4 slips; stereo 2x AA 35 clean and 17+ slips; wide no AA 40 clean and
  2 slips; wide 2x AA 37 clean and 13+ slips; stereo 2x AA with the 800px option on 32 clean and 15+ slips. So AA costs
  about 1.5 to 3.0 ms of GPU a frame and 1.5 MB of video memory in every mode (4644 KB free to 3144 KB), linear memory
  unchanged; mono with AA still holds 60 fps with no missed vblank, while stereo and wide with AA show isolated single-vblank
  (33 ms) slips, more often than without AA and mostly in the heavy late stages, but no sustained frame drops; the renderer
  reports zero dropped draws. The 800px option left
  on but inactive in stereo (slider up) matches stereo AA in mode, GPU and video memory — the option does nothing until
  the slider is down. One run per setting; the panel's own look and the fallback paths are still for a person to judge.
  The option is kept, off by default, on every 3DS model.

### 5.13 The Old 2DS keeps its one backlight lit (issue #3, 2026-12-30)

The Old 2DS (`CFG_MODEL_2DS`) is one rigid wedge: its top and bottom sections sit on a single LCD panel with one
backlight, not two panels like the clamshells. The bottom-backlight battery saving - power the bottom backlight off
while the game is in front - shipped in v1.03 and was still present in v1.04; on this model it blanks the whole display
while the game and its sound keep running: the report "Black screen although still having sound" (issue #3).

- The port caches the single-panel status at boot from the same `CFGU_GetSystemModel` query the 800px mode already
  makes (`ask_model`), before the first backlight call.
- On the Old 2DS the bottom backlight is never powered off; lighting it uses `GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTTOM)`,
  whose bit drives the shared panel (the same call that worked in v1.04), so a suspend, sleep, failure screen or exit
  leaves the display lit. The clamshells - Old 3DS, New 3DS, New 2DS XL - keep powering only the bottom section on and
  off, exactly as before.
- A console whose configuration service does not answer is treated as single-panel too, so an unknown model keeps its
  display lit rather than risking a black screen; the 800px row stays hidden there, as before. The log tells a known
  Old 2DS ("one LCD panel") from an unknown model ("model unknown").
- Not yet run on a physical Old 2DS (none available; the shared appliance is an Old 3DS). The clamshell path is
  unchanged and the emulator keeps the screen lit as it always did.

## 6. Textures

### 6.1 Tiers

| | Old 3DS | New 3DS | Linux |
|---|---|---|---|
| Wall, ship, enemy, effect images | 256x256 | 512x512 | highest upscale kept |
| Format | ETC1, ETC1A4 with alpha | same | desktop format |
| Mips | full chain | full chain | full chain |

Everything is made **square**. That hides the odd original sizes behind
normalised coordinates, and it avoids a PICA fault that misreads the small mips
of non-square ETC1. The emulator does not show that fault.

### 6.2 Cost [measured]

With a full mip chain, one texture is 43 KB (ETC1) or 85 KB (ETC1A4) at 256, and
171 KB or 341 KB at 512.

| Set | 256 | 512 |
|---|---|---|
| 140 images of 32x30 and up | 8.8 MB | 35.2 MB |
| All 253 images | 17.1 MB | **68.5 MB** |
| 20 wall tiles | 0.8 MB | 3.3 MB |

**Decision D2 (settled):** the 113 smaller images, down to 4x4, go into shared
atlas pages of 256 or 512 instead of each getting a full texture. Upscaling a
16x16 icon to 512x512 adds memory, not detail.

### 6.3 Pipeline

Disc image, decode with the right palette, upscale once to a master, derive
every tier from it, build mips, encode, pack. It runs on the player's machine.

**The method is MDK's** (`../mdk-sdl/mdk_3ds/tools/build_hd_mod.py` and
`hd_pack_convert.py`), the only sibling that runs a GAN itself. Turok and
Forsaken convert packs made by others; they are our model for tiers only.

| Step | MDK's recipe **[sibling]** | N2O |
|---|---|---|
| Prepare | fill clear texels from neighbours, wrap-pad 8 texels | same; wrap only what tiles |
| Upscale | `realesrgan-ncnn-vulkan -n realesrgan-x4plus -s 4`, then 2x2 mean: **2x net** | see below |
| Alpha | from the source, bilinear, cut at 128 for surfaces, soft for 2D | same |
| Encode | `tex3ds -f etc1 or etc1a4 -q high -m gaussian -z none` | same |
| Choose | any alpha below 255 means ETC1A4 | same |

MDK starts from larger art. N2O's walls are 64x31 and most sprites 32 or 64
wide, so 256 is a 4x to 8x enlargement and 512 is 8x to 16x. **Decision D4
(settled; the upscaled set is the default, with the original one a switch away):** two GAN passes, resampled down to a 512 master, with 256 made from
that master. A contact sheet comparing one pass and two goes to the owner before
any pack is built.

The upscaler is not installed here; MDK's script downloads it (about 45 MB,
pinned hash). The GPU and `tex3ds` it needs are present **[measured]**.

Rules:

- Mip chains end at 8x8, the format's limit.
- One bake per (image, palette) pair. No sibling handles animated palettes; if
  N2O uses them, tint in the combiner or bake frames **[open]**.
- PS1 semi-transparency is a per-texel bit, present in 168 images. No sibling
  covers it. Work out how the game uses it before choosing alpha **[open]**.
- The 32x14 distant wall tiles become mips. If their separate palettes are a
  deliberate look, keep that look **[open]**.
- Settle image orientation with a probe texture; the siblings disagree on it.

### 6.4 Loading

- Tier is chosen by console model, once, at boot. Old 3DS never loads the 512
  tier: Turok measured heap fragmentation and failed reads doing so.
- One pack file per tier, read uncompressed in large blocks. Hundreds of small
  files cost seconds. Textures sit at the end of the file: about 3 MB before them
  stays in memory and each level reads its own textures.
- A level starts only when its textures are resident, so nothing pops in.
- The converted texture replaces the original in memory. Never hold both.

---

## 7. Audio

### 7.1 Threads on the 3DS

| Core 0 | Core 1 |
|---|---|
| simulation, rendering, input, network | **one** audio worker: music streaming and every effect voice |

One worker, because libctru permits a single application thread on core 1. A
second falls back to core 0 unnoticed; that has probably happened in t2k.

- `APT_SetAppCpuTimeLimit(30)`, then create the worker on core 1. If refused, it
  runs on core 0 and **says so in the log**. Raise the 30% only on evidence.
- The worker sets its own floating-point mode first, takes no locks the game
  holds during file reads, and does no slow SD logging.
- The game posts commands to a fixed ring (play, stop, volume, pan, pitch,
  music) and never calls the DSP itself.
- libctru's internal DSP thread stays on core 0. It is small and no sibling
  moves it.

### 7.2 Music

- 32 kHz DSP-ADPCM, encoded from the CD tracks with the siblings' encoder.
- **Mono** (decision D3, settled): one stream on one channel, 52 MB for all ten
  tracks. The CD's left and right are averaged before encoding, and loudness is
  checked against the original. The DSP has no stereo ADPCM format, so stereo
  would have meant keeping two streams in step, which no sibling has proven.
- Several seconds are queued ahead. Reads happen outside any lock. The decoder
  history is carried across buffers and loops.

### 7.3 Effects

DSP-ADPCM at each sample's own rate, loaded once at boot. One channel is kept
for music and the rest are voices, stealing the quietest. Pitch and pan use the
channel controls. Loops are encoded from the history they wrap to, so there is
no click.

Linux decodes the same files, so both targets sound the same.

---

## 8. Netplay

### 8.1 Model

**Host-authoritative state, not lockstep.** Lockstep needs bit-identical
results on ARM11 and x86-64. With float positions no sibling has proven
that, and one mismatch forks the match. Hidden values kept as integers narrow
the gap but do not close it.

- Two players, covering N2O's two-player mode. Each machine draws its own full
  screen.
- The host owns enemies, pickups, random rolls, damage and score. Each player's
  machine moves its own ship at once and the host confirms results.
- Remote objects are drawn slightly in the past, interpolated between updates.
- State goes unreliably at 20 to 30 updates per second. Events (spawn, death,
  hit, pickup, level) go reliably and in order.

As built (`n2o_core/src/net`, the calls are in `n2o_core/include/n2o/net.h`):

- The host plays the original's split-screen game with the client's controller as
  the second one, pages and all. Nothing in the rules knows of the network. The
  client shows the host's pages, so both choose ships, spend coins and pause on
  the same page.
- The client flies its ship with the game's own code. Each state says which of its
  inputs is in it; the ship is set to that and the later inputs are flown again.
  What differs is taken in over some steps; a crash is shown at once.
- The client's ship is ahead of what it sees by the round trip and the waiting
  time. Everything that moves evenly is therefore shown moved on by its own speed
  for that time. Without it, at 100 ms, three quarters of the objects were more
  than two segments from where the host had them; with it, almost none.
- Two exceptions to "interpolated only": that shift, and the client's own laser
  shots, which it draws itself. Its special weapons appear when the host has fired them.
- A dead player watches the other one. A player who leaves or is lost does not end
  the host's game. Without a word for 1.5 s the game waits; after 8 s he is gone.

### 8.2 Transport

- ENet over UDP on both targets, as Forsaken does. The same protocol serves
  3DS-3DS, PC-3DS and PC-PC, so cross play is not a separate mode.
- Explicit little-endian encoding of fixed-width fields. **No structs on the
  wire**: Forsaken lost bytes to compiler-dependent enum sizes.
- Packets stay under 1,200 bytes.
- A handshake compares protocol version, game data and rule options before play.
  Texture tier and region of the console do not matter. Version and data (one
  number over all levels and tables) must be equal; of the rules the host's count.
- ENet 1.3.18 is in `third_party/enet`, unmodified and pinned. The 3DS has its own
  socket layer for it, `n2o_3ds/src/net_3ds.c`, because the console has no `sendmsg`.
- The 3DS socket buffer is taken at session start and released after.

| Message | Way | How | Bytes |
|---|---|---|---|
| HELLO: version, data, rules, ship, buttons | to the host | reliable | 36 |
| WELCOME: version, data, rules, interval | to the client | reliable | 10 |
| REFUSE: reason, version | to the client | reliable | 4 |
| LEVEL: number, stage, bonus, difficulty, rules, ships | to the client | reliable | 14 |
| READY: the level is loaded | to the host | reliable | 2 |
| EVENTS: what happened, with its step | to the client | reliable | 7 + 14 each, at most 80 |
| BYE: reason | both | reliable | 2 |
| INPUT: the last 12 inputs, the newest state seen | to the host | 30 a second | 10 + 4 each, 58 |
| STATE: what differs from a state the client has | to the client | 30 a second | 17 + changes, at most 1,100 a part, 8 parts |
| announcement, not ENet | broadcast | once a second | 14 |

UDP ports: 27100 for the game, 27101 for announcements.

### 8.3 Finding a game

The host announces itself by UDP broadcast on the LAN; typing the address always
works too. **Broadcast from a 3DS has no precedent in the siblings**, whose code
accepts the option without doing anything, so P0 tests it. The code is written
and tested on 127.0.0.1; **no announcement has yet crossed a network.**

### 8.4 What can be tested

There is one console (owner, 2026-12-23), so:

| Pairing | How | What it proves |
|---|---|---|
| PC and 3DS | Linux build against the console, real Wi-Fi, each side hosting in turn | the 3DS network code, as host and as client, and cross play |
| 3DS and 3DS | the console against the 3DS build in Mandarine | both ends run the 3DS build; the emulator's network is the PC's |
| two consoles | not available | **stays unproven**, and the README says so until someone tries it |

Both ends speak one protocol and neither knows what the other is, so there is no
3DS-to-3DS code path that the first two rows skip. What is left untested is two
consoles' radios and timing together. Forsaken's cross play is recorded only
with an emulator as the 3DS, so even the first row is new ground.

### 8.5 What has been proven, 2026-12-24

Only on one PC, over 127.0.0.1. No datagram has gone to a network or a console.

- `n2o_core/tests/net/run.sh`, part of `tools/build_port.sh test`: the bytes of every
  message, rubbish from either side, and whole games by the computer's pilots through
  a level change and a bonus stage. Both ends agree on every object, score, life and
  kill whenever the game stands still. Also a lost life, game over and a rematch,
  either side leaving, a cut line, a third player, and different levels.
- [measured] there, with IP and UDP: 4 to 7 kB/s to the client, 3.2 kB/s to the host.
  At 5% loss, 100 ms round trip and 20 ms jitter a level finishes normally.
- Two headless Linux programs, and the 3DS build in Mandarine against the Linux
  build, as client and as host.

**Not proven:** Wi-Fi, broadcast, the 3DS's socket service and its cost per frame,
two consoles, and how it feels to a person.

---

## 9. Phases

Each phase ends in something that can be looked at or run.

| Phase | Work | Done when |
|---|---|---|
| **P0 Evidence** | USA disc (done); recompiled reference build passes the smoke test here; two 3DS probes | reference runs; probes answered **on a console**: the core-1 worker starts in a `.3dsx` and a CIA, broadcast works between the 3DS and a PC, in both directions |
| **P1 Skeleton** | trees, builds, asset reader, float and 3DS gates, tests | both targets boot to a cleared screen; every asset parses |
| **P2 Tube** | tube, models, camera fly-through, GPU lighting, stereo | a level can be flown on both; matched frames compare with the reference |
| **P3 Game** | recover and rewrite gameplay, function by function | a level is playable start to finish on Linux; differential tests pass |
| **P4 Textures** | upscale, tiers, atlases, packs | both tiers fit the measured budget on their console |
| **P5 Audio** | encoder, worker, voices | a full level with no underrun on an Old 3DS |
| **P6 Whole game** | front end, HUD, saves, all 30 tubes, split-screen on PC | the game can be finished on both |
| **P7 Netplay** | protocol, discovery, prediction | PC-3DS matches finish over real Wi-Fi with each side hosting, with loss injected; console against emulator finishes too (§8.4) |
| **P8 Ship** | performance, HOME and sleep, packaging | §5.5 met on hardware; clean HOME, lid and exit |

P4 and P5 depend only on P1 and can run alongside P3, the largest phase by far.

---

### 9.1 Known gaps, 2026-12-23

- On a console, five seconds of every stage have run, and fifteen of stages 12 to 30
  (§5.5). A screen with every object slot taken, an artificial worst case, took about
  52 ms in stereo before the later savings.
- The drawing was compared with the running original on 2026-12-24: the same objects at
  the same places in both, every kind of object, 93 moments of the bursts and their
  light on the wall, the moving tunnels, bonus stages, split screen, stars and pages
  (`build-assets/compare/gap-*.png`). What still differs:
  - In a network game each player sees his own paint; the other ship has the disc's.
  - Pages of the options have no pictures of loudspeakers and no big letters; the
    title does not show the last game's scores; there is no turning memory card.
  - Codes are gone on the owner's wish (2026-12-24). Saved games replace those for levels: `saved.c`, `save.c`,
    README. Those for cheats are switches on a page of the options (`options.c`), off by default and saved.
    The credits moved to the options, because the wheel of the main menu has eight places.
  - On the 3DS (one set of buttons, `plat_local_players`) the main menu has no games for two on one screen and
    holds Quit N2O, which leaves the options there (owner, 2026-12-24); its wheel spreads seven lines evenly. Two
    players on a 3DS play over the network.
  - The backdrop does not turn when a row of a page is chosen. The stars of a bonus award
    stand under the text of the page before the bonus stage, not beside the score.
  - The wings of light of a dead fly lean with the wall instead of with the angle of
    its place, by 10 degrees at most. The detailed dead beetle is darker below.
  - Tiles of bonus tube 21 have a few clear texels that are drawn as they were filled.
  - The colour rings that run out of the dial when a chain grows are drawn as rings, not
    from the picture with its 16 palettes.
- The Old 3DS has not run any of this yet, only the emulator. New each frame of play: two
  more passes for the walls; a message is one draw of up to 3,600 vertices for some two
  seconds, less in a split screen; the starfield is up to 792 vertices, the sky of a
  bonus stage 644; walls of tubes 13 and 19 use an alpha test. The dynamic buffers
  grew from 8,192 to 12,288 vertices. A page of the menus is up to 5,000 vertices.
- The New 3DS pack (512) has only run in the emulator.
- Network play has only run on one PC (§8.5).
- Kept from the original on purpose: the ants' 10,000 points are shown but not
  added, and a web award won with a special weapon loses its points.

---

## 10. Risks

| Risk | Response |
|---|---|
| Gameplay recovery is bigger than it looks | order by what a playable level needs; differential tests from the first function |
| Float changes how the game plays | one-unit tolerances, hit tests reviewed by hand, owner play test |
| Emulator hides hardware faults | texture sampling, timing, memory and Wi-Fi are accepted only on a console |
| Upscaling invents wrong detail | owner reviews a contact sheet before packs are built |
| Rights | `decomp/LICENSE` grants no licence, and converted assets and CIAs contain game data. Building for yourself is one thing; publishing needs the decomp author's permission, and packages with game data should not be distributed |

---

## 11. Decisions

Settled by the owner, 2026-12-23:

| | Decision |
|---|---|
| D1 | USA release at 60 Hz |
| D2 | small icons share atlas pages |
| D3 | mono music |
| D4 | two GAN passes for the small originals; contact sheet before packs |
| | float where it is seen, fixed point where it is not (§4.1) |
| | the four movies wait until after v1 |
| | Old 3DS: 30 fps minimum in stereo, 60 the aim (§5.5) |
| | tunnels subdivided at load; camera and objects follow one smooth curve (§5.6) |
| | netplay is proven PC to 3DS; two consoles are not available (§8.4) |

Nothing is waiting on the owner.
