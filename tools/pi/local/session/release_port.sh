#!/bin/bash
# `todi18n-release` (zsh alias): this worktree's build started like a release: no test flags, so it opens with the logos, the attract demo and the
# title, as the installed program does (the dev alias `todi18n` / manual_port.sh passes --typing, which starts an Arcade stage at once).
# The program is rebuilt first (target `tod` in $HOME/build/todi18n). It runs on the real X session, in a window; extra arguments go to the program
# (e.g. todi18n-release --fullscreen). Settings, profiles and word-list edits live in ~/releasetest-work, apart from the dev alias's data, so a
# release test starts like a new player (English, default options); delete that folder to start over, or set TODI18N_LANG=de for the first start.
# The audio goes through ALSA because SDL3's PipeWire / PulseAudio backends play nothing on this desktop (docs/KEYCHRON-LEDS.md).
d=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SR=$(cd "$d/../../../.." && pwd)
SB=${SB:-$HOME/build/todi18n}
SW=$HOME/releasetest-work
mkdir -p "$SW"
for x in game scenes lang; do ln -sfn "$SR/$x" "$SW/$x"; done   # the repo's game folder (original files + generated bank + voice), scenes and languages
if [ -n "$TODI18N_LANG" ] && [ ! -f "$SW/todi18n_save.bin.typing.ini" ]; then printf 'language=%s\n' "$TODI18N_LANG" > "$SW/todi18n_save.bin.typing.ini"; fi
cmake --build "$SB" --target tod -j"$(nproc)" || { echo "build failed"; exit 1; }
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-alsa}
cd "$SW" && exec "$SB/src/port/tod" "$SW/game" "$@"
