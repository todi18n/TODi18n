#!/bin/zsh
# usage: skiptest.sh press|nopress  -> prints seconds the hint stayed visible
pkill -x play; sleep 1; cd ~/tod-work/port && rm -f hotd2.ctl
(SDL_AUDIODRIVER=dummy DISPLAY=:8 HOTD2_CTL=$PWD/hotd2.ctl HOTD2_LOBBY=127.0.0.1:9 setsid nohup ~/build/hotd2-linux-full/src/port/play game --renderer gles2 --width 640 --height 480 --typing > play.log 2>&1 < /dev/null &)
until [ -S hotd2.ctl ]; do sleep 0.1; done; sleep 0.8; ~/tod-work/xvenv/bin/python -I ~/projects/hotd2-re/tools/pi/local/focus.py :8 >/dev/null
cat > /tmp/hint_probe.py <<'PY'
import sys,subprocess,time
from PIL import Image
mode=sys.argv[1]; sock=sys.argv[2]
def hint():
    subprocess.run(['python3',sys.argv[3],'--sock',sock,'shot','/tmp/hp.png'],capture_output=True); time.sleep(0.08)
    try: im=Image.open('/tmp/hp.png').convert('RGB')
    except Exception: return False
    px=im.crop((380,10,640,50)).tobytes()
    return sum(1 for i in range(0,len(px),3) if px[i]>200 and 120<px[i+1]<200 and px[i+2]<110)>=150
t0=time.time(); first=None; last=None; pressed=False
while time.time()-t0<40:
    h=hint(); now=time.time()-t0
    if h:
        if first is None: first=now
        last=now
        if mode=='press' and not pressed and now-first>0.3:
            subprocess.run([sys.argv[4],'-I',sys.argv[5],':8','Return']); pressed=True
    elif first is not None and now-last>1.5: break
print(mode,'hint visible from %.1f to %.1f s = %.1f s'%(first or -1,last or -1,(last or 0)-(first or 0)))
PY
python3 /tmp/hint_probe.py $1 $PWD/hotd2.ctl ~/projects/hotd2-re/tools/pi/ctl.py ~/tod-work/xvenv/bin/python ~/projects/hotd2-re/tools/pi/xkeys.py
