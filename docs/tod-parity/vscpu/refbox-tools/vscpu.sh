#!/bin/sh
# restart the original and enter VS CPU mode chapter 1 (password BBCDTBC)
export DISPLAY=:0
cd $HOME/tod-work
./restart.sh
./key.sh Return sleep=4 Up sleep=2 Up sleep=2 Return sleep=3
w=$(xdotool search --name "^TOD - " | head -1)
xdotool windowactivate --sync $w
for c in b b c d t b c; do xdotool keydown Shift_L; sleep 0.2; xdotool keydown $c; sleep 0.25; xdotool keyup $c; sleep 0.2; xdotool keyup Shift_L; sleep 0.4; done
./key.sh Return sleep=3 Return sleep=3 Down sleep=1.5 Down sleep=1.5 Down sleep=1.5 Down sleep=1.5 Down sleep=1.5 Return sleep=4 Return sleep=4 Return sleep=4
import -window $w /tmp/tod-shot.png
