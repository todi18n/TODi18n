#!/usr/bin/env python3
"""Configuration Mode end-to-end check, one language at a time (session s36).

For every installed language (or --lang a,b,c; "en" = the built-in English):
  A. Export / Import through the real menu (`play --config`, TOD_DIALOG_AUTO answers the file dialogs with a folder):
       - language strip -> Enter -> action strip -> Right, Right = Export: the written todi18n-CODE.json must be byte-identical to
         the file `dictionary_markers export` makes from the language data (Export of an unedited language: the sparse file with no records);
       - Left = Import with a file that replaces every Z000* pool word by "word i + word i+1" (marker words, valid in the language,
         for ja/zh/yue/wuu with their symbols): the user's override file `<save>.typing.lang-CODE.json` must appear and hold
         exactly the Z000* banks of that file.
  B. The edited words reach the game: `play --drill 1` (Typing Speed 1) with `language=CODE` in the scratch ini; Enter starts the
     exercise; every prompt the game shows (ctl `state`: cell strings, i.e. what the game types, not Unicode) must be one of the
     marker words' cell strings, and at least one prompt must appear. A screenshot per language is kept in OUT/ for a look at the
     glyph drawing (shaped Indic/Arabic/Korean, hanzi, kana); the image itself is NOT compared, the assertion is the prompt text.
The scratch ini and the user files are restored/removed afterwards. Needs the session environment:
    . tools/pi/local/session/env.sh ; python3 -I tools/check_edited_drill.py [--lang de,hi] [--no-config] [--no-drill]
Build `play` and `dictionary_markers` in $SB first. Sounds: the port is started without --audio, so it is silent.
"""
import argparse, json, os, shutil, subprocess, sys, time

E = os.environ
SB, SW, SR = E['SB'], E['SW'], E['SR']
SESSION = os.path.join(SR, 'tools/pi/local/session')
CTL = [sys.executable, '-I', os.path.join(SR, 'tools/pi/ctl.py'), '--sock', E['TOD_CTL']]
PREFIX = os.path.join(SW, 'todi18n_save.bin')
INI = PREFIX + '.typing.ini'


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

def sh(*a, env=None, check=True, timeout=120):
    e = dict(E); e.update(env or {})
    return subprocess.run(list(a), env=e, check=check, capture_output=True, text=True, timeout=timeout)

def ctl(*a):
    return subprocess.run(CTL + list(a), capture_output=True, text=True, timeout=30).stdout

def state():
    return json.loads(ctl('state'))

def stop():
    sh(os.path.join(SESSION, 'stop.sh'), check=False)
    time.sleep(5)

def start(*args, env=None):
    sh(os.path.join(SESSION, 'start_port.sh'), *args, env=env, timeout=180)

def userfile(code):
    return '%s.typing.lang-%s.json' % (PREFIX, code if code not in ('', 'en') else 'en-GB')

def set_language(base_ini, code):
    lines = [l for l in base_ini.splitlines() if not l.startswith('language=')]
    if code != 'en':
        lines.append('language=' + code)
    open(INI, 'w').write('\n'.join(lines) + '\n')

def installed():
    out = sorted(f[:-5] for f in os.listdir(os.path.join(SR, 'lang')) if f.endswith('.bank'))
    return ['en'] + [c for c in out if c != 'en-GB'] + ['en-GB']

def waitfor(pred, seconds):
    t0 = time.time()
    while time.time() - t0 < seconds:
        r = pred()
        if r:
            return r
        time.sleep(0.25)
    return None

def check_config(code, tmp, notes, shots):
    tool = os.path.join(SB, 'dictionary_markers')
    fcode = 'en-GB' if code == 'en' else code
    exp_full = os.path.join(tmp, 'expected-export.json')
    sh(tool, 'export', os.path.join(SR, 'lang'), code, exp_full)
    marker = os.path.join(tmp, 'markers.json')
    sh(tool, 'markers', os.path.join(SR, 'lang'), code, marker, os.path.join(tmp, 'cells.txt'))
    dialog = os.path.join(tmp, 'dialog')
    shutil.rmtree(dialog, ignore_errors=True); os.makedirs(dialog)
    target = os.path.join(dialog, 'todi18n-%s.json' % fcode)
    start('--config', env={'TOD_DIALOG_AUTO': dialog})
    time.sleep(2)
    ctl('press', 'enter'); time.sleep(1.5)                     # language chosen -> actions: Edit
    ctl('press', 'right'); time.sleep(1); ctl('press', 'right'); time.sleep(1)   # Export
    ctl('press', 'enter')
    if not waitfor(lambda: os.path.exists(target), 10):
        notes.append('export wrote no file'); return False
    time.sleep(0.5)
    ctl('shot', os.path.join(shots, code + '-export.png'))
    if open(target, 'rb').read() != open(exp_full, 'rb').read():
        notes.append('export differs from the expected export'); return False
    shutil.copy(marker, target)                                 # the file the "user" imports
    ctl('press', 'left'); time.sleep(1)                         # Import
    ctl('press', 'enter')
    uf = userfile(code)
    if not waitfor(lambda: os.path.exists(uf), 10):
        ctl('shot', os.path.join(shots, code + '-import-failed.png'))
        notes.append('import produced no user file'); return False
    time.sleep(0.5)
    ctl('shot', os.path.join(shots, code + '-import.png'))
    def by_bank(doc):
        out = {}
        for r in doc['translations']:
            out.setdefault(bank_of(doc, r), []).append(r['text'])
        return out
    got = by_bank(json.load(open(uf, encoding='utf-8')))
    want = by_bank(json.load(open(marker, encoding='utf-8')))
    if set(got) != set(want):
        notes.append('user file banks %d != marker banks %d' % (len(got), len(want))); return False
    if any(sorted(got[b]) != sorted(want[b]) for b in want):   # a bank may be re-sorted by measure on save: compare as sets
        notes.append('user file texts differ from the imported markers'); return False
    return True

def check_drill(code, tmp, notes, shots):
    cells = set(open(os.path.join(tmp, 'cells.txt'), encoding='utf-8').read().split('\n')) - {''}
    start('--drill', '1')
    time.sleep(2)
    ctl('press', 'enter')
    seen = set()
    def prompts():
        for p in state()['prompts']:
            seen.add(p['text'])
        return len(seen) > 0
    if not waitfor(prompts, 60):
        ctl('shot', os.path.join(shots, code + '-drill-none.png'))
        notes.append('no prompt appeared'); return False
    time.sleep(1.5)
    prompts()
    ctl('shot', os.path.join(shots, code + '-drill.png'))
    bad = sorted(seen - cells)
    notes.append('prompts %s' % sorted(seen))
    if bad:
        notes.append('NOT markers: %s' % bad); return False
    return True

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', default='all')
    ap.add_argument('--no-config', action='store_true')
    ap.add_argument('--no-drill', action='store_true')
    ap.add_argument('--out', default=os.path.join(SW, 'check-edited'))
    a = ap.parse_args()
    langs = installed() if a.lang == 'all' else a.lang.split(',')
    os.makedirs(a.out, exist_ok=True)
    base_ini = open(INI).read()
    results = {}
    try:
        for code in langs:
            tmp = os.path.join(a.out, code); os.makedirs(tmp, exist_ok=True)
            shots = os.path.join(a.out, 'shots'); os.makedirs(shots, exist_ok=True)
            notes = []
            ok = True
            stop()
            if os.path.exists(userfile(code)): os.remove(userfile(code))
            set_language(base_ini, code)
            try:
                tool = os.path.join(SB, 'dictionary_markers')
                sh(tool, 'markers', os.path.join(SR, 'lang'), code, os.path.join(tmp, 'markers.json'), os.path.join(tmp, 'cells.txt'))
                if not a.no_config:
                    ok = check_config(code, tmp, notes, shots)
                    stop()
                    if not ok: results[code] = (False, notes); print(code, 'FAIL', notes, flush=True); continue
                if not a.no_drill:
                    if a.no_config:
                        shutil.copy(os.path.join(tmp, 'markers.json'), os.path.join(tmp, 'x.json'))
                        # install the override the way an import would (the file is a valid partial dictionary)
                        shutil.copy(os.path.join(tmp, 'markers.json'), userfile(code))
                    ok = check_drill(code, tmp, notes, shots)
                    stop()
            except Exception as ex:                                       # noqa
                ok = False; notes.append('exception: %r' % (ex,))
            finally:
                if os.path.exists(userfile(code)): os.remove(userfile(code))
            results[code] = (ok, notes)
            print(code, 'PASS' if ok else 'FAIL', notes if not ok else '', flush=True)
    finally:
        stop()
        open(INI, 'w').write(base_ini)
        for c in langs:
            if os.path.exists(userfile(c)): os.remove(userfile(c))
    json.dump({k: {'ok': v[0], 'notes': v[1]} for k, v in results.items()}, open(os.path.join(a.out, 'results.json'), 'w'), indent=1, ensure_ascii=False)
    bad = [k for k, v in results.items() if not v[0]]
    print('%d languages, %d failed%s' % (len(results), len(bad), ': ' + ' '.join(bad) if bad else ''))
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
