#!/bin/bash
# Latest port for manual use: `todi18n` (zsh alias) rebuilds the `tod` target from this worktree and starts it on its own Xephyr
# window, `todi18n stop` closes it. Optional extra args go to the port (default: none, i.e. logos/title/menu; e.g. todi18n --drill; todi18n --fullscreen starts fullscreen).
# Starts in German (translated tutorial voice, lang/de/voice) unless TODI18N_LANG says otherwise, e.g. TODI18N_LANG=en-US todi18n; the Options screen can still change it during a run.
# todi18n --real runs the port on the real X session instead of a nested Xephyr: only there SDL/XInput2 can tell two physical keyboards apart
# (Options > Keyboard setup); the port then takes your real keyboard focus. --real --fullscreen starts the port's own borderless fullscreen.
# Also starts the Keychron key-light daemon when it is not running (docs/KEYCHRON-LEDS.md). Owns session tag "manualport", display :627 (+ :628 unused), scratch ~/manualport-work. Touches no other session.
d=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
export NO_ENV_LOCAL=1 S=manualport SD_ORIG=:627 SD_PORT=:628 SW=$HOME/manualport-work SB=$HOME/build/todi18n SR=$(cd "$d/../../../.." && pwd)
mkdir -p "$SW"
ln -sfn "$SR/game" "$SW/game"   # the repo's gitignored game folder: original files + generated bank + voice (tools/setup_game_data.sh)
export TOD_BANK=${TOD_BANK:-$SR/game/typing_reference.bank}
ln -sfn "$SR/scenes" "$SW/scenes"   # always refreshed: a link to a moved project is dangling, and -e does not see dangling links
ln -sfn "$SR/lang" "$SW/lang"
. "$d/env.sh"
[ "$1" = stop ] && exec "$d/stop.sh"
# Key lights on the Keychron: the LED daemon (tools/keychron_leds.py) is started if it is not running yet and the port streams the glowing
# tutorial keys to it (TOD_LEDS). It carries the session tag, so `todi18n stop` ends it and the keyboard gets its own colours back.
# SDL3's native PipeWire/PulseAudio backends open a stream but play nothing on this desktop (docs/KEYCHRON-LEDS.md): go through the ALSA plugin
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-alsa}
export TOD_LEDS=/tmp/todi18n-leds.sock
if ! pgrep -f "keychron_leds.py $TOD_LEDS" > /dev/null; then
  tagged setsid nohup python3 -I "$SR/tools/keychron_leds.py" "$TOD_LEDS" > "$SW/keychron_leds.log" 2>&1 < /dev/null &
fi
for a in "$@"; do [ "$a" = --real ] && export REAL_X=1; done   # --real: no Xephyr, the port opens a window on the real X session
if [ -n "$REAL_X" ]; then pgrep -f "$SB/src/port/tod game" > /dev/null && { echo "todi18n port is already running (todi18n stop to close it)"; exit 0; }
elif [ -e /tmp/.X11-unix/X628 ]; then echo "todi18n port is already running (todi18n stop to close it)"; exit 0; fi
# The language lives in the profile's .ini next to the game data of this session (the typing language code = lang/CODE.lang, voice = lang/CODE/voice).
ini="$SW/todi18n_save.bin.typing.ini"
if [ -f "$ini" ]; then sed -i "s/^language=.*/language=${TODI18N_LANG:-de}/" "$ini"; else printf 'language=%s\n' "${TODI18N_LANG:-de}" > "$ini"; fi
cmake --build "$SB" --target tod -j"$(nproc)" || { echo "build failed"; exit 1; }
# --fullscreen: (without --real, which hands the flag to the port: a real window manager is there) Xephyr itself goes fullscreen (the inner display has no window manager, so SDL's own fullscreen hangs on
# "Show window"); the port window is sized to the monitor instead and letterboxes the 4:3 image.
rest=(); for a in "$@"; do if [ "$a" = --fullscreen ]; then if [ -n "$REAL_X" ]; then rest+=("$a"); else export XEPHYR_FS=1; fi; elif [ "$a" = --real ]; then :; else rest+=("$a"); fi; done; set -- "${rest[@]}"
args=("$@"); [ ${#args[@]} -eq 0 ] && args=(--tod-front)  # duplicate of the flag start_port_tod.sh already passes; just avoids its --tutorial 1 default
exec "$d/start_port_tod.sh" "${args[@]}"
