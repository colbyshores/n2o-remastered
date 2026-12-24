#!/usr/bin/env bash
# The game's tests: tests/game/run.sh [NAME...]   (default: every test_NAME.c here)
# gen_NAME.py makes expected values from the player's disc into build-test/game when they are out of date; without the disc
# only the plain tests run. Address and undefined-behaviour sanitizers are on. How to add one: the top of diff.py.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
out=build-test/game
mkdir -p "$out"
names=("$@")
if [ ${#names[@]} -eq 0 ]; then
	for f in "$here"/test_*.c; do n=${f##*/test_}; names+=("${n%.c}"); done
fi
slow=(nice -n 15)
disc=1
if [ ! -f analysis/bin/N2O.EXE ] || [ ! -f analysis/bin/PSXMAP.TRM ]; then
	if [ -f disc/n2o.cue ]; then "${slow[@]}" python3 tools/re/n2o_re.py extract >/dev/null; else disc=0; fi
fi
export PYTHONDONTWRITEBYTECODE=1
status=0
if [ $disc = 1 ] && [ ! "$out/disc.pak" -nt n2o_core/src/game/tables.py ]; then "${slow[@]}" python3 "$here/diff.py"; fi
# The game itself is compiled once for all tests, and again when it, a header or this script is newer than the last complete build.
flags=(-std=gnu11 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
	-Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Wshadow -Wstrict-prototypes -ffp-contract=off -In2o_core/include -I"$here")
shared=()
for f in "$here"/{diff,seams}.c n2o_core/src/game/*.c n2o_core/src/{tube,math,pack}.c; do shared+=("$out/obj/$(basename "$f" .c).o"); done
if [ -z "${N2O_GAME_BUILT:-}" ]; then
	mkdir -p "$out/obj"
	exec 8>"$out/obj/lock"; flock 8		# two runs at the same time must not write the same files
	begun=$(mktemp "$out/obj/begun.XXXXXX")
	fresh=0
	[ -e "$out/obj/built" ] && [ -z "$(find n2o_core "$here/run.sh" \( -name '*.h' -o -path '*/game/run.sh' \) -newer "$out/obj/built" -print -quit)" ] && fresh=1
	jobs=()
	for f in "$here"/{diff,seams}.c n2o_core/src/game/*.c n2o_core/src/{tube,math,pack}.c; do
		o=$out/obj/$(basename "$f" .c).o
		if [ $fresh = 0 ] || [ ! "$o" -nt "$f" ]; then
			while [ "$(jobs -rp | wc -l)" -ge 4 ]; do sleep 0.05; done
			"${slow[@]}" "${CC:-gcc}" "${flags[@]}" -c "$f" -o "$o" 8>&- &
			jobs+=($!)
		fi
	done
	for j in "${jobs[@]}"; do wait "$j" || status=1; done
	[ $status = 0 ] || { rm -f "$begun"; exit 1; }
	mv "$begun" "$out/obj/built"
	flock -u 8
	export N2O_GAME_BUILT=1
fi
# Several tests: each in a run of its own, four at a time. What they say is shown when they end, in order.
if [ ${#names[@]} -gt 1 ]; then
	jobs=()
	for name in "${names[@]}"; do
		while [ "$(jobs -rp | wc -l)" -ge 4 ]; do sleep 0.1; done
		"$here/run.sh" "$name" >"$out/$name.log" 2>&1 &
		jobs+=($!)
	done
	for i in "${!names[@]}"; do
		wait "${jobs[i]}" || { status=1; echo "FAIL  ${names[i]}"; }
		cat "$out/${names[i]}.log"
	done
	exit $status
fi
for name in "${names[@]}"; do
	if [ $disc = 1 ] && [ -f "$here/gen_$name.py" ]; then
		stamp=$("${slow[@]}" python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import diff; print(diff.stamp(*sys.argv[2:]))' \
			"$here" "$here/gen_$name.py" n2o_core/src/game/tables.py)
		if [ "$(cat "$out/$name.stamp" 2>/dev/null)" != "$stamp" ]; then
			echo "$name: running the original for expected values (minutes on a busy machine)"
			"${slow[@]}" python3 "$here/gen_$name.py"
			echo "$stamp" >"$out/$name.stamp"
		fi
	fi
	"${slow[@]}" "${CC:-gcc}" "${flags[@]}" "$here/test_$name.c" "${shared[@]}" -o "$out/test_$name" -lm
	begin=$SECONDS
	"$out/test_$name" || status=1
	echo "      $name took $((SECONDS - begin)) s"
done
exit $status
