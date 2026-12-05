import struct, subprocess, sys
pid=None
for p in subprocess.check_output(["pgrep","-x","Todus.exe"]).split():
    if b"WINEPREFIX=/home/user/s101-run/prefix" in open(f"/proc/{int(p)}/environ","rb").read(): pid=int(p)
f=open(f"/proc/{pid}/mem","r+b",0)
addr=int(sys.argv[1],16); data=bytes(int(x,16) for x in sys.argv[2:])
if len(sys.argv)==3 and not data: pass
f.seek(addr); print('before',f.read(max(len(data),4)).hex())
if data:
    f.seek(addr); f.write(data); f.seek(addr); print('after',f.read(len(data)).hex())
