import subprocess,time,sys,mem
PW=['BBCDTBC','DOAKSIM','STKZJGH','POQRTJC','DEBTINU','TORAMAN','QCOYXXY','VJSICDO','DKRORCR','SCOKXBN','KIKMAHP','TMTSINO']
def key(*k): subprocess.run(['./k.sh',*k])
def mode(): return int.from_bytes(mem.rd(0xa39bd8,4),'little')
def snap(): return dict(c948=mem.rd(0xa3c948,4),c94c=mem.rd(0xa3c94c,14),t=mem.rd(0xa3c95a,10),a56e=mem.rd(0xa3a56e,26))
def run(i,reset=True,wait=1.5):
    pw=PW[i]
    for _ in range(8):
        if mode()==16: break
        if mode()==4: key('Return')
        time.sleep(1.5)
    assert mode()==16,mode()
    time.sleep(1)
    if reset:
        mem.wr(0xa3c948,bytes(4)); mem.wr(0xa3c94c,bytes(14)); mem.wr(0xa3c95a,bytes(10)); mem.wr(0xa3a56e,bytes(26))
    key(*['S-'+c.lower() for c in pw]); time.sleep(0.5)
    subprocess.run(['./shot.sh',f'p{i}_typed.png'])
    key('Return'); time.sleep(0.6)
    subprocess.run(['./shot.sh',f'p{i}_a.png'])
    time.sleep(wait)
    s=snap()
    print(i,pw,'mode',mode(),'state',mem.rd(0x836374,4).hex())
    for k,v in s.items(): print('  ',k,v.hex(' '))
    sys.stdout.flush()
if __name__=='__main__':
    for i in map(int,sys.argv[1:]): run(i)
