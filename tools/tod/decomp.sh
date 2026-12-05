#!/bin/sh
# usage: decomp.sh LO HI OUT   (hex addresses); function entries = call targets in the range
LO=$1; HI=$2; OUT=$3
python3 -I - $LO $HI > /tmp/starts_$$.txt <<'P'
import re,sys
lo=int(sys.argv[1],16);hi=int(sys.argv[2],16)
s=set()
for l in open('/tmp/text.dis'):
    m=re.search(r'\tcall   0x([0-9a-f]+)$',l)
    if m:
        a=int(m.group(1),16)
        if lo<=a<=hi: s.add(a)
    m=re.search(r'(?:push|mov|cmp)\s.*,?0x(4[0-9a-f]{5})$',l) if '\tcall' not in l and 'ds:' not in l.split('\t')[-1].split(',')[-1] else None
    if m:
        a=int(m.group(1),16)
        if lo<=a<=hi: s.add(a)
print(' '.join('%x'%a for a in sorted(s)))
P
cd ~/tod-work/ghidra/ghidra_12.2_PUBLIC; ./support/analyzeHeadless ~/tod-work/gproj todus -process Todus.exe -noanalysis -scriptPath ~/tod-work/gscripts -postScript DecompRange.java $LO $HI $OUT $(cat /tmp/starts_$$.txt) $EXTRA > ~/tod-work/gout/dec2.log 2>&1
grep -o 'decompiled [0-9]*' ~/tod-work/gout/dec2.log
