#!/bin/bash
# usage: ch.sh N(1-based chapter) SECS OUT  -- run while the opponent select shows. Left = next chapter (countdown runs fast at warp)
cd ~/s92v-refbox; export DISPLAY=:937
k(){ xdotool keydown $1; sleep 0.25; xdotool keyup $1; sleep 0.45; }
k Return
./waitscr.sh ref_chapter_select.png 130 55 380 40 >/dev/null
for i in $(seq 2 $1); do k Left; done
k Return; sleep 7
python3 poke.py A43004 00 00 00 00
timeout $(($2+20)) python3 poll_s100b.py $2 > $3 2>&1
