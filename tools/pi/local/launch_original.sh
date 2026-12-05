#!/bin/sh
# Start the original TOD on the nested display :7, wait until its start-up "Attention ... will be used" dialog is up
# (the game's own D3D device check, hard-coded in Todus.exe, no setting removes it) and click Yes on it. Then mutes it.
export WINEPREFIX=$HOME/tod-work/prefix PATH=$HOME/tod-work/wine/bin:$PATH WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
cd ~/tod-work
wineserver -k; sleep 2
(cd install && DISPLAY=:7 setsid nohup wine explorer /desktop=TOD,1024x768 cmd /c 'cd /d Z:\home\david\tod-work\install && Todus.exe' > ../run.log 2>&1 < /dev/null &)
./xvenv/bin/python -I ~/projects/hotd2-re/tools/pi/local/dismiss_dialog.py :7 || exit 1
sleep 2
for i in $(wpctl status | grep -o '[0-9]*\. Todus.exe' | cut -d. -f1); do wpctl set-mute $i 1; done
