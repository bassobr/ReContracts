#!/bin/sh
# Verifies a package produced by packaging/package.sh: contents, checksums, licences and absence of game files.
# Usage: packaging/verify-package.sh [dist/ReContracts-v<version>-win32.zip]
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(tr -d '[:space:]' < "$ROOT/VERSION")
NAME="ReContracts-v$VERSION-win32"
ZIP=${1:-"$ROOT/dist/$NAME.zip"}
[ -f "$ZIP" ] || { echo "verify-package.sh: no package at $ZIP" >&2; exit 1; }

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
unzip -q "$ZIP" -d "$TMP"
PKG="$TMP/$NAME"
[ -d "$PKG" ] || { echo "verify-package.sh: package root $NAME missing" >&2; exit 1; }

for f in dinput8.dll ReContractsConfig.exe ReContractsSettings.exe ReContracts.ini install-windows.ps1 install-deck.sh README.txt \
         INSTALL.md CHANGELOG.md LICENSE THIRD_PARTY_NOTICES.md VERSION SHA256SUMS dsoal.dll dsoal-aldrv.dll; do
    [ -f "$PKG/$f" ] || { echo "verify-package.sh: missing $f" >&2; exit 1; }
done
for f in licenses/SDL3-zlib.txt licenses/DSOAL-LGPL-2.1.txt licenses/OpenAL-Soft-LGPL-2.0.txt \
         licenses/OpenAL-Soft-patch.cmake licenses/stb_image-public-domain.txt licenses/MinHook-BSD-2.txt docs/LEGAL.md; do
    [ -f "$PKG/$f" ] || { echo "verify-package.sh: missing $f" >&2; exit 1; }
done

[ "$(tr -d '[:space:]' < "$PKG/VERSION")" = "$VERSION" ] || { echo "verify-package.sh: VERSION mismatch" >&2; exit 1; }

# (any case: the game's names and extensions, as in .github/workflows/ci.yml and release.yml)
forbidden=$(find "$PKG" \( -iname 'HitmanContracts.exe' -o -iname 'HitmanContracts.ini' -o -iname 'Assets' -o -iname 'Scenes' \
    -o -iname 'Movies' -o -iname '*.zip' -o -iname '*.whd' -o -iname '*.gms' -o -iname '*.tex' -o -iname '*.snd' \
    -o -iname '*.anm' -o -iname '*.wav' -o -iname '*.bik' -o -iname '*.blap' \) -print)
if [ -n "$forbidden" ]; then
    echo "verify-package.sh: game files found:" >&2
    echo "$forbidden" >&2
    exit 1
fi

if command -v sha256sum >/dev/null 2>&1; then
    (cd "$PKG" && sha256sum -c SHA256SUMS)
else
    (cd "$PKG" && shasum -a 256 -c SHA256SUMS)
fi

echo "verified: $ZIP"
echo "version:  $VERSION"
echo "files:    $(find "$PKG" -type f | wc -l | tr -d ' ')"
