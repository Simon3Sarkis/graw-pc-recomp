#!/bin/bash
# Package the native Linux build as a portable folder for the Steam Deck (no Proton).
# Run inside the WSL Ubuntu build tree (/root/graw, synced by tools/wsl_sync.sh):
#   bash tools/make_deck_package_linux.sh [build dir] [out dir]
# Contents: graw, graw_campaign, graw_mp + librexruntimerd / librexgpu-xenosrd, the three .toml files
# (from config/graw.runtime.toml), portable.txt (saves in userdata/ next to the programs), tests.
# No game files: put the extracted game (default.xex, Yeti_Final_Xenon.exe, GR3Xenon_Release.exe and the
# data folder) in game/ next to the programs, or point --game_data_root at it.
set -eu
cd "$(dirname "$0")/.."
BUILD="${1:-out/build/linux-amd64-relwithdebinfo}"
OUT="${2:-dist/graw-deck-linux}"
rm -rf "$OUT" && mkdir -p "$OUT"
SDK_OUT="${SDK_OUT:-third_party/rexglue-sdk/out/linux-amd64}"
cp "$BUILD/graw" "$BUILD/graw_campaign" "$BUILD/graw_mp" "$OUT/"
cp "$SDK_OUT"/librexruntime*.so "$SDK_OUT"/librexgpu-xenos*.so "$OUT/"
cp config/graw.runtime.toml "$OUT/graw.toml"
cp config/graw.runtime.toml "$OUT/graw_campaign.toml"
cp config/graw.runtime.toml "$OUT/graw_mp.toml"
: > "$OUT/portable.txt"
mkdir -p "$OUT/runs" "$OUT/snaps" "$OUT/tests"
cp -r tests/input "$OUT/tests/"
mkdir -p "$OUT/tools" && cp -r tools/deck "$OUT/tools/"
echo "package: $OUT ($(du -sh "$OUT" | cut -f1))"
