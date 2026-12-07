#!/bin/sh
# ondevice.sh COMMAND...: runs COMMAND holding a test device - the first free one of RECONTRACTS_WIN_HOSTS (a list), or
# exactly RECONTRACTS_WIN_HOST when that is set; waits while all are busy. COMMAND gets RECONTRACTS_WIN_HOST (wintest.sh
# / win.sh use it) and RECONTRACTS_DEVICE_LOCK (nested calls hold the lock): one run per device across all checkouts.
lock_of() { echo "$HOME/.recontracts-device-$1.lock"; }
HOSTS=${RECONTRACTS_WIN_HOST:-${RECONTRACTS_WIN_HOSTS:?set RECONTRACTS_WIN_HOST (or RECONTRACTS_WIN_HOSTS) to the Windows test PC}}
while :; do
  for host in $HOSTS; do
    lock=$(lock_of "$host")
    RECONTRACTS_WIN_HOST=$host RECONTRACTS_DEVICE_LOCK=$lock /usr/bin/lockf -s -k -t 0 "$lock" "$@"
    rc=$?
    [ $rc -ne 75 ] && exit $rc  # (75: lockf found the device busy)
  done
  sleep 5
done
