#!/usr/bin/env python3
"""Compares two screenshots (PNG/BMP/JPEG; decoded with macOS sips, no Python packages): PSNR over RGB, mean absolute
difference, and the share of pixels whose largest channel difference exceeds a tolerance. For renderer comparisons
(Renderer=Vulkan against D3D8 at the same place).

  python3 tools/imgdiff.py A.png B.png [--crop x,y,w,h] [--crop-b x,y,w,h] [--tolerance 24] [--diff out.png]
                           [--min-psnr DB] [--crops PREFIX]
--crop cuts both images (--crop-b gives B its own); --diff writes |A - B| x4; --crops writes the cut images as
PREFIX_a.png / PREFIX_b.png; with --min-psnr the exit code is 1 below it.
The game window of tools/wintest.sh --window on the desktop PC: --crop 2,2,1024,768."""
import argparse
import math
import os
import struct
import subprocess
import sys
import tempfile


def load(path):
    """(width, height, rows of RGB bytes, top row first)."""
    with tempfile.TemporaryDirectory() as tmp:
        bmp = os.path.join(tmp, 'image.bmp')
        subprocess.run(['sips', '-s', 'format', 'bmp', path, '--out', bmp], check=True, capture_output=True)
        data = open(bmp, 'rb').read()
    offset = struct.unpack_from('<I', data, 10)[0]
    width, height = struct.unpack_from('<ii', data, 18)
    bpp = struct.unpack_from('<H', data, 28)[0]
    if bpp not in (24, 32):
        sys.exit('%s: %d bits per pixel' % (path, bpp))
    step = bpp // 8
    pitch = (width * step + 3) & ~3
    rows = []
    for y in range(abs(height)):
        row = data[offset + y * pitch:offset + y * pitch + width * step]
        rgb = bytearray(width * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = row[2::step], row[1::step], row[0::step]  # BGR(A) -> RGB
        rows.append(bytes(rgb))
    if height > 0:
        rows.reverse()  # (bottom-up)
    return width, abs(height), rows


def crop(image, box):
    width, height, rows = image
    if not box:
        return image
    x, y, w, h = box
    if x + w > width or y + h > height:
        sys.exit('crop %s outside %dx%d' % (box, width, height))
    return w, h, [r[3 * x:3 * (x + w)] for r in rows[y:y + h]]


def save_bmp(path, width, height, rows):
    pad = b'\0' * (((width * 3 + 3) & ~3) - width * 3)
    body = bytearray()
    for r in reversed(rows):  # (bottom-up, BGR)
        bgr = bytearray(len(r))
        bgr[0::3], bgr[1::3], bgr[2::3] = r[2::3], r[1::3], r[0::3]
        body += bgr + pad
    header = struct.pack('<2sIHHI', b'BM', 54 + len(body), 0, 0, 54)
    info = struct.pack('<IiiHHIIiiII', 40, width, height, 1, 24, 0, len(body), 2835, 2835, 0, 0)
    with open(path, 'wb') as f:
        f.write(header + info + body)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('a')
    p.add_argument('b')
    box = lambda s: tuple(int(v) for v in s.split(','))
    p.add_argument('--crop', type=box)
    p.add_argument('--crop-b', type=box)
    p.add_argument('--tolerance', type=int, default=24)
    p.add_argument('--diff')
    p.add_argument('--min-psnr', type=float)
    p.add_argument('--crops')
    args = p.parse_args()
    a = crop(load(args.a), args.crop)
    b = crop(load(args.b), args.crop_b or args.crop)
    if a[:2] != b[:2]:
        sys.exit('sizes differ: %dx%d against %dx%d' % (a[0], a[1], b[0], b[1]))
    width, height = a[:2]
    squares = total = over = 0
    diff_rows = []
    for ra, rb in zip(a[2], b[2]):
        d = [abs(x - y) for x, y in zip(ra, rb)]
        squares += sum(v * v for v in d)
        total += sum(d)
        over += sum(1 for i in range(0, len(d), 3) if max(d[i], d[i + 1], d[i + 2]) > args.tolerance)
        if args.diff:
            diff_rows.append(bytes(min(255, 4 * v) for v in d))
    n = width * height * 3
    mse = squares / n
    psnr = 99.0 if mse == 0 else 10 * math.log10(255 * 255 / mse)
    print('%dx%d: PSNR %.2f dB, mean |diff| %.2f, %.2f %% of pixels off by more than %d' %
          (width, height, psnr, total / n, 100.0 * over / (width * height), args.tolerance))
    outputs = [(args.diff, diff_rows)] if args.diff else []
    if args.crops:
        outputs += [(args.crops + '_a.png', a[2]), (args.crops + '_b.png', b[2])]
    for path, rows in outputs:
        with tempfile.TemporaryDirectory() as tmp:
            bmp = os.path.join(tmp, 'image.bmp')
            save_bmp(bmp, width, height, rows)
            subprocess.run(['sips', '-s', 'format', 'png', bmp, '--out', path], check=True, capture_output=True)
    if args.min_psnr is not None and psnr < args.min_psnr:
        sys.exit(1)


if __name__ == '__main__':
    main()
