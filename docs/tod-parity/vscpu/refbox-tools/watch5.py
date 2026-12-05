import sys,time,struct,subprocess
pid=int(subprocess.check_output(['pgrep','-x','Todus.exe']).split()[0]); secs=float(sys.argv[1])
f=open(f'/proc/{pid}/mem','rb',0)
def rd(a,n):
    try: f.seek(a); return f.read(n)
    except OSError: return b'\0'*n
t0=time.time(); prev=0; c={4:0,8:0,0x80:0,'polls':0}; prog_prev=None; chars=0; ptr_prev=None
while time.time()-t0<secs:
    w=struct.unpack('<I',rd(0x836bd0,4))[0]
    c['polls']+=1
    for b in (4,8,0x80):
        if (w&b) and not (prev&b): c[b]+=1
    prev=w
    rec=rd(0x879ab0,0x50); ptr=struct.unpack_from('<I',rec,0)[0]; prog=rec[0x44]
    if ptr==ptr_prev and prog>prog_prev: chars+=prog-prog_prev
    ptr_prev,prog_prev=ptr,prog
    time.sleep(0.001)
print('RESULT',c,'chars(record)=',chars)
