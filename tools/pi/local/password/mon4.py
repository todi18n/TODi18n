import mem,time,subprocess,sys,struct,re,os,signal
out=sys.argv[1]
PTRS={0x5e89cc+4*0:'BBCDTBC'}
names=['BBCDTBC','DOAKSIM','STKZJGH','POQRTJC','DEBTINU','TORAMAN','QCOYXXY','VJSICDO','DKRORCR','SCOKXBN','KIKMAHP','TMTSINO']
ptr={0x5e89cc-8*i:n for i,n in enumerate(names)}
def scanptr(pid):
    out=[]
    regs=[l.split() for l in open(f'/proc/{pid}/maps')]
    with open(f'/proc/{pid}/mem','rb',buffering=0) as m:
        for r in regs:
            a,b=[int(x,16) for x in r[0].split('-')]
            if 'r' not in r[1] or b-a>0x10000000 or a>0x7f000000: continue
            try: m.seek(a); d=m.read(b-a)
            except Exception: continue
            for v,n in ptr.items():
                for x in re.finditer(re.escape(struct.pack('<I',v)),d): out.append((hex(a+x.start()),n,r[-1].split('/')[-1] if len(r)>5 else ''))
    return out
last=None;t0=time.time();done=False
while time.time()-t0<400:
    try:
        m=int.from_bytes(mem.rd(0xa39bd8,4),'little'); s=int.from_bytes(mem.rd(0xa39e28,4),'little')
    except Exception: time.sleep(0.2); continue
    if (m,s)!=last:
        print(round(time.time()-t0,1),'mode',m,'sub',s,flush=True); last=(m,s)
        if m==6 and s==11 and not done:
            subprocess.run(['./shot.sh',f'{out}/pw.png'])
            pid=int(mem.pid()); os.kill(pid,signal.SIGSTOP)
            try: print('ptrs',scanptr(pid),flush=True)
            finally: os.kill(pid,signal.SIGCONT)
            done=True
        if m==7: print('GAMEOVER?',flush=True)
        if m==8 and done: break
    time.sleep(0.05)
