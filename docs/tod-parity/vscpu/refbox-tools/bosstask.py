# find original boss task by update-fn pointer 0x48A0A0 at +0, log pos/sub every frame change
import struct,re,sys,time,subprocess
secs=float(sys.argv[1]); tag=sys.argv[2] if len(sys.argv)>2 else "s97-orig/prefix"
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if tag.encode() in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def s16(a): return struct.unpack("<h",rd(a,2))[0]
def fl(a): return struct.unpack("<f",rd(a,4))[0]
def find():
    out=[]
    for l in open(f"/proc/{pid}/maps"):
        m=re.match(r"([0-9a-f]+)-([0-9a-f]+) rw",l)
        if not m: continue
        a,b=int(m.group(1),16),int(m.group(2),16)
        if a>=0x80000000 or b-a>0x20000000: continue
        try: buf=rd(a,b-a)
        except Exception: continue
        for i in range(0,len(buf)-0x1400,4):
            if struct.unpack_from("<I",buf,i)[0]==0x48A0A0:
                out.append(a+i)
    return out
t0=time.time(); tasks=[]; last=None; lastscan=0
while time.time()-t0<secs:
    try:
        fr=u32(0xA0FDC8)
        if fr==last: time.sleep(0.002); continue
        last=fr
        if not tasks and time.time()-lastscan>2:
            lastscan=time.time(); tasks=find()
            if tasks: print("tasks",[hex(t) for t in tasks],flush=True)
        sc=u32(0xA0FBF4)&0xffff; lv=(s16(0xA12746),s16(0xA12746+0x208)); score=u32(0xA12740+0x148+0x208)
        lst=struct.unpack("<14I",rd(0xA39600,56)); n=sum(1 for x in lst if x)
        line="%d sc=%d lives=%d,%d cpuscore=%d n=%d"%(fr,sc,lv[0],lv[1],score,n)
        for t in list(tasks):
            if u32(t)!=0x48A0A0: tasks.remove(t); print("lost",hex(t),flush=True); continue
            line+=" | %x x=%.1f z=%.1f sub=%d ph=%d st=%d"%(t,fl(t+0x40),fl(t+0x48),s16(t+0x1316),u32(t+0x1324),u32(t+0x1354))
        print(line,flush=True)
    except Exception as e:
        print("err",e,flush=True); time.sleep(.3)
