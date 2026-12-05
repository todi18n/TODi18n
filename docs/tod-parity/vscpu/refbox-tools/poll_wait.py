# s103: where does the CPU brain's WAIT time go? Per distinct game frame, while the CPU slot has no target:
#   classify: no word (gameRunning false), pause==1, flag0x20, counting (WAIT counter obj+0x132C advancing); count LOCK raises.
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def i32(a): return struct.unpack("<i",rd(a,4))[0]
def find_obj():
    for line in open(f"/proc/{pid}/maps"):
        a,perm=line.split()[0],line.split()[1]
        if "rw" not in perm: continue
        lo,hi=[int(x,16) for x in a.split("-")]
        if lo>0xFFFFFFFF or hi-lo>0x10000000: continue
        try: f.seek(lo); buf=f.read(hi-lo)
        except Exception: continue
        i=0
        while True:
            i=buf.find(struct.pack("<I",0x4A5E40),i)
            if i<0: break
            if i%4==0 and i+0x1380<len(buf):
                cpu=struct.unpack_from("<I",buf,i+0x135C)[0]; unl=struct.unpack_from("<I",buf,i+0x1370)[0]; opp=struct.unpack_from("<I",buf,i+0x1354)[0]
                if cpu==1 and 1<=unl<=5 and opp<5: return lo+i
            i+=4
    return None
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
obj=find_obj(); print("obj=%s"%(hex(obj) if obj else None),flush=True)
secs=float(sys.argv[1]); t0=time.time(); last=None
cnt={"nolock_noword":0,"nolock_pause":0,"nolock_f20":0,"nolock_count":0,"locked":0}
raises=0; prevflag=0; maxc=0; resets={}
prevc=0
while time.time()-t0<secs:
    try:
        fr=i32(0xA0FDC8)
        if fr==last: time.sleep(0.001); continue
        last=fr
        tgt=i32(0x836040); pz=i32(0xA377C8); fl=u32(0x836BD0); n=words(); c=u32(obj+0x132C)
    except Exception: time.sleep(0.2); continue
    if fl&4 and not prevflag&4: raises+=1
    prevflag=fl
    if pz!=2: continue            # only the playing phase
    if tgt!=-1: cnt["locked"]+=1
    elif fl&0x20: cnt["nolock_f20"]+=1
    elif n==0: cnt["nolock_noword"]+=1
    else:
        cnt["nolock_count"]+=1
        if c==0 and prevc>0 and not fl&4: resets["reset_while_counting"]=resets.get("reset_while_counting",0)+1
    prevc=c
print("SUMMARY",cnt,"raises",raises,resets)
