import struct,subprocess,sys,time,re
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
t0=time.time(); seen={}
while time.time()-t0<float(sys.argv[1]):
    try:
        fr=u32(0xA0FDC8)
        for k in range(14):
            t=u32(0xA39600+4*k)
            if not t: continue
            if struct.unpack("<H",rd(t+0x32,2))[0]&0xff00!=0xdc00: continue
            inner=u32(t+0x24); b=rd(inner,0x1c0); L=b[0x98]
            if not L: continue
            s=tuple(m.decode() for m in re.findall(rb"[ -~]{%d,}"%max(3,L),b))
            if seen.get(k)!=(L,s):
                seen[k]=(L,s); print("fr=%d slot=%d len=%d %s"%(fr,k,L,s),flush=True)
    except Exception as e: time.sleep(0.2)
    time.sleep(0.01)
