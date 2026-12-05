# s105: like poll_s104 plus slot flag 0x20 of BOTH slots (0x836BCC/0x836BD0), continue counter 0xA378C6, per-slot lives, 0xA39E28/0xA39E40/0xA39E4C, 0xA39BC0.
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
    f0=1 if i32(0x836BCC)&0x20 else 0; f1=1 if i32(0x836BD0)&0x20 else 0
    cur=(st,sub,w,cpu,f0,f1)
    if cur!=prev:
        if st==2 and g0 is None: g0=fr
        print("fr=%d t=%s state=%d sub=%d word=%d cpulock=%d f20=%d/%d gt=%d cont=%d lives=%d/%d e28=%d e40=%#x e4c=%d bc0=%d flags=%#x/%#x"%(fr,(fr-g0) if g0 is not None else '-',st,sub,w,cpu,f0,f1,i32(0xA39BD8),struct.unpack("<H",rd(0xA378C6,2))[0],struct.unpack("<H",rd(0xA12746,2))[0],struct.unpack("<H",rd(0xA12746+0x208,2))[0],i32(0xA39E28),u32(0xA39E40),i32(0xA39E4C),struct.unpack("<H",rd(0xA39BC0,2))[0],u32(0x836BCC),u32(0x836BD0)),flush=True)
        prev=cur; ev+=1
    time.sleep(0.001)
print("DONE events",ev)
