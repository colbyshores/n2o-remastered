#!/usr/bin/env python3
"""Tests on synthetic data; no disc needed. Run: python3 tools/assets/test_convert.py"""
import contextlib
import io
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import n2o_convert                  # noqa: E402
import n2o_detail as detail         # noqa: E402
import n2o_hd                       # noqa: E402
import n2o_logo                     # noqa: E402
import n2o_model as model           # noqa: E402
import n2o_pack as pack             # noqa: E402
import n2o_sound as sound           # noqa: E402
import n2o_text as text             # noqa: E402
import n2o_texture as texture       # noqa: E402
import n2o_tim as tim               # noqa: E402


def make_tim(pixels, clut, x=640, y=0, clut_xy=(0, 480)):
    """A 4 bpp TIM; pixels = rows of palette indices, width a multiple of 4."""
    pixels = np.asarray(pixels, np.uint16)
    h, w = pixels.shape
    words = sum(pixels[:, i::4] << (4 * i) for i in range(4)).astype("<u2")
    colours = np.asarray(clut, "<u2")
    return (struct.pack("<II", 0x10, 8) + struct.pack("<I4H", 12 + 32, *clut_xy, 16, 1) + colours.tobytes() +
            struct.pack("<I4H", 12 + words.nbytes, x, y, w // 4, h) + words.tobytes())


def make_tmd(vertices, normals, packets):
    body = b"".join(struct.pack("<4B", 0, len(data) // 4, flag, mode) + data for mode, flag, data in packets)
    v = b"".join(struct.pack("<4h", *p, 0) for p in vertices)
    n = b"".join(struct.pack("<4h", *p, 0) for p in normals)
    table = struct.pack("<6Ii", 28, len(vertices), 28 + len(v), len(normals), 28 + len(v) + len(n), len(packets), 0)
    return struct.pack("<3I", 0x41, 0, 1) + table + v + n + body


SQUARE = [(-100, -100, 0), (100, -100, 0), (-100, 100, 0), (100, 100, 0)]     # PS1 axes: y down, Z order
CLUT = [0, 0x001F, 0x03E0, 0x7C00, 0xFFFF, 0x8000] + [0x7FFF] * 10


def unpack_model(blob):
    nv, ni, nr, radius = pack.MODEL_HEADER.unpack_from(blob)
    at = pack.MODEL_HEADER.size
    ranges = [pack.RANGE.unpack_from(blob, at + i * pack.RANGE.size) for i in range(nr)]
    at += nr * pack.RANGE.size
    vertices = [struct.unpack_from("<5f4B4b", blob, at + i * pack.VERTEX_SIZE) for i in range(nv)]
    return ranges, vertices, struct.unpack_from(f"<{ni}H", blob, at + nv * pack.VERTEX_SIZE), radius


def make_mesh(triangles, image=pack.NO_TEXTURE, handle=(255, 255), weight=(0, 0)):
    """One level of a detailed model: every triangle uses the same three vertices."""
    vertex = struct.pack("<5f4B4b", 1, 0, 0, 0.5, 0.5, 128, 128, 128, 128, 0, 0, 127, 0) + bytes([*handle, *weight])
    return (pack.MODEL_HEADER.pack(3, 3 * triangles, 1, 1.0) + pack.RANGE.pack(0, 3 * triangles, image, 0, 0) +
            vertex * 3 + struct.pack("<3H", 0, 1, 2) * triangles)


def make_detail(levels, handles=0, radius=1.0):
    offsets, body = [], b""
    for level in levels:
        offsets.append(detail.HEADER.size + len(body))
        body += level + bytes(-len(level) % 4)
    return detail.HEADER.pack(len(levels), handles, radius, *offsets, *[0] * (4 - len(levels))) + body


def texels_of(blob):
    """RGBA [h, w, 4] of an old/ texture for the 3DS, unswizzled one texel at a time."""
    w, h, fmt, mips = pack._t3x(blob)
    data, out = np.frombuffer(blob, "<u2", w * h, pack.T3X.size), np.zeros((h, w, 4), np.uint8)
    for y in range(h):
        for x in range(w):
            z = sum((x >> b & 1) << 2 * b | (y >> b & 1) << 2 * b + 1 for b in range(3))
            v = int(data[(y // 8 * (w // 8) + x // 8) * 64 + z])
            out[y, x] = [c << 3 | c >> 2 for c in (v >> 11, v >> 6 & 31, v >> 1 & 31)] + [255 * (v & 1)]
    return out


def random_art(w, h, clear=True, seed=5):
    rng = np.random.default_rng(seed)
    five = rng.integers(0, 32, (h, w, 3), dtype=np.uint8)
    alpha = np.where(rng.random((h, w)) < 0.3, 0, 255).astype(np.uint8) if clear else np.full((h, w), 255, np.uint8)
    return five << 3 | five >> 2, alpha


class TimTest(unittest.TestCase):
    def setUp(self):
        self.tims = tim.parse_tims(make_tim([[0, 1, 2, 3], [4, 5, 6, 1]] * 2, CLUT) + make_tim([[1] * 8] * 4, CLUT, 704))

    def test_decode(self):
        rgb, kind = tim.decode(self.tims[0])
        self.assertEqual(rgb.shape, (4, 4, 3))
        self.assertEqual(rgb[0, 1].tolist(), [255, 0, 0])
        self.assertEqual(rgb[0, 3].tolist(), [0, 0, 255])
        self.assertEqual(kind[:2].tolist(), [[0, 1, 1, 1], [2, 2, 1, 1]])

    def test_find(self):
        page, clut = 11, 480 << 6                       # page 11: x = 704
        self.assertEqual(tim.find(self.tims, page, clut, [(0, 0), (7, 3)]), (1, [(0, 0), (7, 3)]))
        with self.assertRaises(ValueError):
            tim.find(self.tims, page, clut + 1, [(0, 0)])
        with self.assertRaises(ValueError):
            tim.find(self.tims, page, clut, [(9, 0)])


class ModelTest(unittest.TestCase):
    def test_sprite_colour(self):
        """The mine's glow is blue only by the colour in its packet; bit 0 of the code means the picture as it is."""
        def colour(word):
            body = struct.pack("<5I", 0x54E355E0, 0x3874FF, 0xA40097, word, 6)
            return model.packet(0xA6, 0, body, False).colours

        self.assertEqual(colour(0x2E782800), ((0, 0x28, 0x78),))
        self.assertEqual(colour(0x2F782800), (model.MODULATE_NEUTRAL,))

    def test_every_mode_has_the_documented_length(self):
        sizes = {0x20: 3, 0x21: 3, 0x24: 5, 0x25: 6, 0x28: 4, 0x29: 3, 0x2C: 7, 0x2D: 7, 0x30: 4, 0x31: 5, 0x34: 6,
                 0x35: 8, 0x38: 5, 0x39: 6, 0x3C: 8, 0x3D: 10, 0x40: 2, 0x48: 3, 0x4C: 3, 0x50: 3, 0x58: 5, 0x5C: 6,
                 0x84: 7, 0x85: 6, 0x8C: 9, 0x8D: 8, 0x94: 9, 0x95: 8, 0x9C: 12, 0x9D: 11, 0xA4: 5}
        for mode, words in sizes.items():
            for semi in (0, 2):
                flag = mode & 1 if mode < 0x40 else 0
                p = model.packet(mode | semi, flag, bytes(4 * words), True)
                self.assertEqual(p.semi, bool(semi) or mode == 0xA4)
            with self.assertRaises((ValueError, IndexError, struct.error)):
                model.packet(mode, 0, bytes(4 * (words - 2)), True)
        for mode, words in {0x20: 5, 0x28: 7, 0x30: 6, 0x38: 8}.items():      # one colour per vertex
            self.assertEqual(len(model.packet(mode, 4, bytes(4 * words), True).colours), 4 if mode & 8 else 3)

    def build(self, packets, normals=(), tims=(), images=(), splits=None):
        return unpack_model(model.build(model.parse_tmd(make_tmd(SQUARE, normals, packets))[0], tims, images, splits))

    def test_flat_quad(self):
        quad = struct.pack("<I4H", 0x00302010, 0, 1, 2, 3)
        ranges, v, index, radius = self.build([(0x29, 1, quad)])
        self.assertEqual(ranges, [(0, 6, pack.NO_TEXTURE, pack.OPAQUE, 0)])
        self.assertEqual(v[index[0]][5:9], (0x10, 0x20, 0x30, 255))
        self.assertAlmostEqual(radius, 100 * 2 ** 0.5, 3)
        for a, b, c in zip(index[0::3], index[1::3], index[2::3]):            # clockwise with y up
            (ax, ay), (bx, by), (cx, cy) = (v[i][:2] for i in (a, b, c))
            self.assertLess((bx - ax) * (cy - ay) - (cx - ax) * (by - ay), 0)

    def test_lit_two_sided_becomes_two_faces(self):
        body = struct.pack("<I4H", 0xFFFFFF, 0, 0, 1, 2)
        ranges, v, index, _ = self.build([(0x20, 2, body)], normals=[(0, 0, -4096)])
        self.assertEqual(ranges, [(0, 6, pack.NO_TEXTURE, pack.OPAQUE, pack.LIT)])
        self.assertEqual([v[i][9:12] for i in index], [(0, 0, -127)] * 3 + [(0, 0, 127)] * 3)

    def test_textured_layers(self):
        tims = tim.parse_tims(make_tim([[0, 1, 4, 1]] * 4, CLUT))
        uv = struct.pack("<BBHBBHBBHBBH", 0, 0, 480 << 6, 3, 0, 10 | 1 << 5, 0, 3, 0, 3, 3, 0)
        body = uv + struct.pack("<I4H", 0x808080, 0, 1, 2, 3)
        images = [texture.Placed(i, True, (0.0, 0.0, 1.0, 1.0), 4, 4) for i in range(3)]
        ranges, v, index, _ = self.build([(0x2D, 1, body)], tims=tims, images=images)
        self.assertEqual(ranges, [(0, 6, 0, pack.CUTOUT, pack.FADE)])
        self.assertAlmostEqual(v[index[0]][3], 0.125)
        ranges, *_ = self.build([(0x2F, 1, body)], tims=tims, images=images, splits={0: (1, 2)})
        self.assertEqual([(r[2], r[3]) for r in ranges], [(1, pack.CUTOUT), (2, pack.MIX + 1)])

    def test_line(self):
        ranges, v, index, _ = self.build([(0x40, 0, struct.pack("<I2H", 0xFF, 0, 1))])
        self.assertEqual(ranges[0][1:], (12, pack.NO_TEXTURE, pack.OPAQUE, pack.TWO_SIDED | pack.FADE))


class TextureTest(unittest.TestCase):
    def test_bleed_keeps_solid_texels(self):
        rgb = np.zeros((5, 5, 3), np.uint8)
        rgb[2, 2] = 200, 100, 50
        solid = np.zeros((5, 5), bool)
        solid[2, 2] = True
        self.assertTrue((texture.bleed(rgb, solid) == (200, 100, 50)).all())

    def test_wrapped_resize_is_seamless(self):
        x = np.arange(64)
        tile = np.repeat(np.rint(127 + 120 * np.sin(x / 64 * 2 * np.pi)).astype(np.uint8)[None], 31, 0)
        big = texture.resize(tile, 256, 256, wrap=True).astype(int)
        inner = np.abs(np.diff(big, axis=1)).max()
        self.assertLessEqual(np.abs(big[:, 0] - big[:, -1]).max(), inner)

    def test_atlas(self):
        rng = np.random.default_rng(3)
        images = {i: (rng.integers(1, 255, (h, w, 3), dtype=np.uint8), np.full((h, w), 255, np.uint8))
                  for i, (w, h) in enumerate([(16, 16), (8, 8), (32, 17), (60, 24), (4, 4)] * 12)}
        t = texture.Textures(256)
        placed = t.add_atlas(images)
        self.assertGreater(len(t.pixels), 1)
        for i, (rgb, _) in images.items():
            p = placed[i]
            u, v = p.map(0, 0)
            got = t.pixels[p.texture][int(v * 256), int(u * 256), :3]
            self.assertLess(np.abs(got.astype(int) - texture.enlarge(rgb, images[i][1], p.width * 2, p.height * 2)[1, 1, :3]).max(), 2)
        for a in placed.values():
            for b in placed.values():
                if a is not b and a.texture == b.texture:
                    apart = a.rect[2] <= b.rect[0] or b.rect[2] <= a.rect[0] or a.rect[3] <= b.rect[1] or b.rect[3] <= a.rect[1]
                    self.assertTrue(apart)

    def test_linux_mips(self):
        blob = texture.encode_linux(np.full((64, 64, 4), 77, np.uint8))
        self.assertTrue(pack._texture(blob, "linux", 64))
        self.assertEqual(set(blob[pack.IMAGE.size:]), {77})

    def test_same_image_is_stored_once(self):
        t = texture.Textures(64)
        rgb, alpha = np.zeros((8, 8, 3), np.uint8), np.full((8, 8), 255, np.uint8)
        self.assertIs(t.add(rgb, alpha), t.add(rgb.copy(), alpha.copy()))
        self.assertIsNot(t.add(rgb, alpha), t.add(rgb, alpha, wrap=True))


class OldTest(unittest.TestCase):
    """The original pixels, stored beside the new art."""

    def test_only_ps1_colours(self):
        rgb, alpha = random_art(16, 8)
        self.assertTrue((texture.quantise(rgb, alpha)[alpha > 0, :3] == rgb[alpha > 0]).all())
        self.assertFalse(texture.quantise(rgb, alpha)[alpha == 0].any())

    def test_linux_is_untouched(self):
        for clear in (False, True):
            rgb, alpha = random_art(64, 31, clear)
            blob = texture.encode_old(texture.quantise(rgb, alpha), "linux", 512)
            self.assertEqual(pack._old(blob, "linux", 512), (64, 31, clear))
            self.assertEqual(blob[pack.IMAGE.size:], texture.quantise(rgb, alpha).tobytes())

    def test_every_texel_is_found_on_the_3ds(self):
        for w, h in ((64, 31), (32, 32), (36, 76), (128, 108), (32, 30)):
            for most in (256, 512):
                rgb, alpha = random_art(w, h)
                art = texture.quantise(rgb, alpha)
                blob = texture.encode_old(art, "3ds-512", most)
                stored = texels_of(blob)
                self.assertEqual(pack._old(blob, "3ds-512", most)[:2], stored.shape[1::-1])
                sh, sw = stored.shape[:2]
                y, x = np.mgrid[0:h, 0:w]
                placed = texture.Placed(0, True, (0.0, 0.0, 1.0, 1.0), w, h)
                u, v = placed.map(x, y)
                self.assertTrue((stored[(v * sh).astype(int), (u * sw).astype(int)] == art).all())

    def test_wall_tiles_do_not_shift(self):
        self.assertEqual((texture.power_side(64, 256), texture.power_side(31, 256)), (64, 128))
        rows = np.arange(31, dtype=np.uint8)[:, None, None] * np.ones((1, 64, 4), np.uint8)
        stored = texture.stretch(rows, 64, 128)[:, 0, 0]
        fine = (np.arange(12800) + 0.5) / 12800                         # places down the tile
        edges = np.flatnonzero(np.diff(stored[(fine * 128).astype(int)])) / 12800 * 31
        self.assertLess(np.abs(edges - np.arange(1, 31)).max(), 1 / 6)

    def test_same_bytes_as_tex3ds(self):
        if not Path(texture.TEX3DS).exists():
            self.skipTest("no tex3ds")
        with tempfile.TemporaryDirectory() as tmp:
            for w, h in ((64, 32), (8, 128)):
                art = texture.quantise(*random_art(w, h))
                Image.fromarray(art).save(f"{tmp}/a.png")
                subprocess.run([texture.TEX3DS, "-f", "rgba5551", "-z", "none", "-o", f"{tmp}/a.t3x", f"{tmp}/a.png"], check=True)
                self.assertEqual(texture.encode_old(art, "3ds-256", 256), Path(f"{tmp}/a.t3x").read_bytes())

    def test_both_sets_share_the_layout(self):
        t = texture.Textures(256)
        art = {i: random_art(w, h, clear, i) for i, (w, h, clear) in
               enumerate([(16, 16, True), (31, 9, True), (8, 8, False), (4, 4, True), (60, 24, False)])}
        placed = t.add_atlas(art)
        wall = t.add(*random_art(64, 31, False), wrap=True)
        self.assertEqual([p.shape for p in t.old], [(128, 128, 4)] * wall.texture + [(31, 64, 4)])
        for i, (rgb, alpha) in art.items():
            u0, v0, u1, v1 = (int(128 * c) for c in placed[i].rect)
            page, want = t.old[placed[i].texture], texture.quantise(rgb, alpha)
            self.assertTrue((page[v0:v1, u0:u1] == want).all())
            self.assertTrue((page[v0 - 1, u0:u1] == want[0]).all() and (page[v0:v1, u1] == want[:, -1]).all())


class DetailTest(unittest.TestCase):
    IMAGES = [(0, 0, 0.0, 0.0, 1.0, 1.0), (pack.NO_TEXTURE, 0, 0.0, 0.0, 0.0, 0.0)]

    def check(self, blob, target="3ds-256", own=False):
        return detail.check(blob, target, self.IMAGES, own)

    def test_good(self):
        blob = make_detail([make_mesh(1200, 0, (0, 1), (100, 155)), make_mesh(600), make_mesh(299)], handles=2)
        self.assertEqual(self.check(blob), [1200, 600, 299])
        self.assertEqual(self.check(make_detail([make_mesh(5, pack.HD_TEXTURE)]), own=True), [5])

    def test_bad(self):
        fine = make_detail([make_mesh(20), make_mesh(10)])
        moved = bytearray(fine)
        moved[16:20] = struct.pack("<I", struct.unpack_from("<I", fine, 16)[0] + 2)
        index = bytearray(make_detail([make_mesh(20)]))
        index[-2:] = struct.pack("<H", 3)
        for name, blob in {
                "too many levels": detail.HEADER.pack(5, 0, 1.0, 0, 0, 0, 0) + bytes(99),
                "too many handles": make_detail([make_mesh(1)], handles=21),
                "a handle too high": make_detail([make_mesh(1, handle=(2, 255))], handles=2),
                "too much weight": make_detail([make_mesh(1, handle=(0, 1), weight=(128, 128))], handles=2),
                "over budget": make_detail([make_mesh(1261)]),
                "no triangles": make_detail([make_mesh(0)]),
                "a second level as fine": make_detail([make_mesh(20), make_mesh(20)]),
                "an image that is not there": make_detail([make_mesh(1, 2)]),
                "an image without texture": make_detail([make_mesh(1, 1)]),
                "a picture it does not have": make_detail([make_mesh(1, pack.HD_TEXTURE)]),
                "larger than it says": make_detail([make_mesh(1)], radius=0.5),
                "no radius": make_detail([make_mesh(1)], radius=float("nan")),
                "cut off": fine[:-4], "bytes too many": fine + bytes(4), "an odd offset": bytes(moved),
                "an index too high": bytes(index), "empty": b""}.items():
            with self.subTest(name), self.assertRaises((ValueError, struct.error)):
                self.check(blob)

    def test_finer_level_is_for_linux(self):
        fine, blob = make_detail([make_mesh(9001)], 3), make_detail([make_mesh(1200), make_mesh(601)], 3)
        joined = detail.join(fine, blob)
        self.assertEqual(self.check(joined, "linux"), [9001, 1200, 601])
        with self.assertRaises(ValueError):
            self.check(joined, "3ds-512")
        for bad in (make_detail([make_mesh(9001)], 2), make_detail([make_mesh(9003 - i) for i in range(3)], 3)):
            with self.assertRaises(ValueError):
                detail.join(bad, blob)

    def test_entries(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            t, images = texture.Textures(256), [texture.NOWHERE]
            self.assertEqual(detail.entries(tmp, "linux", t, images, 147), {})
            for folder in ("models", "textures"):
                (Path(tmp) / folder).mkdir()
            blob = make_detail([make_mesh(30, pack.HD_TEXTURE)])
            (Path(tmp) / "models" / "012.bin").write_bytes(blob)
            (Path(tmp) / "models" / "012.top.bin").write_bytes(make_detail([make_mesh(5000, pack.HD_TEXTURE)]))
            with self.assertRaises(ValueError):                             # its picture is missing
                detail.entries(tmp, "linux", texture.Textures(256), [], 147)
            Image.fromarray(np.full((512, 512, 4), 200, np.uint8)).save(Path(tmp) / "textures" / "012.png")
            self.assertEqual(detail.entries(tmp, "3ds-256", t, images, 147, top=True),
                             {"hdtex/012": struct.pack("<H", 1), "hd/012": blob})
            self.assertEqual((images[1].texture, images[1].alpha, t.pixels[0].shape, t.old), (0, True, (256, 256, 4), [None]))
            self.assertEqual(set(t.encode("linux", tmp, "high")), {"tex/000"})
            top = detail.entries(tmp, "linux", texture.Textures(256), [], 147, top=True)["hd/012"]
            self.assertEqual(detail.HEADER.unpack_from(top)[0], 2)
            for number, shade in ((13, 200), (14, 90)):                    # one picture for two poses; another one
                (Path(tmp) / "models" / f"{number:03d}.bin").write_bytes(blob)
                Image.fromarray(np.full((512, 512, 4), shade, np.uint8)).save(Path(tmp) / "textures" / f"{number:03d}.png")
            many, made = [texture.NOWHERE], texture.Textures(256)
            got = detail.entries(tmp, "3ds-256", made, many, 147)
            self.assertEqual([got[f"hdtex/0{n}"] for n in (12, 13, 14)], [struct.pack("<H", n) for n in (1, 1, 2)])
            self.assertEqual((len(many), len(made.pixels)), (3, 2))
            (Path(tmp) / "models" / "147.bin").write_bytes(blob)
            with self.assertRaises(ValueError):
                detail.entries(tmp, "linux", t, images, 147)


class PackTest(unittest.TestCase):
    def test_round_trip(self):
        entries = {"b": b"xyz", "a/1": bytes(300), "a": b""}
        data = pack.build(entries)
        self.assertEqual(pack.read(data), entries)
        self.assertEqual(data, pack.build(dict(reversed(entries.items()))))
        with self.assertRaises(ValueError):
            pack.read(data + b"\0")

    def test_textures_come_last(self):
        data = pack.build({"walls/00": b"w", "tex/000": b"t", "images": b"i"})
        at = {data[p:p + 24].split(b"\0")[0]: struct.unpack_from("<I", data, p + 24)[0]
              for p in range(16, 16 + 3 * 32, 32)}
        self.assertEqual(list(at), [b"images", b"tex/000", b"walls/00"])
        self.assertEqual(max(at, key=at.get), b"tex/000")
        swapped = bytearray(data)                                             # exchange two offsets
        swapped[16 + 32 + 24:16 + 32 + 28], swapped[16 + 64 + 24:16 + 64 + 28] = \
            data[16 + 64 + 24:16 + 64 + 28], data[16 + 32 + 24:16 + 32 + 28]
        with self.assertRaises(ValueError):
            pack.read(bytes(swapped))

    def test_original_textures_come_last_too(self):
        data = pack.build({"old/000": b"o", "tex/000": b"t", "sfx/00": b"s", "hdtex/000": b"h"})
        at = {name: data.index(blob, 16 + 4 * 32) for name, blob in (("sfx", b"s"), ("hdtex", b"h"), ("tex", b"t"), ("old", b"o"))}
        self.assertLess(max(at["sfx"], at["hdtex"]), min(at["tex"], at["old"]))
        self.assertEqual(pack.read(data)["old/000"], b"o")

    def test_a_rejected_file_changes_nothing(self):
        def refuse(part):
            self.assertEqual((part.read_bytes(), path.read_bytes()), (b"new", b"old"))
            raise ValueError
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "n2o.pak"
            pack.write_atomic(path, b"old")
            with self.assertRaises(ValueError):
                pack.write_atomic(path, b"new", refuse)
            self.assertEqual([p.name for p in Path(tmp).iterdir()], ["n2o.pak"])
            self.assertEqual(path.read_bytes(), b"old")

    def whole(self, target):
        """Every entry a pack needs, from made-up art."""
        size = 512 if target == "linux" else 256
        t = texture.Textures(size)
        placed = t.add_atlas({0: random_art(16, 16)})
        wall = t.add(*random_art(64, 31, False), wrap=True)
        images = [placed[0], texture.NOWHERE, t.add(*random_art(32, 32))]
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            for folder in ("models", "textures"):
                (Path(tmp) / folder).mkdir()
            (Path(tmp) / "models/003.bin").write_bytes(make_detail([make_mesh(7, pack.HD_TEXTURE)]))
            Image.fromarray(np.full((512, 512, 4), 255, np.uint8)).save(Path(tmp) / "textures/003.png")
            entries = detail.entries(tmp, target, t, images, pack.MODELS)
            images.append(t.add_exact(*n2o_logo.sheet(target)))
            entries |= t.encode("linux", tmp, "low")
        if target != "linux":                                               # tex3ds may not be installed
            raw = sum((size >> i) ** 2 // 2 for i in range(6))
            for i, art in enumerate(t.old):
                clear = art is not None and bool((art[..., 3] == 0).any())
                fmt = pack.T3X_ETC1A4 if clear else pack.T3X_ETC1
                entries[f"tex/{i:03d}"] = pack.t3x_header(size, size, fmt, 5, raw << clear) + bytes(raw << clear)
                if i in t.exact:
                    h, w = t.pixels[i].shape[:2]
                    entries[f"tex/{i:03d}"] = pack.t3x_header(w, h, pack.T3X_RGBA8, 0, 4 * w * h) + bytes(4 * w * h)
                if art is not None:
                    entries[f"old/{i:03d}"] = texture.encode_old(art, target, size)
        level = struct.pack("<3I", 0, 0, 12) + struct.pack("<I", 192) + bytes(0x1608 + 136 * 192)
        silence = sound.encode_dsp(sound.library(self.tools.name), np.zeros(28), 11025)
        entries |= {f"level/{i:02d}": level for i in range(pack.LEVELS)}
        entries |= {f"walls/{i:02d}": wall.ref() * 256 for i in range(pack.LEVELS)}
        entries |= {f"model/{i:03d}": pack.MODEL_HEADER.pack(0, 0, 0, 0.0) for i in range(pack.MODELS)}
        entries |= {f"sfx/{i:02d}": silence for i in range(pack.SOUNDS)}
        return entries | {"images": b"".join(i.ref() for i in images), "backdrops": bytes(32), "buttons": struct.pack("<H", 0),
                          "logo": struct.pack("<H", len(images) - 1), "text/english": text.build(TextTest.LINES)}

    @classmethod
    def setUpClass(cls):
        cls.tools = tempfile.TemporaryDirectory()

    @classmethod
    def tearDownClass(cls):
        cls.tools.cleanup()

    def test_check_a_whole_pack(self):
        for target in ("linux", "3ds-256"):
            size, entries = 512 if target == "linux" else 256, self.whole(target)
            path = Path(self.tools.name) / "n2o.pak"

            def problems(change):
                path.write_bytes(pack.build({n: b for n, b in (entries | change).items() if b is not None}))
                return pack.check(path, target, size, {})
            self.assertEqual(problems({}), [])
            logo = "tex/%03d" % (len([n for n in entries if n.startswith("tex/")]) - 1)
            wall, small, sprite = (entries[f"old/{i:03d}"] for i in (1, 0, 2))
            for name, change in {
                    "no original": {"old/001": None}, "an original too many": {"old/009": wall},
                    "a tile of another size": {"old/001": texture.encode_old(np.full((32, 64, 4), 255, np.uint8), target, 64)},
                    "a filtered page": {"old/000": texture.encode_old(np.zeros((256, 256, 4), np.uint8), target, 256)},
                    "originals swapped": {"old/001": sprite}, "cut off": {"old/000": small[:-2]},
                    "clear texels with a colour": {"old/002": sprite[:-1200] + b"\x08" * 1200},
                    "no detailed model": {"hd/003": None}, "no picture": {"hdtex/003": None},
                    "a backdrop that is not there": {"backdrops": struct.pack("<16H", *range(90, 106))},
                    "no logo": {"logo": None}, "another picture with a shape of its own": {"logo": struct.pack("<H", 0)},
                    "a logo cut off": {logo: entries[logo][:-4]},
                    "no buttons": {"buttons": None}, "buttons that are not there": {"buttons": struct.pack("<H", 99)},
                    "a picture that is not there": {"hdtex/003": struct.pack("<H", 99)},
                    "a broken detailed model": {"hd/003": entries["hd/003"][:-4]},
                    "an unknown entry": {"hd/3": b""}}.items():
                with self.subTest(name, target=target):
                    self.assertTrue(problems(change))

    def test_check_reports(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "n2o.pak"
            path.write_bytes(pack.build({"images": pack.REF.pack(5, 0, 0, 0, 1, 1)}))
            problems = pack.check(path, "linux", 256, {"table/classes": 480})
            self.assertIn("table/classes: missing", problems)
            self.assertTrue(any(p.startswith("images: bad image reference") for p in problems))
            self.assertIn("level/00: missing", problems)


class SoundTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.lib = sound.library(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_ps1_blocks(self):
        silent = bytes(16)
        step = bytes([12, 0]) + bytes([0x11] * 14)                            # +1 per sample, no filter
        self.assertEqual(sound.decode_ps1(step + bytes([0, 1]) + bytes(14) + silent), ([1] * 28 + [0] * 28, None))
        self.assertEqual(sound.decode_ps1(bytes([12, 4]) + step[2:] + bytes([12, 3]) + step[2:]), ([1] * 56, 0))

    def test_round_trip_lengths(self):
        wave = 9000 * np.sin(np.arange(4001) * 0.05)
        for n in (14, 15, 20, 27, 28, 4001):
            blob = sound.encode_dsp(self.lib, wave[:n], 22050)
            sound.check_dsp(blob)
            out, _ = sound.decode_dsp(self.lib, blob)
            self.assertEqual(len(out), n)
            self.assertGreater(sound.snr(np.rint(wave[:n]), out), 25)

    def test_loop_has_no_click(self):
        n = 14 * 200
        wave = 9000 * np.cos(np.arange(n) * 2 * np.pi * 8 / n)
        for start in (0, 14 * 25):
            blob = sound.encode_dsp(self.lib, wave, 22050, loop=start)
            sound.check_dsp(blob)
            d = sound.parse_dsp(blob)
            first, end = sound.decode_dsp(self.lib, blob)
            self.assertEqual(d["start"], start // 14 * 16 + 2)
            if start == 0:
                again, _ = sound.decode_dsp(self.lib, blob, d["loop_history"])
                self.assertLess(np.abs(again.astype(int) - first).max(), 40)
                self.assertLess(max(abs(a - b) for a, b in zip(end, d["loop_history"])), 200)

    def test_alias_table(self):
        self.assertEqual(sorted(sound.ALIAS), list(range(52, 71)))
        self.assertEqual((sound.rate(0), sound.rate(60)), (11025, 44100))


class TextTest(unittest.TestCase):
    LINES = b"".join(b'ENG%05d "x"\r\n' % n for n in text.NEEDED)

    def test_parse_as_the_game_does(self):
        data = (b';ENG00001 "out" - \r\n\r\nENG00102 "Paused" \t\r\nENG00103\t"a  b\tc\r\n d" ;x\r\nENG00007 ""\r\n'
                b'-\r\nENG00104 "after the end"')
        self.assertEqual(text.parse(data), {102: b"Paused", 103: b"a b c\n d", 7: b""})
        with self.assertRaises(ValueError):
            text.parse(b'ENG00102 "never closed')

    def test_build(self):
        blob = text.build(b'ENG00900 "back"\n' + self.LINES)
        text.check(blob)
        count = text.HEADER.unpack_from(blob)[0]
        lines = dict(text.LINE.unpack_from(blob, 4 + 8 * i) for i in range(count))
        self.assertEqual(list(lines), sorted([900, *text.NEEDED]))
        self.assertEqual(blob[lines[900]:].split(b"\0")[0], b"back")
        with self.assertRaises(ValueError):
            text.build(b'ENG00900 "back"')
        with self.assertRaises(ValueError):
            text.check(blob[:-1])

    def test_find(self):
        def record(name):
            raw = bytes(32) + bytes([len(name)]) + name
            return bytes([len(raw)]) + raw[1:]
        folder = record(b"A.TXT;1").ljust(text.n2o_tubes.USER_LEN, b"\0") + record(b"LANG")
        self.assertEqual(text.find(folder, "LANG")[33:], b"LANG")
        with self.assertRaises(ValueError):
            text.find(folder, "B")


class ConvertTest(unittest.TestCase):
    def test_small(self):
        for (w, h), small in {(32, 30): False, (31, 64): True, (32, 29): True, (128, 25): False}.items():
            self.assertEqual(n2o_convert.is_small(np.zeros((h, w))), small)

    def test_upscaler(self):
        with tempfile.TemporaryDirectory() as tmp:
            rgb, alpha = np.full((16, 16, 3), 90, np.uint8), np.full((16, 16), 255, np.uint8)

            def scaler(folder=tmp, **options):
                return n2o_hd.Upscaler(tmp, folder, 256, **options)
            Image.fromarray(np.full((256, 256, 4), (60, 90, 120, 255), np.uint8)).save(
                Path(tmp) / f"{n2o_hd.key_of(rgb, alpha, True)}.png")
            out = scaler()(rgb, alpha, 256, 256, True)
            self.assertEqual(out.shape, (256, 256, 4))
            self.assertEqual(np.unique(out[..., :3]).tolist(), [90])        # the upscaler's tint is gone
            again = scaler()
            again.finish = None                                             # kept from the first time
            self.assertEqual(again(rgb, alpha, 256, 256, True).tolist(), out.tolist())
            plain = scaler(Path(tmp) / "none", plain=[(rgb, alpha, False)])
            plain.prepare([(rgb, alpha, False)])                            # nothing to run on the GPU
            self.assertEqual(plain(rgb, alpha, 32, 32, False)[0, 0].tolist(), [90, 90, 90, 255])

    def test_match_restores_contrast_and_keeps_detail(self):
        rng = np.random.default_rng(1)
        rgb = rng.integers(60, 200, (31, 64, 3), dtype=np.uint8)
        fine = rng.integers(-20, 21, (31 * 16, 64 * 16, 1))
        big = np.clip(rgb.repeat(16, 0).repeat(16, 1) * 0.4 + 110 + fine, 0, 255).astype(np.uint8)
        out = n2o_hd.match(big, rgb, True)

        def error(picture):
            return np.abs(picture.reshape(31, 16, 64, 16, 3).mean((1, 3)) - rgb).mean()
        self.assertLess(error(out), error(big) / 2)
        self.assertGreater(out[:16, :16].std(), 8)

    def test_animation_frames_agree(self):
        rng = np.random.default_rng(2)
        first = (*random_art(64, 31, False), True)
        out, out_first = (rng.integers(0, 256, (496, 512, 4), dtype=np.uint8) for _ in range(2))
        rolled = np.roll(np.dstack(first[:2]), 5, 1)
        self.assertTrue((n2o_hd.follow(out, rolled, first, out_first, True) == np.roll(out_first, 40, 1)).all())
        moving = np.dstack(first[:2])
        moving[:, :32] ^= 0x80
        got = n2o_hd.follow(out, moving, first, out_first, True)
        self.assertTrue((got[:, 300:470] == out_first[:, 300:470]).all() and (got[:, 40:210] == out[:, 40:210]).all())

    def test_parts_of_an_image_share_its_colours(self):
        with tempfile.TemporaryDirectory() as tmp:
            rgb, alpha = random_art(16, 16, False)
            half = np.where(np.arange(16) < 8, 255, 0).astype(np.uint8) * np.ones((16, 1), np.uint8)
            whole, piece = (rgb, alpha, False), (rgb, half, False)
            for image, shade in ((whole, 40), (piece, 220)):
                Image.fromarray(np.full((256, 256, 4), shade, np.uint8)).save(Path(tmp) / f"{n2o_hd.key_of(*image)}.png")
            scaler = n2o_hd.Upscaler(tmp, tmp, 512, colours=[(piece, whole)])
            self.assertTrue((scaler(rgb, half, 64, 64, False)[..., :3] == scaler(rgb, alpha, 64, 64, False)[..., :3]).all())
            self.assertEqual(set(scaler(rgb, half, 64, 64, False)[..., 3].ravel().tolist()), {220})

    def test_soft_box(self):
        share = n2o_hd.soft_box((4, 8, 16, 16), (16, 32), (64, 128))[..., 0]
        self.assertEqual((share[40, 40], share[0, 0], share[-1, 40], share[40, -1]), (1, 0, 1, 0))
        self.assertLess(np.abs(np.diff(share, axis=0)).max(), 0.2)


if __name__ == "__main__":
    unittest.main()
