#!/bin/sh
cd ~/tod-work/menu
K="$HOME/tod-work/xvenv/bin/python -I $HOME/projects/hotd2-re/tools/pi/xkeys.py :7"
ffmpeg -loglevel error -y -f x11grab -framerate 15 -video_size 1024x768 -i :7 -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p rec4.mp4 < /dev/null &
FF=$!
T0=$(date +%s.%N)
log() { echo "$(echo "$(date +%s.%N) - $T0" | bc) $*" >> keys.log; }
: > keys.log
~/projects/hotd2-re/tools/pi/local/launch_original.sh; log dialog-done
sleep 11.5; log intro-5s-press; $K Return
sleep 25; log press-return-from-attract-maybe; $K Return
sleep 1.5; log press-return-title; $K Return
sleep 4; log menu
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14; do $K Down; log down$i; sleep 1.2; done
sleep 2; log end
kill -INT $FF; wait $FF
