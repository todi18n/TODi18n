#!/bin/bash
# usage: run.sh OPP RUN   (port on refbox, Xvfb)
O=$1; N=$2; R=$HOME/s107-port; D=$((680+O*10+N)); S=$R/ctl${O}_$N.sock
cp $R/save$O.bin.typing.unlocks $R/s${O}_$N.bin.typing.unlocks
sleep 2
cd $R/repo
SDL_VIDEO_DRIVER=offscreen HOTD2_CTL=$S HOTD2_VSCPU_TRACE=1 ./play $R/data/game --renderer gles2 --typing --vscpu $O --arcade 1 --save $R/s${O}_$N.bin > $R/port${O}_$N.log 2>&1 &
PP=$!
sleep 15
python3 tools/pi/ctl.py --sock $S press enter
python3 tools/pi/ctl.py --sock $S autotype --cps 25 --seconds 600 --stop-when "s[\"mode\"]==4" > $R/ctl${O}_$N.out 2>&1
kill $PP
echo done $O $N >> $R/done
