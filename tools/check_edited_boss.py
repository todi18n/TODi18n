#!/usr/bin/env python3
"""Edited dictionaries in Boss mode, end to end (session s38). Companion of tools/check_edited_drill.py.

For every language (default en,de,hi,ko,ar,zh,ja; "en" = the built-in English) and every boss entry 1..10 of `play --boss N`
(1 Judgment, 2-3 Hierophant, 4-5 Tower, 6-7 Strength, 8 Magician, 9 Emperor, 10 boss rush), twice:
  edited: the user's override file `<save>.typing.lang-CODE.json` holds MARKER words for every bank a boss fight reads (pools Z000*,
          quiz ZE01*, story ZE04*, survey ZE06*, the built-in lists; `dictionary_markers bossmarkers` makes the file and validates it
          like an import). Every marker word is two shipped words glued together ("word i + word i+1"), so it is valid in the language.
  stock:  no user file.
The fight runs in warp mode (HOTD2_WARP, HOTD2_AUTOTYPE=1 types the selected word, and the right answer of a Tower quiz, --seed 1)
until the result page (mode 6 = boss won, mode 7 = game over), with HOTD2_BANKLOG=1: the game logs on stderr every bank it reads
(`BANK`), every word it gives a target (`WORD`, cell string) and every quiz / survey question (`QUESTION`). The check:
  - no crash (control socket stays up), no hang (frame advances), the result page is reached before the timeout;
  - edited: every WORD / QUESTION is a marker word; a word of the shipped (stock) lists of an edited bank never shows up; a word that is
    neither is allowed only if the fight also read a bank the language does not have (then the built-in English bank answers: listed
    as `fallback`, e.g. hi/ko/ar have no quiz, story or survey banks);
  - stock: no marker word shows up and the words are the shipped ones.
  - quiz / story / survey banks: for a language that has its own bank of the group, HOTD2_BOSS_BANKS makes the fight pick it (otherwise a
    language with one own bank would meet it once in a hundred fights); the markers must then show up as QUESTION / WORD.
Screenshots (first question, last fight frame, result page) are kept in OUT/. The scratch ini and the user file are restored afterwards.
    . tools/pi/local/session/env.sh ; python3 -I tools/check_edited_boss.py [--lang de,hi] [--boss 1,4,9] [--no-stock] [--warp 8] [--timeout 400]
Needs `play` and `dictionary_markers` built in $SB. The port runs without --audio (silent).
"""
import argparse, json, os, shutil, subprocess, sys, time

E = os.environ
SB, SW, SR = E['SB'], E['SW'], E['SR']
SESSION = os.path.join(SR, 'tools/pi/local/session')
import socket


class Ctl:   # the control socket client of tools/pi/ctl.py (that file runs its CLI on import, so it is not imported)
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX)
        self.sock.connect(path)
        self.buf = b''
    def call(self, line):
        self.sock.sendall(line.encode() + b'\n')
        while b'\n' not in self.buf:
            d = self.sock.recv(65536)
            if not d:
                raise OSError('game closed the control socket')
            self.buf += d
        out, self.buf = self.buf.split(b'\n', 1)
        return out.decode()
    def state(self):
        return json.loads(self.call('state'))

PREFIX = os.path.join(SW, 'hotd2re_save.bin')
INI = PREFIX + '.typing.ini'
NAMES = {1: 'Judgment', 2: 'Hierophant A', 3: 'Hierophant B', 4: 'Tower A', 5: 'Tower B', 6: 'Strength A', 7: 'Strength B',
         8: 'Magician', 9: 'Emperor', 10: 'boss rush'}

def sh(*a, env=None, check=True, timeout=180):
    e = dict(E); e.update(env or {})
    return subprocess.run(list(a), env=e, check=check, capture_output=True, text=True, timeout=timeout)

def stop():
    sh(os.path.join(SESSION, 'stop.sh'), check=False)
    time.sleep(5)

def userfile(code):
    return '%s.typing.lang-%s.json' % (PREFIX, code if code not in ('', 'en') else 'en-GB')

def set_language(base_ini, code):
    lines = [l for l in base_ini.splitlines() if not l.startswith('language=')]
    if code != 'en':
        lines.append('language=' + code)
    open(INI, 'w').write('\n'.join(lines) + '\n')

def readset(path):
    return set(open(path, encoding='utf-8').read().split('\n')) - {''}

def fight(n, env, timeout, shots, tag):
    """Runs `play --boss n`; returns (verdict, seconds, frames, notes)."""
    stop()
    sh(os.path.join(SESSION, 'start_port.sh'), '--boss', str(n), '--seed', '1', env=env)
    c = Ctl(E['HOTD2_CTL'])
    t0 = time.time(); last_frame = -1; last_change = t0; verdict = 'timeout'; fr = 0
    shot_q = shot_p = False
    mid = os.path.join(shots, tag + '-fight.png')
    while time.time() - t0 < timeout:
        try:
            s = c.state()
        except (SystemExit, OSError, ValueError):
            return 'crash', time.time() - t0, fr, 'control socket closed'
        fr = s['frame']
        if fr != last_frame:
            last_frame, last_change = fr, time.time()
        elif time.time() - last_change > 30:
            return 'hang', time.time() - t0, fr, 'frame stuck at %d' % fr
        if s['report']:
            time.sleep(1.0)
            c.call('shot ' + os.path.join(shots, tag + '-end.png'))
            verdict = 'won' if s['mode'] == 6 else 'gameover(mode %d)' % s['mode']
            break
        if s['question'] and not shot_q:
            shot_q = True; time.sleep(2.5); c.call('shot ' + os.path.join(shots, tag + '-question.png'))
        elif any(not p['waiting'] for p in s['prompts']) and not shot_p and time.time() - t0 > 6:
            shot_p = True; c.call('shot ' + mid)
        time.sleep(0.05)
    return verdict, time.time() - t0, fr, ''

def parse_log():
    banks, words, questions = [], [], []
    for l in open(os.path.join(SW, 'play.log'), encoding='utf-8', errors='replace').read().split('\n'):
        k, _, v = l.partition(' ')
        if k == 'BANK': banks.append(v)
        elif k == 'WORD': words.append(v)
        elif k == 'QUESTION': questions.append(v)
    return banks, words, questions

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', default='en,de,hi,ko,ar,zh,ja')
    ap.add_argument('--boss', default='1,2,3,4,5,6,7,8,9,10')
    ap.add_argument('--no-stock', action='store_true')
    ap.add_argument('--no-edited', action='store_true')
    ap.add_argument('--warp', default='8')
    ap.add_argument('--timeout', type=float, default=400)
    ap.add_argument('--out', default=os.path.join(SW, 'check-boss'))
    a = ap.parse_args()
    langs = a.lang.split(',')
    bosses = [int(x) for x in a.boss.split(',')]
    os.makedirs(a.out, exist_ok=True)
    shots = os.path.join(a.out, 'shots'); os.makedirs(shots, exist_ok=True)
    base_ini = open(INI).read()
    tool = os.path.join(SB, 'dictionary_markers')
    failures = []; table = []
    try:
        for code in langs:
            tmp = os.path.join(a.out, code); os.makedirs(tmp, exist_ok=True)
            marker, cells_f, stock_f, banks_f = [os.path.join(tmp, f) for f in ('markers.json', 'cells.txt', 'stock.txt', 'banks.txt')]
            sh(tool, 'bossmarkers', os.path.join(SR, 'lang'), code, marker, cells_f, stock_f, banks_f)
            cells, stock = readset(cells_f), readset(stock_f)
            own = {}; overridden = set()
            for l in open(banks_f).read().split('\n'):
                if l.startswith('own '): _, g, b = l.split(); own[int(g)] = b
                elif l: overridden.add(l)
            for edited in ([True] if a.no_stock else ([False] if a.no_edited else [True, False])):
                for n in bosses:
                    tag = '%s-%s-boss%d' % (code, 'edited' if edited else 'stock', n)
                    notes = []
                    stop()
                    uf = userfile(code)
                    if os.path.exists(uf): os.remove(uf)
                    set_language(base_ini, code)
                    if edited: shutil.copy(marker, uf)
                    env = {'HOTD2_BANKLOG': '1', 'HOTD2_AUTOTYPE': '1', 'HOTD2_WARP': a.warp}
                    if edited and own: env['HOTD2_BOSS_BANKS'] = ','.join(own.values())
                    verdict, secs, frames, why = fight(n, env, a.timeout, shots, tag)
                    banks, words, questions = parse_log()
                    ok = verdict == 'won'
                    if not ok: notes.append('verdict %s %s' % (verdict, why))
                    shown = words + questions
                    if edited:
                        outside = sorted(set(b for b in banks if b not in overridden))
                        # banks the fight read that the language does not have: the built-in English answers there
                        fallback = [w for w in shown if w not in cells]
                        leaked = sorted(set(w for w in shown if w in stock))
                        if leaked: ok = False; notes.append('SHIPPED words of edited banks showed: %s' % leaked[:8])
                        if fallback and not outside:
                            ok = False; notes.append('words that are no marker, all banks edited: %s' % sorted(set(fallback))[:8])
                        if any(b in overridden for b in banks) and not any(w in cells for w in shown): ok = False; notes.append('no marker word shown at all')
                        if outside: notes.append('banks not in the language (built-in fallback): %s' % ' '.join(outside))
                        # boss groups the language owns must show up (the fight reads them: Tower quiz, Strength story, Emperor survey)
                        for group, name, prefix in ((3, 'Tower quiz', 'ZE01'), (6, 'Strength story', 'ZE04'), (8, 'Emperor survey', 'ZE06')):
                            read = [b for b in banks if b.startswith(prefix)]
                            if read and group in own and own[group] not in read: ok = False; notes.append('%s read %s, not the own bank %s' % (name, read, own[group]))
                        if n in (4, 5, 9, 10) and own.get(3) and not [q for q in questions if q in cells]:
                            ok = False; notes.append('Tower quiz question is not a marker')
                    else:
                        marks = sorted(set(w for w in shown if w in cells and w not in stock))
                        if marks: ok = False; notes.append('marker words in the stock run: %s' % marks[:8])
                    uniq = sorted(set(shown))
                    notes.append('%d banks, %d words, %d questions, %d distinct; e.g. %s' % (len(set(banks)), len(words), len(questions), len(uniq), uniq[:4]))
                    row = (code, 'edited' if edited else 'stock', n, NAMES[n], verdict, '%.0fs' % secs, frames, 'PASS' if ok else 'FAIL')
                    table.append(row)
                    print(' | '.join(str(x) for x in row)); [print('    ' + x) for x in notes]; sys.stdout.flush()
                    if not ok: failures.append(tag)
    finally:
        stop()
        open(INI, 'w').write(base_ini)
        for code in langs:
            if os.path.exists(userfile(code)): os.remove(userfile(code))
    print('\n%d fights, %d failed%s' % (len(table), len(failures), (': ' + ', '.join(failures)) if failures else ''))
    return 1 if failures else 0

if __name__ == '__main__':
    sys.exit(main())
