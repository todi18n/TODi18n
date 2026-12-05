#!/usr/bin/env python3
"""Glyphs for the record name entries (Drill, final report, Boss mode): every non-ASCII character a todi18n language can
type, rendered once into one alpha atlas that the game loads on demand. Never needed by the game itself.

Usage: python3 -I tools/build_name_atlas.py TODI18N_DIR OUTDIR
Writes OUTDIR/names.atlas (the HGL2 format of the language atlases, see tools/import_typing_language.py) and
OUTDIR/names.map ("glyphs BASELINE HEIGHT SIZE PAD", then one "CODEPOINT GLYPH" line per character).

A name cell holds one code point, so a character is drawn on its own, unshaped: Indic signs and Arabic letters appear in
their isolated form. ASCII is not in the atlas (the name boxes have their own font for it).
"""
import struct, sys, tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_typing_language as imp

SIZE, HEIGHT, BASE, PAD = 30, 36, 29, 1   # font size, box height, baseline row, side padding of a glyph (px)
DEJAVU = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
CJK = "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"
FALLBACKS = [DEJAVU, "/usr/share/fonts/truetype/freefont/FreeSerif.ttf", "/usr/share/fonts/truetype/freefont/FreeSans.ttf", CJK]


def cjk_characters(todi):
    """Hanzi of the sets the game has slots for, kana, JIS level 1 kanji and the common Hangul syllables."""
    sys.path.insert(0, str(todi / "tools"))
    import todhanzi
    chars = set()
    for charset in ("gb", "big5", "wu"):
        chars |= set(todhanzi.chars_of(charset))
    chars |= {chr(c) for c in range(0x3041, 0x3097)} | {chr(c) for c in range(0x30A1, 0x30FB)}
    for lead in range(0x88, 0x99):
        for trail in range(0x40, 0xFD):
            try: chars.add(bytes([lead, trail]).decode("cp932"))
            except UnicodeDecodeError: pass
    for lead in range(0xB0, 0xC9):
        for trail in range(0xA1, 0xFF):
            try: chars.add(bytes([lead, trail]).decode("euc-kr"))
            except UnicodeDecodeError: pass
    return chars


def main():
    from PIL import Image, ImageDraw, ImageFont
    todi, out = Path(sys.argv[1]), Path(sys.argv[2])
    sys.path.insert(0, str(todi / "tools"))
    import todakshara
    wanted = {}   # code point -> preferred font
    for path in sorted((todi / "lang").glob("*.toml")):
        prof = tomllib.loads(path.read_text(encoding="utf-8"))
        font = prof.get("font")
        if prof.get("akshara"):
            font = todakshara.SCRIPTS[prof.get("script", "devanagari")].font
        letters = set(prof.get("letters", {})) | set(prof.get("aliases", {})) | set(prof.get("aliases", {}).values())
        for d in prof.get("letters", {}).values():
            if d.get("case"): letters.add(d["case"])
        for ch in list(letters):
            letters |= {ch.upper(), ch.lower()}
        for ch in letters:
            if len(ch) == 1 and ord(ch) >= 128: wanted.setdefault(ord(ch), font)
    for ch in cjk_characters(todi): wanted.setdefault(ord(ch), CJK if ord(ch) < 0xAC00 or ord(ch) > 0xD7A3 else todakshara.SCRIPTS["korean"].font)
    # Latin letters people have in their names: the Latin-1, Latin Extended-A and the Vietnamese / Latin Extended Additional ranges
    for cp in list(range(0xC0, 0x250)) + list(range(0x1E00, 0x1F00)):
        if cp not in (0xD7, 0xF7): wanted.setdefault(cp, None)
    fonts = {}
    def load(path):
        if path not in fonts:
            fonts[path] = ImageFont.truetype(path, SIZE) if path and Path(path).exists() else None
        return fonts[path]
    def covers(font, ch):
        # a font without the character draws its .notdef box: compare with the box of an unassigned code point
        notdef = font.getmask("\U0010FFFF")
        mask = font.getmask(ch)
        return mask.size != (0, 0) and (mask.size != notdef.size or bytes(mask) != bytes(notdef))
    images, rects, ids, missing = [], [], {}, []
    for cp, preferred in sorted(wanted.items()):
        ch = chr(cp)
        font = next((f for f in (load(preferred), *[load(p) for p in FALLBACKS]) if f and covers(f, ch)), None)
        if font is None:
            missing.append(cp); continue
        bare = unicodedata_mark(ch)
        canvas = Image.new("L", (4 * SIZE, HEIGHT), 0)
        draw = ImageDraw.Draw(canvas)
        # unshaped (a combining sign would get a dotted circle); the glyph is cropped to its ink and padded
        draw.text((2 * SIZE, BASE), ch, font=font, fill=255, anchor="ls", features=["-liga"])
        box = canvas.getbbox()
        advance = max(1, int(round(font.getlength(ch))))
        if box is None:
            missing.append(cp); continue
        left = min(box[0], 2 * SIZE) if not bare else box[0]
        right = max(box[2], 2 * SIZE + advance) if not bare else box[2]
        width = right - left + 2 * PAD
        img = Image.new("L", (width, HEIGHT), 0)
        img.paste(canvas.crop((left, 0, right, HEIGHT)), (PAD, 0))
        ids[cp] = len(images)
        images.append(img)
    # shelf packing, as imp.Atlas.pack
    WIDTH = 2048
    x = y = row = 0
    placed = []
    for img in images:
        w, h = img.size
        if x + w > WIDTH: x, y, row = 0, y + row, 0
        placed.append((x, y, w, h)); x += w; row = max(row, h)
    height = 1
    while height < y + row: height *= 2
    sheet = Image.new("L", (WIDTH, height), 0)
    for img, (px, py, _w, _h) in zip(images, placed): sheet.paste(img, (px, py))
    out.mkdir(parents=True, exist_ok=True)
    data = b"HGL2" + struct.pack("<III", WIDTH, height, len(placed))
    data += b"".join(struct.pack("<HHHH", *r) for r in placed) + imp.rle(sheet.tobytes())
    (out / "names.atlas").write_bytes(data)
    lines = [f"glyphs {BASE} {HEIGHT} {SIZE} {PAD}"] + [f"{cp} {g}" for cp, g in ids.items()]
    (out / "names.map").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(ids)} glyphs, {WIDTH}x{height}, {len(data)} bytes; no glyph for {len(missing)} characters")
    if missing: print("  ranges:", sorted({hex(c >> 8) for c in missing}))


def unicodedata_mark(ch):
    import unicodedata
    return unicodedata.category(ch).startswith("M")


if __name__ == "__main__":
    main()
