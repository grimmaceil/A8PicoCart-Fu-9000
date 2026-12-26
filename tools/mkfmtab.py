#!/usr/bin/env python3
"""The YM2612's tables, worked out from what has been published about the chip, to source/Pico VSCode Project/a8_pico_cart/vgm/fmtab.h
(never edit that):

  python tools/mkfmtab.py [--check]        (--check: compare)

- the sine and the exponent: the two ROMs of Yamaha's FM chips, 256 words each, as read from a die by Matthew Gambrell and Olli Niemitalo
  (OPLx decapsulated, 2008): round(-256 log2 sin((i + 1/2) pi / 512)) and round(1024 (2^(i / 256) - 1)). MAME's fm.cpp has the same numbers by
  its own formulas (init_tables, "verified on real chip", Jarek Burczynski, 2001; GPL-2.0-or-later)
- (this file: GPL version 3, as vgm/fm.c, for the rule taken from MAME)
- detune: eight steps and a shift, from the YM3438's die (Nuked OPN2, Alexey Khokholov); MAME's dt_tab, number for number
- the envelope's increments: MAME's eg_inc (the same author, "verified on real YM2203", 2002), written as the rule they follow
tests/music/run_ay.sh fm lays them beside the study's, which came from MAME by way of another project, and beside libvgm's copy of fm.cpp.
"""
import math
import os
import sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'vgm', 'fmtab.h')
sine = [round(-256 * math.log2(math.sin((i + .5) * math.pi / 512))) for i in range(256)]
power = [round(1024 * (2 ** (i / 256) - 1)) for i in range(256)]

# The sine's 1,024 steps: each an offset, in bytes, to a level in what follows them: attenuation, 256 steps to a halving, by 2 (the sign), by 2 (bytes)
fm = [2048 + 4 * sine[i & 255 ^ (255 if i & 256 else 0)] + 2 * (i >> 9) for i in range(1024)]
for octave in range(13):
	for x in range(256):
		v = 4 * (1024 + power[255 - x]) >> octave
		fm += [v, -v]
steps = [16, 17, 19, 20, 22, 24, 27, 29]
detune = []
for d in range(4):
	for key in range(32):			# the key code: block x 4 + the F-number's quarter; the last block's quarters are alike
		k = min(key, 28)
		at = k // 4 + 9 + (d if d > 1 else 0)
		detune.append(steps[at % 2 * 4 + k % 4] >> 9 - at // 2 if d else 0)
# By rate: 0-3 the rates under 48, whose steps are 0 or 1; then four each for 1 or 2, 2 or 4, 4 or 8; 16: always 8. Which of the eight are the
# greater: none, every fourth, every second, three of four
more = ['00000000', '00010001', '01010101', '01110111']
inc = [int(i % 2 or i in e) for e in ((), (4,), (2, 6), (2, 4, 6)) for i in range(8)]
inc += [1 << b + int(m) for b in range(3) for e in more for m in e] + [8] * 8

def table(kind, name, v):
	o, line = 'static const %s %s[%d] = {\n' % (kind, name, len(v)), '\t'
	for x in v:
		if len(line) + len(str(x)) > 150:
			o, line = o + line.rstrip() + '\n', '\t'
		line += '%d, ' % x
	return o + line.rstrip(', ') + '\n};\n'
o = '// made by tools/mkfmtab.py, which says what they are and whose measurements (UPSTREAM.md). Don\'t edit\n' \
	+ table('int16_t', 'fm_tab', fm) + table('uint8_t', 'fm_detune', detune) + table('uint8_t', 'fm_inc', inc)
if '--check' in sys.argv:
	sys.exit(open(OUT, encoding='ascii', newline='').read() != o and "fmtab.h is not what mkfmtab.py makes")
open(OUT, 'w', encoding='ascii', newline='\n').write(o)
