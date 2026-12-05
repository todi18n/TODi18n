import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def i(a): return struct.unpack("<i",rd(a,4))[0]
secs=float(sys.argv[1]); t0=time.time(); last=None
same=0; samples=0; changes=0; steals=0
while time.time()-t0<secs:
    try:
        st=i(0xA39BD8); t=(i(0x83603C), i(0x836040))
        fr=i(0xA0FDC8)
    except Exception as e:
        time.sleep(0.5); continue
    if True:
        samples+=1
        if t[0]!=-1 and t[0]==t[1]: same+=1
    if (st,t)!=last:
        changes+=1
        print("%7.2f fr=%d state=%d human=%d cpu=%d%s"%(time.time()-t0,fr,st,t[0],t[1],"  SAME" if t[0]!=-1 and t[0]==t[1] else ""),flush=True)
        last=(st,t)
    time.sleep(0.002)
print("SUMMARY samples(state5)=%d same-target=%d changes=%d"%(samples,same,changes))
