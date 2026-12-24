#!/bin/sh
# Called by `make test`: run.sh BUILD_DIR SUFFIX. Offscreen only; never opens a display.
set -eu
build=$1 suffix=$2
unset DISPLAY WAYLAND_DISPLAY
scratch=$(mktemp -d "${TMPDIR:-/tmp}/n2o-test.XXXXXX")
trap 'rm -rf "$scratch"' EXIT
export N2O_VALIDATION="${N2O_VALIDATION-1}"

# Each part below runs by itself, beside the others, in a folder of its own: $scratch is that folder inside a part.
fail() { cat "$scratch/log" 2>/dev/null || :; echo "FAIL $1"; exit 1; }
game() { "$build/n2o$suffix" --headless --data "$scratch" --dt 0.0166667 "$@" > "$scratch/log" 2>&1; }
# A clean refusal is exit 1; a crash, a sanitizer or a validation message is something else.
refused() { status=0; game "$@" || status=$?; [ $status = 1 ] && ! grep -q Sanitizer "$scratch/log"; }

made_up_pack() {
    "$build/test_render$suffix" "$scratch" || fail "drawing"
    "$build/make_pack$suffix" "$scratch/n2o.pak" || fail "the made-up pack"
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
}
# With the disc converted: moving parts against the CPU's, also of made-up detailed models (kept for test_view.c).
pack=$build/../build-assets/linux/n2o.pak look=$build/../build-test/look
moving_models() { "$build/shoot_models$suffix" "${pack%/*}" check || fail "moving models"; }
moving_walls() { "$build/shoot_walls$suffix" "${pack%/*}" check || fail "moving walls"; }
looks() {
    if [ ! "$look/linux/n2o.pak" -nt "$pack" ] || [ ! "$look/linux/n2o.pak" -nt "$build/make_look$suffix" ]; then
        mkdir -p "$look/linux"              # by renaming: another run may be reading the old one
        "$build/make_look$suffix" "$pack" "$look/linux/n2o.pak.$$" "$pack" || { rm -f "$look/linux/n2o.pak.$$"; fail "made-up detailed models"; }
        mv "$look/linux/n2o.pak.$$" "$look/linux/n2o.pak"
    fi
    "$build/shoot_models$suffix" "$look/linux" check 0000 600,600 || fail "detailed moving models"
    for mix in 0000 1000 0100 0010 0001 1111; do
        "$build/n2o$suffix" --headless --data "$look/linux" --level 11 --size 400x240 --frames 200 --dt 0.0166667 --look $mix \
            --capture "$scratch/$mix.ppm" > "$scratch/log" 2>&1 || fail "look $mix"
    done
    for mix in 1000 0010 1111; do cmp -s "$scratch/0000.ppm" "$scratch/$mix.ppm" && fail "look $mix changed nothing"; done
    return 0
}

parts=made_up_pack
if [ -f "$pack" ]; then parts="$parts moving_models moving_walls looks"
else echo "run.sh: no $pack: detailed models and looks were not drawn"; fi
all=$scratch
for part in $parts; do
    mkdir "$all/$part"
    (
        scratch=$all/$part
        export TMPDIR="$scratch"
        begin=$(date +%s)
        $part
        echo "run.sh: $part took $(($(date +%s) - begin)) s"
    ) > "$all/$part.said" 2>&1 &
    echo "$!" > "$all/$part.pid"
done
bad=0
for part in $parts; do
    wait "$(cat "$all/$part.pid")" || { bad=1; echo "FAIL part $part"; }
    cat "$all/$part.said"
done
[ $bad = 0 ] || exit 1
echo "run.sh: passed$suffix"
