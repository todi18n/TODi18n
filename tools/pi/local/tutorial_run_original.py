#!/usr/bin/env python3
"""Drives lesson 1 of the original TOD (Xephyr :7, see launch_original.sh) through its entries: reads the lit key from the screenshot and types it.
  ~/tod-work/xvenv/bin/python tutorial_run_original.py 0 1 2 3     (entry numbers of the set menu; CONT=1 continues an entry already running)
Shift pages: a blue Shift key means "press this Shift" (left/right matter!), a lit key together with a blue Shift = Shift (that side) + key."""
import sys, time
sys.path.insert(0,'/home/user/projects/hotd2-re/tools/pi')
import subprocess
from PIL import Image
from Xlib import X, XK, display
from Xlib.ext import xtest
ROWS={320:[('`',92),('1',124),('2',157),('3',189),('4',221),('5',254),('6',286),('7',319),('8',351),('9',384),('0',416),('-',449),('=',481),('\\',514)],
352:[('q',140),('w',174),('e',206),('r',238),('t',271),('y',303),('u',336),('i',368),('o',401),('p',433),('[',466),(']',498)],
384:[('a',148),('s',180),('d',212),('f',245),('g',277),('h',310),('j',342),('k',374),('l',407),(';',439),("'",472)],
416:[('z',166),('x',198),('c',231),('v',263),('b',295),('n',328),('m',360),(',',393),('.',425),('/',458)]}
SHIFTED={'1':'!','2':'@','3':'#','4':'$','5':'%','6':'^','7':'&','8':'*','9':'(','0':')','-':'_','=':'+','[':'{',']':'}',';':':',"'":'"',',':'<','.':'>','/':'?','`':'~','\\':'|'}
d=display.Display(':7')
SH=d.keysym_to_keycode(XK.XK_Shift_L)
def keycode(ch):
    sym=ord(ch)
    for code,idx in d.keysym_to_keycodes(sym):
        if idx in (0,1): return code,idx==1
    raise KeyError(ch)
def tap(name_or_ch,shift=False,hold=0.06,shname='Shift_L'):
    if len(name_or_ch)>1: c=d.keysym_to_keycode(XK.string_to_keysym(name_or_ch)); need=False
    else: c,need=keycode(name_or_ch)
    sh=shift or need
    SH=d.keysym_to_keycode(XK.string_to_keysym(shname))
    if sh: xtest.fake_input(d,X.KeyPress,SH); d.sync(); time.sleep(0.03)
    xtest.fake_input(d,X.KeyPress,c); d.sync(); time.sleep(hold)
    xtest.fake_input(d,X.KeyRelease,c)
    if sh: xtest.fake_input(d,X.KeyRelease,SH)
    d.sync(); time.sleep(0.05)
def shot(n='/tmp/or.png'):
    subprocess.run(['import','-window','root',n],env={'DISPLAY':':7','PATH':'/usr/bin:/bin'}); return Image.open(n).convert('RGB')
def blobs(im):
    pts=[]
    for y in range(305,470,2):
        for x in range(70,570,2):
            r,g,b=im.getpixel((x,y))
            if r>225 and g>225 and b<150: pts.append((x,y))
    # cluster
    cl=[]
    for p in pts:
        for c in cl:
            if abs(c[0][0]-p[0])<24 and abs(c[0][1]-p[1])<14: c.append(p); break
        else: cl.append([p])
    out=[]
    for c in cl:
        if len(c)<12: continue
        out.append((sum(p[0] for p in c)/len(c),sum(p[1] for p in c)/len(c),len(c)))
    return out
def key_at(x,y):
    best=None
    for ry,row in ROWS.items():
        if abs(ry-y)<16:
            for ch,kx in row:
                if abs(kx-x)<17 and (best is None or abs(kx-x)<best[0]): best=(abs(kx-x),ch)
    return best[1] if best else None
def is_menu(im):
    return im.getpixel((272,233))[1]>200 and im.getpixel((272,233))[0]<80
def run_entry(i,shifted):
    import os
    if not os.environ.get('CONT'):
        for _ in range(i): tap('Down'); time.sleep(0.4)
        tap('Return'); time.sleep(3)
    t0=time.time(); last=None; lastenter=time.time(); typed=0
    while time.time()-t0<420:
        im=shot()
        if time.time()-t0>10 and is_menu(im):
            print('entry',i,'done in',int(time.time()-t0),'s typed',typed,flush=True); return True
        bl=blobs(im)
        bl_l=sum(1 for y in range(405,428,3) for x in range(85,145,3) if im.getpixel((x,y))[2]>200 and im.getpixel((x,y))[0]<120)
        bl_r=sum(1 for y in range(405,428,3) for x in range(480,550,3) if im.getpixel((x,y))[2]>200 and im.getpixel((x,y))[0]<120)
        keys=sorted({key_at(b[0],b[1]) for b in bl} - {None})
        if bl_l>10 or bl_r>10:
            nm='Shift_L' if bl_l>bl_r else 'Shift_R'
            if len(keys)==1:
                print(' shift+',keys[0],'with',nm,flush=True); tap(keys[0],shift=True,shname=nm); typed+=1; time.sleep(1.0); continue
            print(' blue shift key ->',nm,flush=True); tap(nm); time.sleep(1.5); continue
        keys=sorted({key_at(b[0],b[1]) for b in bl} - {None})
        if len(keys)==1:
            ch=keys[0]
            if ch:
                if shifted and ch in SHIFTED:
                    tap(SHIFTED[ch]) if False else tap(ch,shift=True)
                else: tap(ch)
                typed+=1
                print(' typed',ch,flush=True)
                time.sleep(0.6); continue
        if time.time()-lastenter>20:
            tap('Return'); lastenter=time.time()
        time.sleep(0.5)
    print('entry',i,'TIMEOUT',flush=True); shot('/tmp/or_stuck.png'); return False
for i in [int(a) for a in sys.argv[1:]]:
    if not run_entry(i,i==3): break
    time.sleep(3)
