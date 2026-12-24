#!/usr/bin/env bash
# verify_identical.sh -- prove a plugin source change compiles to the same program.
#
#   tools/verify_identical.sh [BASE_REF]      (default HEAD)
#
# Compiles every src/mods/*.c at BASE_REF and in the working tree with the game
# build's flags, then compares instructions, relocations, data sections and
# symbols. An object that differs at -O3 is recompiled at -O0: equal -O0 objects
# mean the compiler saw the same program and only the optimiser chose differently
# (reported as O0-IDENTICAL; say so in the commit message).
#
# Covers the plugins and the framework headers they include. It does NOT cover
# framework .c files, the Python tools, mod manifests or game.toml.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
BASE=${1:-HEAD}
CC=${CC:-cc}
INCLUDES=(psxrecomp/runtime/include psxrecomp/recompiler/include)
# __LINE__ is pinned so that moving a comment is not a difference.
FLAGS=(-std=gnu17 -DNDEBUG -fzero-initialized-in-bss -ffp-contract=off
       -D__LINE__=0 -Wno-builtin-macro-redefined)

git rev-parse --verify -q "$BASE^{commit}" >/dev/null || { echo "unknown ref: $BASE"; exit 2; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/base" "$TMP/out"
git archive "$BASE" -- src "${INCLUDES[@]}" | tar -x -C "$TMP/base"

# compile TREE OPT FILE OUT -- relative paths, so __FILE__ is the same in both trees
compile() {
	(cd "$1" && "$CC" "${FLAGS[@]}" "$2" "${INCLUDES[@]/#/-I}" -c "$3" -o "$4")
}

dump() {
	objdump -d -r "$1" | tail -n +3
	objdump -s "$1" | awk '/^Contents of section/ {keep = !/debug|comment|note|eh_frame/} keep'
	nm "$1" | awk '{print $(NF-1), $NF}' | sort
}

same() { # OPT FILE
	compile "$TMP/base" "$1" "$2" "$TMP/out/base.o" &&
		compile "$ROOT" "$1" "$2" "$TMP/out/work.o" || { echo "BUILD FAILED  $2"; exit 2; }
	cmp -s <(dump "$TMP/out/base.o") <(dump "$TMP/out/work.o")
}

status=0 count=0
for f in $( (cd "$TMP/base" && ls src/mods/*.c; cd "$ROOT" && ls src/mods/*.c) | sort -u); do
	if [ ! -f "$TMP/base/$f" ]; then echo "ADDED         $f"; status=1; continue; fi
	if [ ! -f "$ROOT/$f" ]; then echo "REMOVED       $f"; status=1; continue; fi
	grep -qE '^[[:space:]]*#[[:space:]]*if' "$f" && echo "NOTE          $f has #if: only the compiled branch is proven"
	count=$((count + 1))
	if same -O3 "$f"; then continue; fi
	if same -O0 "$f"; then echo "O0-IDENTICAL  $f (differs at -O3)"; else echo "DIFFERS       $f"; status=1; fi
done
[ "$status" -eq 0 ] && echo "PASS: $count plugin objects equivalent to $BASE" || echo "FAIL: behaviour may differ from $BASE"
exit "$status"
