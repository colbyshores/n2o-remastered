#!/usr/bin/env bash
# All contract gates from AGENTS.md. Exit 1 if any fails.
#   tools/perf/check.sh            gates, doc audit, symbol header, gate self-tests
#   tools/perf/check.sh --quick    without the self-tests
set -uo pipefail
cd "$(dirname "$0")/../.."
PY=${PYTHON:-python3}
export PYTHONDONTWRITEBYTECODE=1
status=0

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
labels=()

start() { # LABEL COMMAND... -- the gates are independent, so they run side by side
	local label=$1; shift
	labels+=("$label")
	{ "$@" >"$TMP/$label.out" 2>&1; echo $? >"$TMP/$label.code"; } &
}

start gates    "$PY" tools/perf/gates.py
start docs     "$PY" tools/perf/audit_docs.py
start symbols  "$PY" tools/sync_symbols.py --check --game N2O
[ "${1:-}" = --quick ] || start selftest "$PY" tools/perf/test_gates.py
wait

for label in "${labels[@]}"; do
	out=$TMP/$label.out
	if [ "$(cat "$TMP/$label.code")" = 0 ]; then
		printf 'PASS  %-10s %s\n' "$label" "$(grep -E '^(PASS|ok:)' "$out" | tail -1)"
		grep -E '^note:' "$out" | sed 's/^/      /'
	else
		printf 'FAIL  %-10s\n' "$label"
		sed 's/^/      /' "$out"
		status=1
	fi
done

[ "$status" -eq 0 ] && echo "ALL GATES PASS" || echo "ONE OR MORE GATES FAILED"
exit "$status"
