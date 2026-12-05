import sys, struct, time
pid=int(sys.argv[1]); dur=float(sys.argv[2])
f=open(f'/proc/{pid}/mem','rb',buffering=0)
def rd(a,n):
    f.seek(a); return f.read(n)
def u32(a): return struct.unpack('<I',rd(a,4))[0]
t0=time.time(); last=None
while time.time()-t0<dur:
    try:
        g=u32(0xA3CAE0); cpu=u32(0xA0FBF0)
        rec=[]
        for i in (0,1):
            b=0xA12740+i*0x208
            sc=u32(b+0x148); w=struct.unpack('<6H',rd(b+0x12a,12)); w2=struct.unpack('<6H',rd(b+0x136,12))
            rec.append((sc,w,w2))
        s=(g,cpu,rec,struct.unpack('<2H',rd(0x879CEC,4)))
        if s!=last: print(f'{time.time()-t0:6.2f}',s,flush=True); last=s
    except Exception as e: print('err',e); time.sleep(.5)
    time.sleep(.02)
