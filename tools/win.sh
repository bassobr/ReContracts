#!/bin/sh
# Runs the PowerShell script on stdin on the Windows test PC (RECONTRACTS_WIN_HOST, account RECONTRACTS_WIN_USER).
USER_=${RECONTRACTS_WIN_USER:?set RECONTRACTS_WIN_USER to the account on the Windows test PC}
HOST_=${RECONTRACTS_WIN_HOST:?set RECONTRACTS_WIN_HOST to the Windows test PC}
SSH_OPTS="-o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=15 -o ServerAliveCountMax=4"
script=$( (printf '$ProgressPreference="SilentlyContinue"\n'; cat) )
# Encoded so cmd.exe (the remote default shell) cannot split or reinterpret the script.
enc=$(printf '%s\n' "$script" | iconv -f UTF-8 -t UTF-16LE | base64 | tr -d '\n')
if [ ${#enc} -lt 7800 ]; then
  # shellcheck disable=SC2086
  exec ssh $SSH_OPTS -l "$USER_" "$HOST_" "powershell -NoProfile -NonInteractive -EncodedCommand $enc"
fi
# Longer than cmd.exe's command line (8191 characters) takes: the script as a file on the device, run from there.
# (UTF-8 with a byte order mark, so Windows PowerShell 5 reads non-ASCII text right.)
tmp=$(mktemp "${TMPDIR:-/tmp}/recontracts-win.XXXXXX") || exit 1
trap 'rm -f "$tmp"' EXIT
{ printf '\357\273\277'; printf '%s\n' "$script"; } > "$tmp"
# shellcheck disable=SC2086
ssh -n $SSH_OPTS -l "$USER_" "$HOST_" "if not exist C:\\ReContracts\\tools mkdir C:\\ReContracts\\tools" > /dev/null &&
  scp -q $SSH_OPTS -o "User=\"$USER_\"" "$tmp" "$HOST_:C:/ReContracts/tools/run.ps1" &&
  ssh -n $SSH_OPTS -l "$USER_" "$HOST_" "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File C:\\ReContracts\\tools\\run.ps1"
