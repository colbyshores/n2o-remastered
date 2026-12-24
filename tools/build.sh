#!/usr/bin/env bash
# build.sh v1.01 -- N2O Remixed build for macOS and Linux: emitters -> generate -> rebuild, low priority (nice 15).
# usage: N2O_DISC=/path/to/game.cue [N2O_JOBS=6] [N2O_CMAKE_EXTRA="-D..."] tools/build.sh
#        (your own legal dump; the repo ships no disc data)
# needs: CMake, Ninja, a C/C++ compiler (Xcode command line tools on macOS, gcc or clang on Linux),
#        Python 3.11+ (python3.11 if present, else python3; override with PYTHON=...).
# v1.01: runs tools/perf/check.sh --quick first (N2O_SKIP_CHECKS=1 skips it, for diagnosing a broken check).
# v1.00: renamed from build_mac.sh v1.01 (N2O_JOBS); picks the Python, N2O_CMAKE_EXTRA passes extra CMake flags.
set -uo pipefail
cd "$(dirname "$0")/.."
DISC=${N2O_DISC:?set N2O_DISC to your .cue}
JOBS=${N2O_JOBS:-6}
PY=${PYTHON:-$(command -v python3.11 || command -v python3)}
"$PY" -c 'import sys; sys.exit(sys.version_info < (3, 11))' 2>/dev/null || { echo "need Python 3.11+ (set PYTHON=...)"; exit 1; }
export PSXRECOMP_AOT_WORKERS=$JOBS CMAKE_BUILD_PARALLEL_LEVEL=$JOBS MAKEFLAGS=-j$JOBS
step() { echo "=== $(date +%T) $*"; }
if [ "${N2O_SKIP_CHECKS:-0}" != 1 ]; then
  step checks
  PYTHON=$PY tools/perf/check.sh --quick || { echo CHECKS_FAIL; exit 1; }
fi
step emitters
nice -n 15 ./psxrecomp/tools/ci/build_emitters.sh || { echo EMITTERS_FAIL; exit 1; }
step generate
nice -n 15 "$PY" psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . --disc "$DISC" || { echo GENERATE_FAIL; exit 1; }
step rebuild
nice -n 15 "$PY" psxrecomp/psxrecomp_cli.py rebuild --config game.toml --project-root . --build-dir build-release --no-pgo --no-toolchain-download --cmake-extra="-DPSX_DEBUG_TOOLS=ON ${N2O_CMAKE_EXTRA:-}" || { echo REBUILD_FAIL; exit 1; }
step DONE
