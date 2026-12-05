# set PREFIX_TAG to the tail of your private WINEPREFIX path (here: kf-orig)
# Boss-mode Judgment: per game frame, mount (task fn 0x48A0A0) + rider + prompt state; prints one line when anything changed.
import struct, re, sys, time, subprocess
secs = float(sys.argv[1]); tag = "PREFIX_TAG/prefix"
pid = None
for p in subprocess.check_output(["pgrep", "-x", "Todus.exe"]).split():
    if tag.encode() in open(f"/proc/{int(p)}/environ", "rb").read(): pid = int(p)
f = open(f"/proc/{pid}/mem", "rb", 0)
def rd(a, n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I", rd(a, 4))[0]
def u8(a): return rd(a, 1)[0]
def s16(a): return struct.unpack("<h", rd(a, 2))[0]
def find():
    out = []
    for l in open(f"/proc/{pid}/maps"):
        m = re.match(r"([0-9a-f]+)-([0-9a-f]+) rw", l)
        if not m: continue
        a, b = int(m.group(1), 16), int(m.group(2), 16)
        if a >= 0x80000000 or b - a > 0x20000000: continue
        try: buf = rd(a, b - a)
        except Exception: continue
        for i in range(0, len(buf) - 0x1400, 4):
            if struct.unpack_from("<I", buf, i)[0] == 0x48A0A0: out.append(a + i)
    return out
def gate(o):
    t = u32(o + 0x194); f34 = u32(o + 0x34); hp = s16(o + 0x11c)
    return int((((t & 0x400000) == 0 and (t & 0x8000) == 0 and u32(0xA377C8) != 1 and hp != 0 and (f34 & 0x8100) == 0
                 and (t & 0x400) == 0 and (f34 & 1) != 0) or (t & 0x200) != 0))
def actor(o):
    return "hp=%d f34=%x t194=%x sub=%d mot=%d tick=%d" % (s16(o + 0x11c), u32(o + 0x34), u32(o + 0x194), s16(o + 0x1316), u32(o + 0x1b8), u32(o + 0x1a0))
t0 = time.time(); tasks = []; last = None; lastscan = 0; prev = None
while time.time() - t0 < secs:
    try:
        fr = u32(0xA0FDC8)
        if fr == last: time.sleep(0.001); continue
        last = fr
        if not tasks and time.time() - lastscan > 2:
            lastscan = time.time(); tasks = find()
            if tasks: print("tasks", [hex(t) for t in tasks], flush=True)
        lv = s16(0xA12746); hitf = u8(0xA127B0)
        parts = []
        for t in list(tasks):
            if u32(t) != 0x48A0A0: tasks.remove(t); print("lost", hex(t), flush=True); continue
            r = u32(t + 0x1398)
            parts.append("M %x %s sav=%d" % (t, actor(t), u32(t + 0x1354)))
            if r > 0x400000 and r < 0x80000000: parts.append("R %x %s hits=%d" % (r, actor(r), u32(r + 0x1364)))
        pr = []
        for tk in struct.unpack("<14I", rd(0xA39600, 56)):
            if not tk: continue
            ob = u32(tk + 0x24)
            if not ob: continue
            ln = u8(ob + 0x98)
            if ln == 0: continue
            ow = u32(ob + 0x20)
            pr.append("P owner=%x len=%d gate=%d" % (ow, ln, gate(ow)))
        line = "lives=%d hitf=%d | %s | %s" % (lv, hitf, " | ".join(parts), " ; ".join(pr))
        if line != prev: print("%d %s" % (fr, line), flush=True); prev = line
    except Exception as e:
        print("err", e, flush=True); time.sleep(.2)
