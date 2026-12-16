# N2O Remixed

A native PC port of **N2O: Nitrous Oxide** (PlayStation, 1998) with mods,
custom tubes, a tube editor and online play. Free, unofficial and
non-commercial: you need your own copy of the original game, and this project
is not affiliated with the game's publishers or developers.

It is a static recompilation built on
[psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp): the game's own
code is translated to C on your machine, from your disc, and compiled into a
native program. No game code or data is in this repository and none is ever
distributed. Release builds are not offered for the same reason: you build it
yourself from your own disc.

## Features

All mods are off by default; with nothing enabled the game plays exactly like
the original.

- **Launcher** (PySide6): one window for every option below, then Play.
- **Widescreen**: 16:9, 21:9 or adaptive, HUD kept in place.
- **Cheats**: the game's own password cheats as switches (infinite lives,
  weapons and firewalls, all levels, bonus levels, Speedcore and more).
- **Gameplay**: starting lives 1-9, invincibility, more special-weapon ammo,
  firewall tuning, denser enemy waves, more bonus pickups.
- **Audio-reactive tubes**: tube walls pulse or glow with the music's bass.
- **Your own music**: point it at a folder of audio files to replace or mix
  with the CD soundtrack; loudness is matched to the original.
- **Custom tubes**: reshape every tube from your disc (straight, twisty,
  narrow, wide), or generate all 30 levels and their enemy mixes from a seed
  number with a colour theme and an intensity. Two players with the same seed
  get the same tubes.
- **Tube editor**: the 15 tubes and 15 bonus tracks with a flying 3D preview,
  draggable cross-sections, path tools, colour themes, wall textures from any
  image, panel painting and per-tube enemy mixes (enemies listed by name).
- **Online play**: N2O's 2-player split-screen mode over the internet or a
  LAN (Direct IP, rollback netcode). Both players need the same build and the
  same disc; mods are compared before the match starts.
- **Sharper 3D**: optional sub-pixel geometry and perspective-correct textures.

## What you need

- Your own N2O disc image (USA, SLUS-00637) as a `.cue` + `.bin` dump. Other
  versions are not supported (see Supported disc below).
- **macOS** (tested on an Intel Mac): the Xcode command line tools, CMake,
  Ninja and Python 3.11 or newer.
- **Linux** (tested on Ubuntu, x86-64): gcc or clang, CMake, Ninja, Python
  3.11 or newer, and the usual SDL desktop development packages (X11 or
  Wayland, ALSA or PulseAudio/PipeWire headers).
- **Windows**: planned. psxrecomp supports it, but this project has not been
  built and tested there yet.
- For the launcher and tube editor: PySide6. For your own music: ffmpeg.

## Build

```bash
git clone https://github.com/dcmpbass/n2o_remix.git
cd n2o_remix
N2O_DISC=/path/to/your/n2o.cue tools/build.sh
```

This builds the recompiler, translates the game from your disc and compiles
it into `build-release/`. It takes a while the first time. `N2O_JOBS=2` uses
fewer CPU cores (the default is 6).

Then set up the launcher:

```bash
python3.11 -m venv tools/launcher/venv
tools/launcher/venv/bin/pip install PySide6-Essentials
tools/launcher/venv/bin/python tools/launcher/n2o_launcher.py
```

The launcher asks for your disc image if it cannot find it, and the Play
button starts the game. The tube editor runs the same way:
`tools/launcher/venv/bin/python tools/tube_editor/n2o_tube_editor.py`.

To check a build, run the smoke test: it boots a copy of the build with
every mod off, plays into the first tube and fails on a crash or freeze. It
needs only Python 3.11+, and `--disc` is only needed if you have not picked
your disc in the launcher yet.

```bash
python3 tools/smoke/n2o_smoke.py --disc /path/to/your/n2o.cue
```

## Online play

In the launcher's Netplay box, one player hosts (player 1, listens on a UDP
port; forward it on your router for internet play) and the other joins with
the host's address. "Use my mods in the match" shows a match code both
players can compare; your own music and the reactive glow stay off online
because they follow each machine's audio.

## Supported disc

Only this version is supported; the launcher checks your disc and refuses anything else.

| Version | Serial | Data track SHA-1 | Boot EXE (SLUS_006.37) SHA-256 |
|---|---|---|---|
| USA | SLUS-00637 | `1dd9709b0c2cd1fd106e1ae6dc3615c56958853e` | `8291584bf5bce97fefd3ce858150ead2ce05f7fe8f8d17f4ef49ab23dc33bb4c` |

## Matched decompilation

`decomp/` holds the game functions that have been decompiled to C which compiles back to
the original bytes: 1,034 functions so far, grouped by executable section (`boot.c`,
`ovl_n2o.c`, `ovl_new.c`) and marked with their original addresses. Many still have
address-based names (`func_8001309C`); better names and cleaner versions replace them over time.

- Each function is built on its own: define `N2O_FUNCTION` to its address (for example
  `-DN2O_FUNCTION=0x80012F9C`) with `board_context.h`. The files are not meant to compile
  as one unit.
- One overlay pointer table (`code_pointer_table_8008C498`) is declared, not included; it
  comes from your own disc.
- The remix build does not use these sources: it still recompiles the whole game from your
  disc. They are here for reference and preservation.
- License: the files in `decomp/` are provided for interoperability and preservation only.
  No license is granted beyond that, and the MIT grant elsewhere in this repository does not
  apply to them. See [decomp/LICENSE](decomp/LICENSE).
- A function map (names and address ranges for all 1,367 functions, by executable section, as CSV
  and Ghidra symbol files) is in [decomp/names](decomp/names/README.md).

## Progress

The game is also being decompiled into matching C; the matched functions are in
`decomp/` (see above). 40.33% of code bytes matched (1,033 of 1,367 functions) as of
December 3, 2026. See [PROGRESS.md](PROGRESS.md). This port does not depend on it: the
recompiler translates the whole game from your disc.

## Legal

- You must own the original game. Never commit or share disc images, BIOS
  dumps, or the generated `generated/` folder (it is derived from the game's
  code); `.gitignore` keeps them out.
- The project runs on the bundled open-source OpenBIOS, not a retail BIOS.
- Tube editor projects (`.n2otubes`) contain level data from your disc: keep
  them to yourself.
- Licenses: see [LICENSE](LICENSE). Our own code is MIT; the psxrecomp engine
  is PolyForm Noncommercial, so the project as a whole may not be sold; `decomp/`
  has its own terms (interoperability and preservation only).

## Credits

- [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp),
  [recomp-net](https://github.com/RetroPortingToolKit/recomp-net),
  [rbengine](https://github.com/RetroPortingToolKit/rbengine) and
  [recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui) by
  RetroPortingToolKit and contributors: the engine, netcode and UI this port is
  built on. [UPSTREAM.md](UPSTREAM.md) lists the exact versions included.
- The original N2O project scaffold came from psxrecomp's new-project tool.
- N2O: Nitrous Oxide was developed by Gremlin Interactive and published by
  Fox Interactive in 1998. All rights to the game belong to their owners.
