#!/usr/bin/env python3
"""Drill Mode from a CLEAN save: play every drill to its PASSING grade, in unlock order, until all 13 are done.
Tries the unfinished drills in order (SK1-3, Reflex 1-3, Speed 1-3, Accuracy 1-3, Final Exam); a drill that does not open (still the strip after
ENTER) is locked and skipped; every pass that unlocks something restarts the scan at the first unfinished drill. A drill that was played but
did not reach the passing grade is retried (MAX_TRIES). Start the game at the Drill selection first (--drill), env: DRILL_SOCK, DRILL_TMP, GAME_PID, HUMAN=1.
  ./drill_chain.py"""
import sys, os, re, time
import drill_session as D
from PIL import Image
D.GRADE = 'PASSING'
ALL = [('SPECIAL', 1), ('SPECIAL', 2), ('SPECIAL', 3), ('REFLEX', 1), ('REFLEX', 2), ('REFLEX', 3), ('SPEED', 1), ('SPEED', 2), ('SPEED', 3),
       ('ACCURACY', 1), ('ACCURACY', 2), ('ACCURACY', 3), ('FINAL', 1)]
MAX_TRIES = int(os.environ.get('MAX_TRIES', 6))
BOOK_ROWS = [340, 362, 384, 406, 428]   # y of the grade rows A-E in the result book; the current result's row has a red box

def book_grade(im):
    """Letter of the red-boxed grade row of a result book image."""
    ys = [y for y in range(325, 445) for x in range(112, 300, 4) if (lambda p: p[0] > 170 and p[1] < 80 and p[2] < 80)(im.getpixel((x, y)))]
    if not ys: return None
    cy = sum(ys) / len(ys)
    return 'ABCDE'[min(range(5), key=lambda i: abs(BOOK_ROWS[i] - cy))]

def main():
    if os.environ.get('LANGUAGE_NAME'):   # start from the game's boot: pick the language in the Options menu, end on the Drill selection
        import drill_boot; drill_boot.boot_to_drill_menu(os.environ['LANGUAGE_NAME'])
    done = {tuple([a.split(':')[0], int(a.split(':')[1])]) for a in os.environ.get('DONE', '').split(',') if a}   # DONE=SPECIAL:1,SPECIAL:2 resumes
    pending, locked, tries, results = [d for d in ALL if d not in done], set(), {}, {}
    pi, nav, played, seen_book, stop_typing, lastsig, lastchange, passed = 0, 0, False, False, True, None, time.time(), None   # never type outside an intro page's own autotype
    cur = None
    lastpress = (None, 0)
    while pending:
        if not D.alive(): D.log('GAME GONE, pending', pending, 'results', results); return 1
        st = D.state()
        if st is None: time.sleep(1); continue
        if st['prompts'] and not stop_typing:
            played = True; D.ctl('autotype', '--cps', '12', '--seconds', '6', *D.HUMAN, timeout=60); lastchange = time.time(); continue
        im = D.shot(); t = D.ocr(im)
        if t[:80] != lastsig: lastsig, lastchange = t[:80], time.time()
        if time.time() - lastchange > 90:
            im.save(D.TMP + '/stuck.png'); D.log('STUCK 90 s:', t[:200]); return 2
        sig = t[:50]
        if os.environ.get('DEBUG'): D.log('SCREEN', t[:70])
        if sig == lastpress[0] and time.time() - lastpress[1] < 12 and any(k in t for k in ('NAMEOK', 'THISNAME', 'WORSTKEYS', 'DOYOUWANT', 'DRILLRESULT', 'NAMEENTRY')) and 'DRILLMOD' not in t:
            time.sleep(1); continue   # we already answered this very screen: wait for it to change, a second ENTER would land on the drill strip
        if any(k in t for k in ('NAMEOK', 'THISNAME', 'WORSTKEYS', 'DOYOUWANT', 'DRILLRESULT', 'NAMEENTRY')) and 'DRILLMOD' not in t: lastpress = (sig, time.time())
        if 'NAMEOK' in t or 'THISNAME' in t: D.press('up', 'enter'); time.sleep(2)
        elif (re.search(r'WORSTKEYS|DOYOUWANT|YOURWORST', t) and 'DRILLMOD' not in t): D.press('enter'); time.sleep(3)
        elif ('DRILLRESULT' in t or 'NAMEENTRY' in t) and 'DRILLMOD' not in t:
            if played and not seen_book:
                seen_book = True; g = book_grade(im); table, passing = D.LAST
                passing = passing or 'C'   # resumed on a result page: no intro page was read
                if cur is None:
                    cur = D.kind(' '.join(l[4] for l in D.ocrlib.region(D.ocrlib.lines(im), 330, 30, 520, 60))) or ALL[0]
                passed = g is not None and passing is not None and g <= passing
                results[cur] = g; im.save(D.TMP + '/book_%s_%d.png' % cur)
                D.log('RESULT', cur, 'grade', g, 'passing', passing, '->', 'PASSED' if passed else 'not passed'); D.ctl('type', 'a'); time.sleep(0.5)
            D.press('enter'); time.sleep(2)
        elif 'RECORDS' in t and 'DRILL RESULT' not in t: D.press('escape'); time.sleep(2)
        elif 'DRILLMOD' in t or 'MODE' in t and 'ENTER' not in t:
            if played:
                played = False; stop_typing = True
                if passed: (pending.remove(cur) if cur in pending else None); locked.clear(); pi = 0; D.log('done', cur, '- left:', len(pending))
                elif tries.get(cur, 0) >= MAX_TRIES: D.log('GIVING UP on', cur, 'after', MAX_TRIES, 'tries'); (pending.remove(cur) if cur in pending else None); results[cur] = results.get(cur) or 'FAILED'
                if not pending: break
            if all(p in locked for p in pending): D.log('NOTHING LEFT TO UNLOCK, pending', pending, 'results', results); return 3
            while pending[pi % len(pending)] in locked: pi += 1
            tgt = pending[pi % len(pending)]
            got = D.kind(D.title(im)); D.log('STRIP title', repr(D.title(im)), 'got', got, 'want', tgt, 'nav', nav, 'played', played, 'passed', passed, 'cur', cur)
            if got == tgt:
                D.press('enter'); time.sleep(3); nav = 0
                t2 = D.ocr(D.shot())
                if not ('ENTERKEY' in t2 or 'START' in t2 or 'DRILLMOD' not in t2):
                    D.log(tgt, 'is locked'); locked.add(tgt); pi += 1
                else: cur = tgt; D.log('opening', tgt)
            else:
                nav += 1
                if nav > 16: D.log('could not reach', tgt, '- treating as locked'); locked.add(tgt); pi += 1; nav = 0
                else: D.log('press right'); D.press('right'); time.sleep(0.8)
        elif 'ENTERKEY' in t or 'START' in t:
            head = D.kind(' '.join(l[4] for l in D.ocrlib.region(D.ocrlib.lines(im), 60, 55, 420, 100)))   # which drill this intro page is for
            if head: cur = head
            tries[cur] = tries.get(cur, 0) + 1; D.log('intro of', cur, 'try', tries[cur]); D.press('enter'); stop_typing = False
            extra, cap = D.plan(im, cur, tries[cur]); cps = D.CAPS.get(cur, (200, 20))[1]
            D.log('autotype', extra, 'max', cap, 's')
            p = D.subprocess.Popen(D.CTL + ['autotype', '--cps', str(cps), '--seconds', str(cap)] + extra + D.HUMAN, stdout=D.subprocess.DEVNULL, stderr=D.subprocess.DEVNULL)
            t0 = time.time(); time.sleep(8)
            while p.poll() is None and time.time() - t0 < cap + 5:
                t2 = D.ocr(D.shot())
                if 'DRILLISOVER' in t2 or 'DRILLRESULT' in t2 or 'RANKINGREPORT' in t2: break
                time.sleep(1)
            if p.poll() is None: p.terminate()
            played = True; seen_book = False; stop_typing = True; lastchange = time.time(); D.log('drill over after %ds' % (time.time() - t0), cur)
        else: time.sleep(2)
    D.log('ALL DRILLS DONE', results); return 0
if __name__ == '__main__': sys.exit(main())
