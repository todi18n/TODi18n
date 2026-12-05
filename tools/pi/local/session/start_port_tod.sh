#!/bin/bash
# Port (this worktree's build) on its own Xephyr ($SD_PORT). Usage: start_port.sh [extra play args]  (default: --tutorial 1)
. "$(dirname "$0")/env.sh"
n=${SD_PORT#:}
xs="-screen 1024x768"; [ -n "$XEPHYR_FS" ] && xs=-fullscreen   # fullscreen: Xephyr takes the monitor size
[ -x "$SB/src/port/tod" ] || { echo "build first: cmake --build $SB --target play -j20"; exit 1; }
[ -e /tmp/.X11-unix/X$n ] || { tagged setsid nohup Xephyr $SD_PORT -title "$S port $SD_PORT" $xs -glamor > "$SW/xephyr-port.log" 2>&1 < /dev/null &
  for i in $(seq 20); do [ -e /tmp/.X11-unix/X$n ] && break; sleep 0.5; done; }
cd "$SW"; rm -f "$HOTD2_CTL"
fsw=(); [ -n "$XEPHYR_FS" ] && fsw=(--width "$(xrandr | awk '/ primary /{split($4,a,/[x+]/);print a[1]}')" --height "$(xrandr | awk '/ primary /{split($4,a,/[x+]/);print a[2]}')")
args=("$@"); [ ${#args[@]} -eq 0 ] && args=(--tutorial 1)
DISPLAY=$SD_PORT tagged setsid nohup "$SB/src/port/tod" game --renderer gles2 --width 640 --height 480 --typing --tod-front \
  --typing-reference ${TOD_BANK:-$HOME/tod-work/bank-ext/tut.bank} "${fsw[@]}" "${args[@]}" > "$SW/play.log" 2>&1 < /dev/null &
for i in $(seq 60); do [ -S "$HOTD2_CTL" ] && break; sleep 1; done
# SDL ignores keys without focus on a bare Xephyr
$PY -I "$HOME/tod-work/scan/focus.py" $SD_PORT 2>/dev/null
echo "port up on $SD_PORT, ctl socket $HOTD2_CTL (python3 -I $SR/tools/pi/ctl.py --sock $HOTD2_CTL state|shot FILE|...)"
