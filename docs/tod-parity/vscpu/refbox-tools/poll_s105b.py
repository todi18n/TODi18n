# s105b: per-prompt owner flags ([[task+0x20]+0x194], bit 0x800000 gates 0x4B32D0's lock) next to word stretches and the CPU lock.
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n):
    f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def i32(a): return struct.unpack("<i",rd(a,4))[0]
def prompts():
    out=[]
    for k in range(14):
        t=u32(0xA39600+4*k)
        if not t: continue
        try:
            if struct.unpack("<H",rd(t+0x32,2))[0]&0xff00!=0xdc00: continue
            d=u32(t+0x24)
            if not rd(d+0x98,1)[0]: continue
            out.append("%d:%08x"%(k,u32(u32(d+0x20)+0x194)))
        except Exception: pass
    return out
secs=float(sys.argv[1]); t0=time.time(); prev=None
while time.time()-t0<secs:
    try:
        fr=i32(0xA0FDC8); st=i32(0xA377C8); h=i32(0x83603C); c=i32(0x836040); pl=prompts()
    except Exception: time.sleep(0.2); continue
    cur=(st,h,c,tuple(pl))
    if cur!=prev:
        print("fr=%d state=%d human=%d cpu=%d prompts=%s"%(fr,st,h,c," ".join(pl)),flush=True); prev=cur
    time.sleep(0.001)
print("DONE")
