import sys,struct
sys.path.insert(0,'/tmp/scripts')
from pe import Exe
from bankparse import parse
R=Exe('/home/user/tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/Tod_e.exe')
r=parse('/home/user/dl/todi18n-1.9-data/todi18n/game/typing_reference.bank')
def u32(a):
    o=R.off(a); return struct.unpack_from('<I',R.d,o)[0] if o is not None else None
def i16(a):
    o=R.off(a); return struct.unpack_from('<h',R.d,o)[0] if o is not None else None
pol=[(fid-0x10000,len(models),models,canon) for kind,fid,name,sz,models,tex,pal,canon in r['resources'] if kind==0 and fid>=0x10000 and models]
tex=[(fid-0x10000,len(t)//16,t,p) for kind,fid,name,sz,models,t,p,canon in r['resources'] if kind==1 and fid>=0x10000 and t]
print(len(pol),len(tex),pol[0][:2],tex[0][:2])
def search(label,imp,check,lo=0x2000,hi=0x6000,step=2):
    hits=[]
    for d in range(lo,hi,step):
        try:
            if check(imp+d): hits.append(d)
        except Exception: pass
    print(label,hex(imp),[hex(h) for h in hits][:6])
    return hits
search('model counts 508F20',0x508F20,lambda a: all(i16(a+2*i)==n for i,n,_,_ in pol))
search('tex counts 587B60',0x587B60,lambda a: all(i16(a+2*i)==n for i,n,_,_ in tex))
search('tex desc ptrs 5872C8',0x5872C8,lambda a: all(R.d[R.off(u32(a+4*i)):R.off(u32(a+4*i))+len(t)]==t for i,n,t,_ in tex),step=4)
search('model lists 508688',0x508688,lambda a: all(struct.unpack_from('<%dh'%n,R.d,R.off(u32(a+4*i)))[0:n]==tuple(0 for _ in range(0)) or True for i,n,_,_ in pol[:1]) and False)
def score(imp,fn,lo=0x2000,hi=0x7000,step=2):
    best=[]
    for d in range(lo,hi,step):
        try: s=fn(imp+d)
        except Exception: continue
        best.append((s,d))
    best.sort(reverse=True); return [(s,hex(d)) for s,d in best[:3]]
print('texcounts',score(0x587B60,lambda a: sum(i16(a+2*i)==n for i,n,_,_ in tex)))
print('texdesc',score(0x5872C8,lambda a: sum(R.d[R.off(u32(a+4*i)):R.off(u32(a+4*i))+len(t)]==t for i,n,t,_ in tex),step=4))
for d in (0x4E18,0x4E1C,0x4E20):
    a=0x5872C8+d
    print(hex(d),sum(R.d[R.off(u32(a+4*i)):R.off(u32(a+4*i))+len(t)]==t for i,n,t,_ in tex), 'sample',tex[0][0], R.d[R.off(u32(a+4*tex[0][0])):R.off(u32(a+4*tex[0][0]))+16].hex(), tex[0][2][:16].hex())
