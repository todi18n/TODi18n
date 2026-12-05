import struct,subprocess,sys,time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def fl(a): return struct.unpack("<f",rd(a,4))[0]
def s16(a): return struct.unpack("<h",rd(a,2))[0]
B=0x351b0b0
t0=time.time(); last=None
while time.time()-t0<float(sys.argv[1]):
    try:
        fr=u32(0xA0FDC8)
        if fr!=last:
            last=fr
            print("%d x=%.3f z=%.3f sub=%d ph=%d lives=%d rank=%d"%(fr,fl(B+0x40),fl(B+0x48),u32(B+0x1310),u32(B+0x1324),s16(0xA12746),s16(0xA39BD6)),flush=True)
    except Exception as e: time.sleep(.2)
    time.sleep(0.002)
