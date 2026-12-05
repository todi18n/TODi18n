# s104: log every transition of the scene state [0xA377C8]/[0xA377D0], word presence and CPU lock, with the frame counter.
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n):
    f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def i32(a): return struct.unpack("<i",rd(a,4))[0]
def running():
    n=0
    for k in range(14):
        t=u32(0xA39600+4*k)
        if not t: continue
        try:
            if struct.unpack("<H",rd(t+0x32,2))[0]&0xff00!=0xdc00: continue
            if rd(u32(t+0x24)+0x98,1)[0]: n+=1
        except Exception: pass
    return n
secs=float(sys.argv[1]); t0=time.time(); prev=None; g0=None; ev=0
while time.time()-t0<secs:
    try:
        fr=i32(0xA0FDC8); st=i32(0xA377C8); sub=i32(0xA377D0); w=1 if running() else 0; cpu=1 if i32(0x836040)!=-1 else 0
    except Exception: time.sleep(0.2); continue
    cur=(st,sub,w,cpu)
    if cur!=prev:
        if st==2 and g0 is None: g0=fr
        print("fr=%d t=%s state=%d sub=%d word=%d cpulock=%d gt=%d"%(fr,(fr-g0) if g0 is not None else '-',st,sub,w,cpu,i32(0xA39BD8)),flush=True)
        prev=cur; ev+=1
    time.sleep(0.001)
print("DONE events",ev)
