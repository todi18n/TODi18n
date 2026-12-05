#!/usr/bin/env python3
"""Fast Arcade typer for the original: types every open word (single letters first), logs word sets,
screenshots right after each single-letter word is typed (+0.25/+1/+2 s) and every 3 s."""
import subprocess, time, json, sys, os
sys.path.insert(0, os.path.expanduser('~/tod-work/todi18n/wine'))
from curword import Game, FIFO
out=sys.argv[1]; secs=float(sys.argv[2]); os.makedirs(out,exist_ok=True)
env=dict(os.environ, DISPLAY=':0')
g=Game()
wid=subprocess.run(['xdotool','search','--name','TOD'],capture_output=True,text=True,env=env).stdout.split()[0]
t0=time.time(); log=open(out+'/log.jsonl','w'); sent={}; last=None; pend=[]; lastperiodic=0; n=0
def shot(name): subprocess.Popen(['import','-window',wid,f'{out}/{name}.png'],env=env)
fifo=open(FIFO,'w',buffering=1)
while time.time()-t0<secs:
    now=time.time(); t=now-t0
    ws=g.words(); key=[(w.text,w.typed) for w in ws]
    if key!=last:
        log.write(json.dumps(dict(t=round(t,2),words=[[w.text,w.typed] for w in ws]))+'\n'); log.flush(); last=key
    for w in ws:
        if len(w.text)==1 and w.obj not in sent: shot('%03d_appear_%s'%(n,w.text)); n+=1
    todo=sorted([w for w in ws if w.typed<len(w.text) and now-sent.get(w.obj,(0,0))[1]>2.5], key=lambda w:len(w.text))
    if todo:
        w=todo[0]; rest=w.text[w.typed:]
        fifo.write(f'text={rest}\n'); fifo.flush(); sent[w.obj]=(w.text,now)
        if len(w.text)==1: pend += [(now+d,'%03d_after_%s_%d'%(n,w.text,int(d*100))) for d in (0.25,1.0,2.0)]; n+=1
    for p in list(pend):
        if now>=p[0]: shot(p[1]); pend.remove(p)
    if now-lastperiodic>3: shot('p%03d'%int(t)); lastperiodic=now
    time.sleep(0.02)
