import struct,sys,os,subprocess
def pid():
    for p in subprocess.run(['pgrep','-x','Todus.exe'],capture_output=True,text=True).stdout.split():
        if os.readlink(f'/proc/{p}/cwd').endswith('/tod-work/install-warp'): return p
def rd(a,n):
    with open(f'/proc/{pid()}/mem','rb',buffering=0) as m: m.seek(a); return m.read(n)
def wr(a,b):
    with open(f'/proc/{pid()}/mem','r+b',buffering=0) as m: m.seek(a); m.write(b)
if __name__=='__main__':
    # mem.py r ADDR N | w ADDR hex
    if sys.argv[1]=='r': print(rd(int(sys.argv[2],16),int(sys.argv[3])).hex(' '))
    else: wr(int(sys.argv[2],16),bytes.fromhex(sys.argv[3]))
