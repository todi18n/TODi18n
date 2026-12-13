#!/usr/bin/env python3
"""Renders the hyphen the original menu font lacks (its glyph table has letters and digits only) as lang/flags/menu-hyphen.png; never needed by the game.

Usage: python3 -I tools/make_menu_hyphen.py LANGDIR
The picture is white on transparent, 5x the size the game draws it (8 x 3 px at menu scale 1, see MenuHyphen in world_keyboard_setup.cpp): a short slab like the
crossbars of the typewriter-style letters, with their slightly ragged edge, 4-bit alpha like the original textures. The game tints it with the text colour and
draws a black copy offset by the text shadow first, as MenuTextScaled's text gets.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

W, H, SUPER = 40, 15, 4
ROUGH = 0.9          # edge displacement in output pixels (the letters' edges wander by about a pixel at this size)
SEED = 7


def main():
    rng = np.random.default_rng(SEED)
    sw, sh = W * SUPER, H * SUPER
    # a slab with a slightly heavier, squarer end (serifs) than its middle: the bar is 11 rows high, its ends 13
    mask = np.zeros((sh, sw), np.float32)
    mid_top, mid_bot = int(sh * 0.2), int(sh * 0.8)
    end_top, end_bot = int(sh * 0.08), int(sh * 0.92)
    left, right = int(sw * 0.04), int(sw * 0.96)
    end = int(sw * 0.16)
    mask[mid_top:mid_bot, left:right] = 1
    mask[end_top:end_bot, left:left + end] = 1
    mask[end_top:end_bot, right - end:right] = 1
    # ragged outline: displace the coverage with a smooth random field
    field = rng.normal(0, 1, (sh // 6 + 2, sw // 6 + 2)).astype(np.float32)
    field = np.asarray(Image.fromarray(field).resize((sw, sh), Image.BICUBIC))
    shifted = np.zeros_like(mask)
    for y in range(sh):
        for x in range(sw):
            sx = int(round(x + field[y, x] * ROUGH * SUPER * 0.5))
            sy = int(round(y + field[(y + 7) % sh, (x + 11) % sw] * ROUGH * SUPER * 0.5))
            if 0 <= sx < sw and 0 <= sy < sh:
                shifted[y, x] = mask[sy, sx]
    img = Image.fromarray((shifted * 255).astype(np.uint8)).resize((W, H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(0.35))
    alpha = np.asarray(img).astype(np.float32)
    alpha = np.clip(alpha * 1.12, 0, 255)
    alpha = (np.round(alpha / 255 * 15) * 17).astype(np.uint8)   # 4-bit alpha
    out = Image.new("RGBA", (W, H), (255, 255, 255, 0))
    out.putalpha(Image.fromarray(alpha))
    flags = Path(sys.argv[1]) / "flags"
    flags.mkdir(exist_ok=True)
    out.save(flags / "menu-hyphen.png", optimize=True)
    print("menu-hyphen.png", out.size)


if __name__ == "__main__":
    main()
