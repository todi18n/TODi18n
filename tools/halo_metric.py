#!/usr/bin/env python3
"""Regression metric for the specks that bled-in neighbour glyphs drew around Configuration Mode text (s49). Counts "speck" pixels in a
region of a screenshot: bright pixels (luminance over THRESH) with at most one bright 8-neighbour (a stroke of text always has more), i.e.
1-2 px dots and ticks beside the letters. Usage: halo_metric.py SHOT.png [x0 y0 x1 y1 [THRESH]]  (default: the speech bubble of the 640x480
Configuration Mode screens, 192 305 622 412, threshold 75). Prints the count; exit status 0. Run with python3 -I."""
import sys
from PIL import Image
def specks(path, box=(192, 305, 622, 412), thresh=75):
    im = Image.open(path).convert("RGB")
    w, h = im.size
    sx, sy = w / 640.0, h / 480.0
    x0, y0, x1, y1 = [int(v * s) for v, s in zip(box, (sx, sy, sx, sy))]
    px = im.load()
    lum = lambda x, y: 0.3 * px[x, y][0] + 0.59 * px[x, y][1] + 0.11 * px[x, y][2]
    bright = {(x, y) for y in range(y0, y1) for x in range(x0, x1) if lum(x, y) > thresh}
    n = 0
    for (x, y) in bright:
        if sum((x + dx, y + dy) in bright for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy) <= 1: n += 1
    return n, len(bright)
if __name__ == "__main__":
    a = sys.argv[1:]
    box = tuple(int(v) for v in a[1:5]) if len(a) >= 5 else (192, 305, 622, 412)
    n, total = specks(a[0], box, int(a[5]) if len(a) > 5 else 75)
    print(f"{a[0]}: {n} speck pixels ({total} bright pixels in the region)")
