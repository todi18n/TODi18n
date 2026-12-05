import re,sys
# original
prev=None;first=None;last=None;out=[];drops=[]
for l in open(sys.argv[1]):
    m=re.search(r"fr=(\d+) scene=(\d+) chap=(\d+) n=(\d+) scores=\((\d+), (\d+)\)",l)
    if not m: continue
    fr,sc,ch,n,h,c=map(int,m.groups())
    if first is None: first=fr
    if sc!=last: out.append((sc,fr-first)); last=sc
    if prev is not None and 0<c<prev: drops.append(fr-first)
    if c: fin=c
    prev=c
print("orig scenes",out,"end",fr-first,"cpu",fin,"drops",drops)
# port
sc=[];dm=0;f0=None
for l in open(sys.argv[2],errors="ignore"):
    m=re.match(r"vscpu scene (\d+) \(chapter (\d+)\) f(\d+)",l)
    if m and m.group(2)!="0" or (m and int(m.group(1))>1):
        if f0 is None: f0=int(m.group(3))
        sc.append((int(m.group(1)),int(m.group(3))-f0))
    if re.match(r"vscpu damage p=1",l): dm+=1
    r=re.match(r"vscpu result.*",l)
    if r: res=r.group(0)
print("port scenes",sc,"cpu hits",dm,res if 'res' in dir() else "no result")
