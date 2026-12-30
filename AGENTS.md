# N2O Remixed — performance, determinism and platform contract

Revision: 2026-12-23. This file is the full rule text. Gates:

```
tools/perf/check.sh                   # everything below except the last two
python3 tools/perf/gates.py --list    # rule audit, including baselined debt
tools/verify_identical.sh BASE_REF    # proof that a refactor changed nothing
python3 tools/smoke/n2o_smoke.py      # boots the built game; needs your own disc
```

They need Python 3.11+, a C compiler, `objdump` and `nm`. The gates are text
screens over preprocessed C: a green run means "no new debt", never "the code
is correct" or "the tree is clean". `tools/perf/audit_docs.py` checks that the
files and symbols cited here exist and that the rule list matches the gates; it
cannot check that a sentence is true. If code and this file disagree, fix one
of them in the same change.

**Project policy and hardware facts are different.** Several rules below are
deliberate constraints for this project, not proof that the banned construct is
always slow.

**Two programs live here.** The *recompiled build* (`psxrecomp/` plus
`src/mods`) is what exists today; §1–§10 are about it. The *native port* to
Linux/Vulkan and 3DS/Citro3D is specified in `SPEC.md`, and §11 holds its rules.
Read `SPEC.md` before starting any port work.

The recompiled build targets x86-64 Linux and macOS; Windows is planned and untested. The game
is the US NTSC release, so per-frame plugin callbacks run once per guest vblank
and share a 16.7 ms budget with the recompiled game and the GPU. **Every
performance claim states the host CPU, OS, compiler, renderer, enabled mods and
options, and the scene it was measured on.**

---

## 1. What actually costs here

The plugins are small C files running inside a recompiled game. Costs come from:

1. **Guest memory accessors.** `psx_mod_read_word()` and its siblings are
   out-of-line calls that check the host-output scope, then go through the
   guest bus path with its record and watch checks before touching RAM. In a
   walker, read a word once into a local.
2. **Patched code leaving the compiled image.** `psx_mod_write_code_word()`
   marks a 4 KB page as executable RAM and bumps a global code generation that
   invalidates dispatch caches (`psxrecomp/runtime/src/overlay_loader.c`,
   `psxrecomp/runtime/src/dirty_ram_interp.c`). The cost has not been measured
   here; the mechanism is why W4 exists.
3. **Work per sample and per packet.** The audio taps see about 736 sample
   frames per vblank each; the `DrawOTag` hook walks the whole GPU packet list.
4. **Hooks.** A function-entry hook runs on every call of that guest function.

Floating-point arithmetic, float-to-int conversion and integer divide are all
done in hardware on x86-64. There are no rules about them for speed.

---

## 2. HOT PATH

A function is HOT PATH if it:

- runs at least 256 times per guest vblank, OR
- is in the top 15 of a captured profile (dormant: no capture exists), OR
- is annotated `/* @hotpath */`.

Anything a loop in a hot function calls is hot too; the gate follows those
calls, so splitting a loop into helpers hides nothing.

**The corpus comes from a profile, never from memory.**
`tools/perf/contracts/hotpath_corpus.json` is `"provisional": true`: a static
seed read off the source. To promote it, take a capture, describe it in
`capture_note`, set `provisional` to false and `captured` to the date, and
re-derive the list. A real capture goes stale after 45 days.

---

## 3. MUST rules (build-blocking)

All apply to `src/mods/*.c` unless stated.

### R1 — Never change the host floating-point environment

No flush-to-zero, denormals-are-zero, rounding-mode or FP exception changes, at
any temperature. Netplay requires the default environment on both peers
(`psxrecomp/runtime/src/host_fp_environment.c`), and the mode is shared with the
emulator, not private to a plugin.

### R2 — No new guest accessor call in hot-loop code

Existing calls are the walkers' real work and are baselined. A new one is a
finding: cache the value, or pin it with the reason it cannot be cached.

### R3 — No allocation or I/O in hot code

No `malloc` family, stdio, disc-file reads, option lookups or resource lookups.
Do that in the activation callback.

### W1 — Per-frame guest writes and overrides need a residency guard

N2O's executables reuse the same addresses. A vblank callback that writes guest
memory must check `psx_mod_game_started()` and the resident code words first, as
`n2o_resident()` does. A function override must pass `expected_words`.

### W2 — Patch code only over the stock instruction

Read the word and compare it before writing. A different disc revision or
another patch must be left alone.

### W3 — Instructions go through the code accessor

Use `psx_mod_write_code_word()`, never the data writers, so a restored save
state cannot leave the compiled instruction stale. Name instruction addresses
with `_INSN_` so this stays checkable.

### W4 — Do not rewrite a code word that already holds the value

Compare against the replacement before writing (see §1 item 2).

**Open debt (baselined):** `n2o_patch_insn` and `n2o_starting_lives_vblank`
check only for the stock word. When an option is left at stock (Lives 3,
firewall surf or cooldown "Stock", density or pickups "Stock"), the replacement
equals the stock word and is rewritten every vblank.

### N1 — Host-driven guest writes are inert in netplay

In a plugin that reads audio output, the headset or the render view, every
vblank, entry and filter hook that writes guest state or re-enters guest code
checks `psx_netplay_active()`. Host timing differs between peers.

### N2 — No host clock or randomness in a plugin

Guest writes are a function of guest state, the mod plan and verified
resources.

### M1 — Every mod feature is off by default

`default_enabled = false` in each manifest under `mods/preloaded`.

### M2 — Every manifest plugin id is registered in the source

A missing registration makes a switch that does nothing.

### M3 — Every entry and filter hook address is listed in `game.toml`

Add it to `mod_function_entry_funcs` and regenerate. An unlisted address gets
no hook in natively compiled code, with no error.

### B1 — Build flags are verified, not assumed

The plugins compile with `-O3 -DNDEBUG -ffp-contract=off` (Release, from
`psxrecomp/runtime/runtime.cmake`; link-time optimisation is off).
`-ffp-contract=off` keeps results bit-identical across netplay hosts. Banned:
`-ffast-math`, `-Ofast`, `-funsafe-math-optimizations`, `-ffinite-math-only`,
`-ffp-contract=fast`. With a configured `build-release/` the gate reads the
effective flags from `build-release/build.ninja`; without one it checks the
build files' text only and says so.

### B2 — Plugins compile with `-Wall -Wextra -Werror`

### H0 — The hot corpus names real functions

### E0 — Exemptions are well-formed and current

---

## 3b. Temperature-independent rule

### T2 — A loop that reads guest memory has a counted bound

The condition must include a `<` or `<=` limit, as `MAX_PACKETS` does. Guest
data can be anything, and a packet list that loops on itself would hang the
emulator.

---

## 4. SHOULD rules (review only, not gated)

### S1 — Watch for subnormals in decaying filters (review)

`n2o_reactive_follow()` decays into subnormal values during digital silence and
stays there, because R1 forbids flush-to-zero. Measured 2026-12-23 (Ryzen 9
5900HX, Linux, gcc 13.3, `-O3`, the function alone in a microbenchmark, 735
samples per call): 2.5–2.9 µs on a signal, 3.0–5.1 µs on silence, noisy. Not
worth a change on that CPU; other CPUs are unmeasured. If one shows a real
cost, snap the state to zero below a threshold in the code.

### S2 — Keep lookups inside the packet walk small (review)

`n2o_count_page()` and `n2o_last_count()` search linearly, bounded by
`MAX_PAGES` (32), once per textured polygon. Do not raise the bound without a
measurement.

---

## 5. Exemptions and baseline

Inline only, this grammar:

```
/* @perf-exempt <ID>[,<ID>...] — <reason>. measured <cost-or-n/a>. Verified <YYYY-MM-DD>. */
```

A pin covers findings of the rules it names on its last line and the 12 lines
after it, and expires 180 days after its date. It records a reviewed reason to
keep a site; it is not a TODO. Two standing exemptions live in
`tools/perf/gates.py` (`STANDING`): the string-bounded loop in
`n2o_guest_name_is` (T2) and the VR eye filter (N1).

**Baseline ≠ exemption.** `tools/perf/contracts/hot_findings_baseline.txt` is
the adoption-day debt. It only shrinks: new findings fail, and so do entries
that no longer occur. `--write-baseline` is a reviewer's decision, never a way
to get a build through.

---

## 6. What prior work established — do not reopen

| Work | Where | Do not undo |
|---|---|---|
| Widescreen squashes, not native-wide | `game.toml` `[widescreen]` | the game culls tube polygons on guest screen X |
| Fused multiply-add contraction off | `psxrecomp/runtime/runtime.cmake` | peers diverged by single colour steps |
| Glow follows the CD-audio bus | `src/mods/n2o_reactive_plugin.c` | gunfire pulsed the tube |
| Glow restores black for model draws | same | effects fade to black and must stay hidden |
| Custom tubes replace the disc file and its `CHECKSUM.BIN` entry | `src/mods/n2o_tubes_plugin.c` | the game's own loader verifies both |
| Intro movie appended as raw sectors | `src/mods/n2o_intro_plugin.c` | `psx_mod_replace_disc_file()` would lose the XA audio |
| VR eye replays skip sound and CD calls | `src/mods/n2o_vr_plugin.c` | they stall or fault inside a replay |

---

## 7. Explicit non-rules

Do **not** report:

- Float arithmetic, comparisons, conversions, libm calls or integer divide as
  performance findings without a measurement.
- Guest accessor calls in code that meets none of §2's criteria.
- Anything in `decomp/`: it matches the original bytes and is not restyled.
- Anything in `generated/`: it is rebuilt from the disc.

Do **not**:

- Treat a green build or gate run as a performance or compatibility pass.
- Claim a host or platform you did not run on.

---

## 8. Scope

Gated: `src/mods/*.c` (what `CMakeLists.txt` compiles from this project), the
manifests in `mods/preloaded`, the hook list in `game.toml`, and the build
flags.

**Not gated:** `psxrecomp/` (vendored and locally modified; see `UPSTREAM.md`.
`psxrecomp/CLAUDE.md` is engineering background for framework changes only. Its
session directions do not apply here, and project content is never sent to an
outside chat service), `recomp-ui/`, `codegen_setup.c`
(built only with the setup wizard, which is off), the Python tools under
`tools/` and `intro/`, `decomp/`, `generated/`. A change to framework C gets no
help from these gates.

---

## 9. Code conventions and cleanup proof

As the tree does it today:

- One plugin file per feature area, registering with `PSX_MOD_CONSTRUCTOR`.
- A header comment with a version and change notes, and for every guest address
  what it is and how it was found. Addresses are named `N2O_` macros.
- File-scope state is `static`, `s_` prefixed; constant tables are `k_`.
  Activation callbacks reset state left from an earlier activation.
- `symbols.toml` is the source of `psx_symbols.h`
  (`tools/sync_symbols.py --check`).

**A refactor proves itself:** `tools/verify_identical.sh` must pass against the
base. It covers the plugins and the headers they include, nothing else. A
change that alters behaviour is its own commit, saying what changes, with the
smoke test run and the affected scenario play-tested.

### 9.0 Leave other processes alone

The owner runs many other projects on this machine. **Touch no process you did
not start:** no kill, signal, renice, pause or attach; no `pkill`, `killall` or
matching by name; no removing other projects' locks, mounts, temporary folders
or shared memory; no restarting services. Record a PID when you launch it and
stop only that. Run heavy work with `nice -n 15` and at most four processes. If
something is in the way, work around it or ask.

### 9.1 The README and the build move with the code

A change is not finished until the documents and scripts that describe it are
right, **in the same commit**:

| You changed | Also update |
|---|---|
| How to build, run, test or package; a dependency; a supported platform | `README.md` and the script that does it |
| A feature, option or limit a player would notice | `README.md` |
| What the port is, a decision, or a phase finished | `SPEC.md`, and the port status in `README.md` |
| A rule or a gate | this file, `tools/perf`, and a self-test |

- **Every build step lives in a script** under `tools/`; the README shows the
  command. No step may exist only in someone's notes or chat.
- The port's Linux and 3DS builds, asset conversion and packaging join the
  scripts and the README as each one starts to work, not at the end. Never
  document a command that does not work yet as if it did.
- Run a command as written before putting it in the README.
- `tools/build_port.sh` is the port's only entry point. A new step, tool or
  dependency goes in as a command there, in its `doctor` list, and in the
  README's table. No path to a sibling project without a setting to change it.
- What a converted asset depends on belongs in `assets_key` in that script, so a
  change rebuilds it.
- `tools/build.sh` runs `tools/perf/check.sh --quick` first and stops if it
  fails. `N2O_SKIP_CHECKS=1` is for diagnosing a broken check, not for shipping.
- `tools/perf/audit_docs.py` fails when `README.md` or this file cites a path
  that does not exist. It cannot tell that a description is out of date; that is
  on you.

---

## 10. Platform requirements

Review and play testing enforce these; the gates cover only what is noted.

### P1 — Stock by default (review)

With every mod off the game plays like the original. Constructors only
register; nothing touches guest state until the plan activates it (M1).

### P2 — Guest patching (review)

W1–W3 cover vblank writers, code patches and overrides. Entry and filter hooks
carry no residency guard of their own: a hook on an address that another
executable also occupies must check what is resident.

### P3 — Netplay determinism (review)

Both peers run their own mod selection inside the shared simulation and compare
plan fingerprints before starting. The host profile records in
`src/mods/n2o_netplay_plugin.c` state what was tested: change the record and
bump its revision whenever the claim changes. Widen to another architecture or
backend only with a new, tested profile.

### P4 — Threads and callbacks (review)

Plugins hold no locks: audio taps are called from SPU rendering, which the
emulation loop drives, the same thread as the hooks. A callback on any other
thread (a host overlay runs on the render thread when that is on) must not
touch guest state or share unsynchronised plugin state. Keep
`psx_mod_register_command()` handlers read-only.

### P5 — Disc data and licences (review)

Never commit disc images, BIOS dumps, `generated/`, or anything derived from a
disc, including tube projects. `decomp/` has its own licence and `psxrecomp/`
is noncommercial; keep every LICENSE file. The one exception, by the owner's
decision of 2026-12-24: the README's screenshots in `docs/screenshots`, a few
frames at most 1920x1080 and JPEG, never textures, models or sounds on their own; and,
of 2026-12-25, the HOME Menu banner in `banner/` with its 2.45-second sound.

### P6 — Evidence for changes (review)

| Changed | Required evidence |
|---|---|
| Plugin refactor | `tools/verify_identical.sh` result |
| Plugin behaviour | gates, smoke test, play test with the mod on and off |
| Guest patch | the stock words, and behaviour with the option at stock and at its limits |
| Anything netplay-visible | two peers, matching digests, updated host profile record |
| Build flags or framework | clean build, smoke test, compiler version |
| Performance | before and after on the same host and scene, as in the preamble |

The smoke test runs with every mod off, so it says nothing about a mod. Its
fingerprints report "same" or "DIFFERENT"; explain a difference. If you could
not run something, say so.

---

## 11. The native port

`SPEC.md` decides what is built; this section is how. The port trees are
`n2o_core`, `n2o_linux` and `n2o_3ds`, built by `tools/build_port.sh`. The core
talks to a target only through `n2o_core/include/n2o`. **Only F1 is gated
today.** Everything else here is review until phase P1 adds its gates.

### F1 — The port never uses `double`

No `double`, no unsuffixed literals (`1.5f`, not `1.5`), no double-precision
library calls (`sqrtf`, not `sqrt`).

### F2 — Float where it is seen, fixed point where it is not (review)

The aim is the smoothest motion the ARM11 can give. Anything that reaches the
screen is `float`: positions, angles, scales, fades, camera. Values never drawn,
such as hit windows, thresholds and timing, may stay fixed point or integer when
that is no slower. Convert at one boundary per object per step; never bounce a
value between formats. Full table: `SPEC.md` §4.1.

### G1 — Vertex shader outputs are written whole, exactly once

Every lane of every declared output, used or not, on every path. Otherwise a real
3DS hangs on the first draw while the emulator shows a perfect picture. Compute
in a temporary register and end with one `mov`. This cost our first hardware run.

### G2 — Switch shader binaries with care after a geometry shader (review)

Once a geometry shader has run, the next program without one must come from the
same shader binary and start a new command list. Otherwise a real 3DS hangs; the
emulator shows nothing. Shown on a console; why is unknown. The game uses no
geometry shader.

### 11.1 Facts to know before starting

- **The disc is `disc/n2o.cue`**, the USA release (SLUS-00637), made by
  `psxrecomp/tools/prepare_disc.py`. It is never committed. A European disc
  boots `SLES_008.09` and holds different code at the same addresses: check
  hashes before trusting any address.
- Only 33.2% of the gameplay code bytes are in `decomp/`. The main loop, enemy
  spawner, firewall and model drawing are not.
- The original updates once per vblank and doubles its step after a late frame.
  The port never doubles a step; it runs single steps and interpolates.
- `psxrecomp/` is not linked into the port.

### 11.2 3DS rules

The Old 3DS is the performance target: ARM11 at 268 MHz, 16 KB instruction and
data caches, no L2. A New 3DS run is not an Old 3DS pass. State the console,
clock, stereo setting and scene with every number.

- **Two cores.** Game, rendering, input and network on core 0. One audio worker
  on core 1 for music and effects; libctru allows a single thread there. If the
  worker lands anywhere else, log it.
- Every thread that uses floats sets flush-to-zero and default-NaN at entry.
- No transcendental library calls, float-to-int conversions or integer division
  by a runtime value in hot loops. The CPU has no integer divide instruction.
  `sqrtf` is a hardware instruction and is fine.
- Build with `-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -O2
  -fno-math-errno`. The flags banned by B1 are banned here too.
- Transform and lighting run in the vertex shader. No per-vertex CPU work except
  the dynamic effects buffer and the light on lit panels of moving walls.
- Size the command buffer for both eyes. Overflow is a silent panic.
- The CPU builds a frame while the GPU draws the last one. Anything the GPU reads
  and the CPU rewrites every frame needs two copies; wait for the GPU only before
  recording commands. This took stereo from 30 to 60 fps.
- Models drawn over the picture share the world's depth buffer: give them a near
  plane just in front of them, or a close wall covers them.
- Textures are square ETC1 or ETC1A4 with mips down to 8x8; 256 on Old 3DS, 512
  on New. Non-square ETC1 mips are misread by the hardware, not the emulator.
- Stereo is off-axis, converged near the ship, flat for HUD, off at slider zero.
- Allocate linear memory before the audio worker starts, or under one lock:
  `linearAlloc` has none. Flush the cache after CPU writes the hardware reads.
- Music lies beside the pack folders on the 3DS (`romfs:/music`), in them on Linux. Ask
  `au_music_bytes`, never `plat_file_size`: a wrong length ended every track after ten
  seconds on the console and nowhere else. A build for a person has all ten tracks.
- Flat art with small letters is not for ETC1A4: two colours for 4x4 pixels. The logo and the button signs are RGBA8 at
  the size they are drawn, without mips. A wide picture in a square texture gets blurred along one side.
- The HOME Menu's banner: rigid parts only, never a skin; rules at the top of `tools/banner/build.py`. The banner holds the
  disc's beetle; it and its sound are committed in `banner/` by the owner's exception (P5). Remake them with `tools/build_port.sh banner`.
- Release: `docs/port/RELEASE.md`. **Never upload a `.cia` or `.3dsx` anywhere public unless the owner says so for that
  release**: they hold the disc's art and music. The version is `n2o_3ds/VERSION` and nothing else.
- No blocking SD access in the frame loop. Check HOME, lid and exit paths.
- **Nothing writes to the SD card in play** in a person's build: 1.00-1.03 shipped a per-second log line whose
  buffer wrote itself out inside a frame, a 100 ms stall about every 110 s. `tools/build_port.sh sdcheck` counts every
  SD write in 150 s of play (the program wraps the card's write function) and fails on one; `cia` runs it, and
  `sdcheck bait` proves it still catches that bug. A CIA for a person is built with `cia`, never `make cia` alone.
- The bottom backlight is off while the game is in front. Open `gsp::Lcd` for one command and close it; a session
  held across HOME or sleep deadlocks the console (`../mdk-sdl`). Light it on suspend, sleep and every exit. The Old 2DS
  shares one LCD panel, so powering the bottom off blanks the whole display (issue #3): there the backlight stays lit
  while playing and lighting the bottom section lights the whole panel.

**Anything that changes the art gets an option** to go back to the original look
(`SPEC.md` §5.8), saved, working in any mix with the others. New is the default.

### 11.3 Netplay rules

Host-authoritative state over ENet, never lockstep: float results are not proven
identical across ARM11 and x86-64. Fields are encoded one by one in
little-endian; structs never go on the wire. Any change of what is sent raises
`N2O_NET_PROTOCOL`; `n2o_core/tests/net/test_wire.c` holds the bytes. Tests bind
127.0.0.1 only. `third_party/enet`, `third_party/pycgfx` and
`third_party/3ds-updater` are never edited.

There is one console. Prove netplay between the Linux build and the 3DS, each
side hosting in turn. **Never claim 3DS-to-3DS was tested on hardware**; console
against emulator is the closest we get (`SPEC.md` §8.4).

### 11.4 Testing on 3DS

- **The emulator is Mandarine**, `../mandarine.AppImage` (r1.2.1; r1.3.0 is
  recorded as crashing). Model the runner on
  `../mdk-sdl/mdk_3ds/tools/emurun.sh`.
- **Never use the operator's display, `:1`, or inherit `$DISPLAY`.** Many
  display numbers are in use: search upward from `:640` for a free one, start a
  private Xvfb there, and give the emulator its own config and data folders.
  Kill only the processes you started, never by name: other agents share this
  machine.
- The emulator does not prove speed, memory headroom, texture sampling or
  Wi-Fi. Those are accepted only from a console.
- **The hardware appliance is a shared Old 3DS.** Use it only when the owner has
  said it is available for this project, and one run at a time. Procedure:
  `vault:20-runbooks/3ds-autonomous-hardware-profiling-loop.md`. Never kill or
  interrupt another project's run or its queue.
- Build for it with `tools/build_port.sh hw`. It cannot receive a settings file,
  so settings are baked in. It returns only `.log` and `.txt` files from under
  `/3ds/`, never images. It cannot move the 3D slider: `HW_STEREO=1` forces it up, `2` forces it down, `0` reads
  the console's. `HW_WIDE=0|1` forces the 800px mode and `HW_AA=0|1` forces 2x AA there, whatever the saved
  options say.
- `n2o_3ds/tools/hwrun.sh FILE.3dsx --id BUILD` pushes a build, waits, and fetches
  the result. It refuses builds that cannot end by themselves, and any console
  but the appliance.
- After the GPU has hung, a program cannot leave normally: it waits for the GPU
  for ever and the loader never returns. Close the result files, then
  `svcBreak(USERBREAK_PANIC)`.
- If a run gives no result, look before you reboot: the console's debugger
  (ports 4000 to 4002, `gdb-multiarch`, attach to `3dsx_app`, then detach) shows
  where every thread waits. Never read GPU registers while the GPU hangs.
- A result counts only if its last line is `RESULT COMPLETE` with the build id you
  pushed. The program ends by returning from `main` after
  `n2o_hw_return_to_stub()`; an application jump hangs the console.

### 11.5 Shared knowledge

Search the Obsidian vault before designing or debugging, starting with
`vault:30-architecture/patterns`. Calls sometimes fail; retry a few times. Bank any
finding another port could use, following the vault's own rules file. Never put
game data or keys in it. Project notes live in `vault:10-projects/n2o`.

| Need | Sibling to read |
|---|---|
| GAN upscale and ETC1 packs, core-1 music worker, frame blending | `../mdk-sdl` |
| 256/512 tiers, effect voices, right-eye command reuse | `../turok` |
| ENet on 3DS, wire-layout tests | `../forsaken` |
| Vulkan backend, tube shaders, stereo setup | `../t2k` |

They are designs to re-express in C, not code to paste.

---

## 12. References and changes

- Mod API contracts: `psxrecomp/runtime/include/mod_plugins.h`.
- Netplay: `psxrecomp/docs/NETPLAY.md`.
- Project layout and supported disc: `README.md`.

### Changes

- 2026-12-23: native port added (§11) with `SPEC.md`; float-only gate F1.
- 2026-12-23: contract and gates introduced. Hot corpus is a provisional static
  seed. Baseline: 11 findings (9 R2 in the packet and enemy-table walkers, 2 W4
  in the gameplay plugin).
