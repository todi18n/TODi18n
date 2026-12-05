"""Local OCR for the drill driver: rapidocr-onnxruntime (pip, bundled models, no root). Run the drivers with a python that has it
(python -m venv V; V/bin/pip install rapidocr-onnxruntime pillow numpy). Models load once per process."""
import os, re
_engine = None
def lines(im):
    """[(x, y, w, h, TEXT)] of every text box on a PIL image, UPPERCASE, reading order. Spaces inside a box are unreliable ('SPEEDDRILL2')."""
    global _engine
    if _engine is None:
        from rapidocr_onnxruntime import RapidOCR
        import rapidocr_onnxruntime.utils as _u   # onnxruntime uses every core by default: starves the game being driven (Speed 2 then ends on a low rank)
        _make = _u.SessionOptions
        def _limited():
            o = _make(); o.intra_op_num_threads = int(os.environ.get('OCR_THREADS', 2)); o.inter_op_num_threads = 1; return o
        _u.SessionOptions = _limited
        _engine = RapidOCR()
    import numpy as np
    r, _ = _engine(np.array(im.convert('RGB'))[:, :, ::-1])
    out = []
    for b, txt, conf in (r or []):
        xs, ys = [p[0] for p in b], [p[1] for p in b]
        out.append((int(min(xs)), int(min(ys)), int(max(xs) - min(xs)), int(max(ys) - min(ys)), txt.upper()))
    out.sort(key=lambda l: (l[1] // 12, l[0]))
    return out
def text(im):
    """All text of the image, no spaces: 'DRILLRESULT', 'ENTERKEY:START', ... - phrase checks must use this form."""
    return ''.join(l[4] for l in lines(im)).replace(' ', '')
def region(ls, x0, y0, x1, y1):
    """Boxes whose top-left lies in the rectangle, left to right."""
    return sorted([l for l in ls if x0 <= l[0] <= x1 and y0 <= l[1] <= y1], key=lambda l: l[0])
TIMER = re.compile(r'(\d+)\s*M[\s,.]*(\d{2})\s*S[\s,.]*(\d{2})')
def timer(ls):
    """Drill timer '00m27s.56' (top centre) in whole seconds, or None."""
    for l in region(ls, 150, 0, 500, 100):
        m = TIMER.search(l[4])
        if m and int(m.group(2)) < 60: return int(m.group(1)) * 60 + int(m.group(2))
    return None
def counter(ls):
    """Drill counter (the number that counts what you destroyed: '009', '390 x barrel') from the top, ignoring the timer line and the
    'Rest 005' lives/remaining line (that one only matters for countdown drills), or None. Topmost line wins."""
    for l in sorted(ocrlib_region(ls), key=lambda l: (l[1], l[0])):
        if TIMER.search(l[4]) or re.search(r'\d+M\d', l[4]) or 'REST' in l[4]: continue
        m = re.search(r'(\d{2,3})', l[4])
        if m: return int(m.group(1))
    return None
def ocrlib_region(ls): return region(ls, 150, 0, 500, 125)
