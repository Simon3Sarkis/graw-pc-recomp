#!/bin/bash
# From the PC (Git Bash): run a test script on the Steam Deck and fetch its log, power / thread log and snaps (after
# the Forza 3 port's script). Holds _shared/locks/deck.lock for this one run; a lock that begins with "GRAW turn" is ours already and stays.
# Usage: tools/deck/remote_run.sh <graw|graw_campaign|graw_mp> <name> <script.txt> [--flags...]
# Results: work/runs/<name>.log, .mon.txt; work/snaps/<name>/. "OVERLAP" in the output = another game or build ran on
# the Deck meanwhile: not a result. COLD=1: with an empty shader store and no driver cache. PERF=<phase>: tools/deck/perf_phase.sh from that phase on (20 s). Exit 75 = gave up waiting.
set -u
cd "$(dirname "$0")/../.."
DECK="${DECK:-steamdeck}"; DEST="${DEST:-Projects/graw-native}"
EXE="$1"; NAME="$2"; SCRIPT="$3"; shift 3
EXTRA=""; [ $# -gt 0 ] && EXTRA=$(printf ' %q' "$@")
LOCK="../_shared/locks/deck.lock"
# Program names, not command lines: a script that only mentions a game is not a game.
BUSY='^(SuperOdyssey|fifastreet|forza3|topspin|knights|graw|reaper|[Tt]wisted|clang|cc1plus|ld\.lld)'
ssh() { command ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 "$@"; }
MAX=$(( ${LIMIT:-420} + 60 ))
got=""; TURN=""; head -1 "$LOCK" 2>/dev/null | grep -q "^GRAW turn" && TURN=1
for i in $(seq 1 ${WAIT_TRIES:-360}); do
  if [ -n "$TURN" ] || ( set -o noclobber; echo "GRAW $NAME, pid $$ $(date +%d_%H:%M), 4 min" > "$LOCK" ) 2>/dev/null; then
    names=$(ssh "$DECK" 'ps -eo comm=') && other=$(grep -E "$BUSY" <<< "$names")
    [ -n "$names" ] && [ -z "$other" ] && { got=1; break; }
    [ -n "$TURN" ] || rm -f "$LOCK"
  fi
  sleep 10
done
[ -n "$got" ] || { echo "the Deck stayed busy"; exit 75; }
[ -n "$TURN" ] || trap 'rm -f "$LOCK"' EXIT INT TERM
ssh "$DECK" "cd ~/$DEST && md5sum $EXE librexgpu-xenosrd.so | cut -c1-12,33-"  # which build this was
ssh "$DECK" "trap '' PIPE; cd ~/$DEST && rm -rf userdata-$NAME snaps/$NAME && mkdir -p runs && \
  systemd-run --user --unit=graw-$NAME --collect -p RuntimeMaxSec=$MAX -p TimeoutStopSec=10 --working-directory=\$HOME/$DEST -E DISPLAY=:0 \
    -E XDG_RUNTIME_DIR=/run/user/\$(id -u) ${COLD:+-E COLD=1} ${LIMIT:+-E LIMIT=$LIMIT} ${MON_S:+-E MON_S=$MON_S} bash -c '${PERF:+(bash tools/deck/perf_phase.sh runs/$NAME $PERF 20 > runs/$NAME.perf.txt 2>&1 &) ; }bash tools/deck/run_native.sh $EXE $NAME $SCRIPT --hid_rumble_enabled=false$EXTRA > runs/$NAME.out 2>&1' >/dev/null && \
  for i in \$(seq 1 $((MAX / 3 + 10))); do systemctl --user is-active -q graw-$NAME || break; \
    o=\$(ps -eo comm= | grep -E '^(SuperOdyssey|fifastreet|forza3|topspin|knights|clang|cc1plus|ld\.lld|reaper|[Tt]wisted)' | sort -u | tr '\n' ' '); \
    [ -n \"\$o\" ] && echo \"OVERLAP \$(date +%T) \$o\"; sleep 3; done; \
  systemctl --user is-active -q graw-$NAME && { echo \"still running after the wait: stopped, not a result\"; systemctl --user stop graw-$NAME; }; \
  cat runs/$NAME.out"
mkdir -p work/runs "work/snaps/$NAME"
[ -n "${PERF:-}" ] && scp -q "$DECK:$DEST/runs/$NAME.*.txt" work/runs/
scp -q "$DECK:$DEST/runs/$NAME.log" "$DECK:$DEST/runs/$NAME.mon.txt" work/runs/ || true
scp -q -r "$DECK:$DEST/snaps/$NAME/." "work/snaps/$NAME/" 2>/dev/null || true
