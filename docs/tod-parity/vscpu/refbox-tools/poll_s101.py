# per-run contest counts: slot0 = human, slot1 = CPU (targets 0x83603C/40); prints a SUMMARY
import struct, subprocess, sys, time
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s101-run/prefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","rb",0)
def rd(a,n): f.seek(a); return f.read(n)
def i(a): return struct.unpack("<i",rd(a,4))[0]
def h(a): return struct.unpack("<H",rd(a,2))[0]
secs=float(sys.argv[1]); t0=time.time(); prev=(-1,-1)
endfr=0; hl=cl=shared=cl_alone=cpu_stolen_then_human_lost=0; started=None; lastfr=0; frames0=None; stall=0
sc=(0,0); lastchange=time.time()
while time.time()-t0<secs:
    try: t=(i(0x83603C), i(0x836040)); fr=i(0xA0FDC8); gt=i(0xA39BD8)
    except Exception: time.sleep(0.2); continue
    if gt!=6: 
        if started: pass
        time.sleep(0.05); continue
    if started is None: started=time.time(); frames0=fr
    if t!=prev:
        if prev[0]==-1 and t[0]!=-1: hl+=1
        if prev[1]==-1 and t[1]!=-1:
            cl+=1; print('CPULOCK rel=%d human=%d cpu=%d kind=%d sc=%s'%(fr-(frames0 or 0),t[0],t[1],h(0xA0FBF4),(h(0x879CEC),h(0x879CEE))),flush=True)
            if t[0]==t[1]: shared+=1
            else: cl_alone+=1
        if prev[0]!=-1 and t[0]==-1 and t[1]!=-1 and prev[1]==-1: pass
        prev=t; lastchange=time.time(); endfr=fr
    if started and time.time()-lastchange>25: break
    lastfr=fr; sc=(h(0x879CEC),h(0x879CEE))
    time.sleep(0.001)
print("SUMMARY frames_to_last_change=%s human_locks=%d cpu_locks=%d shared=%d cpu_alone=%d score(h,cpu)=%s"%(endfr-(frames0 or 0),hl,cl,shared,cl_alone,sc))
