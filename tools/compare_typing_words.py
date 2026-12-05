"""Compare the port's kWords/kBanks with an original word dir dumped by todi18n's todwords.py (dump to *.txt).
Usage: compare_typing_words.py DIR_WITH_TXT. Reads local game data only; prints counts and short samples."""
import re, sys, os, collections
inc=open(os.path.expanduser('~/projects/hotd2-re/src/game/typing_word_data.inc'),encoding='latin1').read()
words=[]
for m in re.finditer(r'^\s*\{(\d+), (\d+), "((?:[^"\\]|\\.)*)", "', inc, re.M):
    t=m.group(3).replace('\\"','"').replace('\\\\','\\')
    t=re.sub(r'\\([0-7]{3})',lambda x:chr(int(x.group(1),8)),t)
    words.append((int(m.group(1)),int(m.group(2)),t))
banks=re.findall(r'\{"(\w+)", (\d+), (\d+), (\d+), (\d+)\}',inc)
print('port records',len(words),'banks',len(banks))

import glob
odir=sys.argv[1]
def load(f):
    o=[]
    for line in open(f,encoding='utf-8'):
        line=line.rstrip('\n')
        if not line or line.startswith('#'): continue
        v,_,t=line.partition('\t'); v=int(v,0); o.append((v&0xffff,v>>16,t))
    return o
orig={os.path.basename(f)[:-4]:load(f) for f in sorted(glob.glob(odir+'/*.txt'))}
pb={n:words[int(a):int(a)+int(b)] for n,g,l,a,b in banks}
byc={tuple(v):n for n,v in pb.items()}
exact=0; unmatched=[]
for n,v in orig.items():
    if tuple(v) in byc: exact+=1
    else: unmatched.append(n)
print('original files',len(orig),'identical to some port bank:',exact,'unmatched:',len(unmatched))
op=set(w for v in orig.values() for w in v); pp=set(w for v in pb.values() for w in v)
print('distinct records: orig',len(op),'port',len(pp),'only-orig',len(op-pp),'only-port',len(pp-op))
ot=set(w[2] for w in op); pt=set(w[2] for w in pp)
print('distinct texts: orig',len(ot),'port',len(pt),'only-orig',len(ot-pt),'only-port',len(pt-ot))
print('unmatched files:',' '.join(unmatched))
print('only-orig sample',sorted(op-pp)[:15]); print('only-port sample',sorted(pp-op)[:15])
# how do names map
m=collections.Counter()
for n,v in orig.items():
    if tuple(v) in byc and byc[tuple(v)]!=n: m[(n,byc[tuple(v)])]+=1
print('renamed matches',len(m),list(m)[:8])
