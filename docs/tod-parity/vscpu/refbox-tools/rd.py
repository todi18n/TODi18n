import subprocess,sys
pid=int(subprocess.check_output(['pgrep','-x','Todus.exe']).split()[0])
f=open(f'/proc/{pid}/mem','rb',0)
def rd(a,n): f.seek(a); return f.read(n)
print(sys.argv[1] if len(sys.argv)>1 else '', 'A3C95F[0..5]=',rd(0xA3C95F,6).hex(' '), ' A3C94C[0..13]=',rd(0xA3C94C,14).hex(' '), ' wins=',rd(0xa12746,2).hex(),rd(0xa1294e,2).hex(), ' chap=',rd(0xa3cb4c,4).hex(), ' opp=',rd(0x8363a0,4).hex(), ' cpuslot=',rd(0x83639c,4).hex())
