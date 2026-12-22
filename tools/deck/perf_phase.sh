#!/bin/bash
# On the Deck, from the package's folder: perf on the SDK's GPU command thread (or THREAD=<name prefix>) of the running
# GRAW program from a script phase on. Usage: tools/deck/perf_phase.sh <out> [phase] [seconds]
# Writes <out>.flat.txt (functions), <out>.lib.txt (per library). Own processes only, no system change;
# no call stacks: SteamOS keeps those from normal users.
OUT="$1"; PH="${2:-stand}"; SEC="${3:-15}"; THREAD="${THREAD:-GPU Commands}"
cd "$(dirname "$0")/../.." || exit 1
START=$(date +%s)
for i in $(seq 1 420); do
  L=$(ls -1t logs/*.log userdata-*/*.log userdata-*/logs/*.log 2>/dev/null | head -1)
  [ -n "$L" ] && [ "$(stat -c %Y "$L")" -ge "$START" ] && grep -q "phase: $PH" "$L" && break
  sleep 1
done
P=$(pgrep -x 'graw(_campaign|_mp)?' | head -1); [ -n "$P" ] || { echo "game not running"; exit 1; }
sleep 2
T=$(for t in /proc/$P/task/*; do grep -q "^$THREAD" "$t/comm" && echo "${t##*/}" && break; done)
[ -n "$T" ] || { echo "no thread $THREAD"; exit 1; }
perf record -q -e cycles:u -F 999 -t "$T" -o "/tmp/graw_perf.data" -- sleep "$SEC" 2>&1 | tail -2
perf report -i /tmp/graw_perf.data --percent-limit 0.3 --stdio 2>/dev/null | grep -v "^#\|^$" | head -90 > "$OUT.flat.txt"
perf report -i /tmp/graw_perf.data --sort dso --stdio 2>/dev/null | grep -v "^#\|^$" | head -20 > "$OUT.lib.txt"
rm -f /tmp/graw_perf.data; echo "perf: thread $T, $SEC s -> $OUT.*"
