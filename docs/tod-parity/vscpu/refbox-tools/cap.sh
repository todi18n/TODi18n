#!/bin/sh
export DISPLAY=:0
cd $HOME/tod-work
./key.sh Return sleep=4 Return sleep=1 >/dev/null 2>&1
w=$(xdotool search --name "^TOD - " | head -1)
mkdir -p /tmp/wshots; find /tmp/wshots -name "*.png" -delete
last=""; n=0; t0=$(date +%s)
while [ $(( $(date +%s) - t0 )) -lt ${1:-150} ]; do
  import -window $w /tmp/cur.png 2>/dev/null
  h=$(md5sum /tmp/cur.png | cut -c1-8)
  if [ "$h" != "$last" ]; then n=$((n+1)); cp /tmp/cur.png /tmp/wshots/c$(printf %03d $n)_$(( $(date +%s) - t0 )).png; last=$h; fi
  sleep 1.5
done
ls /tmp/wshots | wc -l
