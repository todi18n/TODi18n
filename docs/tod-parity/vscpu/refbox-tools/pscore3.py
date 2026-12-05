import subprocess,sys,time,struct
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
dur=float(sys.argv[1]); t0=time.time(); last=None
while time.time()-t0<dur:
    try:
        lst=struct.unpack("<14I",rd(0xA39600,56)); n=sum(1 for x in lst if x)
        sc=tuple(u32(0xA12740+i*0x208+0x148) for i in (0,1))
        st=(n,sc,u32(0xA377C8),u32(0xA3CAE0))
        if st!=last: print("%7.2f fr=%d scene=%d chap=%d n=%d scores=%s paused=%d gtype=%d"%((time.time()-t0,u32(0xA0FDC8),u32(0xA0FBF4),u32(0xA0EF88))+st),flush=True)
        last=st
    except Exception as e: print("err",e); time.sleep(.3)
    time.sleep(0.01)
