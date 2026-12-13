#!/bin/sh
# Contact sheets of the tutorial's text sprites: tools/tutorial_sprites.sh FIRST_HEX COUNT PAGES OUTPREFIX  -> OUTPREFIX-N.png
# One sheet shows COUNT sprite ids (hex label + the sprite as the tutorial draws it, see TOD_TUT_SPRITES in src/game/world_tutorial.cpp), one column;
# the script writes the page number to a file the game polls (TOD_TUT_SPRITES_PAGE) and takes a screenshot per page.
# Needs TOD (the tod binary), GAME (game data dir inside a scratch dir with scenes/lang links), BANK, Xephyr, xdotool, ImageMagick; private X server :268.
set -e
TOD=${TOD:-$HOME/build/todi18n/src/port/tod}; GAME=${GAME:-$HOME/projects/todi18n-new/game}; BANK=${BANK:-$HOME/projects/todi18n-new/game/typing_reference.bank}
cd "$(dirname "$GAME")"
pgrep -x Xephyr >/dev/null || { Xephyr :268 -screen 1024x768 >/dev/null 2>&1 & sleep 2; }
PAGE=$(mktemp); echo 0 >"$PAGE"
DISPLAY=:268 TOD_TUT_GALLERY=1 TOD_TUT_SPRITES_PAGE="$PAGE" TOD_TUT_SPRITES="$1,$2,1" "$TOD" "$GAME" --typing --tutorial 1 --typing-reference "$BANK" >/dev/null 2>&1 &
pid=$!
sleep 9; DISPLAY=:268 xdotool mousemove 500 400 click 1
n=0
while [ $n -lt "$3" ]; do
  echo $n >"$PAGE"; sleep 1; DISPLAY=:268 import -window root "$4-$n.png"; n=$((n+1))
done
kill $pid; rm -f "$PAGE"
