#!/bin/sh
# Builds dist/ReContracts-v<version>-win32.zip from build/ and the tracked release files: the mod DLL and
# what goes beside it. Never copies game files.
# Usage: packaging/package.sh [--allow-dirty]
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(tr -d '[:space:]' < "$ROOT/VERSION")
NAME="ReContracts-v$VERSION-win32"
OUT="$ROOT/dist/$NAME"
ZIP="$ROOT/dist/$NAME.zip"

if [ "${1:-}" != "--allow-dirty" ]; then
    if ! git -C "$ROOT" diff --quiet || ! git -C "$ROOT" diff --cached --quiet; then
        echo "package.sh: working tree is not clean (use --allow-dirty for a local test)" >&2
        exit 1
    fi
fi

for f in build/dinput8.dll build/ReContractsConfig.exe build/ReContractsSettings.exe build/dsoal.dll build/dsoal-aldrv.dll; do
    [ -f "$ROOT/$f" ] || { echo "package.sh: missing $f (run cmake --build build)" >&2; exit 1; }
done
[ -n "$VERSION" ] || { echo "package.sh: VERSION is empty" >&2; exit 1; }

rm -rf "$OUT" "$ZIP"
mkdir -p "$OUT"
cp "$ROOT/build/dinput8.dll" "$OUT/dinput8.dll"
cp "$ROOT/build/ReContractsConfig.exe" "$OUT/ReContractsConfig.exe"
cp "$ROOT/build/ReContractsSettings.exe" "$OUT/ReContractsSettings.exe"
cp "$ROOT/build/dsoal.dll" "$OUT/dsoal.dll"
cp "$ROOT/build/dsoal-aldrv.dll" "$OUT/dsoal-aldrv.dll"
cp "$ROOT/packaging/ReContracts.ini" "$OUT/ReContracts.ini"
cp "$ROOT/packaging/install-windows.ps1" "$OUT/install-windows.ps1"
cp "$ROOT/packaging/install-deck.sh" "$OUT/install-deck.sh"
chmod +x "$OUT/install-deck.sh"
cp "$ROOT/INSTALL.md" "$OUT/INSTALL.md"
cp "$ROOT/CHANGELOG.md" "$OUT/CHANGELOG.md"
cp "$ROOT/LICENSE" "$OUT/LICENSE"
cp "$ROOT/THIRD_PARTY_NOTICES.md" "$OUT/THIRD_PARTY_NOTICES.md"
cp "$ROOT/VERSION" "$OUT/VERSION"
mkdir -p "$OUT/docs"
cp "$ROOT/docs/LEGAL.md" "$OUT/docs/LEGAL.md"
cp -R "$ROOT/licenses" "$OUT/licenses"
sed "s/@VERSION@/$VERSION/g" "$ROOT/packaging/README.txt" > "$OUT/README.txt"

# The package must never contain the game or extracted game data.
# (any case: the game's names and extensions, as in .github/workflows/ci.yml and release.yml)
forbidden=$(find "$OUT" \( -iname 'HitmanContracts.exe' -o -iname 'HitmanContracts.ini' -o -iname 'Assets' -o -iname 'Scenes' \
    -o -iname 'Movies' -o -iname '*.zip' -o -iname '*.whd' -o -iname '*.gms' -o -iname '*.tex' -o -iname '*.snd' \
    -o -iname '*.anm' -o -iname '*.wav' -o -iname '*.bik' -o -iname '*.blap' \) -print)
if [ -n "$forbidden" ]; then
    echo "package.sh: refusing to package game files:" >&2
    echo "$forbidden" >&2
    exit 1
fi

if command -v sha256sum >/dev/null 2>&1; then
    (cd "$OUT" && find . -type f ! -name SHA256SUMS | sort | xargs sha256sum > SHA256SUMS)
else
    (cd "$OUT" && find . -type f ! -name SHA256SUMS | sort | xargs shasum -a 256 > SHA256SUMS)
fi

if command -v zip >/dev/null 2>&1; then
    (cd "$ROOT/dist" && zip -qr "$NAME.zip" "$NAME")
else
    (cd "$ROOT/dist" && ditto -c -k --keepParent "$NAME" "$NAME.zip")
fi

echo "package: $ZIP"
echo "version: $VERSION"
echo "files:"
(cd "$OUT" && find . -type f | sort)
