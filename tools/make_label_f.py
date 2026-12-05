#!/usr/bin/env python3
"""Renders the letter f for the drum label of Configuration mode as a bitmap, in the look of the original drum textures; never needed by the game itself.

Usage: python3 -I tools/make_label_f.py FONT.ttf OUT.png
The original menu textures (typing_komono_title) have every letter of "Configuration mode" except f. The label is assembled from letters cut out of them
at run time (src/port/scene/label_glyphs.h); the f comes from this picture: 48 rows (the band of the label), baseline at row 28, x-height rows 13..28 like the
originals, light fill with a soft dark outline. Only the rendered picture is used by the game, not the font.
"""
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

BASELINE, XTOP, ROWS, MARGIN = 28, 13, 48, 5


def main():
    font_path, out = sys.argv[1], sys.argv[2]
    # size the font so that the x-height of its n is the originals' 16 rows (13..28)
    size = 20
    for s in range(20, 80):
        font = ImageFont.truetype(font_path, s)
        box = font.getbbox("n", anchor="ls")
        if -box[1] >= BASELINE - XTOP + 1:
            size = s
            break
    font = ImageFont.truetype(font_path, size)
    box = font.getbbox("f", anchor="ls")
    width = box[2] - box[0]
    canvas = Image.new("L", (width + 2 * MARGIN, ROWS), 0)
    ImageDraw.Draw(canvas).text((MARGIN - box[0], BASELINE + 1), "f", font=font, fill=255, anchor="ls")
    ink = canvas
    halo = ink.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.0))
    px_ink, px_halo = ink.load(), halo.load()
    img = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    px = img.load()
    for y in range(ROWS):
        lum = max(150, int(250 - (y - XTOP) * 1.2)) if y >= XTOP - 6 else 250
        for x in range(canvas.width):
            a_ink = px_ink[x, y] / 255.0
            a_halo = min(1.0, px_halo[x, y] / 255.0 * 0.95)
            a = max(a_ink, a_halo)
            if a <= 0:
                continue
            shade = lum * (a_ink / a)
            px[x, y] = (int(shade), int(shade), int(shade), int(255 * a))
    img.save(out)
    print(f"font size {size}, f {img.width} x {img.height}")


if __name__ == "__main__":
    main()
