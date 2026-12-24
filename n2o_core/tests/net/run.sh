#!/usr/bin/env bash
# The network game's tests: tests/net/run.sh [v] [all]
#   test_wire      the messages: their exact bytes, there and back, rubbish; needs nothing
#   test_session   whole games over 127.0.0.1 through a relay that loses, delays, reorders and doubles datagrams; needs the
#                  disc's levels in build-test/game/disc.pak, which this makes when there is a disc. v tells more, all plays every stage
# The games run in four parts side by side. Address and undefined-behaviour sanitizers are on. Every socket is bound to 127.0.0.1: nothing reaches a network.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../.."
out=build-test/net
mkdir -p "$out" build-test/game
low() { nice -n 15 "$@"; }
export PYTHONDONTWRITEBYTECODE=1
PARTS=4

(cd third_party/enet && sha256sum --quiet -c SHA256SUMS) || { echo "FAIL  third_party/enet is not the pinned copy"; exit 1; }
echo "ok    ENet is the pinned copy"
if { [ -f analysis/bin/N2O.EXE ] && [ -f analysis/bin/PSXMAP.TRM ]; } || [ -f disc/n2o.cue ]; then
	[ -f analysis/bin/PSXMAP.TRM ] || low python3 tools/re/n2o_re.py extract >/dev/null
	[ build-test/game/disc.pak -nt n2o_core/src/game/tables.py ] || low python3 n2o_core/tests/game/diff.py
fi

san=(-g -O1 -fno-omit-frame-pointer -fsanitize=address)         # ENet shifts into the sign bit; only our code is held to more
objects=()
for f in third_party/enet/*.c; do
	o=$out/enet_$(basename "$f" .c).o
	[ "$o" -nt "$f" ] || low "${CC:-gcc}" -std=gnu11 -w "${san[@]}" -DHAS_POLL -DHAS_SOCKLEN_T -DHAS_FCNTL -Ithird_party/enet/include -c "$f" -o "$o"
	objects+=("$o")
done
ours=("${san[@]}" -fsanitize=undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion
	-Wshadow -Wstrict-prototypes -ffp-contract=off -In2o_core/include -isystem third_party/enet/include)
sources=(n2o_core/tests/game/{diff,seams}.c n2o_core/src/game/*.c n2o_core/src/net/*.c n2o_core/src/{tube,math,pack,pack_file}.c)
# Both tests share these. All are built again when any header or this script is newer than the last complete build.
stamp=$out/built
fresh=1
[ -e "$stamp" ] && [ -z "$(find n2o_core "$here/run.sh" \( -name '*.h' -o -path '*/net/run.sh' \) -newer "$stamp" -print -quit)" ] || fresh=0
begun=$(mktemp "$out/begun.XXXXXX")
status=0
jobs=()
compile() {				# as many at once as PARTS
	while [ "$(jobs -rp | wc -l)" -ge "$PARTS" ]; do sleep 0.05; done
	low "${CC:-gcc}" -std=gnu11 "${ours[@]}" -c "$1" -o "$2" &
	jobs+=($!)
}
shared=()
for f in "${sources[@]}" "$here"/test_{wire,session}.c; do
	o=$out/$(realpath --relative-to=. "$f" | tr / _).o
	[[ $f == */net/test_* ]] || shared+=("$o")
	[ $fresh = 1 ] && [ "$o" -nt "$f" ] || compile "$f" "$o"
done
for j in "${jobs[@]}"; do wait "$j" || status=1; done
[ $status = 0 ] || { rm -f "$begun"; exit 1; }
mv "$begun" "$stamp"			# as old as the start: what changed meanwhile is built next time
for name in wire session; do
	low "${CC:-gcc}" "${san[@]}" -fsanitize=undefined "$out/n2o_core_tests_net_test_$name.c.o" "${shared[@]}" "${objects[@]}" -o "$out/test_$name" -lm
done
low "$out/test_wire" || status=1
jobs=()
for ((i = 0; i < PARTS; i++)); do
	low "$out/test_session" "$@" part $i $PARTS >"$out/session.$i.log" 2>&1 &
	jobs+=($!)
done
for ((i = 0; i < PARTS; i++)); do
	wait "${jobs[i]}" || { status=1; echo "FAIL  part $i of $PARTS"; }
	cat "$out/session.$i.log"
done
exit $status
