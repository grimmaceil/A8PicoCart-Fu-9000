#!/usr/bin/env python3
"""The music pictures' constants: the sine, the palettes, the sprites, the digits. All worked out or drawn here (the toasters are the
project's own drawing). Writes source/Pico VSCode Project/a8_pico_cart/visart.h (never edit that):

  python tools/mkart.py [--check]        (--check: compare)

A sprite is drawn as shapes in scan lines (a GTIA pixel is 3.43 of them wide), 8 x 8 points a line, and averaged to pixels of 16 greys.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'visart.h')
o = ["// made by tools/mkart.py: the sine, the palettes, the sprites, the digits. Don't edit\n#ifndef __VISART_H__\n#define __VISART_H__\n#include <stdint.h>\n"]


def table(decl, a, n, f=str):
    o.append('static const %s = {\n' % decl + ''.join('\t' + ', '.join(map(f, a[i:i + n])) + ',\n' for i in range(0, len(a), n)) + '};\n')


# 512 steps a circle, and a quarter more for the cosine
table('int16_t vis_sin[640]', np.rint(32767 * np.sin(2 * np.pi * np.arange(640) / 512)).astype(int), 16)
# the flow's: a wave, 0-127; the difference of two (+ 128) -> luminance << 4, and 15, the hue's mask, where it is light enough for one
table('uint8_t vis_wave[256]', [int(64 + 63.5 * np.sin(2 * np.pi * i / 256)) for i in range(256)], 32)
table('uint8_t vis_lum[256]', [int(x << 4 | (15 if x > 2 else 0)) for x in np.clip(15 - np.abs(np.arange(-128, 128)) * 512 * 3 // 8192, 0, 15)], 32)

# The palettes: the hues of a picture's 16 steps from low to high, as NTSC's GTIA numbers them, and [16], a pair's luminance line's; the
# luminance of its hue line; mono: one hue, both lines are luminance lines. Atari: the OS's playfields, blue $94, green $CA, orange $28,
# red $46; C64: its blues, greys and the rest; Glow's hue is vis.c's; Heat: black, dark red,
# red, orange, yellow, the waterfalls'
P = {'Atari': ('99999CCCCDF12344', 9, 10, 0), 'Rainbow': ('123456789ABCDEF1', 0, 12, 0), 'Fire': ('3333322222211111', 3, 10, 0),
     'Ice': ('998888999AAAA000', 9, 10, 0), 'C64': ('88088AA0CDF23500', 8, 8, 0), 'Glow': ('0' * 16, 0, 10, 1), 'Grey': ('0' * 16, 0, 10, 1),
     'Heat': ('0333333222211111', 2, 6, 0)}
o.append('typedef struct { uint8_t row[17], bright, mono; } vis_pal_t;\nenum { ' + ', '.join('PAL_' + n.upper() for n in P)
         + ', PAL_N };\t\t// the palettes, C\'s order\nstatic const vis_pal_t vis_pal[PAL_N] = {\n'
         + ''.join('\t{{%s, %2d}, %d, %d},\t// %s\n' % (', '.join('%2d' % int(c, 16) for c in p[0]), *p[1:], n) for n, p in P.items()) + '};\n')
# an NTSC hue's nearest on PAL's GTIA (by eye, the project's two measured palettes; the order stays, so a rainbow stays one)
o.append('static const uint8_t vis_hue_pal[16] = {0, 14, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 13};\n')

# ---- the sprites
PX, S = 24 / 7, 8           # a pixel's width in lines; points a line


class Art:
    """A drawing in lines, its point 0, 0 (a toaster's: where the near wing is hinged) in the middle of a pixel, size k of the big one's"""
    def __init__(self, k):
        self.k, self.w, self.h = k, 40, 160
        size = (round(self.w * PX * S), self.h * S)
        self.lum, self.on = Image.new('L', size), Image.new('L', size)
        self.d = ImageDraw.Draw(self.lum), ImageDraw.Draw(self.on)

    def at(self, p):
        return ((p[0] * self.k + 20.5 * PX) * S, (p[1] * self.k + 80) * S)

    def poly(self, pts, l, edge=0):           # l the luminance (0-15), edge a dark line so many lines wide round it
        q = [self.at(p) for p in pts]
        for d, c in zip(self.d, (round(l * 16), 255)):
            if edge:
                r = edge * S / 2
                e = 16 if d is self.d[0] else 255
                d.line(q + q[:1], e, round(2 * r))
                for x, y in q:
                    d.ellipse((x - r, y - r, x + r, y + r), e)
            d.polygon(q, c)

    def line(self, a, b, l, w):
        self.d[0].line([self.at(a), self.at(b)], round(l * 16), max(1, round(w * self.k * S)))

    def sprite(self, name):
        xs = (np.arange(self.w + 1) * PX * S).round().astype(int)
        lum, on = (np.array(im, float).reshape(self.h, S, -1).mean(1) for im in (self.lum, self.on))
        cut = lambda a: np.stack([a[:, xs[i]:xs[i + 1]].mean(1) for i in range(self.w)], 1)
        lum, on = cut(lum), cut(on) / 255
        a = np.where(on > .4, np.clip(np.rint(lum / 16), 1, 15), 0).astype(int)     # (half covered: darker, against the black behind)
        ys, xs = np.where(a)
        x0, y0 = xs.min(), ys.min()
        a = a[y0:ys.max() + 1, x0:xs.max() + 1]
        a = np.pad(a, ((0, 0), (0, -a.shape[1] % 8)))
        w = a.shape[1] // 8
        words = [sum(int(c) << 4 * i for i, c in enumerate(r[j:j + 8])) for r in a for j in range(0, 8 * w, 8)]
        return '\t{%d, %d, %d, %d, (const uint32_t[]){%s}},\t// %s\n' % (w, a.shape[0], 20 - x0, 80 - y0, ', '.join('0x%X' % x for x in words), name)


def toaster(k):
    a = Art(k)
    # seen from the front and a little above, flying to the right; the front is 62 x 27, over it the top with its two slots
    for x in (-24, 17):
        a.poly([(x, 17), (x + 9, 17), (x + 9, 21), (x, 21)], 2)                     # the feet
    a.poly([(-29, -18), (27, -18), (33, -9), (-34, -9)], 13)                        # the top
    a.poly([(-34, -9), (33, -9), (33, 13), (30, 18), (-31, 18), (-34, 13)], 8)      # the front: bands of chrome
    for y0, y1, l in ((-9, -7, 15), (-7, -4, 11), (-4, 0, 10), (0, 4, 9), (4, 6, 7), (6, 8, 5), (8, 11, 6), (11, 14, 8), (14, 16, 9), (16, 18, 5)):
        i = max(0, y1 - 13) * .6
        a.poly([(-34 + i, y0), (33 - i, y0), (33 - i, y1), (-34 + i, y1)], l)
    for y0 in (-16, -12.5):                                                         # the slots
        i = (y0 + 18) * .5
        a.poly([(-23 - i, y0), (21 + i, y0), (22 + i, y0 + 2), (-24 - i, y0 + 2)], 1)
    a.poly([(22.5, -5), (25.5, -5), (25.5, 13), (22.5, 13)], 1)                     # the lever's slit, and its knob
    a.poly([(20, -4), (30, -4), (30, 1), (20, 1)], 15, 1.5)
    return a


def wing(k, deg, far):
    """A wing on the toaster's side, turned up by deg about its root, which lies along the body; swept back; the eye 20 degrees above"""
    a = Art(k)
    t, e = np.radians(deg), np.radians(20)
    up = np.sin(t) * np.cos(e) + (np.cos(t) if far else -np.cos(t)) * np.sin(e)     # (the far one leans away, the near one to the eye)
    f = lambda x, s: (x - .42 * s + (6 if far else 0), -s * up - (12 if far else 0))
    # x along the root, s out along the wing: 54 long at most from the front of the root to the last feather's tip
    edge = [(9, 0), (10, 12), (5, 27), (-3, 37), (-11, 40), (-10, 33), (-17, 34), (-15, 26), (-22, 26), (-19, 18), (-26, 17), (-21, 9), (-24, 4), (-17, 0)]
    a.poly([f(*p) for p in edge], 11 if far else 15, 3)
    if not far:
        for p, q in (((-11, 34), (2, 15)), ((-16, 26), (-2, 8)), ((-20, 17), (-8, 3))):         # between the feathers
            a.line(f(*p), f(*q), 9, 3 * abs(up))
    return a


def toast(k):
    a = Art(k)
    r = [(-13, 16), (-13, -3), (-17, -6), (-17, -12), (-12, -16), (12, -16), (17, -12), (17, -6), (13, -3), (13, 16)]
    a.poly(r, 2)
    a.poly([(x * .8, y * .84) for x, y in r], 6)
    a.poly([(-6, -5), (4, -5), (6, 3), (-4, 3)], 12)                                # butter
    return a


o.append('// a sprite: words a line, lines, the point of it that is put at the place given; its pixels, 4 bits each from bit 0 up: 0 nothing, else\n'
         '// a luminance\ntypedef struct { uint8_t w, h, x, y; const uint32_t *px; } vis_spr_t;\n'
         'enum { SPR_BODY, SPR_TOAST, SPR_WING, SPR_BACK = 7, SPR_FAR = 12 };\t\t// (SPR_WING, SPR_BACK: five from up to down, the near wing and the one behind; SPR_FAR on: all again, small)\n'
         'static const vis_spr_t vis_spr[] = {\n')
for k, n in ((.82, ''), (.48, 'small ')):
    o.append(toaster(k).sprite(n + 'toaster') + toast(k).sprite(n + 'toast'))
    for far in (0, 1):
        o.extend(wing(k, d, far).sprite('%s%s wing up %d degrees' % (n, 'back' if far else 'near', d)) for d in (68, 42, 14, -16, -42))
o.append('};\n')

# the astronaut, turned as he is drawn, so square points: 48 x 48, 8 to a word as a sprite's; the suit white, the visor dark with the sun in it
im = Image.new('L', (48 * S, 48 * S))
d = ImageDraw.Draw(im)


def limb(l, w, *pts):
    q = [((x + 24) * S, (y + 24) * S) for x, y in pts]
    d.line(q, l * 16, round(w * S))
    for x, y in q:
        d.ellipse((x - w * S / 2, y - w * S / 2, x + w * S / 2, y + w * S / 2), l * 16)


limb(6, 9, (-6, -7), (6, -7), (6, 5), (-6, 5), (-6, -7))                            # the pack on his back
for pts in (((-6, -4), (-15, -7), (-18, -15)), ((6, -4), (15, 2), (19, -3)), ((-3, 7), (-7, 15), (-5, 20)), ((3, 7), (9, 13), (15, 18))):
    limb(2, 7, *pts), limb(12, 5.5, *pts), limb(8, 5, pts[1]), limb(9, 6, pts[2])   # arms and legs, their joints, gloves and boots
limb(2, 14, (0, -3), (0, 4)), limb(14, 12, (0, -3), (0, 4))
limb(6, 4, (-2, 2), (2, 2)), limb(15, 1.5, (-2, 2)), limb(1, 1.5, (2, 2))           # the controls on his chest
limb(2, 17, (0, -13)), limb(15, 15, (0, -13)), limb(3, 9, (-1, -13), (1, -13)), limb(15, 2.5, (-3, -15))
a = np.clip(np.rint(np.array(im, float).reshape(48, S, 48, S).mean((1, 3)) / 16), 0, 15).astype(int)
table('uint32_t vis_man[48 * 6]', [sum(int(c) << 4 * i for i, c in enumerate(r[j:j + 8])) for r in a for j in range(0, 48, 8)], 12, lambda x: '0x%X' % x)

# 0-9, 3 x 5: a row an octal digit, the top one highest
o.append('static const uint16_t vis_dig[10] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};\n#endif\n')

text = ''.join(o)
if '--check' in sys.argv[1:]:
    sys.exit(text != open(OUT, encoding='utf-8').read() and 'visart.h differs')
open(OUT, 'w', encoding='utf-8', newline='\n').write(text)
print(os.path.normpath(OUT), len(text))
