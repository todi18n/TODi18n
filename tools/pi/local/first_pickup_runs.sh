#!/bin/sh
# Restart the original N times, play to the first single-letter pickup, keep the screenshots in firstK/.
# Runs on the nested display :7 only. Usage: first_pickup_runs.sh N
export WINEPREFIX=$HOME/tod-work/prefix PATH=$HOME/tod-work/wine/bin:$PATH WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
cd ~/tod-work
for k in $(seq 1 $1); do
  sh ~/projects/hotd2-re/tools/pi/local/launch_original.sh || continue  # starts the game, clicks away the D3D dialog, mutes
  rm -rf first$k
  ./xvenv/bin/python -I ~/projects/hotd2-re/tools/pi/local_arcade_capture.py ~/tod-work/first$k 200 --start --stop-after-pickup
  echo "run $k done" >> first_runs.log
done
