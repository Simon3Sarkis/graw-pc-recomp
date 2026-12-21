#!/bin/bash
# From the PC (Git Bash): run a test script on the Steam Deck and fetch its log, power / thread log and snaps (after
# the Forza 3 port's script). Holds _shared/locks/deck.lock for this one run.
# Usage: tools/deck/remote_run.sh <graw|graw_campaign|graw_mp> <name> <script.txt> [--flags...]
# Results: work/runs/<name>.log, .mon.txt; work/snaps/<name>/. "OVERLAP" in the output = another game or build ran on
# the Deck meanwhile: not a result. Exit 75 = gave up waiting.
set -u
cd "$(dirname "$0")/../.."
DECK="${DECK:-steamdeck}"; DEST="${DEST:-Projects/graw-native}"
EXE="$1"; NAME="$2"; SCRIPT="$3"; shift 3
EXTRA=""; [ $# -gt 0 ] && EXTRA=$(printf ' %q' "$@")
LOCK="../_shared/locks/deck.lock"
BUSY='[S]uperOdyssey|[f]ifastreet|[f]orza3( |$)|[t]opspin|[k]nights|[g]raw|[c]lang|[c]c1plus'
got=""
for i in $(seq 1 ${WAIT_TRIES:-360}); do
  if ( set -o noclobber; echo "GRAW $NAME, pid $$ $(date +%d_%H:%M), 4 min" > "$LOCK" ) 2>/dev/null; then
    other=$(ssh "$DECK" "pgrep -af '$BUSY'" || [ $? -eq 1 ])
    [ -z "$other" ] && { got=1; break; }
    rm -f "$LOCK"
  fi
  sleep 10
done
[ -n "$got" ] || { echo "the Deck stayed busy"; exit 75; }
trap 'rm -f "$LOCK"' EXIT INT TERM
ssh "$DECK" "cd ~/$DEST && rm -rf userdata-$NAME snaps/$NAME && mkdir -p runs && \
  systemd-run --user --unit=graw-$NAME --collect --working-directory=\$HOME/$DEST -E DISPLAY=:0 \
    -E XDG_RUNTIME_DIR=/run/user/\$(id -u) bash -c 'bash tools/deck/run_native.sh $EXE $NAME $SCRIPT$EXTRA > runs/$NAME.out 2>&1' >/dev/null && \
  for i in \$(seq 1 200); do systemctl --user is-active -q graw-$NAME || break; \
    o=\$(pgrep -af '[S]uperOdyssey|[f]ifastreet|[f]orza3( |\$)|[t]opspin|[k]nights|[c]lang|[c]c1plus' | head -1 | cut -c1-100); \
    [ -n \"\$o\" ] && echo \"OVERLAP \$(date +%T) \$o\"; sleep 3; done; cat runs/$NAME.out"
mkdir -p work/runs "work/snaps/$NAME"
scp -q "$DECK:$DEST/runs/$NAME.log" "$DECK:$DEST/runs/$NAME.mon.txt" work/runs/ || true
scp -q -r "$DECK:$DEST/snaps/$NAME/." "work/snaps/$NAME/" 2>/dev/null || true
