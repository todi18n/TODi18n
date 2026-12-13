#!/usr/bin/env python3
"""Vietnamese words: the text above, Telex below.

  todviet.py TEXT                print the Telex and the letter spans
  todviet.py table               write lang/vi-clusters.txt (the letters that have a slot)
  todviet.py preview OUT.png

A Vietnamese entry is the text as it is written. The player types it the way
a Vietnamese input method takes it, in Telex (plain ASCII, so any keyboard
layout does): aa â, aw ă, ee ê, oo ô, ow ơ, uw ư, dd đ, and the tone as a key
at the end of the syllable: s sắc, f huyền, r hỏi, x ngã, j nặng. What is typed
is shown in the white line of the two-line word box; the yellow line above it
shows the text, one glyph per letter, drawn in the records of font.bin's kanji
(like the Chinese, see todhanzi.py). `lang/vi-clusters.txt` says which letter
has which slot (line n = the n-th kanji record).
"""
import sys
import unicodedata
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todhanzi  # noqa: E402
import todjfont  # noqa: E402

N = todjfont.N
CLUSTERS = Path(__file__).resolve().parent.parent / 'lang' / 'vi-clusters.txt'
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
SIZE = 23               # px, the em box in the 24x24 glyph
BASE = 19               # the baseline row
UP, DOWN = 19, 5        # rows a letter may take above and below it

MODS = '̛̂̆'          # circumflex (aa ee oo), breve (aw), horn (ow uw)
TONES = {'́': 's', '̀': 'f', '̉': 'r', '̃': 'x', '̣': 'j'}
TYPED_PUNCT = ".,?!-'\"():;"


def keys(ch):
    """(Telex keys of a letter without its tone, the tone key or '')."""
    if ch in 'đĐ':
        return ('dd' if ch == 'đ' else 'DD'), ''
    base, tone, mod = None, '', ''
    for c in unicodedata.normalize('NFD', ch):
        if base is None:
            base = c
        elif c in TONES:
            tone = TONES[c]
        elif c in MODS:
            mod = c
        else:
            raise ValueError(f'{ch!r}: unknown mark {c!r}')
    if not mod:
        return base, tone
    second = base if mod == '̂' else 'w'
    return base + (second.upper() if base.isupper() else second.lower()), tone


def layout(text):
    """(typed Telex, [(letter, start, end)]): each letter's keys in the typed
    text. The tone key of a syllable ends it (and belongs to no span)."""
    text = unicodedata.normalize('NFC', text.strip())
    typed, spans, tone = '', [], ''
    for ch in text + '\0':
        if ch.isalpha():
            k, t = keys(ch)
            if t:
                if tone:
                    raise ValueError(f'two tones in one syllable of {text!r}')
                tone = t.upper() if k[-1].isupper() and k.isupper() else t
            spans.append((ch, len(typed), len(typed) + len(k)))
            typed += k
            continue
        typed += tone
        tone = ''
        if ch == '\0':
            break
        if ch != ' ':
            if not (ch.isdigit() or ch in TYPED_PUNCT):
                raise ValueError(f'{ch!r} cannot be typed: {text!r}')
            spans.append((ch, len(typed), len(typed) + 1))
        typed += ch
    return typed, spans


def letters():
    """Every character a word can show, in a fixed order: ASCII letters,
    Vietnamese letters with every tone, digits, punctuation."""
    out = [chr(c) for c in range(ord('a'), ord('z') + 1)] + [chr(c) for c in range(ord('A'), ord('Z') + 1)]
    for v in 'aăâeêioôơuưy':
        for t in ('', '́', '̀', '̉', '̃', '̣'):
            for c in (v, v.upper()):
                ch = unicodedata.normalize('NFC', c + t)
                if ch not in out:
                    out.append(ch)
    out += ['đ', 'Đ'] + list('0123456789') + list(TYPED_PUNCT)
    return out


def table():
    return [l.rstrip('\n') for l in open(CLUSTERS, encoding='utf-8') if l.strip()] if CLUSTERS.exists() else []


def slots():
    return {c: i for i, c in enumerate(table())}


def sjis_table():
    """{letter: Shift-JIS code of its slot}"""
    codes = [todhanzi.jis_to_sjis(j) for j in todhanzi.kanji_jis()]
    return {c: codes[i] for c, i in slots().items()}


def vi_table(data):
    """{letter: buffer offset of its record}"""
    offs = todhanzi.kanji_offsets(data)
    t = table()
    if len(t) > len(offs):
        raise SystemExit(f'{len(t)} letters but only {len(offs)} kanji slots')
    return dict(zip(t, offs))


def glyph(ch):
    """24x24 glyph of a letter in the stroke levels of todhanzi. One size for
    all, on one baseline; a letter with marks too tall is squeezed vertically."""
    s = 8
    ttf = ImageFont.truetype(FONT, SIZE * s)
    big = Image.new('L', (N * s * 3, N * s * 3), 0)
    yb = N * s * 2
    ImageDraw.Draw(big).text((N * s, yb), ch, font=ttf, fill=255, anchor='ls')
    bb = big.getbbox()
    if not bb:
        return [[0] * N for _ in range(N)]
    l, t, r, b = bb
    if r - l > (N - 2) * s:
        big = big.resize((round(big.width * (N - 2) * s / (r - l)), big.height), Image.BOX)
        l, t, r, b = big.getbbox()
    above, below = yb - t, b - yb
    out = Image.new('L', big.size, 0)
    if above > UP * s:
        part = big.crop((0, t, big.width, yb)).resize((big.width, UP * s), Image.BOX)
        out.paste(part, (0, yb - UP * s))
    else:
        out.paste(big.crop((0, 0, big.width, yb)), (0, 0))
    if below > 0:
        part = big.crop((0, yb, big.width, b))
        if below > DOWN * s:
            part = part.resize((big.width, DOWN * s), Image.BOX)
        out.paste(part, (0, yb))
    x0 = (l + r - N * s) // 2
    img = out.crop((x0, yb - BASE * s, x0 + N * s, yb - BASE * s + N * s))
    small = img.resize((N, N), Image.BOX)
    return [[3 if small.getpixel((x, y)) >= 150 else 2 if small.getpixel((x, y)) >= 60 else 0
             for x in range(N)] for y in range(N)]


def build(data):
    """font.bin with the letters of the table drawn into the kanji records."""
    out = bytearray(data)
    for c, off in vi_table(data).items():
        out[off:off + todjfont.R] = todhanzi.record(data, off, glyph(c))
    return bytes(out)


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == 'table':
        CLUSTERS.write_text(''.join(c + '\n' for c in letters()), encoding='utf-8')
        print(f'{len(letters())} letters', file=sys.stderr)
    elif len(sys.argv) == 3 and sys.argv[1] == 'preview':
        cl = letters()
        per = 40
        pal = [(150, 150, 150), (30, 40, 120), (120, 140, 220), (255, 255, 255)]
        im = Image.new('RGB', (per * (N + 2), ((len(cl) + per - 1) // per) * (N + 2)), pal[0])
        for k, c in enumerate(cl):
            x0, y0 = (k % per) * (N + 2), (k // per) * (N + 2)
            for i, row in enumerate(glyph(c)):
                for j, v in enumerate(row):
                    im.putpixel((x0 + j, y0 + i), pal[v])
        im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(sys.argv[2])
    elif len(sys.argv) == 2:
        typed, spans = layout(sys.argv[1])
        print(typed)
        print(spans)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
