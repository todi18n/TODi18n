import sys,time,struct
pid=int(sys.argv[1]); secs=float(sys.argv[2])
f=open(f'/proc/{pid}/mem','rb',0)
def rd(a,l):
    try:
        f.seek(a); return f.read(l)
    except OSError: return b''
t0=time.time()
cur=None; chars=[]; start=0; score=0
def sc(): return struct.unpack('<i',rd(0xA12A90,4))[0] if rd(0xA12A90,4) else 0
last_progress=None
print('score0',sc(),flush=True)
while time.time()-t0<secs:
    b=rd(0x879ab0,0x50)
    if len(b)<0x50: time.sleep(0.05); continue
    p=struct.unpack_from('<I',b,0)[0]
    prog=b[0x44]
    active = p not in (0x593078,0)
    t=time.time()-t0
    if active and cur!=p:
        s=rd(p+8,24).split(b'\0')[0]
        cur=p; start=t; chars=[]; last_progress=prog
        print('%6.2f WORD %x %r len=%d'%(t,p,s,len(s)),flush=True)
    elif active and prog!=last_progress:
        chars.append(round(t-start,2)); last_progress=prog
    elif not active and cur is not None:
        print('%6.2f END after %.2fs chars=%s score=%d'%(t,t-start,chars,sc()),flush=True); cur=None
    time.sleep(0.005)
