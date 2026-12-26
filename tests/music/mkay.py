#!/usr/bin/env python3
"""Made-up VGM (the AY's; the YM2612's and the SN76489's), YM, VTX, PT3, AY and KSS files for run_ay.sh: headers, register lists and Z80 code written here, nothing of a real tune.
  mkay.py DIR    writes DIR/vgm/NAME, DIR/ay/NAME (by the core) and DIR/list, run_ay.sh's checks, a line each, ay_host.c's words:
	vgm|ay FILE t SONG FROM LEN HZ...	what is heard		vgm|ay FILE i TEXT	texts, or the refusal		vgm|ay FILE e N	fields to its end (NTSC)"""
import gzip
import heapq
import math
import struct
import sys

out, todo, wild = {}, [], bytes((i * 7 ^ i >> 3) & 255 for i in range(3000))
def make(name, data, *checks):		# name: core/file
	out[name] = data
	todo.extend('%s %s' % (name.replace('/', ' '), c) for c in checks)
W, B4 = lambda v: struct.pack('<H', v & 0xFFFF), lambda v: struct.pack('>I', v & 0xFFFFFFFF)
def T(song, start, ms, *hz):
	return 't %d %d %d %s' % (song, start, ms, ' '.join('%.2f' % h for h in hz))

# ---------------------------------------------------------------- VGM: (sample, bytes) in order; a third: the samples its bytes themselves wait
def vgm(events, total, clock=2000000, kind=0x10, tags=('Made up', 'a test', '2026'), other=(), dma=False, end=b'\x66', first=False, loop=None, ver=0x151):
	d, at, again = b'', 0, None
	for t, b, *own in events:
		while t > at:
			n = min(t - at, 65535)
			d += bytes([0x70 + n - 1]) if n <= 16 else b'\x61' + W(n)
			at += n
		if t == loop and again is None:		# played again from the first event at that time on
			again = len(d)
		d += b; at += sum(own)
	while total > at:
		d += b'\x61' + W(min(total - at, 65535)); at += min(total - at, 65535)
	d += end
	u = lambda s: s.encode('utf-16le') + b'\0\0'
	g = b''.join(u(s) for s in (tags[0], '', '', '', 'Atari ST', '', tags[1], '', tags[2], '', '')) if tags else b''
	g = b'Gd3 \0\1\0\0' + struct.pack('<I', len(g)) + g if tags else b''
	h = bytearray(256)
	body = g + d if first else d + g
	struct.pack_into('<4sII', h, 0, b'Vgm ', 252 + len(body), ver)
	struct.pack_into('<I', h, 0x14, 0 if not tags else 256 - 0x14 + (0 if first else len(d)))
	struct.pack_into('<I', h, 0x18, total)
	struct.pack_into('<I', h, 0x34, 256 - 0x34 + (len(g) if first else 0))
	struct.pack_into('<IB', h, 0x74, clock, kind)
	if again is not None:
		struct.pack_into('<II', h, 0x1C, 256 - 0x1C + (len(g) if first else 0) + again, total - loop)
	if dma:
		struct.pack_into('<I', h, 0x2C, 7670454)
	for at, v in other:
		struct.pack_into('<I', h, at, v)
	return bytes(h) + body
w = lambda r, v: bytes([0xA0, r, v])
tone = lambda ch, p, v=15: w(ch * 2, p & 255) + w(ch * 2 + 1, p >> 8) + w(8 + ch, v)
hz = lambda p, clock=2000000: clock / 16 / p
S = 44100
chord = [(0, w(7, 0x38) + tone(0, 284) + tone(1, 100, 11)), (S, tone(0, 142)), (2 * S, w(7, 0x3F) + w(8, 0) + w(9, 0))]
make('vgm/chord.vgm', vgm(chord, 3 * S), T(0, 100, 800, hz(284), hz(100), -hz(142)), T(0, 1050, 900, hz(142), hz(100)), T(0, 0, 1000, hz(284)), 'i Made up|a test, 2026|VGM YM2149|1|0|3|4', 'e 180')
make('vgm/chord.vgz', gzip.compress(vgm(chord, 3 * S, clock=1789772, kind=0), mtime=0), T(0, 100, 800, hz(284, 1789772), hz(100, 1789772)), 'i Made up|a test, 2026|VGM AY8910|1|0|3|4', 'e 180')
make('vgm/first.vgz', gzip.compress(vgm(chord, 3 * S, first=True), 1, mtime=0), T(0, 1050, 900, hz(142), hz(100)), 'i Made up|a test, 2026|VGM YM2149|1|0|3|4')
make('vgm/named.vgz', b'\x1f\x8b\x08\x1c\0\0\0\0\0\3\5\0extraa name\0a comment\0' + gzip.compress(vgm(chord, 3 * S, tags=None), 0, mtime=0)[10:], T(0, 100, 800, hz(284), hz(100)), 'i |||'.replace('|||', '||VGM YM2149|1|0|3|4'))		# stored blocks, all of gzip's fields
sid = [(0, w(7, 0x3F) + w(0, 1))] + [(int(k * S / 1024), w(8, 15 * (k & 1))) for k in range(2048)]		# a volume by a timer, 1,024 times a second: 512 Hz
make('vgm/sid.vgz', gzip.compress(vgm(sid, 2 * S), mtime=0), T(0, 100, 1500, 512, -1024))
sync = [(0, w(7, 0x3E) + tone(0, 400))] + [(int(k * S / 700), w(0x1E, 1)) for k in range(1400)]			# a tone started again 700 times a second: an edge each time too, 350 Hz
make('vgm/sync.vgm', vgm(sync, 2 * S), T(0, 100, 1500, 350, 1050, -hz(400)))
env = [(0, w(7, 0x3F) + w(11, 25) + w(12, 0) + w(13, 8) + w(8, 16)), (S, w(13, 10))]		# the envelope alone: 2 MHz / 256 / 25, and its double turn
make('vgm/env.vgm', vgm(env, 2 * S), T(0, 100, 800, 312.5, 625), T(0, 1050, 900, 156.25))
dma = [(0, w(7, 0x3E) + tone(0, 284, 12))] + [(k * 7, bytes([0x52, 0x2A, 128 + int(100 * math.sin(k / 63 * 2 * math.pi))])) for k in range(12600)]
make('vgm/dma.vgz', gzip.compress(vgm(dma, 2 * S, dma=True), mtime=0), T(0, 100, 1500, hz(284), 100, -200), 'i Made up|a test, 2026|VGM YM2149|1|0|4|3')
make('vgm/noend.vgm', vgm(chord, 3 * S, tags=None, end=b''), T(0, 100, 800, hz(284)), 'e 180')
others = b'\x4F\0\x50\x9F\x51\1\2\x55\0\0\x62\x63\x67\x66\0\5\0\0\0hello\x80\xB3\0\0\xC0\0\0\0\xD0\0\0\0\xE0\0\0\0\0\x90\0\0\0\0\x92\0\0\0\0\0\x94\0\x95\0\0\0\0\x30\0\x41\0\0'		# 62 and 63: 1,617 samples
make('vgm/others.vgm', vgm([(0, others)] + chord, 3 * S), T(0, 150, 800, hz(284), hz(100)), 'e 182')
for at, n in ((0x10, 'YM2413'), (0x30, 'YM2151'), (0x70, '32X PWM'), (0x80, 'Game Boy'), (0x9C, 'SCC')):
	make('vgm/x%02x.vgm' % at, vgm(chord, S, clock=0, other=((at, 3579545),)), 'i refused: VGM: %s, not played' % n)
	make('vgm/y%02x.vgm' % at, vgm(chord, S, other=((at, 3579545),)), 'i refused: VGM: %s, not played' % n)
make('vgm/none.vgm', vgm(chord, S, clock=0), 'i refused: VGM: no chip the cart has')
make('vgm/two.vgm', vgm(chord, S, clock=0x40000000 | 1789772), 'i refused: VGM: two AY8910, not played')
make('vgm/junk.vgm', wild, 'i refused: Not a VGM file'); make('vgm/short.vgm', b'Vgm ', 'i refused: VGM: cut short'); make('vgm/empty.vgz', b'', 'i refused: VGM: cut short')
make('vgm/clock.vgm', vgm(chord, S, clock=1), 'i refused: VGM: no such clock')
for i, (at, v) in enumerate(((0x34, 0xFFFFFFF0), (0x34, 1), (0x14, 0xFFFFFF00), (0x14, 0x40), (0x18, 0xFFFFFFFF), (0x18, 0))):
	b = bytearray(vgm(chord, S)); struct.pack_into('<I', b, at, v); make('vgm/lie%d.vgm' % i, bytes(b)); make('vgm/lie%d.vgz' % i, gzip.compress(bytes(b), mtime=0))
z = gzip.compress(vgm(dma, 2 * S), mtime=0)
make('vgm/spoilt.vgz', z[:200] + bytes(300) + z[500:]); make('vgm/type3.vgz', z[:10] + b'\7' + wild); make('vgm/ones.vgz', z[:10] + b'\xFF' * 4000)
make('vgm/block.vgm', vgm([(0, b'\x67\x66\0\xFF\xFF\xFF\xFF')], S)); make('vgm/still.vgm', vgm(chord, S)[:256] + w(8, 15) * 200000)		# a list with no time in it
make('vgm/bomb.vgz', gzip.compress(vgm(chord, S)[:256] + w(8, 15) * 20000000, 1, mtime=0))		# ... of 60 MB: a field takes 8,192 of them and goes on
make('vgm/skip.vgm', vgm([(0, b'\x67\x66\0' + struct.pack('<I', 100000) + bytes(100000))] + chord, 3 * S), T(0, 400, 700, hz(284), hz(100)))	# samples passed over: 13 fields
make('vgm/loop.vgm', vgm(chord[:2] + [(2 * S, tone(0, 200))], 3 * S, loop=S), T(0, 1100, 850, hz(142), hz(100)), T(0, 3100, 850, hz(142), hz(100)), T(0, 6100, 850, hz(200), hz(100)), 'i Made up|a test, 2026|VGM YM2149|1|0|3|6')

# ---------------------------------------------------------------- VGM: the Mega Drive's YM2612, the Master System's SN76489
SN, FM = 3579545, 7670454
def sega(events, total, sn=SN, fm=FM, other=(), **k):
	return vgm(events, total, clock=0, other=((0x0C, sn), (0x2C, fm), *other), **k)
def ps(ch, p, v=0):					# a tone of the PSG's, v 0 loud to 15 off
	return bytes([0x50, 0x80 | ch << 5 | p & 15, 0x50, p >> 4, 0x50, 0x90 | ch << 5 | v])
psz = lambda p: SN / 32 / p
f2 = lambda ch, r, v: bytes([0x52 + ch // 3, r + ch % 3, v])
fkey = lambda ch, on=15: bytes([0x52, 0x28, on << 4 | ch % 3 | ch // 3 << 2])
def fm(ch, hertz, tl=(127, 127, 127, 0), alg=7, fb=0, mul=(1, 1, 1, 1), pan=0xC0, key=True):		# a channel's sound and note: its operators in the registers' order, 1 3 2 4
	b, n = 1, hertz * 2 ** 20 / (FM / 144)
	while n >= 2048: n /= 2; b += 1
	n = round(n); d = fkey(ch, 0) + f2(ch, 0xB0, fb << 3 | alg) + f2(ch, 0xB4, pan)
	for o in range(4):
		d += b''.join(f2(ch, r + o * 4, v) for r, v in ((0x30, mul[o]), (0x40, tl[o]), (0x50, 31), (0x60, 0), (0x70, 0), (0x80, 15)))
	return d + f2(ch, 0xA4, b << 3 | n >> 8) + f2(ch, 0xA0, n & 255) + (fkey(ch) if key else b'')
def three(z, ext, snd, **k):		# as .vgm and .vgz
	make('vgm/%s.vgm' % ext, z, *snd); make('vgm/%s.vgz' % ext, gzip.compress(z, k.get('level', 9), mtime=0), *snd)
beg = b'\x50\x9F\x50\xBF\x50\xDF\x50\xFF'
psg = [(0, beg + ps(0, 254) + ps(1, 101, 2) + ps(2, 0, 3)), (S, ps(0, 127)), (2 * S, beg)]		# (the third one's period 0: no tone)
three(sega(psg, 3 * S, fm=0), 'sms', (T(0, 100, 800, psz(254), psz(101), -psz(127)), T(0, 1050, 900, psz(127), psz(101)), T(0, 0, 1000, psz(254)), 'i Made up|a test, 2026|VGM SN76489|1|0|1|4', 'e 180'))
make('vgm/fmpac.vgm', sega([(0, b'\x51\x30\x10' * 9)] + psg, 3 * S, fm=0, other=((0x10, SN),)), T(0, 100, 800, psz(254), psz(101)))		# the YM2413 beside it: without
make('vgm/noise.vgm', sega([(0, beg + b'\x50\xE0\x50\xF0'), (S, b'\x50\xE1'), (2 * S, ps(2, 60, 15) + b'\x50\xE3'), (3 * S, b'\x50\xE4')], 4 * S, fm=0), T(0, 100, 850, SN / 8192), T(0, 1100, 850, SN / 16384), T(0, 2100, 850, SN / 32 / 16 / 60))		# its short turn, 16 steps, at three speeds; then white (run_ay.sh sega)
make('vgm/gg.vgm', sega([(0, beg + b'\x4F\xFE' + ps(0, 254) + ps(1, 101)), (S, b'\x4F\xEE')], 2 * S, fm=0), T(0, 100, 850, psz(254), psz(101)), T(0, 1100, 850, -psz(254), psz(101)))		# the Game Gear's sides
notes = (262, 330, 392, 523, 659, 784)
md = [(0, beg + b''.join(fm(c, h) for c, h in enumerate(notes)) + ps(0, 101)), (S, b''.join(fm(c, h * 1.5) for c, h in enumerate(notes))), (2 * S, beg + b''.join(fkey(c, 0) for c in range(6)))]
three(sega(md, 3 * S), 'md', (T(0, 100, 800, *notes, psz(101)), T(0, 1050, 900, *(h * 1.5 for h in notes), psz(101), -262), 'i Made up|a test, 2026|VGM YM2612+PSG|1|0|8|4', 'e 180'))
make('vgm/fm.vgz', gzip.compress(sega(md, 3 * S, sn=0), mtime=0), T(0, 100, 800, *notes, -psz(101)), 'i Made up|a test, 2026|VGM YM2612|1|0|7|4')
make('vgm/old.vgm', sega(md, 3 * S, fm=0, other=((0x10, FM),), ver=0x101)[:0x34] + bytes(12) + sega(md, 3 * S, fm=0, tags=None)[256:], T(0, 100, 800, *notes, psz(101)))		# version 1.01: the clock in the YM2413's place, the list at 40h
make('vgm/algs.vgm', sega([(k * S // 2, fm(c, 300 + 10 * c, tl=(40, 40, 40, 20), alg=k, fb=k & 7, mul=(1, 2, 3, 1), key=True)) for k in range(8) for c in range(6)], 4 * S), *(T(0, k * 500 + 100, 380, 300) for k in range(8)))
own = [(0, beg + fm(2, 400, tl=(0, 0, 0, 0)) + b'\x52\x27\x40' + b''.join(bytes([0x52, r + 4, 0x20 | n >> 8, 0x52, r, n & 255]) for r, n in ((0xA9, 700), (0xA8, 900), (0xAA, 1100))))]
fnz = lambda n: n * 8 * (FM / 144) / 2 ** 20
make('vgm/three.vgm', sega(own, S), T(0, 100, 850, 400, fnz(700), fnz(900), fnz(1100)))			# the third channel's own notes
make('vgm/sides.vgm', sega([(0, beg + fm(0, 300, pan=0x80) + fm(1, 410, pan=0x40) + fm(2, 520, pan=0))], S), T(0, 100, 850, 300, 410, -520))
# the DAC: 63 samples a turn at 11,025 a second, 175 Hz; by $8n; by a stream
wav = lambda per, n: bytes(128 + int(100 * math.sin(i / per * 2 * math.pi)) for i in range(n))
data = lambda b, n=None, t=0: b'\x67\x66' + bytes([t]) + struct.pack('<I', len(b) if n is None else n) + b
D4 = lambda v: struct.pack('<I', v)
on = b'\x52\x2B\x80'
drums = [(0, beg + data(wav(63, 6300)) + data(b'other' * 9, t=2) + data(wav(21, 6300)) + on + ps(0, 101, 6)), (100, b'\xE0' + D4(0) + b'\x84' * 12600, 50400)]		# (from one block into the next)
make('vgm/pcm.vgm', sega(drums, 50500), T(0, 50, 480, 175, psz(101)), T(0, 640, 450, 525, psz(101)), 'i Made up|a test, 2026|VGM YM2612+PSG|1|0|8|2')
stream = lambda k, f: b'\x90' + bytes([k, 2, 0, 0x2A]) + b'\x91' + bytes([k, 0, 1, 0]) + b'\x92' + bytes([k]) + D4(f)
streams = [(0, beg + data(wav(63, 6300)) + data(wav(21, 6300)) + on + stream(0, 11025) + b'\x90\1\0\0\x50\x93\0' + D4(0) + b'\x81' + D4(6300)), (S // 2, b'\x93\1' + D4(6300) + b'\1' + D4(100)), (S, b'\x95\0\1\0\1'), (2 * S, b'\x92\0' + D4(22050)), (3 * S, b'\x94\0'), (4 * S, b'\x93\0' + D4(0) + b'\x02' + D4(500)), (5 * S, b'\x93\0' + D4(6300 + 63) + b'\3' + D4(0))]
make('vgm/stream.vgm', sega(streams, 6 * S), T(0, 50, 900, 175), T(0, 1050, 900, 525), T(0, 2050, 900, 1050), T(0, 3050, 900, -175, -525, -1050), T(0, 4050, 400, 350), T(0, 4550, 400, -350), T(0, 5030, 240, 1050), T(0, 5330, 600, -1050))		# (on, off, faster, stopped; for half a second; to the end)
make('vgm/samples.vgz', gzip.compress(sega(streams, S), mtime=0), 'i refused: VGZ with samples: unpack to VGM'); make('vgm/late.vgz', gzip.compress(sega(md + [(2 * S, data(b'x'))], 3 * S), mtime=0), 'i refused: VGZ with samples: unpack to VGM')
make('vgm/foreign.vgz', gzip.compress(sega([(0, data(bytes(9000), t=4))] + md, 3 * S), mtime=0), T(0, 200, 700, *notes))
# the loop: a tone through it, another one in turns; the .vgz's begins in the midst of its one block
turns = [(0, beg + fm(0, 300) + ps(0, 101)), (S, fm(1, 500)), (2 * S, fm(1, 700))] + [(2 * S + k * 441, f2(2, 0x40, k)) for k in range(100)]
snd = T(0, 1100, 850, 300, 500, psz(101), -700), T(0, 2600, 800, 300, psz(101)), T(0, 3100, 850, 300, 500, psz(101), -700), T(0, 4100, 850, 300, 700, psz(101), -500), T(0, 7100, 850, 300, 500, psz(101), -700), 'i Made up|a test, 2026|VGM YM2612+PSG|1|0|8|6'
three(sega(turns, 3 * S, loop=S), 'again', snd); make('vgm/again0.vgz', gzip.compress(sega(turns, 3 * S, loop=S), 0, mtime=0), *snd)
long = [(k * 441, f2(2, 0x40, k * 77 & 127) + f2(4, 0x30 + (k & 3) * 4, k * 31 & 127)) for k in range(3000)]		# 30 s, 36K: more than the window
three(sega(sorted([(0, beg), (29 * S, fm(0, 300)), (30 * S, fm(0, 500))] + [(t + S, b) for t, b in long], key=lambda e: e[0]), 31 * S, loop=S * 29), 'far', (T(0, 29100, 850, 300), T(0, 30100, 850, 500), T(0, 31100, 850, 300), T(0, 32100, 850, 500)))
make('vgm/drumloop.vgm', sega([(0, beg + on), (S, data(wav(63, 6300)) + b'\xE0' + D4(0) + b'\x84' * 6300, 25200)], S + 25200, loop=S), T(0, 1050, 450, 175), T(0, 1620, 450, 175), T(0, 5100, 400, 175))		# a block inside it: read once
for i, (at, v) in enumerate(((0x1C, 0xFFFFFFF0), (0x1C, 0x10), (0x1C, 0x7FFFFFFF), (0x20, 0), (0x20, 0xFFFFFFFF), (0x34, 0xFFFF), (0x18, 0), (0x0C, SN | 1 << 31))):
	b = bytearray(sega(turns, 3 * S, loop=S)); struct.pack_into('<I', b, at, v); make('vgm/out%d.vgm' % i, bytes(b), *(['e 180'] if at == 0x1C or v == 0 and at == 0x20 else [])); make('vgm/out%d.vgz' % i, gzip.compress(bytes(b), mtime=0))
make('vgm/longer.vgm', sega([(0, beg + ps(0, 101) + data(b'x' * 100, 0x7FFFFFFF) + b'\xE0\xFF\xFF\xFF\xFF' + b'\x81' * 500, 500)], S)); make('vgm/longer1.vgm', sega([(0, beg + data(b'', 0xFFFFFFFF, 0x40))], S))
make('vgm/blocks.vgm', sega([(0, data(b'x') * 5000 + on + b'\xE0' + D4(4000) + b'\x81' * 9000, 9000)], S)); b = bytearray(sega([(0, beg + ps(0, 101)), (S, b'')], S, loop=S)); struct.pack_into('<I', b, 0x20, 1); make('vgm/idle.vgm', bytes(b), T(0, 1500, 900, psz(101))); make('vgm/idle.vgz', gzip.compress(bytes(b), mtime=0), T(0, 1500, 900, psz(101)))		# a loop with no time in it: its tone stays
make('vgm/busy.vgm', sega([(0, fkey(0) * 300000)], S)); make('vgm/busy.vgz', gzip.compress(sega([(0, fkey(0) * 5000000)], S), 1, mtime=0)); make('vgm/busy1.vgm', sega([(0, b'\x67\x66\0\1\0\0\0\x99' + stream(0, 0xFFFFFFFF) + b'\x93\0' + D4(0) + b'\x83' + bytes(4)), (0, stream(0, 0))], S))
make('vgm/fast.vgm', sega([(0, beg + ps(0, 1) + ps(1, 2) + ps(2, 2) + b'\x50\xE3\x50\xF0')], S, sn=4000000))
def hard(alg, k):		# the most a field can ask of the chips and still be music: all 24 operators heard, their envelopes moving, both of the LFO's, a write to each channel k times a field, the PSG at 12 kHz, a stream
	d = [(0, beg + b'\x52\x22\x0C' + data(wav(21, 63000)) + b''.join(fm(c, 200 + 90 * c, tl=(20, 20, 20, 10), alg=alg, fb=5) + b''.join(f2(c, r + o * 4, v) for o in range(4) for r, v in ((0x60, 0x9F), (0x70, 31), (0x80, 0x1F))) + f2(c, 0xB4, 0xF5) for c in range(6)) + b''.join(ps(c, 8 + c) for c in range(3)) + b'\x50\xE4\x50\xF0' + stream(0, 22050) + b'\x93\0' + D4(0) + b'\x81' + D4(63000))]
	return d + [(i * 735 // k, b''.join(f2(c, 0x40, 20 + i % 4) + (f2(c, 0xA4, 0x22 + i % 3) + f2(c, 0xA0, i * 37 & 255) + fkey(c, 0) + fkey(c) if i % k == 0 else b'') for c in range(6)) + ps(i % 3, 8 + i % 5)) for i in range(1, 60 * k)]
make('vgm/worst.vgm', sega(hard(5, 6), S)); make('vgm/worst1.vgm', sega(hard(0, 2), S))
make('vgm/busy2.vgm', sega(hard(5, 2)[:1] + [(i, f2(i % 6, 0x40, i & 15) + f2((i + 3) % 6, 0x44, i & 15)) for i in range(1, S)], S))		# every sample two channels to stop at
for n, d in (('wild', b'\xE0\xF0\xFF\xFF\xFF' + b'\x81' * 90 + b'\xE0\0\0\0\x80' + b'\x81' * 90), ('wild1', stream(0, 8000) + b'\x93\0' + D4(0xFFFFFF00) + b'\1' + D4(0x7FFFFFFF))):		# samples where there are none
	three(sega([(0, beg + on + d + bytes(range(1, 48)) * 400)], S), n, ())
make('vgm/s2.vgm', sega(md, S, sn=SN | 1 << 30), 'i refused: VGM: two SN76489, not played'); make('vgm/f2.vgm', sega(md, S, fm=FM | 1 << 30), 'i refused: VGM: two YM2612, not played')
make('vgm/ayps.vgm', vgm(chord, S, other=((0x0C, SN),)), 'i refused: VGM: AY8910+SN76489, not played'); make('vgm/cd.vgm', sega(md, S, other=((0x6C, 12500000),)), 'i refused: VGM: RF5C164, not played')
make('vgm/slow.vgm', sega(md, S, fm=99), 'i refused: VGM: no such clock'); make('vgm/quick.vgm', sega(md, S, sn=9000000), 'i refused: VGM: no such clock')

# ---------------------------------------------------------------- -lh5-, for YM and VTX
def huff(freq, most=16):		# code lengths, and the codes
	use = [i for i, f in enumerate(freq) if f]
	while True:
		h = [(freq[i], i, (i,)) for i in use]; heapq.heapify(h); ln = [0] * len(freq)
		while len(h) > 1:
			a, b = heapq.heappop(h), heapq.heappop(h)
			for i in a[2] + b[2]:
				ln[i] += 1
			heapq.heappush(h, (a[0] + b[0], min(a[1], b[1]), a[2] + b[2]))
		if max(ln) <= most:
			break
		freq = [(f + 1) // 2 for f in freq]
	code, c = {}, 0
	for n in range(1, 17):
		for i, l in enumerate(ln):
			if l == n:
				code[i] = format(c, '0%db' % n); c += 1
		c <<= 1
	return ln, code
def lh5(d):
	toks, i, last = [], 0, {}
	while i < len(d):
		best, k = 0, last.get(d[i:i + 3])
		if k is not None and i - k <= 8191:
			while best < 256 and i + best < len(d) and d[k + best] == d[i + best]:
				best += 1
		n = best if best > 2 else 1
		toks.append((best + 253, i - k - 1) if best > 2 else (d[i], None))
		for j in range(i, i + n):
			last[d[j:j + 3]] = j
		i += n
	o = []
	def short(ln, bits, gap, n):
		while n and not ln[n - 1]:
			n -= 1
		o.append(format(n, '0%db' % bits)); i = 0
		while i < n:
			o.append(format(ln[i], '03b') if ln[i] < 7 else '111' + '1' * (ln[i] - 7) + '0'); i += 1
			if i == gap:
				k = 0
				while k < 3 and i < n and not ln[i]:
					k += 1; i += 1
				o.append(format(k, '02b'))
	for b in range(0, len(toks), 20000):
		t = toks[b:b + 20000]; fc, fp = [0] * 510, [0] * 14
		for c, p in t:
			fc[c] += 1
			if p is not None:
				fp[p.bit_length()] += 1
		lc, cc = huff(fc)
		n, r, i = max(i for i in range(510) if fc[i]) + 1, [], 0
		while i < n:			# the lengths, runs of zeros short
			k = 0
			while i + k < n and not lc[i + k]:
				k += 1
			if k >= 20: r.append((2, format(k - 20, '09b')))
			elif k >= 3: k = min(k, 18); r.append((1, format(k - 3, '04b')))
			elif k: r.append((0, '')); k = 1
			else: r.append((lc[i] + 2, '')); k = 1
			i += k
		ft = [0] * 19
		for c, _ in r:
			ft[c] += 1
		o.append(format(len(t), '016b'))
		if sum(map(bool, ft)) == 1:
			o.append('00000' + format(ft.index(max(ft)), '05b')); ct = {ft.index(max(ft)): ''}
		else:
			lt, ct = huff(ft); short(lt, 5, 3, 19)
		if sum(map(bool, fc)) == 1:
			o.append('0' * 9 + format(fc.index(max(fc)), '09b')); cc = {fc.index(max(fc)): ''}
		else:
			o.append(format(n, '09b')); o += [ct[c] + x for c, x in r]
		if sum(map(bool, fp)) < 2:
			o.append('0000' + format(fp.index(max(fp)), '04b')); cp = {fp.index(max(fp)): ''}
		else:
			lp, cp = huff(fp); short(lp, 4, -1, 14)
		for c, p in t:
			o.append(cc[c])
			if p is not None:
				n = p.bit_length(); o.append(cp[n] + (format(p - (1 << n - 1), '0%db' % (n - 1)) if n > 1 else ''))
	s = ''.join(o); s += '0' * (-len(s) % 8)
	return int(s, 2).to_bytes(len(s) // 8, 'big') if s else b''
def lha(d, name=b'TUNE.BIN', level=0):
	z = lh5(d); m = b'-lh5-' + struct.pack('<IIIBB', len(z), len(d), 0, 32, level)
	if level == 2:
		h = m[:5] + struct.pack('<IIIBB', len(z), len(d), 0, 32, 2) + W(0) + b'U' + W(len(name) + 3) + b'\1' + name + W(0)
		return W(len(h) + 2) + h + z + b'\0'
	h = m + bytes([len(name)]) + name + W(0) + (b'U' + W(7) if level else b'')
	return bytes([len(h), sum(h) & 255]) + h + (b'\0abcd' + W(0) if level else b'') + z + b'\0'

# ---------------------------------------------------------------- YM and VTX: frames of 14 or 16 registers
def frame(p=(0, 0, 0), v=(0, 0, 0), mix=0x38, e=(0, 255), more=(0, 0), noise=0):
	return [p[0] & 255, p[0] >> 8, p[1] & 255, p[1] >> 8, p[2] & 255, p[2] >> 8, noise, mix, *v, e[0] & 255, e[0] >> 8, e[1], *more]
cols = lambda fr, n: bytes(f[r] for r in range(n) for f in fr)
def ym56(fr, v=b'6', mixed=True, drums=(), clock=2000000, rate=50, flags=0, names=b'Made up\0a test\0no comment\0'):
	d = b'YM' + v + b'!LeOnArD!' + B4(len(fr)) + B4(flags | mixed) + struct.pack('>HIHIH', len(drums), clock, rate, 0, 0)
	return d + b''.join(B4(len(x)) + x for x in drums) + names + (cols(fr, 16) if mixed else bytes(b for f in fr for b in f)) + b'End!'
two = [frame((284, 100, 0), (15, 11, 0))] * 50 + [frame((142, 100, 0), (15, 11, 0))] * 50
heard = T(0, 100, 850, hz(284), hz(100)), T(0, 1100, 850, hz(142), hz(100))
make('ay/ym3.ym', b'YM3!' + cols(two, 14), *heard, 'i ||YM3 YM2149|1|0|3|3', 'e 120')
make('ay/ym3b.ym', lha(b'YM3b' + cols(two, 14) + b'\0\0\0\0', b'NINECHARS'), *heard)			# (its first byte is $1F, as gzip's)
make('ay/ym5.ym', lha(ym56(two, b'5'), level=1), *heard, 'i Made up|a test|YM5 YM2149|1|0|3|3', 'e 120')
make('ay/ym6.ym', lha(ym56(two), b'A LONGER NAME.BIN', 2), *heard, 'i Made up|a test|YM6 YM2149|1|0|3|3')
make('ay/frames.ym', ym56(two, mixed=False, clock=1000000, rate=100), T(0, 50, 420, hz(284, 1e6)), T(0, 550, 400, hz(142, 1e6)), 'e 60')
make('ay/sid.ym', lha(ym56([[*frame((0, 0, 0), (13, 0, 0), 0x3F)[:1], 0x10, *frame((0, 0, 0), (13, 0, 0), 0x3F)[2:6], 7 << 5, *frame((0, 0, 0), (13, 0, 0), 0x3F, more=(12, 0))[7:]]] * 100)), T(0, 100, 1700, 512, -1024))		# the timer: 2,457,600 / 200 / 12 a second
drum = bytes(255 * (i >> 3 & 1) for i in range(8192))
f0, f1 = frame((200, 0, 0), (0, 12, 0), 0x3F), frame((0, 100, 0), (0, 12, 0), 0x3D)
f0[8], f0[1], f0[6], f0[14] = 0, 0x50, 5 << 5, 0; f0[14] = 3								# voice A plays drum 0 at 2,457,600 / 64 / 3 = 12,800: a wave in 16
make('ay/drum.ym', lha(ym56([f0] + [f1] * 99, drums=(drum, drum[:100]))), T(0, 50, 550, 800), T(0, 800, 900, hz(100), -800))
make('ay/drum4.ym', ym56([f0] + [f1] * 99, drums=(bytes(b >> 4 for b in drum),), flags=4), T(0, 50, 550, 800))
g = frame((0, 0, 0), (16, 0, 0), 0x3F, (6000, 8)); g[8] = 16; buzz = [g[:]] + [g[:] for _ in range(99)]
for f in buzz:
	f[1], f[6], f[14], f[8], f[13] = 0xD0, 7 << 5, 48, 8, 255									# the envelope's shape, 8, again 256 times a second
buzz[0][13] = 8
v2 = [f[:] for f in buzz]
make('ay/buzz.ym', lha(ym56(v2)))
def vtx(fr, kind=b'ay', clock=1773400, rate=50):
	return kind + b'\1' + W(0) + struct.pack('<IBHI', clock, rate, 2026, len(fr) * 14) + b'Made up\0a test\0from\0tracker\0comment\0' + lh5(cols(fr, 14))
make('ay/two.vtx', vtx(two), T(0, 100, 850, hz(284, 1773400), hz(100, 1773400)), T(0, 1100, 850, hz(142, 1773400)), 'i Made up|a test|VTX AY8910|1|0|3|3', 'e 120')
make('ay/noise.vtx', vtx([frame((0, 0, 0), (12, 0, 0), 0x37, noise=i % 32) for i in range(300)], b'ym', 2000000, 60), 'i Made up|a test|VTX YM2149|1|0|3|6')
for n, m in ((b'YM2!', 'YM2, not played'), (b'YM4!', 'YM4, not played'), (b'YMTr', 'YM Tracker, not played'), (b'YMT1', 'YM Tracker, not played'), (b'MIX1', 'YM: Digimix, not played')):
	make('ay/%s.ym' % n[:4].decode().replace('!', ''), n + b'LeOnArD!' + wild, 'i refused: ' + m); make('ay/p%s.ym' % n[:4].decode().replace('!', ''), lha(n + b'LeOnArD!' + wild), 'i refused: ' + m)
make('ay/rows.ym', lha(ym56(two, mixed=False)), 'i refused: YM: packed, but by frames'); make('ay/lh0.ym', lha(b'YM3!').replace(b'-lh5-', b'-lh0-'), 'i refused: YM: packed another way')
make('ay/clock.ym', ym56(two, clock=99), 'i refused: YM: no such clock'); make('ay/rate.ym', ym56(two, rate=0), 'i refused: YM: no such clock')
z = lha(ym56(two * 20, drums=(drum,)))
make('ay/cut.ym', z[:len(z) - 40], 'i refused: YM: cut short'); make('ay/short.ym', ym56(two)[:-300], 'i refused: YM: cut short')
make('ay/spoilt.ym', z[:300] + bytes(100) + z[400:]); make('ay/ones.ym', z[:40] + b'\xFF' * 2000); make('ay/zeros.ym', z[:32] + bytes(3000))
b = bytearray(ym56(two)); b[12:16] = b'\xFF' * 4; make('ay/lie0.ym', bytes(b), 'i refused: YM: cut short'); make('ay/lie1.ym', lha(bytes(b)), 'i refused: YM: cut short')
b = bytearray(ym56(two)); b[20:22] = b'\xFF\xFF'; make('ay/lie2.ym', bytes(b)); make('ay/lie3.ym', lha(bytes(b))); b[20:22] = b'\0\1'; b[34:38] = b'\xFF' * 4; make('ay/lie4.ym', bytes(b), 'i refused: YM: too much for the RAM')
make('ay/lie5.vtx', vtx(two)[:9] + b'\xFF' * 4 + vtx(two)[13:]); make('ay/lie6.vtx', b'ay' + wild); make('ay/big.ym', lha(b'YM3!' + b''.join(struct.pack('<I', (i * i * 2654435761 ^ i * 40503) & 0xFFFFFFFF) for i in range(28000))), 'i refused: YM: too much for the RAM')
make('ay/huge.ym', bytearray(ym56([frame()] * 10)[:0]) + b'YM6!LeOnArD!' + B4(100) + B4(1) + struct.pack('>HIHIH', 0, 4000000, 1000, 0, 0) + b'\0\0\0' + bytes([0xFF] * 1600))

# ---------------------------------------------------------------- PT3: table 1 (Sound Tracker's), 50 frames a second, 3 a row
ST = {33: 568, 36: 479, 45: 284, 57: 142}		# (periods of the notes used)
def pt3(chans, positions=(0,), loop=0, ver=b'6', delay=3, title=b'Made up', author=b'a test', samples=((0, ((1, 0x8F, 0),)),), ornaments=((0, (0,)),)):
	h = (b'ProTracker 3.' + ver + b' compilation of ' + title.ljust(32) + b' by ' + author.ljust(32) + b' ').ljust(99)[:99] + bytes([1, delay, len(positions), loop])
	p = b'' ; base = 201 + len(positions) + 1; n = len(chans) // 3
	ptr, o = [], base + len(chans) * 2
	for c in chans:
		ptr.append(o); o += len(c); p += c
	sp, op, tail = [0] * 32, [0] * 16, b''
	for i, (l, s) in enumerate(samples):
		sp[i + 1] = o + len(tail); tail += bytes([l, len(s)]) + b''.join(bytes([a, b]) + W(t) for a, b, t in s)
	for i, (l, s) in enumerate(ornaments):
		op[i] = o + len(tail); tail += bytes([l, len(s)]) + bytes(v & 255 for v in s)
	for i in range(1, 16):
		op[i] = op[i] or op[0]
	return h + W(base) + b''.join(map(W, sp)) + b''.join(map(W, op)) + bytes(q * 3 for q in positions) + b'\xFF' + b''.join(map(W, ptr)) + p + tail
note = lambda n, rows, before=b'': before + b'\xB1' + bytes([rows, 0x50 + n])
quiet = b'\xB1\x40\xC0\0'
zx = lambda p: hz(p, 1773400)
a = note(45, 32, b'\xD1\xCF\x40') + note(57, 32) + b'\0'
b = note(33, 64, b'\xD1\xCB\x40') + b'\0'
one = pt3([a, b, quiet])
heard = T(0, 100, 1700, zx(ST[45]), zx(ST[33])), T(0, 2050, 1700, zx(ST[57]), zx(ST[33]))
make('ay/one.pt3', one, *heard, 'i Made up|a test|PT3 AY8910|1|0|3|65535', 'e 231')
make('ay/loop.pt3', pt3([a, b, quiet, note(36, 64, b'\xD1\xCF\x40') + b'\0', quiet, quiet], (0, 1), 1), *heard, T(0, 4000, 1000, zx(ST[36])), 'e 461')
ts = pt3([note(36, 64, b'\xD1\xCF\x40') + b'\0', quiet, quiet])
make('ay/two.pt3', one + ts + b'PT3!' + W(len(one)) + b'PT3!' + W(len(ts)) + b'02TS', *heard, T(0, 100, 1700, zx(ST[36]), zx(ST[45])), 'i Made up|a test|PT3 2 x AY8910|1|0|6|65535')
make('ay/three.pt3', one * 3 + b'PT3!' + W(len(one)) + b'PT3!' + W(len(one)) + b'PT3!' + W(len(one)) + b'03TS', 'i refused: PT3: three chips, not played')
make('ay/all.pt3', pt3([b'\xD1\xCF\x41\xB1\x10' + b'\x50\x01\x02\x05\0' + b'\x74\x02\x01\x20\0\x05\0' + b'\x60\x05\2\3' + b'\x18\x01\x40\2\x60\x08\1\4\0' + b'\xBC\0\x80\x60\3\0' + b'\x60\x09\4' + b'\0', b'\xF1\2\x3F\xB1\1' + bytes(range(0x50, 0x90)) + b'\0', b'\x10\2\xB1\2' + bytes(range(0x60, 0x80)) + b'\0'], samples=((0, ((1, 0x8F, 0), (0xC0, 0x4F, 1), (0x3E, 0x2F, -3))),), ornaments=((0, (0,)), (1, (0, 4, 7, -5)))))		# every effect, noise, both envelopes
nil = b'Not a YM, VTX, PT3, AY or KSS'.decode()
make('ay/junk.pt3', wild, 'i refused: ' + nil); make('ay/empty.ym', b'', 'i refused: ' + nil); make('ay/half.pt3', one[:150], 'i refused: ' + nil)
for i, (at, v) in enumerate(((103, W(300)), (105 + 2, W(0xFFFF)), (169, W(0xFFFE)), (201, b'\xFE'), (102, b'\xF0'), (201, b'\0' * 60))):
	make('ay/lie%d.pt3' % i, one[:at] + v + one[at + len(v):])
make('ay/still.pt3', pt3([b'\xD1' * 30000, quiet, quiet])); make('ay/noends.pt3', pt3([b'\1' * 40, b'\2' * 40, b'\x09' * 9]) + b'\1' * 60000)

# ---------------------------------------------------------------- Z80: a routine that plays p for 25 calls, q for 25, and so on
zxw = lambda r, v: b'\x01\xFD\xFF\x3E' + bytes([r]) + b'\xED\x79\x06\xBF\x3E' + bytes([v & 255]) + b'\xED\x79'
def cpc(r, v):
	return b''.join(b'\x01' + W(x) + b'\xED\x49' for x in (0xF400 | r, 0xF6C0, 0xF600, 0xF400 | v & 255, 0xF680, 0xF600))
msx = lambda r, v: b'\x3E' + bytes([r]) + b'\xD3\xA0\x3E' + bytes([v & 255]) + b'\xD3\xA1'
per = lambda wr, p, ch=0: wr(ch * 2, p) + wr(ch * 2 + 1, p >> 8)
start = lambda wr, p: wr(7, 0x3E) + per(wr, p) + wr(8, 15) + b'\xC9'
RAM = 0xE000
def turn(org, one, two, n=25):		# RAM: the count, which
	h = b'\x21' + W(RAM) + b'\x34\x7E\xFE' + bytes([n + 1]) + b'\xD8\x36\1\x23\x7E\xEE\1\x77'		# LD HL,RAM; INC (HL); LD A,(HL); CP n+1; RET C; LD (HL),1; INC HL; LD A,(HL); XOR 1; LD (HL),A
	return h + b'\xCA' + W(org + len(h) + 3 + len(two) + 1) + two + b'\xC9' + one + b'\xC9'			# JP Z
def ayfile(songs, author=b'a test', first=0):		# songs: name, length, registers, stack, init, play, blocks (address, bytes)
	o = bytearray(b'ZXAYEMUL\0\3' + bytes(6) + bytes([len(songs) - 1, first, 0, 0]))
	def rel(at, to): o[at:at + 2] = struct.pack('>h', to - at)
	def add(b): o.extend(b); return len(o) - len(b)
	rel(12, add(author + b'\0')); rel(14, add(b'\0')); rel(18, add(bytes(4 * len(songs)))); s = len(o) - 4 * len(songs)
	for i, (name, length, regs, sp, init, play, blocks) in enumerate(songs):
		rel(s + i * 4, add(name + b'\0')); d = add(bytes(4) + struct.pack('>HHH', length, 0, regs) + bytes(4)); rel(s + i * 4 + 2, d)
		rel(d + 10, add(struct.pack('>HHH', sp, init, play))); l = add(b''.join(struct.pack('>HHH', a, len(b), 0) for a, b in blocks) + b'\0\0'); rel(d + 12, l)
		for k, (a, b) in enumerate(blocks):
			at = add(b); at < 32000 or sys.exit('too far'); rel(l + k * 6 + 4, at)
	return bytes(o)
P, Q = 222, 111
play = turn(0x8100, per(zxw, P), per(zxw, Q))
song = lambda name, wr, extra=b'': (name, 500, 0x1234, 0xC000, 0x8000, 0x8100, [(0x8000, extra + start(wr, P)), (0x8100, turn(0x8100, per(wr, P), per(wr, Q)))])
heard = T(0, 60, 400, zx(P), -zx(Q)), T(0, 560, 400, zx(Q)), T(0, 5060, 400, zx(P)), T(0, 5560, 400, zx(Q))		# ten seconds of 50.02 calls
make('ay/three.ay', ayfile([song(b'Made up', zxw), (b'By itself', 0, 0, 0xC000, 0x8000, 0, [(0x8000, start(zxw, P)[:-1] + b'\x3E\xFE\xED\x47\xED\x5E\xFB\x76\xCD\0\x81\x18\xFA'), (0x8100, play), (0xFEFF, W(0x9000)), (0x9000, b'\xFB\xC9')]),
	(b'Beeps', 0, 0, 0xC000, 0x8000, 0, [(0x8000, b'\xF3\x3E\x10\xD3\xFE\xEE\x10\x06\0\x10\xFE\x18\xF6')])], first=0), *heard, *(h.replace('t 0', 't 1', 1) for h in heard),
	T(2, 100, 1000, 3546800 / 2 / (11 + 7 + 7 + 255 * 13 + 8 + 12)), 'i |a test|AY Z80|3|0|4|0')		# (1: init never comes back, it has the interrupt; 2: nor does this)
make('ay/cpc.ay', ayfile([song(b'Made up', cpc)]), T(0, 60, 400, hz(P, 1e6)), T(0, 560, 400, hz(Q, 1e6)), T(0, 5060, 400, hz(P, 1e6)))
make('ay/over.ay', ayfile([(b'Made up', 50, 0, 0xC000, 0, 0x8100, [(0x8000, start(zxw, P)), (0x8100, play), (0, wild), (0xFFF0, wild)])]), T(0, 60, 400, zx(P)), T(0, 560, 400, zx(Q)))		# blocks over the player's own start, over the end; no init: the first block
make('ay/hang.ay', ayfile([(b'Made up', 50, 0, 0xC000, 0x8000, 0x8100, [(0x8000, start(zxw, P)[:-1] + b'\x18\xFE'), (0x8100, play)])]), T(0, 60, 1000, zx(P), -zx(Q)))			# init: a loop
make('ay/di.ay', ayfile([(b'Made up', 50, 0, 0xC000, 0x8000, 0, [(0x8000, start(zxw, P)[:-1] + b'\xF3\x76')])]), T(0, 60, 1000, zx(P)))
make('ay/amad.ay', b'ZXAYAMAD' + wild, 'i refused: AY: another kind, not played'); make('ay/none.ay', b'ZXAYEMUL' + bytes(40), 'i refused: AY: cut short')
make('ay/lie0.ay', b'ZXAYEMUL' + wild); make('ay/lie1.ay', ayfile([(b'x', 65535, 65535, 0, 0xFFFF, 0xFFFF, [(0xFFFF, wild), (1, wild), (0x4000, wild[::-1])])]))
make('ay/lie2.ay', ayfile([(b'x', 1, 0, 1, 0x8000, 0x8000, [(0x8000, b'\xED\xB0' * 100)])]) + struct.pack('>HHH', 0x8000, 0x7FFF, 0) * 9000)
def kss(code, load=0x4000, init=0x4000, play=0x4100, banks=(), bank0=0, eight=0, dev=0, songs=None):
	x = struct.pack('<IIHH', 0, 0, *songs) + bytes(4) if songs else b''
	return (b'KSSX' if songs else b'KSCC') + struct.pack('<HHHHBBBB', load, len(code), init, play, bank0, len(banks) | eight * 128, len(x), dev) + x + code + b''.join(banks)
two = start(msx, P).ljust(256, b'\xC9') + turn(0x4100, per(msx, P), per(msx, Q))
mhz = lambda p: hz(p, 1789772)
make('ay/psg.kss', kss(two), T(0, 60, 330, mhz(P)), T(0, 460, 330, mhz(Q)), T(0, 5060, 330, mhz(P)), 'i |a test|'.replace('|a test|', '||KSS PSG+SCC|255|0|8|0'))		# 60 calls a second
make('ay/pal.kss', kss(two, dev=0x40, songs=(1, 4)), T(0, 60, 400, mhz(P)), T(0, 560, 400, mhz(Q)), T(0, 5060, 400, mhz(P)), 'i ||KSS PSG+SCC|5|1|8|0')
ld = lambda a, v: b'\x3E' + bytes([v & 255]) + b'\x32' + W(a)
sin = bytes(int(127 * math.sin(i / 16 * math.pi)) & 255 for i in range(32))
scc = b'\x21\x80\x40\x11\0\x98\x01\x20\0\xED\xB0' + ld(0x9880, 253) + ld(0x9881, 0) + ld(0x988A, 15) + ld(0x988F, 1) + msx(7, 0x3F) + b'\xC9'		# the wave copied; 3,579,545 / 32 / 254
make('ay/scc.kss', kss(scc.ljust(128, b'\0') + sin.ljust(128, b'\0') + turn(0x4100, ld(0x9880, 253), ld(0x9880, 126)).replace(W(RAM), W(RAM))), T(0, 60, 330, 3579545 / 32 / 254, -3579545 / 16 / 254), T(0, 460, 330, 3579545 / 32 / 127))
def banked(size, sel):				# a call reads the period's low byte at the window's start: another bank after 25
	pl = turn(0x4100, sel(3), sel(4)); pl2 = b'\xCD\0\x42\x3A' + W(0x8000 + size - 1) + b'\x4F\x3E\0\xD3\xA0\x79\xD3\xA1\xC9'
	return kss((sel(3) + start(msx, P)).ljust(256, b'\xC9') + pl2.ljust(256, b'\0') + turn(0x4200, sel(3), sel(4)), banks=[bytes([p]) * size for p in (P, Q)], bank0=3, eight=size == 8192, play=0x4100)
for n, s, sel in (('bank16', 16384, lambda b: b'\x3E' + bytes([b]) + b'\xD3\xFE'), ('bank8', 8192, lambda b: ld(0x9000, b))):
	make('ay/%s.kss' % n, banked(s, sel), T(0, 60, 330, mhz(P)), T(0, 460, 330, mhz(Q)), T(0, 860, 330, mhz(P)))
make('ay/ram.kss', kss(ld(0x9800, 15) + ld(0x9000, P) + b'\x3A\0\x90' + b'\x47' + msx(7, 0x3E) + b'\x3E\0\xD3\xA0\x78\xD3\xA1' + msx(8, 15) + b'\xC9', dev=4), T(0, 60, 1000, mhz(P)))		# the window is memory
for d, m in ((2, 'SN76489'), (1, 'YM2413'), (3, 'SN76489'), (8, 'MSX-AUDIO')):
	make('ay/dev%d.kss' % d, kss(two, dev=d), 'i refused: KSS: %s, not played' % m)
make('ay/none.kss', b'KSCC' + bytes(8), 'i refused: KSS: cut short')
make('ay/lie0.kss', b'KSCC' + wild[:11] + b'\0' + wild); make('ay/lie1.kss', kss(wild, load=0xFFFF, init=0xFFFF, play=0xFFFF, banks=[wild], bank0=255)); make('ay/lie2.kss', kss(banked(8192, lambda b: ld(0xB000, b))[16:], banks=[b'x'], eight=1))
make('ay/fast.kss', kss(b''.join(ld(0x9880 + i, v) for i, v in enumerate((9, 0) * 5)) + b''.join(ld(0x988A + i, 15) for i in range(5)) + b''.join(ld(0x9800 + i, i * 37) for i in range(128)) + ld(0x988F, 31) + b'\xC9'))		# the SCC at its fastest

for n, d in out.items():
	with open(sys.argv[1] + '/' + n, 'wb') as f:
		f.write(d)
with open(sys.argv[1] + '/list', 'w', newline='\n') as f:
	f.write('\n'.join(todo) + '\n')
