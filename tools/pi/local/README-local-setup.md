# ~/tod-work: local Wine for the TOD parity work

Created 2026-11-05 for comparing the original Typing of the Dead with the todi18n port on this laptop.

Everything lives inside `~/tod-work`. Nothing was installed with apt, nothing needs root, and no system file was changed.

| Path | What |
|---|---|
| `wine/` | portable Kron4ek build `wine-11.20-amd64-wow64` (source: github.com/Kron4ek/Wine-Builds, release 11.20) |
| `prefix/` | the Wine prefix (`WINEPREFIX`), including the registry and the `d:` CD drive mapping |
| `cd/` | the unpacked TOD.iso (the CD the game checks for) |
| `dl/` | downloaded tarball |
| `install/` | game working copy (if present) |

Use it in a shell (not exported anywhere permanently):

    export WINEPREFIX=$HOME/tod-work/prefix PATH=$HOME/tod-work/wine/bin:$PATH

## Uninstall

1. Stop Wine: `WINEPREFIX=$HOME/tod-work/prefix ~/tod-work/wine/bin/wineserver -k`
2. Delete everything: `rm -rf ~/tod-work`
   (only the Wine parts: `rm -rf ~/tod-work/wine ~/tod-work/prefix ~/tod-work/dl`)

Nothing else to clean up. Wine creates no menu entries or file associations here. If a `~/.cache/wine` directory
appeared (Mono/Gecko downloads), it can be deleted as well: `rm -rf ~/.cache/wine`.

## Running the original (works as of 2026-11-05)

`install/` is a copy of `~/tod-win/stage/install` (patched build, ini `language=en`, all sounds 0).
`wine/run.sh` from todi18n does NOT work on this machine (explorer cannot find Todus.exe by relative name). Use:

    export WINEPREFIX=$HOME/tod-work/prefix PATH=$HOME/tod-work/wine/bin:$PATH WINEDLLOVERRIDES="mscoree,mshtml=" DISPLAY=:1
    cd ~/tod-work/install
    setsid nohup wine explorer /desktop=TOD,1024x768 cmd /c 'cd /d Z:\home\david\tod-work\install && Todus.exe' > ../run.log 2>&1 < /dev/null &

`WINEDLLOVERRIDES` stops the Wine Mono/Gecko installer dialogs. Screenshot: `import -window $(xdotool search --name "TOD - Wine Desktop"|head -1)`
(the desktop window is 3840x2160; the game occupies the top-left 1024x768).

## Sound
Wine's audio driver is set to none (`HKCU\Software\Wine\Drivers` Audio=""), so the game is silent from its next start.
To hear it again: `wine reg add 'HKCU\Software\Wine\Drivers' /v Audio /d pulse /f`.
Mute a running game live: `wpctl status` (find the `Todus.exe` stream id) then `wpctl set-mute ID 1`.
