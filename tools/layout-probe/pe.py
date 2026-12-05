import struct
class Exe:
    def __init__(s,path):
        d=s.d=open(path,'rb').read()
        pe=struct.unpack_from('<I',d,0x3c)[0]
        n=struct.unpack_from('<H',d,pe+6)[0]; opt=struct.unpack_from('<H',d,pe+20)[0]
        s.base=struct.unpack_from('<I',d,pe+24+28)[0]
        o=pe+24+opt; s.secs=[]
        for i in range(n):
            vs,va,rs,rp=struct.unpack_from('<IIII',d,o+8+i*40); s.secs.append((s.base+va,vs,rp,rs))
    def off(s,a):
        for va,vs,rp,rs in s.secs:
            if va<=a<va+max(vs,rs): return rp+a-va
    def u32(s,a): return struct.unpack_from('<I',s.d,s.off(a))[0]
    def s16(s,a): return struct.unpack_from('<h',s.d,s.off(a))[0]
    def f32(s,a): return struct.unpack_from('<f',s.d,s.off(a))[0]
    def string(s,a):
        o=s.off(a); e=s.d.index(b'\0',o); return s.d[o:e].decode('latin1')
