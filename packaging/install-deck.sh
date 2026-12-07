#!/bin/sh
# ReContracts - installer for the Steam Deck / Linux (Proton).
# Copies the mod (dinput8.dll, the EAX DLLs, the configuration tool, the Deck settings) next to the user's own
# HitmanContracts.exe; --uninstall takes it out again. The game's own files are never copied or changed.
#
# Usage: sh ./install-deck.sh [--game-dir DIR] [--uninstall] [--dry-run]  (sh: an unpacker may drop the x bit)
# Game folders looked at: Steam's common/Hitman Contracts, ~/Games/HitmanContracts, ~/Games/Hitman-Contracts.
set -eu
GAME_DIR=${RECONTRACTS_GAME_DIR:-}
UNINSTALL=0
DRY=0
while [ $# -gt 0 ]; do
    case "$1" in
        --game-dir) GAME_DIR=$2; shift ;;
        --uninstall) UNINSTALL=1 ;;
        --dry-run) DRY=1 ;;
        -h|--help) sed -n '2,7p' "$0"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 1 ;;
    esac
    shift
done

say() { printf '%s\n' "$*"; }
fail() { printf 'error: %s\n' "$*" >&2; exit 1; }
run() { if [ "$DRY" = 1 ]; then say "would: $*"; else "$@"; fi; }

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# The PE timestamp of an executable as 8 hex digits (the supported GOG build: 4091141b; the Steam release of 2013 is
# another build, which the mod does not support and leaves alone).
pe_stamp() {
    off=$(od -An -tu4 -j 60 -N 4 "$1" 2>/dev/null | tr -d ' ')
    [ -n "$off" ] && od -An -tx4 -j $((off + 8)) -N 4 "$1" 2>/dev/null | tr -d ' '
}
SUPPORTED=4091141b
if [ -z "$GAME_DIR" ]; then
    # (the first folder with the supported build; else the first with any HitmanContracts.exe, warned about below)
    for candidate in "$HOME/Games/HitmanContracts" "$HOME/Games/Hitman-Contracts" \
                     "$HOME/.local/share/Steam/steamapps/common/Hitman Contracts"; do
        [ -f "$candidate/HitmanContracts.exe" ] || continue
        if [ "$(pe_stamp "$candidate/HitmanContracts.exe")" = "$SUPPORTED" ]; then GAME_DIR=$candidate; break; fi
        [ -n "$GAME_DIR" ] || GAME_DIR=$candidate
    done
fi
[ -n "$GAME_DIR" ] || fail "HitmanContracts.exe not found; pass --game-dir DIR."
[ -f "$GAME_DIR/HitmanContracts.exe" ] || fail "$GAME_DIR/HitmanContracts.exe not found."
FILES="dinput8.dll dsoal.dll dsoal-aldrv.dll ReContractsConfig.exe ReContractsSettings.exe"

if [ "$UNINSTALL" = 1 ]; then
    for file in $FILES; do
        if [ -f "$GAME_DIR/$file" ]; then run rm -f "$GAME_DIR/$file"; fi
        if [ -f "$GAME_DIR/$file.before-mod" ]; then run mv "$GAME_DIR/$file.before-mod" "$GAME_DIR/$file"; fi
    done
    say 'The mod is removed. ReContracts.ini and ReContracts.log were kept; remove the launch option in Steam.'
    exit 0
fi

for file in $FILES; do [ -f "$SCRIPT_DIR/$file" ] || fail "$file missing beside the installer - unpack the whole package."; done
say "game: $GAME_DIR"
stamp=$(pe_stamp "$GAME_DIR/HitmanContracts.exe")
if [ "$stamp" != "$SUPPORTED" ]; then
    say "WARNING: this HitmanContracts.exe (PE timestamp 0x$stamp) is not the supported GOG build (0x$SUPPORTED)."
    say "         The mod stays off with it and the game runs unchanged. The Steam release is another build and is"
    say "         not supported; pass --game-dir with the GOG installation."
fi
# An installed ReContracts (its dinput8.dll names itself in the log line "ReContracts mod: ..."): an update, the old
# files are replaced, not kept. Otherwise a file of another mod (a foreign dinput8.dll) is kept once, for --uninstall;
# ReContracts*.exe are always ours.
UPDATE=0
if [ -f "$GAME_DIR/dinput8.dll" ] && grep -q -a 'ReContracts mod:' "$GAME_DIR/dinput8.dll"; then UPDATE=1; say "updating the installed ReContracts"; fi
for file in $FILES; do
    keep=1
    case $file in ReContracts*) keep=0 ;; esac
    [ "$UPDATE" = 0 ] || keep=0
    if [ "$keep" = 1 ] && [ -f "$GAME_DIR/$file" ] && [ ! -f "$GAME_DIR/$file.before-mod" ] && ! cmp -s "$GAME_DIR/$file" "$SCRIPT_DIR/$file"; then
        run cp -f "$GAME_DIR/$file" "$GAME_DIR/$file.before-mod"
    fi
    run cp -f "$SCRIPT_DIR/$file" "$GAME_DIR/$file"
done
if [ ! -f "$GAME_DIR/ReContracts.ini" ]; then
    say "writing the Deck settings (ReContracts.ini)"
    if [ "$DRY" = 1 ]; then
        say "would write $GAME_DIR/ReContracts.ini"
    else
        # (the package's settings, with CAS sharpening for the Deck's smaller screen)
        sed -e 's/^Upscaler=.*/Upscaler=cas/' -e 's/^Sharpness=.*/Sharpness=30/' "$SCRIPT_DIR/ReContracts.ini" > "$GAME_DIR/ReContracts.ini"
    fi
else
    say 'ReContracts.ini exists: kept as it is'
fi

say ''
say 'The mod is installed. In Steam, set the launch options of Hitman: Contracts (or of its non-Steam shortcut):'
say '    WINEDLLOVERRIDES="dinput8=n,b" %command%'
say 'Proton then loads the mod. Gamepad=1 is on; enable Steam Input for the game.'
say 'A start window with Play and Settings: set the shortcut target to ReContractsSettings.exe (INSTALL.md).'
say "ReContracts.log in $GAME_DIR shows 'ReContracts mod: N hooks, M patches in place' after the start."
