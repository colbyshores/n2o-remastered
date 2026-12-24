#!/bin/sh
# Called by `make test`: run.sh BUILD_DIR SUFFIX. Offscreen only; never opens a display.
set -eu
build=$1 suffix=$2
unset DISPLAY WAYLAND_DISPLAY
scratch=$(mktemp -d "${TMPDIR:-/tmp}/n2o-test.XXXXXX")
trap 'rm -rf "$scratch"' EXIT
export N2O_VALIDATION="${N2O_VALIDATION-1}"

fail() { cat "$scratch/log"; echo "FAIL $1"; exit 1; }
game() { "$build/n2o$suffix" --headless --data "$scratch" --dt 0.0166667 "$@" > "$scratch/log" 2>&1; }
# A clean refusal is exit 1; a crash, a sanitizer or a validation message is something else.
refused() { status=0; game "$@" || status=$?; [ $status = 1 ] && ! grep -q Sanitizer "$scratch/log"; }

"$build/test_render$suffix" "$scratch"
"$build/make_pack$suffix" "$scratch/n2o.pak"
for level in 0 1; do
    game --level $level --size 640x480 --frames 90 --capture "$scratch/$level.ppm" || fail "level $level"
    [ "$(wc -c < "$scratch/$level.ppm")" -eq $((640 * 480 * 3 + 15)) ] || fail "capture of level $level"
done
cmp -s "$scratch/0.ppm" "$scratch/1.ppm" && fail "two levels gave one picture"
cp "$scratch/0.ppm" "$scratch/first.ppm"
game --level 0 --size 640x480 --frames 90 --capture "$scratch/0.ppm" || fail "second run"
cmp -s "$scratch/0.ppm" "$scratch/first.ppm" || fail "the same run gave another picture"
refused --level 7 --frames 1 || fail "a missing level"
refused --data "$scratch/none" --frames 1 || fail "a missing pack"
echo "run.sh: passed$suffix"
