#!/usr/bin/env python3
"""Made-up SID, SAP and NSF files for run_mos.sh: 6502 code and headers written here, nothing of a real tune.
  mkmos.py DIR    writes DIR/NAME. What each does, and what is heard, run_mos.sh's list says; the bad ones are the plan's Review Focus."""
import math
import re
import struct
import sys

OP = {'lda': {'#': 0xA9, '': 0xAD, 'x': 0xBD, 'y': 0xB9}, 'sta': {'': 0x8D, 'x': 0x9D, 'y': 0x99}, 'ldx': {'#': 0xA2, '': 0xAE}, 'ldy': {'#': 0xA0, '': 0xAC}, 'stx': {'': 0x8E},
	'inc': {'': 0xEE}, 'dec': {'': 0xCE}, 'cmp': {'#': 0xC9, '': 0xCD}, 'and': {'#': 0x29}, 'ora': {'#': 0x09, '': 0x0D}, 'eor': {'#': 0x49, '': 0x4D}, 'adc': {'#': 0x69, 'x': 0x7D}, 'jmp': {'': 0x4C}, 'jsr': {'': 0x20}, 'bit': {'': 0x2C}}
ONE = dict(inx=0xE8, iny=0xC8, dex=0xCA, dey=0x88, tax=0xAA, tay=0xA8, txa=0x8A, tya=0x98, pha=0x48, pla=0x68, rti=0x40, rts=0x60, sei=0x78, cli=0x58, asl=0x0A, lsr=0x4A, clc=0x18, sec=0x38, nop=0xEA)
REL = dict(bne=0xD0, beq=0xF0, bpl=0x10, bmi=0x30, bcc=0x90, bcs=0xB0)

AT = {}		# the labels of the last one
def asm(org, src, **names):		# two passes; "x: op operand; op ..."; an operand is Python, labels in it, <v and >v its bytes; every address in two bytes
	for again in range(2):
		o = b''
		for s in re.split('[;\n]', src):
			if ':' in s:
				l, s = s.split(':')
				names[l.strip()] = org + len(o)
			f = s.split(None, 1)
			if not f:
				continue
			op, a = f[0], f[1].strip() if len(f) > 1 else ''
			val = lambda e: eval(re.sub(r'[<>](\w+)', lambda m: '(%s%s&255)' % (m[1], '>>8' if m[0][0] == '>' else ''), e), {'math': math}, _Names(names))
			if op == '.byte':
				o += bytes(int(v) & 255 for v in val('[' + a + ']'))
			elif op in ONE:
				o += bytes([ONE[op]])
			elif op in REL:
				d = val(a) - org - len(o) - 2
				assert not again or -128 <= d < 128, s
				o += bytes([REL[op], d & 255])
			elif a[0] == '#':
				o += bytes([OP[op]['#'], val(a[1:]) & 255])
			else:
				m = a[-1] if a[-2:] in (',x', ',y') else ''
				o += struct.pack('<BH', OP[op][m], val(a[:-2] if m else a) & 0xFFFF)
	AT.update(names)
	return o
class _Names(dict):
	def __missing__(self, k):		# (a label further on, in the first pass)
		return 0

def psid(code, load=0x1000, init=0x1000, play=0x1003, songs=1, start=1, speed=0, kind=b'PSID', ver=2, flags=0x14, sids=0, off=0x7C):		# (flags: PAL, 6581)
	return kind + struct.pack('>7HI', ver, off, load, init, play, songs, start, speed) + b'Made up'.ljust(32, b'\0') + b'a test'.ljust(32, b'\0') + b'2026'.ljust(32, b'\0') + struct.pack('>HHH', flags, 0, sids) + code
def sap(head, *blocks):
	return b'SAP\r\nAUTHOR "a test"\r\nNAME "Made up"\r\nDATE "2026"\r\n' + head.replace('\n', '\r\n').encode() + (b'\xff\xff' if blocks else b'') + b''.join(struct.pack('<HH', a, a + len(b) - 1) + b for a, b in blocks)
def nsf(code, load=0x8000, init=0x8000, play=0x8003, songs=1, start=1, banks=(0,) * 8, chip=0, us=16639):
	return b'NESM\x1a\1' + struct.pack('<BBHHH', songs, start, load, init, play) + b'Made up'.ljust(32, b'\0') + b'a test'.ljust(32, b'\0') + b'2026'.ljust(32, b'\0') + struct.pack('<H8sHBB4x', us, bytes(banks), 19997, 0, chip) + code
def nsfe(code, *extra, load=0x8000, init=0x8000, play=0x8003, songs=1, start=0, banks=(0,) * 8, chip=0):
	return b'NSFE' + b''.join(struct.pack('<I', len(b)) + i + b for i, b in ((b'INFO', struct.pack('<HHHBBBB', load, init, play, 0, chip, songs, start)), (b'BANK', bytes(banks)), *extra, (b'DATA', code), (b'NEND', b'')))

fn = lambda hz: round(hz * 2 ** 24 / 985248)		# the SID's frequency register, PAL
per = lambda hz: round(1789773 / 16 / hz) - 1		# the 2A03's pulse period
SINE = ','.join(str(round(7.5 + 7.5 * math.sin(i * math.pi / 8))) for i in range(16))
def voice(v, hz, wave, sid=0xD400):		# voice v on, full from its first moment, a pulse half high
	return ''.join(f'lda #{x}; sta {sid + 7 * v + r}; ' for r, x in ((0, fn(hz) & 255), (1, fn(hz) >> 8), (2, 0), (3, 8), (5, 0), (6, 0xF0), (4, wave))) + '\n'
# a call counted: every 25th the other of two notes; n where the count is, lo and hi the two registers, a and b the two values
def turn(lo, hi, a, b, n=25):
	return f'''dec cnt; bne same; lda #{n}; sta cnt; lda which; eor #1; sta which; bne two; lda #{a & 255}; sta {lo}; lda #{a >> 8}; sta {hi}; jmp same
two: lda #{b & 255}; sta {lo}; lda #{b >> 8}; sta {hi}
same: rts
cnt: .byte {n}
which: .byte 0
'''

out = {}
# song 0: a pulse, a saw, a triangle; 1: a saw through the filter, opened a step a call; 2: 500 and 1,000 Hz in turn, 25 calls (half a second) each
three = asm(0x1000, 'jmp init; jmp play\ninit: sta song; ldx #15; stx 0xD418; cmp #1; beq sweep; cmp #2; bne tones; jmp notes\ntones: ' + voice(0, 440, 0x41) + voice(1, 1000, 0x21) + voice(2, 1760, 0x11) + 'rts\n'
	'sweep: ldx #0x1F; stx 0xD418; ldx #1; stx 0xD417\n' + voice(0, 110, 0x21) + 'rts\nnotes: ' + voice(0, 500, 0x11) + 'rts\n'
	'play: lda song; cmp #1; beq open; cmp #2; bne same; ' + turn(0xD400, 0xD401, fn(500), fn(1000)) + 'open: inc cut; lda cut; sta 0xD416; rts\nsong: .byte 0\ncut: .byte 0')
out['three.sid'] = psid(three, songs=3)
out['cia.sid'] = psid(three, songs=3, speed=4)			# song 2 by the CIA's timer, at its 60 calls a second
# an RSID: a sine of 16 steps on the volume register, by CIA 2's timer and the NMI, 123 cycles a step: 500.6 Hz; CIA 1's IRQ through $0314 changes the note. Its init
# comes back, or waits in a loop (song 1)
digi = asm(0x1000, 'init: sei; pha; lda #<nmi; sta 0x0318; lda #>nmi; sta 0x0319; lda #<irq; sta 0x0314; lda #>irq; sta 0x0315; lda #122; sta 0xDD04; lda #0; sta 0xDD05; lda #0x81; sta 0xDD0D; sta 0xDD0E; lda #15; sta 0xD418\n'
	+ voice(2, 1500, 0x11) + 'cli; pla; bne wait; rts\nwait: jmp wait\nnmi: pha; txa; pha; inc at; lda at; and #15; tax; lda sine,x; sta 0xD418; bit 0xDD0D; pla; tax; pla; rti\n'
	'irq: jsr note; jmp 0xEA31\nnote: ' + turn(0xD40E, 0xD40F, fn(1500), fn(2000)) + 'at: .byte 0\nsine: .byte ' + SINE)
out['digi.sid'] = psid(digi, play=0, songs=2, kind=b'RSID', load=0, off=0x7C)[:0x7C] + struct.pack('<H', 0x1000) + digi		# (its load address in the data, as most have it)
# SAP: AUDF a: 1773447 / 28 / 2 / (a + 1) Hz; 100 calls a second
b = asm(0x2000, 'init: sta song; tax; bne two16; lda #0; sta 0xD208; lda #59; sta 0xD200; lda #0xAA; sta 0xD201; rts\n'
	'two16: lda #0x78; sta 0xD208; lda #<P1; sta 0xD200; lda #>P1; sta 0xD202; lda #0xA8; sta 0xD203; lda #<P2; sta 0xD204; lda #>P2; sta 0xD206; lda #0xA8; sta 0xD207; rts\n'
	'play: lda song; bne same; ' + turn(0xD200, 0x3FF0, 59, 29) + 'song: .byte 0', P1=round(1773447 / 2 / 440) - 7, P2=round(1773447 / 2 / 1234) - 7)
B = 'SONGS 2\nDEFSONG 1\nTYPE B\nFASTPLAY 156\nINIT 2000\nPLAYER %04X\nTIME 0:05\nTIME 01:02.5 LOOP\n' % AT['play']
out['b.sap'] = sap(B, (0x2000, b[:20]), (0x2014, b[20:]))		# (two blocks)
c = asm(0x0500, 'nop; nop; nop; jmp init; jmp play\ninit: cmp #0x70; bne song; stx m; tya; ora m; sta m; rts\nsong: txa; clc; adc #29; sta 0xD200; lda m; sta 0xD201; rts\nplay: rts\nm: .byte 0')
out['c.sap'] = sap('SONGS 31\nDEFSONG 30\nTYPE C\nPLAYER 0500\nMUSIC 0AA0\n', (0x0500, c), (0x0AA0, b'\0'))	# the volume $AA from the address it is given; song 30: 527.8 Hz
d = asm(0x2000, 'init: ldx #24; stx 0xD204; ldx #0; stx 0xD20E\nloop: sta 0xD40A; txa; and #15; tay; lda sine,y; ora #0x10; sta 0xD201; inx; jmp loop\nplay: lda #0xA6; sta 0xD205; ' + turn(0xD204, 0x3FF0, 24, 15) + 'sine: .byte ' + SINE)
out['d.sap'] = sap('TYPE D\nINIT 2000\nPLAYER %04X\n' % AT['play'], (0x2000, d))		# a sine a line on the volume, 16 lines: 972 Hz; the player's note 1,267 and 1,979
out['r.sap'] = sap('TYPE R\nFASTPLAY 312\n') + b''.join(bytes([59 if i // 25 & 1 else 29, 0xAA, 0, 0, 0, 0, 0, 0, 0]) for i in range(150))
# NSF: a period from the first bytes of a bank, the next bank every 30 calls, code in the first
banks = asm(0x8000, 'jmp init; jmp play\ninit: lda #0xBF; sta 0x4000; lda #0; sta 0x4001; sta bank; lda #1; sta cnt; rts\nplay: dec cnt; bne same; lda #30; sta cnt; inc bank; lda bank; cmp #4; bne ok; lda #1; sta bank\n'
	'ok: sta 0x5FF9; lda 0x9000; sta 0x4002; lda 0x9001; sta 0x4003\nsame: rts', cnt=0x300, bank=0x301).ljust(4096, b'\0') + b''.join(struct.pack('<H', per(f)).ljust(4096, b'\0') for f in (440, 660, 880))
out['bank.nsf'] = nsf(banks, banks=(0, 0, 0, 0, 0, 0, 0, 0))
flat = asm(0x8123, 'jmp init; jmp play\ninit: tax; lda #0xBF; sta 0x4000; lda lo,x; sta 0x4002; lda #0; sta 0x4001; sta 0x4003; lda #0xFF; sta 0x4008; lda #%d; sta 0x400A; lda #0; sta 0x400B\nplay: rts\nlo: .byte %d,%d' % (per(1500) >> 1, per(500), per(1000)))
out['e.nsfe'] = nsfe(flat, (b'auth', b'Made up\0a test\0(c)\0us\0'), (b'time', struct.pack('<ii', 61500, -1)), load=0x8123, init=0x8123, play=0x8126, songs=2, start=1)

# Bad ones: 1, a header that lies
note = asm(0x1000, 'jmp init; jmp play\ninit: lda #15; sta 0xD418\n' + voice(0, 440, 0x21) + 'rts\nplay: rts')
wild = bytes((i * 7 ^ i >> 3) & 255 for i in range(3000))
for i, k in enumerate((dict(load=0xFFF0, init=0xFFFF, play=0xFFFE, songs=0, start=999), dict(load=1, init=0, play=1), dict(off=0xFFFF), dict(off=0), dict(load=0xF000, init=0xFFFD, play=0xD400, kind=b'RSID'), dict(load=0, init=0xFFFF, songs=65535, start=65535))):
	out['lie%d.sid' % i] = psid(wild, **k)
out['lie6.sid'] = psid(b'\xEA' * 65536 + wild, load=0x0400, init=0x0400)		# more than 64K, no end to its code
for i, h in enumerate(('TYPE B\nINIT FFFF\nPLAYER FFFF\nSONGS 0\nDEFSONG 200\n', 'TYPE D\nINIT FFFE\nFASTPLAY 0\n', 'TYPE C\nPLAYER FFFD\nMUSIC FFFF\n', 'TYPE S\nINIT 2000\nTIME 999999:99.9\n', 'TYPE D\nSTEREO\nINIT 0600\nPLAYER D200\nFASTPLAY 1\n')):
	out['lie%d.sap' % i] = sap(h, (0xFFF0, wild[:16]), (0x2000, wild), (0xFFFF, b'\1')) + struct.pack('<HHHH', 0x9000, 0x1000, 0xC000, 0xFFFF) + wild
for i, k in enumerate((dict(load=0, init=0, play=0xFFFF, songs=0, start=255), dict(load=0xFFFF, init=0xFFFF, play=0), dict(banks=(255, 0, 17, 1, 2, 3, 254, 253), init=0xFFFC, us=1), dict(load=0x5000, init=0x5FF8, play=0x4015))):
	out['lie%d.nsf' % i] = nsf(wild, **k)
out['lie.nsfe'] = nsfe(wild, (b'time', b'\1')) [:-8] + struct.pack('<I', 0xFFFFFFF0) + b'zzzz' + wild		# a chunk longer than the file
# 2, an init that never comes back: a tone and a loop; one that takes 3 seconds; one that plays by itself, by the raster
busy = 'ldx #11\nb0: ldy #0\nb1: lda #0\nb2: sec; adc #0; bne b2; dey; bne b1; dex; bne b0\n'		# 11 x 256 x 256 x 7 cycles: 5 s
out['hang.sid'] = psid(asm(0x1000, 'jmp init; jmp play\ninit: lda #15; sta 0xD418\n' + voice(0, 440, 0x11) + 'h: jmp h\nplay: ' + voice(0, 800, 0x11) + 'rts'))
out['late.sid'] = psid(asm(0x1000, 'jmp init; jmp play\ninit: lda #15; sta 0xD418\n' + busy + 'rts\nplay: ' + voice(0, 800, 0x11) + 'rts'))
out['self.sid'] = psid(asm(0x1000, 'jmp init; jmp play\ninit: lda #15; sta 0xD418\n' + voice(0, 500, 0x11) + 'w: lda 0xD012; cmp #100; bne w\nw2: lda 0xD012; cmp #101; bne w2; jsr n; jmp w\nplay: rts\nn: ' + turn(0xD400, 0xD401, fn(500), fn(1000))))
h = asm(0x2000, 'lda #59; sta 0xD200; lda #0xAA; sta 0xD201\nh: inc 0x3000; jmp h')
out['hang.sap'] = sap('TYPE B\nINIT 2000\nPLAYER 2000\n', (0x2000, h))
out['hang.nsf'] = nsf(asm(0x8000, 'jmp init; jmp init\ninit: lda #0xBF; sta 0x4000; lda #%d; sta 0x4002; lda #0; sta 0x4001; sta 0x4003\nh: inc 0x300; jmp h' % per(500)))
# 3, more than one SID: 440 Hz on the first, 2,000 and 3,000 on the second and third
more = asm(0x1000, 'jmp init; jmp play\ninit: lda #15; sta 0xD418; sta 0xD438; sta 0xD518\n' + voice(0, 440, 0x11) + voice(0, 2000, 0x11, 0xD420) + voice(0, 3000, 0x11, 0xD500) + 'rts\nplay: rts')
out['two.sid'] = psid(more, ver=4, sids=0x4250)
# 4, what isn't played
for n, f in {'basic.sid': psid(note, kind=b'RSID', init=0, flags=0x16), 'mus.sid': psid(note, flags=0x15), 'vrc6.nsf': nsf(flat, chip=1), 'vrc6.nsfe': nsfe(flat, chip=1), 'q.sap': sap('TYPE Q\nINIT 2000\n', (0x2000, h)),
		'noinit.sap': sap('TYPE B\nPLAYER 2000\n', (0x2000, h)), 'nothing.sid': b'', 'three.nsf': b'NES', 'text.sap': b'SAP\r\nNAME "no more than this"\r\n', 'junk.nsf': wild}.items():
	out[n] = f
for n, f in out.items():
	with open(sys.argv[1] + '/' + n, 'wb') as o:
		o.write(f)
