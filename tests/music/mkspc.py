#!/usr/bin/env python3
"""Made-up SPC files (Super Nintendo music) for run_spc.sh: waves, a player for the SPC700 and lists of writes made here, nothing of a real tune.
  mkspc.py DIR    writes DIR/NAME. What each does, and what is heard, run_spc.sh's list says; heavy and usual are the study's two, byte for byte."""
import math
import random
import sys

def brr(x, loop=True):		# 16 samples a block: of all filters and shifts the one that comes nearest
	o, p1, p2 = b'', 0, 0
	for b in range(0, len(x), 16):
		best = None
		for f in range(4) if b else (0,):		# (the first block stands on nothing)
			for sh in range(13):
				a, c, n, e = p1, p2, [], 0
				for v in x[b:b + 16]:
					h = c >> 1
					q = [0, (a >> 1) + (-a >> 5), a - h + (h >> 4) + (a * -3 >> 6), a - h + (a * -13 >> 7) + (h * 3 >> 4)][f]
					d = max(-8, min(7, round((v / 2 - q) / (1 << sh) * 2)))
					s = max(-32768, min(32767, (d << sh >> 1) + q)) * 2
					s = (s + 32768 & 65535) - 32768
					n.append(d & 15)
					e += (s - v) ** 2
					a, c = s, a
				if best is None or e < best[0]:
					best = e, f, sh, n, a, c
		_, f, sh, n, p1, p2 = best
		o += bytes([sh << 4 | f << 2 | (2 if loop else 0) | (b + 16 >= len(x))]) + bytes(n[i] << 4 | n[i + 1] for i in range(0, 16, 2))
	return o
sine = lambda n, a=12000, k=1: [round(a * math.sin(2 * math.pi * k * (i + .5) / n)) for i in range(n)]
rnd = random.Random(1)
WAVES = [brr(sine(32)), brr([9000] * 16 + [-9000] * 16), brr([i * 1200 - 9000 for i in range(16)]), brr([rnd.randrange(-14000, 14000) for _ in range(160)]),
	brr([round(16000 * math.exp(-i / 700) * math.sin(i / 3)) for i in range(2400)], False), brr(sine(64, 15000, 3) + sine(64, 7000, 5)), brr([20000] * 32), brr(sine(48, 15000) + [0] * 16, False)]
DIRP, CODE, DATA = 0x02, 0x0300, 0x0400		# the directory's page, the player, the waves and behind them the list

PLAYER = [0x8F, 80, 0xFA, 0x8F, 1, 0xF1,		# timer 0: 100 ticks a second
	0xE4, 0xFD, 0xF0, 0xFC, 0x8D, 0,			# wait: MOV A,$FD; BEQ wait; MOV Y,#0
	0xF7, 0, 0xFC, 0x68, 0xFF, 0xF0, 13, 0x68, 0xFE, 0xF0, 21, 0xC4, 0xF2, 0xF7, 0, 0xFC, 0xC4, 0xF3, 0x2F, -20,	# next: a pair to $F2, $F3; $FF ends the tick, $FE the list
	0xDD, 0x60, 0x84, 0, 0xC4, 0, 0x90, -34, 0xAB, 1, 0x2F, -38,											# done: the pointer on by Y; wait
	0x8F, 0, 0, 0x8F, 0, 1, 0x2F, -46]																		# the list from its start
def spc(ticks, regs={}, code=None, pc=CODE, text=True, title=b'Made up', game=b'A game', author=b'a test', secs=b'', fade=b'', tail=b'', ram={}, **cpu):
	"""ticks: a list a tick of (register, value); regs: the DSP's at the start; text: ID666's text form, False the binary, None no text"""
	m, d = bytearray(65536), bytearray(128)
	at = DATA
	for i, w in enumerate(WAVES):
		m[DIRP * 256 + i * 4:DIRP * 256 + i * 4 + 4] = bytes([at & 255, at >> 8, at & 255, at >> 8])
		m[at:at + len(w)] = w
		at += len(w)
	at = (at + 255) & ~255
	list_ = b''.join(b''.join(bytes(p) for p in t) + b'\xff' for t in ticks) + b'\xfe'
	assert at + len(list_) < 0xE000
	m[at:at + len(list_)] = list_
	p = [x & 255 for x in PLAYER]
	p[-4], m[1] = at >> 8, at >> 8
	m[CODE:CODE + len(p)] = bytes(p)
	if code:
		m[CODE:CODE + len(code)] = bytes(code)
	for a, b in ram.items():
		m[a:a + len(b)] = bytes(b)
	d[0x0C] = d[0x1C] = 0x7F
	d[0x6C], d[0x5D] = 0x20, DIRP
	for r, v in regs.items():
		d[r] = v & 255
	h = bytearray(256)
	h[:37] = b'SNES-SPC700 Sound File Data v0.30\x1a\x1a' + bytes([27 if text is None else 26, 30])
	h[0x25:0x2C] = bytes([pc & 255, pc >> 8, cpu.get('a', 0), cpu.get('x', 0), cpu.get('y', 0), cpu.get('psw', 0), cpu.get('sp', 0xEF)])
	if text is not None:
		for a, s in (0x2E, title), (0x4E, game), (0x6E, b'nobody'), (0xA9, secs), (0xAC, fade), (0xB0 + text, author):
			h[a:a + len(s)] = s
	return bytes(h + m + d + bytes(128)) + tail
note = lambda v, wave, hz, l=64, r=64, adsr=(0x8F, 0xE0), gain=0, size=32: [(v << 4 | i, x & 255) for i, x in enumerate((l, r, round(hz * size * 4096 / 32000) & 255, round(hz * size * 4096 / 32000) >> 8, wave, *adsr, gain))]
KON, KOFF = 0x4C, 0x5C
rest = lambda n: [[] for _ in range(n)]

def study(heavy):		# the study's mkspc.py: 8 voices on a looped wave of 16 blocks (filters 0-3 in turn), echo with an 8-tap FIR, a player that polls timer 0 and at each
	# tick writes pitch and volume of all voices, now and then a key-on. heavy: pitches up to 1.8, all voices in the echo, noise and pitch modulation on one each
	ram, dsp, h = bytearray(65536), bytearray(128), bytearray(256)
	def put(a, b): ram[a:a + len(b)] = bytes(b)
	b = []
	for k in range(16):
		b.append(8 << 4 | k % 4 << 2 | 2 | (k == 15))
		for i in range(8):
			v = [int(5 * math.sin((k * 16 + i * 2 + j) * 2 * math.pi / 32) + 1.5 * math.sin((k * 16 + i * 2 + j) * 2 * math.pi / 7)) & 15 for j in (0, 1)]
			b.append(v[0] << 4 | v[1])
	put(0x2000, b)
	n, regs, vals = 8 if heavy else 6, [], []
	for i in range(8):
		put(0x1F00 + i * 4, [0x00, 0x20, 0x00, 0x20])
	for v in range(n):
		p = 0x0600 + v * 0x340 if heavy else 0x0500 + v * 0x1C0
		regs += [v << 4 | 2, v << 4 | 3, v << 4, v << 4 | 1]
		vals += [p & 255, p >> 8, 0x30 + v, 0x40 - v]
	put(0x0300, regs), put(0x0380, vals)
	code = [0x8F, 0x01, 0xF1, 0x8F, 0x50, 0xFA, 0x8F, 0x4C, 0xF2, 0x8F, (1 << n) - 1, 0xF3, 0xE4, 0xFD, 0xF0, 0xFC, 0xAB, 0x10, 0xCD, 0x00,
		0xF5, 0x00, 0x03, 0xC4, 0xF2, 0xF5, 0x80, 0x03, 0x28, 0xFF, 0xC4, 0xF3, 0x3D, 0xC8, len(regs), 0xD0, 0xEF,
		0xE4, 0x10, 0x28, 0x1F, 0xD0, 6, 0x8F, 0x4C, 0xF2, 0x8F, 0x15, 0xF3, 0x2F, 0xD9]
	put(0x0400, code)
	for v in range(n):
		dsp[v << 4 | 4], dsp[v << 4 | 5], dsp[v << 4 | 6] = v, 0x8E, 0xE0 if heavy else 0xEF
	dsp[0x0C] = dsp[0x1C] = 0x60; dsp[0x2C] = dsp[0x3C] = 0x30; dsp[0x0D] = 0x40; dsp[0x5D] = 0x1F
	dsp[0x4D] = 0xFF if heavy else 0x07; dsp[0x6D] = 0xC0; dsp[0x7D] = 5; dsp[0x6C] = 0x0C
	if heavy:
		dsp[0x3D], dsp[0x2D] = 0x80, 0x04
	for i, c in enumerate([0x0C, 0x21, 0x2B, 0x2B, 0x13, 0xFE, 0xF3, 0xF9]):
		dsp[i << 4 | 0xF] = c
	h[0:33] = b'SNES-SPC700 Sound File Data v0.30'; h[33:35] = b'\x1a\x1a'; h[35] = 27; h[36] = 30; h[0x25] = 0; h[0x26] = 4; h[0x2B] = 0xEF
	return bytes(h + ram + dsp + bytes(128))

def dice(seed):			# a list of writes by chance, 12 seconds: every kind of envelope, echo, noise, modulation, volumes with two signs, samples that end.
	# (One noise rate a list: a change on a sample's edge is another draw of the noise in the two DSPs, for good, and no level to compare)
	r, t = random.Random(seed), []
	c = lambda *a: r.choice(a)
	regs = {0x0C: c(127, 90, 50), 0x2C: c(0, 40, 70, -50), 0x3C: c(0, 40, 70, 50), 0x0D: c(0, 60, 100, -70), 0x4D: r.randrange(256), 0x6D: 0xE0, 0x7D: c(0, 1, 2, 3), 0x6C: c(0, 0, 0x20) | r.randrange(32)}
	regs[0x1C] = c(regs[0x0C], regs[0x0C], -regs[0x0C])
	regs.update({i << 4 | 15: x for i, x in enumerate(c([127] + [0] * 7, [12, 33, 43, 43, 19, -2, -13, -7], [88, -10, 5, 0, 20, -20, 7, 3]))})
	for _ in range(1200):
		w = []
		if not r.randrange(6):
			v = r.randrange(8)
			w += note(v, r.randrange(8), c(110, 220, 440, 523, 880, 1500, 2900) * r.uniform(.97, 1.03), r.randrange(10, 60), c(1, 1, 1, -1) * r.randrange(10, 60),
				(c(0x80, 0x80, 0) | r.randrange(128), r.randrange(256)), c(r.randrange(128), r.randrange(128, 256)))
			w += [(KON, 1 << v)] if r.randrange(4) else [(KON, 1 << v), (KON, 0)]
		elif not r.randrange(8):
			w = [(KOFF, 1 << r.randrange(8))]
		elif not r.randrange(8):
			w = [(KOFF, 0)]
		elif not r.randrange(20):
			w = [c((0x3D, c(0, 0, 1 << r.randrange(8))), (0x2D, c(0, 2 << r.randrange(7))), (0x4D, r.randrange(256)), (r.randrange(8) << 4 | 7, r.randrange(256)))]
		elif not r.randrange(4):
			v = r.randrange(8)
			w = [(v << 4 | 2, r.randrange(256))]
		t.append(w)
	return spc(t, regs)

out = {'heavy.spc': study(True), 'usual.spc': study(False)}
# 500 and 1,000 Hz in turn, half a second each, 1,500 all along; the text form: 63 seconds and 10 of fade
two = [note(0, 0, 500) + note(1, 0, 1500, 40, 40) + [(KON, 3)]] + [[(KON, 0)]] + rest(48) + [note(0, 0, 1000)[2:4]] + rest(49)
turn = two + [note(0, 0, 500)[2:4]] + rest(49) + [note(0, 0, 1000)[2:4]] + rest(49)
out['two.spc'] = spc(turn + [note(0, 0, 500)[2:4]] + rest(4999), secs=b'63', fade=b'10000')
hold = lambda *w, **k: spc([[p for x in w for p in x] + [(KON, (1 << len(w)) - 1)]] + rest(3000), **k)
# a voice with its right side turned round beside one without; the master's and the echo's right side turned
out['round.spc'] = hold(note(0, 0, 700, 60, -60), note(1, 0, 1100, -50, -50), regs={0x0C: -90, 0x1C: 90})
# a note of 50 ms, its echo each 64 ms at 7/8
out['echo.spc'] = spc([note(0, 0, 1000) + [(KON, 1)]] + rest(4) + [[(KON, 0), (KOFF, 1)]] + rest(3000), {0x2C: 90, 0x3C: -90, 0x0D: 112, 0x4D: 1, 0x6D: 0xE0, 0x7D: 4, 0x6C: 0, 0x0F: 127})
# the text's forms: binary; a lone digit in each; no artist; no text at all; more behind the end, an odd length
bin3, bin4 = lambda n: n.to_bytes(3, 'little'), lambda n: n.to_bytes(4, 'little')
tone = note(0, 0, 440)
out['binary.spc'] = hold(tone, text=False, secs=bin3(125), fade=bin4(7500), author=b'Binary')
out['digit.spc'] = hold(tone, secs=b'9', fade=b'500')
out['fifty.spc'] = hold(tone, text=False, secs=bin3(50), fade=bin4(1000), author=b'Binary')
out['nobody.spc'] = hold(tone, secs=b'100', fade=b'00000', author=b'')
out['none.spc'] = hold(tone, text=None)
out['odd.spc'] = hold(tone, title=b'Thirty-two characters, all of it', secs=b'3', fade=b'2000', tail=b'xid6\x08\0\0\0\x01\x01\x03\0odd\0\0')
out['short.spc'] = hold(tone)[:0x10180]
out['cut.spc'] = hold(tone)[:0x1017F]
out['other.spc'] = b'SNES-SPC700 Sound File Date' + out['two.spc'][27:]
out['empty.spc'] = b''
for i in range(12):
	out['dice%d.spc' % i] = dice(i)
# what must not get out of the memory: the program at its end, the stack through its page, SLEEP and STOP, the directory and a wave across the end, the echo over
# everything, a jump into the registers, a write to the DSP every few clocks, timers at 256 and at 1
loud = {v << 4 | i: x for v in range(8) for i, x in enumerate((100, 100, 0xFF, 0x3F, 0xFF, 0x8F, 0xE0, 0))}
loud.update({0x4C: 0xFF, 0x5D: 0xFF, 0x4D: 0xFF, 0x2C: 127, 0x3C: 127, 0x0D: 127, 0x6D: 0xFF, 0x7D: 15, 0x6C: 0x1F, 0x3D: 0xAA, 0x2D: 0xFF})
loud.update({i << 4 | 15: 127 for i in range(8)})
loop = lambda *b: list(b) + [0x5F, CODE & 255, CODE >> 8]
storm = loop(0x3D, 0xD8, 0xF2, 0xFC, 0xCB, 0xF3)
out['bad_end.spc'] = spc([], loud, pc=0xFFFF, ram={0xFFFF: [0xE5]})
out['bad_branch.spc'] = spc([], loud, pc=0xFFFD, ram={0xFFFD: [0x2F, 0x7F], 0x7E: [0x2F, 0x80]})
out['bad_stack.spc'] = spc([], loud, loop(0x6D, 0x3F, 0x03, 0x03, 0x7F, 0xAE, 0x0F))
out['bad_ret.spc'] = spc([], loud, [0x7F] * 200)
out['bad_sleep.spc'] = spc([], loud, [0xEF])
out['bad_stop.spc'] = spc([], loud, [0xFF])
out['bad_jump.spc'] = spc([], loud, [0x5F, 0xF0, 0x00])
out['bad_index.spc'] = spc([], loud, loop(0xD5, 0xFF, 0xFF, 0xD6, 0xF1, 0xFF, 0xD7, 0xFE, 0xC7, 0xFF, 0xF5, 0xFF, 0xFF, 0xDA, 0xFF, 0x3A, 0xFF, 0x3D, 0xDC), x=0xFF, y=0xFF, ram={0xFE: [0xFF, 0xFF]})
out['bad_wave.spc'] = spc([], {**loud, 0x5D: 0x80, 0x6D: 0x30}, ram={0x8000 + 255 * 4: [0xFA, 0xFF, 0xFA, 0xFF], 0xFFFA: [0xB3] + [0x7A] * 5, 0: [0x81] * 3})
out['bad_echo.spc'] = spc(turn, {**loud, 0x6D: 0, 0x5D: DIRP})
out['bad_storm.spc'] = spc([], loud, storm)
out['bad_kon.spc'] = spc([], {**loud, 0x5D: DIRP, 0x6D: 0x80}, loop(0x8F, 0x4C, 0xF2, 0x8F, 0xFF, 0xF3, 0x8F, 0x5C, 0xF2, 0x8F, 0x0F, 0xF3, 0x8F, 0x5C, 0xF2, 0x8F, 0xF0, 0xF3))
out['bad_timer.spc'] = spc([], loud, loop(0x8F, 0, 0xFA, 0x8F, 1, 0xFB, 0x8F, 1, 0xFC, 0x8F, 7, 0xF1, 0xEB, 0xFF, 0xC4, 0xFD, 0xF8, 0xFE, 0x8F, 0, 0xF1))
for k, v in out.items():
	open(sys.argv[1] + '/' + k, 'wb').write(v)
