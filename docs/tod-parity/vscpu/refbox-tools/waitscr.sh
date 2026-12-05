#!/bin/bash
# usage: waitscr.sh REF.png X Y W H : wait until that crop of the screen matches the reference crop
export DISPLAY=:937
G=${4}x${5}+${2}+${3}
convert $1 -crop $G +repage /tmp/ws_ref.png
for i in $(seq 300); do
  import -window root /tmp/ws_cur.png 2>/dev/null
  convert /tmp/ws_cur.png -crop $G +repage /tmp/ws_cur_c.png 2>/dev/null || { sleep 0.2; continue; }
  d=$(compare -metric RMSE /tmp/ws_ref.png /tmp/ws_cur_c.png null: 2>&1 | sed "s/ .*//")
  if [ -n "$d" ] && [ "${d%.*}" -lt 3000 ] 2>/dev/null; then echo found $i $d; exit 0; fi
  sleep 0.3
done
exit 1
