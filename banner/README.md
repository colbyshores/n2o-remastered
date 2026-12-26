# The HOME Menu banner

What the 3DS shows and plays when N2O is chosen in the HOME Menu. These files are finished and committed
(the owner's decision, 2026-12-25), so building the CIA takes `banner.bnr` as it is.

| File | What it is | Made by |
|---|---|---|
| `banner.bnr` | the banner the CIA holds: the model and the sound in one file | `bannertool makebanner`, in `tools/build_port.sh banner` |
| `banner.cgfx` | the model: the N2O logo over the red beetle crawling on the spot | `tools/banner/build.py`, from the logo in `art/` and the detailed beetle |
| `banner.wav` | "I want you to trip like I do": her voice alone, 2.45 s, stereo, 16 bits, 22050 Hz | `tools/banner/sound.py`, from CD track 2, Trip Like I Do, separated from the music with Demucs |

After changing the logo, the beetle or the sound, run `tools/build_port.sh banner` and commit the three files.
`tools/banner/made.sha256` holds the model's checksum.

The beetle comes from the game and the voice from its soundtrack: neither is under this project's licence.
