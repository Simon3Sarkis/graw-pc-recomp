#!/bin/bash
# Build the Linux / Steam Deck release locally (nothing is uploaded or tagged). Run inside the WSL build
# tree (/root/graw, synced by tools/wsl_sync.sh) after building linux-amd64-relwithdebinfo:
#   bash tools/make_release_linux.sh [version]
# Makes, from one folder (RecompLauncher's "same folder" rule):
#   dist/graw-v<version>-linux-x86_64.tar.gz   always
#   dist/graw-v<version>-linux-x86_64.AppImage only with an AppImage type-2 runtime in
#                                              tools/appimage/runtime-x86_64 (not shipped in the repo)
# Folder: AppRun, graw.desktop, graw-port.png (+ .DirIcon), recomplauncher.json, README.txt, VERSION,
# licenses/, usr/bin/ (graw, graw_campaign, graw_mp, librexruntimerd.so / librexgpu-xenosrd.so, graw.toml,
# graw_campaign.toml, graw_mp.toml = the shipped settings). No game files, nothing made from the game.
# Built on Ubuntu 24.04 with the linux-amd64-relwithdebinfo preset.
set -eu
cd "$(dirname "$0")/.."
VERSION="${1:-0.1.0}"
BUILD="${BUILD:-out/build/linux-amd64-relwithdebinfo}"
if grep -q "march=x86-64-v2" "$BUILD/build.ninja"; then echo "$BUILD was configured with -march=x86-64-v2 (no FMA): cmake --preset linux-amd64-relwithdebinfo, build, again"; exit 1; fi
SDK_OUT="${SDK_OUT:-third_party/rexglue-sdk/out/linux-amd64}"
NAME="graw-v$VERSION-linux-x86_64"
OUT="dist/$NAME"
# The schema lives in the Windows checkout's ../_shared (not synced into WSL): check from there.
CHECKOUT="${CHECKOUT:-/mnt/f/Xbox 360 Recomps/GRAW}"
if [ -f "$CHECKOUT/../_shared/recomplauncher-docs/recomplauncher.schema.json" ]; then
  cmp -s packaging/recomplauncher.json "$CHECKOUT/packaging/recomplauncher.json" || { echo "manifest differs from $CHECKOUT: sync first"; exit 1; }
  (cd "$CHECKOUT" && python3 tools/check_manifest.py packaging/recomplauncher.json)
else
  python3 tools/check_manifest.py packaging/recomplauncher.json
fi
rm -rf "$OUT" && mkdir -p "$OUT/usr/bin" "$OUT/licenses"
cp "$BUILD/graw" "$BUILD/graw_campaign" "$BUILD/graw_mp" "$OUT/usr/bin/"
cp "$SDK_OUT"/librexruntime*.so "$SDK_OUT"/librexgpu-xenos*.so "$OUT/usr/bin/"
strip --strip-debug "$OUT/usr/bin/graw" "$OUT/usr/bin/graw_campaign" "$OUT/usr/bin/graw_mp" "$OUT"/usr/bin/*.so
for e in graw graw_campaign graw_mp; do cat config/graw.runtime.toml config/graw.linux.toml > "$OUT/usr/bin/$e.toml"; done
cp packaging/AppRun packaging/graw.desktop packaging/graw-port.png packaging/recomplauncher.json \
   packaging/README.txt "$OUT/"
sed -i 's/\r$//' "$OUT/AppRun" "$OUT/graw.desktop"
chmod 755 "$OUT/AppRun" "$OUT/usr/bin/graw" "$OUT/usr/bin/graw_campaign" "$OUT/usr/bin/graw_mp"
ln -s graw-port.png "$OUT/.DirIcon"
printf '%s' "$VERSION" > "$OUT/VERSION"
cp LICENSE "$OUT/licenses/graw-pc-port-GPL-3.0.txt"
cp third_party/rexglue-sdk/LICENSE "$OUT/licenses/rexglue-sdk.txt"
for dir in third_party/rexglue-sdk/thirdparty/*/; do
  lib=$(basename "$dir")
  found=$(find "$dir" -maxdepth 1 -type f -iregex '.*/\(license\|copying\|copyright\|notice\|unlicense\)[^/]*' | head -3)
  [ -n "$found" ] || found=$(find "$dir" -maxdepth 2 -type f -iregex '.*/\(license\|copying\|copyright\|unlicense\)[^/]*' | head -3)
  for f in $found; do cp "$f" "$OUT/licenses/$lib-$(basename "$f")"; done
done
tar -C dist -czf "dist/$NAME.tar.gz" "$NAME"
echo "release: dist/$NAME.tar.gz ($(du -h "dist/$NAME.tar.gz" | cut -f1))"
RUNTIME=tools/appimage/runtime-x86_64
if [ -f "$RUNTIME" ]; then
  rm -f "dist/$NAME.squashfs" "dist/$NAME.AppImage"
  mksquashfs "$OUT" "dist/$NAME.squashfs" -root-owned -noappend -comp zstd -quiet -no-progress
  cat "$RUNTIME" "dist/$NAME.squashfs" > "dist/$NAME.AppImage"
  rm "dist/$NAME.squashfs"
  chmod 755 "dist/$NAME.AppImage"
  echo "release: dist/$NAME.AppImage ($(du -h "dist/$NAME.AppImage" | cut -f1))"
else
  echo "no AppImage: put the AppImage type-2 runtime at $RUNTIME (see tools/appimage/README.txt)"
fi
