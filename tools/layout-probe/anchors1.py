import sys,struct
sys.path.insert(0,'/tmp/scripts')
from pe import Exe
from bankparse import parse
R=Exe('/home/user/tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/Tod_e.exe')
r=parse('/home/user/dl/hotd2re-1.9-data/hotd2re/game/typing_reference.bank')
def va_of(i):
    for va,vs,rp,rs in R.secs:
        if rp<=i<rp+rs: return va+i-rp
def find(label,data,imp=None):
    i=R.d.find(data)
    if i<0: print(label,'NOT FOUND',len(data)); return
    v=va_of(i); print(label,hex(v), ('importer %x delta %+x'%(imp,v-imp)) if imp else '')
    return v
ch,dl,rec,seg,gl=r['dialogue']
find('choices',ch,0x5958F8); find('dialogue',dl,0x593FD8); find('records',rec,0x595EB0); find('segments',seg,0x59BC70); find('glyphs',gl,0x4DBCF8)
for it,(item,model,spr,raw) in zip(range(3),r['rewards']): find('reward%d'%item,raw,0x5927C8+item*12)
for k,(mode,sc,d,rt) in enumerate(r['stages']): find('routes mode %d'%mode,rt)
# palettes contiguous?
for k in (0,1,58): find('palette%d'%k,r['palettes'][k])
find('palette0+1',r['palettes'][0]+r['palettes'][1])
