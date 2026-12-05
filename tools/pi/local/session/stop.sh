#!/bin/bash
# Stop ONLY what this session started: processes whose environ carries TOD_SESSION=$S. No pkill by name, no wineserver -k.
. "$(dirname "$0")/env.sh"
pids=$(mypids)
[ -z "$pids" ] && { echo "nothing of session $S running"; exit 0; }
for p in $pids; do echo "TERM $p $(tr '\0' ' ' < /proc/$p/cmdline | cut -c1-90)"; done
kill -TERM $pids 2>/dev/null; sleep 3
left=$(mypids); [ -n "$left" ] && kill -KILL $left 2>/dev/null
rm -f "$HOTD2_CTL"
