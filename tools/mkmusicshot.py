#!/usr/bin/env python3
"""The manual's picture of the music player: images/manual/music.png, five of its pictures and a question mark.
  python tools/mkmusicshot.py DIR      DIR: 0.bin to 4.bin, tests/music/run.sh's records of tests/music/mkmod.py's tune1.mod, picture k after k SPACEs
A record a frame: 192 x 40 bytes as ANTIC reads them, a word a line (PRIOR in bits 8-15, COLBK 16-23), 262 levels. Colours: tools/a8video/ntsc.act.
GTIA's hue lines show a pixel of 0 black"""
import os, sys
from PIL import Image, ImageDraw
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
pal = open(os.path.join(ROOT, 'tools/a8video/ntsc.act'), 'rb').read()
FRAME = (258, 200, 180, 250, 230)		# one with much in it

def shot(rec):
    im = Image.new('RGB', (320, 192)); px = im.load()
    for y in range(192):
        b, w = rec[40 * y:40 * y + 40], int.from_bytes(rec[7680 + 4 * y:7684 + 4 * y], 'little')
        prior, bk = w >> 8 & 0xC0, w >> 16 & 0xFF
        for x in range(320):
            n = b[x >> 3] >> (4 if not x & 4 else 0) & 15
            c = bk & 0xF0 | n if prior == 0x40 else (n << 4 | bk & 15 if n else 0) if prior == 0xC0 else 14 if b[x >> 3] >> (7 - (x & 7)) & 1 else 0
            px[x, y] = tuple(pal[3 * c:3 * c + 3])
    return im

sheet = Image.new('RGB', (3 * 320 + 4 * 8, 2 * 192 + 3 * 8), (96, 96, 96))
for k in range(6):
    at = (8 + k % 3 * 328, 8 + k // 3 * 200)
    if k < 5:
        d = open(os.path.join(sys.argv[1], '%d.bin' % k), 'rb').read(); sheet.paste(shot(d[8710 * FRAME[k]:8710 * (FRAME[k] + 1)]), at)
    else:
        q = Image.new('RGB', (40, 24)); ImageDraw.Draw(q).text((17, 6), '?', fill=(255, 255, 255)); sheet.paste(q.resize((320, 192), Image.NEAREST), at)
sheet.save(os.path.join(ROOT, 'images/manual/music.png'), optimize=True)
