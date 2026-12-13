#!/usr/bin/env python3
"""Toneless pinyin for the Chinese dictionary: syllables and hanzi pairing.

  todpinyin.py "jiangshi"      split a run-together pinyin
  todpinyin.py "你好吗？" "ni hao ma?"  pair hanzi with their pinyin

A dictionary line is `HANZI PINYIN`. The pinyin is one token per syllable
(`ni hao`), or a run-together word split by the syllable table (`jiangshi`;
an apostrophe marks where a syllable starts with a vowel, as in xi'an).
Punctuation in the hanzi pairs with the ASCII punctuation of the pinyin, in
order. Typed v stands for ü (nv, lve), as in the game's keyboard.
"""
import sys

# Initial -> finals, toneless (ü is written ü here, v in the input).
FINALS = {
    'b': 'a ai an ang ao ei en eng i ie ian in ing iao o u',
    'p': 'a ai an ang ao ei en eng i ie ian in ing iao o ou u',
    'm': 'a ai an ang ao e ei en eng i ie ian in ing iao iu o ou u',
    'f': 'a an ang ei en eng o ou u',
    'd': 'a ai an ang ao e ei en eng i ia ian iao ie in ing iu ong ou u uan ui un uo',
    't': 'a ai an ang ao e ei en eng i ian iao ie ing ong ou u uan ui un uo',
    'n': 'a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu ong ou u uan ui un uo ü üe',
    'l': 'a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu ong ou u uan un uo ü üe',
    'g': 'a ai an ang ao e ei en eng ong ou u ua uai uan uang ui un uo',
    'k': 'a ai an ang ao e ei en eng ong ou u ua uai uan uang ui un uo',
    'h': 'a ai an ang ao e ei en eng ong ou u ua uai uan uang ui un uo',
    # the ü of these is written u: ju, que, xuan
    'j': 'i ia ian iang iao ie in ing iong iu u ue uan un',
    'q': 'i ia ian iang iao ie in ing iong iu u ue uan un',
    'x': 'i ia ian iang iao ie in ing iong iu u ue uan un',
    'zh': 'a ai an ang ao e ei en eng i ong ou u ua uai uan uang ui un uo',
    'ch': 'a ai an ang ao e ei en eng i ong ou u ua uai uan uang ui un uo',
    'sh': 'a ai an ang ao e ei en eng i ou u ua uai uan uang ui un uo',
    'r': 'an ang ao e en eng i ong ou u ua uan ui un uo',
    'z': 'a ai an ang ao e ei en eng i ong ou u uan ui un uo',
    'c': 'a ai an ang ao e ei en eng i ong ou u uan ui un uo',
    's': 'a ai an ang ao e ei en eng i ong ou u uan ui un uo',
    '': 'a ai an ang ao e ei en eng er o ou',
    'y': 'a an ang ao e i in ing o ong ou u uan ue un',
    'w': 'a ai an ang ei en eng o u',
}

SYLLABLES = set()
for _initial, _finals in FINALS.items():
    for _final in _finals.split():
        SYLLABLES.add(_initial + _final)
# ri: the r- syllables have no i of their own (zhi, chi, shi do come from the table)
SYLLABLES.add('ri')


def normalize(text):
    """Lower case, with v for ü."""
    return text.lower().replace('v', 'ü')


def splits(run, first=True):
    """All ways to cut a run-together pinyin into syllables. A syllable that
    starts with a vowel (ai, o, er...) only starts a word or follows an
    apostrophe, so `hao` is ha-o only with an apostrophe (ha'o)."""
    if not run:
        return [[]]
    out = []
    for n in range(1, min(6, len(run)) + 1):
        head = run[:n]
        if head in SYLLABLES and (first or head[0] not in 'aeiouü'):
            out += [[head] + rest for rest in splits(run[n:], first=False)]
    return out


def split(run):
    """The syllables of a run-together pinyin (apostrophes mark the starts)."""
    found = []
    for part in normalize(run).split("'"):
        options = splits(part)
        if not options:
            raise ValueError(f'{run!r}: {part!r} is not pinyin')
        if len(options) > 1:
            raise ValueError(f'{run!r} can be split {len(options)} ways: add apostrophes')
        found += options[0]
    return found


MARKS = ',.?!:;'

PUNCT = {'，': ',', '。': '.', '？': '?', '！': '!', '、': ',', '：': ':', '；': ';'}


def pair(hanzi, pinyin, split=split, normalize=normalize):
    """[(hanzi, syllable)] for each character, or (hanzi, punct) for punctuation.
    split and normalize can be replaced for another romanisation (todjyutping)."""
    pinyin_tokens = normalize(pinyin).split()
    chars = []
    for ch in hanzi:
        chars.append(('p', ch) if ch in PUNCT else ('h', ch))
    # punctuation of the pinyin, in order, pairs with the hanzi punctuation
    syllables = []
    punct = []
    for tok in pinyin_tokens:
        word = ''.join(c for c in tok if c not in MARKS)
        if word:
            syllables += split(word)
        punct += [c for c in tok if c in MARKS]
    hanzi_count = sum(1 for kind, _ in chars if kind == 'h')
    if len(syllables) != hanzi_count:
        raise ValueError(f'{hanzi}: {hanzi_count} characters, {len(syllables)} syllables')
    out = []
    s = iter(syllables)
    p = iter(punct)
    for kind, ch in chars:
        if kind == 'h':
            out.append((ch, next(s)))
        else:
            want = PUNCT[ch]
            got = next(p, None)
            if got != want:
                raise ValueError(f'{hanzi}: {ch!r} needs {want!r} in the pinyin, got {got!r}')
            out.append((ch, got))
    if next(p, None) is not None:
        raise ValueError(f'{hanzi}: extra punctuation in {pinyin!r}')
    return out


def layout(hanzi, pinyin, **romanisation):
    """(visible pinyin, [(char, start, end)]): the word as typed, without the
    apostrophes, and the span of each character's syllable (or punctuation)."""
    visible, spans = '', []
    for ch, piece in pair(hanzi, pinyin, **romanisation):
        spans.append((ch, len(visible), len(visible) + len(piece)))
        visible += piece
    return visible, spans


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
