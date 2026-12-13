#!/usr/bin/env python3
"""Build a complete set of word lists from a dictionary directory.

  builddict.py check DICTDIR --lang LANG [--ascii]          validate, print stats
  builddict.py build DICTDIR OUTDIR --lang LANG [--ascii]   write Z*.bin files

--lang selects the language profile (lang/LANG.toml). Its extra letters are
written for the patched font and exe (tools/todfont.py, tools/todpatch.py);
with --ascii they are replaced by ASCII (e.g. ä -> ae) for the unpatched game.

Dictionary layout (all files UTF-8; "#" lines are comments, except in
ze05-sets.txt where a "#" line may title a set):

  pool/*.txt        main word pool, one entry per line; sorted into the
                    Z000 level files by difficulty
  ze01-quiz.txt     item quizzes, blank-line separated blocks:
                      ? question
                      + right answer   (exactly 8)
                      - wrong answer   (exactly 10)
  ze03-tricky.txt   twisted words, one per line
  ze04-stories.txt  four-line jokes, blank-line separated blocks of 4 lines
  ze05-sets.txt     sets of 10 related words, blank-line separated blocks
  ze07-drill.txt    symbol drill: two blank-line separated blocks, one entry
                    per line (2-character and 3-character drill); not used
                    with --ascii (it replaces the symbol drill whose
                    symbols the extra letters take over)
  ze06-choices.txt  personality questions, blank-line separated blocks:
                      ? question
                      0 sensible answer
                      1 cheeky answer
                      2 weird answer   (any order; shown in this order)

Missing files or fewer blocks than the game has leave the remaining original
files untouched (they are simply not written).
"""
import argparse
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todlang  # noqa: E402
import todwords as T  # noqa: E402
import todhanzi as H  # noqa: E402
import todjyutping as J  # noqa: E402
import todwugniu as W  # noqa: E402
import todpinyin as P  # noqa: E402
import todkana as K  # noqa: E402
import todakshara as A  # noqa: E402
import todviet as V  # noqa: E402

# Z000 level files and their difficulty ranges (inclusive), as in the
# original data. Ranges overlap at the top; files in a tuple are identical.
POOL_LEVELS = [
    (('Z000L010',), 0, 19),
    (('Z000L020',), 20, 29),
    (('Z000L030',), 30, 39),
    (('Z000L040',), 40, 49),
    (('Z000L050',), 50, 59),
    (('Z000L060',), 60, 69),
    (('Z000L070',), 70, 79),
    (('Z000L080',), 80, 89),
    (('Z000L090',), 90, 99),
    (('Z000L100', 'Z000L110'), 100, 119),
    (('Z000L120', 'Z000L130'), 120, 139),
    (('Z000L140', 'Z000L150'), 140, 159),
    (('Z000L160', 'Z000L170'), 150, 172),
    (('Z000L180', 'Z000L190', 'Z000L200'), 160, 1000),
]
POOL_MAX_LEN = 41

# (prefix, number of files, max text length)
MODES = {
    'ze01': ('ZE01', 99, 25),   # questions may be up to 37
    'ze03': ('ZE03', 1, 20),
    'ze04': ('ZE04', 147, 40),
    'ze05': ('ZE05', 76, 20),
    'ze06': ('ZE06', 68, 40),
}
ZE01_QUESTION_MAX_LEN = 37
ZE03_MAX_RECORDS = 120
ZE07_FILES = (('ZE07L101', 'ZE07L102'), ('ZE07L201', 'ZE07L202'))
ZE07_MAX_LEN = 4
ZE07_MAX_RECORDS = 255  # 8-bit count in the game
# The game reads each word file into a fixed buffer of this size; longer
# files are truncated and crash it.
MAX_FILE_SIZE = 0xd000


class Errors(list):
    def add(self, where, msg):
        self.append(f'{where}: {msg}')


def read_lines(path, keep_titles=False):
    """Yield (lineno, line) without comments; blank lines are kept."""
    for n, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        line = line.rstrip()
        if line.startswith('#') and not keep_titles:
            continue
        yield n, line


def blocks(path, keep_titles=False):
    """Split a file into blank-line separated blocks of (lineno, line)."""
    cur = []
    for n, line in read_lines(path, keep_titles):
        if line.strip():
            cur.append((n, line))
        elif cur:
            yield cur
            cur = []
    if cur:
        yield cur


def hanzi_block(spans, charset='gb'):
    """Hidden block of a Chinese word: 01 n, then n x (start, end, sjis hi, sjis lo)
    with each character's syllable (or punctuation) span in the word."""
    if len(spans) > 255:
        raise ValueError(f'{len(spans)} characters')
    out = bytearray([1, len(spans)])
    for ch, start, end in spans:
        if ch in P.PUNCT:
            code = ch.encode('shift_jis')
        else:
            code = H.sjis_table(charset).get(ch)
            if code is None:
                raise ValueError(f'{ch!r} has no glyph in the font (only the 6,398 hanzi of the {charset} set)')
            code = code.to_bytes(2, 'big')
        out += bytes([start, end]) + code
    return bytes(out)


def hanzi_record(line, where, errs, max_len, mode, value):
    """A Chinese entry, `HANZI PINYIN` (or `HANZI JYUTPING` for a Cantonese
    profile): the reading is the word, its hidden block (after a NUL) places the
    hanzi above their syllables."""
    profile, ascii = mode
    hanzi, _, pinyin = line.strip().partition(' ')
    try:
        visible, spans = {'jyutping': J, 'wugniu': W}.get(profile.reading, P).layout(hanzi, pinyin)
        text = T.normalize(visible, profile, ascii)
        block = hanzi_block(spans, profile.hanzi_set)
        glyphs = T.glyphs_for(text)
    except ValueError as e:
        errs.add(where, str(e))
        return None
    if len(text) > max_len:
        errs.add(where, f'{len(text)} chars > {max_len}: {text!r}')
    diff = T.difficulty(visible, profile)
    return ((value or 0) << 16 | diff, text + '\0' + block.decode('latin-1'), glyphs)


def kana_block(spans):
    """Hidden block of a Japanese word: 01 n, then n x (start, end, sjis hi, sjis lo),
    the same as a Chinese word's, with the character's own Shift-JIS code."""
    if len(spans) > 255:
        raise ValueError(f'{len(spans)} characters')
    out = bytearray([1, len(spans)])
    for ch, start, end in spans:
        try:
            code = ch.encode('cp932')
        except UnicodeEncodeError:
            raise ValueError(f'{ch!r} is not in JIS X 0208 (the font has no glyph)') from None
        # the font has JIS X 0208 only, not the NEC and IBM additions of cp932 (rows 0x87, 0xed-0xfc)
        if len(code) != 2 or not (0x81 <= code[0] <= 0x84 or 0x88 <= code[0] <= 0x9f or 0xe0 <= code[0] <= 0xea):
            raise ValueError(f'{ch!r} is not in JIS X 0208 (the font has no glyph)')
        out += bytes([start, end]) + code
    return bytes(out)


def kana_record(line, where, errs, max_len, mode, value):
    """A Japanese entry, `TEXT` or `TEXT READING` (kana; needed with kanji): the
    word is the reading typed as romaji, its hidden block (after a NUL) the
    characters shown above it."""
    profile, ascii = mode
    text, _, reading = line.strip().partition(' ')
    try:
        visible, spans = K.layout(text, reading.strip() or None, max_len)
        word = T.normalize(visible, profile, ascii)
        block = kana_block(spans)
        glyphs = T.glyphs_for(word)
    except ValueError as e:
        errs.add(where, str(e))
        return None
    if len(word) > max_len:
        errs.add(where, f'{len(word)} chars > {max_len}: {word!r}')
    diff = T.difficulty(visible, profile)
    return ((value or 0) << 16 | diff, word + '\0' + block.decode('latin-1'), glyphs)


def akshara_record(line, where, errs, max_len, mode, value):
    """A Hindi entry: the word typed code point by code point, its hidden block
    (after a NUL) places the shaped aksharas above it (spaces get none)."""
    profile, ascii = mode
    sc = A.script_of(profile)
    source = A.prepare(line.strip(), sc)
    try:
        text = T.normalize(source, profile, ascii)
        codes = A.sjis_table(sc.clusters)
        spans = [(c, s, e) for c, s, e in A.spans(source, sc) if c != ' ']
        missing = [c for c, _, _ in spans if c not in codes]
        if missing:
            raise ValueError(f'{missing[0]!r} is not in {sc.clusters.name} (run todakshara.py scan)')
        if len(spans) > 255:
            raise ValueError(f'{len(spans)} clusters')
        block = bytes([2, len(spans)])    # marker 2: joined spacing
        for c, s, e in spans:
            block += bytes([s, e]) + codes[c].to_bytes(2, 'big')
        glyphs = T.glyphs_for(text)
    except ValueError as e:
        errs.add(where, str(e))
        return None
    if len(text) > max_len:
        errs.add(where, f'{len(text)} chars > {max_len}: {text!r}')
    diff = T.difficulty(source, profile)
    return ((value or 0) << 16 | diff, text + '\0' + block.decode('latin-1'), glyphs)


def viet_record(line, where, errs, max_len, mode, value):
    """A Vietnamese entry: the word is the text typed as Telex, its hidden block
    (after a NUL) places the letters of the text above it (marker 3: narrow spacing, spaces leave a gap)."""
    profile, ascii = mode
    try:
        typed, spans = V.layout(line)
        text = T.normalize(typed, profile, ascii)
        codes = V.sjis_table()
        missing = [c for c, _, _ in spans if c not in codes]
        if missing:
            raise ValueError(f'{missing[0]!r} has no slot in {V.CLUSTERS.name}')
        if len(spans) > 40:
            raise ValueError(f'{len(spans)} letters (at most 40 are drawn above)')
        block = bytes([3, len(spans)])
        for c, s, e in spans:
            block += bytes([s, e]) + codes[c].to_bytes(2, 'big')
        glyphs = T.glyphs_for(text)
    except ValueError as e:
        errs.add(where, str(e))
        return None
    if len(text) > max_len:
        errs.add(where, f'{len(text)} chars > {max_len}: {text!r}')
    diff = T.difficulty(text, profile)
    return ((value or 0) << 16 | diff, text + '\0' + block.decode('latin-1'), glyphs)


def record(text, where, errs, max_len, mode, value=None):
    profile, ascii = mode
    if profile is not None and profile.vietnamese:
        return viet_record(text, where, errs, max_len, mode, value)
    if profile is not None and profile.akshara:
        return akshara_record(text, where, errs, max_len, mode, value)
    if profile is not None and profile.japanese:
        return kana_record(text, where, errs, max_len, mode, value)
    if profile is not None and profile.hanzi:
        return hanzi_record(text, where, errs, max_len, mode, value)
    try:
        source = unicodedata.normalize('NFC', text.strip())
        text = T.normalize(text.strip(), profile, ascii)
    except ValueError as e:
        errs.add(where, str(e))
        return None
    if not text:
        errs.add(where, 'empty text')
        return None
    if len(text) > max_len:
        errs.add(where, f'{len(text)} chars > {max_len}: {text!r}')
    try:
        glyphs = T.glyphs_for(text)
    except ValueError as e:
        errs.add(where, str(e))
        return None
    # with cell characters, rate the extra letters rather than the stand-ins
    diff = T.difficulty(text if ascii else source, profile)
    return ((value or 0) << 16 | diff, text, glyphs)


def build_pool(d, mode, errs):
    entries, seen = [], set()
    for path in sorted((d / 'pool').glob('*.txt')):
        for n, line in read_lines(path):
            if not line.strip():
                continue
            r = record(line, f'{path.name}:{n}', errs, POOL_MAX_LEN, mode)
            if r and r[1] not in seen:
                seen.add(r[1])
                entries.append(r)
    out = {}
    for names, lo, hi in POOL_LEVELS:
        recs = sorted((r for r in entries if lo <= r[0] <= hi), key=lambda r: r[0])
        for name in names:
            out[name] = recs
    return out, len(entries)


def build_quiz(path, mode, errs):
    files = []
    for b in blocks(path):
        where = f'{path.name}:{b[0][0]}'
        kinds = [line[:1] for _, line in b]
        if kinds != ['?'] + ['+'] * 8 + ['-'] * 10:
            errs.add(where, 'quiz block must be "?" + 8x "+" + 10x "-"')
            continue
        recs = [record(b[0][1][1:], where, errs, ZE01_QUESTION_MAX_LEN, mode)]
        recs += [record(line[1:], f'{path.name}:{n}', errs, MODES['ze01'][2], mode)
                 for n, line in b[1:]]
        files.append(recs)
    return files


def build_choices(path, mode, errs):
    files = []
    for b in blocks(path):
        where = f'{path.name}:{b[0][0]}'
        kinds = [line[:1] for _, line in b]
        if len(b) != 4 or kinds[0] != '?' or sorted(kinds[1:]) != ['0', '1', '2']:
            errs.add(where, 'choice block must be "?" + answers tagged 0, 1, 2')
            continue
        recs = [record(b[0][1][1:], where, errs, MODES['ze06'][2], mode)]
        recs += [record(line[1:], f'{path.name}:{n}', errs, MODES['ze06'][2],
                        mode, value=int(line[0])) for n, line in b[1:]]
        files.append(recs)
    return files


def build_fixed_blocks(path, size, max_len, mode, errs, keep_titles=False):
    files = []
    for b in blocks(path, keep_titles):
        lines = [(n, line) for n, line in b if not line.startswith('#')]
        if not lines:  # a block of comments only
            continue
        if len(lines) != size:
            errs.add(f'{path.name}:{b[0][0]}', f'block has {len(lines)} lines, expected {size}')
            continue
        files.append([record(line, f'{path.name}:{n}', errs, max_len, mode)
                      for n, line in lines])
    return files


def build(d, mode):
    """Return ({file stem: records}, stats lines, errors)."""
    errs, out, stats = Errors(), {}, []
    if (d / 'pool').is_dir():
        pool, total = build_pool(d, mode, errs)
        out.update(pool)
        stats.append(f'pool: {total} unique entries')
        for names, lo, hi in POOL_LEVELS:
            recs = pool[names[0]]
            lens = [len(t.split('\0')[0]) for _, t, _ in recs]  # without a hidden block
            span = f'len {min(lens)}-{max(lens)}' if recs else 'EMPTY (originals kept)'
            stats.append(f'  {"/".join(n[-3:] for n in names):12} {lo:3d}-{hi:<4d} {len(recs):5d} entries  {span}')
            if not recs:
                for n in names:
                    del out[n]

    sources = {
        'ze01': ('ze01-quiz.txt', lambda p: build_quiz(p, mode, errs)),
        'ze03': ('ze03-tricky.txt', None),
        'ze04': ('ze04-stories.txt', lambda p: build_fixed_blocks(p, 4, 40, mode, errs)),
        'ze05': ('ze05-sets.txt', lambda p: build_fixed_blocks(p, 10, 20, mode, errs, True)),
        'ze06': ('ze06-choices.txt', lambda p: build_choices(p, mode, errs)),
    }
    for kind, (fname, fn) in sources.items():
        prefix, nfiles, max_len = MODES[kind]
        path = d / fname
        if not path.exists():
            stats.append(f'{prefix}: no {fname} (originals kept)')
            continue
        if kind == 'ze03':
            recs = [record(line, f'{fname}:{n}', errs, max_len, mode)
                    for n, line in read_lines(path) if line.strip()]
            if len(recs) > ZE03_MAX_RECORDS:
                errs.add(fname, f'{len(recs)} entries > {ZE03_MAX_RECORDS}')
            files = [recs] if recs else []
        else:
            files = fn(path)
        if len(files) > nfiles:
            errs.add(fname, f'{len(files)} blocks, but the game has only {nfiles} files')
        stats.append(f'{prefix}: {len(files)}/{nfiles} files from {fname}')
        for i, recs in enumerate(files[:nfiles]):
            out[f'{prefix}L{101 + i}'] = recs
    path = d / 'ze07-drill.txt'
    if path.exists() and mode[1]:
        # the drill practises the letters that replace the original symbols
        stats.append('ZE07: ze07-drill.txt not used with --ascii (originals kept)')
    elif path.exists():
        drills = [[record(line, f'{path.name}:{n}', errs, ZE07_MAX_LEN, mode)
                   for n, line in b] for b in blocks(path)]
        if len(drills) != 2:
            errs.add(path.name, f'{len(drills)} blocks, expected 2')
        for names, recs in zip(ZE07_FILES, drills):
            if len(recs) > ZE07_MAX_RECORDS:
                errs.add(path.name, f'{len(recs)} entries > {ZE07_MAX_RECORDS}')
            for name in names:
                out[name] = recs
        stats.append(f'ZE07: {len(drills)}/2 drills from {path.name}')
    else:
        stats.append('ZE07: no ze07-drill.txt (originals kept)')
    for name, recs in out.items():
        if any(r is None for r in recs):
            continue
        size = len(T.encode(recs))
        if size > MAX_FILE_SIZE:
            errs.add(name, f'{size} bytes > {MAX_FILE_SIZE} (game buffer); drop entries')
    return out, stats, errs


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('cmd', choices=['check', 'build'])
    ap.add_argument('dict')
    ap.add_argument('out', nargs='?')
    ap.add_argument('--lang', required=True, help='language profile (lang/LANG.toml)')
    ap.add_argument('--ascii', action='store_true',
                    help='write extra letters as ASCII for the unpatched game')
    a = ap.parse_args()
    if a.cmd == 'build' and not a.out:
        ap.error('build needs OUTDIR')
    out, stats, errs = build(Path(a.dict), (todlang.load(a.lang), a.ascii))
    print('\n'.join(stats))
    if errs:
        print(f'\n{len(errs)} error(s):', *errs[:200], sep='\n  ')
        sys.exit(1)
    if a.cmd == 'build':
        outdir = Path(a.out)
        outdir.mkdir(parents=True, exist_ok=True)
        for name, recs in sorted(out.items()):
            (outdir / f'{name}.bin').write_bytes(T.encode(recs))
        print(f'\nwrote {len(out)} files to {outdir}')


if __name__ == '__main__':
    main()
