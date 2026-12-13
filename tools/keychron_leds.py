#!/usr/bin/env python3
"""Lights the tutorial's glowing keys on a real Keychron C3 Pro 8K (ISO), red = glows, white = off.

The port streams the glowing keys of its tutorial laptop on a Unix socket (start it with TOD_LEDS=/path/to/socket, see
src/port/tools/led_sink.h); this script reads that stream and writes the colours of the keys to the keyboard over its Raw HID
interface (Keychron's per-key colour command, 0xA8 0x0A). It never writes the keyboard's saved settings: the colours go to RAM, and the
colours the keyboard had are put back whenever the tutorial stops, the game exits, or this script ends (Ctrl+C), so a replug also restores them.

Needs read/write access to the keyboard's Raw HID node: docs/KEYCHRON-LEDS.md (a udev rule, no sudo for the script). The game works the
same without this script, without the keyboard and without the rule.

Windows: no udev and no extra permissions are needed (the vendor-defined Raw HID interface can be opened by any user), but the game
streams on a loopback TCP port instead of a Unix socket and the keyboard is reached through the `hidapi` package (pip install hidapi):
    python keychron_leds.py 25995        and        set TOD_LEDS=25995 before starting the game.

usage: keychron_leds.py [socket | [HOST:]PORT]   (default: $TOD_LEDS, else /tmp/todi18n-leds.sock; on Windows 127.0.0.1:25995)
"""
import glob
import os
import re
import select
import signal
import socket
import sys
import time

WINDOWS = sys.platform == 'win32'
USB_VID, USB_PID, RAW_HID_USAGE_PAGE = 0x3434, 0x0531, 0xFF60
VID_PID = '0003:00003434:00000531'   # Keychron C3 Pro 8K (USB 3434:0531)
LED_COUNT = 100
PER_KEY_EFFECT = 23   # RGB effect id of the firmware's per-key effect (the last custom one; 24 is the mixed effect, which ignores the colours)
RED, WHITE = (0, 255, 255), (0, 0, 255)   # HSV: the stored value of a key is replaced by the keyboard's global brightness
ON_LEVEL = 90                              # glow level (percent) from which a key counts as lit: the game's pulse runs 75..150

# The game's key table (index = position on a US keyboard) -> LED of the C3 Pro 8K ISO (read from the keyboard: command 0xA8 0x06).
CHAR_INDEX = {c: i for i, c in {0: '0', 1: '1', 2: '2', 3: '3', 4: '4', 5: '5', 6: '6', 7: '7', 8: '8', 9: '9', 10: 'a', 11: 'b', 12: '`',
                                13: '\\', 14: 'c', 15: ',', 16: 'd', 17: 'e', 18: '=', 19: 'f', 20: 'g', 21: 'h', 22: '-', 23: 'i',
                                24: 'j', 25: 'k', 26: '[', 27: ']', 28: 'l', 29: 'm', 30: 'n', 31: 'o', 32: 'p', 33: '.', 34: 'q',
                                35: 'r', 36: 's', 37: '/', 38: 't', 39: 'u', 40: 'v', 41: 'w', 42: 'x', 43: 'y', 44: 'z', 45: ';',
                                46: "'"}.items()}
POSITIONS = {'`': 16, '-': 27, '=': 28, '[': 44, ']': 45, ';': 60, "'": 61, ',': 72, '.': 73, '/': 74, '\\': 62}
for n, c in enumerate('1234567890'):
    POSITIONS[c] = 17 + n
for c, led in zip('qwertyuiop', range(34, 44)): POSITIONS[c] = led
for c, led in zip('asdfghjkl', range(51, 60)): POSITIONS[c] = led
for c, led in zip('zxcvbnm', range(65, 72)): POSITIONS[c] = led
LED = {CHAR_INDEX[c]: led for c, led in POSITIONS.items()}
LED.update({50: 46, 51: 63, 52: 75, 53: 64})   # Enter (the tall ISO key's upper part), left Shift, right Shift, the ISO key
# Indices 47..49 are keys of the game's table that are not identified yet: they light nothing.


def find_node():
    for d in sorted(glob.glob('/sys/class/hidraw/hidraw*')):
        try:
            if 'HID_ID=' + VID_PID in open(d + '/device/uevent').read():
                if open(os.path.realpath(d + '/device') + '/../bInterfaceNumber').read().strip() == '01':
                    return '/dev/' + os.path.basename(d)
        except OSError:
            pass
    return None


class Keyboard:
    def __init__(self):
        self.dev = None
        if WINDOWS:
            try:
                import hid
            except ImportError:
                sys.exit('keychron_leds: needs the hidapi package on Windows: pip install hidapi')
            info = [d for d in hid.enumerate(USB_VID, USB_PID) if d.get('usage_page') == RAW_HID_USAGE_PAGE]
            if not info:
                sys.exit('keychron_leds: no Keychron C3 Pro 8K (USB 3434:0531) found. Plugged in? Only that model is supported.')
            self.dev = hid.device()
            try:
                self.dev.open_path(info[0]['path'])
            except OSError as e:
                sys.exit(f'keychron_leds: cannot open the keyboard\'s Raw HID interface: {e}')
            self.base = self.read_all()
            self.shown = list(self.base)
            self.effect_base = self.effect = self.get_effect()
            return
        node = find_node()
        if not node:
            sys.exit('keychron_leds: no Keychron C3 Pro 8K (USB 3434:0531) found. Plugged in? Only that model is supported.')
        try:
            self.fd = os.open(node, os.O_RDWR)
        except PermissionError:
            sys.exit(f'keychron_leds: no permission for {node}: install the udev rule from docs/KEYCHRON-LEDS.md, then replug the keyboard.')
        self.base = self.read_all()
        self.shown = list(self.base)
        self.effect_base = self.effect = self.get_effect()

    def q(self, *b):
        if self.dev:   # hidapi: report id 0 first, 32 payload bytes
            self.dev.write(b'\0' + bytes(b).ljust(32, b'\0'))
            r = self.dev.read(32, 1000)
            return bytes(r) if r else None
        os.write(self.fd, bytes(b).ljust(32, b'\0'))
        r, _, _ = select.select([self.fd], [], [], 1)
        return os.read(self.fd, 32) if r else None

    def get_effect(self):
        r = self.q(0x08, 3, 2)   # VIA get value: RGB matrix channel, effect
        return r[3] if r and r[0] == 0x08 else None

    def use_effect(self, per_key):
        """The colours only show in the per-key effect: switch to it while keys glow and back to the keyboard's own effect after (RAM only)."""
        want = PER_KEY_EFFECT if per_key else self.effect_base
        if want is not None and want != self.effect:
            self.q(0x07, 3, 2, want)   # VIA set value, not saved: a replug brings the keyboard's own effect back anyway
            self.effect = want

    def read_all(self):
        cols = []
        for s in range(0, LED_COUNT, 9):
            n = min(9, LED_COUNT - s)
            r = self.q(0xA8, 0x09, s, n)
            if not r or r[0] != 0xA8:
                sys.exit('keychron_leds: the keyboard does not answer the Keychron per-key colour command (other firmware?).')
            cols += [tuple(r[3 + i * 3:6 + i * 3]) for i in range(n)]
        return cols

    def show(self, state):
        """Send only the 9-LED chunks that differ from what the keyboard shows."""
        for s in range(0, LED_COUNT, 9):
            chunk = state[s:s + 9]
            if chunk != self.shown[s:s + 9]:
                r = self.q(0xA8, 0x0A, s, len(chunk), *[x for c in chunk for x in c])
                if not r or r[2] != 0:
                    print('keychron_leds: the keyboard refused a write', file=sys.stderr)
                self.shown[s:s + 9] = chunk

    def restore(self):
        self.show(self.base)
        self.use_effect(False)


def lit_state(line):
    """'K 12:105 50:75' -> colours of all LEDs; '-' / unknown -> None (tutorial keyboard not running)."""
    if not line.startswith('K'):
        return None
    state = [WHITE] * LED_COUNT
    for item in line.split()[1:]:
        index, _, level = item.partition(':')
        led = LED.get(int(index))
        if led is not None and int(level or 0) >= ON_LEVEL:
            state[led] = RED
    return state


def main():
    sys.stdout.reconfigure(line_buffering=True)   # the lines show up at once when output goes to a file
    path = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('TOD_LEDS', '25995' if WINDOWS else '/tmp/todi18n-leds.sock')
    tcp = re.fullmatch(r'(?:(127\.\d+\.\d+\.\d+):)?(\d{1,5})', path) if WINDOWS else None   # loopback only, like the game
    if WINDOWS and not tcp:
        sys.exit('keychron_leds: on Windows the game streams on a loopback TCP port: give PORT or 127.0.0.1:PORT.')
    kb = Keyboard()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    print(f'keychron_leds: keyboard ready, waiting for the game on {path} (start it with TOD_LEDS={path})')
    try:
        while True:
            s = socket.socket(socket.AF_INET if tcp else socket.AF_UNIX, socket.SOCK_STREAM)
            try:
                s.connect((tcp.group(1) or '127.0.0.1', int(tcp.group(2))) if tcp else path)
            except OSError:
                s.close()
                time.sleep(1)
                continue
            print('keychron_leds: connected to the game')
            buf = b''
            while True:
                try:
                    data = s.recv(4096)
                except ConnectionError:   # Windows reports a closed game as a reset, not as an empty read
                    data = b''
                if not data:
                    break
                buf += data
                *lines, buf = buf.split(b'\n')
                if lines:   # only the newest state matters
                    state = lit_state(lines[-1].decode('ascii', 'replace'))
                    if state is not None:
                        kb.use_effect(True)
                    kb.show(state if state is not None else kb.base)
                    if state is None:
                        kb.use_effect(False)
            s.close()
            kb.restore()
            print('keychron_leds: the game closed the connection')
    finally:
        kb.restore()


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        pass
