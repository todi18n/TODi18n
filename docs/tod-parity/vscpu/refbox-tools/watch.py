import sys,time,struct
pid=int(sys.argv[1]); secs=float(sys.argv[2]); base=int(sys.argv[3],16); n=int(sys.argv[4],16)
f=open(f'/proc/{pid}/mem','rb',0)
def rd(a,l):
    f.seek(a); return f.read(l)
prev=rd(base,n); t0=time.time(); print('start',prev[:32].hex())
while time.time()-t0<secs:
    cur=rd(base,n)
    if cur!=prev:
        ch=[(i,prev[i],cur[i]) for i in range(n) if prev[i]!=cur[i]]
        print('%.2f'%(time.time()-t0),' '.join('%x:%02x>%02x'%c for c in ch[:14]),flush=True)
        prev=cur
    time.sleep(0.01)
