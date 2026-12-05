import struct, subprocess, sys, time
pid=int(subprocess.check_output(["pgrep","-x","Todus.exe"]).split()[0])
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"s97-orig/prefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def s16(a): return struct.unpack("<h",rd(a,2))[0]
last=None; t0=time.time(); secs=float(sys.argv[1])
while time.time()-t0<secs:
    try:
        lst=struct.unpack("<14I",rd(0xA39600,56)); n=sum(1 for x in lst if x)
        cur=(s16(0xA12746),s16(0xA12746+0x208),u32(0xA12740+0x148),n,u32(0xA377C8),u32(0xA3CAE0))
        if cur!=last: print("%7.2f fr=%d lives=%d,%d score=%d n=%d paused=%d gtype=%d"%((time.time()-t0,u32(0xA0FDC8))+cur),flush=True); last=cur
    except Exception as e: print("err",e,flush=True); time.sleep(.5)
    time.sleep(0.01)
