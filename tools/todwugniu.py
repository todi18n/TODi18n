#!/usr/bin/env python3
"""Toneless Wugniu-style romanisation for the Shanghainese (Wu) dictionary.

  todwugniu.py "zaonhe"                    split a run-together reading
  todwugniu.py "上海" "zaon he"             pair hanzi with their reading

A dictionary line is `HANZI READING`, written like the Mandarin one
(todpinyin.py): one token per syllable (`zaon he`) or a run-together word split
by the syllable table. Tones are left out and so is the tone-number of Wugniu;
the typed line is plain a-z. Checked syllables end in `q` (the glottal stop of
the entering tones: `veq` 勿, `aq laq` 阿拉).

The scheme follows Wugniu where it could be recalled, and is otherwise our own
(a Wu has no single standard); it is a spelling for typing, not a phonology:

  initials  p ph b m f v | t th d n l | ts tsh s z | c ch j gn sh zh | k kh g ng h gh
            (c ch j = tɕ tɕʰ dʑ, gn = ȵ, sh zh = ɕ ʑ, gh = ɦ before the plain vowels)
  glides    a vowel-initial syllable is one with a glottal stop (`i`, `ia`, `ua`);
            the voiced zero initial is `y` before i/ü (`yi`, `ya`, `yu`) and `w`
            before u (`wu`, `wa`, `wen`).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todpinyin  # noqa: E402

LABIAL = 'p ph b m f v'.split()
DENTAL = 't th d n l'.split()
SIBILANT = 'ts tsh s z'.split()
PALATAL = 'c ch j gn sh zh'.split()
VELAR = 'k kh g h'.split()

# finals, by what may precede them
PLAIN = 'a o au e eu oe an aon en on aq eq oq'.split()          # no glide
I_FINALS = 'i iu ia iau ieu ioe in iun ian iaon ion iq iuq iaq ioq'.split()
U_FINALS = 'ua uo uan uaon ue uen uaq ueq'.split()
SYLLABIC = 'y'                                                   # ɿ after a sibilant


def _build():
    out = set('m ng'.split())
    for ini in LABIAL + DENTAL:
        out |= {ini + f for f in PLAIN + ['u']}
        if ini not in ('f', 'v'):
            out |= {ini + f for f in I_FINALS}
    for ini in SIBILANT:
        out |= {ini + f for f in PLAIN + ['u', SYLLABIC]}
    out |= {'fiau', 'viau'}                                       # 覅 (勿要)
    for ini in PALATAL:
        out |= {ini + f for f in I_FINALS}
    for ini in VELAR:
        out |= {ini + f for f in PLAIN + ['u'] + U_FINALS}
    out |= {'ng' + f for f in PLAIN + ['u']}
    out |= {'gh' + f for f in PLAIN}
    out |= set(PLAIN + ['u'] + I_FINALS + U_FINALS)               # glottal stop initial
    for f in I_FINALS:                                            # voiced zero initial, y-
        out.add('y' + f[1:] if f != 'i' else 'yi')
    out |= {'w' + f[1:] for f in U_FINALS} | {'wu'}
    return out


SYLLABLES = _build()

VOWEL_START = set('aeiou')


def normalize(text):
    return text.lower()


def starts_word_only(syllable):
    return syllable[0] in VOWEL_START or syllable in ('m', 'ng')


def splits(run, first=True):
    """All ways to cut a run-together reading into syllables."""
    if not run:
        return [[]]
    out = []
    for n in range(1, min(6, len(run)) + 1):
        head = run[:n]
        if head in SYLLABLES and (first or not starts_word_only(head)):
            out += [[head] + rest for rest in splits(run[n:], first=False)]
    return out


def split(run):
    """The syllables of a run-together reading (apostrophes mark the starts)."""
    found = []
    for part in normalize(run).split("'"):
        options = splits(part)
        if not options:
            raise ValueError(f'{run!r}: {part!r} is not a Wugniu syllable run')
        if len(options) > 1:
            raise ValueError(f'{run!r} can be split {len(options)} ways: add apostrophes')
        found += options[0]
    return found


def pair(hanzi, reading):
    return todpinyin.pair(hanzi, reading, split=split, normalize=normalize)


def layout(hanzi, reading):
    return todpinyin.layout(hanzi, reading, split=split, normalize=normalize)


def main():
    if len(sys.argv) == 2:
        print(' '.join(split(sys.argv[1])))
    elif len(sys.argv) == 3:
        for ch, syl in pair(sys.argv[1], sys.argv[2]):
            print(ch, syl)
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
