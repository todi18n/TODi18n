#!/usr/bin/env python3
"""Fast typer for the original TOD lesson-2 'special keys' cards on Xephyr :7.
Reads the glyph on the key card (screen x357-393,y135-173), maps it to a
keysym and presses it right away (hold 0.1 s). Stops after --idle s without a
recognisable glyph (e.g. result screen).  Glyph dumps go to /tmp/tod-glyphs.
usage: python3 -I tod-autotype.py [--display :7] [--idle 3]"""
import argparse, subprocess, time, io, os
import numpy as np
from PIL import Image
ap = argparse.ArgumentParser(); ap.add_argument('--display', default=':7')
ap.add_argument('--idle', type=float, default=3); ap.add_argument('--hold', type=float, default=0.1)
a = ap.parse_args()
env = {'DISPLAY': a.display, 'PATH': '/usr/bin:/bin'}
os.makedirs('/tmp/tod-glyphs', exist_ok=True)
def grab():
    p = subprocess.run(['import','-window','root','-crop','260x130+250+120','+repage','png:-'],
                       env=env, capture_output=True)
    full = np.array(Image.open(io.BytesIO(p.stdout)).convert('RGB')).astype(int)
    # progress-bar frame (x256-496,y218-242) must be present: card screen only
    bar = full[98:122, 6:246]
    if (bar.sum(2) > 60).sum() < 400: return None
    return full[15:53, 107:143]
def classify(im):
    m = (im[...,1] > 200) & (im[...,0] < 80)
    if m.sum() < 3 or m.sum(1).max() >= 20: return None, m   # empty, or flipping keycap outline
    rows = np.nonzero(m.any(1))[0]; cols = np.nonzero(m.any(0))[0]
    h = rows[-1]-rows[0]+1; w = cols[-1]-cols[0]+1; cy = rows.mean()   # 0..37, key centre ~19
    comps = 1 + int((np.diff(rows) > 2).sum())
    if comps == 2:
        return ('equal' if w >= 10 else 'semicolon'), m
    if h <= 5 and w >= 10: return 'minus', m
    if h <= 13 and w <= 13:
        if rows[-1] < 17: return 'apostrophe', m
        return ('period' if h <= 6 else 'comma'), m
    sub = m[rows[0]:rows[-1]+1, cols[0]:cols[-1]+1]
    if w <= 12 and h >= 15:
        left = sub[:, :3].sum(); right = sub[:, -3:].sum()
        # bracket: vertical bar + horizontal serifs at both ends
        top = np.nonzero(sub[0])[0]; 
        if sub[0, :].sum() >= 5 or sub[-1, :].sum() >= 5:
            mid = sub[h//2]; x = np.nonzero(mid)[0].mean()
            return ('bracketleft' if x < w/2 else 'bracketright'), m
    xt = np.nonzero(sub[0])[0].mean(); xb = np.nonzero(sub[-1])[0].mean()
    return ('slash' if xt > xb else 'backslash'), m
last = time.time(); n = 0; prev = None
while time.time() - last < a.idle:
    g = grab()
    if g is None: continue
    k, m = classify(g)
    if not k: continue
    g2 = grab()
    if g2 is None or classify(g2)[0] != k: continue      # unstable = card flipping
    if k == prev and time.time() - tprev < 0.4: continue
    Image.fromarray((m*255).astype('uint8')).resize((108,114)).save(f'/tmp/tod-glyphs/{n:02d}_{k}.png')
    subprocess.run(['xdotool','keydown',k], env=env); time.sleep(a.hold)
    subprocess.run(['xdotool','keyup',k], env=env)
    prev, tprev = k, time.time(); n += 1; last = time.time(); print(n, k, flush=True)
    time.sleep(0.08)
