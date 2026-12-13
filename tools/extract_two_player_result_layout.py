#!/usr/bin/env python3
"""extract_two_player_result_layout.py Tod_e.exe OUT.inc

Writes the two-player pages' sprite buffers of the English PC Tod_e.exe (SHA-256 5ae36473...), see
docs/tod-parity/phase3/two-player-results.md.  A buffer is {?, count, entries*}; an entry is 0x24 bytes (the same layout
as the other typing_*_layout.inc tables).

  0x5B8CFC 227  chapter result page, two columns (state 0/1 of the result driver 0x492860, Tod_e 0x491F70 +0x36 == 2)
  0x5BB814 153  score card WIN/LOSE (states 2.., right half of the init at 0x4922BD..0x492850)
  0x5B4E18 3    "x0 x1 x2" life bonus glyphs, 0x5B4E84 2: WIN!! / LOSE glyphs
  0x5D3BC4 50   final report page, two blocks of 25 (4A2700 base side*25), 0x5D349C 168 chapter results (2 x 84),
  0x5D034C 12   game over lines (2 x 6),  0x5D051C 12 no clear lines (2 x 6)
The initial visibility of the two chapter result tables is the data byte (+0x22) after the 2-player init 0x491F70/0x4922BD
(computed by running that init on an x86 interpreter; the lists below are its result).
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

BUFFERS = [(0x5B8CFC, 227, 'kResult2L', 'chapter result page, both columns'),
           (0x5BB814, 153, 'kResult2R', 'chapter result score card (WIN / LOSE)'),
           (0x5B4E18, 3, 'kLifeBonusGlyphs', 'life bonus multiplier glyphs'),
           (0x5B4E84, 2, 'kWinLoseGlyphs', 'WIN!! / LOSE glyphs'),
           (0x5D3BC4, 50, 'kReport2P', 'final report page, 2 x 25'),
           (0x5D349C, 168, 'kChapters2P', 'final report chapter results, 2 x 84'),
           (0x5D034C, 12, 'kGameOver2P', 'game over lines, 2 x 6'),
           (0x5D051C, 12, 'kNoClear2P', 'no clear lines, 2 x 6')]
VISIBLE_L = [0,1,2,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,49,54,59,64,69,74,79,84,89,94,95,96,97,105,106,111,116,117,125,126,127,128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,148,153,158,163,168,173,178,183,188,193,194,195,196,204,205,210,215,216,218,221,222]
VISIBLE_R = [0,1,2,25,26,27,28,29,30,31,32,33,82,83,84,85,86,87,88,89,90,137,138]

def main():
    d = open(sys.argv[1], 'rb').read()
    secs = sections(d)
    out = ['// Original two-player result page layouts; extracted offline from the English PC Tod_e.exe by\n',
           '// tools/extract_two_player_result_layout.py. Numeric asset data only.\n']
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
    for name, v in (('kResult2LVisible', VISIBLE_L), ('kResult2RVisible', VISIBLE_R)):
        out.append('constexpr std::array<uint8_t,%d> %s = {%s};\n' % (len(v), name, ','.join(str(i) for i in v)))
    open(sys.argv[2], 'w').write(''.join(out))

main()
