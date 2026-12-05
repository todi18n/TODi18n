#!/bin/sh
cd ~/tod-work/menu
ffmpeg -loglevel error -y -f x11grab -framerate 10 -video_size 1024x768 -i :7 -vf crop=640:480:0:0 -c:v libx264 -preset ultrafast -crf 26 -pix_fmt yuv420p idle.mp4 < /dev/null &
FF=$!
~/projects/hotd2-re/tools/pi/local/launch_original.sh
sleep 240
kill -INT $FF; wait $FF
echo done > idle.done
