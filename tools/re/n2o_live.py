#!/usr/bin/env python3
"""n2o_live.py v1.00 -- watches the original game's state in the recompiled build, headless.

    n2o_live.py PLAN.json OUT.jsonl [--port 4391] [--build DIR]

PLAN.json: {"presses": [[frame, "button", hold_frames], ...], "end": frame,
            "from": first frame to sample, "read": [["0x8011B160", 1536], ...]}
Each line of OUT.jsonl is {"frame": n, "0x8011B160": "hex", ...}, one per frame the host managed to
sample. The frame counter and the reads are separate requests, so use game+0x2B0 (clock) as the time.
Works on a throwaway copy of build-release with mods off, as tools/smoke/n2o_smoke.py does.
"""
import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "smoke"))
import n2o_smoke as smoke    # noqa: E402

BITS = {"select": 0, "start": 3, "up": 4, "right": 5, "down": 6, "left": 7, "l2": 8, "r2": 9, "l1": 10,
        "r1": 11, "triangle": 12, "circle": 13, "cross": 14, "square": 15}


def route(presses):
    """Overlapping presses (frame, button, hold) as (frames, pad word) runs."""
    edges = sorted({f for at, _, hold in presses for f in (at, at + hold)})
    for a, b in zip(edges, edges[1:]):
        word = smoke.IDLE
        for at, button, hold in presses:
            if at <= a < at + hold:
                word &= ~(1 << BITS[button])
        yield b - a, word


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("plan", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--port", type=int, default=4391)
    ap.add_argument("--build", type=Path, default=ROOT / "build-release")
    a = ap.parse_args()
    plan = json.loads(a.plan.read_text())
    smoke.PORT = a.port
    with socket.socket() as probe:             # never talk to a game somebody else started
        if probe.connect_ex(("127.0.0.1", a.port)) == 0:
            raise SystemExit(f"port {a.port} is in use, pick another with --port")
    box = smoke.make_sandbox(a.build)
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env["SDL_VIDEO_DRIVER"] = "dummy"
    with open(a.out.with_suffix(".log"), "w") as log, open(a.out, "w") as out:
        proc = subprocess.Popen(["nice", "-n", "15", f"./{smoke.EXE}", "--headless", "--no-launcher",
                                 "--debug-port", str(a.port), "--memcard-dir", str(box / "memcards"),
                                 "--disc", str(ROOT / "disc" / "n2o.cue")],
                                cwd=box, env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            if not smoke.wait_port(proc):
                raise SystemExit(f"debug port never opened, see {log.name}")
            smoke.send({"cmd": "input_route_clear"})
            for frames, buttons in route(plan["presses"]):
                smoke.send({"cmd": "input_route_append", "frames": frames, "buttons": buttons})
            smoke.send({"cmd": "input_route_start", "at_frame": min(p[0] for p in plan["presses"])})
            error = smoke.wait_frame(proc, plan["from"])
            frame = plan["from"]
            while not error and frame < plan["end"] and proc.poll() is None:
                now = smoke.send({"cmd": "frame"})["frame"]
                if now == frame:
                    continue
                frame, row = now, {"frame": now}
                for address, size in plan["read"]:
                    row[address] = smoke.send({"cmd": "read_ram", "addr": address, "len": size})["hex"]
                out.write(json.dumps(row) + "\n")
            if error:
                raise SystemExit(error)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=30)
                except subprocess.TimeoutExpired:
                    proc.kill()
            shutil.rmtree(box, ignore_errors=True)


if __name__ == "__main__":
    main()
