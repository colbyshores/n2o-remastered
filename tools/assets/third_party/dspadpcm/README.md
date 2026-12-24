# gc-dspadpcm-encode (vendored)

Nintendo GameCube/Wii DSP-ADPCM encoder, vendored unchanged from
<https://github.com/jackoalan/gc-dspadpcm-encode> by way of
`../mdk-sdl/mdk_3ds/tools/dspadpcm` (MIT License, Copyright (c) 2015 Jack
Andersen: see `LICENSE`, which must stay with these sources).

`tools/assets/n2o_sound.py` builds `grok.c` together with `tools/assets/dsp_batch.c` into a
shared library and calls it from Python. `main.c` is the upstream command line; it is not built.
