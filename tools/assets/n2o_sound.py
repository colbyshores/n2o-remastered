"""Sound effects (PSXSND.SND) and CD music to standard mono .dsp files (DSP-ADPCM)."""
import ctypes
import re
import struct
import subprocess
from pathlib import Path

import numpy as np

import n2o_pack as pack

HERE = Path(__file__).resolve().parent
SPU_RATE, SPU_UNITY = 44100, 0x1000
MUSIC_RATE = 32000
SECTOR = 2352
FIRST_TRACK, LAST_TRACK = 2, 11
DEFAULT_PITCH = 0x400

# From func_8004BCE4, which fills the game's sound table after loading the file: the SPU pitch of
# each sound (0x1000 = 44100 Hz) and, for 52-70, which sample of the file it replays.
PITCH = {9: 0x800, 11: 0x800, 14: 0x5F4, 15: 0x800, 23: 0x658, 31: 0x590, 38: 0x39C,
         52: 0x658, 53: 0x800, 54: 0x270, 55: 0x658, 56: 0x800, 57: 0x800, 58: 0x800, 59: 0xED8,
         60: 0x1000, 61: 0x800, 62: 0x200, 63: 0x400, 64: 0x320, 65: 0x2BC, 66: 0x800, 67: 0x800,
         68: 0x708, 69: 0x320, 70: 0x800}
ALIAS = {52: 10, 53: 10, 54: 0, 55: 18, 56: 40, 57: 35, 58: 33, 59: 33, 60: 41, 61: 35, 62: 22,
         63: 11, 64: 33, 65: 8, 66: 3, 67: 4, 68: 16, 69: 0, 70: 31}

HEADER = struct.Struct(">3I2H3I16hH H2hH2h22x")          # 96 bytes
XA_FILTERS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))


def pitch(number):
    return PITCH.get(number, DEFAULT_PITCH)


def rate(number):
    return round(pitch(number) * SPU_RATE / SPU_UNITY)


def split_bank(data):
    """The samples of PSXSND.SND: (offset, size) pairs, then PS1 ADPCM."""
    count = struct.unpack_from("<I", data)[0] // 8
    pairs = [struct.unpack_from("<II", data, 8 * i) for i in range(count)]
    return [data[offset:offset + size] for offset, size in pairs]


def decode_ps1(blocks, history=(0, 0)):
    """(samples, loop start or None). Stops after the block that ends the sound."""
    out, loop, (h1, h2) = [], None, history
    for at in range(0, len(blocks) - 15, 16):
        shift, flags = blocks[at] & 15, blocks[at + 1]
        f1, f2 = XA_FILTERS[min(blocks[at] >> 4, 4)]
        if flags & 4:
            loop = at // 16 * 28
        if flags == 7:                  # the silent block that parks a finished voice
            return out, None
        for i in range(28):
            nibble = blocks[at + 2 + i // 2] >> (4 * (i & 1)) & 15
            step = (nibble - 16 if nibble > 7 else nibble) << 12 >> min(shift, 12)
            v = max(-32768, min(32767, step + (h1 * f1 + h2 * f2 + 32 >> 6)))
            out.append(v)
            h1, h2 = v, h1
        if flags & 1:
            return out, loop if flags & 2 else None
    return out, None


def library(work):
    """The vendored encoder as a shared library, built on first use."""
    sources = [HERE / "dsp_batch.c", HERE / "third_party" / "dspadpcm" / "grok.c"]
    built = Path(work) / "dspadpcm.so"
    if not built.exists() or built.stat().st_mtime < max(s.stat().st_mtime for s in sources):
        built.parent.mkdir(parents=True, exist_ok=True)
        part = built.with_suffix(".part")
        subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-o", part, *sources, "-lm"], check=True)
        part.replace(built)
    return ctypes.CDLL(str(built))


def _array(values, kind=np.int16):
    values = np.ascontiguousarray(values, kind)
    return values, values.ctypes.data_as(ctypes.c_void_p)


def coefficients(lib, pcm):
    pcm, p = _array(pcm)
    coefs, c = _array(np.zeros(16, np.int16))
    lib.DSPCorrelateCoefs(p, len(pcm), c)
    return coefs


def run(lib, function, data, samples, coefs, history, out):
    history, h = _array(np.array(history, np.int16))
    getattr(lib, function)(_array(data, data.dtype)[1], samples, _array(coefs)[1], h, out.ctypes.data_as(ctypes.c_void_p))
    return int(history[0]), int(history[1])


def nibble(sample):
    return sample // 14 * 16 + sample % 14 + 2


def encode_dsp(lib, pcm, sample_rate, loop=None):
    """A .dsp file. loop = first sample of the loop, which runs to the end; it must start a frame."""
    pcm = np.asarray(pcm, np.int16)
    n = len(pcm)
    coefs, data = coefficients(lib, pcm), np.zeros((n + 13) // 14 * 8, np.uint8)
    start = (0, 0)
    if loop is not None:
        if loop % 14:
            raise ValueError("the loop does not start on a frame")
        # The first frame of the loop must decode the same after the last sample as on entry, so a
        # loop from sample 0 is encoded from the history it wraps to.
        for _ in range(8 if loop == 0 else 1):
            end = run(lib, "dsp_encode", pcm, n, coefs, start, data)
            if loop or end == start:
                break
            start = end
        start = start if loop == 0 else (0, 0)
        run(lib, "dsp_encode", pcm, n, coefs, start, data)
    else:
        run(lib, "dsp_encode", pcm, n, coefs, start, data)
    at = loop or 0
    before = np.zeros(max(at, 1), np.int16)
    loop_history = run(lib, "dsp_decode", data, at, coefs, start, before) if at else start
    size = n // 14 * 8 + (n % 14 and 1 + (n % 14 + 1) // 2)
    nibbles = n // 14 * 16 + (n % 14 and n % 14 + 2)
    looped = loop is not None
    header = HEADER.pack(n, nibbles, sample_rate, looped, 0, nibble(at), nibble(n - 1), nibble(0), *map(int, coefs),
                         0, int(data[0]), *start, *((int(data[at // 14 * 8]), *loop_history) if looped else (0, 0, 0)))
    return header + data.tobytes()[:size]


def parse_dsp(blob):
    f = HEADER.unpack_from(blob)
    return {"samples": f[0], "rate": f[2], "loop": f[3], "start": f[5], "end": f[6],
            "coefs": np.array(f[8:24], np.int16), "ps": f[25], "history": f[26:28], "loop_ps": f[28],
            "loop_history": f[29:31], "data": np.frombuffer(blob, np.uint8, offset=HEADER.size)}


def decode_dsp(lib, blob, history=None):
    """(samples, final history) of a .dsp file."""
    d = parse_dsp(blob)
    data = np.concatenate([d["data"], np.zeros(8, np.uint8)])
    out = np.zeros(d["samples"], np.int16)
    return out, run(lib, "dsp_decode", data, len(out), d["coefs"], history or d["history"], out)


def check_dsp(blob):
    d = parse_dsp(blob)
    n = d["samples"]
    if not n or len(d["data"]) != n // 14 * 8 + (n % 14 and 1 + (n % 14 + 1) // 2):
        raise ValueError("wrong length")
    if not 1000 <= d["rate"] <= 48000 or d["loop"] > 1 or d["ps"] != d["data"][0] or d["end"] != nibble(n - 1):
        raise ValueError("bad .dsp header")
    if d["loop"] and d["loop_ps"] != d["data"][(d["start"] - 2) // 16 * 8]:
        raise ValueError("bad loop")


def snr(reference, decoded):
    """Signal to noise in dB."""
    reference = np.asarray(reference, np.float64)
    noise = ((reference - decoded) ** 2).sum()
    return 10 * np.log10(max((reference ** 2).sum(), 1.0) / max(noise, 1e-9))


def effects(bank, lib):
    """({sfx/NN: .dsp}, {number: SNR in dB}). 0-51 are the file's samples, 52-70 the game's aliases."""
    samples = [decode_ps1(blocks) for blocks in split_bank(bank)]
    entries, quality = {}, {}
    for number in [*range(len(samples)), *sorted(ALIAS)]:
        pcm, loop = samples[ALIAS.get(number, number)]
        if loop is not None:            # a second turn, so the PS1 filter has settled into the loop
            blocks = split_bank(bank)[ALIAS.get(number, number)]
            pcm, _ = decode_ps1(blocks[loop // 28 * 16:], (pcm[-1], pcm[-2])) if loop == 0 else (pcm, None)
        pcm = pcm or [0] * 14
        blob = encode_dsp(lib, pcm, rate(number), loop)
        entries[f"sfx/{number:02d}"] = blob
        quality[number] = snr(pcm, decode_dsp(lib, blob)[0])
    return entries, quality


def audio_tracks(cue):
    """{track number: (file, byte offset of INDEX 01)} for the audio tracks of a one-file-per-track cue."""
    tracks, file, number = {}, None, None
    for line in Path(cue).read_text(errors="replace").splitlines():
        if m := re.match(r'\s*FILE\s+"([^"]+)"', line, re.I):
            file = Path(cue).parent / m[1]
        elif m := re.match(r"\s*TRACK\s+(\d+)\s+(\S+)", line, re.I):
            number = int(m[1]) if m[2].upper() == "AUDIO" else None
        elif number and (m := re.match(r"\s*INDEX\s+01\s+(\d+):(\d+):(\d+)", line, re.I)):
            minute, second, frame = map(int, m.groups())
            tracks[number] = (file, ((minute * 60 + second) * 75 + frame) * SECTOR)
    return tracks


def resample(file, offset):
    """(44100 Hz stereo s16, 32000 Hz mono floats in s16 units): left and right averaged."""
    raw = np.fromfile(file, "<i2", offset=offset)
    stereo = raw[:len(raw) // 2 * 2].reshape(-1, 2)
    command = ["ffmpeg", "-v", "error", "-threads", "1", "-f", "f32le", "-ar", "44100", "-ac", "1", "-i", "-",
               "-af", f"aresample={MUSIC_RATE}:resampler=soxr:precision=28", "-f", "f32le", "-"]
    mono = (stereo.mean(1, dtype=np.float32) / 32768).astype("<f4")
    done = subprocess.run(command, input=mono.tobytes(), capture_output=True, check=True)
    return stereo, np.frombuffer(done.stdout, "<f4") * 32768


def music_gain(tracks):
    """One gain for every track, so their balance stays. Averaging cannot clip, but the CD is mastered
    to full scale and the resampler's low-pass overshoots it."""
    peak = max(float(np.abs(resample(file, offset)[1]).max()) for file, offset in tracks)
    return min(1.0, 32767 / peak)


def convert_track(lib, file, offset, gain, out):
    """Writes one music file; returns measurements for the log."""
    stereo, mono = resample(file, offset)
    pcm = np.rint(mono * gain).astype(np.int16)
    blob = encode_dsp(lib, pcm, MUSIC_RATE)
    pack.write_atomic(out, blob)

    def level(x):
        return 20 * np.log10(max(np.sqrt(np.mean(np.square(x, dtype=np.float64))), 1e-9) / 32768)
    return {"seconds": len(pcm) / MUSIC_RATE, "snr": snr(pcm, decode_dsp(lib, blob)[0]), "level": level(pcm),
            "mono": level(stereo.mean(1, dtype=np.float32)), "stereo": level(stereo)}
