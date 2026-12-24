#!/usr/bin/env python3
"""A contact sheet of host.c's plain pictures (fNNN.pgm, 256 x 224, 16 greys): each under its folder's name in mksms.py's letters.
  sheet.py OUT.png COLUMNS FILE.pgm ...    over 6 columns: at half the size, the letters whole. Files that aren't there are left out"""
import os
import struct
import sys
import zlib
from mksms import glyph

out, cols, files = sys.argv[1], int(sys.argv[2]), [f for f in sys.argv[3:] if os.path.exists(f)]
half = 1 + (cols > 6)
w, h = 256 // half + 4, 224 // half + 14
sheet = [bytearray(b'\x40' * w * cols) for _ in range(-(-len(files) // cols) * h)]
for i, f in enumerate(files):
    x0, y0, px = i % cols * w, i // cols * h, open(f, 'rb').read()[-256 * 224:]
    for n, c in enumerate(f.replace('\\', '/').split('/')[-2].upper()[:w // 8]):
        for y, row in enumerate(glyph(c)):
            for x in range(8):
                if row << x & 128:
                    sheet[y0 + 2 + y][x0 + n * 8 + x] = 255
    for y in range(224 // half):
        rows = [px[(y * half + k) * 256:][:256] for k in range(half)]
        sheet[y0 + 12 + y][x0:x0 + 256 // half] = bytes(sum(r[x * half + k] for r in rows for k in range(half)) * 17 // half ** 2 for x in range(256 // half))
chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w * cols, len(sheet), 8, 0, 0, 0, 0)) +
                      chunk(b'IDAT', zlib.compress(b''.join(b'\0' + r for r in sheet))) + chunk(b'IEND', b''))
