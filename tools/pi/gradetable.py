"""Intro page grade table -> ({'A': ('OVER', 35.0, 'TIMES'), ...}, passing_letter). Passing = lowest row above the red 'Passing criteria' line
(no line, e.g. the Final Exam: any clear = D). Rows come from the local OCR (ocrlib) boxes, the red line from its pixels."""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ocrlib
BOX = (130, 285, 530, 420); ROWY = [22, 44.5, 67, 89.5, 111]   # row centres inside BOX
def parse_table(im):
    c = im.convert('RGB').crop(BOX)
    red = [y for y in range(c.height) if sum(1 for x in range(c.width) if (lambda p: p[0] > 170 and p[1] < 90 and p[2] < 90)(c.getpixel((x, y)))) > 120]
    ry = sum(red) / len(red) if red else None
    table = {}
    for l in ocrlib.lines(im):
        x, y, w, h, txt = l
        yc = y + h / 2 - BOX[1]
        if not (BOX[0] + 100 <= x <= BOX[0] + 330 and -5 <= yc <= 125): continue
        k = min(range(5), key=lambda i: abs(ROWY[i] - yc))
        if abs(ROWY[k] - yc) > 9: continue
        table.setdefault('ABCDE'[k], []).append((x, txt))
    out = {}
    for L, ws in table.items():
        txt = ' '.join(t for x, t in sorted(ws)).replace('0VER', 'OVER')
        m = re.search(r'(OVER|UNDER)\W{0,4}([O\d]+(?:\.[O\d]+)?)\s*([A-Z]*)', txt)   # the OCR reads 0 as O ('O.3', '4O') and sticks 'criteria' on
        if m: out[L] = (m.group(1), float(m.group(2).replace('O', '0')), re.split(r'Z?CRITERIA', m.group(3))[0])
    passing = 'D' if ry is None else ([l for l, y in zip('ABCDE', ROWY) if y < ry] or [None])[-1]
    return out, passing
if __name__ == '__main__':
    from PIL import Image
    for i in range(1, 14): print(i, parse_table(Image.open('/tmp/intro%d.png' % i)))
