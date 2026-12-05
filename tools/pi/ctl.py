#!/usr/bin/env python3
"""Client of the play test control socket (HOTD2_CTL=/path/sock, src/port/tools/ctl_server.h). Runs on the machine
that runs the game (stdlib only).

  ctl.py [--sock PATH] state                  JSON line: frame, mode, typing prompts, stats, last screenshot result
  ctl.py press enter down down ...            menu keys (up down left right enter escape space backspace), 0.2 s apart
  ctl.py type TEXT                            characters through the typing queue
  ctl.py key CODE [shift] [altgr]             a physical key press (USB usage, 4 = A ... 29 = Z), read like the keyboard's; ostext TEXT = an OS text event
  ctl.py shot FILE.png                        screenshot of the frame on screen (waits until it is written)
  ctl.py autotype [--cps 8] [--seconds 60] [--stop-when EXPR] [--human [--typo-rate 0.03] [--seed N]] [--stop-at-counter N] [--stop-at-timer SEC]
                                              types the selected (else first) prompt, one character at a time
EXAMPLES: ctl.py autotype --seconds 120 --stop-when "s['results']"
"""
import argparse, json, os, random, re, socket, subprocess, sys, threading, time

def connect(path):
    s = socket.socket(socket.AF_UNIX)
    s.connect(path)
    return s

class Ctl:
    def __init__(self, path):
        self.sock = connect(path)
        self.buf = b''
    def call(self, line):
        self.sock.sendall(line.encode() + b'\n')
        while b'\n' not in self.buf:
            d = self.sock.recv(65536)
            if not d:
                raise SystemExit('game closed the control socket')
            self.buf += d
        out, self.buf = self.buf.split(b'\n', 1)
        return out.decode()
    def state(self):
        return json.loads(self.call('state'))

def next_char(s):
    """The character the game wants next: the selected prompt, else the first one that is not waiting."""
    civ = {p['text'] for p in s['prompts'] if p.get('civilian')}   # Reflex 2: a citizen's word must never be completed
    ok = [p for p in s['prompts'] if not p.get('civilian') and p['text'] not in civ]   # (the drill's own 'current word' entry has no flag: match by text)
    if any(p.get('quiz') for p in ok):   # a boss quiz: only the right answer may be typed (the wrong heads cost life), like HOTD2_AUTOTYPE
        ok = [p for p in ok if p.get('right')]
    cand = [p for p in ok if p['selected']] or [p for p in ok if not p['waiting']]
    for p in cand:
        t, i = p['text'], p['progress']
        while i < len(t) and t[i] == ' ':
            i += 1
        if i < len(t):
            return t[i]
    return None

def read_hud(path):
    """(timer seconds, counter) of a screenshot via the local OCR (ocrlib); either may be None. Only the top strip is read (fast, little CPU)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import ocrlib
    from PIL import Image
    ox = 120
    ls = [(x + ox, y, w, h, t) for x, y, w, h, t in ocrlib.lines(Image.open(path).crop((ox, 0, 520, 130)))]
    return ocrlib.timer(ls), ocrlib.counter(ls)

class CounterWatch(threading.Thread):
    """Own socket connection: screenshot + OCR in a loop (only the readout asked for); .timers / .counters = recent readings, newest last."""
    def __init__(self, sock, timer=False, counter=False):
        super().__init__(daemon=True)
        self.rejected = 0
        self.c, self.timer, self.counter, self.timers, self.counters, self.path = Ctl(sock), timer, counter, [], [], os.path.join(os.environ.get('DRILL_TMP', '/tmp'), 'ctr_full.png')
    def run(self):
        while True:
            try:
                self.c.call('shot ' + self.path)
                t0 = time.time()
                while time.time() - t0 < 5 and not self.c.state()['shot'].startswith('saved'):
                    time.sleep(0.03)
                tv, cv = read_hud(self.path)
                last = self.timers[-1] if self.timers else 0
                if self.timer and tv is not None and last - 1 <= tv <= last + 25: self.timers = (self.timers + [tv])[-4:]   # it only counts up
                lastc = self.counters[-1] if self.counters else 0
                if self.counter and cv is not None:
                    if lastc - 3 <= cv <= lastc + 15 or self.rejected >= 4:   # a misread ('009' -> '600') jumps; real counts move slowly; 4 rejects in a row = resync
                        self.counters = (self.counters + [cv])[-4:]; self.rejected = 0
                    else: self.rejected += 1
                time.sleep(0.4)   # leave the CPU to the game: the typing speed decides the rank (Speed 2 ends below rank C-)
            except Exception:
                return
    def counter_reached(self, n):
        return len(self.counters) >= 2 and self.counters[-1] >= n and self.counters[-2] >= n
    def timer_reached(self, sec):
        return bool(self.timers) and self.timers[-1] >= sec

ROWS = ['qwertyuiop', 'asdfghjkl', 'zxcvbnm']
def neighbour(ch):
    """A key beside ch on a QWERTY keyboard (same case), or ch itself when it is not a letter."""
    low = ch.lower()
    for r in ROWS:
        i = r.find(low)
        if i >= 0:
            c = r[max(0, i - 1)] if i == len(r) - 1 or random.random() < 0.5 and i > 0 else r[i + 1]
            return c.upper() if ch.isupper() else c
    return ch

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--sock', default=os.environ.get('HOTD2_CTL', os.path.expanduser('~/h2bench/hotd2.ctl')))
    ap.add_argument('cmd')
    ap.add_argument('args', nargs='*')
    ap.add_argument('--cps', type=float, default=8.0)
    ap.add_argument('--seconds', type=float, default=60.0)
    ap.add_argument('--stop-when', default='')
    ap.add_argument('--stop-at-counter', type=int, default=0, help='autotype: stop when the counter at the top of the screen (OCR, needs tesseract + PIL) reads at least N on two readings in a row - for drills that only end on damage, e.g. Speed 2')
    ap.add_argument('--stop-at-timer', type=float, default=0, help='autotype: stop when the drill timer at the top (00m,12s,11) reads at least SEC seconds - for "OVER n sec" drills, e.g. Reflex 3')
    ap.add_argument('--human', action='store_true', help='autotype: human-like typing - jittered key delays, occasional pauses, wrong keys next to the right one (off = constant speed, never a typo)')
    ap.add_argument('--typo-rate', type=float, default=0.03, help='autotype --human: chance per character of hitting a neighbouring key instead')
    ap.add_argument('--seed', type=int, default=None, help='autotype --human: random seed (repeatable runs)')
    ap.add_argument('--stop-after-sections', type=int, default=0, help='autotype: stop after N section changes following the first prompt')
    ap.add_argument('--shot-every', type=float, default=0, help='autotype: extra screenshot every N seconds (needs --shots)')
    ap.add_argument('--log', default='', help='autotype: JSON-lines log of prompts seen, section changes, lives, errors')
    ap.add_argument('--shots', default='', help='autotype: directory for a screenshot at the first prompt and at every section change')
    a = ap.parse_args()
    c = Ctl(a.sock)
    if a.cmd == 'state':
        print(json.dumps(c.state()))
    elif a.cmd == 'press':
        for k in a.args:
            print(k, c.call('press ' + k))
            time.sleep(0.2)
    elif a.cmd == 'type':
        print(c.call('type ' + ' '.join(a.args)))
    elif a.cmd in ('key', 'ostext'):  # key USB-USAGE [shift] [altgr]: a physical key press; ostext TEXT: a text event as an OS layout / input method sends it
        print(c.call(a.cmd + ' ' + ' '.join(a.args)))
    elif a.cmd == 'type2':  # player 2's keyboard
        print(c.call('type2 ' + ' '.join(a.args)))
    elif a.cmd == 'enter2':  # Enter on player 2's keyboard (join)
        print(c.call('enter2'))
    elif a.cmd == 'shot':
        path = os.path.abspath(a.args[0])
        c.call('shot ' + path)
        t0 = time.time()
        while time.time() - t0 < 10:
            r = c.state()['shot']
            if r.startswith('saved') or r == 'failed':
                print(r)
                return
            time.sleep(0.05)
        raise SystemExit('screenshot timed out')
    elif a.cmd == 'autotype':
        t0 = time.time()
        typed = 0
        rng = random.Random(a.seed) if a.human else None
        watch = None
        if a.stop_at_counter or a.stop_at_timer:
            watch = CounterWatch(a.sock, timer=bool(a.stop_at_timer), counter=bool(a.stop_at_counter)); watch.start()
        if a.human: random.seed(a.seed)
        last = None
        logf = open(a.log, 'w') if a.log else None
        seen, key0, shotn, resdone, lastpick = set(), None, 0, False, 0
        def note(s, ev, **kw):
            if logf:
                logf.write(json.dumps(dict(ev=ev, t=round(time.time() - t0, 2), frame=s['frame'], stage=s.get('stage'),
                           section=s.get('section'), tick=s.get('tick'), stats=s['stats'], **kw)) + '\n')
                logf.flush()
        later = []   # (time, name): screenshots owed after a trigger
        def snap(name):
            # non-blocking: the request is queued in the game and written on its next presented frame, typing goes on
            if a.shots:
                os.makedirs(a.shots, exist_ok=True)
                c.call('shot ' + os.path.abspath(os.path.join(a.shots, name)))
        lastshot = 0
        while time.time() - t0 < a.seconds:
            s = c.state()
            if a.shot_every and a.shots and time.time() - lastshot > a.shot_every:
                lastshot = time.time()
                snap('t%04d.png' % int(time.time() - t0))
            key = (s.get('stage'), s.get('section'))
            if s.get('pickup', 0) != lastpick:
                lastpick = s.get('pickup', 0)
                note(s, 'pickup', item=s.get('item'))
                snap('pickup%02d_item%s_a.png' % (lastpick, s.get('item')))
                later += [(time.time() + 0.5, 'pickup%02d_item%s_b.png' % (lastpick, s.get('item'))),
                          (time.time() + 1.5, 'pickup%02d_item%s_c.png' % (lastpick, s.get('item')))]
            for item in list(later):
                if time.time() >= item[0] and 'pending' not in s.get('shot', ''):
                    later.remove(item)
                    snap(item[1])
            if (s.get('results') or s.get('resShown')) and not resdone:
                resdone = True
                note(s, 'results', chapter=s.get('chapter'), active=s.get('results'), shown=s.get('resShown'))
                snap('results.png')
            if key0 is None and s['prompts']:
                key0 = key
                note(s, 'first-prompt')
                snap('start.png')
            elif key0 is not None and key != last:
                note(s, 'section-change', frm=last, to=key)
                snap('section-%d-%s.png' % (shotn, key[1]))
                shotn += 1
                if a.stop_after_sections and shotn >= a.stop_after_sections:
                    time.sleep(1.0)
                    note(c.state(), 'stop')
                    break
            if key0 is not None:
                last = key
            elif last is None:
                last = key
            for p in s['prompts']:
                sig = p['text']
                if sig not in seen:
                    seen.add(sig)
                    note(s, 'prompt', text=p['text'], x=p['x'], y=p['y'], boss=p['boss'], waiting=p['waiting'], nprompts=len(s['prompts']))
            if a.stop_when and eval(a.stop_when, {'s': s}):
                print('stop condition met after %d chars' % typed)
                break
            singles = ''.join(q['text'][q['progress']] for q in s['prompts']
                              if not q['waiting'] and not q.get('civilian') and q['text'] not in {c['text'] for c in s['prompts'] if c.get('civilian')} and len(q['text']) - q['progress'] == 1 and q['text'][q['progress']] not in ' \t')
            if len(singles) > 1 and not a.human:   # one-letter targets (Special Key drills): type them all in one call, a round trip per letter is too slow
                c.call('type ' + singles)
                typed += len(singles)
                time.sleep(0.05)
                continue
            if watch and a.stop_at_counter and watch.counter_reached(a.stop_at_counter):
                print('stopped: counter read %s' % watch.counters)
                break
            if watch and a.stop_at_timer and watch.timer_reached(a.stop_at_timer):
                print('stopped: timer read %s' % watch.timers)
                break
            ch = next_char(s)
            if ch is None:
                time.sleep(0.05)
                continue
            if a.human and rng.random() < a.typo_rate:
                ch = neighbour(ch)
            c.call('type ' + ch)
            typed += 1
            if a.human:   # lognormal key interval around 1/cps, now and then a hesitation
                d = rng.lognormvariate(0, 0.35) / a.cps
                if rng.random() < 0.04: d += rng.uniform(0.3, 1.0)
                time.sleep(d)
            else:
                time.sleep(1.0 / a.cps)
        print(json.dumps(c.state()['stats']), 'typed', typed)
    else:
        raise SystemExit('unknown command ' + a.cmd)

main()
