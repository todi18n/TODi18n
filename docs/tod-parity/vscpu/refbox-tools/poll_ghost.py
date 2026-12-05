# s103: lifetime of "ghost" words: prompt object (task+0x24) with len [+0x98] > 0 whose owner's int16 [+0x11C] < 0.
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def i32(a): return struct.unpack("<i",rd(a,4))[0]
secs=float(sys.argv[1]); t0=time.time()
st={}   # inner -> dict(first fr, last info)
life=[]; word_life={}
while time.time()-t0<secs:
    try: fr=i32(0xA0FDC8)
    except Exception: time.sleep(0.2); continue
    seen=set()
    for k in range(14):
        try:
            t=u32(0xA39600+4*k)
            if not t or struct.unpack("<H",rd(t+0x32,2))[0]&0xff00!=0xdc00: continue
            inner=u32(t+0x24); ln=rd(inner+0x98,1)[0]
            if ln==0: continue
            own=u32(inner+0x20); hp=struct.unpack("<h",rd(own+0x11c,2))[0]
            s34=u32(own+0x34); s194=u32(own+0x194)
        except Exception: continue
        seen.add(inner)
        w=word_life.setdefault(inner,{"first":fr,"ghost":None,"own":own})
        if hp<0 and w["ghost"] is None:
            w["ghost"]=fr; print("GHOSTSTART task%d fr=%d word_age=%d own34=%08x own194=%08x hp=%d len=%d"%(k,fr,fr-w["first"],s34,s194,hp,ln),flush=True)
        w["last34"]=s34; w["last194"]=s194; w["lastfr"]=fr
    for inner in list(word_life):
        if inner not in seen:
            w=word_life.pop(inner)
            if w["ghost"] is not None:
                print("GHOSTEND fr=%d lived=%d frames, last own34=%08x own194=%08x"%(fr,fr-w["ghost"],w["last34"],w["last194"]),flush=True)
            else:
                print("normal end fr=%d word_age=%d"%(fr,fr-w["first"]),flush=True)
    time.sleep(0.001)
print("DONE")
