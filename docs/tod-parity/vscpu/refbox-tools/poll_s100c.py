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
            inner=u32(t+0x24)
            if rd(inner+0x98,1)[0]: n+=1
        except Exception: pass
    return n
secs=float(sys.argv[1]); t0=time.time(); start=None; last_fr=None; cpu_prev=-1
stretches=[]; locks=[]; lastn=0; pz=0; nsamp=0; f20=0; info=None
while time.time()-t0<secs:
    try:
        fr=i32(0xA0FDC8); n=running(); cpu=i32(0x836040); hum=i32(0x83603C)
    except Exception: time.sleep(0.2); continue
    if n>0 and start is None: start=fr; pz=0; nsamp=0; f20=0
    if start is not None:
        nsamp+=1
        if i32(0xA377C8)==1: pz+=1
        if i32(0x836BD0)&0x20: f20+=1
        info=(struct.unpack("<H",rd(0xA0EF88,2))[0], struct.unpack("<H",rd(0xA0FBF4,2))[0], u32(0xA12728), u32(0x879C08), i32(0xA3CAE0), i32(0xA39BD8), i32(0xA39E28))
    if n==0 and start is not None:
        stretches.append(fr-start); print("stretch %d frames fr=%d samples=%d pause=%d flag20=%d mode/kind/A12728/879C08/type/gt/sub=%s"%(fr-start,start,nsamp,pz,f20,info),flush=True); start=None
    if cpu!=-1 and cpu_prev==-1:
        locks.append(fr); print("CPULOCK fr=%d human=%d after stretch of %d frames"%(fr,hum,(fr-start) if start is not None else -1),flush=True)
    cpu_prev=cpu
    time.sleep(0.001)
st=sorted(stretches)
print("SUMMARY stretches=%d locks=%d"%(len(st),len(locks)), "median",st[len(st)//2] if st else None,"max",st[-1] if st else None, "ge50",sum(1 for s in st if s>=50))
