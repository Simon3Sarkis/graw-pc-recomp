#!/bin/bash
# On the Deck, from the package's folder: run one GRAW program with an input script, log busy threads, clocks and
# watts next to it (monitor.sh). Usage: tools/deck/run_native.sh <graw|graw_campaign|graw_mp> <name> <script> [--flags]
# Fresh user data per run (userdata-<name>); results: runs/<name>.log, runs/<name>.mon.txt, snaps/<name>/.
# Doesn't start while another game runs. LIMIT=<s> ends a run that hangs (default 420: the first start prepares shaders).
set -u
cd "$(dirname "$0")/../.." || exit 1
EXE="$1"; NAME="$2"; SCRIPT="$3"; shift 3
if ps -eo comm= | grep -E "^(SuperOdyssey|fifastreet|forza3|topspin|knights|graw|reaper|[Tt]wisted)"; then echo "another game runs"; exit 76; fi
UD="$PWD/userdata-$NAME"; [ -e "$UD" ] && { echo "$UD exists; pick another name"; exit 1; }
mkdir -p "$UD" runs "snaps/$NAME"
export DISPLAY="${DISPLAY:-:0}" LD_LIBRARY_PATH="$PWD"
CACHE="$PWD/cache"
# COLD=1: a first start - an empty shader store and no driver cache for this one program (nothing on the Deck is cleared).
if [ -n "${COLD:-}" ]; then CACHE="$PWD/cache-$NAME"; rm -rf "$CACHE"; mkdir -p "$CACHE"; export MESA_SHADER_CACHE_DISABLE=true; fi
rm -f "runs/$NAME.mon.txt"
bash tools/deck/monitor.sh "runs/$NAME.mon.txt" "${MON_S:-4}" &
START=$(date +%s)
# Somebody starts a game from Steam (its starter is called reaper) or Twisted Metal: ours ends at once, also when the PC is gone.
( while sleep 2; do o=$(ps -eo comm= | grep -E "^(reaper|[Tt]wisted)" | head -1); [ -n "$o" ] && { echo "THE DECK IS IN USE ($o): run ended"; pkill -x "$EXE"; sleep 3; pkill -9 -x "$EXE"; break; }; done ) &
WATCH=$!
timeout "${LIMIT:-420}" "./$EXE" --input_script="$PWD/$SCRIPT" --input_script_clock_from_first_poll=true --user_data_root="$UD" \
  --cache_root="$CACHE" --input_script_snap_dir="$PWD/snaps/$NAME" --headless=true --hid_rumble_enabled=false "$@" > "runs/$NAME.stdout.txt" 2>&1
echo "exit $? after $(( $(date +%s) - START )) s"; kill $WATCH 2>/dev/null
LOG=$(find logs "$UD" -maxdepth 2 -name "*.log" -newermt "@$START" 2>/dev/null | head -1)
[ -n "$LOG" ] && cp "$LOG" "runs/$NAME.log"
grep -E "critical|FATAL|\[error\]" "runs/$NAME.log" 2>/dev/null | head -5
[ -n "${COLD:-}" ] && rm -rf "$PWD/cache-$NAME"
true
