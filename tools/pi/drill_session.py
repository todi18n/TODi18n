#!/usr/bin/env python3
"""Plays the Drill Mode in ONE game session, in the order of the 2026-11-15 crash: Special Key 1-3, Reflex 1-3, Speed 1-3, repeated.
Screens are told apart by tesseract (strip title, dialogs); typing is ctl.py autotype. Start the game first:
  HOTD2_CTL=/tmp/tod.sock ./run.sh --drill        (Drill selection)       then:  ./drill_session.py [rounds]
Stops when the game dies (prints the core file / backtrace hint) or the screen does not change for 60 s."""
import subprocess, time, re, sys, os, json
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ocrlib
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get('DRILL_TMP', '/tmp')            # scratch dir (screenshots, log); set it when other sessions share this machine
SOCK = os.environ.get('DRILL_SOCK', TMP + '/tod.sock')  # the game's HOTD2_CTL socket
GAME_PID = int(os.environ.get('GAME_PID', 0))         # the game process of THIS session (else any process called tod)
CTL = [sys.executable, os.path.join(HERE, 'ctl.py'), '--sock', SOCK]
ORDER = [('SPECIAL', 1), ('SPECIAL', 2), ('SPECIAL', 3), ('REFLEX', 1), ('REFLEX', 2), ('REFLEX', 3), ('SPEED', 1), ('SPEED', 2), ('SPEED', 3)]
# (max seconds of typing, characters per second); Reflex 3 is graded by time in the air (A > 120 s): type 125 s, then stop
CAPS = {('REFLEX', 3): (125, 12), ('SPECIAL', 1): (60, 15), ('SPECIAL', 2): (90, 15), ('SPECIAL', 3): (120, 15), ('SPEED', 1): (120, 25), ('SPEED', 2): (150, 20), ('SPEED', 3): (120, 20)}
if os.environ.get('DRILL_ORDER'):   # e.g. DRILL_ORDER=SPEED:3 -> loop only that drill
    ORDER = [(a.split(':')[0], int(a.split(':')[1])) for a in os.environ['DRILL_ORDER'].split(',')]
HUMAN = ['--human'] if os.environ.get('HUMAN') == '1' else []   # HUMAN=1: human-like typing (typos, jitter, pauses) in every autotype call
LOG = open(TMP + '/session.log', 'a')
def log(*a):
    m = time.strftime('%H:%M:%S ') + ' '.join(str(x) for x in a)
    print(m, flush=True); LOG.write(m + '\n'); LOG.flush()
def ctl(*a, timeout=120):
    return subprocess.run(CTL + list(a), capture_output=True, text=True, timeout=timeout).stdout
def alive():
    if GAME_PID: return os.path.exists('/proc/%d' % GAME_PID) and open('/proc/%d/stat' % GAME_PID).read().split(')')[-1].split()[0] != 'Z'
    return subprocess.run(['pgrep', '-x', 'tod'], capture_output=True).returncode == 0
def state():
    try: return json.loads(ctl('state'))
    except Exception: return None
def ocr(im, psm=None):
    """Text of the screen, UPPERCASE without spaces (phrase checks: 'DRILLRESULT', 'ENTERKEY'); local OCR, see ocrlib."""
    return ocrlib.text(im)
def shot():
    ctl('shot', TMP + '/dr.png'); return Image.open(TMP + '/dr.png').convert('RGB')
def title(im):
    """The drill name on the strip ('SPECIAL KEY 1'), the yellow label above the film frame."""
    return ' '.join(l[4] for l in ocrlib.region(ocrlib.lines(im), 200, 78, 440, 125))
def kind(t):
    if re.search(r'FINAL|EXAM', t): return ('FINAL', 1)
    d = re.findall(r'[1-3]', t)
    k = 'SPECIAL' if re.search(r'SPEC|KEY', t) else 'REFLEX' if re.search(r'REFL|FLEX', t) else 'ACCURACY' if re.search(r'ACC|URAC|CURAC', t) else 'SPEED' if re.search(r'SPEED|PING|TYP', t) else None
    return (k, int(d[-1])) if k and d else None
sys.path.insert(0, HERE)
import gradetable
LAST = ({}, None)   # (grade table, passing letter) of the last intro page plan() read
GRADE = (sys.argv[3] if len(sys.argv) > 3 else os.environ.get('GRADE', 'A')).upper()   # A-E, or PASSING = the lowest grade above the red line

def plan(im, tgt, attempt=1):
    """Typing plan for the grade asked for, from the intro page's grade table. OVER n things -> stop at the counter n + margin; OVER n sec
    -> stop at the timer n + 2 s; UNDER (as fast as possible) -> type flat out until the drill ends. Returns (extra autotype args, max seconds)."""
    table, passing = gradetable.parse_table(im)
    want = passing if GRADE == 'PASSING' else GRADE
    row = None
    for L in 'ABCDE'[: 'ABCDE'.index(want) + 1][::-1] if want in 'ABCDE' else 'A':   # the wanted row, else the next better one that was read
        if L in table: row = table[L]; break
    log('grade table', table, 'passing', passing, '| wanted', GRADE, '->', want, 'row', row)
    global LAST
    LAST = (table, passing)
    cap = CAPS.get(tgt, (200, 20))[0]
    if row is None: return [], cap
    kind_, n, unit = row
    if kind_ == 'OVER' and unit.startswith('SEC'): return ['--stop-at-timer', str(int(n) + 2)], int(n) + 12
    # the counter counts every kill, the grade only some of them (Speed 2: Rank B+): each retry aims higher
    if kind_ == 'OVER': return ['--stop-at-counter', str(int(n) + 1 + (attempt - 1) * max(5, int(n) // 2))], 300
    return [], 300

def press(*k): ctl('press', *k)

def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    start = int(sys.argv[2]) if len(sys.argv) > 2 else 0   # ORDER index to resume at; the game must already show that drill's result book
    idx, played, nav, lastsig, lastchange, seen_book = start, start > 0, 0, None, time.time(), False
    stop_typing = start > 0
    total = start + rounds * len(ORDER) - (start % len(ORDER))
    while idx < total:
        if not alive():
            log('GAME GONE at target', ORDER[idx % len(ORDER)], 'index', idx); subprocess.run('ls -la %s/core* 2>&1 | head' % HERE, shell=True); return 1
        tgt = ORDER[idx % len(ORDER)]
        st = state()
        if st is None: time.sleep(1); continue
        if st['prompts'] and not stop_typing:
            played = True; seen_book = False
            ctl('autotype', '--cps', '12', '--seconds', '6', *HUMAN, timeout=60); lastchange = time.time(); continue
        im = shot(); t = ocr(im)
        sig = t[:80]
        if sig != lastsig: lastsig, lastchange = sig, time.time()
        if time.time() - lastchange > 60:
            im.save(TMP + '/stuck.png'); log('STUCK 60 s, screen text:', t[:200], '(/tmp/stuck.png)'); return 2
        if 'NAMEOK' in t or 'THISNAME' in t:
            log('name ok? -> YES'); press('up', 'enter'); time.sleep(2)
        elif (re.search(r'WORSTKEYS|DOYOUWANT|YOURWORST', t) and 'DRILLMOD' not in t):
            log('practice? -> NO'); press('enter'); time.sleep(3)
        elif ('DRILLRESULT' in t or 'NAMEENTRY' in t) and 'DRILLMOD' not in t:
            if played and not seen_book:
                seen_book = True; g = re.findall(r'\b([A-E])\s*GRADE', t); log('result book after', tgt, 'grade', g[:1], '| text:', t[:150]); im.save(TMP + '/book_%s_%d.png' % (tgt[0], tgt[1])); ctl('type', 'a'); time.sleep(0.5)
            press('enter'); time.sleep(2)
            if played and seen_book: pass
        elif 'RECORDS' in t and 'DRILL RESULT' not in t:
            log('records book -> escape'); press('escape'); time.sleep(2)
        elif 'DRILLMOD' in t or 'MODE' in t and 'ENTER' not in t:
            if played:
                played = False; idx += 1; nav = 0; log('finished', tgt, '- next', ORDER[idx % len(ORDER)] if idx < total else 'END')
                if idx >= total: break
                tgt = ORDER[idx % len(ORDER)]
            ti = title(im); got = kind(ti)
            if got == tgt: log('strip on', ti.strip(), '-> enter'); press('enter'); time.sleep(3); nav = 0
            else: nav += 1; press('right' if nav <= 14 else 'left'); time.sleep(0.8)
        elif 'ENTERKEY' in t or 'START' in t:
            log('intro page', t[:90]); press('enter'); stop_typing = False
            extra, cap = plan(im, tgt); cps = CAPS.get(tgt, (200, 20))[1]
            log('autotype', extra, 'max', cap, 's')
            p = subprocess.Popen(CTL + ['autotype', '--cps', str(cps), '--seconds', str(cap)] + extra + HUMAN, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            t0 = time.time(); time.sleep(8)
            while p.poll() is None and time.time() - t0 < cap + 5:
                im2 = shot(); t2 = ocr(im2)
                if 'DRILLISOVER' in t2 or 'DRILLRESULT' in t2 or 'RANKINGREPORT' in t2:
                    break
                time.sleep(1)
            if p.poll() is None: p.terminate()
            played = True; seen_book = False; stop_typing = True; lastchange = time.time(); log('drill over after %ds' % (time.time() - t0), tgt)
        else:
            time.sleep(2)
    log('ALL DONE, no crash,', total, 'drills')
    return 0
if __name__ == '__main__':
    sys.exit(main())
