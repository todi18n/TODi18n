"""Wait (max 90 s) for the blue-titled 'Attention' dialog on display argv[1] and click its Yes button (XTEST)."""
import subprocess, sys, time
from Xlib import display, X
from Xlib.ext import xtest
disp = sys.argv[1]
def dialog_up():
    # the dialog's blue title bar (about #3399ff) at x 350..670, y 335..350
    p = subprocess.run(['import', '-display', disp, '-window', 'root', '-crop', '300x10+360+338', '+repage', '-depth', '8', 'rgb:-'],
                       capture_output=True).stdout
    n = sum(1 for i in range(0, len(p) - 2, 3) if p[i] < 90 and 120 < p[i + 1] < 180 and p[i + 2] > 230)
    return n > 1500
t = time.time()
while time.time() - t < 90 and not dialog_up(): time.sleep(0.5)
if not dialog_up(): print('dialog never appeared'); sys.exit(1)
time.sleep(0.5)
d = display.Display(disp)
xtest.fake_input(d, X.MotionNotify, x=478, y=417, root=d.screen().root, detail=False); d.sync(); time.sleep(0.2)
xtest.fake_input(d, X.ButtonPress, 1); d.sync(); time.sleep(0.1); xtest.fake_input(d, X.ButtonRelease, 1); d.sync()
print('dialog dismissed after %.1f s' % (time.time() - t))
