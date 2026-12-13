#!/usr/bin/env python3
"""Japanese words: kana readings typed as romaji.

  todkana.py TEXT [READING]    print the romaji and the character spans

A Japanese entry is the text as it is shown (kana, kanji, full-width letters
and digits, punctuation) and, when the text has kanji, its reading in kana.
The player types the reading as romaji, the way a Japanese input method takes
it: what is shown in the white line is `romaji()`, and the yellow line above
it shows the text (see "Japanese" in the README).

Spelling: shi chi tsu fu ji, but di du for ぢ づ and thi dhi twu for てぃ でぃ とぅ;
ん is `nn` before a vowel, y, n or the end of the word, else `n`; っ doubles the
next consonant (`tch` before ch); ー is `-`; a kana is typed as it is written
(は is `ha`, を is `wo`). Letters and digits are typed as lower case ASCII.
"""
import sys
import unicodedata

PLAIN = {
    'あ': 'a', 'い': 'i', 'う': 'u', 'え': 'e', 'お': 'o',
    'か': 'ka', 'き': 'ki', 'く': 'ku', 'け': 'ke', 'こ': 'ko',
    'さ': 'sa', 'し': 'shi', 'す': 'su', 'せ': 'se', 'そ': 'so',
    'た': 'ta', 'ち': 'chi', 'つ': 'tsu', 'て': 'te', 'と': 'to',
    'な': 'na', 'に': 'ni', 'ぬ': 'nu', 'ね': 'ne', 'の': 'no',
    'は': 'ha', 'ひ': 'hi', 'ふ': 'fu', 'へ': 'he', 'ほ': 'ho',
    'ま': 'ma', 'み': 'mi', 'む': 'mu', 'め': 'me', 'も': 'mo',
    'や': 'ya', 'ゆ': 'yu', 'よ': 'yo',
    'ら': 'ra', 'り': 'ri', 'る': 'ru', 'れ': 're', 'ろ': 'ro',
    'わ': 'wa', 'ゐ': 'wyi', 'ゑ': 'wye', 'を': 'wo',
    'が': 'ga', 'ぎ': 'gi', 'ぐ': 'gu', 'げ': 'ge', 'ご': 'go',
    'ざ': 'za', 'じ': 'ji', 'ず': 'zu', 'ぜ': 'ze', 'ぞ': 'zo',
    'だ': 'da', 'ぢ': 'di', 'づ': 'du', 'で': 'de', 'ど': 'do',
    'ば': 'ba', 'び': 'bi', 'ぶ': 'bu', 'べ': 'be', 'ぼ': 'bo',
    'ぱ': 'pa', 'ぴ': 'pi', 'ぷ': 'pu', 'ぺ': 'pe', 'ぽ': 'po',
    'ゔ': 'vu',
}
# small kana on their own
SMALL = {'ぁ': 'xa', 'ぃ': 'xi', 'ぅ': 'xu', 'ぇ': 'xe', 'ぉ': 'xo',
         'ゃ': 'xya', 'ゅ': 'xyu', 'ょ': 'xyo', 'ゎ': 'xwa', 'ゕ': 'xka', 'ゖ': 'xke'}
# consonant part of the kana that take a small ゃ ゅ ょ ぇ (and ぃ after a y-consonant)
YOON = {'き': 'ky', 'ぎ': 'gy', 'し': 'sh', 'じ': 'j', 'ち': 'ch', 'ぢ': 'dy', 'に': 'ny',
        'ひ': 'hy', 'び': 'by', 'ぴ': 'py', 'み': 'my', 'り': 'ry'}
YOON_VOWEL = {'ゃ': 'a', 'ゅ': 'u', 'ょ': 'o', 'ぇ': 'e'}
SPECIAL = {
    'うぃ': 'wi', 'うぇ': 'we', 'うぉ': 'who', 'いぇ': 'ye',
    'ふぁ': 'fa', 'ふぃ': 'fi', 'ふぇ': 'fe', 'ふぉ': 'fo', 'ふゃ': 'fya', 'ふゅ': 'fyu', 'ふょ': 'fyo',
    'つぁ': 'tsa', 'つぃ': 'tsi', 'つぇ': 'tse', 'つぉ': 'tso',
    'てぃ': 'thi', 'てゅ': 'thu', 'でぃ': 'dhi', 'でゅ': 'dhu', 'とぅ': 'twu', 'どぅ': 'dwu',
    'ゔぁ': 'va', 'ゔぃ': 'vi', 'ゔぇ': 've', 'ゔぉ': 'vo', 'ゔゅ': 'vyu',
    'くぁ': 'kwa', 'くぃ': 'kwi', 'くぇ': 'kwe', 'くぉ': 'kwo', 'ぐぁ': 'gwa',
}
# punctuation and symbols: the character typed for them (the word font's own)
PUNCT = {'、': ',', '。': '.', '！': '!', '？': '?', '「': '"', '」': '"', '『': '"', '』': '"',
         '（': '(', '）': ')', '＆': '&', '－': '-', '＝': '-', '・': '/', 'ー': '-', '：': ':',
         '，': ',', '．': '.', '！': '!', '～': '-', '〜': '-', '…': '.'}
ASCII_TYPED = set("!\"#$%&'()*,-./:?@")


def hira(s):
    """Katakana as hiragana (ー and anything else stays)."""
    return ''.join(chr(ord(c) - 0x60) if 'ァ' <= c <= 'ヶ' and c not in 'ヷヸヹヺ' else c for c in s)


def is_kana(c):
    return 'ぁ' <= c <= 'ゖ' or 'ァ' <= c <= 'ヶ' or c == 'ー'


def is_kanji(c):
    return '一' <= c <= '鿿' or c in '々〆'


def _typed_ascii(c):
    """The ASCII character typed for a letter, digit or punctuation mark, or None."""
    c = PUNCT.get(c, c)
    n = unicodedata.normalize('NFKC', c)
    if len(n) == 1 and n.isascii() and (n.isalnum() or n in ASCII_TYPED):
        return n.lower()
    return None


COMPACT = {'shi': 'si', 'chi': 'ti', 'tsu': 'tu', 'fu': 'hu', 'ji': 'zi'}


def compact(r):
    """The shorter spelling an input method accepts as well (si ti tu hu zi sya tya zya)."""
    if r in COMPACT:
        return COMPACT[r]
    if len(r) == 3 and r[2] in 'aueo':
        for long, short in (('sh', 'sy'), ('ch', 'ty'), ('j', 'zy')):
            if r[:2] == long:
                return short + r[2]
    if len(r) == 2 and r[0] == 'j' and r[1] in 'aueo':
        return 'zy' + r[1]
    return r


def units(reading, short=False):
    """The reading as a list of [kind, text]: kind 'k' (a kana, romaji as text),
    'xtu' (っ), 'n' (ん) or 'a' (an ASCII character). `short` takes the shorter
    spellings (compact())."""
    r = hira(reading)
    out, i = [], 0
    while i < len(r):
        c, nx = r[i], r[i + 1:i + 2]
        pair = c + nx
        if c == 'っ':
            out.append(['xtu', ''])
        elif c == 'ん':
            out.append(['n', ''])
        elif pair in SPECIAL:
            out.append(['k', SPECIAL[pair]]); i += 1
        elif c in YOON and nx in YOON_VOWEL:
            out.append(['k', YOON[c] + YOON_VOWEL[nx]]); i += 1
        elif c in YOON and nx == 'ぃ' and YOON[c].endswith('y'):
            out.append(['k', YOON[c] + 'i']); i += 1
        elif c in PLAIN:
            out.append(['k', PLAIN[c]])
        elif c in SMALL:
            out.append(['k', SMALL[c]])
        else:
            t = _typed_ascii(c)
            if t is None:
                raise ValueError(f'cannot type {c!r} (U+{ord(c):04X}) in the reading {reading!r}')
            out.append(['a', t])
        i += 1
    if short:
        for u in out:
            if u[0] == 'k':
                u[1] = compact(u[1])
    # っ doubles the consonant of what follows, ん is nn where a single n would join the next kana
    for k, u in enumerate(out):
        nxt = out[k + 1] if k + 1 < len(out) else None
        first = nxt[1][:1] if nxt else ''
        if u[0] == 'xtu':
            if nxt and nxt[0] == 'k' and first not in 'aiueoyn':
                u[1] = 't' if nxt[1].startswith('ch') else first
            else:
                u[1] = 'xtu'
    for k, u in enumerate(out):
        if u[0] == 'n':
            nxt = out[k + 1] if k + 1 < len(out) else None
            first = nxt[1][:1] if nxt else ''
            u[1] = 'nn' if not first or not first.isalpha() or first in 'aiueoyn' else 'n'
    return out


def romaji(reading, short=False):
    return ''.join(u[1] for u in units(reading, short))


def display(text):
    """The text as it is drawn: ASCII letters, digits and marks as full-width."""
    out = []
    for c in text:
        if c.isascii() and c.isprintable() and c != ' ':
            c = {'"': '”', "'": '’', '-': '－', '.': '．', ',': '，'}.get(c, chr(ord(c) + 0xfee0))
        out.append(c)
    return ''.join(out)


def default_reading(text):
    """The reading of a text without kanji: the text itself."""
    bad = [c for c in text if is_kanji(c)]
    if bad:
        raise ValueError(f'{"".join(bad)!r}: a text with kanji needs its reading in kana')
    return text


def layout(text, reading=None, max_len=None):
    """(romaji, spans) of an entry: the romaji typed, and for each character
    of the text (start, end) in the romaji. The yellow line spreads the
    characters evenly over the word, so the spans only have to be in order and
    inside the word; they are spread evenly too. A word longer than max_len
    takes the shorter spelling."""
    reading = reading if reading else default_reading(text)
    typed = romaji(reading)
    if max_len and len(typed) > max_len:
        typed = romaji(reading, short=True)    # an overlong word in the shorter spelling
    chars = display(text)
    if not typed:
        raise ValueError('empty reading')
    if len(chars) > len(typed):
        raise ValueError(f'{len(chars)} characters over {len(typed)} typed letters: {text!r}')
    n, size = len(chars), len(typed)
    starts = [i * size // n for i in range(n)] + [size]
    return typed, [(ch, starts[i], starts[i + 1]) for i, ch in enumerate(chars)]


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    typed, spans = layout(*sys.argv[1:])
    print(typed)
    print(' '.join(f'{ch}[{a}:{b}]' for ch, a, b in spans))


if __name__ == '__main__':
    main()
