#!/usr/bin/env python3
"""Made-up GBS files for run_gbs.sh: Game Boy code and headers written here, nothing of a real tune. The assembler is tests/gb/mkgb.py's.
  mkgbs.py DIR    writes DIR/NAME. What each does, and what is heard, run_gbs.sh's list says; the bad ones are the plan's Review Focus."""
import os
import random
import struct
import sys

src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../gb/mkgb.py'), encoding='utf-8').read()
exec(src[:src.index('\nLOGO')])
OPS.update({'ld a,(nn)': [0xFA], 'rst 8': [0xCF], 'rst 16': [0xD7], 'swap a': [0xCB, 0x37]})

out = {}
sq = lambda hz: 2048 - round(131072 / hz)       # NR13 and NR14's number of a pitch; the wave channel's is an octave lower
heard = lambda hz: 131072 / round(131072 / hz)


def gbs(text, load=0x400, end=0, **h):
    """the header, and the program from its load address on: text, or its bytes; end: filled up to there"""
    rom, names = bytearray(0x10000), {}
    if isinstance(text, bytes):
        code = text
    else:
        stop = max(assemble(rom, load, text, names), end)
        code = bytes(rom[load:stop])
    h = dict(id=b'GBS\1', songs=1, first=1, load=load, init=names.get('init', load), play=names.get('play', load), sp=0xDFF0, tma=0, tac=0, title=b'Made up') | h
    return struct.pack('<4sBBHHHHBB32s32s32s', *(h[k] for k in 'id songs first load init play sp tma tac title'.split()), b'a test', b'2026') + code


def w(r, v):                                    # register $FF00 + r = v
    return f'ld a,{v} : ldh (${r:X}),a\n'


ON = w(0x26, 0x80) + w(0x24, 0x77) + w(0x25, 0xFF)
square = lambda c, f, v=0xF0: w(0x10, 0) * (c == 1) + w(0x11 + 5 * (c - 1), 0x80) + w(0x12 + 5 * (c - 1), v) + w(0x13 + 5 * (c - 1), f & 255) + w(0x14 + 5 * (c - 1), 0x80 | f >> 8)
WAVE = 'ld hl,saw : ld c,$30\nnext: ld a,(hl+) : ld (c),a : inc c : ld a,c : cp $40 : jr nz,next\n' + w(0x1A, 0x80) + w(0x1C, 0x20)
OPS['ld (c),a'] = [0xE2]


def turn(n, a, b, cnt='$C000'):                 # every nth call the other of two notes on channel 2
    return (f'ld hl,{cnt} : dec (hl) : jr nz,same : ld a,{n} : ld (hl+),a : ld a,(hl) : xor 1 : ld (hl),a : jr nz,two\n' + w(0x18, a & 255) + w(0x19, a >> 8) +
            'ret\ntwo:\n' + w(0x18, b & 255) + w(0x19, b >> 8) + 'same: ret\n')


OPS['xor 1'] = [0xEE, 1]
START = lambda n: f'ld a,{n} : ld ($C000),a : xor a : ld ($C001),a\n'
SAW = 'saw: ' + ' : '.join(f'db {i % 8 * 0x22 + 1}' for i in range(16)) + '\n'

# song 0: two squares and the wave channel (a saw of 16 steps, twice in the 32: an octave up); 1: 500 and 1,000 Hz in turn, 30 calls each; 2: the noise's
# short way, 127 steps of 64 clocks: 516.0 Hz; 3: a square beyond hearing
out['four.gbs'] = gbs('init: ld d,a\n' + ON + 'ld a,d : cp 1 : jr z,turns : cp 2 : jr z,hiss : cp 3 : jr z,high\n' + square(1, sq(440)) + square(2, sq(1000)) + WAVE + w(0x1D, sq(1760) & 255) + w(0x1E, 0x80 | sq(1760) >> 8) + 'ret\n' + SAW +
                      'turns:\n' + START(30) + square(2, sq(500)) + 'ret\nhiss:\n' + w(0x21, 0xF0) + w(0x22, 0x29) + w(0x23, 0x80) + 'ret\nhigh:\n' + square(1, 2040) + square(2, sq(300), 0x40) + 'ret\n'
                      'play: ld a,($C000) : or a : jr nz,go : ret\ngo:\n' + turn(30, sq(500), sq(1000)), songs=4, first=2)
# the timer's calls: 4,096 / 41 = 99.9 a second, 50 to a note; set by init over the header's; at the Color's double speed twice as many
for n, h, own in ('timer', dict(tma=215, tac=4), ''), ('own', dict(tma=3, tac=7), w(6, 215) + w(7, 4)), ('color', dict(tma=174, tac=0x84), ''):
    out[n + '.gbs'] = gbs('init:\n' + own + ON + START(50) + square(2, sq(500)) + 'ret\nplay:\n' + turn(50, sq(500), sq(1000)), **h)
# a note from the first and last bytes of banks 1 to 5, the next one every 30 calls, by both of MBC5's registers; the load address at each of a word's four bytes
for k in range(4):
    head = gbs('init:\n' + ON + square(2, 1) + w(0x17, 0xF0) + 'ld a,1 : ld ($C000),a : xor a : ld ($C001),a : ret\n'
               'play: ld hl,$C000 : dec (hl) : jr nz,same : ld a,30 : ld (hl+),a : ld a,(hl) : inc a : cp 6 : jr nz,ok : ld a,1\nok: ld (hl),a : ld ($2000),a : xor a : ld ($3000),a\n'
               'ld a,($4000) : ldh ($18),a : ld a,($7FFF) : ldh ($19),a\nsame: ret\n', load=0x801 + k, end=0x4000)
    out[f'bank{k}.gbs'] = head + b''.join(bytes([sq(f) & 255]) + bytes(0x3FFE) + bytes([sq(f) >> 8]) for f in (500, 700, 900, 1100, 1300))
# RST 8 and 16 are load + 8 and + 16; a table through cartridge RAM and the echo of RAM; the stack in HRAM
r = bytearray(0x10000)
n = {}
assemble(r, 0x400, 'jr init', n := {'init': 0x420})
assemble(r, 0x408, f'ld a,{sq(600) & 255} : ld ($A123),a : ret', n)
assemble(r, 0x410, 'ld a,($A123) : ld ($C123),a : ld a,($E123) : ret', n)
e = assemble(r, 0x420, 'init:\n' + ON + square(2, 0) + f'rst 8 : rst 16 : ldh ($18),a : ld a,{sq(600) >> 8} : ldh ($19),a : ret\nplay: ret', n)
out['rst.gbs'] = gbs(bytes(r[0x400:e]), init=0x420, play=e - 1, sp=0xFFFE)
# an init that never comes back: a tone and a loop; that waits for the LCD and for a HALT, then ends; that takes 3 s; that plays by itself, a HALT a play call
out['hang.gbs'] = gbs('init:\n' + ON + square(1, sq(440)) + 'h: jr h\nplay:\n' + square(2, sq(800)) + 'ret')
out['lcd.gbs'] = gbs('init: ldh a,($44) : cp 144 : jr nz,init\nm: ldh a,($41) : and 3 : jr z,m\nn: ldh a,($41) : and 3 : jr nz,n\nhalt : nop\n' + ON + square(1, sq(440)) + square(2, 1) + 'ret\nplay:\n' + w(0x18, sq(800) & 255) + w(0x19, sq(800) >> 8) + 'ret')
out['late.gbs'] = gbs('init:\n' + ON + 'ld b,8\nk: ld de,0\nl: dec de : ld a,d : or e : jr nz,l : dec b : jr nz,k : ret\nplay:\n' + w(0x16, 0x80) + w(0x17, 0xF0) + w(0x18, sq(800) & 255) + 'ld a,($C010) : or a : ret nz\n' + w(0x19, 0x80 | sq(800) >> 8) + 'ld ($C010),a : ret')
out['self.gbs'] = gbs('init:\n' + ON + START(30) + square(2, sq(500)) + 'l: halt : call one : jr l\none:\n' + turn(30, sq(500), sq(1000)) + 'play: ret')
# more than the machine can do: a play call that takes 1.5 fields; one with no time between two calls; a bank a call; all banks round and round
note = 'init:\n' + ON + square(1, sq(440)) + 'ret\nplay: '
out['slow.gbs'] = gbs(note + 'ld de,3700\ns: dec de : ld a,d : or e : jr nz,s : ret')
out['often.gbs'] = gbs(note + 'ret', tma=255, tac=5)
some = random.Random(1).randbytes(0x14000)
out['each.gbs'] = gbs(note + 'ld hl,$C000 : inc (hl) : ld a,(hl) : and 3 : inc a : ld ($2000),a : ret') + some
out['thrash.gbs'] = gbs(note + 'inc a : and 3 : ld ($2000),a : jr play') + some
# a long field, as a tune could have it: the noise at its fastest (8 clocks a step), three channels high up, a bank a call, and a sample played by hand
# all through it, 170 times the volume register
out['worst.gbs'] = gbs('init:\n' + ON + square(1, 1900) + square(2, 1901) + WAVE + w(0x1D, 0) + w(0x1E, 0x87) + w(0x21, 0xF0) + w(0x22, 0) + w(0x23, 0x80) + 'ret\n' + SAW +
                       'play: ld hl,$C000 : inc (hl) : ld a,(hl) : and 3 : inc a : ld ($2000),a : ld hl,$4000 : ld b,170\n'
                       'm: ld a,(hl+) : and $77 : ldh ($24),a : ld c,20\nd: dec c : jr nz,d : dec b : jr nz,m : ret') + some
# three banks a call, each with a byte of a note: all of it is played, if late
out['three.gbs'] = gbs('init:\n' + ON + square(2, 1) + 'ld a,20 : ld ($C000),a : ret\nplay: ld a,($C000) : or a : ret z\ndec a : ld ($C000),a\n'
                       'ld a,1 : ld ($2000),a : ld a,($4000) : ldh ($18),a : ld a,2 : ld ($2000),a : ld a,($4000) : ld b,a : ld a,3 : ld ($2000),a : ld a,($4000) : add b : ldh ($19),a : ret',
                       end=0x4000) + b''.join(bytes([v]) + bytes(0x3FFF) for v in (sq(600) & 255, (sq(600) >> 8) - 1, 1))

# 256 calls a second, each through three banks (GB Studio's tunes do): the note turns every 128
out['quick.gbs'] = gbs('init:\n' + ON + START(128) + square(2, sq(500)) + 'ret\nplay: ' + ''.join(f'ld a,{b} : ld ($2000),a : ld a,($4000)\n' for b in (1, 2, 3)) + turn(128, sq(500), sq(1000)), end=0x4000, tma=192, tac=7) + some[:0xC000]
# 160 pieces of 512 bytes round and round, more than the core has room for, each with its number: silence at the first wrong one
out['pool.gbs'] = gbs('init:\n' + ON + square(1, sq(600)) + 'ld a,1 : ld ($C000),a : ld a,32 : ld ($C001),a : ret\n'
                      'play: ld a,($C000) : ld ($2000),a : ld hl,$4000 : ld a,($C001) : ld c,a\nl: ld a,(hl) : cp c : jr nz,wrong : inc c : inc h : inc h : ld a,h : cp $80 : jr nz,l\n'
                      'ld a,c : ld ($C001),a : ld a,($C000) : inc a : cp 6 : jr nz,ok : ld a,32 : ld ($C001),a : ld a,1\nok: ld ($C000),a : ret\nwrong: xor a : ldh ($26),a : ret',
                      end=0x4000) + b''.join(bytes([k]) * 512 for k in range(32, 192))
# the longest file there is, 2 MB, loaded so high that it has 130 banks: a program in RAM plays a note from the last one's last bytes
big = ('init: ld hl,prog : ld de,$C000 : ld b,80\nc: ld a,(hl+) : ld (de),a : inc de : dec b : jr nz,c : jp $C003\nprog: jr p : ret\np:\n' + ON + square(2, 1) +
       'ld a,129 : ld ($2000),a : ld a,($%04X) : ldh ($18),a : ld a,($%04X) : ldh ($19),a : ret')
out['big.gbs'] = gbs(big % (0x7F00 - 114 & 0x3FFF | 0x4000, 0x7F00 - 113 & 0x3FFF | 0x4000), load=0x7F00, play=0xC002).ljust((1 << 21) - 2, b'\0') + struct.pack('<H', sq(600))

# under the load address: 0, but for the RSTs' jumps and the core's own program (a driver with an empty pattern takes its notes from there)
out['under.gbs'] = gbs('init:\n' + ON + 'ld hl,3 : ld b,5\nk: ld a,(hl+) : or a : ret nz : dec b : jr nz,k\nld hl,$50\nl: ld a,(hl+) : or a : ret nz : ld a,h : cp 4 : jr nz,l\n' + square(2, sq(600)) + 'play: ret')

# headers that lie, with a program of any bytes
wild = random.Random(2).randbytes(40000)
for i, h in enumerate((dict(init=0xFFFF, play=0xFFFE, sp=0, songs=0, first=99), dict(init=0xFF10, play=0x8000, sp=0x8001, tac=0xFF, tma=255), dict(init=0, play=0x40, sp=0xFFFF), dict(init=0xFE00, play=0xFE3F, sp=0xFF27, songs=255, first=255),
                       dict(init=0x7FFF, play=0xDFFF, sp=0x2002, tac=0x85, tma=255), dict(load=0x7FFF, sp=1), dict(load=0x4000, init=0x3FFF, sp=0xA000), dict(load=0x7FFF, init=0xC000, play=0xC000), dict(load=0x200, init=0x1FF, play=0x100), dict(load=0x5555))):
    out[f'lie{i}.gbs'] = gbs(wild, **h)
for i, (b, h) in enumerate(((bytes(40000), {}), (b'\xFF' * 40000, {}), (b'\x76' * 9, {}), (b'\xD3' * 9, {}), (b'\xC5' * 40000, {}), (b'\xF1' * 40000, {}), (b'\xE8\xFF\xE5' * 9000, {}), (bytes([0xFB, 0xF3, 0xEA, 0, 0x20, 0x3C, 0xE6, 3]) * 5000, {}))):
    out[f'same{i}.gbs'] = gbs(b, **h)           # (NOPs, RSTs, HALTs, no opcode, PUSHes and POPs all through the memory, EI DI round a bank switch)
out |= {'low.gbs': gbs(b'\xC9' * 99, load=0x1FF), 'ram.gbs': gbs(b'\xC9' * 99, load=0x8000), 'short.gbs': gbs(b''), 'nothing.gbs': b'', 'v2.gbs': gbs(b'\xC9', id=b'GBS\2'), 'junk.gbs': wild[:3000],
        'bare.gbs': gbs(b'\xC9', title=b'<?>'), 'long.gbs': gbs(b'\xC9', title=b'A name of thirty-two characters.')}
for n, f in out.items():
    with open(f'{sys.argv[1]}/{n}', 'wb') as o:
        o.write(f)
