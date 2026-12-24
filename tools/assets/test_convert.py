#!/usr/bin/env python3
"""Tests on synthetic data; no disc needed. Run: python3 tools/assets/test_convert.py"""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import n2o_convert                  # noqa: E402
import n2o_hd                       # noqa: E402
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

    def test_upscaler_shrinks_from_the_master(self):
        with tempfile.TemporaryDirectory() as tmp:
            rgb, alpha = np.full((16, 16, 3), 90, np.uint8), np.full((16, 16), 255, np.uint8)
            from PIL import Image
            Image.fromarray(np.full((256, 256, 4), 90, np.uint8)).save(
                Path(tmp) / f"{n2o_hd.key_of(rgb, alpha, True)}.png")
            out = n2o_hd.Upscaler(tmp, tmp, 256)(rgb, alpha, 256, 256, True)
            self.assertEqual(out.shape, (256, 256, 4))
            self.assertEqual(set(out.ravel().tolist()), {90})
            plain = n2o_hd.Upscaler(tmp, Path(tmp) / "none", 256, [(rgb, alpha, False)])
            plain.prepare([(rgb, alpha, False)])                              # nothing to run on the GPU
            self.assertEqual(plain(rgb, alpha, 32, 32, False)[0, 0].tolist(), [90, 90, 90, 255])


if __name__ == "__main__":
    unittest.main()
