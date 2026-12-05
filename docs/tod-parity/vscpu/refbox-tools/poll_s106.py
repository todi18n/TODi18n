# s106: when both slots target the same prompt, log prompt[+0x99] (typed), prompt[+0x98], slot records' typed (+0x49) at 0x879960/0x879ab0, on every change.
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s92v-refbox/wprefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def u32(a): return struct.unpack("<I",rd(a,4))[0]
def i32(a): return struct.unpack("<i",rd(a,4))[0]
def prompt(tg):
    if tg<0: return None
    t=u32(0xA39600+4*tg)
    if not t: return None
    return u32(t+0x24)
secs=float(sys.argv[1]); t0=time.time(); prev=None; n=0
while time.time()-t0<secs:
    try:
        t=(i32(0x83603C),i32(0x836040)); fr=i32(0xA0FDC8)
        row=[]
        for k in (0,1):
            p=prompt(t[k]); row.append((rd(p+0x99,1)[0],rd(p+0x98,1)[0],p) if p else None)
        rec=(rd(0x879960+0x49,1)[0], rd(0x879ab0+0x49,1)[0])
    except Exception: continue
    cur=(t,tuple(row),rec)
    if cur!=prev and (t[0]!=-1 or t[1]!=-1):
        tag="SAME" if t[0]==t[1] else ""
        txt=""
        if row[0]: txt=rd(row[0][2]+0x58,24).split(b"\0")[0].decode("latin1")
        print("fr=%d tgt=%s prompt(typed,len,ptr)=%s recTyped(h,c)=%s %s %s"%(fr,t,[(r[0],r[1],hex(r[2])) if r else None for r in row],rec,tag,txt),flush=True)
        prev=cur
print("DONE")
