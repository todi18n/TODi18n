#!/usr/bin/env python3
"""Draw a language's extra letters into the word font (tex/tod_boxetc.bin).

  todfont.py --lang LANG IN.bin OUT.bin [PREVIEW.png]

The word font is a 10x8 sheet of 12.5x16 pixel cells in the bottom left of
the 256x256 ARGB4444 texture; glyph shapes live in the alpha channel. The
game picks a cell by character, so each extra letter of the language
profile (lang/LANG.toml) replaces the cell of an ASCII character the
language does without. The input hook and the dictionary builder use the
same mapping.

A profile with a `font` (Arabic) renders its letters at one size on a
common baseline instead: on the upper-case cell of a joining letter its
shape when nothing follows, on the lower-case one its shape joined to the
next letter, which is on the left, so the stroke runs to the left edge
of the cell. The connector cell holds that stroke on the right half,
drawn where the letter before joins on.

With `scale = "font"` (Russian) a rendered letter keeps the font's
proportions instead of being stretched to its `like` letter: capitals as
tall as the sheet's, on its baseline (letters that hang below the line on
that of p, as the game draws those cells lower).
"""
import argparse
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, __import__('os').path.dirname(__file__))
import todlang  # noqa: E402
import todtex as T  # noqa: E402

W = H = 256
SHEET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ$.,?!"@/#%0123456789abcdefghijklmnopqrstuvwxyz\'-()&*:£'
SHEET_Y = 128
CELL_W, CELL_H = 12.5, 16

RENDER_FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf'


class Sheet:
    def __init__(self, data):
        self.px = list(struct.unpack_from(f'<{W * H}H', data))
        self.tail = data[W * H * 2:]
        # The game multiplies the texture colour in; visible glyph pixels of
        # the original sheet are light grey (0xccc), so new pixels use that.
        self.value = {a: (a << 12) | 0xccc if a else 0 for a in range(16)}

    def _span(self, ch):
        i = SHEET.index(ch)
        col, row = i % 10, i // 10
        x0, x1 = round(CELL_W * col), round(CELL_W * (col + 1))
        return x0, x1, SHEET_Y + CELL_H * row

    def _idx(self, x, yd):
        return T.twiddled_index(x, H - 1 - yd, W, H)  # stored bottom-up

    def get(self, ch):
        """Alpha values (0..15) of a cell, rows of 13 entries."""
        x0, x1, y0 = self._span(ch)
        return [[(self.px[self._idx(x0 + x, y0 + y)] >> 12) if x0 + x < x1 else 0
                 for x in range(13)] for y in range(CELL_H)]

    def put(self, ch, alpha):
        x0, x1, y0 = self._span(ch)
        for y in range(CELL_H):
            for x in range(x1 - x0):
                self.px[self._idx(x0 + x, y0 + y)] = self.value[alpha[y][x]]

    def data(self):
        return struct.pack(f'<{W * H}H', *self.px) + self.tail


def blank():
    return [[0] * 13 for _ in range(CELL_H)]


def bbox_x(a):
    xs = [x for row in a for x, v in enumerate(row) if v > 6]
    return min(xs), max(xs)


def add_dots(a, rows, x_left, x_right):
    """Two 2x2 dots, soft edge like the dot of the 'i'."""
    a = [r[:] for r in a]
    for x in (x_left, x_right):
        for y in rows:
            for dx in (0, 1):
                a[y][x + dx] = max(a[y][x + dx], 15)
            a[y][x - 1] = max(a[y][x - 1], 3)
    return a


def squeeze(a, top, new_top, new_bottom=CELL_H - 1):
    """Scale rows top..15 into new_top..new_bottom (linear), clear the rest."""
    out = blank()
    n_old, n_new = CELL_H - top, new_bottom - new_top + 1
    for ny in range(n_new):
        f = top + ny * (n_old - 1) / (n_new - 1)
        y0 = int(f)
        y1 = min(y0 + 1, CELL_H - 1)
        t = f - y0
        for x in range(13):
            out[new_top + ny][x] = round(a[y0][x] * (1 - t) + a[y1][x] * t)
    return out


def shift_up(a, rows):
    return [r[:] for r in a[rows:]] + [[0] * 13 for _ in range(rows)]


def shift_down(a, rows):
    return [[0] * 13 for _ in range(rows)] + [r[:] for r in a[:CELL_H - rows]]


def ink_rows(a):
    ys = [y for y, row in enumerate(a) if max(row) > 6]
    return min(ys), max(ys)


def center_x(a):
    l, r = bbox_x(a)
    return (l + r) // 2


def put_pixels(a, pixels):
    a = [r[:] for r in a]
    for x, y, v in pixels:
        if 0 <= x < 13 and 0 <= y < CELL_H:
            a[y][x] = max(a[y][x], v)
    return a


def diaeresis(a, upper):
    l, r = bbox_x(a)
    if r - l < 4:
        # a stem (ï): the dots either side of it, not run together
        return add_dots(a, (0, 1) if upper else (2, 3), l - 2, r + 1)
    if upper:
        return add_dots(a, (0, 1), l + 2, r - 3)
    return add_dots(a, (2, 3), l + 1, r - 2)


def dot_above(a, upper):
    cx = center_x(a)
    top = ink_rows(a)[0]
    y0 = 0 if upper else max(0, top - 3)
    return put_pixels(a, [(cx, y0, 15), (cx + 1, y0, 15), (cx, y0 + 1, 15),
                          (cx + 1, y0 + 1, 15), (cx - 1, y0, 3), (cx - 1, y0 + 1, 3)])


def dotless(a, upper):
    """Remove everything above the stem (the dot of i)."""
    a = [r[:] for r in a]
    for y in range(5):
        a[y] = [0] * 13
    return a


def breve(a, upper):
    l, r = bbox_x(a)
    cx = (l + r) // 2
    y = 0 if upper else max(0, ink_rows(a)[0] - 3)
    return put_pixels(a, [(cx - 2, y, 12), (cx + 2, y, 12), (cx - 2, y + 1, 6),
                          (cx - 1, y + 1, 15), (cx, y + 1, 15), (cx + 1, y + 1, 15),
                          (cx + 2, y + 1, 6)])


def cedilla(a, upper):
    l, r = bbox_x(a)
    cx = (l + r) // 2
    return put_pixels(a, [(cx, 13, 15), (cx, 14, 8), (cx + 1, 14, 15),
                          (cx - 1, 15, 12), (cx, 15, 15), (cx + 1, 15, 6)])


def comma_below(a, upper):
    """ș ț: a comma under the letter, not the cedilla's hook."""
    l, r = bbox_x(a)
    cx = (l + r) // 2
    return put_pixels(a, [(cx, 13, 15), (cx + 1, 13, 15), (cx, 14, 15), (cx + 1, 14, 12),
                          (cx - 1, 15, 12), (cx, 15, 8)])


def dot_below(a, upper):
    l, r = bbox_x(a)
    cx = (l + r) // 2
    return put_pixels(a, [(cx, 13, 15), (cx + 1, 13, 15), (cx, 14, 15), (cx + 1, 14, 15),
                          (cx - 1, 13, 3), (cx - 1, 14, 3)])


# acute accent as (dx, dy, alpha) from the letter's centre and the mark's
# top row; grave is its mirror image
ACUTE = {False: [(1, 0, 15), (2, 0, 15), (3, 0, 6), (0, 1, 15), (1, 1, 15), (2, 1, 6),
                 (-1, 2, 8), (0, 2, 12)],
         True: [(1, 0, 15), (2, 0, 15), (3, 0, 4), (-1, 1, 8), (0, 1, 15), (1, 1, 12)]}
CIRCUMFLEX = {False: [(0, 0, 15), (1, 0, 15), (-1, 1, 15), (2, 1, 15), (0, 1, 6), (1, 1, 6),
                      (-2, 2, 12), (3, 2, 12)],
              True: [(0, 0, 15), (1, 0, 15), (-1, 1, 15), (2, 1, 15), (-2, 1, 6), (3, 1, 6)]}
TILDE = {False: [(-1, 1, 15), (0, 1, 12), (3, 1, 15), (-2, 2, 15), (1, 2, 12), (2, 2, 15),
                 (-2, 1, 6), (3, 2, 6)],
         True: [(-1, 0, 15), (0, 0, 12), (3, 0, 15), (-2, 1, 15), (1, 1, 12), (2, 1, 15),
                (-2, 0, 6), (3, 1, 6)]}


def accent(a, upper, pattern, mirror=False):
    cx = center_x(a)
    y0 = 0 if upper else max(0, ink_rows(a)[0] - 4)
    return put_pixels(a, [(cx + (1 - dx if mirror else dx), y0 + dy, v) for dx, dy, v in pattern[upper]])


def acute(a, upper):
    return accent(a, upper, ACUTE)


def grave(a, upper):
    return accent(a, upper, ACUTE, mirror=True)


def circumflex(a, upper):
    return accent(a, upper, CIRCUMFLEX)


def tilde(a, upper):
    return accent(a, upper, TILDE)


def turn(a):
    """The glyph turned by 180 degrees in its own box (¿ from ?). Works on
    cells of any size; the fonts of the other tools use it too."""
    ys = [y for y, row in enumerate(a) if any(row)]
    xs = [x for row in a for x, v in enumerate(row) if v]
    t, b, l, r = min(ys), max(ys), min(xs), max(xs)
    out = [[0] * len(row) for row in a]
    for y in range(t, b + 1):
        for x in range(l, r + 1):
            out[t + b - y][l + r - x] = a[y][x]
    return out


def turned(a, upper):
    return turn(a)


def squeeze_x(a, l, r, new_l, new_r):
    """Columns l..r resampled into new_l..new_r (the rest is cleared)."""
    out = blank()
    for y, row in enumerate(a):
        for x in range(new_l, new_r + 1):
            f = l + (x - new_l) * (r - l) / (new_r - new_l)
            i, t = int(f), f - int(f)
            out[y][x] = round(row[i] * (1 - t) + row[min(i + 1, 12)] * t)
    return out


HOOK_ROOM = 4       # columns the flag takes beside its stem


def hook(a, direction):
    """The flag of the implosives and ƙ ƴ: a stroke from the top of a stem
    (the topmost row's ink on the side the flag points to), bent down at its
    end. A stem too close to the edge (Ɓ Ɗ, the arm of Ƴ) is moved in by
    squeezing the letter."""
    def anchor(a):
        top = min(y for y, row in enumerate(a) if max(row) >= 4)
        xs = [x for x, v in enumerate(a[top]) if v >= 4]
        return top, max(xs) if direction > 0 else min(xs)
    top, sx = anchor(a)
    l, r = bbox_x(a)
    if direction < 0 and sx < HOOK_ROOM:
        k = HOOK_ROOM - sx
        a = squeeze_x(a, l, 12, l + k, 12)
    elif direction > 0 and sx > 12 - HOOK_ROOM:
        a = squeeze_x(a, 0, r + 1, 0, r + 1 - (sx - (12 - HOOK_ROOM)))
    top, sx = anchor(a)
    pixels = [(sx + direction * k, top + j, 15) for k in (1, 2, 3) for j in (0, 1)]
    pixels += [(sx + direction * k, top + j, 15 if k == 3 else 8) for k in (2, 3) for j in (2, 3)]
    return put_pixels(a, pixels)


def hook_right(a, upper):
    return hook(a, 1)


def hook_left(a, upper):
    return hook(a, -1)


# mark -> function, and where it needs room
MARKS = {'diaeresis': diaeresis, 'dot_above': dot_above, 'dotless': dotless,
         'breve': breve, 'cedilla': cedilla, 'dot_below': dot_below, 'comma_below': comma_below, 'acute': acute, 'grave': grave,
         'circumflex': circumflex, 'tilde': tilde, 'turned': turned,
         'hook_right': hook_right, 'hook_left': hook_left}
MARKS_ABOVE = {'diaeresis', 'dot_above', 'breve', 'acute', 'grave', 'circumflex', 'tilde'}
MARKS_BELOW = {'cedilla', 'dot_below', 'comma_below'}


def composed(sheet, letter):
    """Base glyph plus diacritics, made smaller or moved to make room."""
    a = sheet.get(letter.base)
    upper = letter.base.isupper()
    marks = set(letter.marks)
    unknown = marks - set(MARKS)
    if unknown:
        sys.exit(f'unknown mark {unknown.pop()!r} for {letter.char!r} (known: {", ".join(MARKS)})')
    top, bottom = ink_rows(a)
    if marks & MARKS_ABOVE and upper:
        a = squeeze(a, top, 3)
    elif marks & MARKS_ABOVE and top < 3:
        # the tall g: move it down over the faint bottom row rather than
        # squeezing, which smears its bowls together
        a = shift_down(a, 3 - top)
    if marks & MARKS_BELOW:
        if upper:
            a = squeeze(a, top, top, 12)
        elif letter.descends:
            a = shift_up(a, 3)          # like p and y, whose bodies sit higher
        else:
            a = squeeze(a, top, top - 1, 12)    # not drawn lower: a shorter letter
    for mark in letter.marks:
        a = MARKS[mark](a, upper)
    return a


def ligature(first, second, span, upper):
    """Two glyphs narrowed and set side by side over the columns `span`,
    the second overlapping the first's right edge (o and e for oe). Works
    on cells of any size; the fonts of the other tools use it too."""
    l, r = span
    n = r - l + 1
    # share of the span: the first letter's width, where the second starts
    w1, x2 = (0.67, 0.5) if upper else (0.58, 0.42)
    w1, x2 = round(n * w1), l + round(n * x2)
    out = [[0] * len(row) for row in first]
    for a, x0, w in ((first, l, w1), (second, x2, r - x2 + 1)):
        xs = [x for row in a for x, v in enumerate(row) if v]
        al, ar = min(xs), max(xs)
        for y, row in enumerate(a):
            for x in range(w):
                f = al + x * (ar - al) / (w - 1)
                i, t = int(f), f - int(f)
                v = round(row[i] * (1 - t) + row[min(i + 1, ar)] * t)
                out[y][x0 + x] = max(out[y][x0 + x], v)
    return out


def joined(sheet, letter):
    """A ligature (œ) from two of the sheet's letters, as wide as `like`."""
    l, r = bbox_x(sheet.get(letter.like))
    return ligature(sheet.get(letter.parts[0]), sheet.get(letter.parts[1]),
                    (max(0, l - 1), min(12, r + 1)), letter.like.isupper())


def rendered(sheet, char, like):
    """Render a character with a TrueType font, scaled to the glyph `like`."""
    ref = sheet.get(like)
    ys = [y for y, row in enumerate(ref) if max(row) > 6]
    top, bottom = min(ys), max(ys)
    l, r = bbox_x(ref)
    scale = 8
    big = Image.new('L', (13 * scale, CELL_H * scale), 0)
    font = ImageFont.truetype(RENDER_FONT, 20 * scale)
    d = ImageDraw.Draw(big)
    bb = d.textbbox((0, 0), char, font=font)
    gw, gh = bb[2] - bb[0], bb[3] - bb[1]
    tw, th = (r - l + 1) * scale, (bottom - top + 1) * scale
    glyph = Image.new('L', (gw, gh), 0)
    ImageDraw.Draw(glyph).text((-bb[0], -bb[1]), char, font=font, fill=255)
    glyph = glyph.resize((tw, th), Image.LANCZOS)
    big.paste(glyph, (l * scale, top * scale))
    small = big.resize((13, CELL_H), Image.BOX)
    # thicken to match the bold strokes of the sheet
    a = [[min(15, round(small.getpixel((x, y)) / 255 * 15 * 1.6)) for x in range(13)]
         for y in range(CELL_H)]
    # align the ink with the reference glyph (left edge and baseline)
    dx = bbox_x(a)[0] - l
    dy = bottom - max(y for y, row in enumerate(a) if max(row) > 6)
    out = blank()
    for y in range(CELL_H):
        for x in range(13):
            sy, sx = y - dy, x + dx
            if 0 <= sy < CELL_H and 0 <= sx < 13:
                out[y][x] = a[sy][sx]
    return out


SCRIPT_SIZE = 17         # pixels per em of the script font; taller letters are squeezed
# reduced strokes come out faint: alpha = 15 * GAIN * coverage ** GAMMA
STROKE_GAIN, STROKE_GAMMA = 1.2, 0.6
SCRIPT_BASELINE = 12     # its baseline row in the cell
TATWEEL = '\u0640'       # the joining stroke (kashida)


def components(im, threshold=128):
    """Connected areas of ink: [(pixels, (x0, y0, x1, y1))]."""
    px, (w, h) = im.load(), im.size
    seen, out = set(), []
    for y in range(h):
        for x in range(w):
            if px[x, y] < threshold or (x, y) in seen:
                continue
            todo, pts = [(x, y)], []
            seen.add((x, y))
            while todo:
                a, b = todo.pop()
                pts.append((a, b))
                for q in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                    if 0 <= q[0] < w and 0 <= q[1] < h and q not in seen and px[q] >= threshold:
                        seen.add(q)
                        todo.append(q)
            xs, ys = [p[0] for p in pts], [p[1] for p in pts]
            out.append((len(pts), (min(xs), min(ys), max(xs) + 1, max(ys) + 1)))
    return out


# the dots of a group as 2x2 squares, by the top left pixel relative to the
# group's centre: side by side with a gap of one column, three as a triangle
DOTS = {1: [(-1, -1)], 2: [(-2, -1), (1, -1)], 3: [(-1, -2), (-2, 0), (1, 0)]}


class Script:
    """Letters of a joined script, rendered by the font with its shaping.
    At the cell size the font's dots are a pixel each and run together, so
    the letters are rendered larger, reduced without their dots, and get
    them back as 2x2 squares a pixel apart."""
    S = 8

    def __init__(self, path):
        self.font = ImageFont.truetype(path, SCRIPT_SIZE * self.S,
                                       layout_engine=ImageFont.Layout.RAQM)

    def ink(self, text):
        """Image of the text, S times the cell size, the baseline at y = 2 * CELL_H * S."""
        S = self.S
        im = Image.new('L', (13 * S * (len(text) + 4), 4 * CELL_H * S), 0)
        ImageDraw.Draw(im).text((2 * 13 * S, 2 * CELL_H * S), text, font=self.font,
                                fill=255, direction='rtl', anchor='ls')
        return im

    def split(self, im):
        """-> (the image without its dots, dot groups [(n, centre x, centre y)])"""
        S = self.S
        dots = [box for n, box in components(im)
                if n < S * S * 2 and box[2] - box[0] < 1.4 * S and box[3] - box[1] < 1.4 * S]
        im = im.copy()
        d = ImageDraw.Draw(im)
        for x0, y0, x1, y1 in dots:
            d.rectangle((x0 - S // 4, y0 - S // 4, x1 + S // 4, y1 + S // 4), fill=0)
        groups = []
        for box in dots:
            for g in groups:
                if any(abs(box[0] - b[0]) < 3 * S and abs(box[1] - b[1]) < 3 * S for b in g):
                    g.append(box)
                    break
            else:
                groups.append([box])
        out = []
        for g in groups:
            xs = [(b[0] + b[2]) / 2 for b in g]
            ys = [(b[1] + b[3]) / 2 for b in g]
            out.append((len(g), sum(xs) / len(g), sum(ys) / len(g)))
        return im, out

    def glyph(self, text, width, right=None):
        """The cell of the text, its ink centred, or ending in column 11 if
        `right` (then the ink's left part may be cut off). Squeezed if
        `width` (the letter's ink, in hi-res pixels) is more than 12 columns."""
        S = self.S
        im, groups = self.split(self.ink(text))
        f = min(1, 12 * S / width) if width else 1
        if f < 1:
            im = im.resize((round(im.width * f), im.height), Image.LANCZOS)
        im, groups = self.fit_height(im, groups)
        l, _, r, _ = im.getbbox()
        left = r - 12 * S if right else (l + r - 13 * S) // 2
        top = (2 * CELL_H - SCRIPT_BASELINE) * S
        c = im.crop((left, top, left + 13 * S, top + CELL_H * S)).resize((13, CELL_H), Image.BOX)
        # thin strokes come out faint when reduced: brighten them
        a = [[min(15, round(15 * STROKE_GAIN * (c.getpixel((x, y)) / 255) ** STROKE_GAMMA)) for x in range(13)]
             for y in range(CELL_H)]
        # holes (the loop of ة ق ف ه ...): clear their middle, else the
        # reduced ring fills in
        for cx, cy, w in self.holes(im):
            x, y = round((cx - left) / S - 0.5), round((cy - top) / S - 0.5)
            for u in ((x,) if w < 1.6 * S else (x, x + 1) if (cx - left) / S - 0.5 > x else (x - 1, x)):
                if 0 <= u < 13 and 0 <= y < CELL_H:
                    a[y][u] = 0
        body = [[v > 6 for v in row] for row in a]
        for n, cx, cy in groups:
            x, y = round((cx * f - left) / S), round((cy - top) / S)
            # side by side even where the font stacks them (ي): stacked dots
            # need five rows
            pattern = DOTS[min(n, 3)]
            # within columns 0..11 (every other cell is only 12 wide)
            x = max(-min(dx for dx, _ in pattern), min(x, 10 - max(dx for dx, _ in pattern)))
            # keep a row free between the dots and the letter
            above = cy < 2 * CELL_H * S - S
            step = -1 if above else 1
            for _ in range(4):
                cells = [(x + dx + i, y + dy + j) for dx, dy in pattern for i in (0, 1) for j in (0, 1)]
                near = [(cx_, cy_ + step * k) for cx_, cy_ in cells for k in (0, 1)]
                if not any(0 <= u < 13 and 0 <= v < CELL_H and body[v][u] for u, v in near):
                    break
                y += step
            # inside the cell, rows 0..15
            lo = min(dy for _, dy in pattern)
            hi = max(dy for _, dy in pattern) + 1
            if y + hi > CELL_H - 1 or y + lo < 0:
                y = max(-lo, min(y, CELL_H - 1 - hi))
                cells = [(x + dx + i, y + dy + j) for dx, dy in pattern for i in (0, 1) for j in (0, 1)]
            for u, v in cells:
                if 0 <= u < 13 and 0 <= v < CELL_H:
                    a[v][u] = 15
        return a

    def holes(self, im):
        """Background areas enclosed by ink: [(centre x, centre y, width)]."""
        S = self.S
        l, t, r, b = im.getbbox()
        inv = im.crop((l - 1, t - 1, r + 1, b + 1)).point(lambda v: 255 if v < 128 else 0)
        out = []
        for n, (x0, y0, x1, y1) in components(inv):
            if x0 == 0 or y0 == 0 or x1 == inv.width or y1 == inv.height or n < S * S // 4:
                continue    # the outside, or too small to matter
            out.append(((x0 + x1) / 2 + l - 1, (y0 + y1) / 2 + t - 1, x1 - x0))
        return out

    def fit_height(self, im, groups):
        """Squeeze the part above the baseline (or below it) towards the
        baseline where it does not fit into the cell, dots included."""
        S = self.S
        yb = 2 * CELL_H * S
        _, t, _, b = im.getbbox()
        # a dot group needs about 1.5 rows on its far side
        t = min([t] + [cy - 1.5 * S for _, _, cy in groups if cy < yb])
        b = max([b] + [cy + 1.5 * S for _, _, cy in groups if cy >= yb])
        fa = min(1, SCRIPT_BASELINE * S / (yb - t))
        fb = min(1, (CELL_H - SCRIPT_BASELINE) * S / max(1, b - yb))
        if fa == fb == 1:
            return im, groups
        out = Image.new('L', im.size, 0)
        above = im.crop((0, 0, im.width, yb))
        above = above.resize((im.width, max(1, round(yb * fa))), Image.LANCZOS)
        out.paste(above, (0, yb - above.height))
        below = im.crop((0, yb, im.width, im.height))
        below = below.resize((im.width, max(1, round((im.height - yb) * fb))), Image.LANCZOS)
        out.paste(below, (0, yb))
        groups = [(n, cx, yb - (yb - cy) * (fa if cy < yb else fb)) for n, cx, cy in groups]
        return out, groups

    def width(self, text):
        l, _, r, _ = self.ink(text).getbbox()
        return r - l

    def alone(self, ch):
        return self.glyph(ch, self.width(ch))

    def joined(self, ch):
        """Joined to the next letter: the letter on the right, the stroke
        running on to the left edge."""
        # the letter's own width: without most of the tatweel's stroke
        width = self.width(ch + TATWEEL) - self.width(TATWEEL) * 3 // 4
        return self.glyph(ch + TATWEEL * 8, width, right=True)

    def connector(self):
        a = self.glyph(TATWEEL * 4, 0, right=True)
        return [[v if x >= 6 else 0 for x, v in enumerate(row)] for row in a]


def fixed_size(char, path, size, baseline, w, h):
    """The isolated letter in a w x h box at a fixed font size, centred,
    squeezed if too wide: rows of 0..255. For the larger fonts of the other
    screens, whose dots stay apart."""
    s = 8
    font = ImageFont.truetype(path, size * s, layout_engine=ImageFont.Layout.RAQM)
    im = Image.new('L', (4 * w * s, 3 * h * s), 0)
    ImageDraw.Draw(im).text((2 * w * s, 2 * h * s), char, font=font, fill=255,
                            direction='rtl', anchor='ls')
    l, _, r, _ = im.getbbox()
    if r - l > (w - 2) * s:
        im = im.resize((round(im.width * (w - 2) * s / (r - l)), im.height), Image.LANCZOS)
        l, _, r, _ = im.getbbox()
    left, top = (l + r - w * s) // 2, (2 * h - baseline) * s
    c = im.crop((left, top, left + w * s, top + h * s)).resize((w, h), Image.BOX)
    return [[round(255 * (c.getpixel((x, y)) / 255) ** 0.6) for x in range(w)] for y in range(h)]


def font_glyph(char, path, size, baseline, w, h, max_w, centre=None, min_w=0):
    """The letter at the font's own proportions, `size` = (letter, height):
    at the size where that letter is so many pixels tall, standing on row
    `baseline` of a w x h cell (the row below its ink), centred on column
    `centre` (default w / 2), squeezed to max_w columns or stretched to
    min_w. Parts above or below the baseline that do not fit the
    cell are squeezed towards it. Rows of 0..255."""
    s = 8
    ref, ref_h = size
    probe = ImageFont.truetype(path, 100)
    font = ImageFont.truetype(path, round(ref_h * 100 / -probe.getbbox(ref, anchor='ls')[1] * s))
    yb = 2 * h * s
    im = Image.new('L', (3 * w * s, 3 * h * s), 0)
    ImageDraw.Draw(im).text((w * s, yb), char, font=font, fill=255, anchor='ls')
    l, t, r, b = im.getbbox()
    width = min(max_w, max(min_w, (r - l) / s))
    if width * s != r - l:
        im = im.resize((round(im.width * width * s / (r - l)), im.height), Image.LANCZOS)
    fa = min(1, baseline * s / (yb - t))
    fb = min(1, (h - baseline) * s / max(1, b - yb))
    if fa < 1 or fb < 1:
        out = Image.new('L', im.size, 0)
        above = im.crop((0, 0, im.width, yb)).resize((im.width, round(yb * fa)), Image.LANCZOS)
        out.paste(above, (0, yb - above.height))
        below = im.crop((0, yb, im.width, im.height))
        out.paste(below.resize((im.width, round(below.height * fb)), Image.LANCZOS), (0, yb))
        im = out
    l, _, r, _ = im.getbbox()
    left = (l + r) // 2 - round((w / 2 if centre is None else centre) * s)
    top = yb - baseline * s
    c = im.crop((left, top, left + w * s, top + h * s)).resize((w, h), Image.BOX)
    return [[c.getpixel((x, y)) for x in range(w)] for y in range(h)]


# Letters rendered at the font's size (scale = "font"): capitals as tall as
# the sheet's H, lower-case letters with its x-height, standing on its
# baseline, or on that of p if they descend
FONT_CAP, FONT_X, FONT_BASELINE, FONT_DROP_BASELINE = ('H', 13), ('x', 9), 15, 11
# alpha = GAIN * coverage, at most MAX: the sheet's strokes are about two
# pixels at 0xc..0xd rather than solid
FONT_GAIN, FONT_MAX = 1.3, 13


def font_rendered(letter):
    # a monospaced font squeezes ж ш ю ...; measured like m or w they get
    # as wide as the sheet's m and M
    wide = letter.like in tuple('mwMW') or letter.cell in 'mwMW'
    a = font_glyph(letter.render, RENDER_FONT, FONT_CAP if letter.char.isupper() else FONT_X,
                   FONT_DROP_BASELINE if letter.descends else FONT_BASELINE,
                   13, CELL_H, 11 if letter.char.isupper() else 10, centre=6, min_w=10 if wide else 0)
    return [[min(FONT_MAX, round(15 * FONT_GAIN * v / 255)) for v in row] for row in a]


def build(sheet, profile):
    # build every glyph from the original sheet before writing any cell
    if profile.akshara:
        import todakshara
        glyphs = {l.cell: todakshara.cell_alpha(l.char, todakshara.script_of(profile)) for l in profile.letters.values()}
    elif profile.font:
        script = Script(profile.font)
        glyphs = {l.cell: script.alone(l.render) for l in profile.letters.values()}
        glyphs.update({l.cell.lower(): script.joined(l.render)
                       for l in profile.letters.values() if l.joins})
        if profile.connector:
            glyphs[profile.connector] = script.connector()
    else:
        render = font_rendered if profile.scale == 'font' else lambda l: rendered(sheet, l.render, l.like)
        glyphs = {l.cell: composed(sheet, l) if l.base else joined(sheet, l) if l.parts else render(l)
                  for l in profile.letters.values()}
    for cell, a in glyphs.items():
        sheet.put(cell, a)
    return glyphs


def preview(sheet, profile, path):
    letters = profile.letters.values()
    bases = ''.join(dict.fromkeys(l.base or l.parts or l.like for l in letters))
    chars = bases + ''.join(sorted(profile.cells))
    im = Image.new('L', (len(chars) * 14, CELL_H), 40)
    for k, ch in enumerate(chars):
        for y, row in enumerate(sheet.get(ch)):
            for x, v in enumerate(row):
                im.putpixel((k * 14 + x, y), v * 17)
    im.resize((im.width * 6, im.height * 6), Image.NEAREST).save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--lang', required=True)
    ap.add_argument('src')
    ap.add_argument('dst')
    ap.add_argument('preview', nargs='?')
    a = ap.parse_args()
    profile = todlang.load(a.lang)
    sheet = Sheet(T.unpack(open(a.src, 'rb').read()))
    build(sheet, profile)
    open(a.dst, 'wb').write(T.pack(sheet.data()))
    if a.preview:
        preview(sheet, profile, a.preview)


if __name__ == '__main__':
    main()
