#!/usr/bin/env bash
# Run a build in Mandarine, off screen, and print what its log says.
#
#   n2o_3ds/tools/emurun.sh [options] [file.3dsx]      default: build-3ds/n2o.3dsx
#     --level N     start level                 --stereo 0-100  3D slider, percent (default 0: off)
#     --frames N    stop after N (default 120)  --old           emulate an Old 3DS
#     --dt S        fixed seconds per frame (default 0.0166667; 0 = the real clock)
#     --script F    scripted input, a path on the emulated SD card
#     --exit        let the program quit instead of holding its last frame (tests the shutdown)
#     --set KEY=VALUE   another line of the test settings (src/main_3ds.c): lod, look, bench, tour, cpu_walls, update, player; may be repeated
#     --put FILE    a file for the card's 3ds/n2o beforehand, such as an updater.cfg
#     --out DIR     results (default: a new temporary directory)     --timeout S  (default 300)
#
# Results: n2o.log, settings.json, saves.json, bench.txt after bench, window.png (the emulator's window), left.png and right.png (the console's own
# frames, one to one). Exit: 0 the run finished, 1 it did not, 2 the harness could not start.
#
# This machine is shared, so: its own X server on a free display from :640 up and never the
# desktop's, its own configuration and SD card, software GL, no sound. Emulator processes re-parent
# themselves, so ours are known by a token in their environment, never by name or process tree.
set -u
here=$(cd "$(dirname "$0")" && pwd)
app=$here/../../build-3ds/n2o.3dsx emulator=${MANDARINE:-/mnt/nas/Development/mandarine.AppImage}
settings=() level=-1 frames=120 dt=0.0166667 script= stereo=0 new=true hold=1 out= put= timeout=300
die() { echo "emurun: $*" >&2; exit 2; }
while [ $# -gt 0 ]; do
  case $1 in
    --set) [ $# -ge 2 ] || die "$1 needs a value"; settings+=("$2"); shift ;;
    --old) new=false ;; --exit) hold=0 ;;
    --level|--frames|--dt|--script|--stereo|--out|--timeout|--put)
      [ $# -ge 2 ] || die "$1 needs a value"; printf -v "${1#--}" %s "$2"; shift ;;
    -*) die "unknown option $1" ;;
    *) app=$1 ;;
  esac; shift
done
[[ $stereo =~ ^[0-9]+$ && $timeout =~ ^[0-9]+$ ]] || die "--stereo and --timeout take whole numbers"
[ -f "$app" ] || die "no such build: $app"
[ -x "$emulator" ] || die "no emulator at $emulator"
own_settings=$HOME/.config/mandarine-emu/qt-config.ini
[ -r "$own_settings" ] || die "no Mandarine configuration to start from ($own_settings)"
out=${out:-$(mktemp -d "${TMPDIR:-/tmp}/n2o-emurun.XXXXXX")}
mkdir -p "$out" && rm -f "$out"/{n2o.log,bench.txt,window.png,left.png,right.png} || die "cannot write to $out"
lane=$(mktemp -d "${TMPDIR:-/tmp}/n2o-lane.XXXXXX") || die "no temporary directory"
token=n2o-$$-$(date +%s%N) xvfb= launcher=

# Processes this run started, recorded while it runs. Every one is checked again right before a
# signal: a PID is ours only if it still carries this run's token, or is still this shell's child.
# Nothing is unmounted: a mount can be shared with somebody else's emulator.
declare -A started=()
has_token() { grep -qszxF "N2O_EMURUN=$token" "/proc/$1/environ" 2>/dev/null; }
is_child() { [ -n "$1" ] && [ "$(ps -o ppid= -p "$1" 2>/dev/null | tr -d ' ')" = $$ ]; }
record() { local f; for f in $(grep -lszxF "N2O_EMURUN=$token" /proc/[0-9]*/environ 2>/dev/null); do f=${f#/proc/}; started[${f%/*}]=1; done; }
alive() { local p; for p in "${!started[@]}"; do has_token "$p" && return 0; done; is_child "$launcher"; }
cleanup() {
  trap - EXIT INT TERM
  local signal p
  record
  for signal in TERM KILL; do
    for p in "${!started[@]}"; do has_token "$p" && kill -$signal "$p" 2>/dev/null; done
    for _ in {1..20}; do alive || break 2; sleep 0.25; done
  done
  is_child "$launcher" && kill "$launcher" 2>/dev/null
  is_child "$xvfb" && kill "$xvfb" 2>/dev/null && wait "$xvfb" 2>/dev/null
  rm -rf --one-file-system "$lane"
}
trap cleanup EXIT; trap 'exit 2' INT TERM

display=
for ((n = 640; n < 900 && ${#display} == 0; n++)); do
  [ -e "/tmp/.X11-unix/X$n" ] || [ -e "/tmp/.X$n-lock" ] && continue
  Xvfb ":$n" -screen 0 1280x1024x24 -nolisten tcp >"$lane/xvfb.log" 2>&1 & xvfb=$!
  for _ in {1..100}; do                       # if another run won this number, ours exits: next
    is_child "$xvfb" || { xvfb=; break; }
    DISPLAY=:$n xdpyinfo >/dev/null 2>&1 && { display=:$n; break; }
    sleep 0.2
  done
  [ -n "$display" ] || { is_child "$xvfb" && kill "$xvfb" 2>/dev/null; xvfb=; }
done
[ -n "$display" ] && [ "$display" != :1 ] || die "no free X display"

sd=$lane/data/mandarine-emu/sdmc/3ds
mkdir -p "$sd/n2o" "$lane/config/mandarine-emu" "$lane/run" && chmod 700 "$lane/run"
cp "$HOME/.local/share/mandarine-emu/sysdata/dspfirm.cdc" "$sd/" 2>/dev/null
printf '%s\n' "level=$level" "frames=$frames" "dt=$dt" "script=$script" "hold=$hold" \
  "capture=sdmc:/3ds/n2o/frame.ppm" "${settings[@]}" >"$sd/n2o/n2o_test.cfg"      # --set may change any of them
[ -z "$put" ] || cp "$put" "$sd/n2o/" || die "cannot copy $put"
config=$lane/config/mandarine-emu/qt-config.ini; cp "$own_settings" "$config"
set_key() {                                   # a value only counts while its "\default" twin is false
  sed -i -e "s|^$1=.*|$1=$2|" -e "s|^$1\\\\default=.*|$1\\\\default=false|" "$config"
  grep -qx "$1=$2" "$config" || die "Mandarine's configuration has no $1"
}
set_key graphics_api 1; set_key is_new_3ds $new; set_key volume 0
set_key render_3d $((stereo > 0)); set_key factor_3d "$stereo"
set_key layout_option 6; set_key custom_top_x 0; set_key custom_top_y 0; set_key custom_top_height 240
set_key custom_top_width $((stereo > 0 ? 800 : 400))       # side by side: both eyes at full size

# Mandarine aborts without a session bus. Ours starts no services: the desktop's would mount things.
cat >"$lane/bus.conf" <<BUS
<busconfig><type>session</type><listen>unix:dir=$lane/run</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
BUS
env -u WAYLAND_DISPLAY N2O_EMURUN="$token" DISPLAY="$display" XDG_CONFIG_HOME="$lane/config" \
  XDG_DATA_HOME="$lane/data" XDG_CACHE_HOME="$lane/cache" XDG_RUNTIME_DIR="$lane/run" QT_QPA_PLATFORM=xcb \
  LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe SDL_AUDIODRIVER=dummy ALSA_CARD=null AUDIODEV=null \
  PULSE_SERVER=none nice -n 15 \
  dbus-run-session --config-file="$lane/bus.conf" -- "$emulator" "$(realpath "$app")" >"$lane/emulator.log" 2>&1 & launcher=$!

log=$sd/n2o/n2o.log verdict="TIMED OUT after $timeout s"
for ((end = SECONDS + timeout; SECONDS < end;)); do
  if grep -q '^exit: failed' "$log" 2>/dev/null; then verdict="THE GAME FAILED TO START"; break; fi
  if grep -qE '^(exit:|test: holding)' "$log" 2>/dev/null; then verdict=finished; break; fi
  record
  alive || { verdict="THE EMULATOR DIED"; break; }
  sleep 1
done
[ $hold = 1 ] && sleep 2                      # let the held frame reach the window
DISPLAY=$display import -window root "$out/window.png" 2>/dev/null
cp "$log" "$out/n2o.log" 2>/dev/null || echo "emurun: the program wrote no log"
cp "$sd/n2o/updater.log" "$sd/n2o/updater.cfg" "$out/" 2>/dev/null
[ -f "$sd/n2o/bench.txt" ] && cp "$sd/n2o/bench.txt" "$out/"
cp "$sd"/n2o/*.json "$out/" 2>/dev/null
[ -f "$sd/n2o/frame.ppm" ] && convert "$sd/n2o/frame.ppm" "$out/left.png"
[ -f "$sd/n2o/frame.ppm.right.ppm" ] && convert "$sd/n2o/frame.ppm.right.ppm" "$out/right.png"
if [ "$verdict" != finished ]; then            # why: the emulator's own log, kept beside the results
  cat "$lane/emulator.log" "$lane"/data/mandarine-emu/log/*.txt >"$out/emulator.log" 2>/dev/null
  grep -aE 'Critical|Break reason|Error' "$out/emulator.log" | tail -5
fi
[ -f "$out/n2o.log" ] && { grep -v '^stat:' "$out/n2o.log"; grep '^stat:' "$out/n2o.log" | tail -3; }
echo "emurun: $verdict; $display, stereo $stereo, new 3DS $new; results in $out"
[ "$verdict" = finished ]
