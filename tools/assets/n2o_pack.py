"""n2o.pak: write, read and validate. The format is n2o_core/include/n2o/pack.h."""
import os
import re
import struct
from pathlib import Path

MAGIC, VERSION, ALIGN = 0x504F324E, 1, 128
NO_TEXTURE = 0xFFFF
TEXTURE = "tex/"
HEADER, ENTRY, REF = struct.Struct("<4I"), struct.Struct("<24sII"), struct.Struct("<HH4f")
MODEL_HEADER, RANGE = struct.Struct("<IIIf"), struct.Struct("<IIHBB")
IMAGE = struct.Struct("<4H")
VERTEX_SIZE = 28
LEVELS, MODELS, SOUNDS, WALL_TILES = 30, 147, 71, 256
BLENDS = ("opaque", "cutout", "mix", "add", "sub", "add_quarter")
OPAQUE, CUTOUT, MIX = 0, 1, 2
LIT, FADE, TWO_SIDED = 1, 2, 4
T3X_ETC1, T3X_ETC1A4 = 12, 13


def write_atomic(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    part = path.with_name(path.name + ".part")
    part.write_bytes(data)
    os.replace(part, path)


def build(entries):
    """Pack bytes from {name: bytes}: the table sorted by name, texture blobs after all others."""
    names = sorted(entries, key=str.encode)
    at = HEADER.size + ENTRY.size * len(names)
    offsets, blobs = {}, []
    for name in sorted(names, key=lambda n: (n.startswith(TEXTURE), n.encode())):
        if len(name) > 23:
            raise ValueError(f"pack name too long: {name}")
        pad = -at % ALIGN
        offsets[name] = at + pad
        blobs += [bytes(pad), entries[name]]
        at = offsets[name] + len(entries[name])
    table = [ENTRY.pack(name.encode(), offsets[name], len(entries[name])) for name in names]
    return HEADER.pack(MAGIC, VERSION, len(names), at) + b"".join(table + blobs)


def read(data):
    """{name: bytes}; raises ValueError unless n2o_pack_open would accept it."""
    magic, version, count, size = HEADER.unpack_from(data)
    if (magic, version, size) != (MAGIC, VERSION, len(data)):
        raise ValueError("bad pack header")
    entries, previous, ends, textures = {}, b"", HEADER.size + ENTRY.size * count, size
    for i in range(count):
        raw, offset, length = ENTRY.unpack_from(data, HEADER.size + i * ENTRY.size)
        name = raw.split(b"\0")[0]
        if name <= previous or b"\0" not in raw or offset % ALIGN or offset + length > size:
            raise ValueError(f"bad pack entry {name!r}")
        entries[name.decode()], previous = data[offset:offset + length], name
        if name.decode().startswith(TEXTURE):
            textures = min(textures, offset)
        else:
            ends = max(ends, offset + length)
    if ends > textures:
        raise ValueError("a texture lies before other data")
    return entries


def mip_count(size):
    """Levels from size x size down to 8 x 8."""
    return size.bit_length() - 3


def _texture(blob, target, size):
    """Checks one texture blob; returns whether it has alpha."""
    if target == "linux":
        w, h, mips, alpha = IMAGE.unpack_from(blob)
        if w != h or w != size or mips != mip_count(w):
            raise ValueError(f"{w}x{h} with {mips} mips")
        if len(blob) != IMAGE.size + sum(4 * (w >> i) ** 2 for i in range(mips)):
            raise ValueError("wrong length")
        return bool(alpha)
    subs, params, fmt, mips = struct.unpack_from("<HBBB", blob)
    side = 8 << (params & 7)
    if subs != 1 or side != 8 << (params >> 3 & 7) or params & 64 or side != size:
        raise ValueError(f"t3x parameters {params:#x}")
    if fmt not in (T3X_ETC1, T3X_ETC1A4) or mips != mip_count(side) - 1:
        raise ValueError(f"t3x format {fmt}, {mips} extra mips")
    raw = sum((side >> i) ** 2 // (2 if fmt == T3X_ETC1 else 1) for i in range(mips + 1))
    kind = struct.unpack_from("<I", blob, 17)[0]
    if kind != raw << 8 or len(blob) != 21 + raw:
        raise ValueError("t3x data is compressed or has the wrong length")
    return fmt == T3X_ETC1A4


def _refs(blob, textures):
    refs = [REF.unpack_from(blob, i) for i in range(0, len(blob), REF.size)]
    for texture, alpha, *rect in refs:
        if texture != NO_TEXTURE and (texture not in textures or alpha > 1 or
                                      not (0 <= rect[0] < rect[2] <= 1 and 0 <= rect[1] < rect[3] <= 1)):
            raise ValueError(f"bad image reference {texture} {rect}")
        if texture != NO_TEXTURE and alpha and not textures[texture]:
            raise ValueError(f"texture {texture} should have alpha")
    return refs


def _model(blob, images):
    vertices, indices, ranges, radius = MODEL_HEADER.unpack_from(blob)
    if len(blob) != MODEL_HEADER.size + ranges * RANGE.size + vertices * VERTEX_SIZE + indices * 2:
        raise ValueError("wrong length")
    at = 0
    for i in range(ranges):
        first, count, image, blend, flags = RANGE.unpack_from(blob, MODEL_HEADER.size + i * RANGE.size)
        if first != at or not count or count % 3 or blend >= len(BLENDS) or flags & ~(LIT | FADE | TWO_SIDED):
            raise ValueError(f"bad range {i}")
        if image != NO_TEXTURE and (image >= len(images) or images[image][0] == NO_TEXTURE):
            raise ValueError(f"range {i} uses image {image}")
        at += count
    base = MODEL_HEADER.size + ranges * RANGE.size
    if at != indices:
        raise ValueError("ranges do not cover the indices")
    if indices and max(struct.unpack_from(f"<{indices}H", blob, base + vertices * VERTEX_SIZE)) >= vertices:
        raise ValueError("index out of range")
    for i in range(vertices):
        x, y, z, u, v = struct.unpack_from("<5f", blob, base + i * VERTEX_SIZE)
        if (x * x + y * y + z * z) ** 0.5 > radius * 1.0001 + 0.01 or not (0 <= u <= 1 and 0 <= v <= 1):
            raise ValueError(f"vertex {i} out of bounds")


def _level(blob):
    t = struct.unpack_from("<I", blob, 8)[0]
    count = struct.unpack_from("<I", blob, t)[0]
    if count not in (192, 256) or len(blob) < t + 0x1608 + 136 * count:
        raise ValueError("bad level block")


def check(path, target, size, tables):
    """tables: {name: size} the game needs. Problems found in a pack file, as text; an empty list means it is good."""
    try:
        entries = read(Path(path).read_bytes())
    except (OSError, ValueError, struct.error) as error:
        return [f"{path}: {error}"]
    problems, textures = [], {}
    want = [f"level/{i:02d}" for i in range(LEVELS)] + [f"walls/{i:02d}" for i in range(LEVELS)]
    want += [f"model/{i:03d}" for i in range(MODELS)] + ["images", "text/english"]
    want += [f"sfx/{i:02d}" for i in range(SOUNDS)] + list(tables)
    problems += [f"{name}: missing" for name in want if name not in entries]
    problems += [f"{name}: wrong length" for name, n in tables.items() if len(entries.get(name, bytes(n))) != n]

    def attempt(name, function, *args):
        try:
            return function(entries[name], *args)
        except (ValueError, struct.error, IndexError) as error:
            problems.append(f"{name}: {error}")

    for name in entries:
        if name.startswith("tex/"):
            textures[int(name[4:])] = attempt(name, _texture, target, size)
    images = attempt("images", _refs, textures) if "images" in entries else []
    for name in entries:
        if name.startswith("model/"):
            attempt(name, _model, images or [])
        elif name.startswith("walls/"):
            if len(entries[name]) != WALL_TILES * REF.size:
                problems.append(f"{name}: not {WALL_TILES} references")
            attempt(name, _refs, textures)
        elif name.startswith("level/"):
            attempt(name, _level)
        elif name.startswith("sfx/"):
            import n2o_sound
            attempt(name, n2o_sound.check_dsp)
        elif name.startswith("text/"):
            import n2o_text
            attempt(name, n2o_text.check)
        elif name not in tables and not re.fullmatch(r"tex/\d{3}|images", name):
            problems.append(f"{name}: unknown entry")
    return problems
