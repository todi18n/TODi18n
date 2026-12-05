#!/usr/bin/env python3
"""Local (laptop) driver for the original TOD under the portable Wine in ~/tod-work, on a NESTED X display.

  ~/tod-work/xvenv/bin/python -I local_arcade_capture.py OUTDIR SECONDS [--start]

The game runs in Xephyr (:7, see ~/tod-work/README-UNINSTALL.md), so keys sent here (python-xlib XTEST, see xkeys.py)
and screenshots (ImageMagick `import -display :7`) never touch the user's own keyboard, focus or screen.

--pause-file F: no typing while the file F exists (touch it to watch, rm it to go on).
--pause-at-skip N:DELAY: with --pause-file, create that file DELAY s after the N-th skipped cut scene.
--skip-singles-after T: do not type single-letter prompts after T seconds (to time thrown axes).
--start: Return on the device dialog / title / the two select screens (Arcade = Story Mode, first entry).
Always: presses Return whenever the orange "Press the Enter key to skip" hint is on screen (as todi18n skipper.py),
types every open word (single letters first), logs word sets to OUTDIR/log.jsonl, and screenshots single-letter
pickups (+0.25/+1/+2 s) and every 3 s. Words come from /proc/PID/mem via todi18n's curword.Game."""
import io, json, os, subprocess, sys, threading, time
sys.path.insert(0, os.path.expanduser('~/projects/todi18n/wine'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
from curword import Game
from xkeys import Keys

DISP = os.environ.get('TOD_DISPLAY', ':7')
out = sys.argv[1]; secs = float(sys.argv[2]); os.makedirs(out, exist_ok=True)
keys = Keys(DISP)


def grab():
    png = subprocess.run(['import', '-display', DISP, '-window', 'root', 'png:-'], capture_output=True).stdout
    return Image.open(io.BytesIO(png)).convert('RGB') if png else None


def shot(name):
    subprocess.Popen(f'import -display {DISP} -window root {out}/{name}.png', shell=True)


def hint_shown():
    """Orange hint pixels in the top right of the game picture (skipper.py colour rule, scaled for 1024x768)."""
    png = subprocess.run(['import', '-display', DISP, '-window', 'root', '-crop', '724x150+300+0', '+repage', 'png:-'],
                         capture_output=True).stdout
    if not png: return False
    px = Image.open(io.BytesIO(png)).convert('RGB').tobytes()
    return sum(1 for i in range(0, len(px), 3) if px[i] > 200 and 120 < px[i + 1] < 200 and px[i + 2] < 90) >= 60


def in_play():
    """The 'PRESS ENTER KEY / CREDIT(S)' text at the bottom right is on screen in play and in cut scenes, never on
    the title, mode select or chapter select screens (the title's own text is centred). The box is right of the chapter select's white paper banner (x < 476), which a wider box counted as play and ended --start there."""
    png = subprocess.run(['import', '-display', DISP, '-window', 'root', '-crop', '90x40+485+415', '+repage', 'png:-'],
                         capture_output=True).stdout
    if not png: return False
    px = Image.open(io.BytesIO(png)).convert('RGB').tobytes()
    return sum(1 for i in range(0, len(px), 3) if px[i] > 220 and px[i + 1] > 220 and px[i + 2] > 220) >= 120


g = Game()
if '--start' in sys.argv:
    # Return every 2 s until two checks in a row see the in-play text (never press Return in play: it joins player 2)
    seen_play = 0; t_start = time.time()
    while seen_play < 2 and time.time() - t_start < 120:
        if in_play(): seen_play += 1; time.sleep(0.5); continue
        seen_play = 0
        keys.tap('Return'); time.sleep(1)
t0 = time.time(); log = open(out + '/log.jsonl', 'w'); sent = {}; last = None; pend = []
lastperiodic = 0; n = 0; skips = 0; seen = set(); stop_at = 0; lock = None; lastsent = {}
logl = threading.Lock()


def skipper():
    """Own thread + own X connection: the slow screen grab must not delay the word polling below."""
    global skips
    k2 = Keys(DISP)
    while time.time() - t0 < secs:
        if hint_shown():
            k2.tap('Return'); skips += 1
            if '--pause-at-skip' in sys.argv:  # N:DELAY -> create the --pause-file DELAY s after the N-th skip
                n_, d_ = sys.argv[sys.argv.index('--pause-at-skip') + 1].split(':')
                if skips == int(n_) and '--pause-file' in sys.argv:
                    pf = sys.argv[sys.argv.index('--pause-file') + 1]
                    threading.Timer(float(d_), lambda: open(pf, 'w').close()).start()
            with logl: log.write(json.dumps(dict(t=round(time.time() - t0, 2), skip=skips)) + '\n'); log.flush()
            time.sleep(1.0)
        else:
            time.sleep(0.2)


threading.Thread(target=skipper, daemon=True).start()
while time.time() - t0 < secs:
    now = time.time(); t = now - t0
    ws = g.words(); k = [(w.text, w.typed) for w in ws]
    if k != last:
        try: rank = g.u32(0xa39bd6) & 0xFFFF   # TOD's rank (the port's World::rank); thrown axes fly at table[rank] units/frame
        except Exception: rank = -1
        with logl: log.write(json.dumps(dict(t=round(t, 2), rank=rank, words=[[w.text, w.typed] for w in ws])) + '\n'); log.flush()
        last = k
    for w in ws:
        if len(w.text) == 1 and w.obj not in seen:
            seen.add(w.obj); shot('%03d_appear_%s' % (n, w.text)); n += 1
    # --pause-file F: while F exists nothing is typed (words are still logged, shots still taken), to watch enemies
    # that the autoplay would otherwise kill at once (thrown axes, ...)
    if '--pause-file' in sys.argv and os.path.exists(sys.argv[sys.argv.index('--pause-file') + 1]):
        time.sleep(0.05); continue
    # One character per iteration, then re-read the boxes: a single-letter pickup that appears while a long word is
    # being typed is seen within ~0.1 s instead of after the whole word. A word that is already started
    # (typed > 0) must be finished first, the game locks on it.
    started = [w for w in ws if 0 < w.typed < len(w.text)]
    if started:
        lock = (started[0].obj, now)
    elif lock and now - lock[1] < 0.8 and not any(w.obj == lock[0] for w in ws):
        # a started word can vanish from the list for a frame or two; typing anything else now would be a MISS
        time.sleep(0.02); continue
    else:
        lock = None
    todo = started or sorted([w for w in ws if w.typed < len(w.text)], key=lambda w: (len(w.text), w.slot))
    # --skip-singles-after T: from T s on single-letter prompts (thrown axes) are left alone; their lifetime in log.jsonl
    # is the flight time (a letter that vanishes untyped hit the player)
    if '--skip-singles-after' in sys.argv and t > float(sys.argv[sys.argv.index('--skip-singles-after') + 1]) and not started:
        todo = [w for w in todo if len(w.text) > 1]
    if todo:
        w = todo[0]
        ls = lastsent.get(w.obj)
        if ls and ls[0] == w.typed and now - ls[1] < 0.15:
            time.sleep(0.01); continue   # the game has not counted the last key yet
        keys.type(w.text[w.typed]); lastsent[w.obj] = (w.typed, time.time())
        if w.typed == 0 and w.obj not in sent:
            sent[w.obj] = (w.text, now)
            if len(w.text) == 1:
                if '--stop-after-pickup' in sys.argv and not stop_at: stop_at = now + 3.5
                pend += [(now + d, '%03d_after_%s_%d' % (n, w.text, int(d * 100))) for d in (0.25, 1.0, 2.0)]; n += 1
    if stop_at and now > stop_at: break
    for p in list(pend):
        if now >= p[0]:
            shot(p[1]); pend.remove(p)
    # --fast-from SECONDS: from then on a screenshot every 0.5 s (named by tenths of a second)
    fast = float(sys.argv[sys.argv.index('--fast-from') + 1]) if '--fast-from' in sys.argv else 1e9
    if now - lastperiodic > (0.5 if t >= fast else 3):
        shot('p%03d' % int(t) if t < fast else 'f%05d' % int(t * 10)); lastperiodic = now
    time.sleep(0.02)
