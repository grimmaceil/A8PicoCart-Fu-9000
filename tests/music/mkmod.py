#!/usr/bin/env python3
"""Made-up tunes for the music session's runs (tests/music/run.sh, tests/sim/video_run.sh): notes from a seeded generator, waves drawn here, nothing
of a real tune. Quick on purpose, a row 2 to 5 fields: a run is 30 to 50 fields, and each speed, pattern and effect must come in it.
  mkmod.py DIR    DIR/NAME, prints the names:
    tune1.mod     4 voices (saw, pulse, triangle, a hit of noise), 4 patterns of 8 rows, a speed or tempo in every other row; two songs: orders
                  0-1, which jump back to 0, and 2-3, which nothing before them reaches (the player's up and down)
    tune2.mod     another title, notes, waves' lengths and tempo; one song
    tune3.ahx     4 voices, 3 instruments (a filtered saw, a square whose width moves, noise that turns into a triangle), a second song from
                  position 2, speeds 1 to 4
    tune1b.mod, tunes.txt    no tunes: one the core must refuse, one the folder's next and previous must not see"""
import random
import struct
import sys

PERIOD = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453]		# an octave of the Amiga's, C-1 up

def mod(title, seed, orders, ends, n):		# ends: pattern p's last row's effect; n: the looped waves' length
	r = random.Random(seed)
	wave = [[127 - 254 * i // n for i in range(n)], [100 if i < n // 4 else -100 for i in range(n)], [abs(4 * i - 2 * n) * 200 // (2 * n) - 100 for i in range(n)],
		[r.randint(-127, 127) * (1500 - i) // 1500 for i in range(1500)]]
	o = title.encode().ljust(20, b'\0')
	for i in range(31):
		w = wave[i] if i < 4 else []
		o += struct.pack('>22sHBBHH', b'made up', len(w) // 2, 0, 64 if w else 0, 0, len(w) // 2 if i < 3 else 1)
	o += bytes([len(orders), 127]) + bytes(orders).ljust(128, b'\0') + b'M.K.'
	for p, end in enumerate(ends):
		for row in range(64):
			for v in range(4):
				s = per = fx = 0
				if row < 8 and row % (2, 1, 4, 3)[v] == 0:
					s, per = v + 1, PERIOD[r.choice((0, 3, 5, 7, 10))] >> (0, 1, 1, r.randint(0, 2))[v]
					fx = (0xA04, r.choice((0x037, 0x047)), 0x4A6, 0xC30)[v]		# volume down; an arpeggio; vibrato; a set volume
				if v == 3 and row < 8 and row & 1:
					fx = 0xF00 | r.choice((2, 3, 4, 5, 0x60, 0x7D, 0xA0))		# ticks a row, or beats a minute
				if v == 0 and row == 7:
					fx = end
				o += bytes([s & 0xF0 | per >> 8, per & 255, (s & 15) << 4 | fx >> 8, fx & 255])
	return o + b''.join(struct.pack('%db' % len(w), *w) for w in wave)

def ahx(title, seed):
	r = random.Random(seed)
	pos = [(1, 2, 3, 4), (5, 2, 3, 4), (3, 1, 5, 2), (4, 5, 1, 3)]
	o = b'THX\1' + bytes(2) + struct.pack('>HHBBBB', len(pos), 0, 16, 5, 3, 1) + struct.pack('>H', 2)		# (16 steps a track, 5 tracks and the 0th, 3 instruments, a second song)
	o += b''.join(bytes([t, r.choice((0, 12, 256 - 5))]) for p in pos for t in p)
	o += bytes(3 * 16)
	for t in range(5):
		for row in range(16):
			on = row % (2, 3, 1, 4, 2)[t] == 0
			note, ins, fx = (r.randint(13, 40), t % 3 + 1, 0) if on else (0, 0, 0)
			if row % 4 == 1:
				fx = 0xF00 | r.randint(1, 4)		# the speed: fields (50 a second) a step
			o += bytes([note << 2 | ins >> 4, (ins & 15) << 4 | fx >> 8, fx & 255])
	def ins(wavelen, filt, pls):		# full in 1, down to 40 in 12, held 20, out in 8; the performance list, speed 1: (waveform, note, fixed, effect, its value)
		return bytes([64, filt << 3 | wavelen, 1, 64, 12, 40, 20, 8, 0, 0, 0, 0, 1, 4, 3, 40, 32, 63, 1, 31, 1, len(pls)]) + b''.join(
			bytes([f << 2 | w >> 1, (w & 1) << 7 | fixed << 6 | n, x, 0]) for w, n, fixed, f, x in pls)
	o += ins(3, 2, [(2, 1, 0, 0, 12), (0, 0, 0, 4, 1)])				# saw through the filter at 12, then the filter moves
	o += ins(4, 0, [(3, 1, 0, 3, 40), (0, 0, 0, 4, 0x10), (0, 0, 0, 0, 0)])	# square, its width moving
	o += ins(2, 0, [(4, 30, 1, 0, 0), (1, 1, 0, 6, 50), (0, 13, 0, 0, 0), (0, 1, 0, 5, 2)])	# a tick of noise, then a triangle and its octave
	return o[:4] + struct.pack('>H', len(o)) + o[6:] + title.encode() + b'\0' + b'saw\0square\0hit\0'

for name, b in {'tune1.mod': mod('made-up one', 1, (0, 1, 2, 3), (0xD00, 0xB00, 0xD00, 0xB02), 64), 'tune2.mod': mod('made-up two', 2, (0, 1, 2, 1), (0xD00, 0xD00, 0xD00), 32),
		'tune3.ahx': ahx('made-up three', 3), 'tune1b.mod': b'X: no tune\n', 'tunes.txt': b'no tune\n'}.items():
	open(sys.argv[1] + '/' + name, 'wb').write(b)
	print(name)
