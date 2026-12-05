import sys
from Xlib import X, display
d=display.Display(sys.argv[1]); root=d.screen().root
def walk(w,depth=0):
    for c in w.query_tree().children:
        try: g=c.get_geometry()
        except Exception: continue
        if g.width>=600 and g.height>=400: return c
        r=walk(c,depth+1)
        if r: return r
win=walk(root)
print('window',win)
win.set_input_focus(X.RevertToParent, X.CurrentTime); d.sync()
