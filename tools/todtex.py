#!/usr/bin/env python3
"""Unpack and view Typing of the Dead textures (tex/*.bin).

  todtex.py unpack IN.bin OUT.raw
      Decompress a PRS-compressed texture (u32 size header + PRS stream).
      Uncompressed files are copied as they are.
  todtex.py png IN.bin|IN.raw OUT.png WIDTH HEIGHT FORMAT
      Render pixel data. FORMAT: 1555, 4444 (16 bpp, twiddled), alpha4444
      (alpha channel only; the word font keeps its shapes there) or pal8.

Textures are Dreamcast-style: pixels are twiddled (Morton order); for
rectangular textures each square block is twiddled on its own.
"""
import struct
import sys

from PIL import Image


def prs_decompress(src):
    """Sega PRS (LZ77 variant). Returns (data, bytes consumed)."""
    out, pos, bits, nbits = bytearray(), 0, 0, 0

    def bit():
        nonlocal pos, bits, nbits
        if nbits == 0:
            bits, pos, nbits = src[pos], pos + 1, 8
        b, bits, nbits = bits & 1, bits >> 1, nbits - 1
        return b

    while True:
        if bit():
            out.append(src[pos])
            pos += 1
            continue
        if bit():
            w = src[pos] | src[pos + 1] << 8
            pos += 2
            if w == 0:
                break
            size, off = w & 7, (w >> 3) - 0x2000
            if size == 0:
                size = src[pos] + 1
                pos += 1
            else:
                size += 2
        else:
            size = ((bit() << 1) | bit()) + 2
            off = src[pos] - 0x100
            pos += 1
        for _ in range(size):
            out.append(out[off])
    return bytes(out), pos


def prs_compress(data):
    """Greedy PRS encoder; the output decodes with prs_decompress."""
    out = bytearray()
    ctrl_pos, nbits = 0, 8

    def bit(b):
        nonlocal ctrl_pos, nbits
        if nbits == 8:  # reserve the next control byte where the decoder reads it
            ctrl_pos, nbits = len(out), 0
            out.append(0)
        out[ctrl_pos] |= b << nbits
        nbits += 1

    heads = {}  # 3-byte prefix -> recent positions
    pos, n = 0, len(data)
    while pos < n:
        best_len, best_off = 0, 0
        if pos + 2 < n:
            for cand in reversed(heads.get(data[pos:pos + 3], [])[-64:]):
                off = cand - pos
                if off < -8191:
                    break
                length = 0
                while length < 256 and pos + length < n and data[cand + length] == data[pos + length]:
                    length += 1
                if length > best_len:
                    best_len, best_off = length, off
                    if length == 256:
                        break
        # 2-byte matches only pay off as short copies
        if best_len < 3 and pos + 1 < n:
            for off in range(-1, -257, -1):
                if pos + off < 0:
                    break
                if data[pos + off] == data[pos] and data[pos + off + 1] == data[pos + 1]:
                    best_len, best_off = 2, off
                    break
        if best_len >= 2 and best_len <= 5 and best_off >= -256:
            bit(0); bit(0)
            bit((best_len - 2) >> 1); bit((best_len - 2) & 1)
            out.append(best_off + 0x100)
        elif best_len >= 3:
            bit(0); bit(1)
            if best_len <= 9:
                w = ((best_off + 0x2000) << 3) | (best_len - 2)
                out += bytes((w & 0xff, w >> 8))
            else:
                w = (best_off + 0x2000) << 3
                out += bytes((w & 0xff, w >> 8, best_len - 1))
        else:
            best_len = 1
            bit(1)
            out.append(data[pos])
        for p in range(pos, min(pos + best_len, n - 2)):
            heads.setdefault(data[p:p + 3], []).append(p)
        pos += best_len
    bit(0); bit(1)
    out += b'\0\0'
    return bytes(out)


def pack(raw):
    """Build a texture file: u32 size + PRS stream."""
    return struct.pack('<I', len(raw)) + prs_compress(raw)


def unpack(data):
    """Return the texture's pixel data, decompressing if it is PRS."""
    if len(data) >= 4:
        want = struct.unpack_from('<I', data)[0]
        try:
            out, used = prs_decompress(data[4:])
            if len(out) == want and used + 4 == len(data):
                return out
        except IndexError:
            pass
    return data


def morton(x, y):
    # y bits in the even positions, x bits in the odd ones
    r = 0
    for i in range(11):
        r |= ((y >> i) & 1) << (2 * i) | ((x >> i) & 1) << (2 * i + 1)
    return r


def twiddled_index(x, y, w, h):
    s = min(w, h)
    return ((x // s) + (y // s)) * s * s + morton(x % s, y % s)


def argb1555(p):
    return (((p >> 10) & 31) * 8, ((p >> 5) & 31) * 8, (p & 31) * 8, 255 if p & 0x8000 else 0)


def argb4444(p):
    return (((p >> 8) & 15) * 17, ((p >> 4) & 15) * 17, (p & 15) * 17, ((p >> 12) & 15) * 17)


def render(data, w, h, fmt):
    if fmt == 'alpha4444':
        px = struct.unpack_from(f'<{w * h}H', data)
        get = lambda i: (255, 255, 255, ((px[i] >> 12) & 15) * 17)
    elif fmt == 'pal8':
        pal = struct.unpack_from('<256I', data, w * h)
        conv = [((c >> 16) & 255, (c >> 8) & 255, c & 255, (c >> 24) & 255) for c in pal]
        get = lambda i: conv[data[i]]
    else:
        px = struct.unpack_from(f'<{w * h}H', data)
        f = argb1555 if fmt == '1555' else argb4444
        get = lambda i: f(px[i])
    im = Image.new('RGBA', (w, h))
    im.putdata([get(twiddled_index(x, y, w, h)) for y in range(h) for x in range(w)])
    bg = Image.new('RGBA', (w, h), (60, 0, 60, 255))
    bg.alpha_composite(im)
    # stored bottom-up
    return bg.convert('RGB').transpose(Image.FLIP_TOP_BOTTOM)


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    cmd, src, dst = sys.argv[1:4]
    data = unpack(open(src, 'rb').read())
    if cmd == 'unpack':
        open(dst, 'wb').write(data)
    elif cmd == 'png':
        w, h, fmt = int(sys.argv[4]), int(sys.argv[5]), sys.argv[6]
        render(data, w, h, fmt).save(dst)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
