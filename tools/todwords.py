#!/usr/bin/env python3
"""Convert Typing of the Dead word lists (word/Z*.bin) to and from text.

  todwords.py dump  FILE.bin [FILE.txt]   decode a word list to text
  todwords.py build FILE.txt FILE.bin     encode a text file into a word list
  todwords.py check WORDDIR               verify dump+build is byte-identical
                                          for every original file

Text format: one record per line, "VALUE<TAB>TEXT". VALUE is the original
record value (difficulty in the low 16 bits, mode-specific flags in the high
16 bits). Write "auto" (or omit VALUE and the tab) to compute the difficulty
from the text. Lines starting with "#" and empty lines are ignored.
Record order matters for some modes (quiz questions are followed by their
answers), so keep the order when editing such files.
"""
import argparse
import struct
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todlang  # noqa: E402

XOR_KEY = 0x41
END = 0xffffffff

# Glyph code per character, as used by the game's word font.
GLYPHS = {' ': 0xea, '!': 0xe4, '"': 0xf2, '#': 0xed, '$': 0xec, '%': 0xe9,
          '&': 0xf3, "'": 0xeb, '(': 0xf5, ')': 0xf6, '*': 0xf8, ',': 0xf0,
          '-': 0xf1, '.': 0xef, '/': 0xf4, ':': 0xf7, '?': 0xe3, '@': 0xee}
GLYPHS.update({chr(ord('0') + i): 0xa2 + i for i in range(10)})
GLYPHS.update({chr(ord('A') + i): 0xac + i for i in range(26)})
GLYPHS.update({chr(ord('a') + i): 0xc6 + i for i in range(26)})

# Per-character difficulty; a record's difficulty is the sum over its text.
# Fitted from the original data, exact for all but a few hand-tuned entries.
WEIGHTS = {' ': 2, "'": 8, ',': 10, '.': 10, '/': 10, '-': 11, '!': 12,
           '"': 12, '(': 12, ')': 12, ':': 12, '?': 12, '&': 13, '@': 13,
           '#': 14, '$': 14, '%': 14, '*': 14}
WEIGHTS.update(zip('0123456789', [10, 9, 10, 10, 11, 12, 12, 11, 11, 10]))
for c, w in zip('abcdefghijklmnopqrstuvwxyz',
                [3, 4, 5, 4, 4, 4, 4, 3, 4, 4, 4, 4, 5,
                 5, 4, 6, 6, 4, 3, 3, 4, 5, 4, 5, 4, 5]):
    WEIGHTS[c] = WEIGHTS[c.upper()] = w



def xor(data):
    return bytes(b ^ XOR_KEY for b in data)


def cstr(data, off):
    return data[off:data.index(b'\0', off)]


def decode(data):
    """Return [(value, text, glyphs)] from an encoded word list."""
    d = xor(data)
    recs, i = [], 0
    while True:
        value, o_text, o_glyph = struct.unpack_from('<III', d, i)
        if value == END:
            return recs
        recs.append((value, cstr(d, o_text).decode('ascii'), cstr(d, o_glyph)))
        i += 12


def glyphs_for(text):
    bad = sorted({c for c in text if c not in GLYPHS})
    if bad:
        raise ValueError(f'no glyph for {"".join(bad)!r} in {text!r}')
    return bytes(GLYPHS[c] for c in text)


def difficulty(text, profile=None):
    """Sum of character weights; extra letters of a profile score its weight."""
    return sum(profile.weight if profile and profile.is_extra(c) else WEIGHTS[c]
               for c in text)


def encode(recs):
    """Encode [(value, text, glyphs)] into a word list file."""
    table_size = 12 * (len(recs) + 1)
    table, strings = bytearray(), bytearray()
    seen = {}  # repeated texts share their strings, as in the originals

    def add(s):
        if strings:
            strings.extend(b'\xff' * (-len(strings) % 4))
        off = table_size + len(strings)
        strings.extend(s + b'\0')
        return off

    for value, text, glyphs in recs:
        key = (text, glyphs)
        if key not in seen:
            seen[key] = add(text.encode('latin-1')), add(glyphs)
        o_text, o_glyph = seen[key]
        table += struct.pack('<III', value, o_text, o_glyph)
    table += struct.pack('<III', END, 0, 0)
    return xor(bytes(table + strings))


def to_text(recs):
    lines = []
    for value, text, glyphs in recs:
        if glyphs != glyphs_for(text):
            lines.append(f'# original glyphs differ: {glyphs.hex()}')
        lines.append(f'{value}\t{text}')
    return '\n'.join(lines) + '\n'


def normalize(text, profile=None, ascii=False):
    """Text as stored in a word list: extra letters of the profile become
    their cell characters, or ASCII replacements with ascii=True."""
    if profile is None:
        return unicodedata.normalize('NFC', text)
    return profile.ascii_text(text) if ascii else profile.font_text(text)


def from_text(src, profile=None, ascii=False):
    recs = []
    for lineno, line in enumerate(src.splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        value, sep, text = line.partition('\t')
        if not sep:
            value, text = 'auto', line
        try:
            source = unicodedata.normalize('NFC', text)
            text = normalize(text, profile, ascii)
            glyphs = glyphs_for(text)
            if value == 'auto':
                value = difficulty(text if ascii or not profile else source, profile)
            else:
                value = int(value, 0)
        except ValueError as e:
            sys.exit(f'line {lineno}: {e}')
        recs.append((value, text, glyphs))
    if not recs:
        sys.exit('no records')
    return recs


def cmd_dump(a):
    out = to_text(decode(Path(a.bin).read_bytes()))
    if a.txt:
        Path(a.txt).write_text(out, encoding='utf-8')
    else:
        sys.stdout.write(out)


def cmd_build(a):
    profile = todlang.load(a.lang) if a.lang else None
    recs = from_text(Path(a.txt).read_text(encoding='utf-8'), profile, a.ascii)
    Path(a.bin).write_bytes(encode(recs))
    print(f'{a.bin}: {len(recs)} records')


def cmd_check(a):
    files = sorted(p for p in Path(a.dir).glob('Z*.bin'))
    failed = 0
    for p in files:
        orig = p.read_bytes()
        recs = decode(orig)
        # Rebuild from text, keeping the original glyph strings where the
        # game data disagrees with the text (a known typo).
        rebuilt = from_text(to_text(recs))
        rebuilt = [(v, t, g0) for (v, t, _), (_, _, g0) in zip(rebuilt, recs)]
        if encode(rebuilt) != orig:
            failed += 1
            print(f'MISMATCH {p.name}')
    print(f'{len(files) - failed}/{len(files)} files round-trip byte-identical')
    sys.exit(1 if failed else 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(required=True)
    p = sub.add_parser('dump')
    p.add_argument('bin')
    p.add_argument('txt', nargs='?')
    p.set_defaults(func=cmd_dump)
    p = sub.add_parser('build')
    p.add_argument('txt')
    p.add_argument('bin')
    p.add_argument('--lang', help='language profile (lang/LANG.toml) for extra letters')
    p.add_argument('--ascii', action='store_true',
                   help='write extra letters as ASCII (e.g. ä→ae) for the unpatched game')
    p.set_defaults(func=cmd_build)
    p = sub.add_parser('check')
    p.add_argument('dir')
    p.set_defaults(func=cmd_check)
    a = ap.parse_args()
    a.func(a)


if __name__ == '__main__':
    main()
