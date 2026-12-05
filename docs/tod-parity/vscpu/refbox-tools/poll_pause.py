# s103: episodes of [0xA377C8] (1 = the brain resets its WAIT counter every frame) during a chapter, with word presence and scene context.
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def i32(a): return struct.unpack("<i",rd(a,4))[0]
def words():
    n=0
    for k in range(14):
        t=u32(0xA39600+4*k)
        if not t: continue
        try:
            if struct.unpack("<H",rd(t+0x32,2))[0]&0xff00!=0xdc00: continue
            if rd(u32(t+0x24)+0x98,1)[0]: n+=1
        except Exception: pass
    return n
secs=float(sys.argv[1]); t0=time.time(); last=None
cur=None; start=None; wframes=0; frames=0
tot={0:0,1:0,2:0}; totw={0:0,1:0,2:0}
while time.time()-t0<secs:
    try:
        fr=i32(0xA0FDC8)
        if fr==last: time.sleep(0.001); continue
        last=fr
        pz=i32(0xA377C8); n=words(); kind=struct.unpack("<H",rd(0xA0FBF4,2))[0]
    except Exception: time.sleep(0.2); continue
    k=pz if pz in tot else 0
    tot[k]+=1; totw[k]+= (1 if n else 0)
    if pz!=cur:
        if cur is not None: print("pz=%s lasted %d frames (word frames %d) until fr=%d kind=%d"%(cur,frames,wframes,fr,kind),flush=True)
        cur=pz; frames=0; wframes=0
    frames+=1; wframes+= (1 if n else 0)
print("SUMMARY frames by pz",tot,"frames with a word by pz",totw)
