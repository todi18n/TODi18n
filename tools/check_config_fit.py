#!/usr/bin/env python3
"""Configuration Mode: do the texts of the duplicate / confirm path fit their panels in the running game? (session s40)

For each language (default zh,yue,wuu,ja = the ones with symbols, so the "Same letters as entry N" note exists; plus --plain
languages such as ar,hi,ko that only get the ordinary confirm screen) it drives `play --config` through ctl.py and checks screenshots:
  1. Import of a file in which a pool repeats words (TOD_DIALOG_AUTO answers the dialog): the red-tape status line of the film strip
     must stay on the screen (no bright text in the last rows or at the sides).
  2. Edit entry 1 of Pool 1 into the letters of entry 2 under other symbols: the confirm screen with the "Same letters as entry 2" note
     (and the split line): no text in the band right above the Save button, none beyond the panel's right edge.
  3. Edit entry 1 into entry 2's symbols, letters and cut: the "Not saved: this list already has ..." notice must stay inside the panel.
  4. (--plain languages) an ordinary edit with a long new text: the confirm screen as in 2.
Screenshots stay in OUT/ for a look; the assertions are pixel bands (this is an overflow detector, not an image comparison).
The exact text-width check with the real atlas metrics, for all languages and worst cases, is tests/config_ui_fit_test.cpp.
    . tools/pi/local/session/env.sh ; python3 -I tools/check_config_fit.py [--lang zh,ja] [--plain ar,hi] [--out DIR]
Build `play` and `dictionary_markers` in $SB first.
"""
import argparse, json, os, shutil, subprocess, sys, time
from PIL import Image

E = os.environ
SB, SW, SR = E['SB'], E['SW'], E['SR']
SESSION = os.path.join(SR, 'tools/pi/local/session')
CTL = [sys.executable, '-I', os.path.join(SR, 'tools/pi/ctl.py'), '--sock', E['TOD_CTL']]
PREFIX = os.path.join(SW, 'todi18n_save.bin')
INI = PREFIX + '.typing.ini'

def sh(*a, env=None, check=True, timeout=180):
    e = dict(E); e.update(env or {})
    return subprocess.run(list(a), env=e, check=check, capture_output=True, text=True, timeout=timeout)

def ctl(*a):
    return subprocess.run(CTL + list(a), capture_output=True, text=True, timeout=30).stdout

def press(*keys, wait=0.6):
    for k in keys:
        ctl('press', k); time.sleep(wait)

def typed(text, wait=0.8):
    ctl('type', text); time.sleep(wait)

def back():
    typed('\x1b', 0.8)          # `press escape` inside the editor opens the pause menu

def stop():
    sh(os.path.join(SESSION, 'stop.sh'), check=False)
    time.sleep(5)
    n = E['SD_PORT'].lstrip(':')
    try: os.remove('/tmp/.X11-unix/X' + n)
    except OSError: pass

def shot(path):
    ctl('shot', path)
    return Image.open(path).convert('RGB')

# ---- screen classification and bands ------------------------------------------------------------------------------------------------
def near(p, c, tol=40):
    return all(abs(p[i] - c[i]) <= tol for i in range(3))

def kind(img):
    """'confirm' (green Save bar at y 208..230), 'editing' (the 1 px input rule at y 160/161) or 'split' (neither)."""
    if all(near(img.getpixel((x, 218)), (33, 255, 0), 30) for x in (290, 340, 440)): return 'confirm'
    if any(sum(near(img.getpixel((x, y)), (25, 190, 0), 60) for x in range(220, 540, 10)) > 20 for y in (160, 161, 162)): return 'editing'
    return 'split'

def lit(p):          # text pixel of the panel: green, bright green or white, i.e. not the black background
    return p[1] > 120 or (p[0] > 120 and p[2] > 120)

def count(img, x0, y0, x1, y1, pred=lit):
    return sum(pred(img.getpixel((x, y))) for x in range(x0, x1) for y in range(y0, y1))

def check_confirm(img, notes, tag):
    ok = True
    n = count(img, 206, 203, 550, 208)
    if n: ok = False; notes.append('%s: %d text pixels in the band above the Save button (y 203..207)' % (tag, n))
    n = count(img, 553, 95, 567, 206)
    if n: ok = False; notes.append('%s: %d text pixels right of the text area' % (tag, n))
    n = count(img, 190, 95, 204, 206)
    if n: ok = False; notes.append('%s: %d text pixels left of the text area' % (tag, n))
    return ok

def check_notice(img, notes, tag):
    ok = True
    for (x0, x1) in ((553, 567), (190, 204)):
        n = count(img, x0, 236, x1, 264)
        if n: ok = False; notes.append('%s: %d notice pixels outside the panel text area (x %d..%d)' % (tag, n, x0, x1))
    if count(img, 206, 236, 550, 264) == 0: ok = False; notes.append('%s: no notice at all' % tag)
    return ok

def check_strip(img, notes, tag):
    yellow = lambda p: p[0] > 235 and 185 < p[1] < 230 and 60 < p[2] < 130
    ok = True
    if count(img, 0, 476, 640, 480, yellow): ok = False; notes.append('%s: status line reaches the bottom edge' % tag)
    if count(img, 0, 420, 5, 480, yellow) or count(img, 635, 420, 640, 480, yellow): ok = False; notes.append('%s: status line reaches a side edge' % tag)
    if count(img, 0, 424, 640, 480, yellow) < 200: ok = False; notes.append('%s: no status line found' % tag)
    return ok


def bank_of(doc, rec):
    """The bank of a record of a todi18n-translations file: `BANK.0003`, `vi.BANK.0003`, or a local key `de:7f3a` named in "keys"."""
    key = rec['key']
    if ':' in key:
        return {k['name']: k['bank'] for k in doc.get('keys', [])}[key]
    parts = key.split('.')
    return parts[-2] if len(parts) == 3 else parts[0]

def records(doc, bank):
    """The records of one bank (the dicts of the document itself, in file order)."""
    return [r for r in doc['translations'] if bank_of(doc, r) == bank]

# ---- data ---------------------------------------------------------------------------------------------------------------------------
def pool1(code, tmp):
    out = os.path.join(tmp, 'export.json')
    sh(os.path.join(SB, 'dictionary_markers'), 'full', os.path.join(SR, 'lang'), code, out)
    d = json.load(open(out, encoding='utf-8'))
    bank = records(d, 'Z000L010')
    return d, bank

def symbols_of(rec):
    return ''.join(s.split(':')[0] for s in rec.get('symbols', []))

def set_language(base_ini, code):
    lines = [l for l in base_ini.splitlines() if not l.startswith('language=')]
    if code != 'en': lines.append('language=' + code)
    open(INI, 'w').write('\n'.join(lines) + '\n')

# ---- one language ------------------------------------------------------------------------------------------------------------------
def run(code, plain, out, notes, results):
    tmp = os.path.join(out, code); os.makedirs(tmp, exist_ok=True)
    d, bank = pool1(code, tmp)
    r1, r2 = bank[0], bank[1]
    dialog = os.path.join(tmp, 'dialog')
    shutil.rmtree(dialog, ignore_errors=True); os.makedirs(dialog)
    dup = json.loads(json.dumps(d))
    for name in ('Z000L010', 'Z000L020', 'Z000L030'):      # three pools get a repeated word (entry 5 says what entry 4 says)
        recs = records(dup, name)
        if len(recs) > 5:
            recs[5]['text'] = recs[4]['text']
            recs[5]['symbols'] = list(recs[4].get('symbols', []))
            if not recs[5]['symbols']: del recs[5]['symbols']
    fcode = 'en-GB' if code == 'en' else code
    json.dump(dup, open(os.path.join(dialog, 'todi18n-%s.json' % fcode), 'w', encoding='utf-8'), ensure_ascii=False)
    stop()
    sh(os.path.join(SESSION, 'start_port.sh'), '--config', env={'TOD_DIALOG_AUTO': dialog})
    time.sleep(2)
    press('enter', wait=1.5)                                # the language -> Edit / Import / Export
    press('right', wait=1.2); press('enter', wait=4)        # Import of the file with repeats
    img = shot(os.path.join(out, code + '-import-rejected.png'))
    results.append((code, 'import message', check_strip(img, notes, code + ' import')))
    press('left', wait=1.2); press('enter', wait=14)        # Edit (the editor loads for ~10 s)
    press('enter', 'enter', 'enter', wait=1.0)              # Word pools -> Pool 1 -> entry 1
    if plain:
        press('enter', wait=1.0)                            # edit
        typed(r1['text'] + r2['text'])
        press('enter', wait=1.0)
        img = shot(os.path.join(out, code + '-confirm-plain.png'))
        k = kind(img)
        if k == 'split': press('enter', wait=1.0); img = shot(os.path.join(out, code + '-confirm-plain.png')); k = kind(img)
        results.append((code, 'plain confirm', k == 'confirm' and check_confirm(img, notes, code + ' plain')))
        if k != 'confirm': notes.append('%s plain: no confirm screen (%s)' % (code, k))
        return
    # 2. same letters as entry 2, other symbols
    other = symbols_of(r1)
    if other == symbols_of(r2): other = symbols_of(bank[2])
    press('enter', wait=1.0)
    typed(other); press('enter', wait=0.8)
    typed(r2['text']); press('enter', wait=1.0)
    img = shot(os.path.join(out, code + '-same-reading.png'))
    if kind(img) == 'split':
        press('enter', wait=1.0); img = shot(os.path.join(out, code + '-same-reading.png'))
    ok = kind(img) == 'confirm'
    if not ok: notes.append('%s: no confirm screen for the same-reading edit (%s)' % (code, kind(img)))
    results.append((code, 'same-reading confirm', ok and check_confirm(img, notes, code + ' same-reading')))
    back()
    # 3. the repeat refused: entry 2's own symbols, letters and cut (try the cut positions until the editor refuses)
    refused = False
    for attempt in range(7):
        press('enter', wait=0.8)
        typed(symbols_of(r2)); press('enter', wait=0.8)
        typed(r2['text']); press('enter', wait=1.0)
        img = shot(os.path.join(out, '%s-refused-%d-a.png' % (code, attempt)))
        k = kind(img)
        if k == 'split':
            moves = ['left'] * [0, 1, 2, 3, 1, 2, 3][attempt] if attempt < 4 else ['right'] * (attempt - 3)
            for m in moves: press(m, wait=0.4)
            press('enter', wait=1.0)
            img = shot(os.path.join(out, '%s-refused-%d-b.png' % (code, attempt))); k = kind(img)
        if k == 'editing': refused = True; break
        back()                                              # a confirm screen: that cut was a different reading, try the next
    if refused:
        results.append((code, 'refusal notice', check_notice(img, notes, code + ' refusal')))
    else:
        notes.append('%s: could not provoke the refusal (the cut of entry 2 was not found)' % code)
        results.append((code, 'refusal notice', False))

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', default='zh,yue,wuu,ja')
    ap.add_argument('--plain', default='ar,hi,ko')
    ap.add_argument('--out', default=os.path.join(SW, 'check-config-fit'))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    base_ini = open(INI).read()
    notes, results = [], []
    try:
        for plain, langs in ((False, a.lang), (True, a.plain)):
            for code in [c for c in langs.split(',') if c]:
                set_language(base_ini, code)
                try: run(code, plain, a.out, notes, results)
                except Exception as e: notes.append('%s: %r' % (code, e)); results.append((code, 'driver', False))
    finally:
        stop()
        open(INI, 'w').write(base_ini)
    for code, what, ok in results: print('%-4s %-22s %s' % (code, what, 'ok' if ok else 'FAIL'))
    for n in notes: print('  ' + n)
    print('screenshots in', a.out)
    return 0 if results and all(ok for _, _, ok in results) else 1

if __name__ == '__main__':
    sys.exit(main())
