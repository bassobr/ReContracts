#!/bin/sh
# deck.sh: runs the game on the Steam Deck (Game Mode) under Proton for N seconds (default 25), then fetches
# ReContracts.log, a screenshot and the game's error.log into test-output/deck/ and stops the game.
# Usage: tools/deck.sh [seconds] [--steam] [--no-dll] [--selftest] [--skip FILE] [--ini FILE] [--quit] [--probe]
#                      [--scene <DefaultScene, default C01-1\C01-1_MAIN.gms>] [--keep] [--set 'KEY VALUE']
#   --set 'KEY VALUE': that line in HitmanContracts.ini instead of the original's KEY line (e.g. 'Resolution 1280x800');
#     repeatable.
#   (default) direct: Proton 10.0 in the Steam Linux Runtime (sniper) as a systemd user unit, prefix
#     ~/Games/HitmanContracts-pfx, DXVK's d3d8; gamescope shows the window because it is tagged with the focused app
#     id, but Steam Input stays with the Steam UI (no controller in the game).
#   --steam: through the Steam shortcut "Hitman: Contracts (ReContracts)" (steam://rungameid), as a user would start
#     it: focused by gamescope, Steam Input gives the controller to the game as an Xbox controller.
#   --no-dll: the original (dinput8.dll removed). --selftest: ReContracts.selftest (the self-tests run).
#   --skip FILE: FILE as ReContracts.skiptests. --ini FILE: FILE as ReContracts.ini (modern paths). Without these
#     options the files are removed. --quit / --probe: as tools/wintest.sh. --keep: leave the game running.
#   dsoal.dll / dsoal-aldrv.dll (Audio=OpenAL) go along with an ini that sets Audio=OpenAL or with --selftest (the test
#     Audio_*) and are removed by every other run; AudioLog=1's logs are fetched.
#   RECONTRACTS_DECK_ENV="WINEDEBUG=+dsound DXVK_HUD=fps": more environment for the direct start (output in proton.log).
#   RECONTRACTS_DLL: another DLL than build/dinput8.dll (tools/selftests.sh --deck: the test build).
#   RECONTRACTS_DECK_HOST: the Deck as user@host (required; key login).
#   --exe: ReContracts.exe (direct start only) in ~/Games/ReContracts with the game in Assets/ there (copied once from
#     ~/Games/HitmanContracts, which stays as it is) and its own prefix ~/Games/ReContracts-pfx; the ReContracts.* files
#     and ppo/ beside the exe, HitmanContracts.ini in Assets/.
# The Deck is shared by every checkout / worktree: one run at a time (lock ~/.recontracts-deck.lock, waits).
if [ -z "$RECONTRACTS_DECK_LOCK" ]; then
  RECONTRACTS_DECK_LOCK=$HOME/.recontracts-deck.lock exec /usr/bin/lockf -k "$HOME/.recontracts-deck.lock" "$0" "$@"
fi
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SECONDS_=25
case "$1" in [0-9]*) SECONDS_=$1; shift ;; esac
STEAM=; NO_DLL=; EXE=; SELFTEST=; SKIP=; INI=; QUIT=; PROBE=; KEEP=; SET=; SCENE='C01-1\C01-1_MAIN.gms'
while [ $# -gt 0 ]; do
  case "$1" in
    --steam) STEAM=1 ;;
    --exe) EXE=1 ;;
    --no-dll) NO_DLL=1 ;;
    --selftest) SELFTEST=1 ;;
    --skip) SKIP=$2; shift ;;
    --ini) INI=$2; shift ;;
    --quit) QUIT=1 ;;
    --probe) PROBE=1 ;;
    --keep) KEEP=1 ;;
    --scene) SCENE=$2; shift ;;
    --set) SET="${SET:+$SET|}$2"; shift ;;
    *) echo "deck.sh: unknown option $1" >&2; exit 2 ;;
  esac
  shift
done
HOST_=${RECONTRACTS_DECK_HOST:?set RECONTRACTS_DECK_HOST to the Steam Deck (user@host, key login)}
G=Games/HitmanContracts  # (relative to the Deck user's home; where our files go)
A=$G; PFX=Games/HitmanContracts-pfx; EXE_=HitmanContracts.exe; PROC=HitmanContracts; OVERRIDES=WINEDLLOVERRIDES=dinput8=n,b
if [ -n "$EXE" ]; then
  G=Games/ReContracts; A=$G/Assets; PFX=Games/ReContracts-pfx; EXE_=ReContracts.exe; PROC=ReContracts.exe; OVERRIDES=
  [ -z "$STEAM" ] || { echo "deck.sh: --exe starts directly (no Steam shortcut for it)" >&2; exit 2; }
fi
OUT="${RECONTRACTS_OUT:-$ROOT/test-output/deck}"
ssh_() { ssh -o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=15 -o ServerAliveCountMax=4 "$HOST_" "$@"; }
scp_() { scp -q -o BatchMode=yes -o ConnectTimeout=15 "$@"; }

mkdir -p "$OUT" && rm -f "$OUT/ReContracts.log" "$OUT/shot.png" "$OUT/error.log" "$OUT/proton.log" "$OUT/ReContracts.hooks"
scp_ "$ROOT/tools/deck/steamjs.py" "$HOST_:/tmp/rc-steamjs.py"
# (--exe, once: the game copied without our files, the script fixtures beside the exe)
[ -z "$EXE" ] || ssh_ "[ -e $A/HitmanContracts.exe ] || { mkdir -p $G $PFX &&
  rsync -a --exclude dinput8.dll --exclude 'ReContracts.*' --exclude ppo --exclude error.log Games/HitmanContracts/ $A/ &&
  rsync -a Games/HitmanContracts/ppo/ $G/ppo/ && echo 'exe mode: Assets copied'; }"
if [ -n "$EXE" ]; then scp_ "$ROOT/build/ReContracts.exe" "$HOST_:$G/ReContracts.exe"
elif [ -z "$NO_DLL" ]; then scp_ "${RECONTRACTS_DLL:-$ROOT/build/dinput8.dll}" "$HOST_:$G/dinput8.dll"; fi
[ -z "$SKIP" ] || scp_ "$SKIP" "$HOST_:$G/ReContracts.skiptests"
[ -z "$INI" ] || scp_ "$INI" "$HOST_:$G/ReContracts.ini"
AUDIO=; if [ -n "$SELFTEST" ] || { [ -n "$INI" ] && grep -qi '^Audio=OpenAL' "$INI"; }; then AUDIO=1; fi
[ -z "$AUDIO" ] || scp_ "$ROOT/build/dsoal.dll" "$ROOT/build/dsoal-aldrv.dll" "$HOST_:$G/"

ssh_ 'cat > /tmp/rc-deck-run.sh && exec bash /tmp/rc-deck-run.sh' <<EOF
export XDG_RUNTIME_DIR=/run/user/\$(id -u)
G=\$HOME/$G; A=\$HOME/$A; S=\$HOME/.local/share/Steam/steamapps/common
steamjs() { python3 -I /tmp/rc-steamjs.py "\$1"; }
# Steam's screensaver comes up after minutes without physical input - also over a running game (which then loses the
# foreground and its DirectInput devices). Steam takes a change of gamescope's input counter as input.
awake() {
  n=\$(DISPLAY=:0 xprop -root GAMESCOPE_INPUT_COUNTER | sed 's/.*= //')
  DISPLAY=:0 xprop -root -f GAMESCOPE_INPUT_COUNTER 32c -set GAMESCOPE_INPUT_COUNTER \$((n + 1))
}
# The shortcut's app id from shortcuts.vdf (binary VDF: the appid field directly before appname) and its game id.
read APPID GAMEID <<< "\$(python3 -I -c '
import glob, os, struct
for f in glob.glob(os.path.expanduser("~/.local/share/Steam/userdata/*/config/shortcuts.vdf")):
    d = open(f, "rb").read(); i = d.find(b"\x01appname\x00Hitman: Contracts (ReContracts)\x00")
    if i > 10 and d[i - 11:i - 4] == b"\x02appid\x00":
        a = struct.unpack("<I", d[i - 4:i])[0]; print(a, a << 32 | 0x02000000); break')"
stop_game() {
  systemctl --user stop recontracts-game 2>/dev/null || true
  [ -n "\$APPID" ] && pgrep -f "[r]eaper SteamLaunch AppId=\$APPID " > /dev/null && steamjs "SteamClient.Apps.TerminateApp('\$GAMEID', false)" > /dev/null
  for i in \$(seq 1 15); do pgrep -x "HitmanContracts|ReContracts.exe" > /dev/null || return 0; sleep 1; done
  pkill -KILL -x "HitmanContracts|ReContracts.exe"; echo "game: killed (did not stop)"
}
other=\$(pgrep -af "[r]eaper SteamLaunch AppId=" | grep -v "AppId=\$APPID " | head -1)
if [ -n "\$other" ]; then echo "deck.sh: another game is running - not touching it: \$other"; exit 3; fi
stop_game
cd "\$G"
rm -f ReContracts.log ReContracts-dsoal.log ReContracts-openal.log ReContracts.quit ReContracts.probe ReContracts.hooks \$A/error.log /tmp/rc-shot.png
# (a shortcut to ReContractsSettings.exe, the start window: the marker plays at once)
$([ -n "$STEAM" ] && echo 'touch ReContracts.autoplay' || echo 'rm -f ReContracts.autoplay')
$([ -n "$AUDIO" ] || echo 'rm -f dsoal.dll dsoal-aldrv.dll')
$([ -n "$NO_DLL" ] && echo 'rm -f dinput8.dll')
$([ -n "$SELFTEST" ] && echo 'touch ReContracts.selftest' || echo 'rm -f ReContracts.selftest')
$([ -n "$SKIP" ] || echo 'rm -f ReContracts.skiptests')
$([ -n "$INI" ] || echo 'rm -f ReContracts.ini')
$([ -n "$QUIT" ] && echo 'touch ReContracts.quit')
$([ -n "$PROBE" ] && echo 'touch ReContracts.probe')
# (the scene line keeps the file's CRLF)
SCENE='$SCENE' SET='$SET' awk 'BEGIN { s = ENVIRON["SCENE"]; n = split(ENVIRON["SET"], l, "|"); for (i = 1; i <= n; i++) { k[i] = l[i]; sub(/ .*/, "", k[i]) } } /^DefaultScene=/ { print "DefaultScene=" s "\r"; next } { for (i = 1; i <= n; i++) if (index(\$0, k[i] " ") == 1) next; print } END { for (i = 1; i <= n; i++) print l[i] "\r" }' \
  "\$A/HitmanContracts.ini.orig" > "\$A/HitmanContracts.ini"
start=\$(date +%s)
awake; sleep 1
if [ -n "$STEAM" ]; then
  [ -n "\$APPID" ] || { echo "deck.sh: no Steam shortcut 'Hitman: Contracts (ReContracts)' (docs/MODERN.md)"; exit 1; }
  steamjs "SteamClient.URL.ExecuteSteamURL('steam://rungameid/\$GAMEID')" > /dev/null
else
  # As Steam starts it: the gamescope session's environment, the game's Xwayland, the runtime container.
  focus=\$(DISPLAY=:0 xprop -root GAMESCOPE_FOCUSED_APP | sed 's/.*= //')
  systemd-run --user --quiet --unit=recontracts-game --collect -p TimeoutStopSec=15 --working-directory="\$G" \
    -p EnvironmentFile=\$XDG_RUNTIME_DIR/gamescope-environment \
    env DISPLAY=:1 STEAM_COMPAT_DATA_PATH=\$HOME/$PFX \
    STEAM_COMPAT_CLIENT_INSTALL_PATH=\$HOME/.local/share/Steam PROTON_DXVK_D3D8=1 $OVERRIDES SteamDeck=1 \
    $RECONTRACTS_DECK_ENV \
    "\$S/SteamLinuxRuntime_sniper/_v2-entry-point" --verb=waitforexitandrun -- \
    "\$S/Proton 10.0/proton" waitforexitandrun "\$G/$EXE_"
fi
# Until the game ends (with --quit after the late self-tests) or the time is up; it needs a few seconds to appear.
seen=
for t in \$(seq 1 $SECONDS_); do
  if pgrep -x $PROC > /dev/null; then seen=1; elif [ -n "\$seen" ]; then break; fi
  [ \$((t % 10)) -ne 0 ] || awake
  # (direct start: tag the game's windows with the focused app id - then gamescope shows them)
  [ -n "$STEAM" ] || for w in \$(DISPLAY=:1 xdotool search --onlyvisible --class steam_proton 2>/dev/null); do
    DISPLAY=:1 xprop -id \$w STEAM_GAME | grep -q = || DISPLAY=:1 xprop -id \$w -f STEAM_GAME 32c -set STEAM_GAME \$focus
  done
  sleep 1
done
pid=\$(pgrep -x $PROC | head -1)
if [ -n "\$pid" ]; then
  echo "game: running \$(ps -o etime=,time=,rss= -p \$pid | awk '{print "for " \$1 ", cpu " \$2 ", rss " int(\$3/1024) "MB"}')"
  fw=\$(DISPLAY=:0 xprop -root GAMESCOPE_FOCUSED_WINDOW | sed 's/.*= //')
  DISPLAY=:1 xdotool search --class '^steam_(proton|app_[0-9]+)\$' 2>/dev/null | grep -qx "\$fw" ||
    echo "game: NOT in front (gamescope shows window \$fw, app \$(DISPLAY=:0 xprop -root GAMESCOPE_FOCUSED_APP | sed 's/.*= //')) - the screenshot is not the game"
  gamescopectl screenshot /tmp/rc-shot.png > /dev/null 2>&1
  for i in \$(seq 1 10); do [ -s /tmp/rc-shot.png ] && break; sleep 0.5; done
  $([ -n "$KEEP" ] && echo 'echo "game: kept running"' || echo 'stop_game')
else
  echo "game: NOT running\$([ -n "\$seen" ] || echo ' (never started)')"
fi
[ -n "$STEAM" ] || journalctl --user -q -o cat --since=@\$start _SYSTEMD_USER_UNIT=recontracts-game.service > /tmp/rc-proton.log 2>&1
rm -f "\$G/ReContracts.autoplay"
true
EOF
scp_ "$HOST_:$G/ReContracts.log" "$OUT/ReContracts.log" 2>/dev/null && { echo "--- ReContracts.log"; cat "$OUT/ReContracts.log"; } || echo "--- no ReContracts.log"
scp_ "$HOST_:/tmp/rc-shot.png" "$OUT/shot.png" 2>/dev/null && echo "screenshot: $OUT/shot.png" || echo "no screenshot"
scp_ "$HOST_:$G/error.log" "$OUT/error.log" 2>/dev/null && echo "game error.log: $OUT/error.log" || true
[ -n "$STEAM" ] || scp_ "$HOST_:/tmp/rc-proton.log" "$OUT/proton.log" 2>/dev/null || true
scp_ "$HOST_:$G/ReContracts.hooks" "$OUT/ReContracts.hooks" 2>/dev/null || true
for f in ReContracts-dsoal.log ReContracts-openal.log; do  # (AudioLog=1)
  rm -f "$OUT/$f"; scp_ "$HOST_:$G/$f" "$OUT/$f" 2>/dev/null && echo "audio log: $OUT/$f" || true
done
