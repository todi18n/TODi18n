#!/bin/sh
# usage: run.sh NAME  (opponent already selected in the original's select screen)
cd ~/s101-run; export DISPLAY=:659
python3 poke.py A43004 00 00 00 00 >/dev/null
python3 poll_s101.py 400 > out/$1.out 2>&1 &
sleep 1
./key.sh Return sleep=3 Return sleep=2
python3 poke.py A43004 01 00 00 00 >/dev/null
wait
python3 poke.py A43004 00 00 00 00 >/dev/null
cat out/$1.out
