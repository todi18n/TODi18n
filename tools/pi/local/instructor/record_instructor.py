#!/usr/bin/env python3
"""Records which motion ids the ORIGINAL Typing of the Dead plays for the tutorial instructor, per lesson, with real voice audio.
Needs a session environment (tools/pi/local/session/env.sh: SW, SD_ORIG, WINE_BIN ...) and the xvenv python (Xlib, PIL):
  . tools/pi/local/session/env.sh; $PY -I tools/pi/local/instructor/record_instructor.py [--budget SEC] [LESSON ...]   (lessons 1..5, default all)
What it does, per lesson (a fresh original each time so state is clean):
  1. sets voicesound=10 in the private install's todi18n.ini and Wine Audio=pulse in the private prefix (the voice stream only reports
     "playing" when the sound system initialised; without it the gesture branch of Todus 0x49C2D0 never runs)
  2. starts the original, skips the logos, opens Tutorial mode, and pokes the lesson progress bytes (0xA3C95A..D) so all 5 lessons are open
  3. starts sampler.py (reads the lesson controller's motion id from process memory) and enters the lesson
  4. types what it can (lit key / blue Shift read from screenshots, Enter on skippable pages) for --budget seconds
  5. writes <SW>/rec/lessonN.log and prints a table: motion id -> count, plus the ids outside the rule {3EB 3EC 3EE 3EF 3F0 3F1 3F2 | 3F3 3F4}
Zombie drills (letters on tiles) and the free-key lessons are not typed (no tile reader yet): the log then covers menus, lecture and the pages
that run before the first untyped prompt. Never uses pkill -f."""
import os, shutil, sys, time, struct, subprocess, signal, collections, re
from PIL import Image, ImageChops, ImageStat
from Xlib import X, XK, display
from Xlib.ext import xtest

SW = os.environ['SW']; D = os.environ['SD_ORIG']; S = os.environ['S']; SR = os.environ['SR']
HERE = os.path.dirname(os.path.abspath(__file__))
SESS = os.path.join(SR, 'tools/pi/local/session')
REC = os.path.join(SW, 'rec'); os.makedirs(REC, exist_ok=True)
AUTOTYPE = '--no-autotype' not in sys.argv
EXPECT = {0x3EB, 0x3EC, 0x3EE, 0x3EF, 0x3F0, 0x3F1, 0x3F2, 0x3F3, 0x3F4}

def sh(cmd, **kw): return subprocess.run(cmd, shell=True, executable='/bin/bash', **kw)
def shot(p=None):
    p = p or f'{REC}/nav.png'
    subprocess.run(['import', '-window', 'root', '-crop', '640x480+0+0', p], env={'DISPLAY': D, 'PATH': '/usr/bin:/bin'}, check=True)
    return Image.open(p).convert('RGB')
def diff(a, b, box): return sum(ImageStat.Stat(ImageChops.difference(a.crop(box), b.crop(box))).mean) / 3
MENU = Image.open(f'{HERE}/menu_ref.png').convert('RGB'); SELECT = Image.open(f'{HERE}/select_ref.png').convert('RGB')
def at_menu(im): return diff(im, MENU, (0, 0, 640, 100)) < 6 and diff(im, MENU, (200, 340, 440, 420)) < 12
def at_select(im): return diff(im, SELECT, (150, 30, 500, 90)) < 8

xd = None
def tap(name_or_ch, shift=False, hold=0.25, shname='Shift_L'):
    global xd
    if xd is None: xd = display.Display(D)
    d = xd
    if len(name_or_ch) > 1: c = d.keysym_to_keycode(XK.string_to_keysym(name_or_ch)); need = False
    else:
        c = need = None
        for code, idx in d.keysym_to_keycodes(ord(name_or_ch)):
            if idx in (0, 1): c, need = code, idx == 1; break
    sh_ = shift or need
    SH = d.keysym_to_keycode(XK.string_to_keysym(shname))
    if sh_: xtest.fake_input(d, X.KeyPress, SH); d.sync(); time.sleep(.05)
    xtest.fake_input(d, X.KeyPress, c); d.sync(); time.sleep(hold)
    xtest.fake_input(d, X.KeyRelease, c)
    if sh_: xtest.fake_input(d, X.KeyRelease, SH)
    d.sync(); time.sleep(.1)

# --- screen reading, as tools/pi/local/tutorial_run_original.py (lesson 1 layout of the laptop keyboard)
ROWS = {320: [('`', 92), ('1', 124), ('2', 157), ('3', 189), ('4', 221), ('5', 254), ('6', 286), ('7', 319), ('8', 351), ('9', 384), ('0', 416), ('-', 449), ('=', 481), ('\\', 514)],
        352: [('q', 140), ('w', 174), ('e', 206), ('r', 238), ('t', 271), ('y', 303), ('u', 336), ('i', 368), ('o', 401), ('p', 433), ('[', 466), (']', 498)],
        384: [('a', 148), ('s', 180), ('d', 212), ('f', 245), ('g', 277), ('h', 310), ('j', 342), ('k', 374), ('l', 407), (';', 439), ("'", 472)],
        416: [('z', 166), ('x', 198), ('c', 231), ('v', 263), ('b', 295), ('n', 328), ('m', 360), (',', 393), ('.', 425), ('/', 458)]}
def blobs(im):
    pts = [(x, y) for y in range(305, 470, 2) for x in range(70, 570, 2) if (lambda p: p[0] > 225 and p[1] > 225 and p[2] < 150)(im.getpixel((x, y)))]
    cl = []
    for p in pts:
        for c in cl:
            if abs(c[0][0] - p[0]) < 24 and abs(c[0][1] - p[1]) < 14: c.append(p); break
        else: cl.append([p])
    return [(sum(p[0] for p in c) / len(c), sum(p[1] for p in c) / len(c)) for c in cl if len(c) >= 12]
def key_at(x, y):
    best = None
    for ry, row in ROWS.items():
        if abs(ry - y) < 16:
            for ch, kx in row:
                if abs(kx - x) < 17 and (best is None or abs(kx - x) < best[0]): best = (abs(kx - x), ch)
    return best[1] if best else None
def blue(im, x0, x1): return sum(1 for y in range(405, 428, 3) for x in range(x0, x1, 3) if im.getpixel((x, y))[2] > 200 and im.getpixel((x, y))[0] < 120)

def start_original():
    global xd
    xd = None  # the X connection dies with the Xephyr of the previous run
    sh(f'. {SESS}/env.sh; {SESS}/stop.sh >/dev/null 2>&1; sleep 2')
    ini = f'{SW}/winstall/todi18n.ini'
    t = open(ini).read(); t = re.sub(r'^voicesound=\d+', 'voicesound=10', t, flags=re.M)
    if AUTOTYPE:  # the warp/autotype build of todpatch (~/tod-work/install-warp): the game types the open word boxes itself
        exe = f'{SW}/winstall/Todus.exe'
        if not os.path.exists(exe + '.big'): shutil.copy(exe, exe + '.big')
        shutil.copy(os.path.expanduser('~/tod-work/install-warp/Todus.exe'), exe)
        t = re.sub(r'^(warp|autotype)=\d+\n', '', t, flags=re.M).replace('[todi18n]', '[todi18n]\nwarp=1\nautotype=1', 1)
    open(ini, 'w').write(t)
    sh(f'. {SESS}/env.sh; export PATH=$WINE_BIN:$PATH; wine reg add "HKCU\\Software\\Wine\\Drivers" /v Audio /t REG_SZ /d pulse /f >/dev/null 2>&1; wineserver -w')
    sh(f'. {SESS}/env.sh; {SESS}/start_original.sh >/dev/null 2>&1')
    pid = None
    for p in subprocess.check_output(['pgrep', '-x', 'Todus.exe']).split():
        try:
            if f'TOD_SESSION={S}'.encode() in open(f'/proc/{int(p)}/environ', 'rb').read().split(b'\0'): pid = int(p)
        except OSError: pass
    return pid
def poke(pid, addr, data):
    with open(f'/proc/{pid}/mem', 'r+b', buffering=0) as f: f.seek(addr); f.write(data)
def u32(pid, a):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as f: f.seek(a); return struct.unpack('<I', f.read(4))[0]
def to_select(pid, timeout=180):
    t0 = time.time(); poked = False
    while time.time() - t0 < timeout:
        im = shot()
        if at_select(im): return True
        if at_menu(im):
            if not poked: poke(pid, 0xA3C95A, bytes([5, 5, 5, 5])); poked = True
            tap('Down'); tap('Down'); time.sleep(.5); tap('Return'); time.sleep(5); continue
        tap('Return'); time.sleep(2.5)
    return False

def drive(budget, mark, lesson=0):
    """types what is readable for `budget` seconds; Enter on a silent screen every 12 s (skippable pages, set menu entries)."""
    t0 = time.time(); lastact = time.time(); typed = 0
    while time.time() - t0 < budget:
        im = shot()
        bl, br = blue(im, 85, 145), blue(im, 480, 550)
        keys = sorted({key_at(x, y) for x, y in blobs(im)} - {None})
        if bl > 10 or br > 10:
            nm = 'Shift_L' if bl > br else 'Shift_R'
            if len(keys) == 1: tap(keys[0], shift=True, shname=nm)
            else: tap(nm)
            typed += 1; lastact = time.time(); time.sleep(1.0); continue
        if len(keys) == 1:
            tap(keys[0]); typed += 1; lastact = time.time(); time.sleep(.6); continue
        if lesson == 3 and time.time() - lastact > 3:  # the random-key drill asks one of the registered keys: try them in turn
            tap('asdf'[typed % 4]); typed += 1; lastact = time.time() - 9; continue
        if time.time() - lastact > 12:
            tap('Return'); lastact = time.time()
        time.sleep(.5)
    mark(f'driver done: typed {typed} keys in {int(time.time()-t0)} s')

def wait_for(pred, timeout, what):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if pred(shot()): return True
        time.sleep(1)
    print('timeout waiting for', what); return False
def green_menu(im): return sum(1 for x in range(260, 500, 40) if im.getpixel((x, 105))[1] > 240 and im.getpixel((x, 105))[0] < 60) >= 4  # the highlighted first row of the lesson 5 menu
def preamble(lesson, mark):
    """the inputs a lesson needs before its drill"""
    if lesson == 5:  # FREE WORDS TRAINING: START TRAINING is the 5th row
        if wait_for(green_menu, 90, 'the Lesson 5 menu'):
            time.sleep(4)
            for _ in range(4): tap('Down'); time.sleep(.5)
            tap('Return'); mark('lesson 5: START TRAINING')
    if lesson == 3:  # key registration: register 4 keys, Enter, START TRAINING
        time.sleep(35)
        for ch in 'asdf': tap(ch); time.sleep(.8)
        tap('Return'); time.sleep(2); tap('Return'); mark('lesson 3: START TRAINING with keys asdf')

def record(lesson, budget):
    log = f'{REC}/lesson{lesson}.log'
    if os.path.exists(log): os.remove(log)
    pid = start_original()
    if not pid: print('original did not start'); return None
    time.sleep(8)
    if not to_select(pid): print('lesson', lesson, ': could not reach the lesson select'); return None
    for _ in range(lesson - 1): tap('Right'); time.sleep(1)
    smp = subprocess.Popen([sys.executable, '-I', f'{HERE}/sampler.py', str(pid), log])
    def mark(s):
        with open(log, 'a') as f: f.write(f'# {time.time():.0f} {s}\n')
    mark(f'lesson {lesson} start; sound system {u32(pid, 0x878A20):x}')
    tap('Return'); time.sleep(15)
    preamble(lesson, mark)
    drive(budget, mark, lesson)
    smp.send_signal(signal.SIGTERM); smp.wait()
    sh(f'. {SESS}/env.sh; {SESS}/stop.sh >/dev/null 2>&1')
    return log

def summarize(lesson, log):
    ids = collections.Counter()
    for l in open(log):
        m = re.search(r'motion ([0-9a-f]+) \(\d+\) animframe .* type (\d+)', l)
        if m and 0x3EB <= int(m.group(1), 16) <= 0x3F4: ids[int(m.group(1), 16)] += 1
    print(f'\nLesson {lesson}: instructor motion starts (ids 0x3EB..0x3F4; other actors, e.g. zombies and the thief, are ignored)')
    for k in sorted(ids): print(f'  0x{k:X} ({k}): {ids[k]}' + ('' if k in EXPECT else '   <-- outside the rule'))
    return ids

if __name__ == '__main__':
    args = sys.argv[1:]; budget = 240
    if '--budget' in args: i = args.index('--budget'); budget = int(args[i + 1]); del args[i:i + 2]
    lessons = [int(a) for a in args] or [1, 2, 3, 4, 5]
    allids = {}
    for L in lessons:
        log = record(L, budget)
        if log: allids[L] = summarize(L, log)
    # sound makes the game start ~20 s slower (Wine's audio driver probing); leave the private prefix with audio disabled again, as it was
    sh(f'. {SESS}/env.sh; export PATH=$WINE_BIN:$PATH; wine reg add "HKCU\\Software\\Wine\\Drivers" /v Audio /t REG_SZ /d "" /f >/dev/null 2>&1; wineserver -w')
