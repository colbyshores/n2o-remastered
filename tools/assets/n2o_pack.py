"""n2o.pak: write, read and validate. The format is n2o_core/include/n2o/pack.h."""
import os
import re
import struct
import tempfile
from pathlib import Path

import numpy as np

MAGIC, VERSION, ALIGN = 0x504F324E, 1, 128
NO_TEXTURE = 0xFFFF
HD_TEXTURE = 0xFFFE                     # in hd/NNN: the model's own picture, numbered in hdtex/NNN
STREAMED = ("tex/", "old/")             # read from the file when needed, so after everything else
PAGE = 128                              # an atlas page of original pixels, one texel each
WALL_TILE = (64, 31)
HEADER, ENTRY, REF = struct.Struct("<4I"), struct.Struct("<24sII"), struct.Struct("<HH4f")
MODEL_HEADER, RANGE = struct.Struct("<IIIf"), struct.Struct("<IIHBB")
IMAGE = struct.Struct("<4H")
VERTEX_SIZE = 28
LEVELS, MODELS, SOUNDS, WALL_TILES = 30, 147, 71, 256
BLENDS = ("opaque", "cutout", "mix", "add", "sub", "add_quarter")
OPAQUE, CUTOUT, MIX = 0, 1, 2
LIT, FADE, TWO_SIDED = 1, 2, 4
T3X_RGBA8, T3X_RGBA5551, T3X_ETC1, T3X_ETC1A4 = 0, 2, 12, 13
T3X = struct.Struct("<HBBB6HI")


def write_atomic(path, data, accept=None):
    """Readers see the old file or the whole new one. accept(part): raises to keep the old one."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    handle, part = tempfile.mkstemp(prefix=f".{path.name}.", suffix=".part", dir=path.parent)
    try:
        with open(handle, "wb") as out:
            out.write(data)
        os.chmod(part, 0o664)
        if accept:
            accept(Path(part))
        os.replace(part, path)
    except BaseException:
        os.unlink(part)
        raise


def t3x_header(width, height, fmt, mips, raw):
    """What tex3ds writes before an uncompressed texture that is one whole picture."""
    params = width.bit_length() - 4 | height.bit_length() - 4 << 3
    return T3X.pack(1, params, fmt, mips, width, height, 0, 1024, 1024, 0, raw << 8)


def build(entries):
    """Pack bytes from {name: bytes}: the table sorted by name, tex/ and old/ blobs after all others."""
    names = sorted(entries, key=str.encode)
    at = HEADER.size + ENTRY.size * len(names)
    offsets, blobs = {}, []
    for name in sorted(names, key=lambda n: (n.startswith(STREAMED), n.encode())):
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
        if name.decode().startswith(STREAMED):
            textures = min(textures, offset)
        else:
            ends = max(ends, offset + length)
    if ends > textures:
        raise ValueError("a texture lies before other data")
    return entries


def mip_count(size):
    """Levels from size x size down to 8 x 8."""
    return size.bit_length() - 3


def mips_of(width, height):
    """Levels of a picture of any shape: halved while both sides are even and over 8."""
    levels = 1
    while min(width, height) > 8 and not (width | height) & 1:
        width, height, levels = width // 2, height // 2, levels + 1
    return levels


def _exact(blob, target):
    """Whether it is a texture that keeps its own shape and every pixel (n2o_logo.py)."""
    if target == "linux":
        w, h, _, _ = IMAGE.unpack_from(blob)
        return w != h
    return _t3x(blob)[2] == T3X_RGBA8


def _texture(blob, target, size):
    """Checks one texture blob; returns whether it has alpha."""
    if _exact(blob, target):
        w, h, mips, alpha = IMAGE.unpack_from(blob) if target == "linux" else (*_t3x(blob)[:2], 1 + _t3x(blob)[3], 1)
        if max(w, h) > 2048 or mips != (mips_of(w, h) if target == "linux" else 1):
            raise ValueError(f"{w}x{h} with {mips} mips")
        if target == "linux" and len(blob) != IMAGE.size + sum(4 * (w >> i) * (h >> i) for i in range(mips)):
            raise ValueError("wrong length")
        return bool(alpha)
    if target == "linux":
        w, h, mips, alpha = IMAGE.unpack_from(blob)
        if w != h or w != size or mips != mip_count(w):
            raise ValueError(f"{w}x{h} with {mips} mips")
        if len(blob) != IMAGE.size + sum(4 * (w >> i) ** 2 for i in range(mips)):
            raise ValueError("wrong length")
        return bool(alpha)
    w, h, fmt, mips = _t3x(blob)
    if w != size or h != size or fmt not in (T3X_ETC1, T3X_ETC1A4) or mips != mip_count(size) - 1:
        raise ValueError(f"{w}x{h}, t3x format {fmt}, {mips} extra mips")
    return fmt == T3X_ETC1A4


def _t3x(blob):
    """(width, height, format, extra mips) of a t3x file that holds one uncompressed picture."""
    subs, params, fmt, mips = struct.unpack_from("<HBBB", blob)
    w, h = 8 << (params & 7), 8 << (params >> 3 & 7)
    bits = {T3X_RGBA8: 32, T3X_RGBA5551: 16, T3X_ETC1: 4, T3X_ETC1A4: 8}.get(fmt, 0)
    raw = sum((w >> i) * (h >> i) * bits // 8 for i in range(mips + 1))
    plain = blob[T3X.size - 4:T3X.size] == struct.pack("<I", raw << 8) and len(blob) == T3X.size + raw
    if subs != 1 or params & 64 or not bits or not plain:
        raise ValueError(f"t3x parameters {params:#x}, format {fmt}, {len(blob)} bytes")
    return w, h, fmt, mips


def _old(blob, target, size):
    """Checks one texture of original pixels; returns (width, height, whether it has alpha)."""
    if target == "linux":
        w, h, mips, alpha = IMAGE.unpack_from(blob)
        if not w or not h or max(w, h) > 1024 or mips != 1 or len(blob) != IMAGE.size + 4 * w * h:
            raise ValueError(f"{w}x{h} with {mips} mips, {len(blob)} bytes")
        texels = np.frombuffer(blob, np.uint8, 4 * w * h, IMAGE.size).reshape(-1, 4)
        rgb, cover = texels[:, :3], texels[:, 3]
        if (rgb >> 5 != (rgb & 7)).any() or (cover % 255).any() or rgb[cover == 0].any():
            raise ValueError("not pixels the PS1 could show")
        if bool(alpha) != bool((cover == 0).any()):
            raise ValueError("wrong alpha mark")
        return w, h, bool(alpha)
    w, h, fmt, mips = _t3x(blob)
    if fmt != T3X_RGBA5551 or mips or max(w, h) > size:
        raise ValueError(f"{w}x{h}, t3x format {fmt}, {mips} extra mips")
    texels = np.frombuffer(blob, "<u2", w * h, T3X.size)
    if texels[texels & 1 == 0].any():
        raise ValueError("clear texels should be 0")
    return w, h, bool((texels & 1 == 0).any())


def _same_layout(refs, old, target, walls):
    """The references must fit the original pixels as they fit the other set."""
    for texture, alpha, *rect in refs:
        if old.get(texture) is None:
            continue                                    # none, or already reported
        w, h, has_alpha = old[texture]
        if bool(alpha) != has_alpha and rect == [0, 0, 1, 1] or alpha and not has_alpha:
            raise ValueError(f"old/{texture:03d} differs in alpha")
        if rect != [0, 0, 1, 1] and ((w, h) != (PAGE, PAGE) or any(v * PAGE % 1 for v in rect)):
            raise ValueError(f"old/{texture:03d}: an atlas image is not on whole texels")
        if walls and (w != WALL_TILE[0] or (h != WALL_TILE[1] if target == "linux" else h < 2 * WALL_TILE[1])):
            raise ValueError(f"old/{texture:03d}: a wall tile stored as {w}x{h}")


def _refs(blob, textures):
    refs = [REF.unpack_from(blob, i) for i in range(0, len(blob), REF.size)]
    for texture, alpha, *rect in refs:
        if texture != NO_TEXTURE and (texture not in textures or alpha > 1 or
                                      not (0 <= rect[0] < rect[2] <= 1 and 0 <= rect[1] < rect[3] <= 1)):
            raise ValueError(f"bad image reference {texture} {rect}")
        if texture != NO_TEXTURE and alpha and not textures[texture]:
            raise ValueError(f"texture {texture} should have alpha")
    return refs


def check_mesh(blob, images, vertex_size=VERTEX_SIZE, own_picture=False):
    """Checks a model that fills `blob`; returns (the triangles, its vertices as raw bytes [n, vertex_size])."""
    vertices, indices, ranges, radius = MODEL_HEADER.unpack_from(blob)
    if len(blob) != MODEL_HEADER.size + ranges * RANGE.size + vertices * vertex_size + indices * 2:
        raise ValueError("wrong length")
    at = 0
    for i in range(ranges):
        first, count, image, blend, flags = RANGE.unpack_from(blob, MODEL_HEADER.size + i * RANGE.size)
        if first != at or not count or count % 3 or blend >= len(BLENDS) or flags & ~(LIT | FADE | TWO_SIDED):
            raise ValueError(f"bad range {i}")
        if image == HD_TEXTURE:
            if not own_picture:
                raise ValueError(f"range {i} uses the model's own picture, and there is none")
        elif image != NO_TEXTURE and (image >= len(images) or images[image][0] == NO_TEXTURE):
            raise ValueError(f"range {i} uses image {image}")
        at += count
    base = MODEL_HEADER.size + ranges * RANGE.size
    if at != indices:
        raise ValueError("ranges do not cover the indices")
    index = np.frombuffer(blob, "<u2", indices, base + vertices * vertex_size)
    if indices and index.max() >= vertices:
        raise ValueError("index out of range")
    records = np.frombuffer(blob, np.uint8, vertices * vertex_size, base).reshape(vertices, vertex_size)
    floats = records[:, :20].copy().view("<f4").reshape(vertices, 5)
    near = np.linalg.norm(floats[:, :3], axis=1) <= radius * 1.0001 + 0.01
    inside = near & ((floats[:, 3:] >= 0) & (floats[:, 3:] <= 1)).all(1)
    if not inside.all():
        raise ValueError(f"vertex {np.argmin(inside)} out of bounds")
    return indices // 3, records


def _level(blob):
    t = struct.unpack_from("<I", blob, 8)[0]
    count = struct.unpack_from("<I", blob, t)[0]
    if count not in (192, 256) or len(blob) < t + 0x1608 + 136 * count:
        raise ValueError("bad level block")


def _backdrops(blob, images):
    if len(blob) != 32 or any(n >= len(images) or images[n][0] == NO_TEXTURE for n in struct.unpack("<16H", blob)):
        raise ValueError("not the numbers of 16 pictures")


def _own_picture(blob, images):
    """The texture of a picture made for the port: the signs of the other controllers' buttons, the logo."""
    number, = struct.unpack("<H", blob)
    if number >= len(images) or images[number][0] == NO_TEXTURE:
        raise ValueError("not the number of a picture")
    return images[number][0]


def check(path, target, size, tables):
    """size: of tex/ textures; tables: {name: size} the game needs. Problems found in a pack file, as text; an empty
    list means it is good."""
    import n2o_detail
    import n2o_sound
    import n2o_text
    try:
        entries = read(Path(path).read_bytes())
    except (OSError, ValueError, struct.error) as error:
        return [f"{path}: {error}"]
    want = [f"level/{i:02d}" for i in range(LEVELS)] + [f"walls/{i:02d}" for i in range(LEVELS)]
    want += [f"model/{i:03d}" for i in range(MODELS)] + ["images", "backdrops", "buttons", "logo", "text/english"]
    want += [f"sfx/{i:02d}" for i in range(SOUNDS)] + list(tables)
    problems = [f"{name}: missing" for name in want if name not in entries]
    problems += [f"{name}: wrong length" for name, n in tables.items() if len(entries.get(name, bytes(n))) != n]
    kinds = {}                                              # kind -> its entries
    for name in entries:
        if re.fullmatch(r"(tex|old|model|hd|hdtex)/\d{3}|(walls|level|sfx)/\d{2}|images|backdrops|buttons|logo|text/english", name):
            kinds.setdefault(name.split("/")[0], []).append(name)
        elif name not in tables:
            problems.append(f"{name}: unknown entry")

    def attempt(name, function, *args):
        try:
            return function(entries[name], *args)
        except (ValueError, struct.error, IndexError) as error:
            problems.append(f"{name}: {error}")

    def each(kind, function, *args):
        return {name: attempt(name, function, *args) for name in kinds.get(kind, [])}

    textures = {int(name[4:]): alpha for name, alpha in each("tex", _texture, target, size).items()}
    old = {int(name[4:]): found for name, found in each("old", _old, target, size).items()}
    images = each("images", _refs, textures).get("images") or []
    walls = each("walls", _refs, textures)
    problems += [f"{name}: not {WALL_TILES} references" for name in walls if len(entries[name]) != WALL_TILES * REF.size]
    for name, refs in {"images": images, **walls}.items():
        if refs:
            attempt(name, lambda _, refs=refs: _same_layout(refs, old, target, name != "images"))
    each("model", check_mesh, images)
    each("level", _level)
    each("sfx", n2o_sound.check_dsp)
    each("text", n2o_text.check)
    each("backdrops", _backdrops, images)
    buttons, logo = (each(name, _own_picture, images).get(name) for name in ("buttons", "logo"))
    exact = {int(name[4:]) for name in kinds.get("tex", []) if textures.get(int(name[4:])) is not None and _exact(entries[name], target)}
    problems += [f"tex/{n:03d}: only the logo and the buttons may be stored pixel by pixel" for n in sorted(exact - {logo, buttons})]

    # Detailed models, and the textures that have no original because they belong to one.
    own = {name[6:]: image[0] for name, image in each("hdtex", n2o_detail.check_picture, images).items() if image}
    problems += [f"hdtex/{number}: no hd/{number}" for number in own if f"hd/{number}" not in entries]
    for name in kinds.get("hd", []):
        attempt(name, n2o_detail.check, target, images, name[3:] in own)
    made = {images[image][0] for image in own.values()} | {buttons, logo}             # drawn for the port: no original
    problems += [f"old/{n:03d}: missing" for n in sorted(set(textures) - set(old) - made)]
    problems += [f"old/{n:03d}: no tex/{n:03d}" for n in sorted(set(old) - set(textures))]
    return problems
