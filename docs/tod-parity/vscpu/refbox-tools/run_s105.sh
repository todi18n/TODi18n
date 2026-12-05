#!/bin/bash
# usage: run.sh OPP RUN   (OPP 1-based)
O=$1; N=$2; R=$HOME/s105-run; D=$((700+O*10+N)); S=$R/ctl${O}_$N.sock
cp $R/save$O.bin.typing.unlocks $R/s${O}_$N.bin.typing.unlocks
Xephyr :$D -screen 1024x768 >/dev/null 2>&1 &
sleep 2
cd $HOME/projects/hotd2-re-s105
DISPLAY=:$D HOTD2_CTL=$S HOTD2_VSCPU_TRACE=1 $HOME/build/hotd2-s105/src/port/tod $HOME/dl/hotd2re-1.9-data/hotd2re/game --renderer gles2 --typing --vscpu $O --save $R/s${O}_$N.bin > $R/port${O}_$N.log 2>&1 &
sleep 15
python3 tools/pi/ctl.py --sock $S press enter
python3 tools/pi/ctl.py --sock $S autotype --cps 25 --seconds 600 --stop-when "s['mode']==4" > $R/ctl${O}_$N.out 2>&1
kill %1
echo done $O $N >> $R/done
