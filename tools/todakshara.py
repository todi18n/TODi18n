#!/usr/bin/env python3
"""Akshara scripts for the word font and font.bin (Hindi, Bengali, Marathi, Telugu, Tamil, Javanese, Korean).

  todakshara.py [--script bengali|marathi|telugu|tamil|javanese|korean] scan DICTDIR   add the aksharas of the word lists to the table
  todakshara.py [--script bengali] preview OUT.png
  todakshara.py letters LANG OUT.png        the letter cells (word font, 13x16)

The scripts differ in the akshara pattern, the font and the table (`Script`;
a profile names its script with `script`, Devanagari by default).

The game's fonts cannot shape Devanagari, so a Hindi word is drawn twice. The
typed line is the word code point by code point, each on a letter cell of the
profile (`akshara = true`, lang/hi.toml), and what the player types. Above it
the word is drawn as the Chinese words are (todhanzi.py): in the records of
font.bin's kanji, one per akshara, i.e. per cluster of consonants joined by
virama with their vowel sign and marks, shaped by HarfBuzz (through Pillow's
raqm layout). The table `lang/hi-clusters.txt` says which cluster has which
slot (line n = the n-th kanji record); `scan` appends the clusters new
word lists need, so that existing slots stay put.
"""
import argparse
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont, features

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todhanzi  # noqa: E402
import todjfont  # noqa: E402

N = todjfont.N
R = todjfont.R
FONT = '/usr/share/fonts/truetype/freefont/FreeSans.ttf'
GLYPH_SIZE = 28          # px, the font size in the 24x24 box
GLYPH_BASE = 19          # the baseline row
GLYPH_UP, GLYPH_DOWN = 19, 5   # rows the glyph may take above and below it

class Script:
    """What differs between the scripts: the pattern of an akshara (consonants
    joined by virama, vowel signs and marks), the font, the language tag and
    the cluster table."""

    def __init__(self, name, cons, nukta, virama, signs, marks, vowels, lang, clusters, compose=(), fonts=(FONT,),
                 pattern=None, split=None, show=None, bar=True, squeeze=0):
        self.name, self.lang, self.clusters, self.virama = name, lang, clusters, virama
        self.compose = compose      # (parts, one code point): kept precomposed where the keyboard has a key
        self.split = split          # text -> the code points as typed (Korean: syllables to jamo)
        self.show = show            # cluster -> the text drawn for it (Korean: jamo to the syllable)
        self.squeeze = squeeze      # a wide cluster is first narrowed to this fraction of its width (Tamil), then scaled
        self.bar = bar              # join the headline of neighbours (Devanagari, Bengali)
        self.font = next((f for f in fonts if Path(f).exists()), fonts[-1])    # the first installed one
        self.akshara = re.compile(pattern or
            f'(?:{cons}{nukta}?{virama})*{cons}{nukta}?{signs}*{marks}*|{vowels}{marks}*|.', re.S)


_LANG = Path(__file__).resolve().parent.parent / 'lang'
DEVANAGARI = Script('devanagari', '[क-हक़-य़]', '\u093c', '्', '[\u093e-\u094c\u0962\u0963\u0955-\u0957]',
                    '[\u0900-\u0903]', '[\u0904-\u0914\u0960\u0961]', 'hi', _LANG / 'hi-clusters.txt')
# Bengali: the consonants and the precomposed ড় ঢ় য়, the khanda ta with the independent vowels
BENGALI = Script('bengali', '[\u0995-\u09b9\u09dc-\u09df]', '\u09bc', '\u09cd',
                 '[\u09be-\u09cc\u09d7\u09e2\u09e3]', '[\u0981-\u0983]',
                 '[\u0985-\u0994\u09ce\u09e0\u09e1]', 'bn', _LANG / 'bn-clusters.txt',
                 compose=(('\u09af\u09bc', '\u09df'),))   # য় has a key of its own on the InScript layout
# Marathi: Devanagari with its own cluster table (the slots belong to one language's font snapshot)
MARATHI = Script('marathi', '[\u0915-\u0939\u0958-\u095f]', '\u093c', '्', '[\u093e-\u094c\u0962\u0963\u0955-\u0957]',
                 '[\u0900-\u0903]', '[\u0904-\u0914\u0960\u0961]', 'mr', _LANG / 'mr-clusters.txt')
# Telugu: no nukta (U+0C3C is unassigned); FreeSans has no Telugu, so Noto Sans Telugu (apt fonts-noto-core, or a copy in ~/.local/share/fonts)
TELUGU = Script('telugu', '[\u0c15-\u0c39\u0c58\u0c59]', '\u0c3c', '\u0c4d', '[\u0c3e-\u0c4c\u0c55\u0c56\u0c62\u0c63]',
                '[\u0c00-\u0c03]', '[\u0c05-\u0c14\u0c60\u0c61]', 'te', _LANG / 'te-clusters.txt',
                fonts=('/usr/share/fonts/truetype/noto/NotoSansTelugu-Regular.ttf',
                       str(Path.home() / '.local/share/fonts/NotoSansTelugu-Regular.ttf')))

# Tamil: no conjuncts and no headline; a unit is a consonant with its vowel sign, or with the pulli (U+0BBC is unassigned: no nukta)
TAMIL = Script('tamil', '[\u0b95-\u0bb9]', '\u0bbc', '\u0bcd', '[\u0bbe-\u0bcc\u0bd7]', '[\u0b82\u0b83]',
               '[\u0b85-\u0b94]', 'ta', _LANG / 'ta-clusters.txt', bar=False, squeeze=0.55,
               pattern='[\u0b95-\u0bb9]\u0bcd|[\u0b95-\u0bb9][\u0bbe-\u0bcc\u0bd7]*[\u0b82\u0b83]*|[\u0b85-\u0b94][\u0b82\u0b83]*|.',
               fonts=('/usr/share/fonts/truetype/noto/NotoSansTamil-Regular.ttf',
                      str(Path.home() / '.local/share/fonts/NotoSansTamil-Regular.ttf')))

# Javanese (aksara Jawa): the pangkon before a consonant makes its subjoined form (pasangan), one
# after the last one ends the word; medials (cakra, keret, pengkal) and vowel signs follow, then
# cecak, layar, wignyan. Noto Sans Javanese (Android SDK fonts, or a copy in ~/.local/share/fonts).
JAVANESE = Script('javanese', '[\ua98f-\ua9b2]', '\ua9b3', '\ua9c0', '[\ua9b4-\ua9bf]', '[\ua980-\ua983]',
                  '[\ua984-\ua98e]', 'jv', _LANG / 'jv-clusters.txt', bar=False, squeeze=0.55,
                  pattern='[\ua98f-\ua9b2](?:\ua9c0[\ua98f-\ua9b2]|[\ua9b4-\ua9bf])*[\ua980-\ua983]*\ua9c0?'
                          '|[\ua984-\ua98e][\ua980-\ua983]*|.',
                  fonts=('/usr/share/fonts/truetype/noto/NotoSansJavanese-Regular.ttf',
                         str(Path.home() / '.local/share/fonts/NotoSansJavanese-Regular.ttf')))

# Korean: the text is typed as 2-set (dubeolsik) jamo, one key each, compound vowels and final
# clusters as two keys; a syllable block is the cluster. A final consonant belongs to the
# syllable only when no vowel follows it.
_L = 'ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ'
_V = ['ㅏ', 'ㅐ', 'ㅑ', 'ㅒ', 'ㅓ', 'ㅔ', 'ㅕ', 'ㅖ', 'ㅗ', 'ㅗㅏ', 'ㅗㅐ', 'ㅗㅣ', 'ㅛ', 'ㅜ', 'ㅜㅓ', 'ㅜㅔ',
      'ㅜㅣ', 'ㅠ', 'ㅡ', 'ㅡㅣ', 'ㅣ']
_T = ['', 'ㄱ', 'ㄲ', 'ㄱㅅ', 'ㄴ', 'ㄴㅈ', 'ㄴㅎ', 'ㄷ', 'ㄹ', 'ㄹㄱ', 'ㄹㅁ', 'ㄹㅂ', 'ㄹㅅ', 'ㄹㅌ', 'ㄹㅍ', 'ㄹㅎ',
      'ㅁ', 'ㅂ', 'ㅂㅅ', 'ㅅ', 'ㅆ', 'ㅇ', 'ㅈ', 'ㅊ', 'ㅋ', 'ㅌ', 'ㅍ', 'ㅎ']


def hangul_split(text):
    """Syllables to the jamo that are typed (compat jamo, compounds as two)."""
    out = []
    for ch in text:
        n = ord(ch) - 0xac00
        if 0 <= n < 11172:
            out.append(_L[n // 588] + _V[n % 588 // 28] + _T[n % 28])
        else:
            out.append(ch)
    return ''.join(out)


_SYLLABLE = {_L[l] + _V[v] + _T[t]: chr(0xac00 + (l * 21 + v) * 28 + t)
             for l in range(19) for v in range(21) for t in range(28)}


def hangul_show(cluster):
    """The syllable block of a cluster of jamo (anything else as it is)."""
    return _SYLLABLE.get(cluster, cluster)


_C, _W = '[ㄱ-ㅎ]', '[ㅏ-ㅣ]'
KOREAN = Script('korean', '', '', '', '', '', '', 'ko', _LANG / 'ko-clusters.txt',
                fonts=(str(Path.home() / '.local/share/fonts/NanumGothic.ttf'),
                       '/usr/share/fonts/truetype/nanum/NanumGothic.ttf'),
                pattern=f'{_C}{_W}{_W}?(?:{_C}{_C}(?!{_W})|{_C}(?!{_W}))?|.',
                split=hangul_split, show=hangul_show, bar=False)
SCRIPTS = {s.name: s for s in (DEVANAGARI, BENGALI, MARATHI, TELUGU, TAMIL, JAVANESE, KOREAN)}


def script_of(profile):
    """The script of a profile (`script` key); no profile means Devanagari."""
    return SCRIPTS[profile.script] if profile is not None else DEVANAGARI


def prepare(text, sc=DEVANAGARI):
    """NFC, with the script's precomposed letters."""
    import unicodedata
    text = unicodedata.normalize('NFC', text)
    if sc.split:
        text = sc.split(text)
    for parts, one in sc.compose:
        text = text.replace(parts, one)
    return text


def clusters(word, sc=DEVANAGARI):
    """The aksharas of a word, in order."""
    out = sc.akshara.findall(word)
    assert ''.join(out) == word
    return out


def spans(word, sc=DEVANAGARI):
    """[(cluster, start, end)]: each akshara's code points in the word."""
    out, pos = [], 0
    for c in clusters(word, sc):
        out.append((c, pos, pos + len(c)))
        pos += len(c)
    return out


def table(path):
    """The cluster table, in slot order."""
    if not Path(path).exists():
        return []
    return [l.strip() for l in open(path, encoding='utf-8') if l.strip() and not l.startswith('#')]


def slots(path):
    return {c: i for i, c in enumerate(table(path))}


def sjis_table(path):
    """{cluster: Shift-JIS code of its slot}"""
    codes = [todhanzi.jis_to_sjis(j) for j in todhanzi.kanji_jis()]
    return {c: codes[i] for c, i in slots(path).items()}


def akshara_table(data, path):
    """{cluster: buffer offset of its record}"""
    offs = todhanzi.kanji_offsets(data)
    t = table(path)
    if len(t) > len(offs):
        raise SystemExit(f'{len(t)} clusters but only {len(offs)} kanji slots')
    return dict(zip(t, offs))


def _check_raqm():
    if not features.check('raqm'):
        raise SystemExit('Pillow without raqm: no shaping of Indic scripts')


def glyph(cluster, sc=DEVANAGARI):
    """24x24 glyph of a cluster, in the stroke levels todhanzi uses. All stand
    on one baseline (so the headlines line up); a cluster that does not fit
    is scaled down about its baseline."""
    _check_raqm()
    s = 8
    ttf = ImageFont.truetype(sc.font, GLYPH_SIZE * s, layout_engine=ImageFont.Layout.RAQM)
    big = Image.new('L', (N * s * 3, N * s * 3), 0)
    yb = N * s * 2
    ImageDraw.Draw(big).text((N * s, yb), sc.show(cluster) if sc.show else cluster, font=ttf, fill=255, anchor='ls', language=sc.lang)
    bb = big.getbbox()
    if not bb:
        return [[0] * N for _ in range(N)]
    l, t, r, b = bb
    if sc.squeeze and r - l > (N - 2) * s:      # narrow first, keeping the height
        kx = max(sc.squeeze, (N - 2) * s / (r - l))
        big = big.resize((round(big.width * kx), big.height), Image.BOX)
        l, r = round(l * kx), round(r * kx)
    k = min(1.0, (N - 2) * s / (r - l), GLYPH_UP * s / max(1, yb - t))
    big = big.resize((round(big.width * k), round(big.height * k)), Image.BOX)
    yb, l, r, b = round(yb * k), round(l * k), round(r * k), round(b * k)
    if b - yb > GLYPH_DOWN * s:     # signs below the line: squeezed on their own
        below = big.crop((0, yb, big.width, b)).resize((big.width, GLYPH_DOWN * s), Image.BOX)
        big.paste(Image.new('L', (big.width, big.height - yb), 0), (0, yb))
        big.paste(below, (0, yb))
    x0 = (l + r - N * s) // 2
    img = big.crop((x0, yb - GLYPH_BASE * s, x0 + N * s, yb - GLYPH_BASE * s + N * s))
    if sc.bar:
        img = join_bar(img, s)
    small = img.resize((N, N), Image.BOX)
    return [[3 if small.getpixel((x, y)) >= 150 else 2 if small.getpixel((x, y)) >= 60 else 0
             for x in range(N)] for y in range(N)]


def join_bar(img, s):
    """Extend the headline (shirorekha) to both edges of the cell, so that the
    aksharas of a word, drawn side by side, are joined by it as in writing."""
    w, h = img.size
    px = img.load()
    rows = [sum(1 for x in range(w) if px[x, y] >= 128) for y in range(h)]
    top = max(rows)
    ink = img.getbbox()
    if not ink or top < 0.55 * (ink[2] - ink[0]):
        return img          # no headline (a letter without one, a bare sign)
    bar = [y for y in range(h) if rows[y] >= 0.9 * top]
    if bar[-1] - bar[0] + 1 > 3 * s:
        return img          # not a thin bar
    for y in bar:
        for x in range(w):
            px[x, y] = 255
    return img


def build(data, sc=DEVANAGARI):
    """font.bin with the aksharas of the table drawn into the kanji records."""
    out = bytearray(data)
    for c, off in akshara_table(data, sc.clusters).items():
        out[off:off + R] = todhanzi.record(data, off, glyph(c, sc))
    return bytes(out)


def is_sign(ch):
    """Vowel signs, virama and the like: drawn bare (the shaper would add a
    dotted circle, which means nothing to a reader of the typed line)."""
    import unicodedata
    return unicodedata.category(ch) in ('Mn', 'Mc')


def letter_rows(ch, w, h, size, baseline, sc=DEVANAGARI):
    """Rows of 0..255 coverage, w x h: the code point at `size` px on row
    `baseline`, centred, squeezed to fit the width (the word font's cells and
    font.bin's letter records)."""
    _check_raqm()
    s = 8
    ttf = ImageFont.truetype(sc.font, size * s, layout_engine=ImageFont.Layout.BASIC if is_sign(ch)
                             else ImageFont.Layout.RAQM)
    im = Image.new('L', (3 * w * s, 3 * h * s), 0)
    yb = 2 * h * s
    ImageDraw.Draw(im).text((w * s, yb), ch, font=ttf, fill=255, anchor='ls',
                            **({} if is_sign(ch) else {'language': sc.lang}))
    bb = im.getbbox()
    l, t, r, b = bb
    if r - l > (w - 1) * s:
        im = im.resize((round(im.width * (w - 1) * s / (r - l)), im.height), Image.LANCZOS)
        l, t, r, b = im.getbbox()
    # parts above or below the cell squeezed towards the baseline
    fa = min(1, baseline * s / max(1, yb - t))
    fb = min(1, (h - baseline) * s / max(1, b - yb)) if b > yb else 1
    if fa < 1 or fb < 1:
        out = Image.new('L', im.size, 0)
        above = im.crop((0, 0, im.width, yb)).resize((im.width, max(1, round(yb * fa))), Image.LANCZOS)
        out.paste(above, (0, yb - above.height))
        below = im.crop((0, yb, im.width, im.height))
        if below.height:
            out.paste(below.resize((im.width, max(1, round(below.height * fb))), Image.LANCZOS), (0, yb))
        im = out
    l, _, r, _ = im.getbbox()
    left = (l + r - w * s) // 2
    top = yb - baseline * s
    c = im.crop((left, top, left + w * s, top + h * s)).resize((w, h), Image.BOX)
    return [[c.getpixel((x, y)) for x in range(w)] for y in range(h)]


# word font cells (13 x 16): the headline on row 2, the baseline on 14 (letters use
# rows 1-14: the typed line is small on screen, so every pixel of the cell counts)
CELL_SIZE, CELL_BASELINE = 15, 14
CELL_GAIN, CELL_MAX = 1.3, 13


# signs on their own cell are drawn larger and heavier than the font has them: a
# bare sign is a few thin pixels otherwise (ु ू े ै ं ँ are hard to tell apart)
SIGN_BOX = (9, 6)       # largest width, height of a mark over the line (under it: 5 high)
SIGN_BOLD = 0.5         # px added to the strokes
SIGN_GROW = 2.2         # largest enlargement (a dot stays a dot)


def sign_rows(ch, w, h, size, baseline, sc=DEVANAGARI):
    """Rows of 0..255 coverage for a combining sign or vowel sign alone on a cell."""
    s = 8
    ttf = ImageFont.truetype(sc.font, size * s, layout_engine=ImageFont.Layout.BASIC)
    im = Image.new('L', (3 * w * s, 3 * h * s), 0)
    yb = 2 * h * s
    ImageDraw.Draw(im).text((w * s, yb), ch, font=ttf, fill=255, anchor='ls')
    l, t, r, b = im.getbbox()
    # a mark lies over the line (े ै ं ँ) or under it (ु ू ्); the others reach the baseline
    above, below = b < yb - 0.3 * size * s, t > yb - 0.1 * size * s
    if above or below:
        # marks: cut to their box, scale up to the sign box, keep them in their half
        m = im.crop((l, t, r, b))
        f = min(SIGN_BOX[0] * s / m.width, (SIGN_BOX[1] if above else 5) * s / m.height, SIGN_GROW)
        m = m.resize((max(1, round(m.width * f)), max(1, round(m.height * f))), Image.LANCZOS)
        k = round(SIGN_BOLD * s) | 1
        m = m.filter(ImageFilter.MaxFilter(k))
        out = Image.new('L', (w * s, h * s), 0)
        cy = 6 if above else 13                              # centre row of the mark
        out.paste(m, ((w * s - m.width) // 2, cy * s - m.height // 2))
        c = out
    else:
        # a sign with a stem (ा ि ी ो ौ): as before, but bolder
        im = im.filter(ImageFilter.MaxFilter(round(SIGN_BOLD * s) | 1))
        l, t, r, b = im.getbbox()
        if r - l > (w - 1) * s:
            im = im.resize((round(im.width * (w - 1) * s / (r - l)), im.height), Image.LANCZOS)
            l, t, r, b = im.getbbox()
        left = (l + r - w * s) // 2
        c = im.crop((left, yb - baseline * s, left + w * s, yb - baseline * s + h * s))
    c = c.resize((w, h), Image.BOX)
    return [[c.getpixel((x, y)) for x in range(w)] for y in range(h)]


def cell_alpha(ch, sc=DEVANAGARI):
    if is_sign(ch):
        a = sign_rows(ch, 13, 16, CELL_SIZE, CELL_BASELINE, sc)
        return [[min(CELL_MAX, round(15 * CELL_GAIN * v / 255)) for v in row] for row in a]
    a = letter_rows(ch, 13, 16, CELL_SIZE, CELL_BASELINE, sc)
    return [[min(CELL_MAX, round(15 * CELL_GAIN * v / 255)) for v in row] for row in a]


def jfont_rows(ch, sc=DEVANAGARI):
    """24x24 stroke rows of a letter for font.bin (name dialog etc.)."""
    return letter_rows(ch, N, N, 18, 17, sc)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--script', default='devanagari', choices=sorted(SCRIPTS))
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('scan')
    p.add_argument('dictdir')
    p = sub.add_parser('preview')
    p.add_argument('out')
    p = sub.add_parser('letters')
    p.add_argument('lang')
    p.add_argument('out')
    a = ap.parse_args()
    sc = SCRIPTS[a.script]
    if a.cmd == 'scan':
        have = table(sc.clusters)
        known = set(have)
        new = []
        for f in sorted(Path(a.dictdir).rglob('*.txt')):
            for line in f.read_text(encoding='utf-8').splitlines():
                if line.startswith('#'):
                    continue
                for c in clusters(prepare(line.strip().partition('\t')[0], sc), sc):
                    if c.strip() and c not in known and not c.isascii():
                        known.add(c)
                        new.append(c)
        with open(sc.clusters, 'a', encoding='utf-8') as f:
            f.write(''.join(c + '\n' for c in new))
        print(f'{len(have)} + {len(new)} clusters', file=sys.stderr)
    elif a.cmd == 'preview':
        cl = table(sc.clusters)
        per = 40
        im = Image.new('RGB', (per * (N + 2), ((len(cl) + per - 1) // per) * (N + 2)), (150, 150, 150))
        pal = [(150, 150, 150), (30, 40, 120), (120, 140, 220), (255, 255, 255)]
        for k, c in enumerate(cl):
            x0, y0 = (k % per) * (N + 2), (k // per) * (N + 2)
            for i, row in enumerate(glyph(c, sc)):
                for j, v in enumerate(row):
                    im.putpixel((x0 + j, y0 + i), pal[v])
        im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(a.out)
    else:
        import todlang
        prof = todlang.load(a.lang)
        sc = script_of(prof)
        ls = list(prof.letters.values())
        im = Image.new('L', (len(ls) * 14, 16), 40)
        for k, l in enumerate(ls):
            for y, row in enumerate(cell_alpha(l.char, sc)):
                for x, v in enumerate(row):
                    im.putpixel((k * 14 + x, y), v * 17)
        im.resize((im.width * 5, im.height * 5), Image.NEAREST).save(a.out)


if __name__ == '__main__':
    main()
