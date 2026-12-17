#!/bin/sh
# Generates the Android TV banner (320x180) and the launcher icons from the project's Windows icon (src/port/resources/todi18n.ico).
# The results are committed in android/res; run this only when the artwork changes. Needs ImageMagick and a bold font (FONT=...).
set -eu
SRC=$(cd "$(dirname "$0")/../.." && pwd)
FONT=${FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
magick "$SRC/src/port/resources/todi18n.ico[10]" "$T/portrait.png"   # the 256x256 frame
mkdir -p "$SRC/android/res/drawable-xhdpi" "$SRC/android/res/mipmap-xhdpi" "$SRC/android/res/mipmap-xxhdpi"

# TV home screen banner: portrait on the left, the name on the right, on the game's dark background.
magick -size 320x180 gradient:'#17141c-#050507' \
  \( "$T/portrait.png" -resize 130x130 \) -geometry +14+25 -composite \
  -font "$FONT" -fill white -pointsize 30 -gravity west -annotate +156-8 'todi18n' \
  -font "$FONT" -fill '#c8c8d0' -pointsize 11 -gravity west -annotate +158+22 'Typing of the Dead' \
  "$SRC/android/res/drawable-xhdpi/banner.png"

# Launcher icon (phones, and the TV settings app list): the portrait.
magick "$T/portrait.png" -resize 96x96 "$SRC/android/res/mipmap-xhdpi/icon.png"
magick "$T/portrait.png" -resize 144x144 "$SRC/android/res/mipmap-xxhdpi/icon.png"
ls -l "$SRC"/android/res/*/*.png
