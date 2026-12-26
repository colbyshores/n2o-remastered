#!/usr/bin/env python3
"""The HOME Menu banner's sound, made from the player's disc: "I want you to trip like I do", her voice alone, from the
break of CD track 2, Trip Like I Do (owner, 2026-12-25).

Found by transcribing the track file: the line lies at 202.4-204.4 s from the file's first byte, in the one bar where
the beat drops out (it comes back at 204.50 s). The cue's INDEX 01 is 2.00 s into the file, and the times below count
from it, so they are 2 s less. Demucs (htdemucs, two stems) takes the voice from the music over a seven-second window,
so that the model hears the bars around it. The voice is kept from the start of her line and runs on past it into the
nearly silent stem (about -60 dB once the beat is back), fading out over 0.55 s, so the last word dies away. The owner
chose this cut by ear over two others (the start from the original mix, or raised). The banner sound may last about three seconds; stereo,
16 bits, 22050 Hz, as bannertool wants it.

The build does not run this: its result is committed as banner/banner.wav (owner, 2026-12-25), and this records how it
was made. To make it again: a venv of sound-requirements.txt (Demucs and PyTorch, about 1 GB), then this script with
--out banner/banner.wav, then tools/build_port.sh banner. The same disc gives the same bytes.

usage: sound.py [--disc disc/n2o.cue] [--out build-assets/banner/banner.wav]"""
import argparse
import os
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np
import soundfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from n2o_sound import audio_tracks  # noqa: E402

TRACK = 2
WINDOW = 198.0, 205.0               # what Demucs hears, seconds from the track's INDEX 01 (file 200-207 s)
START, END = 200.40, 202.85         # her line and its tail, the same seconds (file 202.40-204.85 s)
FADE_IN, FADE_OUT = 0.010, 0.55     # no click at the start; the last word dies away
RATE, CD_RATE = 22050, 44100
PEAK = 0.89                         # -1 dB: the HOME Menu plays it as it is


def voice(cue, work):
    file, offset = audio_tracks(cue)[TRACK]
    first, count = int(WINDOW[0] * CD_RATE), int((WINDOW[1] - WINDOW[0]) * CD_RATE)
    pcm = np.fromfile(file, "<i2", count=count * 2, offset=offset + first * 4).reshape(-1, 2)
    soundfile.write(work / "window.wav", pcm, CD_RATE, subtype="PCM_16")
    subprocess.run([sys.executable, "-m", "demucs.separate", "--two-stems=vocals", "-n", "htdemucs", "--shifts", "0",
                    "-j", "1", "-o", str(work), str(work / "window.wav")], check=True, capture_output=True,
                   env={**os.environ, "OMP_NUM_THREADS": "4"})
    vocals, rate = soundfile.read(work / "htdemucs" / "window" / "vocals.wav", dtype="float32")
    assert rate == CD_RATE
    a, b = round((START - WINDOW[0]) * CD_RATE), round((END - WINDOW[0]) * CD_RATE)
    return np.ascontiguousarray(vocals[a:b])


def finish(cd):
    command = ["ffmpeg", "-v", "error", "-threads", "1", "-f", "f32le", "-ar", str(CD_RATE), "-ac", "2", "-i", "-",
               "-af", f"aresample={RATE}:resampler=soxr:precision=28", "-f", "f32le", "-"]
    done = subprocess.run(command, input=cd.astype("<f4").tobytes(), capture_output=True, check=True)
    out = np.frombuffer(done.stdout, "<f4").reshape(-1, 2).copy()
    ramp_in, ramp_out = int(FADE_IN * RATE), int(FADE_OUT * RATE)
    out[:ramp_in] *= np.linspace(0, 1, ramp_in, dtype=np.float32)[:, None]
    out[-ramp_out:] *= (np.linspace(1, 0, ramp_out, dtype=np.float32) ** 2)[:, None]
    out *= PEAK / max(float(np.abs(out).max()), 1e-6)
    return np.round(out * 32767).astype("<i2")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--disc", default=str(ROOT / "disc" / "n2o.cue"))
    ap.add_argument("--out", default=str(ROOT / "build-assets" / "banner" / "banner.wav"))
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as work:
        samples = finish(voice(a.disc, Path(work)))
    Path(a.out).parent.mkdir(parents=True, exist_ok=True)
    with wave.open(a.out, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(samples.tobytes())
    print(f"{a.out}: {len(samples) / RATE:.2f} s, her voice from track {TRACK} at {START}-{END} s")


if __name__ == "__main__":
    main()
