#!/usr/bin/env python3
"""Language profiles (lang/*.toml): extra letters and how they are mapped.

  todlang.py LANG   print a summary of a profile

An extra letter reuses the font cell and the code of an ASCII character the
language does without (its "cell"). Word lists store the letter as that
character, the patched exe maps the typed letter to it, and the font tool
draws the letter into its cell.

A script with joined letters (Arabic) also gives a letter's lower-case cell
its joined shape: a letter with `joins` sits on an upper-case letter cell
(its shape when nothing follows) and words store it as the lower-case one
where the next character is a letter of the profile. The profile's
`connector` cell holds the stroke drawn on the right of a letter the one
before joins to, and `rtl` has the patched game draw the words right to
left.

With `scale = "font"` (Russian) the `render` letters keep the proportions
of the TrueType font: its capitals as tall as the sheet's, on the sheet's
baseline, a letter that `descends` on that of g p q y. `like` then only
says which letter's width and position in the word box it gets.
"""
import sys
import tomllib
import unicodedata
from dataclasses import dataclass, field
from pathlib import Path

LANG_DIR = Path(__file__).resolve().parent.parent / 'lang'


@dataclass
class Letter:
    char: str
    cell: str
    base: str = ''
    marks: list = field(default_factory=list)
    render: str = ''
    parts: str = ''        # two letters joined into one (œ from o and e)
    like: str = ''
    case: str = ''
    joins: bool = False

    @property
    def descends(self):
        """Hangs below the line (measured like g j p q y, or with a cedilla
        on a cell the game draws lower; elsewhere the cedilla stays inside)."""
        base = self.base or self.like
        return bool(base) and base in 'gjpqy' or 'cedilla' in self.marks and 'g' <= self.cell <= 'y'


@dataclass
class Profile:
    code: str
    name: str
    menu: str              # ASCII name for the Options screen
    weight: int
    letters: dict          # char -> Letter, in profile order
    aliases: dict          # char -> char
    ascii: dict            # char -> ASCII replacement
    rtl: bool = False      # words are drawn right to left
    font: str = ''         # TrueType font for `render`, at a fixed size
    advance: float = 0.0   # glyph advance of every letter cell, if not 0
    connector: str = ''    # cell of the joining stroke
    scale: str = 'like'    # `render` letters: stretched to their `like` letter, or 'font' size
    hanzi: bool = False    # the words are Chinese: hanzi drawn from the font's kanji records
    hanzi_set: str = 'gb'  # hanzi: the character set in the kanji records, `gb` (simplified), `big5` (traditional, Cantonese) or `wu` (gb plus Wu characters)
    reading: str = 'pinyin'  # hanzi: the typed line, `pinyin`, `jyutping` or `wugniu`
    script: str = 'devanagari'  # akshara scripts: devanagari, bengali, marathi, telugu, tamil or javanese (todakshara.SCRIPTS)
    akshara: bool = False  # the words are Hindi: letters on cells, aksharas drawn in the kanji records (todakshara.py)
    japanese: bool = False  # the words are Japanese: kana and kanji from the font's own records, typed as romaji
    vietnamese: bool = False  # the words are Vietnamese: letters with marks from the kanji records, typed as Telex
    keys: dict = field(default_factory=dict)  # ASCII key -> letter: typed on a Latin layout (Korean on a US or Korean keyboard)
    ascii_always: bool = False  # the ASCII spellings are accepted on every layout, not only where the letter is missing

    @property
    def cells(self):
        """ASCII characters given up for the extra letters."""
        cells = {l.cell for l in self.letters.values()}
        cells |= {l.cell.lower() for l in self.letters.values() if l.joins}
        return cells | ({self.connector} if self.connector else set())

    def font_text(self, text):
        """Text with extra letters replaced by their cell characters."""
        text = unicodedata.normalize('NFC', text)
        for c in self.letters:      # a letter NFC would split (য় = য + nukta) stays one
            split = unicodedata.normalize('NFC', c)
            if split != c:
                text = text.replace(split, c)
        taken = sorted(set(text) & self.cells)
        if taken:
            raise ValueError(f'{"".join(taken)!r} is used for {self.name} letters: {text!r}')
        for src, dst in self.aliases.items():
            text = text.replace(src, dst)
        out = []
        for i, c in enumerate(text):
            l = self.letters.get(c)
            if not l:
                out.append(c)
            elif l.joins and text[i + 1:i + 2] in self.letters:
                out.append(l.cell.lower())
            else:
                out.append(l.cell)
        return ''.join(out)

    def from_font_text(self, text):
        """Font text back to the letters (both cells of a joining letter)."""
        back = {l.cell: c for c, l in self.letters.items()}
        back.update({l.cell.lower(): c for c, l in self.letters.items() if l.joins})
        return ''.join(back.get(ch, ch) for ch in text)

    def ascii_text(self, text):
        text = unicodedata.normalize('NFC', text)
        for src, dst in self.ascii.items():
            text = text.replace(src, dst)
        return text

    def is_extra(self, c):
        return c in self.letters or c in self.aliases


def load(code):
    path = LANG_DIR / f'{code}.toml'
    if not path.exists():
        known = ', '.join(sorted(p.stem for p in LANG_DIR.glob('*.toml')))
        raise SystemExit(f'no language profile {path} (known: {known})')
    raw = tomllib.loads(path.read_text(encoding='utf-8'))
    letters = {c: Letter(char=c, **spec) for c, spec in raw.get('letters', {}).items()}
    p = Profile(code=code, name=raw.get('name', code), menu=raw.get('menu', code),
                weight=raw.get('weight', 6), letters=letters,
                aliases=raw.get('aliases', {}), ascii=raw.get('ascii', {}),
                rtl=raw.get('rtl', False), font=raw.get('font', ''),
                advance=raw.get('advance', 0.0), connector=raw.get('connector', ''),
                scale=raw.get('scale', 'like'), hanzi=raw.get('hanzi', False) or raw.get('akshara', False) or raw.get('vietnamese', False),
                akshara=raw.get('akshara', False), script=raw.get('script', 'devanagari'),
                ascii_always=raw.get('ascii_always', False), keys=raw.get('keys', {}),
                hanzi_set=raw.get('hanzi_set', 'gb'), reading=raw.get('reading', 'pinyin'),
                japanese=raw.get('japanese', False), vietnamese=raw.get('vietnamese', False))
    check(p)
    return p


def check(p):
    if p.japanese and not p.hanzi:
        raise SystemExit(f'{p.code}: japanese needs hanzi = true (the two-line word box)')
    if p.hanzi_set not in ('gb', 'big5', 'wu'):
        raise SystemExit(f'{p.code}: hanzi_set must be "gb", "big5" or "wu", not {p.hanzi_set!r}')
    if p.reading not in ('pinyin', 'jyutping', 'wugniu'):
        raise SystemExit(f'{p.code}: reading must be "pinyin", "jyutping" or "wugniu", not {p.reading!r}')
    if p.akshara and p.japanese:
        raise SystemExit(f'{p.code}: akshara and japanese exclude each other')
    cells = [l.cell for l in p.letters.values()]
    cells += [l.cell.lower() for l in p.letters.values() if l.joins] + [p.connector] * bool(p.connector)
    if len(set(cells)) != len(cells):
        raise SystemExit(f'{p.code}: two letters share a cell')
    if p.scale not in ('like', 'font'):
        raise SystemExit(f'{p.code}: scale must be "like" or "font", not {p.scale!r}')
    for l in p.letters.values():
        if len(l.cell) != 1 or not l.cell.isascii():
            raise SystemExit(f'{p.code}: cell of {l.char!r} must be one ASCII character')
        if l.joins and not (l.cell.isascii() and l.cell.isupper()):
            raise SystemExit(f'{p.code}: joining {l.char!r} needs an upper-case letter cell')
        if l.joins and not p.connector:
            raise SystemExit(f'{p.code}: joining letters need a connector cell')
        if (bool(l.base) + bool(l.render) + bool(l.parts)) != 1:
            raise SystemExit(f'{p.code}: {l.char!r} needs one of base, render or parts')
        if l.parts and not (len(l.parts) == 2 and l.parts.isascii() and l.parts.isalpha() and l.like):
            raise SystemExit(f'{p.code}: parts of {l.char!r} must be two ASCII letters, with like')
        # the input hook compares single UTF-16 code units
        if len(l.char) != 1 or ord(l.char) > 0xffff:
            raise SystemExit(f'{p.code}: {l.char!r} must be one character from the BMP')
        if l.case and l.case not in p.letters and not (l.case.isascii() and l.case.isalpha()):
            raise SystemExit(f'{p.code}: case partner {l.case!r} of {l.char!r} is unknown')
    for src, dst in p.aliases.items():
        if dst not in p.letters:
            raise SystemExit(f'{p.code}: alias {src!r} -> {dst!r} is not a letter')


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    p = load(sys.argv[1])
    print(f'{p.name} ({p.code})')
    for l in p.letters.values():
        how = (f'{l.base} + {", ".join(l.marks)}' if l.base
               else f'{l.parts[0]} joined with {l.parts[1]}' if l.parts
               else f'rendered like {l.like}' if l.like else 'rendered')
        if l.joins:
            how += f', joined on {l.cell.lower()!r}'
        print(f'  {l.char}  cell {l.cell!r}  {how}' + (f'  case {l.case}' if l.case else ''))


if __name__ == '__main__':
    main()
