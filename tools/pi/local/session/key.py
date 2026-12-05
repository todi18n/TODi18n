"""key.py DISPLAY KEYSYM... : XTEST key presses (0.25 s hold; the original polls key state). Run with $PY -I."""
import sys, time
from Xlib import X, XK, display
from Xlib.ext import xtest
d = display.Display(sys.argv[1])
for n in sys.argv[2:]:
    c = d.keysym_to_keycode(XK.string_to_keysym(n))
    xtest.fake_input(d, X.KeyPress, c); d.sync(); time.sleep(.25)
    xtest.fake_input(d, X.KeyRelease, c); d.sync(); time.sleep(.6)
