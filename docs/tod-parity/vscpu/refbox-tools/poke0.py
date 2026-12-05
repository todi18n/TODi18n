import sys,subprocess
pid=int(subprocess.check_output(['pgrep','-x','Todus.exe']).split()[0])
f=open(f'/proc/{pid}/mem','r+b',0)
f.seek(0xa43004); print('auto before',f.read(4).hex())
f.seek(0xa43004); f.write((0).to_bytes(4,'little')); f.seek(0xa43004); print('auto after',f.read(4).hex())
