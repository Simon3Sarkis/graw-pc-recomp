#!/bin/bash
# Linux build in WSL (/root/graw) and the Deck package, copied to dist/${DIST:-graw-deck-linux}. Same rules as
# _shared/light_build.sh: one build at a time (build.lock), not during a quiet lock (quiet.sh: except in
# a window the coordinator gave GRAW) or a timing run, 30 minutes of
# waiting behind an open FIFA Street 3 / Mario Odyssey, then 4 jobs (or as many as _shared/locks/build-threads.txt says) at the lowest priority. In the background.
cd "$(dirname "$0")/.." || exit 2
L="$(pwd)/../_shared/locks"; B="$L/build.lock"; T0=$(date +%s)
busy() {
  bash "$L/../quiet.sh" GRAW && return 0
  [ -e "$L/timing.lock" ] && return 0
  [ $(( $(date +%s) - T0 )) -gt 1800 ] && return 1
  tasklist //FO CSV //NH 2>/dev/null | grep -i -q -E '"(SuperOdysseyRecomp|fifastreet3)[^"]*\.exe"' &&
    powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$L/../other_game.ps1")" >/dev/null
}
while :; do
  if ! busy && ( set -o noclobber; echo "GRAW-Linux $$ $(date +%d_%H:%M)" > "$B" ) 2>/dev/null; then break; fi
  [ $(( $(date +%s) - T0 )) -gt ${MAXWAIT:-5400} ] && { echo "gave up waiting"; exit 75; }
  sleep 20
done
trap 'rm -f "$B"' EXIT INT TERM
J=$(head -1 "$L/build-threads.txt" 2>/dev/null | grep -o "^[0-9]*"); J=${J:-4}
echo "build start $(date +%T), $J jobs"
export MSYS_NO_PATHCONV=1
wsl.exe -d Ubuntu-24.04 -u root -- bash -c 'set -e
  bash "/mnt/f/Xbox 360 Recomps/GRAW/tools/wsl_sync.sh"
  cd /root/graw
  find tools -name "*.sh" -exec sed -i "s/\r$//" {} +
  # The build folder keeps the flags it was configured with: take the preset again, and look (v2 has no FMA).
  nice -n 19 cmake --preset linux-amd64-relwithdebinfo
  if grep -q "march=x86-64-v2" out/build/linux-amd64-relwithdebinfo/build.ninja; then echo "still -march=x86-64-v2 in build.ninja"; exit 1; fi
  nice -n 19 cmake --build out/build/linux-amd64-relwithdebinfo --parallel "$2"
  bash tools/make_deck_package_linux.sh
  mkdir -p "/mnt/f/Xbox 360 Recomps/GRAW/dist/$1"
  cp -r dist/graw-deck-linux/. "/mnt/f/Xbox 360 Recomps/GRAW/dist/$1/"' _ "${DIST:-graw-deck-linux}" "$J"
rc=$?; echo "build end $(date +%T) rc=$rc"; exit $rc
