#!/bin/bash
# Original TOD on this session's own Xephyr ($SD_ORIG) with a PRIVATE wine prefix + install copy (own wineserver).
# Never runs `wineserver -k` or touches ~/tod-work/prefix, so other sessions' games are unaffected.
. "$(dirname "$0")/env.sh"
export PATH=$WINE_BIN:$PATH
n=${SD_ORIG#:}
WSW=${SW//\//\\}   # $SW with backslashes, for the Windows side
[ -e /tmp/.X11-unix/X$n ] && { echo "display $SD_ORIG already exists -- is it ours? (tools/pi/local/session/status.sh)"; exit 1; }
if [ ! -d "$SW/wprefix" ]; then cp -a ~/tod-work/prefix "$SW/wprefix"; fi
if [ ! -d "$SW/winstall" ]; then cp -a ~/tod-work/install "$SW/winstall"; fi
tagged setsid nohup Xephyr $SD_ORIG -title "$S original $SD_ORIG" -screen 1024x768 -glamor > "$SW/xephyr-orig.log" 2>&1 < /dev/null &
for i in $(seq 20); do [ -e /tmp/.X11-unix/X$n ] && break; sleep 0.5; done
cd "$SW/winstall"
DISPLAY=$SD_ORIG tagged setsid nohup wine explorer /desktop=TOD,1024x768 cmd /c "cd /d Z:${WSW}\\winstall && Todus.exe" > "$SW/orig.log" 2>&1 < /dev/null &
cd "$SW"
$PY -I "$SR/tools/pi/local/dismiss_dialog.py" $SD_ORIG || exit 1
sleep 2
echo "original up on $SD_ORIG (drive with: $PY -I $SR/tools/pi/local/session/key.py $SD_ORIG Return Down ...)"
