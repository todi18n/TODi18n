import sys,struct
d=open(sys.argv[1],'rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]
base=struct.unpack_from('<I',d,pe+52)[0]
so=pe+24+struct.unpack_from('<H',d,pe+20)[0]
secs=[struct.unpack_from('<8sIIII',d,so+i*40) for i in range(struct.unpack_from('<H',d,pe+6)[0])]
def off(a):
    for n,vs,va,rs,ro in secs:
        if base+va<=a<base+va+rs: return ro+a-base-va
for a in map(lambda s:int(s,16),sys.argv[2:]):
    o=off(a); print(hex(a), d[o-12:o].hex(' '))
