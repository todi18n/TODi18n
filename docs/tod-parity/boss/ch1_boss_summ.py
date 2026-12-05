import re,sys
prev=None
for l in open(sys.argv[1]):
    m=re.match(r"(\d+) lives=(-?\d+) hitf=(\d+) \| M \w+ hp=(-?\d+) f34=(\w+) t194=(\w+) sub=(\d+) mot=(\d+) tick=(\d+) sav=(\d+) \| R \w+ hp=(-?\d+) f34=(\w+) t194=(\w+) sub=(\d+) mot=(\d+) tick=(\d+) hits=(\d+) \|(.*)",l)
    if not m: continue
    g=m.groups(); fr=int(g[0])
    p=g[17]; pres="P" if "P " in p else "-"; gt=re.findall(r"gate=(\d)",p)
    key=(g[1],g[3],g[4],g[5],g[6],g[10],g[11],g[12],g[13],pres,tuple(gt))
    if key!=prev: print(fr,"lives",g[1],"Mhp",g[3],"Mf34",g[4],"Msub",g[6],"Mmot",g[7],"| Rhp",g[10],"Rf34",g[11],"Rt194",g[12],"Rsub",g[13],"Rmot",g[14],"Rtick",g[15],"hits",g[16],"|",pres,",".join(gt)); prev=key
