#!/bin/bash
# Port (this worktree's build) on its own Xephyr ($SD_PORT). Usage: start_port.sh [extra play args]  (default: --tutorial 1)
. "$(dirname "$0")/env.sh"
n=${SD_PORT#:}
PLAY="$SB/src/port/play"; [ -x "$PLAY" ] || PLAY="$SB/src/port/tod"   # the program is called tod now
[ -x "$PLAY" ] || { echo "build first: cmake --build $SB --target tod -j20"; exit 1; }
[ -e /tmp/.X11-unix/X$n ] || { tagged setsid nohup Xephyr $SD_PORT -title "$S port $SD_PORT" -screen 1024x768 -glamor > "$SW/xephyr-port.log" 2>&1 < /dev/null &
  for i in $(seq 20); do [ -e /tmp/.X11-unix/X$n ] && break; sleep 0.5; done; }
mkdir -p "$SW"; ln -sfn "$SR/scenes" "$SW/scenes"; ln -sfn "$SR/lang" "$SW/lang"; ln -sfn "$SR/game" "$SW/game"   # the game reads scenes/ and lang/ from its working directory
cd "$SW"; rm -f "$TOD_CTL"
args=("$@"); [ ${#args[@]} -eq 0 ] && args=(--tutorial 1)
DISPLAY=$SD_PORT tagged setsid nohup "$PLAY" game --renderer gles2 --width 640 --height 480 --typing --tod-front \
  --typing-reference ${TOD_BANK:-$SR/game/typing_reference.bank} "${args[@]}" > "$SW/play.log" 2>&1 < /dev/null &
for i in $(seq 60); do [ -S "$TOD_CTL" ] && break; sleep 1; done
# SDL ignores keys without focus on a bare Xephyr
$PY -I "$HOME/tod-work/scan/focus.py" $SD_PORT 2>/dev/null
echo "port up on $SD_PORT, ctl socket $TOD_CTL (python3 -I $SR/tools/pi/ctl.py --sock $TOD_CTL state|shot FILE|...)"
