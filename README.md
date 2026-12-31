# N2O: Nitrous Oxide, remastered

**N2O: Nitrous Oxide** (PlayStation, 1998) rebuilt as a native C port for the **Nintendo 3DS** and **Linux**. Free,
unofficial and non-commercial: you need your own copy of the original game, and this project is not affiliated with the
game's publishers or developers. No game code or data is in this repository; you build it yourself from your own disc.

**What it is for:** the whole game, playing as the original did, but as smooth and as good-looking as each machine allows,
with the original look one switch away.

- **3DS first.** 60 frames a second with stereo 3D, transform and lighting on the GPU, music on the second core and sound
  effects on the DSP. The Old 3DS is the performance target.
- **The PlayStation's wobble gone.** Everything on screen is floating point, the game runs fixed steps and draws between
  them, and the GPU textures in perspective.
- **New art from the old.** Textures upscaled with a GAN, with full mipmap chains; every insect rebuilt in detail, about
  ten times the triangles on the 3DS, with levels of detail. Each change can be switched back to the original.
- **Two players over the network**, 3DS and PC in any mix.
- **Built from one script.** `tools/build_port.sh` turns your disc into a CIA for the 3DS or a Linux program, and checks
  that a 3DS build never writes to the SD card while you play.

**Where it stands:** version 1.07. The whole game is there: menus, all 30 tunnels, bonus stages, enemies, scoring, sound,
saves, cheats and netplay. The owner plays it on a New 3DS, installed as a CIA; on an Old 3DS it has flown every stage by
itself at close to 60 frames a second in stereo, but nobody has played it there. The original's movies are left out.
[SPEC.md](SPEC.md) describes the port in full.

## Screenshots

Drawn by the Linux build at 1920x1080. Each comparison is the same moment twice: on the left
every look option set to the original (the disc's own models and textures, still drawn by this
renderer, so not what a PlayStation shows), on the right the new look.

![In game, tube 6](docs/screenshots/in-game.jpg)

The detailed insects, about ten times the triangles of the originals on the 3DS:

![Ladybug, original and remastered](docs/screenshots/ladybug.jpg)

![Eight insects, original and remastered](docs/screenshots/insects.jpg)

In play:

![Tube 6, an insect up close](docs/screenshots/compare-tube6-insect.jpg)

![Tube 6, a firefight](docs/screenshots/compare-tube6-firefight.jpg)

![Tube 2](docs/screenshots/compare-tube2.jpg)

The screenshots show the game's art and are not under this project's licence (see Legal).

## Building the 3DS and Linux port

The port does not use the recompiler described further down.

Everything is built by one script. Start with `doctor`, which lists what is
installed and which step needs it:

```bash
tools/build_port.sh doctor
N2O_DISC=/path/to/your/n2o.cue tools/build_port.sh disc   # once: checks your disc, makes disc/n2o.cue
tools/build_port.sh assets                                # the detailed models, then build-assets/ (slow the first time)
tools/build_port.sh linux
build-linux/n2o
tools/build_port.sh cia                                   # build-3ds/n2o.cia with everything in it, for FBI
```

| Step | Makes | Needs |
|---|---|---|
| `disc` | `disc/n2o.cue` | your USA disc |
| `assets` | `build-assets/`: textures, models, sound, music | Python with numpy, Pillow, capstone and scipy; ffmpeg; devkitPro for the 3DS files; a Vulkan GPU, or `N2O_ART=plain` |
| `models` | `build-assets/hd/`: the detailed enemies, from your disc and the scripts in `tools/hd_models`. All enemies, mushrooms and the last boss; about ten minutes. `assets` runs it by itself when the scripts or the disc changed | Python with numpy, scipy and Pillow |
| `linux` | `build-linux/n2o` | Vulkan 1.3, SDL3, `glslangValidator` |
| `3ds` | `build-3ds/n2o.3dsx` | devkitPro with devkitARM, libctru, citro3d, 3ds-curl and 3ds-mbedtls; Python with numpy and Pillow |
| `play` | `build-3ds-play/n2o.3dsx`, for an Old 3DS: only its textures, so half the size to send | the same as `3ds` |
| `banner` | remakes [banner/](banner/README.md), the moving picture and sound of the HOME Menu, which is committed; only needed after changing it | the red beetle of `models`, which it makes if missing; downloads Python packages of fixed versions and `bannertool` once |
| `cia` | `build-3ds/n2o.cia`, to install, with icon and the committed banner; then `sdcheck` | the same as `3ds`, and curl and unzip: it downloads `makerom` 0.18.4 and `bannertool` 1.2.2 once, checked by their hashes (or set `MAKEROM` and `BANNERTOOL`) |
| `sdcheck` | nothing: runs the 3DS build in Mandarine as a person's build, flying by itself for 150 s, and fails if it writes to the SD card once while playing (each write was a stall on a console, in 1.00-1.03). `sdcheck bait` builds that old bug back in and passes only if the check catches it | Mandarine (`MANDARINE`); without it `cia` says the check did not run |
| `hw` | `build-3ds-hw/n2o.3dsx`, which plays by itself for `HW_SECONDS`, writes `sdmc:/3ds/n2o/n2o.log` and quits: for measuring on a console. `HW_BENCH=1` compares how detailed the enemies may be and writes `sdmc:/3ds/n2o/bench.txt`, in under four minutes. `HW_LEVEL=0 HW_TOUR=360` flies through all 30 stages by itself; `HW_NET=2 HW_NET_ADDRESS=...` joins a network game there, `HW_NET=1` hosts one; `HW_WIDE=1` forces the 800px mode there, whatever the saved option says; `HW_AA=1` forces 2x AA likewise; `HW_STEREO=2` forces the 3D slider down (wide needs it), `1` forces it up (stereo), `0` reads the console's | the same as `3ds` |
| `test` | nothing: runs the tests; those of the network stay on 127.0.0.1 | SDL3, Vulkan and its validation layer |
| `test-game` | nothing: compares the game rules with the original code | your disc; slow the first time |
| `emulator` | nothing: runs the 3DS build off screen | Mandarine (set `MANDARINE`), Xvfb |
| `all` | checks, disc, the detailed models, assets, tests, Linux and 3DS builds, banner and CIA | all of the above except the emulator |

`assets` only redoes what is out of date: when the disc, the converter, a detailed enemy model or
a setting changes. A pack is replaced only once the new one is finished and checked. `N2O_JOBS`
sets the number of parallel jobs (default 4).

**Art.** Each pack holds two sets of textures: the new look, upscaled with Real-ESRGAN, and the
original look, the disc's own pixels. The upscaling needs a Vulkan GPU, downloads the upscaler
once (about 45 MB, checked against a fixed hash) and takes long the first time: a little over two
hours on a busy computer. Its results are kept in `build-assets/`, so doing all three packs again
took 12 minutes there, and nothing when nothing changed. Images whose lettering it damages are only
enlarged. Without such a GPU, `N2O_ART=plain` enlarges everything instead:

```bash
N2O_ART=plain tools/build_port.sh assets
```

**New look, original look.** Under Options, Port options, Look, you can choose between the new and
the original textures, enemy models, tunnel walls and motion, each by itself or all at once. The
choice is saved; saves from before it existed still load. If a pack lacks a set, its row says so and
the other set is shown.

**Updates.** The installed 3DS version looks for a newer one at each start. If there is one, a line runs along the bottom of
the title: Y installs it, B breaks the download off, and the game then restarts into it. Without a network, or without
news, it says nothing; `checked=0` in `sdmc:/3ds/n2o/updater.cfg` switches it off. The `.3dsx` and the Linux version do not
update themselves. They come from the archive.org item [`n2o-3ds`](https://archive.org/details/n2o-3ds) ([docs/port/RELEASE.md](docs/port/RELEASE.md)).

**Logo, icon and banner.** The title's logo and the icon come from [art/](art/README.md). The banner that the 3DS shows in
its HOME Menu has the logo and the red beetle, whose legs move as in the game, and says "I want you to trip like I do",
her voice alone from the soundtrack's Trip Like I Do. It is finished and committed in [banner/](banner/README.md), so a CIA
needs nothing more; `banner` remakes it after a change, with the same bytes. It has been seen on the owner's New 3DS.

**Paint.** On the page where you choose your ship, square goes on to its colours and its pattern, as in
the original. The paint is saved with the options.

**Buttons on the pages.** The signs are those of your controller, in the colours of its buttons: `A B X Y` of the 3DS, those of an Xbox
controller, or the original's PlayStation signs. Port options, Buttons, sets one of them for good. The
place of a button counts, not its letter: the lowest of the four confirms, the highest goes back.

**Two players on one machine, and quitting.** On PC the main menu has the original's two games for two on one screen,
shared and split, for two controllers; Quit N2O is in Options. A 3DS has one set of buttons, so there the main menu leaves
both out and has Quit N2O instead: two players play a Network game.

**Paused.** Start stops the game and offers to continue, the port options and to quit. The options lie over the game, so
that you see at once what 3D, look and volume do. Select still opens the original's own options. In a network game only the
host has this menu.

**The bottom screen is dark.** Nothing is drawn there, so the 3DS turns its light off while the game is in front,
to save battery. HOME, sleep and quitting turn it on again, and it goes dark again when you come back to the game.
The Old 2DS is the exception: its top and bottom share one LCD panel, so powering the bottom off would blank the whole
display (issue #3, a black screen with sound); there the single backlight stays lit while playing, and the battery
saving is not available. The New 2DS XL and the 3DS clamshells keep the bottom light off as before.

**3D on the 3DS.** Port options has the style and the depth, which starts at its most. *Deep*, the default, puts your ship and the walls
beside it in front of the screen and the far end behind it; *classic* keeps nearly everything behind the glass.
The console's slider works on top of both.

**800px mode (3DS).** Port options has an *800px mode* row, off at first and saved as `display.wide_800`. With it on and the
3D slider all the way down, the top screen shows one picture across its whole 800 columns instead of the left eye's 400:
the same 5:3 shape, twice the horizontal detail. Raising the slider gives the two eyes back, and the mode follows the
slider itself, not the depth setting, and only after it has really moved. The row is hidden where the screen cannot do
it: on Linux, and on the Old 2DS (the New 2DS XL takes it). The picture has been checked in the emulator only — the
window is no judge of a wide picture, but the captured 800x240 frame is. It was measured on the Old 3DS appliance
(slider down forced with `HW_STEREO=2`; SPEC §5.11): frame mean 30.35 ms against mono's 28.91 ms (+5%), GPU mean 5.16 ms
against 3.21 ms (+61%, twice mono's pixels), both clean runs with level-load hitches; a later full tour of all 30
stages (SPEC §5.12) logged `800x240 (wide)` clean across 30 of 30 stages. The panel's own crispness and colour, real slider movement, fallback
paths, Old 2DS hiding and New 3DS behaviour are still for a person to judge.

**2x AA (3DS).** Port options has a *2x AA* row, off at first and saved as `display.aa_2x`. The picture is drawn with the
sideways axis at twice its resolution — 480 rows instead of 240 — and the console's own display transfer halves it on the
way to the panel: the same picture and the same shaders, with the jaggies along that axis visibly softer. Every 3DS-family
model has the transfer, the Old 2DS included — unlike 800px mode it needs no particular panel, only video memory. It
doubles the target memory in every mode: the two-target pair — mono and stereo both allocate it — goes from 1.5 MB
to 3 MB, and the wide target from 1.5 MB to 3 MB, so AA always costs 1.5 MB more. On its own it doubles the pixels sent to the GPU (the same doubling 800px mode
pays alone); with 800px mode it doubles both axes, four times the pixels of plain mono. It works with stereo, where both
eyes get it, and with 800px mode;
where the bigger target cannot be had the port says so in the log and shows the same picture without AA. After a run
that started, the log carries `memory: linear min …, final …; VRAM min …, final …` after the exit line and before
`RESULT` where a hardware run prints one, so a run records its own headroom; the minima are sampled once a second
with the stat line. The row is hidden where it
can do nothing: on Linux. Checked in the emulator and on the Old 3DS appliance (268 MHz, 256 tier, all 30 stages, one run per setting;
SPEC §5.12 has the table): the option is kept, off by default, on every 3DS model. AA costs 1.5 MB of video memory in
every mode (4644 KB free falls to 3144 KB) and about 1.5 to 3.0 ms more GPU a frame, with linear memory unchanged. Mono
with AA holds 60 fps with no missed vblank; stereo with AA and wide with AA show isolated single-vblank (33 ms) slips,
more often than without AA and mostly in the heavy late stages, but no sustained frame drops; the renderer reports zero
dropped draws. The emulator's captured frames match the
non-AA ones in geometry and are measurably softer at the edges; the panel's own look and the fallback paths are still for
a person to judge.

**Cheats.** Options, Cheats has what the original hid behind its codes, as switches: infinite lives, weapons and
firewalls (weapons and firewalls still have to be collected first), keep the kill chain after a crash, start from any
level, a bonus stage after any level that ends with at least one award, tubes under water, and the fifth ship,
Speedcore. They are off at first, are saved, and count from the next game on; the last line switches all of them off.
As in the original, scores and levels reached with cheats count. In a network game the host's cheats count.

**Saved games.** There are no level codes. The game saves by itself after every level, as "auto", and the page
before the next level offers eight slots more; Load saved game in the main menu brings one back. Two files hold
everything, in `sdmc:/3ds/n2o/` on a 3DS and `~/.local/share/n2o_remix/n2o/` on Linux; the folder is made when
it is missing:

- `settings.json`: every option, the cheats, the controllers, the paint and the last network address
- `saves.json`: the open levels, the high scores and the saved games

They are plain text and may be changed by hand. A value that makes no sense is passed over, and a file that
cannot be read is kept as `NAME.bad`. The save of an older version is taken over once.

**Network game.** Two players, each with a full screen, PC or 3DS in any mix. In the main menu
choose Network game; one hosts, the other picks Find a game or types the host's address. The host
uses UDP port 27100, and 27101 to announce the game on the local network. Both need the same version
and the same levels; the host's rules and cheats count. If the other player leaves or the
connection is lost, the host flies on alone. **So far this has only run on one PC**, between two
copies of the program and against the 3DS build in the emulator. Real Wi-Fi, finding a game over
it, a real 3DS and two consoles are untested. To try it on one machine, without sending
anything to a network, start these in two terminals:

```bash
build-linux/n2o --net-local --net-host
build-linux/n2o --net-local --net-join 127.0.0.1
```

The converted files, the `.3dsx` and the `.cia` contain the game's art, sound and
music. Keep them to yourself.


## The PC recompilation (N2O Remixed)

The project began as a native PC version for Linux and macOS with mods, custom tubes, a tube editor and online play. It
is a static recompilation built on [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp): the game's own code is
translated to C on your machine, from your disc, and compiled into a native program. It is separate from the port above
and still builds with `tools/build.sh`.


### Features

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

### What you need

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

### Build

```bash
git clone https://github.com/colbyshores/n2o-remastered.git
cd n2o-remastered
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

#### Checks

`tools/build.sh` first runs the project's quick checks and stops if one fails.
To run them all yourself, including the checks' own tests:

```bash
tools/perf/check.sh
```

They need a C compiler, `objdump`, `nm` and Python 3.11 or newer.
[AGENTS.md](AGENTS.md) explains each rule. After a cleanup of the mod code,
`tools/verify_identical.sh` shows whether it still compiles to the same program.

#### Disc files in the project folder

If you keep your disc in the project folder, this checks it and lays it out the
way the build expects, as `disc/n2o.cue`. Your original files are not changed,
and git ignores both copies.

```bash
python3 psxrecomp/tools/prepare_disc.py --config game.toml --project-root . /path/to/your/n2o.cue
```


### Online play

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
December 3, 2026. See [PROGRESS.md](PROGRESS.md). Neither build depends on it: the
recompiler translates the whole game from your disc, and the port is written anew.

## Legal

- You must own the original game. Never commit or share disc images, BIOS
  dumps, or the generated `generated/` folder (it is derived from the game's
  code); `.gitignore` keeps them out.
- The project runs on the bundled open-source OpenBIOS, not a retail BIOS.
- Tube editor projects (`.n2otubes`) contain level data from your disc: keep
  them to yourself.
- Licenses: see [LICENSE](LICENSE). Our own code is MIT; the psxrecomp engine
  is PolyForm Noncommercial, so the project as a whole may not be sold; `decomp/`
  has its own terms (interoperability and preservation only). The native port's network
  library, ENet, is MIT (`third_party/enet/LICENSE`), and so is pycgfx, which writes the 3DS banner
  (`third_party/pycgfx/LICENSE`), and 3ds-updater
  (`third_party/3ds-updater/LICENSE`). The pictures in `art/` show N2O's own logo and cover, those in `docs/screenshots` the game's art, and `banner/` holds the game's beetle and a moment of its soundtrack; none of these is under our licence.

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
