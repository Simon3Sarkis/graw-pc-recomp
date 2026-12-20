#!/bin/bash
# Sync the GRAW checkout into the WSL build tree for the native Linux build (Steam Deck),
# as Top Spin 3 / FIFA Street 3 / Knights Contract do.
# Usage (from Windows): wsl -d Ubuntu-24.04 -u root -- bash "/mnt/f/Xbox 360 Recomps/GRAW/tools/wsl_sync.sh"
# Copies the sources, config, codegen manifests and the shader recipe; of the game only the three
# program images (the codegen step's inputs), never the rest of game/, work, builds or dist.
# The tree stays inside WSL.
set -eu
SRC="$(cd "$(dirname "$0")/.." && pwd)/"
DST=/root/graw/
mkdir -p "$DST/game"
rsync -a --delete --exclude '/game' --exclude '/work/' --exclude '/out/' --exclude '/dist/' \
  --exclude '/third_party/rexglue-sdk/out/' --exclude '*.iso' --exclude '.git/' "$SRC" "$DST"
rsync -a "$SRC/game/default.xex" "$SRC/game/Yeti_Final_Xenon.exe" "$SRC/game/GR3Xenon_Release.exe" "$DST/game/"
du -sh "$DST"
