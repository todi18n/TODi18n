#!/usr/bin/env python3
"""Configuration Mode entry view: the native Delete / Reset hot keys in the running game (session s47).

For every language in --lang (default ru,ar,hi,ko,zh,en) the driver
  1. writes a user file `<save>.typing.lang-CODE.json` with the language's marker words in the pool Z000L010 (tool `dictionary_markers`),
     the last record marked `"added": true` (an edit of the shipped pool, plus one user addition),
  2. starts `play --config` with `language=CODE`, opens the editor, Pool 1, the LAST entry (the addition) and takes a screenshot of the key
     help (OUT/CODE-help.png: DELETE: and RESET: with the language's keycaps),
  3. presses the physical key (ctl `key SCANCODE [shift]`) that carries the language's Delete letter: the Confirm screen (OUT/CODE-delete.png),
     moves to "Delete" (Up) and confirms: the user file must lose exactly the added record,
  4. opens another entry and presses the Reset key (the other letter, with Shift where --shift says so): Confirm (OUT/CODE-reset.png), Up, Enter:
     the user file must be gone (the group is back to the shipped words),
and checks those effects. Scan codes are USB usages of the keys that carry the letters (see tests/editor_hotkey_test.cpp for the lookup by
position): ru У = U (8), С = C (6); ar ح = P (19), ا = H (11); hi ह = U (8)... see KEYS below; zh / en: the Latin D (7) and R (21), taken before the IME.
Needs the session environment (tools/pi/local/session/env.sh) and `play` + `dictionary_markers` built in $SB:
    . tools/pi/local/session/env.sh ; python3 -I tools/check_editor_hotkeys.py [--lang ru,ar] [--out DIR]
The scratch ini and user files are restored / removed afterwards. About 60 s per language (editor load 14 s).
"""
import argparse, json, os, shutil, subprocess, sys, time

E = os.environ
SB, SW, SR = E['SB'], E['SW'], E['SR']
SESSION = os.path.join(SR, 'tools/pi/local/session')
CTL = [sys.executable, '-I', os.path.join(SR, 'tools/pi/ctl.py'), '--sock', E['HOTD2_CTL']]
PREFIX = os.path.join(SW, 'hotd2re_save.bin')
INI = PREFIX + '.typing.ini'
BANK = 'Z000L010'
# language -> (scan code of the Delete letter, Shift?, scan code of the Reset letter, Shift?)
KEYS = {
    'ru': (8, False, 6, True),      # У (Удалить) on the U position, С (Сброс) on C with Shift
    'ar': (19, True, 11, False),    # ح (حذف) on P, ا (إعادة) on H
    'hi': (24, False, 13, False),   # ह (हटाएँ) on U, र (रीसेट) on J
    'ko': (23, False, 6, True),     # ㅅ (삭제) on T, ㅊ (초기화) on C: the Korean cap letters, the OS IME never sees the key
    'zh': (7, False, 21, True),     # Latin D / R by position, whatever the pinyin IME does
    'en': (7, True, 21, False),
}

def sh(*a, env=None, check=True, timeout=180):
    e = dict(E); e.update(env or {})
    return subprocess.run(list(a), env=e, check=check, capture_output=True, text=True, timeout=timeout)

def ctl(*a):
    return subprocess.run(CTL + list(a), capture_output=True, text=True, timeout=30).stdout

def stop():
    sh(os.path.join(SESSION, 'stop.sh'), check=False); time.sleep(5)
    try: os.remove('/tmp/.X11-unix/X' + E['SD_PORT'].lstrip(':'))
    except OSError: pass

def userfile(code):
    return '%s.typing.lang-%s.json' % (PREFIX, 'en-GB' if code == 'en' else code)

def key(sc, shift):
    ctl('key', str(sc), *(['shift'] if shift else [])); time.sleep(1.2)

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', default='ru,ar,hi,ko,zh,en')
    ap.add_argument('--out', default=os.path.join(SW, 'hotkeys'))
    ap.add_argument('--editor-wait', type=float, default=15)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    base_ini = open(INI).read()
    fails = 0
    def check(ok, msg):
        nonlocal fails
        print(('ok   ' if ok else 'FAIL ') + msg, flush=True)
        if not ok: fails += 1
    try:
        for code in a.lang.split(','):
            stop()
            sc_d, sh_d, sc_r, sh_r = KEYS[code]
            uf = userfile(code)
            if os.path.exists(uf): os.remove(uf)
            tmp = os.path.join(a.out, 'tmp'); os.makedirs(tmp, exist_ok=True)
            marker = os.path.join(tmp, code + '-markers.json')
            sh(os.path.join(SB, 'dictionary_markers'), 'markers', os.path.join(SR, 'lang'), code, marker, os.path.join(tmp, code + '-cells.txt'))
            doc = json.load(open(marker, encoding='utf-8'))
            doc['banks'] = {BANK: doc['banks'][BANK]}
            doc['banks'][BANK][-1]['added'] = True
            doc['banks'][BANK][-1]['measure'] = 65535   # sorts last: the End key then Up reaches it
            added = doc['banks'][BANK][-1]['text']
            n = len(doc['banks'][BANK])
            json.dump(doc, open(uf, 'w', encoding='utf-8'), ensure_ascii=False)
            lines = [l for l in base_ini.splitlines() if not l.startswith('language=')]
            if code != 'en': lines.append('language=' + code)
            open(INI, 'w').write('\n'.join(lines) + '\n')
            sh(os.path.join(SESSION, 'start_port.sh'), '--config')
            time.sleep(2)
            ctl('press', 'enter'); time.sleep(3)
            ctl('press', 'enter'); time.sleep(a.editor_wait)        # the editor (loading swallows keys)
            ctl('press', 'enter'); time.sleep(1.5); ctl('press', 'enter'); time.sleep(1.5)   # Word pools, Pool 1
            ctl('type', '\x02'); time.sleep(1); ctl('press', 'up'); time.sleep(1); ctl('press', 'enter'); time.sleep(1.5)   # End, last entry
            ctl('shot', os.path.join(a.out, code + '-help.png')); time.sleep(0.5)
            # Delete
            key(sc_d, sh_d)
            ctl('shot', os.path.join(a.out, code + '-delete.png')); time.sleep(0.5)
            ctl('press', 'up'); time.sleep(1); ctl('press', 'enter'); time.sleep(2)
            got = json.load(open(uf, encoding='utf-8'))['banks'][BANK] if os.path.exists(uf) else None
            check(got is not None and len(got) == n - 1 and added not in [r['text'] for r in got], '%s: native Delete key removed the added entry (%s)' % (code, added))
            # Reset: open the first entry (an edited one) and press the Reset key
            ctl('type', '\x01'); time.sleep(1); ctl('press', 'enter'); time.sleep(1.5)   # Home, the first entry
            key(sc_r, sh_r)
            ctl('shot', os.path.join(a.out, code + '-reset.png')); time.sleep(0.5)
            ctl('press', 'up'); time.sleep(1); ctl('press', 'enter'); time.sleep(2)
            check(not os.path.exists(uf), '%s: native Reset key restored the shipped words (user file gone)' % code)
            stop()
    finally:
        stop()
        open(INI, 'w').write(base_ini)
        for code in a.lang.split(','):
            if os.path.exists(userfile(code)): os.remove(userfile(code))
    print('%d failure(s)' % fails)
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
