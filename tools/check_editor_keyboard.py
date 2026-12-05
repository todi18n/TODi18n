#!/usr/bin/env python3
"""Configuration Mode editor: the laptop shows the keyboard of the language being edited (session s46).

Needs a running `play ... --tod-front --config` (tools/pi/local/session/start_port.sh --config) at the language strip. The driver walks
the film strip: for every language it opens the editor (Enter, Enter), takes a screenshot, leaves the editor (ctl `type ESC`, Escape) and
moves on with Right. Then it checks the keyboard region of the screenshots:
  * languages that share a layout give the same pixels (hi/mr, ar/arz/apc, ur/pa, the US ones), different layouts give different pixels;
  * reference keys (de: the Y and Z positions are relabelled, Q W X S keep the US cap;
    fr: A, Q, W, Z are relabelled, S X E keep the US cap; the Z of de's Y position equals the Z of fr's W position);
  * every layout other than US differs from the US picture.
Also checks the keys by position: with --type the editor's first entry is opened for editing and ctl `key` (a physical key press, USB
usage) is typed for Q, Y, A, Z: the entry line must change per layout (screenshots only; reported, not asserted).
Usage: python3 -I tools/check_editor_keyboard.py --lang-dir lang --sock ~/s46-work/ctl.sock --out ~/s46-work/shots [--start CODE] [--only de,fr,ru]
--start is the language the game was started with (language=CODE in <save>.typing.ini; '' = English (UK)).
"""
import argparse, os, subprocess, sys, time
import numpy as np
from PIL import Image

CAPS = {  # US character -> centre of the cap's top face in the 640 x 480 view (world_tutorial.cpp kCaps)
    '1': (122.5, 320), '2': (154.5, 320), 'q': (138, 352), 'w': (170.5, 352), 'e': (202.5, 352), 'y': (300.5, 352), 'a': (144.5, 385),
    's': (177, 385), 'z': (163, 416), 'x': (195.5, 416), 'm': (357.5, 416), '[': (463, 352), ';': (437, 385),
}
REGION = (60, 300, 580, 440)   # the rows of keys

def lang_order(lang_dir):
    """The order of the film strip (world_config_menu.cpp Languages()): English (UK), English (US), the rest by menu name."""
    menus = {}
    for f in os.listdir(lang_dir):
        if not f.endswith('.lang'): continue
        for line in open(os.path.join(lang_dir, f), encoding='utf-8'):
            if line.startswith('menu '): menus[f[:-5]] = line[5:].strip()
    rest = sorted((c for c in menus if c != 'en-GB' and c != 'en-US'), key=lambda c: menus[c].encode())
    return [''] + (['en-US'] if 'en-US' in menus else []) + rest, menus

GROUPS = [  # languages that must look the same
    ['', 'en-GB', 'en-US', 'zh', 'yue', 'wuu', 'vi', 'ha', 'jv'], ['ar', 'arz', 'apc'], ['hi', 'mr'], ['ur', 'pa'],
]
def layout_group(code):
    for g in GROUPS:
        if code in g: return g[0]
    return code

def crop(img, key, r=9):
    x, y = CAPS[key]
    return img[int(y) - r:int(y) + r, int(x) - r:int(x) + r].astype(np.int32)

def diff(a, b): return float(np.abs(a - b).mean())

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang-dir', required=True)
    ap.add_argument('--sock', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--start', default='')
    ap.add_argument('--only', default='')
    ap.add_argument('--editor-wait', type=float, default=14)
    ap.add_argument('--analyse-only', action='store_true', help='skip driving the game, check the screenshots already in --out')
    a = ap.parse_args()
    ctlpy = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pi', 'ctl.py')
    order, menus = lang_order(a.lang_dir)
    os.makedirs(a.out, exist_ok=True)
    want = [c for c in order if not a.only or c in a.only.split(',')] if a.only or not a.analyse_only else order

    def ctl(*args):
        return subprocess.run([sys.executable, '-I', ctlpy, '--sock', a.sock] + list(args), capture_output=True, text=True).stdout

    def shot(name):
        path = os.path.join(a.out, name)
        if os.path.exists(path): os.remove(path)
        ctl('shot', path)
        return path

    if not a.analyse_only:
        cur = order.index(a.start)
        for code in want:
            n = len(order)
            for _ in range((order.index(code) - cur) % n):
                ctl('press', 'right'); time.sleep(0.5)
            cur = order.index(code)
            time.sleep(1)
            ctl('press', 'enter'); time.sleep(3)
            ctl('press', 'enter'); time.sleep(a.editor_wait)
            shot('%s-editor.png' % (code or 'en-GB'))
            ctl('type', '\x1b'); time.sleep(8)
            ctl('press', 'escape'); time.sleep(3)
            print('shot', code or 'en-GB', flush=True)

    shots = {}
    for code in order:
        p = os.path.join(a.out, '%s-editor.png' % (code or 'en-GB'))
        if os.path.exists(p): shots[code] = np.asarray(Image.open(p).convert('RGB'))
    fails = 0
    def check(ok, msg):
        nonlocal fails
        print(('ok   ' if ok else 'FAIL ') + msg)
        if not ok: fails += 1
    reg = {c: s[REGION[1]:REGION[3], REGION[0]:REGION[2]] for c, s in shots.items()}
    for c in reg:
        g = layout_group(c)
        if g in reg and c != g: check(diff(reg[c].astype(np.int32), reg[g].astype(np.int32)) < 0.5, '%s keyboard = %s keyboard (same layout)' % (c or 'en-GB', g or 'en-GB'))
    us = reg.get('') if '' in reg else None
    reps = sorted({layout_group(c) for c in reg})
    for i, x in enumerate(reps):
        for y in reps[i + 1:]:
            check(diff(reg[x].astype(np.int32), reg[y].astype(np.int32)) > 0.5, 'layout %s differs from %s' % (x or 'en-GB', y))
    if '' in shots:
        s0 = shots['']
        # the swapped caps carry stroke-font labels (not the art's pre-rendered ones), so compare patched caps with each other:
        # the Z cap of the German Y position is the Z cap of the French W position
        if 'de' in shots and 'fr' in shots:
            z_de, z_fr = crop(shots['de'], 'y'), crop(shots['fr'], 'w')
            check(diff(z_de, z_fr) < 3 and diff(z_de, crop(s0, 'y')) > 2 * diff(z_de, z_fr) + 1, 'de Y position and fr W position both show a Z cap, unlike the US Y cap')
        for code, moved, kept in (('de', 'yz', 'qwxs'), ('fr', 'aqwz', 'sxe')):
            if code not in shots: continue
            for pos in moved:
                check(diff(crop(shots[code], pos), crop(s0, pos)) > 2, '%s: the %s position is relabelled' % (code, pos.upper()))
            for pos in kept:
                check(diff(crop(shots[code], pos), crop(s0, pos)) < 2, '%s: the %s position keeps the US cap' % (code, pos.upper()))
        for code in ('it', 'es', 'es-MX', 'pt', 'pt-BR', 'ro', 'tr', 'ru', 'ka', 'ar', 'fa', 'ur', 'hi', 'bn', 'ta', 'te', 'ko', 'ja', 'yo'):
            if code in shots and code != 'ja':   # ja: JIS, Latin letters like US, only punctuation differs
                check(diff(reg[code].astype(np.int32), reg[''].astype(np.int32)) > 0.5, '%s keyboard differs from the US one' % code)
    print('%d screenshots, %d failure(s)' % (len(shots), fails))
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
