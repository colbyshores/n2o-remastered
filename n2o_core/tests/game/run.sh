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
	"${slow[@]}" "${CC:-gcc}" -std=gnu11 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
		-Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Wshadow -Wstrict-prototypes -ffp-contract=off \
		-In2o_core/include -I"$here" "$here/test_$name.c" "$here/diff.c" "$here/seams.c" n2o_core/src/game/*.c n2o_core/src/tube.c \
		n2o_core/src/math.c n2o_core/src/pack.c \
		-o "$out/test_$name" -lm
	"$out/test_$name" || status=1
done
exit $status
