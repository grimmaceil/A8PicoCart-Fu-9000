#!/usr/bin/env python3
"""The manual's pictures of the console menu, the Game Boy's brightness and the music player, images/manual/: from tools/mkshots.sh's files.
  wsl bash tools/mkshots.sh DIR; python tools/mkshots.py DIR
The player's: a field as ANTIC reads it, 192 x 40 bytes, a word a line (PRIOR in bits 8-15, bit 12 four colours, COLBK 16-23). Colours: tools/a8video/ntsc.act.
GTIA's hue lines show a pixel of 0 black"""
import os, re, sys
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); DIR = sys.argv[1]
act = open(os.path.join(ROOT, 'tools/a8video/ntsc.act'), 'rb').read()
rgb = lambda c: tuple(act[3 * c:3 * c + 3])
data = lambda n: open(os.path.join(DIR, n), 'rb').read()
save = lambda im, n: (im.save(os.path.join(ROOT, 'images/manual/%s.png' % n), optimize=True), print(n, im.size))
double = lambda im: im.resize((2 * im.width, 2 * im.height), Image.NEAREST)

def player(name):	# two fields, mixed as the eye does on a TV: one has the hues where the other has the brightness
    d = data(name + '.bin'); return Image.blend(field(d[:8710]), field(d[8710:]), .5)
def field(rec):
    im = Image.new('RGB', (320, 192)); px = im.load()
    for y in range(192):
        b, w = rec[40 * y:40 * y + 40], int.from_bytes(rec[7680 + 4 * y:7684 + 4 * y], 'little')
        prior, bk = w >> 8 & 0xC0, w >> 16 & 0xFF
        for x in range(320):
            n = b[x >> 3] >> (4 if not x & 4 else 0) & 15
            if w >> 12 & 1: c = (bk, rec[7683], 14, 0)[b[x >> 3] >> (6 - (x & 6)) & 3]		# (MU_FINE's codes, music.h; 1: line 0's bits 24-31)
            else: c = bk & 0xF0 | n if prior == 0x40 else (n << 4 | bk & 15 if n else 0) if prior == 0xC0 else 14 if b[x >> 3] >> (7 - (x & 7)) & 1 else 0
            px[x, y] = rgb(c)
    return im
def framed(im):		# with the Atari's border, as the menu's pictures
    f = Image.new('RGB', (336, 224)); f.paste(im, (8, 16)); return double(f)
def sheet(ims, across, gap=8):
    w, h = ims[0].size; s = Image.new('RGB', (across * (w + gap) + gap, -(-len(ims) // across) * (h + gap) + gap), (96, 96, 96))
    for i, im in enumerate(ims): s.paste(im, (gap + i % across * (w + gap), gap + i // across * (h + gap)))
    return s
def menu(m, back):		# osdshot's band over the paused picture: 160 x 240, a pixel two wide
    l = data('osd%d.txt' % m).decode().split(); y0 = int(l[0]); px = back.load()
    for y, r in enumerate(l[2:]):
        for x in range(160): px[x, y0 + y] = rgb(14 if r[x] == '3' and m != 1 else 12 if r[x] == '3' else 0)
    return back.resize((640, 480), Image.NEAREST)

for n, f in (('controls', 'music-controls'), ('eq', 'music-equalizer'), ('list', 'music-list')): save(framed(player(n)), f)
font = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})\b', open(ROOT + '/source/Pico VSCode Project/a8_pico_cart/font8.h', encoding='utf-8').read().split('{', 1)[1])]
def letter(im, t, x, y, n):		# n: a dot's size
    for i in range(64):
        if font[8 * (ord(t) - 32) + i // 8] >> (7 - i % 8) & 1: im.paste((255, 255, 255), (x + i % 8 * n, y + i // 8 * n, x + i % 8 * n + n, y + i // 8 * n + n))
q = Image.new('RGB', (320, 192)); letter(q, '?', 128, 64, 8)		# (the sixth is for the reader to find)
save(sheet([q if k == 5 else player('saver%d' % k) for k in range(18)], 6), 'music')

black = lambda: Image.new('RGB', (160, 240))
def a26():
    p = data('a26.ppm'); w, h = map(int, p.split(b'\n')[1].split()); p = p[-3 * w * h:]; im = black()
    im.paste(Image.frombytes('RGB', (w, h), b''.join(bytes(rgb((p[i] & 15) << 4 | p[i + 1] & 15)) for i in range(0, 3 * w * h, 3))), (0, (240 - h) // 2)); return im
def a78():
    p = data('a78.pgm')[-160 * 240:]; return Image.frombytes('RGB', (160, 240), b''.join(bytes(rgb({0: 0, 7: 0x1C, 11: 0x3A}.get(c, 14))) for c in p))		# (test_a78.c's registers, pad78.asm's colours)
save(sheet([menu(0, black()), menu(1, black()), menu(2, a26()), menu(5, a78())], 2), 'console-menu')

# the Game Boy's four greys at each of its five settings, from its core's table: the first pair of each
pairs = re.findall(r'\{0x(\w)(\w),', open(ROOT + '/source/Pico VSCode Project/a8_pico_cart/gb/gb_core.c', encoding='utf-8').read().split('pairs[SETTINGS]', 1)[1])[:5]
bars = Image.new('RGB', (5 * 136 + 8, 4 * 32 + 40), (96, 96, 96))
for k, (d, l) in enumerate(pairs):
    for i, c in enumerate((2 * k + 6, int(l, 16), int(d, 16), 0)): bars.paste(rgb(c), (8 + k * 136, 8 + 32 * i, 136 + k * 136, 40 + 32 * i))
    letter(bars, str(k + 1), 64 + k * 136, 144, 2)
save(bars, 'gameboy-brightness')
