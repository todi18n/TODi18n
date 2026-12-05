#!/usr/bin/env python3
"""Edited dictionaries in ARCADE mode, one language at a time (session s37; sibling of tools/check_edited_drill.py).

For every language (--lang en,de,hi,ar,zh,...; "en" = the built-in English) and every chapter (--chapters 1-6):
  1. `dictionary_markers allmarkers` makes a user override file that replaces EVERY bank of the language (pools, KEYS / SHORT / ...,
     quizzes, story, genre, survey, names) by marker words (entry i + a partner entry of the same bank, still valid in the language);
     the map file lists the cell string of each marker (kind "marker") and each entry that could not be made longer (kind "shipped").
     The file is installed as `<save>.typing.lang-CODE.json` (the import path itself is covered by check_edited_drill.py).
  2. `play --arcade N --seed 1` with HOTD2_AUTOTYPE=1 HOTD2_WARP=<n> HOTD2_WORDLOG=<file>: the game types for the player and logs every
     word it assigns to an enemy / item / boss with the bank the record comes from (src/game/typing_mode.cpp, LogAssignedWord). The
     chapter is run until its result screen (state results/resShown) or --timeout seconds; a vanished ctl socket = crash.
  3. Assertions: the result screen was reached (or the run is reported as "not reached" with how far it got); at least one word was
     assigned; every logged word is a marker of the map (kind "marker") of the bank it came from. Words of a bank the language does not
     ship are FALLBACK notes (not a failure); words of a shipped bank that are not markers (foreign, or kind "shipped" = an entry that
     stayed unedited) make the run fail
     unless the bank is one the language does not ship at all (reported as FALLBACK, the built-in English list is used by design).
  4. --stock: the same chapters with no user file: result screen reached, and no word of the stock run may be a marker.
  --twins (zh/yue/wuu/ja): pools whose first two records have the SAME letters and different symbols; both records must be drawn
     (the logged glyph ids of one text differ between draws; the 'twins' file gives every (cells, symbols) group of a pool the same letters) in a chapter run.
Needs the session environment:
    . tools/pi/local/session/env.sh ; python3 -I tools/check_edited_arcade.py --lang en,de,hi,ar,zh [--chapters 1-6] [--stock] [--warp 8]
Build `play` and `dictionary_markers` in $SB first. The port runs without --audio, so it is silent.
"""
import argparse, json, os, shutil, subprocess, sys, time

E = os.environ
SB, SW, SR = E['SB'], E['SW'], E['SR']
KNOWN_FALLBACK = set()   # since s45 no bank is left out of the editor: every word of an edited run must be a marker
SESSION = os.path.join(SR, 'tools/pi/local/session')
CTL = [sys.executable, '-I', os.path.join(SR, 'tools/pi/ctl.py'), '--sock', E['HOTD2_CTL']]
PREFIX = os.path.join(SW, 'hotd2re_save.bin')
INI = PREFIX + '.typing.ini'

def sh(*a, env=None, check=True, timeout=120):
    e = dict(E); e.update(env or {})
    return subprocess.run(list(a), env=e, check=check, capture_output=True, text=True, timeout=timeout)

def ctl(*a):
    try:
        return subprocess.run(CTL + list(a), capture_output=True, text=True, timeout=30).stdout
    except subprocess.TimeoutExpired:
        return ''

def state():
    try:
        return json.loads(ctl('state'))
    except ValueError:
        return None

def stop():
    sh(os.path.join(SESSION, 'stop.sh'), check=False)
    time.sleep(5)
    sh('rm', '-f', '/tmp/.X11-unix/X' + E['SD_PORT'].lstrip(':'), check=False)

def userfile(code):
    return '%s.typing.lang-%s.json' % (PREFIX, code if code not in ('', 'en') else 'en-GB')

def set_language(base_ini, code):
    lines = [l for l in base_ini.splitlines() if not l.startswith('language=')]
    if code != 'en':
        lines.append('language=' + code)
    open(INI, 'w').write('\n'.join(lines) + '\n')

def read_log(path):
    out = []
    if os.path.exists(path):
        for l in open(path, encoding='utf-8', errors='replace'):
            try:
                out.append(json.loads(l))
            except ValueError:
                pass
    return out

def read_map(path):
    m = {}
    for l in open(path, encoding='utf-8'):
        p = l.rstrip('\n').split('\t')
        if len(p) == 3:
            m.setdefault(p[1], {})[p[0]] = p[2]       # cells -> bank -> kind
    return m

def run_chapter(chapter, tmp, warp, timeout, wordlog, shots, tag):
    """Plays one chapter with the auto typer. Returns (reached_results, crashed, how_far_note, seen_questions)."""
    if os.path.exists(wordlog): os.remove(wordlog)
    sh(os.path.join(SESSION, 'start_port.sh'), '--arcade', str(chapter), '--seed', '1',
       env={'HOTD2_AUTOTYPE': '1', 'HOTD2_WARP': str(warp), 'HOTD2_WORDLOG': wordlog}, timeout=180)
    t0 = time.time()
    reached = crashed = False
    last = None
    questions = set()
    section_max = 0
    shot_at = t0
    while time.time() - t0 < timeout:
        s = state()
        if s is None:
            if not os.path.exists(E['HOTD2_CTL']) or not ctl('state'):
                crashed = True; break
            continue
        last = s
        section_max = max(section_max, s.get('section', 0))
        if s.get('question'): questions.add(s['question'])
        if time.time() - shot_at > 45:
            ctl('shot', os.path.join(shots, '%s-ch%d-play.png' % (tag, chapter))); shot_at = time.time()
        if s.get('results') or s.get('resShown') or (chapter == 6 and s.get('report')):   # chapter 6 ends in the final report (name entry), not a chapter result
            time.sleep(0.3)
            ctl('shot', os.path.join(shots, '%s-ch%d-result.png' % (tag, chapter)))
            reached = True; break
        time.sleep(0.2)
    note = 'ran %.0f s, last frame %s, stage %s section %s (max %d), mode %s' % (
        time.time() - t0, last and last['frame'], last and last['stage'], last and last['section'], section_max, last and last['mode'])
    return reached, crashed, note, questions

def parse_chapters(spec):
    out = []
    for part in spec.split(','):
        if '-' in part:
            a, b = part.split('-'); out += list(range(int(a), int(b) + 1))
        else:
            out.append(int(part))
    return out

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', default='en')
    ap.add_argument('--chapters', default='1-6')
    ap.add_argument('--warp', type=int, default=8)
    ap.add_argument('--timeout', type=int, default=600, help='seconds per chapter')
    ap.add_argument('--stock', action='store_true', help='also run each chapter with the stock dictionary')
    ap.add_argument('--no-edited', action='store_true')
    ap.add_argument('--twins', action='store_true', help='symbol languages: the same-letters-two-records case instead of allmarkers')
    ap.add_argument('--out', default=os.path.join(SW, 'check-arcade'))
    a = ap.parse_args()
    chapters = parse_chapters(a.chapters)
    tool = os.path.join(SB, 'dictionary_markers')
    base_ini = open(INI).read()
    results = {}
    os.makedirs(a.out, exist_ok=True)
    shots = os.path.join(a.out, 'shots'); os.makedirs(shots, exist_ok=True)
    try:
        for code in a.lang.split(','):
            tmp = os.path.join(a.out, code); os.makedirs(tmp, exist_ok=True)
            mode = 'twins' if a.twins else 'allmarkers'
            markers, mapf = os.path.join(tmp, mode + '.json'), os.path.join(tmp, mode + '.tsv')
            sh(tool, mode, os.path.join(SR, 'lang'), code, markers, mapf)
            cellmap = read_map(mapf)
            fbf = os.path.join(tmp, 'fallbacks.txt')
            sh(tool, 'fallbacks', os.path.join(SR, 'lang'), code, fbf)
            fallbacks = set(open(fbf).read().split())          # banks the pack does not ship: they were the English words before s45
            langbanks = {b for kinds in cellmap.values() for b in kinds}
            variants = ([] if a.no_edited else ['edited']) + (['stock'] if a.stock else [])
            for variant in variants:
                for ch in chapters:
                    key = '%s/%s/ch%d' % (code, variant, ch)
                    notes = []
                    stop()
                    set_language(base_ini, code)
                    if os.path.exists(userfile(code)): os.remove(userfile(code))
                    if variant == 'edited': shutil.copy(markers, userfile(code))
                    wl = os.path.join(tmp, '%s-ch%d.words.jsonl' % (variant, ch))
                    ok = True
                    try:
                        reached, crashed, how, questions = run_chapter(ch, tmp, a.warp, a.timeout, wl, shots, code + '-' + variant)
                        log = read_log(wl)
                        notes.append('%d words assigned; %s' % (len(log), how))
                        if crashed: ok = False; notes.append('CRASH / ctl socket gone')
                        if not reached: ok = False; notes.append('result screen NOT reached')
                        if not log: ok = False; notes.append('no word assigned')
                        by_bank = {}
                        for w in log:
                            kinds = cellmap.get(w['text'], {})
                            if variant == 'edited':
                                if a.twins:
                                    kind = 'marker' if kinds else 'foreign'
                                else:
                                    if w['bank'] not in langbanks and not a.twins:
                                        kind = 'fallback'                          # the language ships no such bank: the built-in English list is used
                                    else:
                                        kind = kinds.get(w['bank'], 'foreign')       # the bank the game took it from must be the bank the marker is in
                            else:
                                kind = 'marker' if kinds else 'stock'
                            by_bank.setdefault(w['bank'] or '(none)', {}).setdefault(kind, []).append(w['text'])
                        summary = {b: {k: len(v) for k, v in d.items()} for b, d in by_bank.items()}
                        notes.append('banks %s' % json.dumps(summary, ensure_ascii=False, sort_keys=True))
                        viaFb = sum(len(v) for b, d in by_bank.items() if b in fallbacks for v in d.values())
                        markersFb = sum(len(d.get('marker', [])) for b, d in by_bank.items() if b in fallbacks)
                        notes.append('%d words from %d banks the pack does not ship (%d of them markers)' % (viaFb, len(fallbacks), markersFb))
                        if variant == 'edited' and not a.twins and viaFb != markersFb:
                            ok = False; notes.append('words of a formerly-English bank that are not the user\'s markers')
                        if variant == 'edited' and not a.twins:
                            for b, d in sorted(by_bank.items()):
                                if 'fallback' in d:
                                    notes.append('FALLBACK (language has no bank %s, built-in English words): %s' % (b, sorted(set(d['fallback']))[:6]))
                                if 'shipped' in d:   # entries the helper could not lengthen (80-cell limit): unedited by construction, a note
                                    notes.append('unedited long entries of bank %s drawn: %d' % (b, len(d['shipped'])))
                                if 'foreign' in d and b not in KNOWN_FALLBACK:
                                    ok = False
                                    notes.append('FOREIGN words from bank %s: %s' % (b, sorted(set(d['foreign']))[:8]))
                        if variant == 'edited' and a.twins:
                            ids = {}
                            for w in log:
                                ids.setdefault(w['text'], set()).add(w['glyphs'])
                            multi = {k: sorted(v) for k, v in ids.items() if k in cellmap and len(v) > 1}
                            notes.append('texts drawn with more than one symbol set (same letters, different records): %d, e.g. %s' % (len(multi), list(multi.items())[:2]))
                            if not multi:
                                ok = False; notes.append('no same-letters text was drawn with two different symbol sets')
                        if variant == 'stock':
                            if any(k == 'marker' for d in by_bank.values() for k in d):
                                ok = False; notes.append('stock run shows marker words')
                        if variant == 'edited' and questions:
                            notes.append('questions seen: %d' % len(questions))
                    except Exception as ex:   # noqa
                        ok = False; notes.append('exception: %r' % (ex,))
                    stop()
                    if os.path.exists(userfile(code)): os.remove(userfile(code))
                    results[key] = {'ok': ok, 'notes': notes}
                    print(key, 'PASS' if ok else 'FAIL', *notes, flush=True)
    finally:
        stop()
        open(INI, 'w').write(base_ini)
        for c in a.lang.split(','):
            if os.path.exists(userfile(c)): os.remove(userfile(c))
    json.dump(results, open(os.path.join(a.out, 'results.json'), 'w'), indent=1, ensure_ascii=False)
    bad = [k for k, v in results.items() if not v['ok']]
    print('%d runs, %d failed%s' % (len(results), len(bad), ': ' + ' '.join(bad) if bad else ''))
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
