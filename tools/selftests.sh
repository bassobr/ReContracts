#!/bin/sh
# selftests.sh [--deck] [--set 'KEY VALUE']...: the features' self-tests (build/tests/dinput8.dll, target
# ReContractsModTests) in the game on the Windows test PC - once without ReContracts.ini (the original game) and once
# with the package's (packaging/ReContracts.ini). --deck: on the Steam Deck (tools/deck.sh, direct Proton start; the ini
# as install-deck.sh writes it). --set: that line in HitmanContracts.ini for both runs (repeatable), e.g.
# 'Resolution 1920x1080' on a device whose driver offers no 1024x768, where the original game ends at once.
# Each run ends itself after the late self-tests (--quit). Prints the result lines; exit 1 on a failure or a missing
# summary. The logs stay in test-output/[deck/]selftests-{noini,ini}.log, the runner's output in .out beside them.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DECK=; SETS=
parse() {
  while [ $# -gt 0 ]; do
    case "$1" in
      --deck) DECK=1 ;;
      --set) SETS="$SETS --set '$(printf '%s' "$2" | sed "s/'/'\\\\''/g")'"; shift ;;
      *) echo "selftests.sh: unknown option $1" >&2; exit 2 ;;
    esac
    shift
  done
}
parse "$@"
if [ -z "$DECK" ] && [ -z "$RECONTRACTS_DEVICE_LOCK" ]; then exec "$ROOT/tools/ondevice.sh" "$ROOT/tools/selftests.sh" "$@"; fi
OUT="${RECONTRACTS_OUT:-$ROOT/test-output${DECK:+/deck}}"
[ -f "$ROOT/build/tests/dinput8.dll" ] || { echo "build/tests/dinput8.dll missing: cmake --build build" >&2; exit 1; }
INI=$ROOT/packaging/ReContracts.ini
if [ -n "$DECK" ]; then
  mkdir -p "$OUT" && INI=$OUT/ReContracts-deck.ini
  sed -e 's/^Upscaler=.*/Upscaler=cas/' -e 's/^Sharpness=.*/Sharpness=30/' "$ROOT/packaging/ReContracts.ini" > "$INI"
else
  # (the flag file the runner looks for next to HitmanContracts.exe; no skip list - deck.sh --selftest sets its own)
  "$ROOT/tools/win.sh" > /dev/null <<'EOF'
Remove-Item C:\ReContracts\Hitman-Contracts\ReContracts.skiptests -EA 0
New-Item -ItemType File -Force C:\ReContracts\Hitman-Contracts\ReContracts.selftest | Out-Null
EOF
fi
status=0
for run in noini ini; do
  eval "set -- $SETS"
  if [ $run = ini ]; then set -- "$@" --ini "$INI"; fi
  if [ -n "$DECK" ]; then RECONTRACTS_DLL="$ROOT/build/tests/dinput8.dll" "$ROOT/tools/deck.sh" 1200 --selftest --quit "$@" > "$OUT/selftests-$run.out" 2>&1
  else RECONTRACTS_DLL="$ROOT/build/tests/dinput8.dll" "$ROOT/tools/wintest.sh" 600 --quit "$@" > "$OUT/selftests-$run.out" 2>&1; fi
  rm -f "$OUT/selftests-$run.log"
  cp "$OUT/ReContracts.log" "$OUT/selftests-$run.log" 2>/dev/null || : > "$OUT/selftests-$run.log"
  echo "--- $run"
  grep -a "^selftests:\|^late selftests:\|FAIL\|^fault\|dump written\|safe mode" "$OUT/selftests-$run.log" | cut -c1-240
  # (both summaries, nothing failed)
  [ "$(grep -ac "^selftests: .*, 0 failed\|^late selftests: .*, 0 failed" "$OUT/selftests-$run.log")" = 2 ] || status=1
done
exit $status
