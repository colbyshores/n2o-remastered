#!/usr/bin/env python3
"""Converts the player's own N2O disc (USA, SLUS-00637) into n2o.pak for the native port.

The pack format is n2o_core/include/n2o/pack.h; how the disc data is read is in FORMATS.md.
The output holds the game's data: it stays in build-assets/ and is never committed or shared.

usage: n2o_convert.py --disc disc/n2o.cue --target linux|3ds-256|3ds-512 --out build-assets/<target>
       n2o_convert.py --check --target <target> --out build-assets/<target>

The new pack replaces the old one only after it passed every check.
"""
import argparse
import importlib.util
import os
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "trm"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import n2o_detail                   # noqa: E402
import n2o_hd                       # noqa: E402
import n2o_logo                     # noqa: E402
import n2o_model                    # noqa: E402
import n2o_pack as pack             # noqa: E402
import n2o_signs                    # noqa: E402
import n2o_sound                    # noqa: E402
import n2o_text                     # noqa: E402
import n2o_texture                  # noqa: E402
import n2o_tim                      # noqa: E402
import n2o_tubes                    # noqa: E402

TARGETS = {"linux": 512, "3ds-256": 256, "3ds-512": 512}      # side of a texture
PLAIN_LINUX = 256                   # enough for art that is only enlarged
WALL_TILES = 256                    # a panel's texture byte; 224-255 are animations, four frames each
FIRST_ANIMATED = 224
NEAR_TILES = 0x204                  # one 8-byte entry per tile number in a level's tube section
WORK = ROOT / "build-assets"
CACHE, TOOLS, MUSIC = WORK / "cache", WORK / "tools", WORK / "music"
MASTERS, DETAIL = n2o_hd.MASTERS, WORK / "hd"          # upscaled art; detailed models


FONT, FONT_PALETTES = 116, 88       # the big font, and the 22 palettes the game recolours it with
PALETTE_ONLY = {121}                # 256 x 16 colours: palettes, never drawn as a picture
BACKDROP, BACKDROP_PALETTES = 133, 121      # what is behind the pages, and its palettes, the last row first (0x80061EC0)
BACKDROPS = 16                      # pages take turns; the first has the picture's own palette


def game_tables():
    """n2o_core's list of tables to copy from N2O.EXE; the core decides what it needs."""
    path = ROOT / "n2o_core" / "src" / "game" / "tables.py"
    spec = importlib.util.spec_from_file_location("n2o_game_tables", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def visible(tim, clut=None):
    """(rgb, alpha): everything but colour 0 is opaque."""
    rgb, kind = n2o_tim.decode(tim, clut)
    return rgb, np.where(kind == n2o_tim.CLEAR, 0, 255).astype(np.uint8)


def is_small(alpha):
    """Goes to an atlas page: under 32x30, and not so long that it would fill a page by itself."""
    h, w = alpha.shape
    return (w < n2o_texture.SMALL[0] or h < n2o_texture.SMALL[1]) and max(w, h) <= n2o_texture.PAGE_UNITS // 2


def picture_list(tims, objects):
    """([(rgb, alpha) or None], {image: (solid part, semi part)}).

    One picture per SHIP.TIM image, then the font in each of its palettes, then a pair for every
    image that semi-transparent polygons draw with both kinds of texel (FORMATS.md, "STP")."""
    pictures = [None if i in PALETTE_ONLY else visible(tim) for i, tim in enumerate(tims)]
    pictures += [visible(tims[FONT], clut) for clut in tims[FONT_PALETTES].words]
    blended = {n2o_tim.find(tims, p.tpage, p.clut, p.uvs)[0]
               for _, _, primitives in objects for p in primitives if p.uvs and p.semi}
    splits = {}
    for number in sorted(blended):
        rgb, kind = n2o_tim.decode(tims[number])
        if (kind == n2o_tim.SOLID).any() and (kind == n2o_tim.SEMI).any():
            splits[number] = (len(pictures), len(pictures) + 1)
            pictures += [(rgb, np.where(kind == part, 255, 0).astype(np.uint8)) for part in (n2o_tim.SOLID, n2o_tim.SEMI)]
    return pictures, splits


def backdrops(tims):
    """The backdrop in the palettes of pages 1 to 15: 0x80061EC0 draws page n with the palette n rows above its own."""
    rows = tims[BACKDROP_PALETTES].words
    return [visible(tims[BACKDROP], rows[len(rows) - n]) for n in range(1, BACKDROPS)]


def place(pictures, textures):
    """One Placed per picture."""
    placed = {i: n2o_texture.NOWHERE for i, p in enumerate(pictures) if p is None}
    small = {i: p for i, p in enumerate(pictures) if p is not None and is_small(p[1])}
    for i, p in enumerate(pictures):
        if p is not None and i not in small:
            placed[i] = textures.add(*p)
    placed.update(textures.add_atlas(small))
    return [placed[i] for i in range(len(pictures))]


def wall_tiles(level):
    """{panel texture number: (rgb, alpha)}, unflipped: panels mirror their tile at run time."""
    t = struct.unpack_from("<I", level, 8)[0]
    by_clut = {tim.clut_xy: tim for tim in n2o_tim.parse_tims(level, struct.unpack_from("<I", level, 16)[0])
               if tim.clut is not None}
    tiles = {}
    for number in range(WALL_TILES):
        page, clut = struct.unpack_from("<2xH2xH", level, t + NEAR_TILES + 8 * number)
        tim = by_clut.get(n2o_tim.clut_xy(clut)) if page or clut else None
        if tim is not None:
            tiles[number] = visible(tim)
    return tiles


def missing_tiles(level, present):
    """Tile numbers that visible panels need and `present` lacks, with every frame of animations."""
    view = n2o_tubes.Level(level)
    used = {view.tex_of(k, i)[0] for k in range(view.count) for i in range(16) if not view.panel(k, i)[1] & 0x80}
    frames = {f for n in used for f in (range(n & ~3, (n & ~3) + 4) if n >= FIRST_ANIMATED else (n,))}
    return sorted(frames - set(present))


def read_art(disc):
    """(images, models, pictures, splits, level blocks, wall tiles of each level)"""
    tims = n2o_tim.parse_tims(n2o_tubes.read_disc_file(disc, "SHIP.TIM"))
    objects = n2o_model.parse_tmd(n2o_tubes.read_disc_file(disc, "SHIP.TMD"))
    levels = n2o_tubes.unpack_levels(n2o_tubes.read_disc_file(disc, "PSXMAP.TRM"))
    return tims, objects, *picture_list(tims, objects), levels, [wall_tiles(level) for level in levels]


def upscaler(pictures, splits, walls, size, more=()):
    """The upscaler, with every image upscaled, `more` too, and told which ones need more care."""
    keep = [(*pictures[i], False) for i in n2o_hd.KEEP_PLAIN]
    keep += [(*walls[level][tile], True) for level, tile in n2o_hd.KEEP_PLAIN_WALLS]
    part = [((*pictures[i], False), box) for i, box in n2o_hd.KEEP_PART.items()]
    cut = [((*pictures[i], False), (*pictures[whole], False)) for whole, pair in splits.items() for i in pair]
    frames = [((*tile, True), (*tiles[n & ~3], True)) for tiles in walls for n, tile in tiles.items()
              if n >= FIRST_ANIMATED and n & ~3 in tiles]
    soft = [((*walls[level][tile], True), share) for (level, tile), share in n2o_hd.SOFT_WALLS.items()]
    scale = n2o_hd.Upscaler(TOOLS, MASTERS, size, keep, part, cut, frames, soft)
    scale.prepare([(*p, False) for p in (*pictures, *more) if p] + [(*p, True) for tiles in walls for p in tiles.values()])
    return scale


def convert(disc, target, size, quality="high", plain=False, detail=DETAIL, top=False):
    """{entry name: bytes} for one target."""
    tims, objects, pictures, splits, levels, walls = read_art(disc)
    scale = n2o_texture.enlarge if plain else upscaler(pictures, splits, walls, size, backdrops(tims))
    textures = n2o_texture.Textures(size, scale)
    images = place(pictures + backdrops(tims), textures)
    numbers = [BACKDROP, *range(len(pictures), len(images))]
    entries = {"backdrops": struct.pack(f"<{BACKDROPS}H", *numbers)}
    for i, obj in enumerate(objects):
        entries[f"model/{i:03d}"] = n2o_model.build(obj, tims, images, splits)
    for i, level in enumerate(levels):
        entries[f"level/{i:02d}"] = level
        if missing := missing_tiles(level, walls[i]):
            print(f"level {i}: visible panels use tiles that do not exist: {missing}")
        refs = {n: textures.add(*tile, wrap=True) for n, tile in walls[i].items()}
        entries[f"walls/{i:02d}"] = b"".join(refs.get(n, n2o_texture.NOWHERE).ref() for n in range(WALL_TILES))
    entries.update(game_tables().entries(n2o_tubes.read_disc_file(disc, "N2O.EXE")))
    entries.update(n2o_text.entries(disc))
    sounds, snr = n2o_sound.effects(n2o_tubes.read_disc_file(disc, "PSXSND.SND"), n2o_sound.library(TOOLS))
    print(f"{len(sounds)} sounds, worst signal to noise {min(snr.values()):.1f} dB")
    entries.update(sounds)
    entries.update(n2o_detail.entries(detail, target, textures, images, len(objects), top))
    entries["buttons"] = struct.pack("<H", len(images))
    signs = n2o_signs.sheet(size if target == "linux" else n2o_signs.SIDE_3DS)
    images.append(textures.add_new(signs) if target == "linux" else textures.add_exact(signs, (1.0, 1.0)))
    entries["logo"] = struct.pack("<H", len(images))
    images.append(textures.add_exact(*n2o_logo.sheet(target)))
    entries["images"] = b"".join(i.ref() for i in images)
    entries.update(textures.encode(target, CACHE, quality))
    return entries


def convert_music(disc, out):
    """The ten CD tracks, made once and hard-linked into each target."""
    tracks = n2o_sound.audio_tracks(disc)
    names = {number: f"track{number:02d}.dsp" for number in sorted(tracks)}
    if not all((MUSIC / name).exists() for name in names.values()):
        lib, gain = n2o_sound.library(TOOLS), n2o_sound.music_gain(tracks.values())
        print(f"music gain {gain:.4f}", flush=True)
        for number, name in names.items():
            m = n2o_sound.convert_track(lib, *tracks[number], gain, MUSIC / name)
            print(f"{name}: {m['seconds']:.1f} s, SNR {m['snr']:.1f} dB, level {m['level']:.1f} dBFS "
                  f"(before: mono {m['mono']:.1f}, stereo {m['stereo']:.1f})", flush=True)
    for name in names.values():
        made = MUSIC / name
        target = out / "music" / name
        if target.exists() and target.samefile(made):
            continue                    # renaming one link over the other would do nothing
        part = target.with_name(f"{name}.part")
        part.parent.mkdir(parents=True, exist_ok=True)
        part.unlink(missing_ok=True)
        os.link(made, part)
        os.replace(part, target)


def check_music(out):
    problems = []
    for number in range(n2o_sound.FIRST_TRACK, n2o_sound.LAST_TRACK + 1):
        path = out / "music" / f"track{number:02d}.dsp"
        try:
            blob = path.read_bytes()
            n2o_sound.check_dsp(blob)
            if n2o_sound.parse_dsp(blob)["rate"] != n2o_sound.MUSIC_RATE:
                raise ValueError("not 32000 Hz")
        except (OSError, ValueError, struct.error) as error:
            problems.append(f"{path.name}: {error}")
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--disc", type=Path)
    ap.add_argument("--target", required=True, choices=TARGETS)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--check", action="store_true", help="only validate the pack in --out")
    ap.add_argument("--plain", action="store_true", help="enlarge the art without the upscaler, which needs a Vulkan GPU")
    ap.add_argument("--hd-top", action="store_true", help="Linux: detailed models start at NNN.top.bin where there is one")
    ap.add_argument("--no-music", action="store_true", help="leave the music files alone")
    ap.add_argument("--draft", action="store_true", help="fast low-quality ETC1 for the 3DS targets")
    a = ap.parse_args()
    n2o_texture.be_nice()
    pak = a.out / "n2o.pak"
    tables = {f"table/{n}": length for n, (_, length) in game_tables().TABLES.items()}
    sizes = (TARGETS[a.target], PLAIN_LINUX) if a.target == "linux" else (TARGETS[a.target],)
    if a.check:
        problems = min((pack.check(pak, a.target, size, tables) for size in sizes), key=len)
    else:
        if not a.disc:
            ap.error("--disc is needed to convert")
        size = sizes[-1] if a.plain else sizes[0]
        data = pack.build(convert(a.disc, a.target, size, "low" if a.draft else "high", a.plain, top=a.hd_top))
        if not a.no_music:
            convert_music(a.disc, a.out)
        problems = []

        def accept(part):
            problems.extend(pack.check(part, a.target, size, tables))
            if problems:
                raise Rejected

        try:
            pack.write_atomic(pak, data, accept)
            print(f"{pak}: {len(data) / 1e6:.1f} MB")
        except Rejected:
            print(f"{pak}: not replaced", file=sys.stderr)
    problems += [] if a.no_music else check_music(a.out)
    for problem in problems:
        print(problem, file=sys.stderr)
    print(f"{a.out}: {'FAILED' if problems else 'ok'}")
    return 1 if problems else 0


class Rejected(Exception):
    """The new pack failed its check."""


if __name__ == "__main__":
    sys.exit(main())
