#!/usr/bin/env python3
"""Send key presses to an X display through XTEST (python-xlib), without xdotool.

  xkeys.py DISPLAY KEY...      e.g.  xkeys.py :7 Return  /  xkeys.py :7 text=Hello  /  xkeys.py :7 sleep=0.5

Meant for a NESTED display (Xephyr :7) that only the game lives in, so the user's own keyboard and focus on the
host display are never touched. As a module: `Keys(display).tap('Return')`, `.type('Abc')`."""
import sys, time
from Xlib import X, XK, display
from Xlib.ext import xtest


class Keys:
    def __init__(self, name=':7', hold=0.035):
        self.d = display.Display(name); self.hold = hold

    def _lookup(self, ch):
        """(keycode, needs_shift) for a character, from the display's own keymap (handles ! ? : etc)."""
        sym = XK.string_to_keysym(ch) if len(ch) > 1 else ord(ch)
        if sym == 0 and len(ch) == 1: sym = ord(ch)
        for code, idx in self.d.keysym_to_keycodes(sym):
            if idx in (0, 1): return code, idx == 1
        raise KeyError(ch)

    def tap(self, name, shift=None):
        c, need = self._lookup(name); shift = need if shift is None else shift
        sh = self.d.keysym_to_keycode(XK.XK_Shift_L)
        if shift: xtest.fake_input(self.d, X.KeyPress, sh)
        xtest.fake_input(self.d, X.KeyPress, c); self.d.sync(); time.sleep(self.hold)
        xtest.fake_input(self.d, X.KeyRelease, c)
        if shift: xtest.fake_input(self.d, X.KeyRelease, sh)
        self.d.sync(); time.sleep(self.hold)

    def type(self, text):
        for ch in text:
            self.tap(ch)


if __name__ == '__main__':
    k = Keys(sys.argv[1])
    for a in sys.argv[2:]:
        if a.startswith('sleep='): time.sleep(float(a[6:]))
        elif a.startswith('text='): k.type(a[5:])
        else: k.tap(a)
