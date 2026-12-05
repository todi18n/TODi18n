#!/usr/bin/env python3
"""Glyphs of the Configuration Mode screens (the editor's lists and titles): Latin text in the narrow sans face that the
original's lesson screens use, rendered once into an alpha atlas that the game loads on demand. Never needed by the game itself.

Usage: python3 -I tools/build_ui_atlas.py OUTDIR
Writes OUTDIR/ui.atlas (HGL2, see tools/import_typing_language.py) and OUTDIR/ui.map: "glyphs BASELINE HEIGHT SIZE PAD", then
one "STYLE CODEPOINT GLYPH" line per character (STYLE b = bold, r = regular, s = serif bold, i = bold italic). The box of a glyph is exactly its advance wide
(no ink cropping), so a text is laid out by adding the box widths. Fonts: Liberation Sans Narrow and Liberation Serif (SIL OFL 1.1).
"""
import os, struct, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_typing_language as imp

SIZE, HEIGHT, BASE = 30, 40, 31
ITALIC_OVERHANG = 3   # italic glyphs lean past their advance: their box is this much wider (config_ui_draw.cpp kItalicOverhang)
FONTS = {"b": "/usr/share/fonts/truetype/liberation/LiberationSansNarrow-Bold.ttf",
         "r": "/usr/share/fonts/truetype/liberation/LiberationSansNarrow-Regular.ttf",
         "s": "/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf",   # s: the serif face of the menu drum's label
         "i": "/usr/share/fonts/truetype/liberation/LiberationSansNarrow-BoldItalic.ttf"}   # i: the speech bubble's italic text
if os.environ.get("UI_SERIF_FONT"):   # try another serif face for the drum label (not for redistribution unless its licence allows)
    FONTS["s"] = os.environ["UI_SERIF_FONT"]
RANGES = [(0x20, 0x7F), (0xA0, 0x250), (0x1E00, 0x1F00), (0x2018, 0x2020), (0x2026, 0x2027)]


def main():
    from PIL import Image, ImageDraw, ImageFont
    out = Path(sys.argv[1])
    images, lines = [], []
    for style, path in FONTS.items():
        font = ImageFont.truetype(path, SIZE)
        notdef = bytes(font.getmask("\U0010FFFF"))
        for lo, hi in RANGES:
            for cp in range(lo, hi):
                ch = chr(cp)
                advance = max(1, int(round(font.getlength(ch))))
                if style == "i": advance += ITALIC_OVERHANG
                img = Image.new("L", (advance, HEIGHT), 0)
                if ch != " ":
                    mask = font.getmask(ch)
                    if mask.size == (0, 0) or bytes(mask) == notdef: continue
                    ImageDraw.Draw(img).text((0, BASE), ch, font=font, fill=255, anchor="ls")
                lines.append(f"{style} {cp} {len(images)}")
                images.append(img)
    WIDTH = 1024
    x = y = 0
    placed = []
    for img in images:
        w, h = img.size
        if x + w > WIDTH: x, y = 0, y + HEIGHT
        placed.append((x, y, w, h)); x += w
    height = 1
    while height < y + HEIGHT: height *= 2
    sheet = Image.new("L", (WIDTH, height), 0)
    for img, (px, py, _w, _h) in zip(images, placed): sheet.paste(img, (px, py))
    out.mkdir(parents=True, exist_ok=True)
    data = b"HGL2" + struct.pack("<III", WIDTH, height, len(placed))
    data += b"".join(struct.pack("<HHHH", *r) for r in placed) + imp.rle(sheet.tobytes())
    (out / "ui.atlas").write_bytes(data)
    (out / "ui.map").write_text("\n".join([f"glyphs {BASE} {HEIGHT} {SIZE} 0"] + lines) + "\n", encoding="utf-8")
    print(f"{len(images)} glyphs, {WIDTH}x{height}, {len(data)} bytes")


if __name__ == "__main__":
    main()
