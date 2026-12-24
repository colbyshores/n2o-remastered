# Notes waiting for the Obsidian vault

The vault's MCP server answers "Unknown system error -116, lstat '/vault'" since 2026-12-23 (a stale mount on its
side). File these when it works again, then delete this page.

## 1. Add to `30-architecture/patterns/pica200-vertex-shader-output-written-once.md`, before "How to detect before hardware"

### Second case: lanes nobody maps count too (N2O, 2026-12-23, Old 3DS appliance)

The game's shader declared `.out outuv texcoord0` and wrote only `.x` and `.y`. The emulator drew it perfectly; the
console hung on its first frame. The other two lanes are not mapped to anything, and must be written all the same. Fix:
build the value in a temporary register and end with one `mov outuv, r9`. A/B on the console with that single change: a
hang against 54 fps. Found by a debugger backtrace (main thread in `C3D_FrameBegin` > `gxCmdQueueWait`) and by decoding
the command list offline, which was valid. A source gate now refuses it (N2O `tools/perf/gates.py`, G1).

## 2. New: `30-architecture/patterns/build-the-frame-while-the-gpu-draws-the-last-one.md`

**Finding.** With Citro3D it is natural to call `C3D_FrameBegin` first and build the frame after it. That waits for the
GPU, so CPU and GPU take turns. If the only thing they share is a buffer of dynamic vertices, give it two copies and call
`C3D_FrameBegin` just before recording commands. Building then overlaps with drawing.

**Measured** (N2O, Old 3DS 268 MHz, stereo, openings of stages 6 and 12, 16 arms of detail and walls, 24 frames x 3 or 4 runs
each): 24 to 33 ms a frame before, 16.71 ms with a worst of 16.80 after. CPU 11 to 15 ms, GPU 6.5 to 8.4 ms, both unchanged.
The pictures are identical to the pixel.

**Limits.** Citro3D has one command buffer, so recording (1.5 to 3 ms per eye here, about 30 us per draw) cannot overlap.
Freeing a mesh or texture still has to wait for the GPU. It adds up to one frame of delay.

## 3. New: `30-architecture/patterns/after-a-gpu-hang-leave-by-svcbreak.md`

**Finding.** A program that notices a hung GPU, writes its results and returns from `main` never leaves: the main thread
stays in `gspWaitForAnyEvent`, and the network loader does not come back (port refused, firmware services still answer).
Close the files, then `svcBreak(USERBREAK_PANIC)`; the crash handler brings the loader back.
**Tell the two apart** by comparing the resident program's addresses (`3dsx_app` in the console's debugger) with your ELF.

## 4. Correct `30-architecture/patterns/3ds-citra-mandarine-no-geometry-shader-use-cpu-quads.md`

Mandarine r1.2.1 does run PICA200 geometry shaders: N2O's subdivision probe draws there, and matches the mesh version.

## 4b. New: `30-architecture/patterns/pica200-after-a-geometry-shader-stay-in-one-shader-binary.md`

**Finding** (Old 3DS, N2O `n2o_3ds/tests/tess_probe`, `make ladder`, four runs). After a geometry shader has run, drawing
with a plain program from another shader binary hangs the GPU, also with a finished command list between them. A plain
program from the same binary, in a new command list, is safe (five switches, correct picture). The emulator shows nothing.
**Inferred:** the trigger is new program code being sent for the plain program. **Unknown:** why. citro3d issues 53 and 56
describe the same symptom. Put vertex shaders first in the shared binary: libctru sends only the first 512 instructions to
the vertex units.
**Speed:** cutting panels 2x2 by geometry shader saved 0.17 of 4.49 ms in stereo against a finished mesh; 4x4 saved 0.6 of
6.10. Moving a wobbling tunnel in the vertex shader instead of on the CPU took 0.66 ms of CPU instead of 6.43.

## 5. New: `30-architecture/patterns/detail-is-cheap-draws-are-not-on-old-3ds.md`

**Measured** (same runs): insects of 1,200 triangles instead of about 150 cost 0.4 to 1.0 ms of GPU time for both eyes and
save up to 1 ms of CPU time, because each detailed model is one to three draws and the original several. Spend on
triangles, save on draws.

## 6. New: `30-architecture/patterns/record-one-eye-copy-its-commands-for-the-other.md`

From N2O (`n2o_3ds/src/render_c3d.c`, `record_eyes`), Old 3DS, 2026-12-24. Turok reuses commands for the right eye too.

When only the render target and a shader value differ between the eyes, record the left eye with citro3d, record only the
first draw of the right eye, and copy the left eye's remaining command words. Give the eyes one uniform that holds the
difference and let the shader apply it, so that no matrix in the copied words depends on the eye. **Measured:** 1.0 to 1.6
ms of CPU saved a frame; missed frames in a tour of 30 stages went from 28 to 18. Pictures of three stages were the same to
the pixel as with both eyes recorded (Mandarine).

## 7. New: `30-architecture/patterns/moving-light-in-a-second-vertex-buffer.md`

From N2O (`rd_mesh_light`), Old 3DS, 2026-12-24. For a still mesh whose light changes every frame, keep shape and texture
coordinates in one buffer and stream only the colours in a second one, bound as another PICA attribute buffer. It replaced
an overlay of lit panels: right in see-through texels, no second layer of pixels. **Measured** over stages 12 to 30 at 15 s
each: missed frames went from 29 to 4 of about 16,000. The streamed buffer needs two copies (note 2).

## 8. New: `30-architecture/patterns/a-fallback-that-hides-a-wrong-path.md`

From N2O, 2026-12-24. The game counted a track's length from its file size, and took ten seconds where the size was 0. On the
3DS it asked in the wrong folder, so every track ended after ten seconds; half an hour of unattended runs on a console
never told, because they logged frame times only. Log what starts and for how long (`music: track 1, 265 s`), and let
the part that opens a file also answer questions about it.

## N1. New: `30-architecture/patterns/enet-host-authoritative-lessons.md`

From N2O's network game (`n2o_core/src/net`), 2026-12-24, ENet 1.3.18. **Tested on one PC over 127.0.0.1 only**; the 3DS
part has run in Mandarine, not on a console.

- **Do not call `enet_peer_throttle_configure` before the connection stands.** Both sides compare those numbers in the
  handshake, and a client that has changed its own refuses the host's answer at once. Do it at the CONNECT event. It is
  worth doing: deceleration 0 stops ENet from dropping unreliable packets by itself when the round trip varies.
- **ENet's timeout counts lost copies, not silence.** At 15% loss and 200 ms, six losses of one reliable message in a row
  happen every minute or two, and the peer is dropped while everything else arrives. Give `enet_peer_timeout` a huge limit
  and long times, and count silence yourself.
- **ENet doubles the wait after every lost copy**, and later reliable messages queue behind it: at 15% loss about one level
  change in thirty took over 20 seconds. Before each flush, cap `roundTripTimeout` of the commands in
  `sentReliableCommands` at twice the round trip (and set `nextTimeout` to match). 60 of 60 runs passed after that.
- **`enet_peer_disconnect_now` overtakes your last reliable message** and empties the receiver's queue. Put the reason
  into the disconnect's data, or use `enet_peer_disconnect_later` and keep serving the host for a second or two.
- **`enet_time_set` before each service call gives virtual time.** Whole games with loss and delay then run in seconds,
  through real sockets, with a relay on 127.0.0.1.
- **Show moving things where they will be when the own ship's step is due** (their speed times round trip plus buffers).
  With a predicted own ship and interpolated others at 100 ms, 73% of the objects were over 1,024 units from the truth;
  shifted, 0.4%. Leave out what jumps, and filter the speed over about four steps.
- **On a 3DS the main stack is small**: returning statistics by copying the session (250 KB) killed the first run in the
  emulator, with a jump to address 0. The PC never noticed.
- UBSan complains about `1 << 31` inside ENet; build it with the address sanitizer only.
