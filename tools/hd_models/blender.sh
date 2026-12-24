#!/usr/bin/env bash
# Runs Blender with no display at all, at low priority, on three threads: tools/hd_models/blender.sh script.py [arguments...]
# Blender 4.0's Python is 3.12; set HD_PYLIB to a folder with numpy for it if the system's is missing:
#   python3 -m pip install --target "$HD_PYLIB" --python-version 3.12 --only-binary=:all: numpy scipy pillow
set -euo pipefail
script=${1:?usage: $0 script.py [arguments...]}
shift
env -u DISPLAY -u WAYLAND_DISPLAY PYTHONPATH="${HD_PYLIB:-}" PYTHONDONTWRITEBYTECODE=1 nice -n 15 \
	blender -b --factory-startup --python-use-system-env -noaudio -t 3 --python-exit-code 1 --python "$script" -- "$@"
