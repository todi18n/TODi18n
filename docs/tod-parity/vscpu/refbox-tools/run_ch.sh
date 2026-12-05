#!/bin/bash
# usage: run_ch.sh OPP CH RUN  (port on refbox GPU, idle human = autotype at 0.01 cps)
O=$1; C=$2; N=$3; R=$HOME/s107-port; S=$R/ctl${O}_c${C}_$N.sock
cp $R/save4.bin.typing.unlocks $R/s${O}_c${C}_$N.bin.typing.unlocks
cd $R/repo
SDL_VIDEO_DRIVER=offscreen HOTD2_CTL=$S HOTD2_VSCPU_TRACE=1 ./play $R/data/game --renderer gles2 --typing --vscpu $O --arcade $C --save $R/s${O}_c${C}_$N.bin > $R/port${O}_c${C}_$N.log 2>&1 &
PP=$!
sleep 15
python3 tools/pi/ctl.py --sock $S press enter
python3 tools/pi/ctl.py --sock $S autotype --cps 0.01 --seconds 900 --stop-when "s[\"mode\"]==4" > $R/ctl${O}_c${C}_$N.out 2>&1
kill $PP
echo done $O $C $N >> $R/done
