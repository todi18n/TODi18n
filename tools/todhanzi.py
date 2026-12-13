#!/usr/bin/env python3
"""Chinese characters for word/font.bin.

  todhanzi.py FONT.bin OUT.bin [PREVIEW.png] [--set gb|big5|wu]

The word font has no room for hanzi, so the Chinese language draws them
from the Japanese 24x24 font (see todjfont.py), into the records of its
kanji. The kanji records (JIS X 0208 rows 0x30-0x73 and 0x7421-0x7426,
6,398 in all, in JIS order) take the first 6,398 characters of GB 2312:
level 1 (3,755 characters, in pinyin order) and the first 2,643 of level 2.
That is the `gb` set (simplified, Mandarin). The `big5` set (traditional, for
Cantonese) is Big5 level 1 (5,401 characters) followed by the colloquial
Cantonese characters of CANTONESE_EXTRA (HKSCS: 嘅 咗 冇 嘢 ...).

A hanzi is found by its slot: `slot_of(ch)` is the index of its record
among the kanji, and `sjis_of(slot)` the Shift-JIS code the word lists
store for it. The glyphs come from Droid Sans Fallback.
"""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todjfont  # noqa: E402

R = todjfont.R
N = todjfont.N
HANZI_FONT = '/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf'
HANZI_SIZE = 22         # px, the em box is scaled to the 24x24 cell
HANZI_DY = 0            # pixels, the glyph's shift down from the top


def kanji_offsets(data):
    """Buffer offsets of the kanji records, in JIS order."""
    out = []
    for i in range(len(data) // R):
        code = int.from_bytes(data[i * R:i * R + 2], 'little')
        if 0x30 <= code >> 8 <= 0x73 or code in range(0x7421, 0x7427):
            out.append(i * R)
    return out


# Colloquial Cantonese characters outside Big5 level 1, most frequent first
# (from the HKCanCor spoken corpus, plus a few everyday ones); they follow the
# 5,401 characters of Big5 level 1 in the `big5` set.
CANTONESE_EXTRA = (
    '噉啲佢嗰嘅囖嘢冇喎哋咗誒乜嚹吖睇喺咁嘞諗揾啫啱吓靚攞嗱裏吔掂着㗎舖瞓揸啩黐偈嬲唓嗌嘥冚咓噏煲慳笪嚿揦舋焗唥拃啝咭嫲鮓唪孭戇鑊搦掹攰摷㗳讕糍噚㧬餸㷫踎冧棱燶趷漚蚚掯抌熠櫈戥䟴茜蕎喼掟扱躝搣擝脷嗲奀啋嘜覮跣嚟埗糴卌孖腍閹羣噠鯁橛剒癐簜曱甴扺腩摀搲埲轕迾唞嫺樖掅嘺劏鰂棑轆榖拏粧咤躭㖿吽呔厘噍菇烚剗骹揞擗噃嘭㖡嚤哝乸畀粿鱲鯪氹荳煀鯇糭炆焯煠揼擸揈沕氽喐嗒噔扚摞敨芫荽'
)


def big5_chars():
    """Big5 level 1 (traditional, 5,401 characters in code order), then the
    colloquial Cantonese characters it lacks."""
    out = []
    for hi in range(0xa4, 0xc7):
        for lo in list(range(0x40, 0x7f)) + list(range(0xa1, 0xff)):
            if hi == 0xc6 and lo > 0x7e:
                continue
            try:
                ch = bytes([hi, lo]).decode('big5hkscs')
            except UnicodeDecodeError:
                continue
            if len(ch) == 1:
                out.append(ch)
    seen = set(out)
    for ch in CANTONESE_EXTRA:
        if ch not in seen:
            seen.add(ch)
            out.append(ch)
    return out


# Wu (Shanghainese) characters outside GB 2312; the `wu` set is GB 2312 with
# its last few (rare) slots given up for them.
WU_EXTRA = '咾覅嘸'


def gb_chars():
    """Simplified characters in GB 2312 order: level 1, then level 2."""
    out = []
    for hi in list(range(0xb0, 0xd8)) + list(range(0xd8, 0xf8)):
        for lo in range(0xa1, 0xff):
            try:
                out.append(bytes([hi, lo]).decode('gb2312'))
            except UnicodeDecodeError:
                pass
    return out


def chars_of(charset='gb'):
    """The characters of a set, in slot order."""
    if charset == 'gb':
        return gb_chars()
    if charset == 'big5':
        return big5_chars()
    if charset == 'wu':
        return gb_chars()[:len(kanji_jis()) - len(WU_EXTRA)] + list(WU_EXTRA)
    raise ValueError(f'unknown hanzi set {charset!r}')


def hanzi_table(data, charset='gb'):
    """{char: buffer offset of its record} for the characters with a slot."""
    slots = kanji_offsets(data)
    return dict(zip(chars_of(charset), slots))


def kanji_jis():
    """JIS codes of the kanji records, in slot order (the font's file order)."""
    return [(r << 8) | c for r in range(0x30, 0x74) for c in range(0x21, 0x7f)] + \
        list(range(0x7421, 0x7427))


def jis_to_sjis(jis):
    """Shift-JIS code of a JIS X 0208 code (by the arithmetic of the standard,
    so it also covers the cells the codecs leave out)."""
    row, col = jis >> 8, jis & 0xff
    s1 = ((row - 0x21) >> 1) + 0x81
    if s1 > 0x9f:
        s1 += 0x40
    s2 = col + 0x1f + (col >= 0x60) if row & 1 else col + 0x7e
    return (s1 << 8) | s2


def sjis_table(charset='gb'):
    """{char: Shift-JIS code of its slot} for the hanzi that have one."""
    return {ch: jis_to_sjis(jis) for ch, jis in zip(chars_of(charset), kanji_jis())}


def sjis_of(data, offset):
    """Shift-JIS code of the record at offset (the code the word lists use)."""
    return jis_to_sjis(int.from_bytes(data[offset:offset + 2], 'little'))


def glyph(ch):
    """24x24 glyph of a hanzi, in the stroke and edge levels of the font."""
    ttf = ImageFont.truetype(HANZI_FONT, HANZI_SIZE * 8)
    bb = ImageDraw.Draw(Image.new('L', (1, 1))).textbbox((0, 0), ch, font=ttf)
    img = Image.new('L', (N * 8, N * 8), 0)
    ImageDraw.Draw(img).text(((N * 8 - (bb[2] - bb[0])) // 2 - bb[0],
                              (N * 8 - (bb[3] - bb[1])) // 2 - bb[1] + HANZI_DY * 8),
                             ch, font=ttf, fill=255)
    small = img.resize((N, N), Image.BOX)
    # coverage in three levels: solid, partial (mid grey), none; no dark edge, which
    # would thicken the strokes of a dense character
    return [[3 if small.getpixel((x, y)) >= 150 else 2 if small.getpixel((x, y)) >= 60 else 0
             for x in range(N)] for y in range(N)]


def record(data, offset, g):
    """Record at offset (header kept) with glyph g."""
    flat = [v for row in g for v in row]
    bm = bytes((flat[i] << 6) | (flat[i + 1] << 4) | (flat[i + 2] << 2) | flat[i + 3]
               for i in range(0, N * N, 4))
    return data[offset:offset + 16] + bm


def build(data, chars=None, charset='gb'):
    """The font with the hanzi of chars (default: all of them) drawn in."""
    table = hanzi_table(data, charset)
    out = bytearray(data)
    for ch in (chars if chars is not None else table):
        off = table[ch]
        out[off:off + R] = record(data, off, glyph(ch))
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('font')
    ap.add_argument('out')
    ap.add_argument('preview', nargs='?')
    ap.add_argument('--set', default='gb', choices=('gb', 'big5', 'wu'))
    a = ap.parse_args()
    data = open(a.font, 'rb').read()
    table = hanzi_table(data, a.set)
    print(f'{len(kanji_offsets(data))} kanji slots, {len(table)} hanzi placed', file=sys.stderr)
    open(a.out, 'wb').write(build(data, charset=a.set))
    if a.preview:
        # 40 hanzi a row, from the start of level 1
        chars = list(table)[:400]
        pal = [(150, 150, 150), (30, 40, 120), (120, 140, 220), (255, 255, 255)]
        im = Image.new('RGB', (40 * (N + 2), (len(chars) // 40) * (N + 2)), pal[0])
        for k, ch in enumerate(chars):
            x0, y0 = (k % 40) * (N + 2), (k // 40) * (N + 2)
            for i, row in enumerate(glyph(ch)):
                for j, v in enumerate(row):
                    im.putpixel((x0 + j, y0 + i), pal[v])
        im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(a.preview)

if __name__ == '__main__':
    main()
