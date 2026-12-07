#!/bin/sh
# Deploys build/dinput8.dll (or RECONTRACTS_DLL) to the Windows test PC, runs the game for N seconds (default 25) in the
# logged-on desktop session, then fetches ReContracts.log and a screenshot into test-output/ and stops the game.
# Usage: tools/wintest.sh [seconds] [--no-dll] [--quit] [--probe] [--ini FILE] [--args "ARGS"] [--scene <DefaultScene, default C01-1\C01-1_MAIN.gms>]
#   --ini FILE: FILE as ReContracts.ini (modern paths, e.g. Renderer=Vulkan); without it the file is removed.
#   --window: the game windowed (HitmanContracts.ini "Window"): same place on the desktop for every renderer.
#   --set 'KEY VALUE': that line in HitmanContracts.ini instead of the original's KEY line (or added), e.g. GammaValue;
#     repeatable.
#   --quit: the DLL closes the game window after the late self-tests (tests shutting down; "process exit" in the log).
#   AllLevels\Logos.gms (the original start) unloads a scene on its way to the main menu.
#   --probe: the DLL installs the entry probes (src/engine/probes, tools/probegen.py): "probe ..." lines in the log.
#   --exe: ReContracts.exe instead of the DLL: build/ReContracts.exe to C:\ReContracts\ReContracts with the game in
#     Assets\ there (copied once from C:\ReContracts\Hitman-Contracts, which the DLL mode keeps using); the ReContracts.*
#     files and ppo\ lie beside ReContracts.exe, HitmanContracts.ini in Assets\. Started with ReContracts\ as its
#     working directory (the exe changes to Assets\ itself).
# The test devices are shared by every checkout / worktree: ondevice.sh waits for a free one and holds it (nested
# calls hold it already).
if [ -z "$RECONTRACTS_DEVICE_LOCK" ]; then exec "$(cd "$(dirname "$0")" && pwd)/ondevice.sh" "$(cd "$(dirname "$0")" && pwd)/wintest.sh" "$@"; fi
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SECONDS_=${1:-25}
NO_DLL=; EXE=; QUIT=; PROBE=; INI=; WINDOW=; SET=')'; SETKEYS=; SETLINES=; SCENE='C01-1\C01-1_MAIN.gms'; ARGS=''
shift 2>/dev/null || true
while [ $# -gt 0 ]; do
  case "$1" in
    --no-dll) NO_DLL=1 ;;
    --exe) EXE=1 ;;
    --quit) QUIT=1 ;;
    --probe) PROBE=1 ;;
    --ini) INI=$2; shift ;;
    --args) ARGS=$2; shift ;;
    --window) WINDOW=" + 'Window'" ;;
    --set) SETKEYS="${SETKEYS:+$SETKEYS|}${2%% *}"; SETLINES="${SETLINES:+$SETLINES, }'$2'"; shift ;;
    --scene) SCENE=$2; shift ;;
  esac
  shift
done
# (every --set: its key's original line dropped, the given line added)
[ -z "$SETKEYS" ] || SET="| Where-Object { \$_ -notmatch '^($SETKEYS)[ =]' }) + @($SETLINES)"
USER_=${RECONTRACTS_WIN_USER:?set RECONTRACTS_WIN_USER to the account on the Windows test PC}
HOST_=${RECONTRACTS_WIN_HOST:?set RECONTRACTS_WIN_HOST to the Windows test PC}
GAME=C:/ReContracts/Hitman-Contracts  # (where our files go: the DLL's folder, or ReContracts.exe's)
PROC=HitmanContracts; ASSETS='$dir'
[ -z "$EXE" ] || { GAME=C:/ReContracts/ReContracts; PROC=ReContracts; ASSETS='$dir\Assets'; }
OUT="${RECONTRACTS_OUT:-$ROOT/test-output}"  # (another directory for runs in parallel on two devices)
scp_() { scp -q -o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=15 -o ServerAliveCountMax=4 -o "User=\"$USER_\"" "$@"; }

mkdir -p "$OUT" && rm -f "$OUT/ReContracts.log" "$OUT/shot.png"
scp_ "$ROOT/tools/win/shot.ps1" "$HOST_:C:/ReContracts/tools/shot.ps1"
scp_ "$ROOT/tools/win/focus.ps1" "$HOST_:C:/ReContracts/tools/focus.ps1"
# (--exe, once: the game copied from the DLL mode's folder without our files, the script fixtures beside the exe;
# a script of its own; win.sh sends a script too long for cmd.exe's command line as a file)
[ -z "$EXE" ] || "$ROOT/tools/win.sh" <<'EOF'
$dir = "C:\ReContracts\ReContracts"
if (-not (Test-Path "$dir\Assets\HitmanContracts.exe")) {
  New-Item -ItemType Directory -Force $dir | Out-Null
  robocopy C:\ReContracts\Hitman-Contracts "$dir\Assets" /E /NFL /NDL /NJH /NJS /NP /XD ppo /XF dinput8.dll ReContracts.* error.log *.obs | Out-Null
  robocopy C:\ReContracts\Hitman-Contracts\ppo "$dir\ppo" /E /NFL /NDL /NJH /NJS /NP | Out-Null
  New-Item -ItemType File -Force "$dir\ReContracts.selftest" | Out-Null
  "exe mode: Assets copied"
}
EOF
if [ -n "$EXE" ]; then scp_ "$ROOT/build/ReContracts.exe" "$HOST_:$GAME/ReContracts.exe"; DLL=''
elif [ -n "$NO_DLL" ]; then DLL='Remove-Item "$dir\dinput8.dll" -EA 0'
else scp_ "${RECONTRACTS_DLL:-$ROOT/build/dinput8.dll}" "$HOST_:$GAME/dinput8.dll"; DLL=''; fi
# (Audio=OpenAL's DSOAL and OpenAL Soft: inert unless ReContracts.ini asks for them)
if [ -f "$ROOT/build/dsoal.dll" ]; then scp_ "$ROOT/build/dsoal.dll" "$ROOT/build/dsoal-aldrv.dll" "$HOST_:$GAME/"; fi
if [ -n "$INI" ]; then scp_ "$INI" "$HOST_:$GAME/ReContracts.ini"; INI_='';
else INI_='Remove-Item "$dir\ReContracts.ini" -EA 0'; fi

"$ROOT/tools/win.sh" <<EOF
\$dir = "$(echo "$GAME" | tr / '\\')"
\$assets = "$ASSETS"
Stop-Process -Name HitmanContracts, ReContracts -Force -EA 0
$DLL
$INI_
Remove-Item "\$dir\\ReContracts*.log", "C:\\ReContracts\\shot.png", "\$dir\\ReContracts.quit", "\$dir\\ReContracts.probe", "\$dir\\ReContracts.crashed" -EA 0  # (a crash marker would start this run in safe mode)
$([ -n "$QUIT" ] && echo 'New-Item -ItemType File -Force "$dir\ReContracts.quit" | Out-Null')
$([ -n "$PROBE" ] && echo 'New-Item -ItemType File -Force "$dir\ReContracts.probe" | Out-Null')
(((Get-Content "\$assets\\HitmanContracts.ini.orig") -replace '^DefaultScene=.*', 'DefaultScene=$SCENE')$SET$WINDOW | Set-Content "\$assets\\HitmanContracts.ini"
\$p = New-ScheduledTaskPrincipal -UserId \$env:USERNAME -LogonType Interactive -RunLevel Limited
\$s = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries  # (the handheld may be unplugged)
\$game = New-ScheduledTaskAction -Execute "\$dir\\$PROC.exe" -WorkingDirectory \$dir$([ -n "$ARGS" ] && printf ' -Argument "%s"' "$ARGS")
Register-ScheduledTask -TaskName ReContractsGame -Action \$game -Principal \$p -Settings \$s -Force | Out-Null
\$shot = New-ScheduledTaskAction -Execute "conhost.exe" -Argument "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\\ReContracts\\tools\\shot.ps1 C:\\ReContracts\\shot.png"
Register-ScheduledTask -TaskName ReContractsShot -Action \$shot -Principal \$p -Settings \$s -Force | Out-Null
\$focus = New-ScheduledTaskAction -Execute "conhost.exe" -Argument "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\\ReContracts\\tools\\focus.ps1 $PROC"
Register-ScheduledTask -TaskName ReContractsFocus -Action \$focus -Principal \$p -Settings \$s -Force | Out-Null
\$started = Get-Date
Start-ScheduledTask -TaskName ReContractsGame
Start-ScheduledTask -TaskName ReContractsFocus  # (the game's window to the front for its first minute)
Start-Sleep 10  # (then until the game ends - with --quit after the late self-tests - or the time is up)
for (\$t = 10; \$t -lt $SECONDS_ -and (Get-Process $PROC -EA 0); \$t++) { Start-Sleep 1 }
\$g = Get-Process $PROC -EA 0
if (\$g) {
  "game: running, responding=" + \$g.Responding + ", cpu=" + [int]\$g.CPU + "s, ws=" + [int](\$g.WorkingSet64/1MB) + "MB"
  Start-ScheduledTask -TaskName ReContractsShot
  for (\$i = 0; \$i -lt 20 -and -not (Test-Path "C:\\ReContracts\\shot.png"); \$i++) { Start-Sleep -Milliseconds 500 }
  Stop-Process -Name $PROC -Force -EA 0  # (it may just have quit itself)
} else {
  "game: NOT running"
  Get-WinEvent -FilterHashtable @{LogName="Application"; StartTime=(Get-Date).AddSeconds(-$SECONDS_ - 10)} -EA 0 |
    Where-Object { \$_.Message -match "$PROC" } | Select-Object -First 2 TimeCreated, Id, Message | Format-List | Out-String
  # WER LocalDumps is configured for HitmanContracts.exe to write full dumps here.
  Get-ChildItem "C:\\ReContracts\\dumps\\*.dmp" -EA 0 | Where-Object { \$_.LastWriteTime -gt \$started } |
    Select-Object -First 1 | ForEach-Object { "crash dump: " + \$_.FullName }
}
EOF
scp_ "$HOST_:$GAME/ReContracts.log" "$OUT/ReContracts.log" 2>/dev/null && { echo "--- ReContracts.log"; cat "$OUT/ReContracts.log"; } || echo "--- no ReContracts.log"
scp_ "$HOST_:C:/ReContracts/shot.png" "$OUT/shot.png" 2>/dev/null && echo "screenshot: $OUT/shot.png" || echo "no screenshot"
scp_ "$HOST_:$GAME/ReContracts.hooks" "$OUT/ReContracts.hooks" 2>/dev/null || true
