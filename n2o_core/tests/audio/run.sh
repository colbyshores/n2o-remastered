#!/usr/bin/env bash
# run.sh -- host tests of the audio code. Never opens a real sound device.
#   N2O_AUDIO_TEMP   where to build (default: a new folder under ${TMPDIR:-/tmp}, removed after)
#   N2O_DSPADPCM     the reference encoder's source folder; without it that comparison is skipped
#   N2O_PACK         also check the effects and music of a converted pack: its folder
set -euo pipefail
cd "$(dirname "$0")/../../.."
if [ -n "${N2O_AUDIO_TEMP:-}" ]; then T=$N2O_AUDIO_TEMP; mkdir -p "$T"
else T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; fi
ENC=${N2O_DSPADPCM:-../mdk-sdl/mdk_3ds/tools/dspadpcm}
CC=${CC:-cc}
WARN="-std=gnu11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -In2o_core/include"
SRC="n2o_core/src/audio/*.c n2o_core/src/pack.c"

refs=()
if [ -f "$ENC/main.c" ]; then
	$CC -w -O2 -DWRITE_WAV "$ENC/main.c" "$ENC/grok.c" -o "$T/dspadpcm" -lm
	$CC $WARN n2o_core/tests/audio/make_wav.c -o "$T/make_wav" -lm
	for n in 14 1400 1401 1413 44100; do
		"$T/make_wav" "$n" 32000 "$T/r$n.wav"
		"$T/dspadpcm" "$T/r$n.wav" "$T/r$n.dsp" >/dev/null
		refs+=("$T/r$n.dsp" "$T/r$n.dsp.wav")
	done
else
	echo "SKIPPED: reference comparison, no encoder source in $ENC"
fi

mkdir -p "$T/d"
for san in address,undefined thread; do
	echo "== sanitizer: $san"
	# shellcheck disable=SC2086
	$CC $WARN -g -O1 -fsanitize=$san -fno-sanitize-recover=all n2o_core/tests/audio/test_audio.c $SRC \
		-o "$T/test_audio" -lm -pthread
	# without address randomisation: the thread sanitizer rejects this kernel's layout otherwise
	setarch "$(uname -m)" -R "$T/test_audio" "$T/d" "${refs[@]}"
done

echo "== SDL backend, no device"
SDL=$(pkg-config --cflags --libs sdl3)
# shellcheck disable=SC2086
$CC $WARN -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all n2o_core/tests/audio/test_sdl.c \
	n2o_linux/src/audio_sdl.c $SRC -o "$T/test_sdl" $SDL -lm -pthread
SDL_AUDIO_DRIVER=dummy "$T/test_sdl" "$T/d" ${N2O_PACK:+"$N2O_PACK"}
( cd "$T" && SDL_AUDIO_DRIVER=disk SDL_AUDIO_DISK_OUTPUT_FILE="$T/out.raw" "$T/test_sdl" "$T/d" ${N2O_PACK:+"$N2O_PACK"} )
[ -s "$T/out.raw" ] || { echo "FAIL: the disk driver got no sound"; exit 1; }
echo "AUDIO TESTS PASS"
