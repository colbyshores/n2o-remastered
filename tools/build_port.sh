#!/usr/bin/env bash
# build_port.sh -- build the native port (SPEC.md). Separate from tools/build.sh, the recompiled game.
#   tools/build_port.sh doctor     what is installed, what is missing, and which step needs it
#   tools/build_port.sh disc       check your disc and lay it out as disc/n2o.cue (N2O_DISC=/path/to/game.cue)
#   tools/build_port.sh assets     convert the disc into build-assets/, for each target that is out of date
#   tools/build_port.sh models     detailed enemies for the next assets step (or only those named; tools/hd_models/build.py --list)
#   tools/build_port.sh linux      build-linux/n2o
#   tools/build_port.sh 3ds        build-3ds/n2o.3dsx
#   tools/build_port.sh play       build-3ds-play/n2o.3dsx, half the size: for a person with an Old 3DS
#   tools/build_port.sh banner     banner/: remakes the HOME Menu's moving banner, which is committed
#   tools/build_port.sh cia        build-3ds/n2o.cia, with it; then sdcheck
#   tools/build_port.sh sdcheck    fails if the 3DS build writes to the SD card in play (in Mandarine); `sdcheck bait` tests the check
#   tools/build_port.sh hw         build-3ds-hw/n2o.3dsx: runs by itself on a console, then leaves its log
#                                  (HW_SECONDS=60 HW_LEVEL=-1 HW_STEREO=0|1|2: 0 reads the slider, 1 forces up, 2 forces down;
#                                   HW_WIDE=0|1 forces the 800px mode and HW_AA=0|1 forces 2x AA, whatever the saved options say)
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
	need "cia (downloaded by it)" "curl, unzip" sh -c 'command -v curl && command -v unzip'
	need "emulator, sdcheck (cia)" "Mandarine" test -x "${MANDARINE:-../mandarine.AppImage}"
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
	[ "$ART" = plain ] || build_models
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
# Without names: all, and only when the scripts or the disc changed since the last time (build-assets/hd/made-from).
build_models() {
	[ -f disc/n2o.cue ] || build_disc
	local insects=("$@") key
	key=$({ find tools/hd_models -name '*.py' -o -name '*.sh' | sort | xargs cat; cat disc/n2o.cue; stat -c '%s' disc/*.bin; } | sha256sum | cut -d' ' -f1)
	if [ $# -eq 0 ] && [ "$(cat build-assets/hd/made-from 2>/dev/null)" = "$key" ]; then echo "build-assets/hd is up to date"; return 0; fi
	[ $# -gt 0 ] || { rm -f build-assets/hd/made-from; mapfile -t insects < <("$PY" tools/hd_models/build.py --list); }
	step "detailed models: ${#insects[@]}"
	printf '%s\n' "${insects[@]}" | low xargs -P "$N2O_JOBS" -I{} "$PY" tools/hd_models/build.py {}
	printf '%s\n' "${insects[@]}" | low xargs -P "$N2O_JOBS" -I{} "$PY" tools/hd_models/check.py {} --quiet
	[ $# -gt 0 ] || { mkdir -p build-assets/hd && echo "$key" >build-assets/hd/made-from; }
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
# makerom and bannertool, the versions the CIAs here were made with, from their releases, checked by their hashes.
CIA_TOOLS=build-assets/tools/cia
fetch() {	# NAME URL HASH OF THE ZIP, HASH OF THE PROGRAM
	local zip=$CIA_TOOLS/$1.zip
	[ -x "$CIA_TOOLS/$1" ] && [ "$(sha256sum <"$CIA_TOOLS/$1" | cut -d' ' -f1)" = "$4" ] && return 0
	mkdir -p "$CIA_TOOLS" && curl -fsSL --retry 3 -o "$zip" "$2" || { echo "could not download $1"; return 1; }
	[ "$(sha256sum <"$zip" | cut -d' ' -f1)" = "$3" ] || { echo "$1: the download is not the expected file"; rm -f "$zip"; return 1; }
	unzip -oqj "$zip" "*$1" -d "$CIA_TOOLS" && rm -f "$zip" && chmod +x "$CIA_TOOLS/$1"
	[ "$(sha256sum <"$CIA_TOOLS/$1" | cut -d' ' -f1)" = "$4" ] || { echo "$1: not the expected program"; return 1; }
}
cia_tools() {
	[ -n "${MAKEROM:-}" ] || { fetch makerom https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.18.4/makerom-v0.18.4-ubuntu_x86_64.zip \
		dd596854718c195c6e3229286be485b122921715555af8ae5cf8e9a465d9f970 38051b5d31f6fcec10fc073f2d610c1e95922e4ebb84850601ac3ea4dc591fa2 && export MAKEROM=$PWD/$CIA_TOOLS/makerom; } || return 1
	[ -n "${BANNERTOOL:-}" ] || { fetch bannertool https://github.com/carstene1ns/3ds-bannertool/releases/download/1.2.2/bannertool-1.2.2-linux.zip \
		206418c9e779b7e3b9055c2082ff07b2f31145b8bac8d707b3db2bfab92d93a1 279dffcc03be9644c19c0a5882dc057cf9340acdabd13882c7425801cd83f65d && export BANNERTOOL=$PWD/$CIA_TOOLS/bannertool; }
}
build_cia() {
	cia_tools && build_3ds && low make -C n2o_3ds -j"$N2O_JOBS" cia
	if [ -x "${MANDARINE:-../mandarine.AppImage}" ]; then build_sdcheck
	else echo "NOTE: no emulator (MANDARINE), so sdcheck did not run: this CIA is not checked for SD writes in play"; fi
}
# The program, run as a person's build (no test logging) flying by itself for 150 s, longer than the log buffer of 1.00-1.03
# took to fill (about 110 s), must not write to the SD card once while playing: one write there was a stall of 100 ms or more on a console.
# `sdcheck bait` builds the old bug back in (SD_BAIT=1) and passes only if the check catches it.
build_sdcheck() (
	app=build-3ds/n2o.3dsx out=build-3ds-check
	if [ "${1:-}" = bait ]; then
		low make -C n2o_3ds -j"$N2O_JOBS" SD_BAIT=1 OUT="$PWD/build-3ds-bait" >/dev/null
		app=build-3ds-bait/n2o.3dsx out=build-3ds-bait/check
	fi
	rm -rf "$out"
	if ! low n2o_3ds/tools/emurun.sh --set player=1 --set capture= --level 0 --set tour=900 --frames 9000 --exit --timeout 2700 --out "$out" "$app" >"$out.txt" 2>&1; then
		echo "sdcheck: FAILED, the emulator run did not finish ($out.txt)"; return 1
	fi
	line=$(grep "^sd: " "$out/n2o.log") || { echo "sdcheck: FAILED, the program said nothing about SD writes ($out/n2o.log)"; return 1; }
	writes=${line#sd: } writes=${writes%% *}
	if [ "${1:-}" = bait ]; then
		[ "$writes" -gt 0 ] && { echo "sdcheck bait: the old bug made $writes SD writes in play, and the check caught them"; return 0; }
		echo "sdcheck bait: FAILED, the old bug went unnoticed"; return 1
	fi
	[ "$writes" = 0 ] && { echo "sdcheck: no SD writes in 150 s of play"; return 0; }
	echo "sdcheck: FAILED, $writes SD writes in play ($out/n2o.log): a stall each on a console"; return 1
)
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
	# The finished banner lives in banner/, committed (owner, 2026-12-25): the CIA takes banner/banner.bnr as it is.
	cia_tools
	cp build-assets/banner/banner.cgfx banner/banner.cgfx
	"$BANNERTOOL" makebanner -ci banner/banner.cgfx -a banner/banner.wav -o banner/banner.bnr
	echo "banner/banner.bnr: the model and banner/banner.wav; commit both"
)
build_hw() { low make -C n2o_3ds -j"$N2O_JOBS" HW=1 OUT="$PWD/build-3ds-hw"; }
build_emulator() { low n2o_3ds/tools/emurun.sh "$@"; }
build_checks() { tools/perf/check.sh --quick; }
build_all() { for s in checks disc assets test linux 3ds cia; do step "$s"; "build_$s"; done; step done; }

command=${1:-help}; shift || true
case $command in
doctor | disc | assets | models | linux | 3ds | play | banner | cia | sdcheck | hw | test | emulator | all) "build_$command" "$@" ;;
test-game) build_test_game ;;
*) sed -n '2,20p' "$self" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
