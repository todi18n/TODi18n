#!/bin/bash
cd ~/s92v-refbox; export DISPLAY=:937
for k in 0 1 2 3 4 5; do
  if [ $k -gt 0 ]; then ./key.sh Return sleep=3 Return sleep=2; fi
  timeout 170 python3 poll_s100b.py 150 > s107_orig$k.out 2>&1
  import -window root s107_end$k.png
done
echo alldone > s107_orig_done
