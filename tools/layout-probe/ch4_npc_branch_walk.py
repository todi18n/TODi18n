import sys,struct
import types;sys=__import__("sys");sys.modules["pefile"]=types.ModuleType("pefile")
sys.path.insert(0,'tools')
import import_typing_events as E, import_typing_reference as base, typing_bank_io as io
src='/home/user/tod-en-src'
common=open(f'{src}/evt/comevtbl.bin','rb').read()
mem=base.EventFile(common,open(f'{src}/evt/st4evtbl.bin','rb').read())
d='/home/user/dl/todi18n-1.9-data/todi18n/game/typing_reference.bank'
n=io.read_bank(open(d,'rb').read()); o=io.read_bank(open(d+'.before-ch5fix','rb').read())
a=[s for s in n['stages'] if s[0]==3][0][2]; b=[s for s in o['stages'] if s[0]==3][0][2]
diffs=[base.SOURCE_STAGE+j for j in range(len(a)) if a[j]!=b[j]]
print(len(diffs))
visited=set(); records={}
for scene,variant,start in mem.scripts():
    loc=(scene,variant); pending=[start]
    while pending:
        x=pending.pop()
        for _ in range(4096):
            if x in visited: break
            visited.add(x); op=mem.u32(x); ln=mem.length(x)
            if ln is None: break
            if op==0x60:
                for p in range(x+20,x+ln-4,8): records.setdefault(mem.u32(p+4),loc)
            if op in range(1,14) or op==0x4B:
                for p in range(x+4,x+ln,4):
                    r=mem.u32(p)
                    if r not in (0xFFFFFFFF,0xFFFFFFFE): records.setdefault(r,loc)
            if op==0x73: pending.append(mem.u32(x+8))
            if op in (0x4E,0x4F): break
            x+=ln
rd=lambda f,x: struct.unpack_from('<hh',struct.pack('<I',f(x&~3)))[(x&2)//2]
cover={}
for r,l in sorted(records.items()):
    if mem.u32(r)!=0x25: continue
    p=r+0x24; sc=mem.u32(p+12); x=sc; k=0
    while k<400:
        op=rd(mem.u32,x); sub=rd(mem.u32,x+2)
        ln=16 if op in (7,8) or (op==4 and sub==4) else 8
        for q in range(x,x+ln): cover[q]=(r,l,sc)
        k+=1
        if op in (-1,0x12):
            if rd(mem.u32,x+8)==0xA and rd(mem.u32,x+10)==-2: x+=8; continue
            break
        if op==0xF:
            if rd(mem.u32,x+8)==0xA and rd(mem.u32,x+10)==-2: x+=8; continue
            break
        x+=ln
from collections import Counter
c=Counter()
for q in diffs:
    c[cover.get(q,('?',None,None))[:2] if q in cover else ('?',hex(q))]+=1
for k,v in sorted(c.items(),key=str): print(k,v)
print('----')
ba=bytearray(a); bb=bytearray(b)
def bf(buf):
    def f(x): return struct.unpack_from('<I',buf,x-base.SOURCE_STAGE)[0]
    return f
fa,fb=bf(ba),bf(bb)
shown=set()
for q in sorted(diffs):
    r,l,sc=cover[q]
    if r in shown: continue
    shown.add(r); 
    if l[0] not in (0,23): continue
    print('rec',hex(r),'scene',l,'script',hex(sc))
    x=sc;k=0
    while k<400:
        op=rd(mem.u32,x); sub=rd(mem.u32,x+2)
        ln=16 if op in (7,8) or (op==4 and sub==4) else 8
        ref=[rd(mem.u32,x+4+2*i) for i in range(ln//2-2)]
        old=[rd(fb,x+4+2*i) for i in range(ln//2-2)]
        new=[rd(fa,x+4+2*i) for i in range(ln//2-2)]
        print(f'  {x:X} op {op:X} sub {sub} ref {ref} old {old} new {new}','<<' if old!=new else '')
        k+=1
        if op in (-1,0x12,0xF):
            if rd(mem.u32,x+8)==0xA and rd(mem.u32,x+10)==-2: x+=8; continue
            break
        x+=ln
print('==== engine-semantics walk')
dset=set(diffs)
recs=[r for r in records if mem.u32(r)==0x25]
for pig in (0,1,2):
    hit=[]
    for r in sorted(recs):
        x=mem.u32(r+0x24+12); seen=set()
        for _ in range(600):
            if x in seen: break
            seen.add(x)
            op=rd(mem.u32,x); sub=rd(mem.u32,x+2)
            ln=16 if op in (7,8) or (op==4 and sub==4) else 8
            if any(q in dset for q in range(x,x+ln)): hit.append((hex(r),records[r],hex(x)))
            if op in (-1,0x12): break
            if op==0xF: x=mem.u32(x+4); continue
            if op==0xA:
                if 0<=sub<=2 and pig!=sub:
                    q=x+16; s=rd(mem.u32,x+10)
                    g=0
                    while s!=-2 and g<256: s=rd(mem.u32,q+2); q+=8; g+=1
                    x=q; continue
            x+=ln
    print('players',pig,'executed changed commands:',len(hit),sorted(set((h[0],h[1]) for h in hit)))
