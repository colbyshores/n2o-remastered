#!/usr/bin/env bash
# build_port.sh -- build the native port (SPEC.md). Separate from tools/build.sh, the recompiled game.
#   tools/build_port.sh doctor     what is installed, what is missing, and which step needs it
#   tools/build_port.sh disc       check your disc and lay it out as disc/n2o.cue (N2O_DISC=/path/to/game.cue)
#   tools/build_port.sh assets     convert the disc into build-assets/, for each target that is out of date
#   tools/build_port.sh models     detailed enemies for the next assets step (or only those named; tools/hd_models/build.py --list)
#   tools/build_port.sh linux      build-linux/n2o
#   tools/build_port.sh 3ds        build-3ds/n2o.3dsx
#   tools/build_port.sh play       build-3ds-play/n2o.3dsx, half the size: for a person with an Old 3DS
#   tools/build_port.sh banner     build-assets/banner: the moving picture of the 3DS's HOME Menu
#   tools/build_port.sh cia        build-3ds/n2o.cia, with it
#   tools/build_port.sh hw         build-3ds-hw/n2o.3dsx: runs by itself on a console, then leaves its log
#                                  (HW_SECONDS=60 HW_LEVEL=-1 HW_STEREO=0|1)
#   tools/build_port.sh test       core, audio, network and Linux renderer tests; the network's stay on 127.0.0.1
#   tools/build_port.sh test-game  game rules against the original code (slow the first time)
#   tools/build_port.sh emulator   run the 3DS build in Mandarine, off screen (more options: n2o_3ds/tools/emurun.sh)
#   tools/build_port.sh all        checks, disc, assets, test, linux, 3ds
# Settings: N2O_ART=hd|plain  art upscaled with Real-ESRGAN (default, needs a Vulkan GPU), or only enlarged
#           N2O_HD_TOP=1      Linux: detailed enemies start at their finest level, where one was made
#           N2O_JOBS=4        parallel jobs; everything runs at low priority
set -euo pipefail
self=$(realpath "$0")
cd "$(dirname "$0")/.."
export N2O_JOBS=${N2O_JOBS:-4}
PY=${PYTHON:-python3}
ART=${N2O_ART:-hd}
HD_TOP=${N2O_HD_TOP:-0}
DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
TARGETS="linux 3ds-256 3ds-512"
low() { nice -n 15 "$@"; }
step() { echo "=== $(date +%T) $*"; }

build_doctor() {
	local missing=0
	need() { # STEP NAME COMMAND...
		local steps=$1 name=$2; shift 2
		if "$@" >/dev/null 2>&1; then printf 'ok       %-26s %s\n' "$name" "$steps"
		else printf 'MISSING  %-26s needed for: %s\n' "$name" "$steps"; missing=1; fi
	}
	need "everything" "C compiler, make" sh -c 'cc --version && make --version'
	need "everything" "Python 3.11+" "$PY" -c 'import sys; sys.exit(sys.version_info < (3, 11))'
	need "assets, 3ds, cia" "Python numpy, Pillow" "$PY" -c 'import numpy, PIL'
	need "assets" "Python capstone" "$PY" -c 'import capstone'
	need "assets" "ffmpeg" ffmpeg -version
	need "assets, unless N2O_ART=plain" "Vulkan GPU" sh -c 'ls /dev/dri/renderD* && ldconfig -p | grep libvulkan.so.1'
	need "banner, cia" "Python venv" "$PY" -c 'import venv, ensurepip'
	need "models" "Python scipy" "$PY" -c 'import scipy'
	need "assets (3DS), 3ds, cia" "devkitPro tex3ds" test -x "$DEVKITPRO/tools/bin/tex3ds"
	need "3ds, cia" "devkitARM, libctru, citro3d" sh -c "test -x $DEVKITPRO/devkitARM/bin/arm-none-eabi-gcc && test -f $DEVKITPRO/libctru/lib/libcitro3d.a"
	need "3ds, cia" "3ds-curl, 3ds-mbedtls" sh -c "test -f $DEVKITPRO/portlibs/3ds/lib/libcurl.a && test -f $DEVKITPRO/portlibs/3ds/lib/libmbedtls.a"
	need "linux, test" "SDL3" pkg-config --exists sdl3
	need "linux, test" "Vulkan 1.3 headers" pkg-config --exists 'vulkan >= 1.3'
	need "linux, test" "glslangValidator" glslangValidator --version
	need "test" "Vulkan validation layer" sh -c 'ls /usr/share/vulkan/explicit_layer.d/*validation*.json /etc/vulkan/explicit_layer.d/*validation*.json 2>/dev/null | grep -q .'
	need "cia" "makerom" test -x "${MAKEROM:-../forsaken/tools/makerom}"
	need "cia" "bannertool" test -x "${BANNERTOOL:-../forsaken/tools/bannertool}"
	need "emulator" "Mandarine" test -x "${MANDARINE:-../mandarine.AppImage}"
	need "emulator" "Xvfb, xdpyinfo" sh -c 'command -v Xvfb && command -v xdpyinfo'
	need "assets, test-game" "disc/n2o.cue" test -f disc/n2o.cue
	[ "$missing" = 0 ] && echo "PASS: nothing missing" || echo "Some steps will not work. See README.md."
}

build_disc() {
	if [ -n "${N2O_DISC:-}" ]; then
		low "$PY" psxrecomp/tools/prepare_disc.py --config game.toml --project-root . "$N2O_DISC"
	elif [ -f disc/n2o.cue ]; then echo "disc/n2o.cue is already there"
	else echo "Set N2O_DISC to your own USA disc's .cue"; return 1; fi
}

# What a converted pack depends on: the converter, the table list, the settings, the disc and the detailed models.
assets_key() {
	{ echo "$ART $HD_TOP"; cat tools/assets/n2o_*.py tools/assets/*.c tools/trm/*.py n2o_core/src/game/tables.py disc/n2o.cue
	  stat -c '%s %Y' disc/*.bin
	  { find build-assets/hd/models build-assets/hd/textures -type f ! -name '*.part' -print0 2>/dev/null || true; } | sort -z |
		xargs -0 -r sha256sum; } | sha256sum | cut -d' ' -f1
}
# A pack is replaced only by a finished one that passed its check, so other builds can go on using it.
build_assets() (
	[ -f disc/n2o.cue ] || build_disc
	art=()
	case $ART in hd) ;; plain) art+=(--plain) ;; *) echo "N2O_ART is hd or plain"; return 2 ;; esac
	case $HD_TOP in 0) ;; 1) art+=(--hd-top) ;; *) echo "N2O_HD_TOP is 0 or 1"; return 2 ;; esac
	mkdir -p build-assets
	exec 9>build-assets/.lock
	flock -n 9 || { echo "waiting for another conversion"; flock 9; }
	for target in $TARGETS; do
		out=build-assets/$target
		key=$(assets_key)
		if [ -f "$out/n2o.pak" ] && [ "$(cat "$out/made-from" 2>/dev/null)" = "$key" ]; then
			echo "$out is up to date ($ART art)"; continue
		fi
		step "$out ($ART art)"
		rm -f "$out/made-from"
		low "$PY" tools/assets/n2o_convert.py --disc disc/n2o.cue --target "$target" --out "$out" "${art[@]}"
		echo "$key" >"$out/made-from"
	done
)
# One process for each insect: about a minute and a half each. The same input gives the same files to the byte.
build_models() {
	[ -f disc/n2o.cue ] || build_disc
	local insects=("$@")
	[ $# -gt 0 ] || mapfile -t insects < <("$PY" tools/hd_models/build.py --list)
	printf '%s\n' "${insects[@]}" | low xargs -P "$N2O_JOBS" -I{} "$PY" tools/hd_models/build.py {}
	printf '%s\n' "${insects[@]}" | low xargs -P "$N2O_JOBS" -I{} "$PY" tools/hd_models/check.py {} --quiet
}

test_core() {
	mkdir -p build-test
	low "${CC:-cc}" -std=gnu11 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
		-Wall -Wextra -Werror -Wdouble-promotion -In2o_core/include \
		n2o_core/tests/test_core.c n2o_core/src/math.c n2o_core/src/pack.c n2o_core/src/tube.c \
		-o build-test/test_core -lm
	build-test/test_core
}
# The suites do not depend on each other. The two heavy ones run one after the other, the short ones beside the first.
build_test() (
	said=$(mktemp -d)
	trap 'rm -rf "$said"' EXIT
	bad=0
	(test_core) >"$said/core" 2>&1 & core=$!
	low "$PY" tools/assets/test_convert.py >"$said/converter" 2>&1 & converter=$!
	low n2o_core/tests/audio/run.sh >"$said/audio" 2>&1 & audio=$!
	low make -C n2o_linux -j"$N2O_JOBS" test || { echo "FAIL  linux"; bad=1; }
	for t in core converter audio; do
		wait "${!t}" || { echo "FAIL  $t"; bad=1; }
		cat "$said/$t"
	done
	low n2o_core/tests/net/run.sh || { echo "FAIL  net"; bad=1; }
	exit $bad
)
build_test_game() { low n2o_core/tests/game/run.sh; }
build_linux() { low make -C n2o_linux -j"$N2O_JOBS"; }
build_3ds() { low make -C n2o_3ds -j"$N2O_JOBS"; }
# For a person with an Old 3DS: without the New 3DS's textures, which triple the file.
build_play() { low make -C n2o_3ds -j"$N2O_JOBS" TIERS=256 OUT="$PWD/build-3ds-play"; }
build_cia() { build_banner && low make -C n2o_3ds -j"$N2O_JOBS" cia; }
# The HOME Menu's banner. Python packages of fixed versions, in a folder of their own: others may give other bytes.
build_banner() (
	venv=build-assets/tools/banner-venv
	export PYTHONDONTWRITEBYTECODE=1
	mkdir -p build-assets/tools build-assets/banner
	exec 9>build-assets/banner/.lock; flock 9
	[ -f build-assets/hd/models/008.bin ] || build_models beetle
	key=$(cat tools/banner/* tools/assets/n2o_logo.py art/logo.png build-assets/hd/models/008.bin build-assets/hd/textures/008.png third_party/pycgfx/*.py third_party/pycgfx/cgfx/*.py | sha256sum)
	if [ ! -f build-assets/banner/banner.cgfx ] || [ "$(cat build-assets/banner/made-from 2>/dev/null)" != "$key" ]; then
		rm -f build-assets/banner/made-from
		if ! cmp -s tools/banner/requirements.txt "$venv/made-from"; then
			step "Python packages for the banner"
			"$PY" -m venv --clear "$venv" && "$venv/bin/pip" install -q --disable-pip-version-check -r tools/banner/requirements.txt
			cp tools/banner/requirements.txt "$venv/made-from"
		fi
		low "$venv/bin/python" tools/banner/build.py --preview
		echo "$key" >build-assets/banner/made-from
	fi
	read -r want _ <tools/banner/made.sha256
	read -r got _ < <(sha256sum build-assets/banner/banner.cgfx)
	if [ "$want" = "$got" ]; then echo "banner.cgfx is the recorded one"; else echo "NOTE: banner.cgfx differs from the one in tools/banner/made.sha256"; fi
)
build_hw() { low make -C n2o_3ds -j"$N2O_JOBS" HW=1 OUT="$PWD/build-3ds-hw"; }
build_emulator() { low n2o_3ds/tools/emurun.sh "$@"; }
build_checks() { tools/perf/check.sh --quick; }
build_all() { for s in checks disc assets test linux 3ds; do step "$s"; "build_$s"; done; step done; }

command=${1:-help}; shift || true
case $command in
doctor | disc | assets | models | linux | 3ds | play | banner | cia | hw | test | emulator | all) "build_$command" "$@" ;;
test-game) build_test_game ;;
*) sed -n '2,20p' "$self" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
