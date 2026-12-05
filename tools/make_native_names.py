#!/usr/bin/env python3
"""Pictures of the language names that need real text shaping (Options > Language settings shows "German (Deutsch)"; for
Arabic-script and Indic names the letters must join / form clusters, which the unshaped name atlas cannot do).

Usage: python3 -I tools/make_native_names.py LANGDIR
Reads `name` of LANGDIR/CODE.lang and writes LANGDIR/flags/native-CODE.png: white on transparent, 2x the size the game draws
them (the game scales by 1/2), BOX_HEIGHT px high with the baseline at BASELINE. Needs Pillow with Raqm (HarfBuzz).
Only these scripts get a picture; every other name is drawn as text from the name atlas.

It also writes LANGDIR/flags/flagname-CODE.png for EVERY language: the name in white with a black stroke, drawn over the language's
flag on Configuration Mode's film strip (bold face, 2x size, the game scales it to fit the flag).
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

SIZE, BOX_HEIGHT, BASELINE, PAD = 40, 56, 44, 3
DEJAVU = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
DEJAVU_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
CJK = "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"
FREESERIF = "/usr/share/fonts/truetype/freefont/FreeSerif.ttf"


def main():
    lang = Path(sys.argv[1])
    fonts = lang / "fonts"
    table = {"ar": DEJAVU, "apc": DEJAVU, "arz": DEJAVU, "fa": DEJAVU, "pa": FREESERIF, "ur": FREESERIF,
             "hi": fonts / "FreeSans.ttf", "mr": fonts / "FreeSans.ttf", "bn": fonts / "FreeSans.ttf",
             "ta": fonts / "NotoSansTamil-Regular.ttf", "te": fonts / "NotoSansTelugu-Regular.ttf",
             "jv": fonts / "NotoSansJavanese-Regular.ttf"}
    for code, font_path in table.items():
        name = next((l.split(None, 1)[1].strip() for l in (lang / f"{code}.lang").read_text(encoding="utf-8").splitlines()
                     if l.startswith("name ")), None)
        if not name:
            print(f"{code}: no name line", file=sys.stderr); continue
        font = ImageFont.truetype(str(font_path), SIZE, layout_engine=ImageFont.Layout.RAQM)
        canvas = Image.new("L", (int(font.getlength(name, language=code)) + 6 * SIZE, BOX_HEIGHT), 0)
        ImageDraw.Draw(canvas).text((3 * SIZE, BASELINE), name, font=font, fill=255, anchor="ls", language=code)
        box = canvas.getbbox()
        if box is None:
            print(f"{code}: nothing drawn", file=sys.stderr); continue
        alpha = canvas.crop((box[0] - PAD, 0, box[2] + PAD, BOX_HEIGHT))
        out = Image.new("RGBA", alpha.size, (255, 255, 255, 0))
        out.putalpha(alpha)
        (lang / "flags").mkdir(exist_ok=True)
        out.save(lang / "flags" / f"native-{code}.png", optimize=True)
        print(f"{code}: {name} -> {alpha.size[0]}x{alpha.size[1]}")


def flag_names(lang):
    """flagname-CODE.png: white text, black stroke, for every language."""
    fonts = lang / "fonts"
    special = {"ja": CJK, "zh": CJK, "yue": CJK, "wuu": CJK, "ko": fonts / "NanumGothic.ttf",
               "hi": fonts / "FreeSans.ttf", "mr": fonts / "FreeSans.ttf", "bn": fonts / "FreeSans.ttf",
               "pa": FREESERIF, "ur": FREESERIF, "ta": fonts / "NotoSansTamil-Regular.ttf",
               "te": fonts / "NotoSansTelugu-Regular.ttf", "jv": fonts / "NotoSansJavanese-Regular.ttf"}
    size, stroke, height, baseline = 52, 5, 84, 62
    for path in sorted(lang.glob("*.lang")):
        code = path.stem
        name = next((l.split(None, 1)[1].strip() for l in path.read_text(encoding="utf-8").splitlines() if l.startswith("name ")), None)
        if not name:
            continue
        font = ImageFont.truetype(str(special.get(code, DEJAVU_BOLD)), size, layout_engine=ImageFont.Layout.RAQM)
        canvas = Image.new("RGBA", (int(font.getlength(name, language=code)) + 6 * size, height), (0, 0, 0, 0))
        ImageDraw.Draw(canvas).text((3 * size, baseline), name, font=font, fill=(255, 255, 255, 255), anchor="ls", language=code,
                                    stroke_width=stroke, stroke_fill=(0, 0, 0, 255))
        box = canvas.getbbox()
        canvas.crop((box[0] - 2, 0, box[2] + 2, height)).save(lang / "flags" / f"flagname-{code}.png", optimize=True)
        print(f"flagname-{code}: {name}")


if __name__ == "__main__":
    main()
    flag_names(Path(sys.argv[1]))
