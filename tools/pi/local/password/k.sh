#!/bin/sh
# k.sh KEY... : press keys on :297 with 0.25s hold; "S-x" = with Shift
for k in "$@"; do
  case $k in S-*) k=${k#S-}; DISPLAY=:297 xdotool keydown Shift_L; sleep 0.1; DISPLAY=:297 xdotool keydown $k; sleep 0.25; DISPLAY=:297 xdotool keyup $k; DISPLAY=:297 xdotool keyup Shift_L;;
  *) DISPLAY=:297 xdotool keydown $k; sleep 0.25; DISPLAY=:297 xdotool keyup $k;; esac
  sleep 0.35
done
