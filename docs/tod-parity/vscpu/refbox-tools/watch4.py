import sys,time,struct,subprocess
pid=int(subprocess.check_output(['pgrep','-x','Todus.exe']).split()[0]); secs=float(sys.argv[1])
f=open(f'/proc/{pid}/mem','rb',0)
def rd(a,n):
    try: f.seek(a); return f.read(n)
    except OSError: return b'\0'*n
t0=time.time(); prev=None; chars=0; spec=0; words=0; lastp=None
print('start')
while time.time()-t0<secs:
    b=rd(0x879ab0,0x50)
    ptr=struct.unpack_from('<I',b,0)[0]; prog=b[0x44]
    fl=rd(0xa12a96,1)[0]; cnt=struct.unpack('<H',rd(0xa12ac0,2))[0]
    st=(ptr,prog,fl,cnt)
    if st!=prev:
        t=time.time()-t0
        ev=[]
        if prev:
            if ptr!=prev[0]: ev.append('ptr %x->%x'%(prev[0],ptr)); words+= (ptr not in (0x593078,0))
            if prog>prev[1] and ptr==prev[0]: chars+=prog-prev[1]; ev.append('char +%d'%(prog-prev[1]))
            if prog<prev[1] and ptr==prev[0]: ev.append('PROG DROP %02x->%02x'%(prev[1],prog))
            if fl!=prev[2]: ev.append('flag14e %d->%d'%(prev[2],fl)); spec+= (fl==1 and prev[2]==0)
            if cnt!=prev[3]: ev.append('cnt178 %d->%d'%(prev[3],cnt))
        print('%7.2f'%t,' | '.join(ev) if ev else 'init',flush=True)
        prev=st
    time.sleep(0.004)
print('SUMMARY chars=%d special_flag_rises=%d words=%d'%(chars,spec,words))
