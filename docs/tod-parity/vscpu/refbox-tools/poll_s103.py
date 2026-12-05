# s103: count LOCK raises (flag word 0x836BD0 bit 4) vs real locks (slot-1 target 0x836040 -1 -> >=0).
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def u32(a): f.seek(a); return struct.unpack("<I",f.read(4))[0]
def i32(a): f.seek(a); return struct.unpack("<i",f.read(4))[0]
def dump():
    for k in range(14):
        t=u32(0xA39600+4*k)
        if not t: continue
        try:
            if (struct.unpack("<H",(f.seek(t+0x32),f.read(2))[1])[0]&0xff00)!=0xdc00: continue
            f.seek(t+0x24); inner=struct.unpack("<I",f.read(4))[0]
            f.seek(inner+0x98); ln=f.read(1)[0]
            f.seek(inner+0x20); own=struct.unpack("<I",f.read(4))[0]
            f.seek(inner+0x4c); fl4c=struct.unpack("<I",f.read(4))[0]
            f.seek(own+0x194); of=struct.unpack("<I",f.read(4))[0]
            f.seek(own+0x34); st=struct.unpack("<I",f.read(4))[0]
            f.seek(own+0x11c); hp=struct.unpack("<H",f.read(2))[0]
            print("   task%d len=%d own194=%08x own34=%08x hp=%d p4c=%08x"%(k,ln,of,st,hp,fl4c),flush=True)
        except Exception as e: print("   task%d err %s"%(k,e))
secs=float(sys.argv[1]); t0=time.time()
raises=0; locks=0; lastfr=None; prevflag=0; prevtgt=-1; fails=0; pend=None
while time.time()-t0<secs:
    try:
        fr=i32(0xA0FDC8); fl=u32(0x836BD0); tgt=i32(0x836040); pause=u32(0xA377C8)
    except Exception: time.sleep(0.2); continue
    if fl&4 and not prevflag&4:
        raises+=1; pend=fr
        print("RAISE fr=%d tgt=%d pause=%d"%(fr,tgt,pause),flush=True)
        dump()
    if tgt!=-1 and prevtgt==-1:
        locks+=1; print("LOCK fr=%d tgt=%d"%(fr,tgt),flush=True); dump()
    if pend is not None and fr>pend+1:
        if tgt==-1 and prevtgt==-1: fails+=1; print("FAILED raise at fr=%d"%pend,flush=True)
        pend=None
    prevflag=fl; prevtgt=tgt
    time.sleep(0.001)
print("SUMMARY raises=%d locks=%d failed=%d"%(raises,locks,fails))
