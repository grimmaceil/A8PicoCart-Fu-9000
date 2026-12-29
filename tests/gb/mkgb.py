#!/usr/bin/env python3
"""The Game Boy core's made-up games (own code, no logo in the header), and what they must show and play, worked out here pixel by
pixel and clock by clock from the console's documents (Pan Docs), not from the core (but for the frames things start in: see scenes, START).
  mkgb.py DIR             DIR/mbc1.gb mbc2.gb mbc3.gb mbc5.gb, and the rarer cartridges' (at the end of this file)
                          each: four shades, both sprite sizes by DMA, scroll, window, LYC splits, the LCD off for 5
                          frames, once from the middle of the screen, marks from every ROM and RAM bank, the timers and the
                          serial byte, four channels; last an opcode that doesn't exist
                          DIR/mbc1-FRAME.pgm ...        their pictures while DIR/keys.txt's keys are pressed: both layouts, the five
                          brightnesses; DIR/sound.txt: the hash of their sound (tests/cores)
                          DIR/worst.gb, worst-top.gb    the speed gate's
                          DIR/bad-N.gb, bad.txt         headers and sizes to refuse: FILE MESSAGE
  mkgb.py png PGM PNG     a picture's 144 lines (not the made-up ones) against a screenshot in $00 $55 $AA $FF: exits 1 when unlike"""
import random
import re
import struct
import sys
import zlib
from collections import Counter

# ---------------------------------------------------------------- the assembler: opcodes by their text; n a byte, nn a word, e a jump
R, OPS = 'b c d e h l (hl) a'.split(), {}
for i, r in enumerate(R):
    OPS.update({f'ld {r},{s}': [0x40 + i * 8 + j] for j, s in enumerate(R)})
    OPS.update({f'ld {r},n': [6 + i * 8], f'inc {r}': [4 + i * 8], f'dec {r}': [5 + i * 8]})
    for j, o in enumerate(('add', 'adc', 'sub', 'sbc', 'and', 'xor', 'or', 'cp')):
        OPS[f'{o} {r}'], OPS[f'{o} n'] = [0x80 + j * 8 + i], [0xC6 + j * 8]
for i, r in enumerate(('bc', 'de', 'hl', 'sp')):
    OPS.update({f'ld {r},nn': [1 + i * 16], f'inc {r}': [3 + i * 16], f'dec {r}': [11 + i * 16], f'add hl,{r}': [9 + i * 16]})
for i, r in enumerate(('bc', 'de', 'hl', 'af')):
    OPS.update({f'pop {r}': [0xC1 + i * 16], f'push {r}': [0xC5 + i * 16]})
for i, c in enumerate(('nz', 'z', 'nc', 'c')):
    OPS.update({f'jr {c},e': [0x20 + i * 8], f'ret {c}': [0xC0 + i * 8]})
OPS.update({'nop': [0], 'halt': [0x76], 'di': [0xF3], 'ei': [0xFB], 'ret': [0xC9], 'reti': [0xD9], 'jr e': [0x18], 'jp nn': [0xC3],
            'call nn': [0xCD], 'ld a,(bc)': [0x0A], 'ld (bc),a': [2], 'ld (de),a': [0x12], 'ld a,(hl+)': [0x2A], 'ld (hl+),a': [0x22],
            'ldh (n),a': [0xE0], 'ldh a,(n)': [0xF0], 'ld (nn),a': [0xEA], 'db n': []})


def assemble(rom, at, text, names):
    """text at rom[at:], "label: op : op ; comment"; its labels go into names. Returns the end"""
    fix = []
    for s in (s.strip() for line in text.splitlines() for s in re.split(r':(?=\s|$)', line.split(';')[0])):
        if re.fullmatch(r'\w+', s) and s not in OPS:
            names[s] = at
            continue
        m = re.fullmatch(r'(.*?[ (,])([\w$+&>*-]+)(\)?(?:,a)?)', s)
        for op, kind in [(s, '')] + ([(m[1] + k + m[3], k) for k in ('n', 'nn', 'e')] if m else []):
            if op in OPS:
                break
        else:
            if s:
                sys.exit(f'mkgb.py: what is "{s}"?')
            continue
        rom[at:at + len(OPS[op])] = OPS[op]
        at += len(OPS[op])
        if kind:
            fix.append((at, kind, m[2]))
        at += {'': 0, 'n': 1, 'nn': 2, 'e': 1}[kind]
    for a, kind, x in fix:
        v = eval(x.replace('$', '0x'), {}, names)
        if kind == 'nn':
            rom[a:a + 2] = struct.pack('<H', v)
        else:
            v -= a + 1 if kind == 'e' else 0
            assert -128 <= v < 256, x
            rom[a] = v & 255
    return at


LOGO = bytes(range(0x90, 0xC0))                 # in the logo's place: not Nintendo's, but a multicart has it again where its real one is


def cart(kind, code, ram, size=0):
    """a ROM of 32K << code (or size: the header's code is wrong) with every bank's number at its $F0 and a mark at every sector's $1F0
    (not bank 0's: the program's room)"""
    rom = bytearray(size or 32768 << code)
    for n in range(len(rom) >> 14):
        rom[n << 14 | 0xF0] = n
        for s in range(32) if n else ():
            rom[n << 14 | s << 9 | 0x1F0] = n * 37 + s * 11 & 255
    rom[0x100:0x104] = 0x00, 0xC3, 0x50, 0x01
    rom[0x104:0x134] = LOGO
    rom[0x147:0x14A] = kind, code, ram
    return rom


def done(rom, at=0):
    rom[at + 0x14D] = -sum(rom[at + 0x134:at + 0x14D]) - 25 & 255
    return bytes(rom)


def save(name, data):
    open(f'{sys.argv[1]}/{name}', 'wb').write(data)


# ---------------------------------------------------------------- the picture
def shades(vram, oam, regs, wy, obp):
    """144 lines of 160 codes, 3 - shade. regs: (line, LCDC, SCX, SCY, BGP, WX), each in force from its line on"""
    def pixel(tile, px, py):
        return vram[tile + 2 * py] >> (7 - px) & 1 | (vram[tile + 2 * py + 1] >> (7 - px) & 1) << 1
    out, win, hit = [], 0, False
    for y in range(144):
        _, lcdc, scx, scy, bgp, wx = [r for r in regs if r[0] <= y][-1]
        hit |= bool(lcdc & 0x20) and y == wy
        window, size, row = hit and lcdc & 0x21 == 0x21 and wx <= 166, 16 if lcdc & 4 else 8, []
        spr = [i for i in range(40) if oam[4 * i] - 16 <= y < oam[4 * i] - 16 + size][:10] if lcdc & 2 else []
        spr.sort(key=lambda i: (oam[4 * i + 1], i))
        for x in range(160):
            c = 0
            if lcdc & 1:
                w = window and x >= wx - 7
                mx, my = (x - wx + 7, win) if w else (x + scx & 255, y + scy & 255)
                t = vram[(0x1C00 if lcdc & (0x40 if w else 8) else 0x1800) + my // 8 * 32 + mx // 8]
                c = pixel(t * 16 if lcdc & 16 or t > 127 else 0x1000 + t * 16, mx & 7, my & 7)
            shade = bgp >> 2 * c & 3
            for i in spr:
                oy, ox, t, f = oam[4 * i:4 * i + 4]
                px, py = x - ox + 8, y - oy + 16
                if not 0 <= px < 8:
                    continue
                s = pixel((t & (0xFE if size == 16 else 0xFF)) * 16, 7 - px if f & 0x20 else px, size - 1 - py if f & 0x40 else py)
                if s:                           # the first one with a colour here has the pixel, whether it shows or hides
                    if not (f & 0x80 and c):
                        shade = obp[f >> 4 & 1] >> 2 * s & 3
                    break
            row.append(3 - shade)
        win += window
        out.append(row)
    return out


# a brightness setting's white, and its pairs of greys, dark/light in GTIA luminances: its own first, then up to seven for the made-up lines,
# as many as there are under that white (the design's table)
WHITE = 6, 8, 10, 12, 14
GREYS = [[tuple(map(int, p.split('/'))) for p in s.split()] for s in (
    '2/4', '2/6 4/6 2/4', '2/6 6/8 4/6 2/8 4/8 2/4', '4/8 6/10 8/10 4/10 6/8 2/6 4/6 2/4', '4/10 6/12 6/10 4/12 10/12 4/8 6/8 2/4')]
used = set()                                    # (setting, pair) of every made-up line there was


def made_up(a, b, t, setting):
    """the luminances of the t-th made-up line, between lines a and b: of the eight pairs the one that costs the fewest squares (here x 5)"""
    own, kinds, best = (0, *GREYS[setting][0], WHITE[setting]), Counter(tuple(sorted(k)) for k in zip(a, b)), None
    for greys in GREYS[setting]:
        cost, codes = 0, {}
        for (p, q), n in kinds.items():
            mean, have = (own[p] + own[q]) // 2, (0, *greys, WHITE[setting])
            lo, hi = max(v for v in have if v <= mean), min(v for v in have if v >= mean)
            near = lo if mean - lo <= hi - mean else hi
            one, two = 5 * (near - mean) ** 2, 5 * ((lo + hi) // 2 - mean) ** 2 + 3 * ((hi - lo) // 2) ** 2
            codes[p, q] = codes[q, p] = (lo, hi) if two < one else (near, near)
            cost += n * min(one, two) * (4 if p == q else 1)
        if not best or cost < best[0]:
            best = cost, codes, greys
    used.add((setting, best[2]))
    return [best[1][k][x + t & 1] for x, k in enumerate(zip(a, b))]


def pgm(lines, setting, zoom):
    """the picture as it shows: two lines to three rows, the middle one made up; or (Z) the 144 lines alone"""
    own = (0, *GREYS[setting][0], WHITE[setting])
    rows = [[own[c] for c in r] for r in lines]
    if not zoom:
        rows = [r for t in range(72) for r in (rows[2 * t], made_up(*lines[2 * t:2 * t + 2], t, setting), rows[2 * t + 1])]
    return b'P5\n160 %d\n14\n' % len(rows) + bytes(v for r in rows for v in r)


# ---------------------------------------------------------------- the sound
DUTY = [0, 0, 0, 0, 0, 0, 0, 1], [1, 0, 0, 0, 0, 0, 0, 1], [1, 0, 0, 0, 0, 1, 1, 1], [0, 1, 1, 1, 1, 1, 1, 0]


class Channel:
    """period: clocks a step. wave: its values, a square's 0 and 1 (vol 0-15), the wave channel's 0-15 (vol 1); None: noise, (): of 7 bits.
    gain: 1-8 for each side it is on. env: +-its pace. length: in 1/256 s. sweep: NR10"""
    def __init__(self, period, wave, vol, gain, env=0, length=1 << 30, sweep=0):
        self.period, self.wave, self.vol, self.gain, self.env, self.length, self.sweep = period, wave, vol, gain, env, length, sweep
        self.pace, self.turn, self.pos, self.left, self.lfsr = abs(env), sweep >> 4, 0, period if wave else 0, 0x7FFF
        self.taps = 0x4040 if wave == () else 0x4000

    def slide(self):
        """every pace-th 1/128 s the frequency a part of itself up or down; stopped when the next one would be past 11 bits"""
        self.turn -= 1
        if self.sweep and not self.turn:
            f, part = 2048 - self.period // 4, self.sweep & 7
            f += -(f >> part) if self.sweep & 8 else f >> part
            self.turn, self.period = self.sweep >> 4, (2048 - f) * 4
            if not self.sweep & 8 and f + (f >> part) > 2047:
                self.length = 0

    def level(self):
        """a scan line of 268 clocks, a clock at a time, in quarters of a level: 15 * 16 all the time are 60"""
        if self.wave and self.period < 268 * 2 / len(self.wave):    # more than half a wave a line: only its mean is heard
            return self.vol * self.gain * sum(self.wave) * 60 // (240 * len(self.wave))
        high = 0
        for _ in range(268):
            while not self.left:
                self.left, self.pos = self.period, self.pos + 1
                b = (self.lfsr ^ self.lfsr >> 1) & 1
                self.lfsr = self.lfsr >> 1 & ~self.taps | b * self.taps
            high += self.wave[self.pos % len(self.wave)] if self.wave else ~self.lfsr & 1
            self.left -= 1
        return self.vol * self.gain * high * 62 >> 16               # 62 / 65,536: 60 / (240 * 268)


def sound(starts, frames):
    """the levels of so many frames, 262 each, as a hash: 30 at rest, a quarter of a level less its running mean (1/64 of the way a sample)
    3/8 of one, capped. starts: a sample's four channels"""
    now, h, clock, step, mean = [], 0x811C9DC5, 0, 0, 0
    for n in range(frames * 262):
        if n in starts:
            for new, old in zip(starts[n], now):
                new.pos = old.pos if new.wave in DUTY else 0        # (a start leaves a square's step where it was)
            now = starts[n]
        d = sum(c.level() for c in now if c.length > 0) - (mean >> 6)
        mean += d
        h = (h ^ min(max(30 + (d * 3 >> 3), 0), 60)) * 0x01000193 & 0xFFFFFFFF
        clock += 268
        if clock >= 8192 * (step + 1):          # the 512 Hz sequencer: lengths, every fourth step the sweep, every eighth the envelopes
            for c in now:
                if step & 3 == 2:
                    c.slide()
                c.length -= not step & 1
                c.pace -= step & 7 == 7
                if c.env and not c.pace:
                    c.pace, c.vol = abs(c.env), min(15, max(0, c.vol + (1 if c.env > 0 else -1)))
            step += 1
    return h


# ---------------------------------------------------------------- the games
MAIN = '''
start: di : ld sp,$DFFE : call off
	ld a,$E4 : ldh ($48),a : ld a,$1B : ldh ($49),a			; the sprites' palettes
	ld hl,dma : ld de,$FF90 : ld bc,8 : call copy
	ld hl,tiles : ld de,$8000 : ld bc,$1800 : call copy
	ld hl,map1 : ld de,$9800 : ld bc,$800 : call copy : ld a,oam1>>8 : call $FF90
	ld a,56 : ldh ($4A),a : ld a,split1&255 : ld b,8 : call show
	ld c,77 : call offc												; in the middle of the screen: 77 lines of it are drawn
	ld bc,12541 : lcd5: dec bc : ld a,b : or c : jr nz,lcd5			; 5 frames, 28 clocks a turn
	ld hl,map2 : ld de,$9800 : ld bc,$800 : call copy : ld a,oam2>>8 : call $FF90
	ld hl,fill : ld de,$C000 : ld bc,360 : call copy				; (the third scene's, where nothing is found)
	ld a,0 : ldh ($4A),a : ld a,split2&255 : ld b,8 : call show
	call off
	ld hl,probe : ld de,$C800 : ld bc,$E00 : call copy				; into RAM: $0000 is switched too. (More than any list: the time it
																	; takes brings all four games to the same frame)
	ld hl,$C800+list-probe : ld de,$C000 : call $C800
	ld hl,$C000 : ld de,$9800 : ld a,18								; what they found, 18 rows of 20: the tiles of those numbers
rows: push af : ld bc,20 : call copy : ld a,e : add 12 : ld e,a : ld a,d : adc 0 : ld d,a : pop af : dec a : jr nz,rows
	ld a,split3&255 : ld b,4 : call show
	ld hl,sound1 : call sound : ld b,8 : call wait
	ld hl,sound2 : call sound : ld b,40 : call wait
	ld hl,sound3 : call sound : ld b,8 : call wait
	ld hl,sound4 : call sound
	db $D3															; no such opcode

sound: ld b,$FF : ld a,(hl+) : ld c,a : or a : jr z,go				; registers of channels that are silent
	ld a,(hl+) : ld (bc),a : jr sound
go: ldh a,($44) : cp 10 : jr nz,go									; 20 lines after the frame's start: what starts them
trig: ld a,(hl+) : ld c,a : or a : ret z : ld a,(hl+) : ld (bc),a : jr trig

show: ldh ($81),a : call vregs : ldh a,($82) : ldh ($40),a			; the LCD on with split list a
	ld a,$40 : ldh ($41),a : ld a,3 : ldh ($FF),a : ld a,0 : ldh ($0F),a : ei
wait: ld hl,$FF80 : ld (hl),0 : wait1: halt : nop : ld a,(hl) : cp b : jr nz,wait1 : ret				; b frames
off: ld c,145 : offc: di : off1: ldh a,($44) : cp c : jr nz,off1 : ld a,0 : ldh ($40),a : ret			; the LCD off at line c
dma: ldh ($46),a : ld a,40 : dma1: dec a : jr nz,dma1 : ret			; the sprites from page a, in HRAM: for 160 cycles there is no other memory
copy: ld a,(hl+) : ld (de),a : inc de : dec bc : ld a,b : or c : jr nz,copy : ret

vblank: push af : push hl : ldh a,($80) : inc a : ldh ($80),a : call vregs : ldh a,($82) : ldh ($40),a : pop hl : pop af : reti
vregs: ldh a,($81) : ld l,a : ld h,split1>>8 : ld a,(hl+) : ldh ($82),a : jr regs
stat: push af : push hl : ldh a,($83) : ld l,a : ld h,split1>>8
hblank: ldh a,($41) : and 3 : jr nz,hblank : ld a,(hl+) : ldh ($40),a : call regs : pop hl : pop af : reti
regs: ld a,(hl+) : ldh ($43),a : ld a,(hl+) : ldh ($42),a : ld a,(hl+) : ldh ($47),a : ld a,(hl+) : ldh ($4B),a
	ld a,(hl+) : ldh ($45),a : ld a,l : ldh ($83),a : ret
'''
PROBE = '''
next: ld a,(hl+) : or a : ret z : dec a : jr z,write				; 0 the end; 1 address value: a write; 2 address: a read
	ld a,(hl+) : ld c,a : ld a,(hl+) : ld b,a : ld a,(bc) : ld (de),a : inc de : jr next
write: ld a,(hl+) : ld c,a : ld a,(hl+) : ld b,a : ld a,(hl+) : ld (bc),a : jr next
'''


PAD = 0x96                                      # held down all the time (cv.pad): B, Select, Right, Down


# MMM01's registers as Pan Docs has them, by address: a field, its first bit, how many, and what holds it as it is: 'map' (the game is mapped),
# 'lock' (the mode's), or a mask, bit by bit (not by the lowest of rommask's five)
MMM01 = {0: (('on', 0, 4, ''), ('rammask', 4, 2, 'map'), ('map', 6, 1, 'map')), 0x2100: (('low', 0, 5, 'rommask'), ('mid', 5, 2, 'map')),
         0x4000: (('ramlow', 0, 2, 'rammask'), ('ramhigh', 2, 2, 'map'), ('high', 4, 2, 'map'), ('lock', 6, 1, 'map')),
         0x6000: (('mode', 0, 1, 'lock'), ('rommask', 1, 5, 'map'), ('multi', 6, 1, 'map'))}


def probes(mbc, rom, has=True, before=(), program=(0,)):
    """every bank of a ROM and of its RAM through its mapper, and the I/O: the list for PROBE, and the bytes it must find. has: RAM. before: what
    an MMM01's menu writes, the last of it maps the game. program: the banks that hold the program, so no marks"""
    ops, want, ram, banks = [], [], [bytearray(b'\xFF' * 8192) for _ in range(4)], len(rom) >> 14
    reg, clock = {0: 0, 0x2100: 1, 0x3000: 0, 0x4000: 0, 0x6000: 0}, [12, 34, 5, 0xA5, 0xC1]
    size, high = (512, 0xF0) if mbc == 2 else (8192, 0)     # MBC2: 512 half bytes, over and over
    m = dict.fromkeys((f[0] for r in MMM01.values() for f in r), 0)
    # HuC3's clock: the command, its answer, the access address, the half bytes (the core keeps $00-$07 alone)
    huc3 = {'said': 0, 'got': 0, 'at': 0, 'mem': bytearray(256)}
    wide = [0, 1]                               # the 32K banks' types: what is mapped, and whether it still can be changed (M161)

    def place():
        """the ROM banks at $0000 and $4000, what is at $A000: a RAM bank; from 8 the clock's registers; from 256 a byte that is just read"""
        lo, hi, on = reg[0x2100], reg[0x4000], reg[0] & 15
        def on_a(r, on=on):
            return r if on == 10 and (has or r > 7) else 0x1FF
        if mbc in (1, '1m'):                    # 5 bits, never 0, under 2 more; mode 1: those two for $0000 and the RAM too. A multicart
            both, w = hi if reg[0x6000] else 0, 32 if mbc == 1 else 16      # has only 4 of the 5 wired, and all 5 say whether it is 0
            return both * w & banks - 1, (hi * w | (lo & w - 1 if lo & 31 else 1)) & banks - 1, on_a(both)
        if mbc == 2:                            # 4 bits, never 0, where the address has bit 8
            return 0, lo & 15 or 1, on_a(0)
        if mbc == 'mmm01':
            if not m['map']:
                return banks - 2, banks - 1, 0x1FF
            two, mask = m['ramlow'], m['rommask'] & 30
            base = two if m['mode'] else two & m['rammask']
            mid0, mid1, r = (base, two, m['mid']) if m['multi'] else (m['mid'], m['mid'], base)
            return ((m['high'] << 7 | mid0 << 5 | m['low'] & mask) & banks - 1,
                    (m['high'] << 7 | mid1 << 5 | m['low'] | (not m['low'] & ~mask)) & banks - 1, on_a(r, m['on']))
        if mbc == 'huc1':                       # bank 0 at $4000 too; its RAM is never off; $E: the infrared, dark
            return 0, lo & 63 & banks - 1, 0x1C0 if on == 14 else hi & 3
        if mbc == 'huc3':                       # 0: the RAM, read only; $C: the clock's answer
            return 0, lo & 127 & banks - 1, {0: hi & 3, 10: hi & 3, 12: 0x180 | huc3['said'] & 0x70 | huc3['got'], 14: 0x1C0}.get(on, 0x1FF)
        if mbc in ('wisdom', 'm161'):
            return wide[0] * 2 & banks - 1, wide[0] * 2 + 1 & banks - 1, 0x1FF
        return 0, ((lo & 127 or 1) if mbc == 3 else reg[0x3000] << 8 | lo) & banks - 1, on_a(hi)

    def write(a, v):
        ops.append(struct.pack('<BHB', 1, a, v))
        r, on = place()[2], reg[0] & 15
        if a < 0x8000 and mbc == 'wisdom':      # by the address alone
            wide[0] = a & 255
        elif a < 0x8000 and mbc == 'm161':      # by the value, once until the power goes
            wide[:] = (v & 7 if wide[1] else wide[0]), 0
        elif a in reg and mbc == 'mmm01':
            for f, at, n, by in MMM01[a]:
                hold = m[by] & 30 if by == 'rommask' else m[by] if by == 'rammask' else -m[by] if by else 0
                m[f] = m[f] & hold | v >> at & (1 << n) - 1 & ~hold
        elif a in reg:
            reg[a] = v
        elif mbc == 'huc3' and on == 11:
            huc3['said'] = v & 127
        elif mbc == 'huc3' and on == 13 and not v & 1:      # done: 1 reads, 3 writes, both go on to the next; 4, 5 the address; 6 2: "ready"
            c, x, at = huc3['said'] >> 4, huc3['said'] & 15, huc3['at']
            if c == 3 and at < 8:
                huc3['mem'][at] = x
            huc3['got'] = huc3['mem'][at] if c == 1 else 1
            huc3['at'] = {1: at + 1 & 255, 3: at + 1 & 255, 4: at & 0xF0 | x, 5: at & 15 | x << 4}.get(c, at)
        elif r < 4 and not (mbc == 'huc3' and on == 0):
            ram[r][a & size - 1] = v | high

    def read(*at):
        for a in at:
            ops.append(struct.pack('<BH', 2, a))
            b0, b1, r = place()
            want.append(rom[(b1 if a & 0x4000 else b0) << 14 | a & 16383] if a < 0x8000 else r & 255 if r > 255 else
                        ram[r][a & size - 1] if r < 4 else clock[r - 8])

    read(0xA000)                                # switched off
    if before:                                  # MMM01: the last 32K whatever is written, until the game is mapped
        read(0x00F0)
        for a, v in before:
            write(a, v)
            read(0x40F0)
    if mbc == 'm161':
        read(0x00F0, 0x40F0)
        write(0x5555, 0xF8 | program[-1] >> 1)
        read(0x00F0, 0x40F0, 0x4DF0)
        write(0x2100, 1)
    for n in range(banks):
        if mbc == 'wisdom':
            if n & 1:
                continue
            write((n * 37 & 127) << 8 | n >> 1 | 0xC0, ~n & 255)    # (the address bits past the ROM's end: the same banks again)
            read(0x00F0, 0x0000 | (n >> 1) % 32 << 9 | 0x1F0) if n else read(0x00F0)
        else:
            write(0x2100, n)
        if mbc in (1, '1m') or m['multi']:
            write(0x4000, n >> (4 if mbc == '1m' else 5))
        read(0x40F0, 0x4000 | n % 32 << 9 | 0x1F0) if place()[1] not in program else read(0x40F0)
        if n % 32 == 0 and mbc not in (1, 2, 3, 5):
            read(0x00F0)
    if mbc == 5:
        write(0x3000, 1)                        # bit 8: past the end, the same banks again
        read(0x40F0)
        write(0x3000, 0)
    else:
        write(0x2100, 0xE3 if mbc == 1 else 0x83)       # bits it doesn't have
        read(0x40F0)
    if mbc == '1m':
        write(0x2100, 0x10)                     # not 0, though the 4 bits that are wired are
        read(0x40F0)
    write(0, 10)
    if mbc not in (2, 3, 5):
        write(0x6000, 1)
    for n in range(4):                          # the RAM: $FF at first; all four banks written, then read
        write(0x4000, n)
        read(0xA000)
        write(0xA000, 0x50 + n), write(0xBFFF, 0x60 + n)
    for n in range(4):
        write(0x4000, n)
        read(0xA000, 0xBFFF, 0x00F0)
    if mbc == 'mmm01':                          # mode 0
        write(0x6000, 0)
        for n in 1, 3:
            write(0x4000, n)
            read(0xA000, 0x00F0, 0x40F0)
    if mbc == 'huc1':                           # the infrared: lit, seen by nobody, and the RAM under it left alone
        write(0, 0xFE)
        read(0xA000, 0xBFFF)
        write(0xBFFF, 1)
        write(0, 0xF0)
        read(0xBFFF)
    if mbc == 'huc3':
        write(0, 0xF0)
        write(0xBFFF, 0x77)
        read(0xBFFF)
        for v in 11, 13, 15, 1, 8, 14:          # (the command's place, "ready", three that are nothing, the infrared)
            write(0, v)
            read(0xA000)
        write(0xA000, 1)

        def ask(c, back=False):
            write(0, 11), write(0xA000, c), write(0, 13), write(0xA000, 0xFF), write(0xA000, 0xFE), read(0xB123)    # (bit 0 set: not yet)
            if back:
                write(0, 12), read(0xA000)
        ask(0x62, True)                         # is it there?
        ask(0x4E), ask(0xDF)                    # address $FE (bit 7 of a command isn't there)
        for v in 9, 6, 3, 12:                   # over the end, to $01 (what isn't kept reads 0)
            ask(0x30 | v)
        ask(0x40), ask(0x50), ask(0x10, True), ask(0x10, True), ask(0x4F), ask(0x5F), ask(0x10, True), ask(0x10, True)
        write(0, 10)
        read(0xBFFF)
    if mbc == 3:                                # the clock: stopped, set, taken, read
        for r, v in [(4, 0x40)] + [*enumerate(clock)]:
            write(0x4000, 8 + r), write(0xA000, v)
        write(0x6000, 0), write(0x6000, 1)
        for r in range(5):
            write(0x4000, 8 + r)
            read(0xA000, 0xBFFF)
        write(0x4000, 2)
        read(0xBFFF)
    write(0, 0)
    read(0xA000)

    def io(r, v, *back):
        """v to $FF00 + r, 88 clocks; then the registers to read, 92 each, and what they must say"""
        ops.append(struct.pack('<BHB', 1, 0xFF00 | r, v))
        for at, w in back:
            ops.append(struct.pack('<BH', 2, 0xFF00 | at)), want.append(w)
    io(0, 0x20, (0, 0xE0 | 15 ^ PAD >> 4)), io(0, 0x10, (0, 0xD0 | 15 ^ PAD & 15))      # the pad: a row's bit 0 reads it, a button down is 0
    io(0x25, 0), io(0x12, 0xF0), io(0x14, 0x80, (0x26, 0xF1)), io(0x12, 0, (0x26, 0xF0))       # a channel on, unheard, and off by its converter
    # a serial byte, then DIV from 0 and 88 clocks later TIMA from $E8 to $FF over and over, 16 clocks a count. The first read is 51 writes on,
    # 4,564 clocks after DIV's 0: the byte (4,096) is over, DIV is read at 4,656, TIMA at 4,748
    for r, v in (0x0F, 0), (0x06, 0xE8), (0x05, 0xE8), (0x02, 0x81), (0x04, 0), (0x07, 5), *[(0x80, 0)] * 49:
        io(r, v)
    io(0x80, 0, (0x0F, 0xEC), (0x04, 4656 >> 8), (0x05, 0xE8 + ((4748 >> 4) - (88 >> 4)) % 24)), io(0x07, 0)
    # LYC = LY = 0: not looked at while the LCD is off; at once when it is switched on, with the interrupt
    io(0x45, 0, (0x41, 0xC0)), io(0x0F, 0, (0x0F, 0xE0)), io(0x40, 0x80, (0x0F, 0xE2)), io(0x40, 0)
    for a in 0x4000, 0x6000:                    # the program at $0000 again
        write(a, 0)
    assert place()[0] in program
    return b''.join(ops) + b'\0', want


Z, DARKER, BRIGHTER = 0x17, 0x0E, 0x0F          # KBCODEs: Z - =
KEYS = {10: Z, 12: DARKER, 14: Z, 17: Z, 19: Z, 24: DARKER, 25: DARKER, 26: BRIGHTER, 27: BRIGHTER, 28: Z, 29: Z, 36: DARKER, 37: DARKER,
        38: DARKER, 39: DARKER, 40: BRIGHTER, 41: BRIGHTER, 42: BRIGHTER, 43: BRIGHTER, 44: BRIGHTER, 45: DARKER, 96: BRIGHTER}


def functional(name, mbc, kind, code, ram=3, size=0, title=b'', dest=0, home=0, before=()):
    """dest: $014A. home: the bank at $0000 after the probes, with the program in it too; an MMM01's program starts in the last bank but one, under
    the only header that counts"""
    rnd, rom = random.Random(mbc), cart(kind, code, ram, size)
    menu = (len(rom) >> 14) - 2 if mbc == 'mmm01' else 0
    rom[0x134:0x134 + len(title)], rom[0x14A] = title, dest
    if mbc == '1m':
        rom[0x40104:0x40134] = LOGO
    tiles = bytearray(rnd.choice((0, 255, rnd.randrange(256))) for _ in range(0x1800))
    tiles[0xFE0:0xFE4], tiles[0xFF0:0xFF4] = b'\xFF\0\x03\0', b'\x3F\xC0\0\xC0'        # see fill
    maps = [bytes(rnd.randrange(256) for _ in range(0x800)) for _ in range(2)]
    # 40 sprites, on some lines more than ten, over every edge, every flip and palette, some behind the background
    oams = [bytes(v for i in range(40) for v in (rnd.choice((rnd.randrange(170), 60 + i // 4)), rnd.randrange(176), rnd.randrange(256),
                                                 rnd.randrange(16) << 4)) for _ in range(2)]
    # in the first the window goes off at line 80 and comes back at 104, where it was; in the second it is the last 4 pixels from line 50 on and
    # the background goes off at 100. The third's split is asked for at line 144, with VBlank: VBlank's handler goes first, or the split
    # would be undone; its own waits for line 0's HBlank
    splits = [[(0, 0xF3, 5, 3, 0xE4, 100), (80, 0x8B, 77, 200, 0x1B, 100), (104, 0xB3, 254, 90, 0xD2, 37)],
              [(0, 0xE7, 0, 0, 0xE4, 7), (50, 0xB7, 131, 17, 0x6C, 163), (100, 0x86, 9, 9, 0xE4, 0)],
              [(0, 0x91, 0, 0, 0x1B, 0), (1, 0x91, 0, 0, 0xE4, 0)]]
    # a sweep up to the channel's stop; the four channels with a sweep down, envelopes and lengths; the highest pitches, one past hearing;
    # off
    wave = bytes(i * 29 + 7 & 255 for i in range(16))
    sounds = [bytes((0x26, 0x80, 0x25, 0xFF, 0x24, 0x77, 0x10, 0x14, 0x11, 0x80, 0x12, 0xF0, 0x13, 0, 0, 0x14, 0x85, 0)),
              bytes((0x25, 0xDB, 0x24, 0x35, 0x10, 0x3D, 0x11, 0x80, 0x12, 0xF1, 0x13, 0, 0x16, 0xC0 | 54, 0x17, 0x4A, 0x18, 0x83,
                     0x1A, 0x80, 0x1B, 156, 0x1C, 0x40, 0x1D, 0x21, 0x21, 0xA3, 0x22, 0x35, *(v for i in range(16) for v in (0x30 + i, wave[i])), 0,
                     0x14, 0x87, 0x19, 0xC5, 0x1E, 0xC6, 0x23, 0x80, 0)),
              bytes((0x25, 0xFF, 0x24, 0x77, 0x10, 0, 0x11, 0x40, 0x12, 0xF0, 0x13, 0xFF, 0x16, 0, 0x17, 0xF0, 0x18, 0xEF,
                     0x1C, 0x20, 0x1D, 0xF7, 0x21, 0xF0, 0x22, 8, 0,
                     0x14, 0x87, 0x19, 0x87, 0x1E, 0x87, 0x23, 0x80, 0)), bytes((0, 0x26, 0, 0))]
    names, at = {}, 0x400
    for k, b in (('oam1', oams[0]),
                 *((f'split{i + 1}', b''.join(bytes((*r[1:], 144 if i == 2 else s[j + 1][0] - 1 if j + 1 < len(s) else 200)) for j, r in enumerate(s)))
                   for i, s in enumerate(splits)),                  # (with the line before the next one's: written in its HBlank)
                 ('oam2', oams[1]), *((f'sound{i + 1}', b) for i, b in enumerate(sounds)), ('tiles', tiles), ('map1', maps[0]), ('map2', maps[1])):
        at += -at % 256 if k == 'oam2' else 0                       # (a DMA's source is a page; the splits share one)
        names[k] = at
        rom[at:at + len(b)] = b
        at += len(b)
    names['probe'], names['list'] = at, assemble(rom, at, PROBE, {})
    # a tile a row: made-up lines of few kinds, for every pair of greys. The last row is for a tie: under 10/12 the two pixels of dark on dark
    # are as far from black as a checker of black and 10 would be, and stay black
    fill = bytes(t for t in rnd.sample(range(256), 17) for _ in range(20)) + b'\xFE' * 19 + b'\xFF'
    names['fill'] = 0x3E80
    rom[0x3E80:0x3E80 + 360] = fill
    ops, want = probes(mbc, rom, ram > 0, before, (0, menu, home))
    rom[names['list']:names['list'] + len(ops)] = ops
    assert names['list'] + len(ops) < min(0x3E80, at + 0xE00)
    assert assemble(rom, 0x150, MAIN, names) <= 0x400
    assemble(rom, 0x40, 'jp vblank', names), assemble(rom, 0x48, 'jp stat', names)
    for b in {menu, home} - {0}:
        rom[b << 14:b + 1 << 14] = rom[:0x4000]
        rom[b << 14 | 0xF0] = b
    if menu:                                    # the first game's own header: another type, a colour game's, a wrong sum
        rom[0x143], rom[0x147], rom[0x14D] = 0xC0, 0x22, 0x55
    save(f'{name}.gb', done(rom, menu << 14))

    found = bytearray(0x800)
    for i, v in enumerate(bytes(want) + fill[len(want):]):
        found[i // 20 * 32 + i % 20] = v
    one, two, three = (shades(tiles + m, o, s, wy, (0xE4, 0x1B)) for m, o, s, wy in zip([*maps, found], [*oams, bytes(160)], splits, (56, 0, 0)))
    white = [[3] * 160] * 144                   # the LCD off, and a line it doesn't come to any more
    # From which frame on each shows. The numbers are read off a run of the core; that each comes a whole frame after the LCD is switched on is
    # the console's, and the frame before each is compared too. From 94 on the processor is locked up: no VBlank handler inverts line 0
    scenes = {0: white, 8: one, 15: one[:77] + white[77:], 16: white, 23: two, 30: white, 34: three, 94: [[3 - c for c in three[0]]] + three[1:]}
    setting, zoom = 3, False                    # (a game starts one step under the brightest)
    for f in range(100):
        lines, key = scenes.get(f) or lines, KEYS.get(f)
        if key == Z:
            zoom = not zoom
        elif key:
            setting = max(setting - 1, 0) if key == DARKER else min(setting + 1, 4)
        if key or f in scenes or f + 1 in scenes or f == 99:
            save(f'{name}-{f:05d}.pgm', pgm(lines, setting, zoom))
    return wave


def worst(name, square, wave):
    """a megabyte on MBC5 that never HALTs: another bank every 8 lines, read 16 bytes apart, each a miss; ten 8 x 16 sprites on every line,
    each over a word's edge, flipped, behind the background, the last the first to draw; the window from the middle on; all channels loud.
    (Its sprite DMAs don't wait 160 cycles in HRAM as the console needs: that much more reading)"""
    rnd, rom, names = random.Random(5), cart(0x1B, 5, 0), {'list': 0x3400, 'wave': 0x3480}
    rom[0x1000:0x2800] = bytes(rnd.randrange(256) for _ in range(0x1800))
    rom[0x2800:0x3000] = bytes(rnd.randrange(256) for _ in range(0x800))
    for t in range(3):                          # three lists of sprites, for 63 lines each: moved in at lines 63 and 126
        rom[0x3000 + t * 256:0x30A0 + t * 256] = bytes(v for i in range(40) for v in (16 + t * 63 + i // 10 * 16, 164 - i % 10 * 16, rnd.randrange(256), 0xE0))
    assemble(rom, 0x150, f'''
	di : ld sp,$DFFE : off: ldh a,($44) : cp 145 : jr nz,off : ld a,0 : ldh ($40),a
	ld hl,$1000 : ld de,$8000 : ld bc,$2000 : call copy : ld hl,$3000 : ld de,$C000 : ld bc,$300 : call copy
	ld hl,wave : ld de,$FF30 : ld bc,16 : call copy : ld hl,list
regs: ld a,(hl+) : ld c,a : or a : jr z,main : ld b,$FF : ld a,(hl+) : ld (bc),a : jr regs
main: ei : ld b,1 : ld de,16
bank: ld a,b : ld ($2000),a : inc b : ld hl,$4000 : ld c,7
read: {' : '.join(['ld a,(hl) : add hl,de'] * 32)}
	dec c : jr nz,read : jr bank
copy: ld a,(hl+) : ld (de),a : inc de : dec bc : ld a,b : or c : jr nz,copy : ret
vblank: push af : ld a,63 : ldh ($45),a : ld a,$C0 : ldh ($46),a : pop af : reti
stat: push af : ldh a,($44) : cp 100 : jr nc,third : ld a,126 : ldh ($45),a : ld a,$C1 : ldh ($46),a : pop af : reti
third: ld a,200 : ldh ($45),a : ld a,$C2 : ldh ($46),a : pop af : reti
''', names)
    regs = bytes((0x26, 0x80, 0x24, 0x77, 0x25, 0xFF, 0x11, 0x80, 0x12, 0xF0, 0x13, square, 0x14, 0x87, 0x16, 0x80, 0x17, 0xF0, 0x18, square, 0x19, 0x87,
            0x1A, 0x80, 0x1C, 0x20, 0x1D, wave, 0x1E, 0x87, 0x21, 0xF0, 0x22, 0, 0x23, 0x80, 0x42, 3, 0x43, 3, 0x47, 0xE4, 0x48, 0xE4, 0x49, 0x1B,
            0x4A, 0, 0x4B, 92, 0x45, 63, 0x41, 0x40, 0x0F, 0, 0xFF, 3, 0x40, 0xF7, 0))
    rom[0x3400:0x3400 + len(regs)] = regs
    rom[0x3480:0x3490] = bytes(rnd.randrange(256) for _ in range(16))
    assemble(rom, 0x40, 'jp vblank', names), assemble(rom, 0x48, 'jp stat', names)
    save(name, done(rom))


def refuse():
    """the files gb_open sends back, and with what words"""
    good = done(cart(0x1B, 1, 3))

    def head(at, v):
        return done(bytearray(good[:at] + bytes((v,)) + good[at + 1:]))
    for i, (b, m) in enumerate((
            (good[:0x14D] + bytes((good[0x14D] ^ 1,)) + good[0x14E:], 'bad header checksum'), (good[:32256], 'file too short'),
            (head(0x143, 0xC0), 'for Game Boy Color only'), (head(0x147, 0x20), 'cartridge not supported'), (head(0x147, 0x0B), 'cartridge not supported'),
            (head(0x147, 0xFD), 'cartridge not supported'), (head(0x148, 2), 'size not as in its header'), (good[:-512], 'size not as in its header'),
            (head(0x148, 7), 'size not as in its header'), (head(0x147, 0xC0), 'cartridge not supported'), (head(0x149, 4), 'over 32K of cartridge RAM'),
            (head(0x149, 0xFF), 'over 32K of cartridge RAM'),
            (good[:32768] + bytes(0x104) + LOGO + bytes(0x13) + b'\x0B' + bytes(32768 - 0x148), 'bad header checksum'))):
        save(f'bad-{i}.gb', b)
        print(f'bad-{i}.gb GB: {m}', file=bad)


def png(f):
    """a grey or palette PNG's rows, a byte a pixel"""
    d, at, z, pal = open(f, 'rb').read(), 8, b'', None
    while at < len(d):
        n, t = struct.unpack('>I4s', d[at:at + 8])
        b = d[at + 8:at + 8 + n]
        if t == b'IHDR':
            w, h, bits, kind = struct.unpack('>IIBB', b[:10])
        elif t == b'PLTE':
            pal = b[::3]
        elif t == b'IDAT':
            z += b
        at += 12 + n
    z, step = zlib.decompress(z), {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind]
    n, rows, up = (w * step * bits + 7) // 8, [], bytearray(w * step)
    for y in range(h):
        how, r = z[y * (n + 1)], bytearray(z[y * (n + 1) + 1:(y + 1) * (n + 1)])
        for i in range(n):
            a, c = (r[i - step], up[i - step]) if i >= step else (0, 0)
            p = a + up[i] - c
            r[i] = r[i] + (0, a, up[i], a + up[i] >> 1, min((a, up[i], c), key=lambda v: abs(p - v)))[how] & 255
        up = r
        v = [r[x * step] if bits == 8 else r[x * bits >> 3] >> 8 - bits - (x * bits & 7) & (1 << bits) - 1 for x in range(w)]
        rows.append([pal[p] if pal else p * 255 // ((1 << bits) - 1) for p in v])
    return rows


if sys.argv[1] == 'png':
    p, r = open(sys.argv[2], 'rb').read()[-160 * 216:], png(sys.argv[3])
    n = sum(p[(3 * y + 1) // 2 * 160 + x] != (0, 4, 10, 14)[r[y][x] // 85] for y in range(144) for x in range(160))
    print(f'{n} pixels unlike {sys.argv[3].split("/")[-1]}')
    sys.exit(n > 0)
functional('mbc1', 1, 0x03, 5)
functional('mbc2', 2, 0x06, 3)
functional('mbc3', 3, 0x10, 6)
wave = functional('mbc5', 5, 0x1B, 5)
assert len(used) == sum(map(len, GREYS)), f'made-up lines with every pair of greys: {sorted(used)}'
functional('mbc1m', '1m', 0x03, 5)
functional('huc1', 'huc1', 0xFF, 0, size=1 << 20)       # (the header says 32K, as one homebrew file's does)
functional('huc3', 'huc3', 0xFE, 0x52, size=2 << 20)    # (... or nothing that means a size)
functional('wisdom', 'wisdom', 0, 0, 0, 1 << 20)
functional('wisdomc0', 'wisdom', 0xC0, 0, 0, 1 << 18, b'BIBLE', 0xD1)
functional('m161', 'm161', 0x10, 3, title=b'TETRIS SET', home=10)
functional('mbc3none', 3, 0, 4, 0)      # no mapper, no title, and over 32K as its header says: an MBC3 without RAM, as SameBoy has it
# MMM01: a game of 128K at bank 40 with RAM banks 2 and 3, the masks and the mode's lock tried before it is mapped; all 2 MB with one bank of
# RAM, the mode locked; the upper half of them without RAM, in both modes
functional('mmm01', 'mmm01', 0x0D, 5, home=40, before=((0x2100, 0x28), (0x6000, 0x31), (0x2100, 0x37), (0x4000, 2), (0, 0x20), (0x4000, 0x41),
                                                      (0x6000, 0x30), (0x4000, 1), (0, 0x6A)))
functional('mmm01x', 'mmm01', 0x0C, 6, before=((0x2100, 0x40), (0x6000, 0x41), (0x4000, 0x40), (0, 0x4A)))
functional('mmm01y', 'mmm01', 0x11, 6, 0, home=64, before=((0x6000, 0x41), (0x4000, 2), (0, 0x20), (0, 0x6A)))
save('keys.txt', ' '.join(f'{f}:k={k:X}' for f, k in KEYS.items()).encode())
half = [v >> 4 * i & 15 for v in wave for i in (1, 0)]
START = 37, 45, 85, 93                          # the frames the program comes to its sounds in, and to silence: read off a run too
save('sound.txt', b'%08x\n' % sound({START[0] * 262 + 34: [Channel((2048 - 0x500) * 4, DUTY[2], 15, 16, sweep=0x14)], START[1] * 262 + 34: [
    Channel((2048 - 0x700) * 4, DUTY[2], 15, 10, -1, sweep=0x3D), Channel((2048 - 0x583) * 4, DUTY[3], 4, 6, 2, 10),
    Channel((2048 - 0x621) * 2, [v >> 1 for v in half], 1, 4, 0, 100), Channel(80 << 3, None, 10, 10, -3)], START[2] * 262 + 34: [
        Channel(4, DUTY[1], 15, 16), Channel(68, DUTY[0], 15, 16), Channel(18, half, 1, 16), Channel(8, (), 15, 16)], START[3] * 262 + 34: []}, 100))
worst('worst.gb', 0xEF, 0xF7)                   # just under what the core takes for past hearing: the most steps to follow
worst('worst-top.gb', 0xFF, 0xFF)               # the highest there are
# save.gb: 32K of RAM and a battery, filled from its first byte + 1 on, a page's first byte one more than the last page's: byte i is
# first + i + (i >> 8) (video_sim.mjs's saved=); nosave.gb: the same without the battery
for name, kind in ('save', 0x13), ('nosave', 0x12):
    rom = cart(kind, 1, 3)
    assemble(rom, 0x150, '''
        di : ld a,$0A : ld ($0000),a : xor a : ld ($4000),a : ld b,a
        ld hl,$A000 : ld a,(hl) : inc a : ld e,a
bank:   ld a,b : ld ($4000),a : ld hl,$A000
page:   ld a,e : ld c,0
byte:   ld (hl+),a : inc a : dec c : jr nz,byte
        inc e : ld a,h : cp $C0 : jr nz,page
        inc b : ld a,b : cp 4 : jr nz,bank
end:    jr end''', {})
    save(f'{name}.gb', done(rom))
with open(f'{sys.argv[1]}/bad.txt', 'w') as bad:
    refuse()
# what a battery keeps (session.c's NAME.SAV): each cartridge type gb_open takes, by the types with one in Pan Docs; the RAM's size by $0149. An MMM01's
# is in the header that counts, its last 32K's: the first says "no battery" here
with open(f'{sys.argv[1]}/battery.txt', 'w') as kept:
    for n, (kind, ram) in enumerate([(k, 3) for k in (0, 1, 2, 3, 5, 6, 8, 9, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0xFE, 0xFF)] +
                                    [(3, 0), (3, 1), (0x1B, 2), (6, 0), (0x1A, 2)]):
        save(f'battery-{n}.gb', done(cart(kind, 1, ram)))
        size = 0 if kind not in (3, 6, 9, 0x10, 0x13, 0x1B, 0x1E, 0xFE, 0xFF) else 512 if kind == 6 else (0, 8192, 8192, 32768)[ram]
        print(f'battery-{n}.gb {size} (type ${kind:02X}, $0149 {ram})', file=kept)
    for kind, size in (0x0D, 8192), (0x0C, 0):
        last = done(cart(kind, 1, 2))[:32768]
        save(f'battery-m{kind}.gb', done(cart(1, 1, 0))[:32768] + last)
        print(f'battery-m{kind}.gb {size} (MMM01, type ${kind:02X})', file=kept)
