#!/usr/bin/env bash
# Run one unattended build on the Old 3DS appliance and fetch what it wrote (AGENTS.md 11.4).
#
#   n2o_3ds/tools/hwrun.sh FILE.3dsx [--id BUILD_ID] [--result n2o.log|tess_probe.txt|...] [--out FILE] [--timeout S]
#
# Only for builds that end by themselves and hand the console back (make HW=1, or a probe's AUTORUN=1).
# Exit: 0 a complete, fresh result; 1 the run failed; 2 usage, or the console is not available.
#
# Lessons from the other projects' loops: judge a push by the console's transfer log, never by 3dslink's
# output; send a directed discovery before every HTTP read, which otherwise may answer nothing; a result
# counts only with this build's id on its last line; one reader at a time.
set -uo pipefail
IP=192.168.4.167                                # the only console any agent may contact
ATMCTL=${ATMCTL:-/mnt/nas/Development/netload_stub/tools/atmctl.py}
LINK=${DEVKITPRO:-/opt/devkitpro}/tools/bin/3dslink
result=n2o.log id= out= timeout=420 file=
while [ $# -gt 0 ]; do
  case $1 in
  --id) id=$2; shift 2 ;; --result) result=$2; shift 2 ;; --out) out=$2; shift 2 ;; --timeout) timeout=$2; shift 2 ;;
  -*) sed -n '2,8p' "$0"; exit 2 ;; *) file=$1; shift ;;
  esac
done
[ -f "$file" ] || { sed -n '2,8p' "$0"; exit 2; }
grep -qa '/3ds/netload_stub.3dsx' "$file" || { echo "hwrun: $file never hands the console back; build it with HW=1"; exit 2; }
out=${out:-${file%.3dsx}.$(date +%H%M%S).txt}
exec 9>"${TMPDIR:-/tmp}/n2o-hwrun.lock"; flock -n 9 || { echo "hwrun: another run of ours is going"; exit 2; }

wake() { timeout 20 python3 "$ATMCTL" --ip "$IP" discover 2>/dev/null; }
fetch() { wake >/dev/null; curl -sf --max-time 120 "http://$IP:8080$1" -o "$2"; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

wake | grep -q '"busy": false' || { echo "hwrun: the console is busy or not answering"; exit 2; }
timeout 3 bash -c "</dev/tcp/$IP/17491" 2>/dev/null || { echo "hwrun: the stub is not listening: another program is running"; exit 2; }
fetch /3ds/netload_stub/transfers.log "$tmp/before" || : >"$tmp/before"

size=$(stat -c %s "$file"); echo "hwrun: pushing $(basename "$file"), $((size / 1048576)) MB"
start=$SECONDS
timeout 420 "$LINK" -a "$IP" "$file" >"$tmp/link" 2>&1 9>&-
echo "hwrun: sent after $((SECONDS - start)) s; waiting for $result"

while [ $((SECONDS - start)) -lt "$timeout" ]; do
  sleep 15
  fetch "/3ds/n2o/$result" "$tmp/result" || continue
  last=$(grep -a 'RESULT COMPLETE' "$tmp/result" | tail -1)
  if [ -n "$last" ] && { [ -z "$id" ] || [[ $last == *"$id"* ]]; }; then
    cp "$tmp/result" "$out"
    echo "hwrun: complete after $((SECONDS - start)) s: $last"; echo "hwrun: $out"; exit 0
  fi
done
echo "hwrun: NO RESULT after $((SECONDS - start)) s"
fetch /3ds/netload_stub/transfers.log "$tmp/after" && echo "last push: $(tail -1 "$tmp/after") (local size $size)"
[ -s "$tmp/result" ] && { cp "$tmp/result" "$out"; echo "last $result (may be from another build): $out"; tail -5 "$out"; }
curl -sf --max-time 40 "http://$IP:8080/luma/atm/status.txt" | grep -aE '^(uptime_s|boot_count|failure|last_error)' 
exit 1
