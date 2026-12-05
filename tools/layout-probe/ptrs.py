import sys,struct
sys.path.insert(0,'/tmp/scripts')
from pe import Exe
R=Exe('/home/user/tod-work/The-Typing-of-the-Dead_Win_EN_RIP-Version/ttotd/Tod_e.exe')
# rdata raw
for va,vs,rp,rs in R.secs:
    if va==0x4dd000: base=va; raw=R.d[rp:rp+rs]
    if va==0x594000: dbase=va; draw=R.d[rp:rp+rs]
n=len(raw)//4
w=struct.unpack('<%dI'%n,raw[:n*4])
def runs(lo,hi,minlen,mono=True):
    i=0; out=[]
    while i<n:
        if lo<=w[i]<hi:
            j=i
            while j+1<n and lo<=w[j+1]<hi and (not mono or w[j+1]>=w[j]): j+=1
            if j-i+1>=minlen: out.append((base+4*i,j-i+1))
            i=j+1
        else: i+=1
    return out
print('rdata pointer-to-rdata monotone runs >=100:')
for a,l in runs(0x4dd000,0x594000,100): print(hex(a),l)
print('rdata ptr to data(strings/data) any runs >=100:')
for a,l in runs(0x594000,0x5ec000,100,False): print(hex(a),l)
print('--- model list pointer table candidates (increments small, even)')
i=0
while i<n-2:
    if 0x4dd000<=w[i]<0x594000 and 0<=w[i+1]-w[i]<=2000 and (w[i+1]-w[i])%2==0:
        j=i
        while j+1<n and 0x4dd000<=w[j+1]<0x594000 and 0<=w[j+1]-w[j]<=2000 and (w[j+1]-w[j])%2==0: j+=1
        if j-i+1>=200: print(hex(base+4*i),j-i+1, hex(w[i]), hex(w[j]))
        i=j+1
    else: i+=1
print('--- count table alignment')
S=0x50d578
idx=(S-base)//4
gaps=[(w[idx+k+1]-w[idx+k])//2 for k in range(300)]
bs=raw
for off in range(0,0x2000,2):
    a=S-base+off
    vals=struct.unpack_from('<300h',bs,a) if a+600<=len(bs) else None
    if vals and sum(1 for g,v in zip(gaps,vals) if g==v)>250: print('counts at',hex(S+off),'off',hex(off))
print('--- lists')
S=0x50d578; idx=(S-base)//4
for k in range(0,8):
    p=w[idx+k]; o=p-base
    print(k,hex(p),struct.unpack_from('<12h',raw,o))
print('prev entries',[hex(w[idx-j]) for j in range(1,5)])
print('--- counts?')
for a in (0x50de0c,):
    print(hex(a),struct.unpack_from('<24h',raw,a-base))
print('ptr table index0..5',[hex(w[(0x50d574-base)//4+k]) for k in range(6)])
print('--- search counts')
idx=(0x50d574-base)//4
gaps=[(w[idx+k+1]-w[idx+k])//2 for k in range(1,12)]
print(gaps)
sh=struct.unpack('<%dh'%(len(raw)//2),raw[:len(raw)//2*2])
for d in range(0,4):
    pat=[g-d for g in gaps[:8]]
    for i in range(len(sh)-8):
        if list(sh[i:i+8])==pat: print('found d=',d,'at',hex(base+2*i))
