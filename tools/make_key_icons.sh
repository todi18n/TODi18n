#!/bin/sh
# Rasterise the keycap icons of the Configuration Mode key help (lang/icons-src/*.svg, Bootstrap Icons) to white 96x96 PNGs in lang/flags/.
# The game tints them green. Needs inkscape. Usage: sh tools/make_key_icons.sh   (from the repo root)
set -e
conv() { sed 's/currentColor/white/' "lang/icons-src/$1.svg" > "/tmp/$2.svg"; inkscape "/tmp/$2.svg" -w 96 -h 96 -o "lang/flags/$2.png"; rm -f "/tmp/$2.svg"; }
conv arrow-return-left key-enter
conv arrow-left-short key-left
conv arrow-right-short key-right
conv backspace key-backspace
