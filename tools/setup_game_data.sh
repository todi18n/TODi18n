#!/bin/bash
# Fill the repo's gitignored game/ folder: the port's whole data set lives there and nowhere else.
#   tools/setup_game_data.sh PRISTINE_TOD_DIR [VOICE_DIR_DE]
# PRISTINE_TOD_DIR is a copy of the original English TOD folder (Tod_e.exe, cam/ coli/ evt/ mot/ pol/ tex/ sound/ word/).
#   game/<original files>        copied from PRISTINE_TOD_DIR (never modified)
#   game/typing_reference.bank   generated from them by tools/import_typing_reference.py (byte-identical on every run)
#   game/voice/<lang>/...        generated translated voice lines (optional: a folder with org/*.wav, copied to game/voice/de)
# Run python with Pillow + numpy (the wordmark decode), e.g. PY=~/tod-work/xvenv/bin/python.
set -e
src=${1:?usage: setup_game_data.sh PRISTINE_TOD_DIR [VOICE_DIR_DE]}
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
g="$root/game"
mkdir -p "$g"
cp -a "$src"/. "$g"/
"${PY:-python3}" -I "$root/tools/import_typing_reference.py" "$g" "$g/typing_reference.bank" --report "$g/report.json" > /dev/null
if [ -n "$2" ]; then mkdir -p "$g/voice" && cp -a "$2" "$g/voice/de"; fi
echo "game data ready in $g ($(du -sh "$g" | cut -f1))"
