#!/usr/bin/env python3
"""The paddle tests for the cart's 7800 and 2600: PAD7800.A78 and PAD2600.BIN beside this file, from pad78.asm and pad26.asm (own programs, kept built: the
test hosts have no MADS). MADS=PATH/mads.exe python tests/pads/mkpads.py"""
import os, re, subprocess
D = os.path.dirname(os.path.abspath(__file__))
font = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})\b', open(D + '/../../source/Pico VSCode Project/a8_pico_cart/font8.h', encoding='utf-8').read().split('{', 1)[1])]
gfx = bytearray(2048)
for off in range(8):		# a page: MARIA's row counts down
    y, p = 7 - off, off * 256
    gfx[p:p + 64] = bytes(font[8 * c + y] for c in range(64))
    for s in range(8):
        gfx[p + 64 + s], gfx[p + 72 + s] = (255 * (s <= y < s + 6), 255 * (s <= y + 8 < s + 6))
    gfx[p + 80:p + 84] = bytes([255 * (1 < y < 6)] * 4)
open(D + '/gfx.bin', 'wb').write(gfx)
def asm(n):
    r = subprocess.run([os.environ['MADS'], n + '.asm', '-o:' + n + '.obj'] + os.environ.get('LST', '').split(), cwd=D, capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    b = open(D + '/' + n + '.obj', 'rb').read(); os.remove(D + '/' + n + '.obj'); return b
b = asm('pad78'); assert len(b) == 16384, len(b)
h = bytearray(128); h[0] = 1; h[1:10] = b'ATARI7800'; h[17:28] = b'PADDLE TEST'; h[51] = 0x40; h[55] = h[56] = 3; h[100:128] = b'ACTUAL CART DATA STARTS HERE'
open(D + '/PAD7800.A78', 'wb').write(h + b)
b = asm('pad26'); assert len(b) == 4096, len(b)
open(D + '/PAD2600.BIN', 'wb').write(b); os.remove(D + '/gfx.bin')
