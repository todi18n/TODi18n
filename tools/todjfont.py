#!/usr/bin/env python3
"""Glyphs of a language's extra letters for word/font.bin.

  todjfont.py --lang LANG FONT.bin PREVIEW.png

font.bin is the Japanese 24x24 font (JIS X 0208, records of 160 bytes: a
16-byte header with the JIS code, then the glyph at 2 bpp, MSB first; 3 is
the white stroke, 1 and 2 its dark edge). The game draws some texts with
it, e.g. the name in the "Is this name OK?" dialog, converting ASCII to
full-width Shift-JIS first (0x4538f0). So an extra letter, stored as the
ASCII character of its cell, shows the full-width glyph of that character.

The game reads font.bin once into a buffer, so todpatch.py does not swap
the file: it takes the records built here (glyph_records) into the
language snapshot and copies them into the buffer.
"""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todfont  # noqa: E402
import todlang  # noqa: E402

R = 160                 # record size
N = 24                  # glyph size
CAP_TOP, X_TOP, BASELINE = 2, 7, 21
# scale = "font": capitals and x-height as tall as those of H and x
FONT_CAP, FONT_X = ('H', 20), ('x', 15)
RENDER_FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'


# characters the game (table at 0x5b3d78) converts to something else than
# their full-width form, as Shift-JIS
GAME_SJIS = {'"': 0x8168, "'": 0x8166, '.': 0x8142, ',': 0x8141, '-': 0x815b}


def fullwidth_jis(ch):
    """JIS X 0208 code of the glyph the game shows for an ASCII character
    (its full-width form, mostly)."""
    wide = GAME_SJIS[ch].to_bytes(2, 'big').decode('shift_jis') if ch in GAME_SJIS else chr(ord(ch) + 0xfee0)
    b = wide.encode('iso2022_jp')
    return int.from_bytes(b[3:5], 'big')


class Font:
    def __init__(self, data):
        self.data = data
        self.index = {int.from_bytes(data[i * R:i * R + 2], 'little'): i
                      for i in range(len(data) // R)}

    def offset(self, ch):
        """Offset of the record of ch's full-width glyph (in file and buffer)."""
        return self.index[fullwidth_jis(ch)] * R

    def get(self, ch):
        o = self.offset(ch) + 16
        px = [(b >> s) & 3 for b in self.data[o:o + N * N // 4] for s in (6, 4, 2, 0)]
        return [px[y * N:(y + 1) * N] for y in range(N)]

    def record(self, ch, glyph):
        """Record of ch with a new glyph (header kept)."""
        o = self.offset(ch)
        flat = [v for row in glyph for v in row]
        bm = bytes((flat[i] << 6) | (flat[i + 1] << 4) | (flat[i + 2] << 2) | flat[i + 3]
                   for i in range(0, N * N, 4))
        return self.data[o:o + 16] + bm


def bbox_x(a):
    xs = [x for row in a for x, v in enumerate(row) if v == 3]
    return min(xs), max(xs)


def stroke(a, pixels):
    """Draw white pixels with the font's dark edge around them."""
    a = [r[:] for r in a]
    pixels = [(x, y) for x, y in pixels if 0 <= x < N and 0 <= y < N]
    for x, y in pixels:
        a[y][x] = 3
    for x, y in pixels:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                xx, yy = x + dx, y + dy
                if 0 <= xx < N and 0 <= yy < N and a[yy][xx] == 0:
                    a[yy][xx] = 1
    return a


def squeeze(a, top, bottom, new_top, new_bottom=None):
    """Rows top..bottom scaled into new_top..new_bottom (default: bottom)."""
    new_bottom = bottom if new_bottom is None else new_bottom
    out = [[0] * N for _ in range(N)]
    for y in range(bottom + 1, N):
        if new_bottom == bottom:
            out[y] = a[y][:]
    n_old, n_new = bottom - top + 1, new_bottom - new_top + 1
    for ny in range(n_new):
        out[new_top + ny] = a[top + round(ny * (n_old - 1) / (n_new - 1))][:]
    return out


def block(x, y, w, h):
    return [(x + i, y + j) for i in range(w) for j in range(h)]


def diaeresis(a, upper):
    l, r = bbox_x(a)
    if r - l < 6:
        return stroke(a, block(l - 4, 2, 3, 3) + block(r + 2, 2, 3, 3))    # either side of a stem (ï)
    return stroke(a, block(l + 2, 2, 3, 3) + block(r - 4, 2, 3, 3))


def dot_above(a, upper):
    l, r = bbox_x(a)
    return stroke(a, block((l + r) // 2 - 1, 2, 3, 3))


def dotless(a, upper):
    return [[0] * N if y < X_TOP - 1 else row[:] for y, row in enumerate(a)]


def breve(a, upper):
    l, r = bbox_x(a)
    cx = (l + r) // 2
    return stroke(a, [(cx - 4, 1), (cx + 4, 1), (cx - 4, 2), (cx + 4, 2), (cx - 3, 3), (cx + 3, 3)]
                  + [(x, 4) for x in range(cx - 2, cx + 3)])


def cedilla(a, upper):
    """A hook under the letter, which composed() moved up 3 rows for it."""
    l, r = bbox_x(a)
    cx, b = (l + r) // 2, BASELINE - 3
    return stroke(a, [(cx, b + 1), (cx, b + 2), (cx + 1, b + 2), (cx + 2, b + 3), (cx + 2, b + 4),
                      (cx + 1, b + 5), (cx, b + 5), (cx - 1, b + 5)])


def comma_below(a, upper):
    """A comma under the letter, which composed() moved up 3 rows for it."""
    l, r = bbox_x(a)
    cx, b = (l + r) // 2, BASELINE - 3
    return stroke(a, block(cx, b + 2, 2, 2) + [(cx, b + 4), (cx - 1, b + 5)])


def dot_below(a, upper):
    """A dot under the letter, which composed() moved up 3 rows for it."""
    l, r = bbox_x(a)
    return stroke(a, block((l + r) // 2, BASELINE - 1, 2, 2))


# (dx, y) from the letter's centre; grave is the mirror image of acute
ACUTE = [(2, 1), (3, 1), (1, 2), (2, 2), (0, 3), (1, 3), (-1, 4)]
CIRCUMFLEX = [(0, 1), (1, 1), (-1, 2), (2, 2), (-2, 3), (3, 3), (-3, 4), (4, 4)]
TILDE = [(-3, 3), (-3, 4), (-2, 2), (-1, 2), (0, 3), (1, 3), (2, 4), (3, 4), (4, 3), (4, 2)]


def accent(a, pattern, mirror=False):
    l, r = bbox_x(a)
    cx = (l + r) // 2
    return stroke(a, [(cx + (1 - dx if mirror else dx), y) for dx, y in pattern])


def acute(a, upper):
    return accent(a, ACUTE)


def grave(a, upper):
    return accent(a, ACUTE, mirror=True)


def circumflex(a, upper):
    return accent(a, CIRCUMFLEX)


def tilde(a, upper):
    return accent(a, TILDE)


def turned(a, upper):
    return todfont.turn(a)


HOOK_ROOM = 7       # columns the flag takes beside its stem


def hook(a, direction):
    """Flag of the implosives and ƙ ƴ, see todfont.hook."""
    def anchor(a):
        top = min(y for y, row in enumerate(a) if 3 in row)
        xs = [x for x, v in enumerate(a[top]) if v == 3]
        return top, max(xs) if direction > 0 else min(xs)

    def squeeze_x(a, l, r, new_l, new_r):
        out = [[0] * N for _ in range(N)]
        for y, row in enumerate(a):
            for x in range(new_l, new_r + 1):
                out[y][x] = row[min(N - 1, round(l + (x - new_l) * (r - l) / (new_r - new_l)))]
        return out
    top, sx = anchor(a)
    l, r = bbox_x(a)
    if direction < 0 and sx < HOOK_ROOM:
        a = squeeze_x(a, l, N - 1, l + HOOK_ROOM - sx, N - 1)
    elif direction > 0 and sx > N - 1 - HOOK_ROOM:
        a = squeeze_x(a, 0, r + 1, 0, r + 1 - (sx - (N - 1 - HOOK_ROOM)))
    top, sx = anchor(a)
    pixels = [(sx + direction * k, top + j) for k in range(1, 7) for j in (0, 1, 2)]
    pixels += [(sx + direction * k, top + j) for k in (4, 5, 6) for j in (3, 4, 5, 6)]
    return stroke(a, pixels)


MARKS = {'diaeresis': diaeresis, 'dot_above': dot_above, 'dotless': dotless,
         'breve': breve, 'cedilla': cedilla, 'dot_below': dot_below, 'comma_below': comma_below, 'acute': acute, 'grave': grave,
         'circumflex': circumflex, 'tilde': tilde, 'turned': turned,
         'hook_right': lambda a, upper: hook(a, 1), 'hook_left': lambda a, upper: hook(a, -1)}
MARKS_ABOVE = {'diaeresis', 'dot_above', 'breve', 'acute', 'grave', 'circumflex', 'tilde'}


def composed(font, letter):
    a = font.get(letter.base)
    upper = letter.base.isupper()
    if set(letter.marks) & MARKS_ABOVE and upper:
        a = squeeze(a, CAP_TOP, BASELINE, 6)
    if {'cedilla', 'dot_below', 'comma_below'} & set(letter.marks):
        if upper:
            a = squeeze(a, CAP_TOP, BASELINE, CAP_TOP, BASELINE - 3)
        else:
            a = [r[:] for r in a[3:]] + [[0] * N for _ in range(3)]
    for mark in letter.marks:
        a = MARKS[mark](a, upper)
    return a


def joined(font, letter):
    """A ligature (œ), see todfont.ligature; the white strokes only, edged again."""
    l, r = bbox_x(font.get(letter.like))
    white = lambda ch: [[3 if v == 3 else 0 for v in row] for row in font.get(ch)]
    a = todfont.ligature(white(letter.parts[0]), white(letter.parts[1]),
                         (max(0, l - 1), min(N - 1, r + 1)), letter.like.isupper())
    return stroke([[0] * N for _ in range(N)],
                  [(x, y) for y, row in enumerate(a) for x, v in enumerate(row) if v >= 2])


def rendered(font, char, like):
    ref = font.get(like)
    ys = [y for y, row in enumerate(ref) if 3 in row]
    top, bottom = min(ys), max(ys)
    l, r = bbox_x(ref)
    s = 8
    ttf = ImageFont.truetype(RENDER_FONT, 24 * s)
    bb = ImageDraw.Draw(Image.new('L', (1, 1))).textbbox((0, 0), char, font=ttf)
    glyph = Image.new('L', (bb[2] - bb[0], bb[3] - bb[1]), 0)
    ImageDraw.Draw(glyph).text((-bb[0], -bb[1]), char, font=ttf, fill=255)
    glyph = glyph.resize(((r - l + 1) * s, (bottom - top + 1) * s), Image.LANCZOS)
    big = Image.new('L', (N * s, N * s), 0)
    big.paste(glyph, (l * s, top * s))
    small = big.resize((N, N), Image.BOX)
    return stroke([[0] * N for _ in range(N)],
                  [(x, y) for y in range(N) for x in range(N) if small.getpixel((x, y)) > 100])


def glyph_records(data, profile):
    """{buffer offset: record} for the cells of the profile's letters."""
    font = Font(data)
    if profile.akshara:
        import todakshara
        glyphs = {l.cell: stroke([[0] * N for _ in range(N)],
                                 [(x, y) for y, row in enumerate(todakshara.jfont_rows(l.char, todakshara.script_of(profile)))
                                  for x, v in enumerate(row) if v > 100])
                  for l in profile.letters.values()}
    elif profile.font:
        # a script of its own (Arabic): one size, on a common baseline
        glyphs = {l.cell: stroke([[0] * N for _ in range(N)],
                                 [(x, y) for y, row in enumerate(
                                     todfont.fixed_size(l.render, profile.font, 17, 18, N, N))
                                  for x, v in enumerate(row) if v > 100])
                  for l in profile.letters.values()}
    else:
        if profile.scale == 'font':
            def render(l):
                a = todfont.font_glyph(l.render, RENDER_FONT, FONT_CAP if l.char.isupper() else FONT_X,
                                       BASELINE + 1, N, N, N - 4, centre=12)
                return stroke([[0] * N for _ in range(N)],
                              [(x, y) for y, row in enumerate(a) for x, v in enumerate(row) if v > 160])
        else:
            render = lambda l: rendered(font, l.render, l.like)
        glyphs = {l.cell: composed(font, l) if l.base else joined(font, l) if l.parts else render(l)
                  for l in profile.letters.values()}
    return {font.offset(c): font.record(c, g) for c, g in glyphs.items()}


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', required=True)
    ap.add_argument('font')
    ap.add_argument('preview')
    a = ap.parse_args()
    data = open(a.font, 'rb').read()
    profile = todlang.load(a.lang)
    recs = glyph_records(data, profile)
    pal = [(150, 150, 150), (30, 40, 120), (120, 140, 220), (255, 255, 255)]
    im = Image.new('RGB', (len(recs) * (N + 2), N), pal[0])
    for k, rec in enumerate(recs.values()):
        px = [(b >> s) & 3 for b in rec[16:] for s in (6, 4, 2, 0)]
        for i, v in enumerate(px):
            im.putpixel((k * (N + 2) + i % N, i // N), pal[v])
    im.resize((im.width * 4, im.height * 4), Image.NEAREST).save(a.preview)


if __name__ == '__main__':
    main()
