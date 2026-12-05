import sys,struct
d=open(sys.argv[1],'rb').read()
t=int(sys.argv[2],16)
pe=struct.unpack_from('<I',d,0x3c)[0]
n=struct.unpack_from('<H',d,pe+6)[0]; osz=struct.unpack_from('<H',d,pe+20)[0]
base=struct.unpack_from('<I',d,pe+52)[0]
so=pe+24+osz
for i in range(n):
    name,vs,va,rs,ro=struct.unpack_from('<8sIIII',d,so+i*40)
    if not (struct.unpack_from('<I',d,so+i*40+36)[0]&0x20): continue
    for j in range(rs-4):
        if d[ro+j] in (0xE8,0xE9):
            rel=struct.unpack_from('<i',d,ro+j+1)[0]
            a=base+va+j
            if (a+5+rel)&0xffffffff==t: print(hex(a),'call' if d[ro+j]==0xE8 else 'jmp')
