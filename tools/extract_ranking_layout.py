#!/usr/bin/env python3
"""extract_ranking_layout.py Tod_e.exe OUT.inc

Writes the ranking book pages' sprite-string buffers of the English PC Tod_e.exe (2001-07-23, SHA-256 5ae36473...):
  0x5E0BA8  243 pieces  AC Chapter Result Ranking page (Todus 0x4A1D30)
  0x5E3668  303 pieces  Boss Mode Ranking page        (Todus 0x4A1EB0)
Each buffer is {?, count, entries*}; an entry is 0x24 bytes: int x, int y, float u0, v0, u1, v1, width, height, then
(short colour, byte visible, byte indirect).  The same layout as the other typing_*_layout.inc tables.
"""
import struct, sys

def sections(d):
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    n = struct.unpack_from('<H', d, pe + 6)[0]
    opt = struct.unpack_from('<H', d, pe + 20)[0]
    base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
    out = []
    for i in range(n):
        o = pe + 24 + opt + i * 40
        vs, va, rs, ro = struct.unpack_from('<IIII', d, o + 8)
        out.append((base + va, vs, ro, rs))
    return out

def read(d, secs, va, n):
    for a, vs, ro, rs in secs:
        if a <= va and va + n <= a + max(vs, rs):
            r = va - a
            b = d[ro + r:ro + min(r + n, rs)] if r < rs else b''
            return b + b'\0' * (n - len(b))
    raise SystemExit('address %X not in the image' % va)

BUFFERS = [(0x5E0BA8, 243, 'kRankChapter', 'AC Chapter Result Ranking page (Todus 0x4A1D30)'),
           (0x5E3668, 303, 'kRankBoss', 'Boss Mode Ranking page (Todus 0x4A1EB0)')]

def main():
    d = open(sys.argv[1], 'rb').read()
    secs = sections(d)
    out = ['// Original ranking book page layouts; extracted offline from the English PC Tod_e.exe by tools/extract_ranking_layout.py.\n']
    for addr, count, name, what in BUFFERS:
        n = struct.unpack('<I', read(d, secs, addr + 4, 4))[0]
        ptr = struct.unpack('<I', read(d, secs, addr + 8, 4))[0]
        if n != count: raise SystemExit('%s: %d entries, expected %d' % (name, n, count))
        out.append('// %s: buffer 0x%X, entries at 0x%X\n' % (what, addr, ptr))
        out.append('constexpr std::array<Piece,%d> %s = {{\n' % (count, name))
        for i in range(count):
            w = struct.unpack('<9I', read(d, secs, ptr + i * 36, 36))
            out.append('    {{' + ','.join('0x%08Xu' % x for x in w) + '}},\n')
        out.append('}};\n')
    open(sys.argv[2], 'w').write(''.join(out))

main()
