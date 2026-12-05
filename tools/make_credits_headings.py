#!/usr/bin/env python3
"""Renders the credits headings of the port's own sections ("PORT", "CONFIG MODE") as 512 x 32 bitmaps in the look of the original headings; never needed by the game.

Usage: python3 -I tools/make_credits_headings.py CaslonAntique-Bold.ttf OUTDIR
Writes OUTDIR/credits-port.png and OUTDIR/credits-config-mode.png (the game reads them from lang/flags) (white on transparent, 4-bit alpha like the originals).

The original headings (sprites 0xB40 DIRECTOR, 0xB45 PLANNERS, 0xB49 PRODUCERS, 0xB4A PROGRAMMERS, 0xB52 SOUND DESIGNERS, 0xB53 SPECIAL THANKS TO, 0xB55 WORD EDITORS,
0xB3F DESIGNERS: 512 x 32 textures, stored upside down, drawn centred on screen (320, 260)) are set in Caslon Antique capitals with a deliberate "jumping" look.
Measured on all eight (upright, rows from the top):
  * every letter has its own size: cap height 18..25 rows (the biggest letters of the font at about 35 px, i.e. cap height 24..25), roughly uniform;
  * every letter has its own height: the vertical centre of a letter is 15..17.5, about one letter in six is raised so that its centre is 12..13.5
    (U in PRODUCERS, M in PROGRAMMERS, C, O, E in SPECIAL / DIRECTOR); no letter is lowered below row 29;
  * the gaps between letters are irregular (0..4 rows apart, a few touch), word gaps are 13..16 columns;
  * 4-bit alpha (ARGB4444, 16 levels): soft one-pixel edges, mostly solid inside; no rotation.
The pattern looks random, so it is generated from a seed per heading (SEEDS below, picked by eye among a few hundred so that the result stays inside the measured ranges
and no two neighbours repeat the same size). Only the rendered pictures are used by the game, not the font (Caslon Antique's licence forbids shipping it).
"""
import random
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 512, 32
FULL = 36            # font size of a full-height letter (cap height 24..25 rows, widths match the original D E T O P G M N)
SUPER = 4            # supersampling before the threshold
ROUGH = 0.3          # edge roughness: the outline is displaced by up to about this many rows / columns (smooth random field)
BLUR = 0.7          # rows of final softening before the 4-bit quantisation (the originals have wider soft edges than a box-filtered rendering)
GAIN = 1.12          # coverage is multiplied by this before it becomes alpha: the originals are heavier than a plain rendering
SCALE_MIN = 0.74     # smallest letter: cap height 18
GAP = (1, 4)         # columns between letters
SPACE = (13, 16)     # columns of a word space
HEADINGS = {"credits-port.png": ("PORT", 2), "credits-config-mode.png": ("CONFIG MODE", 5)}


def layout(text, seed, font_path):
    """Returns [(char, font size, x, centre row)] with the heading centred on column 256, and the total width."""
    rng = random.Random(seed)
    items, x, last = [], 0.0, None
    for ch in text:
        if ch == " ":
            x += rng.randint(*SPACE)
            continue
        while True:
            size = max(8, round(FULL * rng.uniform(SCALE_MIN, 1.0)))
            if last is None or abs(size - last) >= 3:   # neighbours never look alike
                break
        last = size
        centre = rng.uniform(15.0, 17.5)
        if rng.random() < 0.18:
            centre -= rng.uniform(3.0, 4.5)               # a raised letter
        font = ImageFont.truetype(font_path, size)
        box = font.getbbox(ch, anchor="ls")
        items.append((ch, size, x - box[0], centre, box[2] - box[0]))
        x += box[2] - box[0] + rng.randint(*GAP)
    total = x - rng.randint(*GAP)
    return items, total


def roughen(canvas, seed):
    """The originals' edges are ragged (distressed, pre-scaled art): displace the supersampled picture by a smooth random field."""
    rng = np.random.default_rng(seed)
    h, w = canvas.height, canvas.width
    fields = []
    for _ in range(2):
        noise = Image.fromarray(rng.integers(0, 256, (h, w), dtype=np.uint8), "L").filter(ImageFilter.GaussianBlur(SUPER * 0.5))
        a = np.asarray(noise, dtype=np.float32)
        fields.append((a - a.mean()) / (a.std() + 1e-6) * ROUGH * SUPER * 0.5)
    ys, xs = np.mgrid[0:h, 0:w]
    sx = np.clip(np.rint(xs + fields[0]), 0, w - 1).astype(int)
    sy = np.clip(np.rint(ys + fields[1]), 0, h - 1).astype(int)
    return Image.fromarray(np.asarray(canvas)[sy, sx], "L")


def render(text, seed, font_path):
    items, total = layout(text, seed, font_path)
    x0 = W / 2 - total / 2
    canvas = Image.new("L", (W * SUPER, H * SUPER), 0)
    draw = ImageDraw.Draw(canvas)
    for ch, size, x, centre, _ in items:
        font = ImageFont.truetype(font_path, size * SUPER)
        box = font.getbbox(ch, anchor="ls")
        cap = font.getbbox("H", anchor="ls")           # centre the capitals' height, not the glyph's own box (O overshoots, Q hangs)
        base = centre * SUPER + (-cap[1]) / 2
        draw.text(((x0 + x) * SUPER, base), ch, font=font, fill=255, anchor="ls")
    canvas = roughen(canvas, seed)
    # anti-aliased like the originals: 4-bit alpha (16 levels, 0x00..0xFF in steps of 17)
    small = canvas.resize((W, H), Image.BOX).filter(ImageFilter.GaussianBlur(BLUR)).point(lambda v: min(15, round(v * GAIN / 17)) * 17)
    img = Image.new("RGBA", (W, H), (255, 255, 255, 0))
    img.putalpha(small)
    return img, total


def main():
    font_path, outdir = sys.argv[1], sys.argv[2]
    for name, (text, seed) in HEADINGS.items():
        img, total = render(text, seed, font_path)
        img.save(f"{outdir}/{name}")
        print(f"{name}: {text!r} seed {seed}, {total:.0f} columns wide")


if __name__ == "__main__":
    main()
