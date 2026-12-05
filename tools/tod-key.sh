#!/bin/sh
# Press one key on a nested Xephyr display for the original TOD (default :7).
# The original game ignores xdotool's default short key press; it needs ~0.25 s hold.
# usage: tod-key.sh KEYSYM [shift]   (env TOD_DISPLAY=:7, TOD_CROP=out.png)
# Saves a crop of the prompt area (lesson key card) to $TOD_CROP (default /tmp/crop.png).
export DISPLAY="${TOD_DISPLAY:-:7}"
if [ "$2" = shift ]; then xdotool keydown Shift_L; sleep 0.1; fi
xdotool keydown "$1"; sleep 0.25; xdotool keyup "$1"
if [ "$2" = shift ]; then xdotool keyup Shift_L; fi
sleep 1.3
import -window root -crop 420x130+160+80 +repage "${TOD_CROP:-/tmp/crop.png}"
