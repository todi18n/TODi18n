#!/usr/bin/env python3
"""Bitmap glyphs for the key labels of the TOD tutorial's laptop in scripts the label stroke font cannot draw (lang/CODE.keycaps).

    python3 -I tools/make_keycaps.py te lang/te.keycaps [font.ttf]

One 64 x 64 alpha cell per code point: every letter of the script on its own, every combining sign on a dotted circle (as a keycap
shows it), all at one scale (the biggest glyph fits) so that vowel signs stay small next to consonants. Plus '@' from DejaVu,
which the stroke font lacks. File: "KCP1", u32 count, u32 cell, count x u32 code point, then the cells zero-run packed
(token >= 128: token - 127 zeros; else token + 1 literal bytes), as the HGL2 atlases.
"""
import os
import struct
import sys
import unicodedata

CELL = 64
# the code points the layout puts on its keys (Telugu InScript, X layout in(tel))
TELUGU_KEYS = ("ొఒ౧౨౩౪౫౬౭౮౯౦ః" "ృఋ" "ౌఔైఐాఆీఈూఊబభహఙగఘదధజఝడఢఞ" "ోఓేఏ్అిఇుఉపఫరఱకఖతథచఛటఠ" "ెఎంఁమణనవలళసశష" "య")
# Bengali InScript (X layout in(ben)): digits, vowel signs, independent vowels, consonants, nukta, hasanta, danda; FreeSans has Bengali
BENGALI_KEYS = "".join(chr(c) for c in [0x964, 0x981, 0x982, 0x983, 0x985, 0x986, 0x987, 0x988, 0x989, 0x98A, 0x98B, 0x98F, 0x990, 0x993, 0x994, *range(0x995, 0x9A9), *range(0x9AA, 0x9B1), 0x9B2, *range(0x9B6, 0x9BA), 0x9BC, 0x9BE, 0x9BF, 0x9C0, 0x9C1, 0x9C2, 0x9C3, 0x9C7, 0x9C8, 0x9CB, 0x9CC, 0x9CD, 0x9DD, 0x9DF, *range(0x9E6, 0x9F0)])
# Devanagari InScript (hi, mr), Tamil InScript, Arabic 101 (ar arz apc), Persian ISIRI (fa), Pakistani phonetic Urdu (ur pa): every label of the layout
# in key_layout.cpp, both levels (tools: dump KeyLabelFor / KeyTypedFor of the layout and keep what is not ASCII or Latin-1)
DEVANAGARI_KEYS = "".join(chr(c) for c in [0x901, 0x902, 0x903, 0x905, 0x906, 0x907, 0x908, 0x909, 0x90A, 0x90B, 0x90D, 0x90E, 0x90F, 0x910, 0x911, 0x912, 0x913, 0x914, 0x915, 0x916, 0x917, 0x918, 0x919, 0x91A, 0x91B, 0x91C, 0x91D, 0x91E, 0x91F, 0x920, 0x921, 0x922, 0x923, 0x924, 0x925, 0x926, 0x927, 0x928, 0x929, 0x92A, 0x92B, 0x92C, 0x92D, 0x92E, 0x92F, 0x930, 0x931, 0x932, 0x933, 0x934, 0x935, 0x936, 0x937, 0x938, 0x939, 0x93C, 0x93E, 0x93F, 0x940, 0x941, 0x942, 0x943, 0x945, 0x946, 0x947, 0x948, 0x949, 0x94A, 0x94B, 0x94C, 0x94D, 0x95F, 0x964, 0x966, 0x967, 0x968, 0x969, 0x96A, 0x96B, 0x96C, 0x96D, 0x96E, 0x96F])
TAMIL_KEYS = "".join(chr(c) for c in [0x964, 0xB82, 0xB83, 0xB85, 0xB86, 0xB87, 0xB88, 0xB89, 0xB8A, 0xB8E, 0xB8F, 0xB90, 0xB92, 0xB93, 0xB94, 0xB95, 0xB99, 0xB9A, 0xB9C, 0xB9E, 0xB9F, 0xBA3, 0xBA4, 0xBA8, 0xBA9, 0xBAA, 0xBAE, 0xBAF, 0xBB0, 0xBB1, 0xBB2, 0xBB3, 0xBB4, 0xBB5, 0xBB6, 0xBB7, 0xBB8, 0xBB9, 0xBBE, 0xBBF, 0xBC0, 0xBC1, 0xBC2, 0xBC6, 0xBC7, 0xBC8, 0xBCA, 0xBCB, 0xBCC, 0xBCD, 0x20B9])
ARABIC_KEYS = "".join(chr(c) for c in [0x60C, 0x61B, 0x61F, 0x621, 0x622, 0x623, 0x624, 0x625, 0x626, 0x627, 0x628, 0x629, 0x62A, 0x62B, 0x62C, 0x62D, 0x62E, 0x62F, 0x630, 0x631, 0x632, 0x633, 0x634, 0x635, 0x636, 0x637, 0x638, 0x639, 0x63A, 0x640, 0x641, 0x642, 0x643, 0x644, 0x645, 0x646, 0x647, 0x648, 0x649, 0x64A, 0x64B, 0x64C, 0x64D, 0x64E, 0x64F, 0x650, 0x651, 0x652, 0xFEF5, 0xFEF7, 0xFEF9, 0xFEFB])
PERSIAN_KEYS = "".join(chr(c) for c in [0x60C, 0x61B, 0x61F, 0x621, 0x622, 0x623, 0x624, 0x625, 0x626, 0x627, 0x628, 0x629, 0x62A, 0x62B, 0x62C, 0x62D, 0x62E, 0x62F, 0x630, 0x631, 0x632, 0x633, 0x634, 0x635, 0x636, 0x637, 0x638, 0x639, 0x63A, 0x640, 0x641, 0x642, 0x643, 0x644, 0x645, 0x646, 0x647, 0x648, 0x64A, 0x64B, 0x64C, 0x64D, 0x64E, 0x64F, 0x650, 0x651, 0x653, 0x654, 0x66A, 0x66B, 0x66C, 0x670, 0x67E, 0x686, 0x698, 0x6A9, 0x6AF, 0x6CC, 0x6F0, 0x6F1, 0x6F2, 0x6F3, 0x6F4, 0x6F5, 0x6F6, 0x6F7, 0x6F8, 0x6F9, 0xFDFC])
URDU_KEYS = "".join(chr(c) for c in [0x60C, 0x61B, 0x61F, 0x621, 0x622, 0x624, 0x626, 0x627, 0x628, 0x62A, 0x62B, 0x62C, 0x62D, 0x62E, 0x62F, 0x630, 0x631, 0x632, 0x633, 0x634, 0x635, 0x636, 0x637, 0x638, 0x639, 0x63A, 0x641, 0x642, 0x644, 0x645, 0x646, 0x648, 0x679, 0x67E, 0x686, 0x688, 0x691, 0x698, 0x6A9, 0x6AF, 0x6BA, 0x6BE, 0x6C1, 0x6C3, 0x6CC, 0x6D2, 0x6D4])
NOTO = "/home/user/.local/share/fonts/"
ANDROID = "/home/user/.local/share/JetBrains/Toolbox/apps/android-studio/plugins/design-tools/resources/layoutlib/data/fonts/"
# code -> (keys, fonts to try, OpenType language, mark base, centre vertically). A combining sign is shown on a dotted circle (Indic) or alone (Arabic).
SCRIPTS = {"te": (TELUGU_KEYS, [NOTO + "NotoSansTelugu-Regular.ttf"], "te", True, False), "bn": (BENGALI_KEYS, ["/usr/share/fonts/truetype/freefont/FreeSans.ttf"], "bn", True, False),
           "hi": (DEVANAGARI_KEYS, [ANDROID + "NotoSansDevanagari-VF.ttf"], "hi", True, False),
           "ta": (TAMIL_KEYS, [NOTO + "NotoSansTamil-Regular.ttf"], "ta", True, False),
           "ar": (ARABIC_KEYS, [ANDROID + "NotoNaskhArabic-Regular.ttf"], "ar", False, True),
           "fa": (PERSIAN_KEYS, [ANDROID + "NotoNaskhArabic-Regular.ttf"], "fa", False, True),
           "ur": (URDU_KEYS, [ANDROID + "NotoNaskhArabic-Regular.ttf"], "ur", False, True)}
# labels any script needs that its font lacks (the rupee sign on the Tamil keyboard): from DejaVu
DEJAVU_EXTRA = {0x20B9}


def rle(data):
    out, i = bytearray(), 0
    while i < len(data):
        if data[i] == 0:
            n = 1
            while i + n < len(data) and data[i + n] == 0 and n < 128:
                n += 1
            out.append(127 + n); i += n
        else:
            n = 1
            while i + n < len(data) and n < 128 and not (data[i + n] == 0 and i + n + 1 < len(data) and data[i + n + 1] == 0):
                n += 1
            out.append(n - 1); out += data[i:i + n]; i += n
    return bytes(out)


def main():
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    code, out = sys.argv[1], sys.argv[2]
    chars, fontpaths, lang, circle, centre = SCRIPTS[code]
    fontpath = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] else next(f for f in fontpaths if os.path.exists(f))
    size = 200
    font = ImageFont.truetype(fontpath, size)
    if "VF" in fontpath:   # variable font: a medium-bold instance, the label is small on screen
        font.set_variation_by_axes([500])
    dejavu = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", size)
    items = []   # (code point, 'L' image of the ink at 4x size, font)
    for cp in [ord(c) for c in chars if ord(c) not in DEJAVU_EXTRA] + sorted(DEJAVU_EXTRA if code == "ta" else []) + [ord("@")]:
        ch = chr(cp)
        combining = unicodedata.category(ch) in ("Mn", "Mc")
        text = "◌" + ch if combining and circle else ch
        canvas = Image.new("L", (size * 4, size * 3), 0)
        f = dejavu if cp == ord("@") or cp in DEJAVU_EXTRA else font
        if combining and not circle:   # Arabic harakat: the mark alone (a shaping engine would add a dotted circle)
            f = ImageFont.truetype(font.path, size, layout_engine=ImageFont.Layout.BASIC)
        ImageDraw.Draw(canvas).text((size, size * 2), text, font=f, fill=255, anchor="ls", language=lang if f is font else None)
        if canvas.getbbox() is None:
            continue
        items.append((cp, canvas))
    # a common scale and baseline: the tallest/widest letter fits the cell with a margin
    boxes = [(cp, c.getbbox()) for cp, c in items if cp != ord("@")]
    top = min(b[1] for _, b in boxes); bottom = max(b[3] for _, b in boxes)
    width = max(b[2] - b[0] for _, b in boxes)
    scale = (CELL * 0.8) / (bottom - top if code == "ta" else max(bottom - top, width)) * (1.0 if code == "ta" else 1.35)   # Tamil: the two-part vowel signs are wide, the height decides   # a little bigger than the biggest fits: the wider ones shrink individually
    cells, codes = [], []
    for cp, canvas in sorted(items):
        b = canvas.getbbox()
        if cp == ord("@"):
            s = (CELL * 0.8) / max(b[3] - b[1], b[2] - b[0]) * 0.8
            glyph = canvas.crop(b).resize((max(1, round((b[2] - b[0]) * s)), max(1, round((b[3] - b[1]) * s))), Image.LANCZOS)
            cell = Image.new("L", (CELL, CELL), 0)
            cell.paste(glyph, ((CELL - glyph.width) // 2, int(CELL * 0.1) + (int(CELL * .8) - glyph.height) // 2))
        else:
            alone = not circle and unicodedata.category(chr(cp)) in ("Mn", "Mc")   # Arabic marks drawn without a base
            canvas = canvas.filter(ImageFilter.MaxFilter(5 if alone else 9))   # bolder: the label is only ~15 px tall on screen
            b = canvas.getbbox()
            b0 = scale * 1.7 if alone else scale   # Arabic marks drawn alone: bigger, they are tiny strokes
            k = min(b0, CELL * 0.92 / (b[2] - b[0]), CELL * 0.98 / (b[3] - b[1]))
            sc = canvas.resize((round(canvas.width * k), round(canvas.height * k)), Image.LANCZOS)
            cx = (b[0] + b[2]) / 2 * k
            cell = Image.new("L", (CELL, CELL), 0)
            ox = round(CELL / 2 - cx); oy = round(CELL * 0.1 - top * k)
            if centre: oy = round(CELL / 2 - (b[1] + b[3]) / 2 * k)   # Arabic script: each ink centred (a mark, a hamza, a tall alef)
            oy = max(round(1 - b[1] * k), min(oy, round(CELL - 1 - b[3] * k)))   # keep the ink inside the cell
            cell.paste(sc, (ox, oy))
        cells.append(cell.tobytes()); codes.append(cp)
    data = b"KCP1" + struct.pack("<II", len(codes), CELL) + b"".join(struct.pack("<I", c) for c in codes) + rle(b"".join(cells))
    open(out, "wb").write(data)
    print(len(codes), "glyphs,", len(data), "bytes, scale", round(scale, 3))
    # contact sheet for a look
    if len(sys.argv) > 4:
        sheet = Image.new("L", (16 * CELL, ((len(cells) + 15) // 16) * CELL), 0)
        for i, c in enumerate(cells):
            sheet.paste(Image.frombytes("L", (CELL, CELL), c), (i % 16 * CELL, i // 16 * CELL))
        sheet.save(sys.argv[4])


main()
