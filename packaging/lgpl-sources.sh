#!/bin/sh
# Puts the complete corresponding source of the LGPL audio DLLs next to the release package (dist/), to be attached
# to the GitHub release: DSOAL (dsoal.dll) and OpenAL Soft (dsoal-aldrv.dll) as the upstream archives the build uses
# (URL and SHA-256 from CMakeLists.txt, checked), and OpenAL Soft's build-only patch.
# Usage: packaging/lgpl-sources.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$ROOT/dist
mkdir -p "$OUT"
# fetch NAME: the URL and hash of ExternalProject NAME in CMakeLists.txt
fetch() {
  url=$(awk -v p="ExternalProject_Add($1" '$1 == p { on = 1 } on && $1 == "URL" { print $2; exit }' "$ROOT/CMakeLists.txt")
  hash=$(awk -v p="ExternalProject_Add($1" '$1 == p { on = 1 } on && $1 == "URL_HASH" { sub(/SHA256=/, "", $2); print $2; exit }' "$ROOT/CMakeLists.txt")
  [ -n "$url" ] && [ -n "$hash" ] || { echo "lgpl-sources.sh: no URL / URL_HASH for $1 in CMakeLists.txt" >&2; exit 1; }
  curl -fsSL -o "$OUT/$2.part" "$url"
  echo "$hash  $OUT/$2.part" | shasum -a 256 -c - > /dev/null || { echo "lgpl-sources.sh: checksum mismatch for $url" >&2; exit 1; }
  mv "$OUT/$2.part" "$OUT/$2"
  echo "$OUT/$2"
}
commit=$(awk '$1 == "ExternalProject_Add(dsoal" { on = 1 } on && $1 == "URL" { n = split($2, a, "/"); sub(/\.tar\.gz$/, "", a[n]); print a[n]; exit }' "$ROOT/CMakeLists.txt")
version=$(awk '$1 == "ExternalProject_Add(openal_soft" { on = 1 } on && $1 == "URL" { n = split($2, a, "/"); sub(/\.tar\.gz$/, "", a[n]); print a[n]; exit }' "$ROOT/CMakeLists.txt")
fetch dsoal "dsoal-$commit-source.tar.gz"
fetch openal_soft "openal-soft-$version-source.tar.gz"
cp "$ROOT/licenses/OpenAL-Soft-patch.cmake" "$OUT/OpenAL-Soft-patch.cmake"
echo "$OUT/OpenAL-Soft-patch.cmake"
