import sys,struct
sys.path.insert(0,'/tmp/scripts')
from pe import Exe
from bankparse import parse
R=Exe('/home/user/tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/Tod_e.exe')
r=parse('/home/user/dl/todi18n-1.9-data/todi18n/game/typing_reference.bank')
def u32(a): return struct.unpack_from('<I',R.d,R.off(a))[0]
def i16(a): return struct.unpack_from('<h',R.d,R.off(a))[0]
# sprites
for fa,ta in ((0x5BC050,0x5BFE20),):
    for d in (0x5208,0x5200,0x5210):
        ok=sum(1 for s in range(0xF74) if 0x10000+u32(fa+d+4*s)==r['sprites'][s][0] and u32(ta+d+4*s)==r['sprites'][s][1])
        print('sprite delta',hex(d),ok,'/ 3956')
# routes tables: pointers to route blobs
route_addr={0:0x5e92b8,1:0x5e9340,2:0x5e9490,3:0x5e9520,4:0x5e9610,5:0x5e9660,7:0x5e9700,9:0x5e9858}
raw=R.d
p0=struct.pack('<I',route_addr[0])
i=raw.find(p0)
while i>=0:
    for va,vs,rp,rs in R.secs:
        if rp<=i<rp+rs: print('ptr to routes mode0 at',hex(va+i-rp))
    i=raw.find(p0,i+1)
# palette descriptors: pointers to palette0
pa=struct.pack('<I',0x518a30); i=raw.find(pa)
while i>=0:
    for va,vs,rp,rs in R.secs:
        if rp<=i<rp+rs: print('ptr to palette0 at',hex(va+i-rp), 'desc',struct.unpack_from('<hhII',raw,i-4))
    i=raw.find(pa,i+1)
