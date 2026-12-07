#!/usr/bin/env python3
"""The mean brightness of test-output/shot.png's middle third (tools/wintest.sh's screenshot). C01-1's opening scene is
white (~253 there, with or without the cutscene's letterbox - its bars pull the top third down to 183); a scene the
renderer lost is dark (~64: 2026-10-21, ZDrawBase::GatherBoneObjects); the desktop (the game's window in the
background, 2026-10-24) is light but blue - its top third read 196 and passed the old top-third check.

  python3 tools/shotcheck.py [png]
PNG row filters (Sub/Up/Paeth), where a capture tool uses them, are undone here.
Alpha counts in (an opaque black scene reads ~64)."""
import struct
import sys
import zlib


def unfilter(raw, h, bpp):
    stride = len(raw) // h - 1
    prev, out = bytearray(stride), bytearray()
    for y in range(h):
        f, row = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride if f else 0):
            a, b = row[x - bpp] if x >= bpp else 0, prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                a = a if pa <= pb and pa <= pc else b if pb <= pc else c
            row[x] = (row[x] + (a if f in (1, 4) else b if f == 2 else (a + b) // 2)) & 255
        out += row
        prev = row
    return out


def brightness(path):
    data, i, idat = open(path, 'rb').read(), 8, b''
    w, h, depth, color = struct.unpack('>IIBB', data[16:26])
    while i < len(data):
        n, kind = struct.unpack('>I4s', data[i:i + 8])
        if kind == b'IDAT':
            idat += data[i + 8:i + 8 + n]
        i += 12 + n
    raw = unfilter(zlib.decompress(idat), h, {0: 1, 2: 3, 4: 2, 6: 4}[color] * depth // 8)
    third = len(raw) // 3
    middle = raw[third:2 * third]
    return sum(middle) / len(middle)


if __name__ == '__main__':
    b = brightness(sys.argv[1] if len(sys.argv) > 1 else 'test-output/shot.png')
    print('screenshot brightness %.0f: %s' % (b, 'white (C01-1 opening as the original)' if b > 230 else 'NOT the white opening (dark, or the desktop: the game in the background) - look at the shot, compare with --no-dll'))
