#!/usr/bin/env python3
"""Samples the original TOD's instructor from process memory (needs ptrace_scope 0): prints a line whenever the instructor's motion id changes.
usage: sampler.py PID OUTFILE   (stop with Ctrl-C / SIGTERM)
Memory: 0xA0F920 = current lesson controller task; +0x1B8 = motion id, +0x1A0 = anim frame, +0x132C = menu/lecture counter,
0xA379F0 = lesson type, 0x878A2C = sound channel table (17 dwords per channel; 0xF / 0x10 = voice channels)."""
import sys, struct, time, signal
pid, out = int(sys.argv[1]), sys.argv[2]
f = open(f'/proc/{pid}/mem', 'rb', buffering=0)
def u32(a):
    f.seek(a); b = f.read(4); return struct.unpack('<I', b)[0] if len(b) == 4 else 0
run = True
def stop(*_): 
    global run; run = False
signal.signal(signal.SIGTERM, stop)
o = open(out, 'a', buffering=1)
last = {}; t0 = time.time()
while run:
    try:
        t = u32(0xA0F920)
        if t > 0x10000:
            m, fr, age, typ = u32(t + 0x1B8), u32(t + 0x1A0), u32(t + 0x132C), u32(0xA379F0) & 0xFF
            if last.get(t) != m:
                o.write(f'{time.time()-t0:.2f} task {t:x} motion {m:x} ({m}) animframe {fr} counter {age} type {typ} voicech {u32(u32(0x878a2c)+0xf*17*4) if u32(0x878a20) else 0:x}\n'); last[t] = m
    except Exception as e:
        o.write(f'err {e}\n'); time.sleep(1)
    time.sleep(0.008)
