#!/usr/bin/env python3
"""Detailed enemy models: checks them and puts them in the pack. The format is hd/NNN in
n2o_core/include/n2o/pack.h; the files are made by tools/hd_models and found in build-assets/hd:

  models/NNN.bin         hd/NNN as it goes into the pack (NNN: the original model's number)
  models/NNN.top.bin     optional: the same format with a finer first level, for Linux
  textures/NNN.png       optional: the model's own 512x512 RGBA picture; ranges name it as image 0xFFFE

usage: n2o_detail.py FILE.bin...     check files before a conversion
"""
import re
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

import n2o_pack as pack
import n2o_texture

HEADER = struct.Struct("<IIf4I")
PICTURE = struct.Struct("<H")
VERTEX_SIZE = 32                        # n2o_hd_vertex
MAX_HANDLES, MAX_LODS, NO_HANDLE = 20, 4, 255
MOST, MOST_TOP = 1200, 12000            # triangles in a level; in the first one of a Linux pack (SPEC.md 5.7)
SLACK = 1.05                            # over that, as tools/hd_models allows itself
SIDE = 512                              # of the pictures as delivered


def levels_of(blob):
    """(handle count, radius, [bytes of each level]), after checking where they lie."""
    count, handles, radius, *offsets = HEADER.unpack_from(blob)
    if not 1 <= count <= MAX_LODS or handles > MAX_HANDLES:
        raise ValueError(f"{count} levels, {handles} handles")
    if not 0 < radius < float("inf"):
        raise ValueError(f"radius {radius}")
    levels, end = [], HEADER.size
    for i, at in enumerate(offsets[:count]):
        if at % 4 or not end <= at <= len(blob) - pack.MODEL_HEADER.size:
            raise ValueError(f"level {i} at offset {at}")
        vertices, indices, ranges, _ = pack.MODEL_HEADER.unpack_from(blob, at)
        end = at + pack.MODEL_HEADER.size + ranges * pack.RANGE.size + vertices * VERTEX_SIZE + 2 * indices
        if end > len(blob):
            raise ValueError(f"level {i} is cut off")
        levels.append(blob[at:end])
    if len(blob) - end > 3:
        raise ValueError(f"{len(blob) - end} bytes after the last level")
    return handles, radius, levels


def check(blob, target, images, has_picture):
    """Raises ValueError unless hd/NNN is sound; returns the triangles of each level. images: the pack's references."""
    handle_count, radius, levels = levels_of(blob)
    triangles = []
    for i, level in enumerate(levels):
        try:
            count, records = pack.check_mesh(level, images, VERTEX_SIZE, has_picture)
            most = MOST_TOP if target == "linux" and i == 0 else MOST
            if not 0 < count <= most * SLACK:
                raise ValueError(f"{count} triangles, at most {most}")
            if triangles and count >= triangles[-1]:
                raise ValueError(f"{count} triangles, no fewer than the level before")
            if pack.MODEL_HEADER.unpack_from(level)[3] > radius * 1.0001 + 0.01:
                raise ValueError("larger than the model's radius")
            handles, weights = records[:, 28:30], records[:, 30:32].astype(int)
            if ((handles >= handle_count) & (handles != NO_HANDLE)).any():
                raise ValueError(f"a vertex follows a handle that is not there ({handle_count} handles)")
            if (weights.sum(1) > 255).any():
                raise ValueError("a vertex has weights over 255")
        except ValueError as error:
            raise ValueError(f"level {i}: {error}") from None
        triangles.append(count)
    return triangles


def check_picture(blob, images):
    """hdtex/NNN: the number of an image that fills a texture. Returned as a 1-tuple, since 0 is a number too."""
    image, = PICTURE.unpack(blob)
    if image >= len(images) or images[image][0] == pack.NO_TEXTURE or images[image][2:] != (0, 0, 1, 1):
        raise ValueError(f"image {image}")
    return (image,)


def join(top, blob):
    """One blob with the levels of `top` before those of `blob`."""
    (handles, radius, first), (handles2, radius2, rest) = levels_of(top), levels_of(blob)
    levels = first + rest
    if handles != handles2 or len(levels) > MAX_LODS:
        raise ValueError(f"cannot add a finer level: {handles} and {handles2} handles, {len(levels)} levels")
    offsets, body = [], b""
    for level in levels:
        offsets.append(HEADER.size + len(body))
        body += level + bytes(-len(level) % 4)
    offsets += [0] * (MAX_LODS - len(offsets))
    return HEADER.pack(len(levels), handles, max(radius, radius2), *offsets) + body


def picture(path, size):
    """The delivered PNG at the tier's size."""
    with Image.open(path) as image:
        if image.size != (SIDE, SIDE) or image.mode != "RGBA":
            raise ValueError(f"{path}: {image.mode} {image.size}, not RGBA {SIDE}x{SIDE}")
        rgba = np.asarray(image)
    while rgba.shape[0] > size:
        rgba = n2o_texture.halve(rgba)
    return rgba


def entries(folder, target, textures, images, models, top=False):
    """Pack entries for every model in `folder`; its pictures join `textures` and, at the end, `images`.
    models: how many originals there are. Without files nothing changes."""
    made, folder, known = {}, Path(folder), {}        # known: number of each different picture; poses of one insect share theirs
    for path in sorted((folder / "models").glob("*.bin")):
        number, finer = path.name[:3], path.with_name(f"{path.name[:3]}.top.bin")
        if path == finer and path.with_name(f"{number}.bin").exists():
            continue
        if not re.fullmatch(r"\d{3}\.bin", path.name) or int(number) >= models:
            raise ValueError(f"{path}: not NNN.bin with the number of an original model")
        blob, png = path.read_bytes(), folder / "textures" / f"{number}.png"
        try:
            if top and target == "linux" and finer.exists():
                blob = join(finer.read_bytes(), blob)
            if png.exists():
                rgba = picture(png, textures.size)
                if rgba.tobytes() not in known:
                    known[rgba.tobytes()] = len(images)
                    images.append(textures.add_new(rgba))
                made[f"hdtex/{number}"] = PICTURE.pack(known[rgba.tobytes()])
            refs = [pack.REF.unpack(i.ref()) for i in images]
            triangles = check(blob, target, refs, png.exists())
        except (ValueError, struct.error) as error:
            raise ValueError(f"{path}: {error}") from None
        made[f"hd/{number}"] = blob
        print(f"detailed model {number}: {', '.join(map(str, triangles))} triangles"
              f"{'' if png.exists() else ', no picture of its own'}")
    return made


def main():
    failed = False
    for path in map(Path, sys.argv[1:]):
        try:
            # Any image number the game could have; whether it exists is checked when packing.
            anything = [(0, 0, 0, 0, 1, 1)] * pack.HD_TEXTURE
            target = "linux" if path.name.endswith(".top.bin") else "3ds-512"
            triangles = check(path.read_bytes(), target, anything, True)
            print(f"{path}: ok, {', '.join(map(str, triangles))} triangles")
        except (OSError, ValueError, struct.error) as error:
            print(f"{path}: {error}", file=sys.stderr)
            failed = True
    if len(sys.argv) < 2:
        print(__doc__)
    return 1 if failed or len(sys.argv) < 2 else 0


if __name__ == "__main__":
    sys.exit(main())
