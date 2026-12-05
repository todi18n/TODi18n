#!/bin/bash
# Show our pids, and the pids of other sessions' TOD-looking processes for contrast (read-only).
. "$(dirname "$0")/env.sh"
echo "== session $S"; for p in $(mypids); do echo "$p $(tr '\0' ' ' < /proc/$p/cmdline | cut -c1-100)"; done
echo "== others (never touch)"; ps -eo pid,args | grep -E 'Xephyr|/play |Todus|wineserver' | grep -v grep | while read p a; do
  case " $(mypids | tr '\n' ' ') " in *" $p "*) ;; *) echo "$p $a" | cut -c1-120;; esac; done
