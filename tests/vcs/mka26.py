#!/usr/bin/env python3
"""Made-up Atari 2600 cartridges and what they must show: nothing of anyone's game is in them.
    mka26.py DIR                           writes DIR/NAME.a26 for each, prints the names
    mka26.py NAME FRAME.ppm [KEY=VALUE..]  checks a frame that tests/cores/run.sh wrote of it. first=23 the TIA line of row 0; hues=, 16 hex digits,
                                           the hue shown for each; the inputs it ran on, in hex: porta=FF trig0=1 trig1=1 consol=7 sw=3F pot=E4,E4,E4,E4
                                           lat0=1 (0: fire was let go before the frame) at=00 (novs: the number of row 0) btn=F (hb0..: INPT0-3 as
                                           they must read, bits 0-3)
    mka26.py sound NAME sound.bin          checks its two tones, all frames but the first two
What a line must be is worked out here by painting spans, from the TIA's documented rules and numbers, not the way the core makes it:
a write that ends at CPU cycle T comes at pixel 3 T - 68; RESPx there puts a player 5 pixels on, RESMx and RESBL a missile or the ball 4;
in the blank a player is at 3, the others at 2."""
import sys

VSYNC, VBLANK, WSYNC, RSYNC, NUSIZ0, NUSIZ1, COLUP0, COLUP1, COLUPF, COLUBK, CTRLPF, REFP0 = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
PF0, PF1, PF2, RESP0, RESP1, RESM0, RESM1, RESBL, AUDC0, AUDC1, AUDF0, AUDF1, AUDV0, AUDV1, GRP0, GRP1 = range(13, 29)
ENAM0, ENAM1, ENABL, HMP0, HMP1, HMM0, HMM1, HMBL, VDELP0, VDELP1, VDELBL, RESMP0, RESMP1, HMOVE, HMCLR, CXCLR = range(29, 45)
REFP1 = 12
LDA, STA = 0xAD, 0x8D       # with an address
N, V, D, Z, C = 0x80, 0x40, 8, 2, 1     # the 6507's flags


class Rom:
    """A program for the window from org on. It counts the cycles of its line and the lines since VSYNC's end, so a write can be put
    at a cycle; want[line] is that line's 160 colours."""

    def __init__(self, org):
        self.org, self.code, self.want, self.line, self.t = org, bytearray(), {}, 0, 0
        self.b(0x78, 0xD8, 0xA2, 0xFF, 0x9A, 0xE8, 0x8A, 0x95, 0, 0xE8, 0xD0, 0xFB)      # SEI CLD, the stack, the TIA and the RAM cleared

    def b(self, *v):
        self.code += bytes(v)

    def op(self, op, a):        # an opcode with a 16-bit address, 4 cycles
        self.b(op, a & 255, a >> 8)
        self.t += 4

    def here(self):
        return self.org + len(self.code)

    def pad(self, t):           # NOPs, a BIT $80 for an odd cycle, until cycle t
        n = t - self.t
        assert n == 0 or n > 1, (self.line, self.t, t)
        if n & 1:
            self.b(0x24, 0x80)
        self.b(*[0xEA] * ((n - 3 * (n & 1)) // 2))
        self.t = t

    def strobe(self, reg, t=None):      # STA reg, its write ending at cycle t (none: at once)
        self.pad(t - 3 if t else self.t)
        self.b(0x85, reg)
        self.t += 3

    def poke(self, *rv, t=None):        # LDA #v STA reg, one after another
        for reg, v in rv:
            self.pad(t - 5 if t else self.t)
            self.b(0xA9, v & 255, 0x85, reg)
            self.t += 5

    def next(self, *want):      # the line ends; what it was: a background, then spans (x, width, colour), the last on top
        self.b(0x85, WSYNC)
        assert self.t <= 73, (self.line, self.t)
        if want:
            self.want[self.line] = paint(*want)
        self.line, self.t = self.line + 1, 0

    def skip(self, to):         # to line `to`
        self.b(0xA2, to - self.line, 0x85, WSYNC, 0xCA, 0xD0, 0xFB)
        self.line, self.t = to, 4

    def frame(self):            # VSYNC, three lines; the next line is 0
        self.top = self.here()
        self.poke((VSYNC, 2))
        self.next(), self.next(), self.next()
        self.poke((VSYNC, 0))
        self.next()
        self.line = 0

    def end(self, lines=262):
        self.skip(lines - 4)
        self.b(0x4C, self.top & 255, self.top >> 8)

    def put(self, rom, at):     # the program and the 6507's start address into a bank, whose last bytes are at `at` + $FFF
        o = at + (self.org & 0xFFF)
        assert len(self.code) <= 0xFD0 - (self.org & 0xFFF), len(self.code)
        rom[o:o + len(self.code)] = self.code
        rom[at + 0xFFC:at + 0xFFE] = bytes((self.org & 255, self.org >> 8))


def paint(back, *spans):
    row = [back & 0xFE] * 160
    for x, w, c in spans:
        for i in range(x, x + w):
            row[i % 160] = c & 0xFE
    return row


def bits(x, v, c, w=1):         # a byte's set bits as spans of w pixels, bit 7 first
    return [(x + i * w, w, c) for i in range(8) if v >> (7 - i) & 1]


COPIES = [(0,), (0, 16), (0, 32), (0, 16, 32), (0, 64), (0,), (0, 32, 64), (0,)]       # NUSIZx's, in pixels
CX = [(0, 2, 0x4000), (1, 2, 0x8000), (0, 3, 0x2000), (1, 3, 0x1000), (0, 5, 0x0800), (0, 4, 0x0400), (1, 5, 0x0200), (1, 4, 0x0100),
      (2, 5, 0x0080), (2, 4, 0x0040), (3, 5, 0x0020), (3, 4, 0x0010), (4, 5, 0x0008), (0, 1, 0x0002), (2, 3, 0x0001)]
# ... the 15 pairs of P0, P1, M0, M1, BL, PF, and each one's bit when bits 7, 6 of CXM0P ... CXPPMM are put together
B, C0, C1, CF = 0x84, 0x46, 0xD8, 0x2A      # a background and the other three registers' colours
TONES = {'tia': ((4, 3, 15), (1, 1, 8)), 'tone2': ((2, 1, 15), (15, 1, 8)), 'tone3': ((3, 1, 15), (7, 1, 8)), 'tone6': ((6, 1, 15), (14, 1, 8)),
         'tone8': ((8, 1, 15), (9, 1, 8)), 'tone12': ((12, 1, 15), (10, 1, 8)), 'tone0': ((0, 1, 15), (11, 1, 8)),
         'tone5': ((5, 1, 15), (13, 1, 8))}                     # each channel's AUDC, F, V


def black(r, latch=0):          # the lines to 22 with everything off (latch: $40, VBLANK keeps the fire buttons latched)
    r.frame()
    r.poke((VBLANK, 2 | latch), (NUSIZ0, 0), (NUSIZ1, 0), (CTRLPF, 0), (PF0, 0), (PF1, 0), (PF2, 0)), r.next()
    r.poke((GRP0, 0), (GRP1, 0), (GRP0, 0), (ENAM0, 0), (ENAM1, 0), (ENABL, 0), (VDELP0, 0), (REFP0, 0)), r.strobe(HMCLR), r.next()
    r.poke((COLUP0, C0), (COLUP1, C1), (COLUPF, CF), (COLUBK, B)), r.next()
    r.skip(22), r.poke((VBLANK, latch)), r.next()


def switches(inp):              # SWCHB: RESET (bit 0) is START, SELECT (bit 1) SELECT: CONSOL's own bits
    return (inp['sw'] & 0xFC) | (inp['consol'] & 3)


def tia(inp):
    r = Rom(0xF000)
    for i, v in enumerate(TONES['tia']):
        r.poke((AUDC0 + i, v[0]), (AUDF0 + i, v[1]), (AUDV0 + i, v[2]))
    black(r)

    # a colour a line, all 16 hues (bit 0 is dropped)
    for i in range(24):
        r.poke((COLUBK, 0x10 + i * 0x2B)), r.next(0x10 + i * 0x2B & 255)

    # each NUSIZ: a player's copies and widths, a missile's copies with a width of its own, the ball's widths
    r.poke((COLUBK, B)), r.strobe(RESP0, 30), r.strobe(RESM1, 35), r.strobe(RESBL, 65), r.next(B)       # pixels 27, 41, 131
    r.poke((GRP0, 0xC1), (ENAM1, 2), (ENABL, 2)), r.next()
    for n in range(8):
        w = 1 << (n & 3)
        r.poke((NUSIZ0, n), (NUSIZ1, n | (n & 3) << 4), (CTRLPF, (n & 3) << 4))
        r.next(B, (131, w, CF), *[(41 + d, w, C1) for d in COPIES[n]],
               *[s for d in COPIES[n] for s in bits(27 + d + (n in (5, 7)), 0xC1, C0, {5: 2, 7: 4}.get(n, 1))])     # (the wide ones a pixel late)

    # RESP0 in mid-picture: what has begun goes on, the other copies are the new place's, the new main one is the next line's first
    r.poke((NUSIZ0, 1), (GRP0, 0xFF), (NUSIZ1, 0), (CTRLPF, 0), (ENAM1, 0), (ENABL, 0)), r.next()
    r.strobe(RESP0, 50), r.next(B, (27, 8, C0), (43, 8, C0), (103, 8, C0))              # to 87
    r.next(B, (87, 8, C0), (103, 8, C0))
    r.strobe(RESP0, 53), r.next(B, (87, 8, C0), (112, 8, C0))                           # to 96, inside the copy at 87
    r.next(B, (96, 8, C0), (112, 8, C0))
    r.poke((GRP0, 0), (NUSIZ0, 0), (RESMP0, 2)), r.next(B)
    r.poke((RESMP0, 0), (ENAM0, 2)), r.next(B, (100, 1, C0))                            # the missile let go in its player's middle

    # HMOVE each way: 7, 1 left, 8, 1 right, none
    r.strobe(RESP0, 30), r.strobe(RESP1, 36), r.strobe(RESM0, 42), r.strobe(RESM1, 48), r.strobe(RESBL, 54), r.next()
    r.poke((HMP0, 0x70), (HMP1, 0x10), (HMM0, 0x80), (HMM1, 0xF0), (HMBL, 0), (GRP0, 0x80), (GRP1, 0x80), (ENAM1, 2), (ENABL, 2)), r.next()
    r.next(B, (27, 1, C0), (45, 1, C1), (62, 1, C0), (80, 1, C1), (98, 1, CF))
    moved = (20, 1, C0), (44, 1, C1), (70, 1, C0), (81, 1, C1), (98, 1, CF)
    r.strobe(HMOVE), r.next(B, *moved)                          # (all four registers shown: no black for the longer blank)
    r.next(B, *moved)
    r.poke((GRP1, 0), (ENAM1, 0)), r.strobe(HMCLR), r.next()
    r.strobe(HMOVE), r.next(B, *moved[::2], (0, 8, 0))          # nothing moves; the blank's 8 pixels more
    r.strobe(HMOVE, 73), r.next(B, *moved[::2])                 # late: no longer blank, and all 8 further left from the next line on
    r.poke((HMP0, 0x70), t=40), r.next(B, (12, 1, C0), (62, 1, C0), (90, 1, CF))
    r.strobe(HMOVE, 44), r.next(B, (12, 1, C0), (62, 1, C0), (90, 1, CF))               # in mid-line: its pulses are over before the blank
    r.poke((GRP0, 0), (ENABL, 0)), r.strobe(HMCLR), r.next(B, (62, 1, C0))
    # HMM0 changed at the pulse before its last: it never stops, 17 pixels a line (Cosmic Ark's stars), in four shapes
    r.poke((HMM0, 0x70)), r.strobe(RESM0, 54), r.next()                                 # 98
    r.strobe(HMOVE), r.poke((HMM0, 0x60), t=24), r.next(B, (0, 8, 0), (90, 2, C0))      # 91: one at 4 n + 3 starts a pixel early
    r.next(B), r.next(B, (57, 1, C0)), r.next(B, (40, 1, C0)), r.next(B, (22, 2, C0))   # 74: one at 4 n + 2 isn't seen; 57, 40, 23
    r.strobe(HMOVE), r.next(B, (13, 1, C0), (0, 8, 0))                                  # 4 pulses more, then 14 anew
    r.poke((ENAM0, 0), (PF1, 0xFF)), r.strobe(HMCLR), r.next()

    # colours changed in mid-line, the background's at pixel 52, the field's at 67: four in all
    r.poke((COLUBK, 0x30), (COLUPF, 0x1C)), r.poke((COLUBK, 0x96), t=40), r.poke((COLUPF, 0xC6), t=45)
    r.next(0x30, (52, 108, 0x96), (16, 32, 0x1C), (96, 32, 0xC6))
    # the playfield: again, mirrored, as the score, its second half another, under and over a player
    left = [(0, 4), (8, 4), (16, 4), (24, 4), (44, 4), (48, 8), (76, 4)]                # $50, $A1, $83
    r.poke((COLUBK, B), (COLUPF, CF), (PF0, 0x50), (PF1, 0xA1), (PF2, 0x83)), r.next()
    r.next(B, *[(x + d, w, CF) for x, w in left for d in (0, 80)])
    r.poke((CTRLPF, 1)), r.next(B, *[s for x, w in left for s in ((x, w, CF), (160 - x - w, w, CF))])
    r.poke((CTRLPF, 2)), r.next(B, *[s for x, w in left for s in ((x, w, C0), (x + 80, w, C1))])
    r.poke((PF0, 0xF0), (PF1, 0xFF), (PF2, 0), (GRP0, 0xFF)), r.next()
    r.poke((GRP1, 0xFF), (NUSIZ0, 4))                           # ... in a player's colour as high as that player: 0's over 1, 1's under 0
    r.next(B, (36, 8, C1), (0, 48, C0), (80, 48, C1), (12, 8, C0), (76, 8, C0))
    r.poke((PF0, 0x50), (PF1, 0xA1), (PF2, 0x83), (GRP0, 0), (GRP1, 0), (NUSIZ0, 0)), r.next()
    r.poke((CTRLPF, 0)), r.poke((PF1, 0x18), t=50)
    r.next(B, *[(x, w, CF) for x, w in left], *[(x + 80, w, CF) for x, w in left if not 16 <= x < 48], (108, 8, CF))
    r.poke((PF1, 0xA1), (GRP0, 0xFF)), r.next(B, *[(x + d, w, CF) for x, w in left for d in (0, 80)], (12, 8, C0))
    r.poke((CTRLPF, 4)), r.next(B, (12, 8, C0), *[(x + d, w, CF) for x, w in left for d in (0, 80)])
    # a player mirrored; its old graphics
    r.poke((CTRLPF, 0), (PF0, 0), (PF1, 0), (PF2, 0), (GRP0, 0x4F), (REFP0, 8)), r.next()
    r.next(B, *bits(12, 0xF2, C0))
    r.poke((REFP0, 0), (GRP1, 0), (GRP0, 0x33), (VDELP0, 1)), r.next()
    r.next(B, *bits(12, 0x4F, C0))
    r.poke((VDELP0, 0), (GRP0, 0)), r.next()
    # ... player 1's, which follow a write of GRP0, and the ball's, which follow one of GRP1
    r.poke((REFP1, 8), (GRP1, 0x4F)), r.next(B, *bits(36, 0xF2, C1))
    r.poke((REFP1, 0), (GRP0, 0), (GRP1, 0x33), (VDELP1, 1)), r.next(B, *bits(36, 0x4F, C1))
    r.poke((GRP0, 0)), r.next(B, *bits(36, 0x33, C1))
    r.poke((VDELP1, 0), (GRP1, 0)), r.next()
    r.poke((ENABL, 2), (GRP1, 0), (ENABL, 0), (VDELBL, 1)), r.next(B, (90, 1, CF))
    r.poke((GRP1, 0)), r.next(B)
    # the ball keeps the field's colour in a score, and is under a player or over it as the field is
    r.poke((VDELBL, 0), (ENABL, 2), (CTRLPF, 2)), r.next(B, (90, 1, CF))
    r.strobe(RESBL, 26), r.poke((GRP0, 0xFF), (CTRLPF, 0x30)), r.next(), r.next(B, (14, 8, CF), (12, 8, C0))
    r.poke((CTRLPF, 0x34)), r.next(B, (12, 8, C0), (14, 8, CF)), r.poke((ENABL, 0), (GRP0, 0)), r.next()

    # the collisions: two objects of the six on each other at a time, then all eight registers' bits 7, 6 as two rows of a player
    r.poke((NUSIZ0, 0x30), (NUSIZ1, 0x30), (CTRLPF, 0x30)), r.next()
    for o in range(5):
        r.strobe(RESP0 + o, 42), r.next(B)                      # 63, the missiles and the ball 62
    r.b(0xA0, 0)                                                # LDY #0
    loop, start, tables = r.here(), r.line, []
    for reg in (GRP0, GRP1, ENAM0, ENAM1, ENABL, PF2):
        tables.append(len(r.code) + 1)
        r.op(0xB9, 0), r.strobe(reg)                            # LDA table,Y
    r.strobe(CXCLR), r.next(), r.next()
    r.poke((GRP0, 0))
    for reg in (GRP1, ENAM0, ENAM1, ENABL, PF2):
        r.strobe(reg)
    for i in range(8):                                          # LDA CXr, twice ASL A, ROL $90 or $91
        r.b(0xA5, i, 0x0A, 0x26, 0x90 + (i >> 2), 0x0A, 0x26, 0x90 + (i >> 2))
    r.line, r.t = r.line + 2, 4
    r.next()
    for i in range(2):
        r.b(0xA5, 0x90 + i, 0x85, GRP0), r.next()
    r.b(0xC8, 0xC0, 15, 0xF0, 3, 0x4C, loop & 255, loop >> 8)   # INY, CPY #15, BEQ, JMP
    n = r.line - start
    for k, (_, _, bit) in enumerate(CX):
        for i in range(2):
            r.want[start + k * n + n - 2 + i] = paint(B, *bits(63, bit >> (8 - 8 * i) & 255, C0))
    r.line, r.t = start + 15 * n, 7
    r.poke((GRP0, 0)), r.next()

    # WSYNC written across a line's end stops for all of the next one. The timer: down one every 8 cycles, first a cycle after its write
    r.pad(75), r.b(0x85, WSYNC)
    r.line, r.t = r.line + 2, 0
    r.poke((COLUBK, 0x58)), r.next(0x58)
    for d, n in (40, 5), (41, 6):
        r.pad(8), r.b(0xA9, 0x6B), r.pad(8)
        r.t = 10
        r.op(STA, 0x295), r.pad(10 + d), r.op(LDA, 0x284), r.next()         # TIM8T, d cycles to INTIM's read
        r.strobe(COLUBK), r.next(0x6B - n)

    # the switches: each port's two halves, the buttons, as hues
    a = (inp['porta'] << 4 | inp['porta'] >> 4) & 255
    s = switches(inp)
    for port, v in (0x280, a), (0x282, s):
        r.op(LDA, port), r.b(0x29, 0xF0), r.strobe(COLUBK), r.next(v & 0xF0)
        r.op(LDA, port), r.b(0x0A, 0x0A, 0x0A, 0x0A), r.strobe(COLUBK), r.next(v << 4 & 0xF0)
    for i in range(2):
        r.b(0xA5, 12 + i, 0x29, 0x80), r.strobe(COLUBK), r.next(inp['trig%d' % i] << 7)
    r.poke((VBLANK, 2)), r.end()
    for i, at in enumerate(tables):
        r.code[at:at + 2] = bytes((r.here() & 255, r.here() >> 8))
        r.b(*[(0xFF, 0xFF, 2, 2, 2, 0xFF)[i] if i in k[:2] else 0 for k in CX])
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def odd(_):
    """What the books don't say, or was wrong here at first: each line as Stella 7.0 shows it"""
    r = Rom(0xF000)
    black(r)
    r.poke((COLUBK, B)), r.strobe(RESP0, 30), r.strobe(RESM1, 35), r.next(B)            # pixels 27, 41
    # NUSIZ0 changed inside the copy: its bits, $B5, go on in the new size, on the grid of the old start
    r.poke((GRP0, 0xB5)), r.next(B, *bits(27, 0xB5, C0))
    for n, m, t, *px in ((0, 5, 33, (27, 1), (29, 2), (32, 1), (34, 2)), (0, 7, 34, (27, 1), (29, 2), (32, 1), (34, 1)),
                         (5, 0, 34, (28, 2), (32, 4), (37, 1), (39, 1)), (7, 0, 36, (28, 4), (36, 7), (44, 1), (46, 1)),
                         (5, 7, 35, (28, 2), (32, 4), (38, 2), (44, 4)), (7, 5, 37, (28, 4), (36, 8), (46, 2), (50, 2))):
        r.poke((NUSIZ0, n)), r.poke((NUSIZ0, m), t=t), r.next(B, *[(x, w, C0) for x, w in px])
    r.poke((NUSIZ0, 0), (GRP0, 0)), r.next(B)
    # a missile's strobe while it shows: 8 pixels start again at the half they are in, 4 at once; then the strobe's own
    for n, t, w in (0x30, 37, 10), (0x30, 38, 9), (0x20, 37, 6), (0x30, 40, 8):
        r.poke((NUSIZ1, n), (ENAM1, 2)), r.strobe(RESM1, t), r.next(B, (41, w, C1))
        r.next(B, (3 * t - 64, 1 << (n >> 4), C1)), r.poke((ENAM1, 0)), r.strobe(RESM1, 35), r.next(B)
    # a strobe near the line's end: the new copy isn't begun in that line, so its rest isn't in the next one
    r.poke((NUSIZ1, 0), (GRP0, 0xFF)), r.strobe(RESP0, 73), r.next(B, (27, 8, C0))      # 156
    r.poke((COLUPF, C0)), r.next(B, (156, 4, C0))
    r.poke((COLUPF, CF)), r.next(B, (156, 8, C0))               # (a colour changed: else Stella shows the line before again)
    # ... unless it was on its way there already, or NUSIZ0 comes in the next line: that one's own rest is seen
    r.poke((NUSIZ0, 5), t=40), r.strobe(RESP0, 73), r.next(B, (0, 4, C0), (157, 3, C0))
    r.poke((COLUPF, C0)), r.next(B, (0, 13, C0), (157, 3, C0))
    r.poke((COLUPF, CF)), r.poke((NUSIZ0, 0), t=40), r.strobe(RESP0, 60), r.next(B, (0, 13, C0)), r.next(B, (117, 8, C0))
    r.strobe(RESP0, 73), r.next(B, (117, 8, C0)), r.poke((NUSIZ0, 5), t=40), r.next(B, (157, 3, C0))
    r.poke((COLUPF, C0)), r.next(B, (0, 13, C0), (157, 3, C0)), r.poke((COLUPF, CF)), r.poke((NUSIZ0, 0), t=40), r.next()
    # an HMOVE late in the line: 3 of its 15 pulses come in the next blank; this line goes on where it was, with what is written after it
    r.strobe(RESP0, 66), r.poke((GRP0, 0)), r.next(), r.poke((HMP0, 0x70)), r.strobe(HMOVE, 58), r.poke((GRP0, 0xFF)), r.poke((COLUBK, 0x30))
    r.next(B, (136, 24, 0x30), (135, 8, C0)), r.poke((COLUBK, B)), r.next(B, (132, 8, C0)), r.strobe(HMCLR), r.next()
    # VBLANK amid a line: what it blanks is black
    r.poke((VBLANK, 2), t=40), r.next(B, (53, 107, 0)), r.poke((VBLANK, 0), t=50), r.next(B, (0, 83, 0), (132, 8, C0))
    # the ball strobed near the longer blank's end, amid an HMOVE's pulses: three are still to come, for this very line
    r.poke((HMBL, 0x70), (CTRLPF, 0x20)), r.next()
    r.strobe(HMOVE), r.poke((ENABL, 2)), r.strobe(RESBL, 21), r.next(B, (7, 4, CF), (0, 8, 0), (132, 8, C0))
    r.poke((CTRLPF, 0), (ENABL, 0)), r.strobe(HMCLR), r.next()
    # RSYNC: the line ends there, and the objects have moved left by what it lacks
    r.strobe(RESP0, 60), r.next(B), r.next(B, (117, 8, C0))
    r.strobe(RSYNC, 50), r.want.update({r.line: paint(B, (85, 75, 0))})
    r.line, r.t = r.line + 1, -1
    r.next(B, (32, 8, C0)), r.poke((GRP0, 0)), r.next(B)
    # a missile let go by a player 2 wide: 7 pixels on
    r.poke((NUSIZ0, 5), (RESMP0, 2)), r.strobe(RESP0, 30), r.next(B)
    r.poke((RESMP0, 0), (ENAM0, 2)), r.next(B, (34, 1, C0)), r.poke((ENAM0, 0), (NUSIZ0, 0)), r.next()
    # the longer blank's 8 pixels: no object is seen there, but the pulses take each through its first pixels, and they collide
    r.strobe(RESP0, 10), r.strobe(RESP1), r.next(B)             # both 3
    r.pad(40), r.poke((GRP0, 0x80), (GRP1, 0x80)), r.strobe(CXCLR), r.next(B)
    r.strobe(HMOVE), r.pad(30), r.poke((GRP0, 0), (GRP1, 0)), r.next(B, (0, 8, 0))
    r.b(0xA5, 7, 0x29, 0x80), r.strobe(COLUBK), r.next(0x80)    # LDA CXPPMM, AND #$80
    # the timer: past 0 it is down one a cycle; once read, one every 8 cycles again, in step with its start
    r.b(0xA9, 1), r.op(STA, 0x295), r.pad(40), r.op(LDA, 0x284), r.next()               # TIM8T
    for t, v in (3, 0xE0), (9, 0xDA), (16, 0xD0):
        r.strobe(COLUBK), r.pad(t), r.op(LDA, 0x284), r.next(v)
    r.strobe(COLUBK), r.next(0xC6)
    # ... and set in the very cycle it passes 0 it goes on by the cycle, until read
    r.b(0xA9, 1, 0xA2, 0x60), r.op(STA, 0x295)
    r.t = 0
    r.pad(5), r.op(0x8E, 0x295), r.pad(20), r.op(LDA, 0x284), r.next()                  # STX TIM8T 9 cycles later
    r.strobe(COLUBK), r.next(0x60 - 15)
    # two of the opcodes nobody meant to be: LXA, ANE with the 6507's usual constant
    r.b(0xA9, 0, 0xAB, 0x5A), r.strobe(COLUBK), r.next(0x4A), r.b(0xA9, 0, 0xA2, 0xFE, 0x8B, 0x76), r.strobe(COLUBK), r.next(0x66)
    # a read of the TIA leaves its low 6 bits as they were on the bus: a pointer's last byte, an address's
    for a in 0x2502, 0x2C02:
        r.b(0xA9, a & 255, 0x85, 0x90, 0xA9, a >> 8, 0x85, 0x91, 0xA0, 0, 0xB1, 0x90, 0x29, 0x3F), r.next()                 # LDA ($90),Y
        r.strobe(COLUBK), r.next(a >> 8)
    r.b(0xA5, 0x0E, 0x29, 0x3F), r.strobe(COLUBK), r.next(0x0E)
    # a paddle that isn't there never charges (VBLANK lets none go here)
    r.b(0xA5, 8, 0x29, 0x80), r.strobe(COLUBK), r.next(0)
    # the playfield written amid PF1's own pixels, at each phase of its 4-pixel steps
    r.poke((COLUBK, B), (COLUPF, CF), (CTRLPF, 0), (PF1, 0)), r.next()
    for t, x in (30, 24), (31, 28), (32, 32), (33, 36):
        r.poke((PF1, 0)), r.poke((PF1, 0xFF), t=t), r.next(B, (x, 48 - x, CF), (96, 32, CF))
    r.poke((PF1, 0)), r.next()
    # a read-modify-write of WSYNC writes twice and stops the 6507 once: INC, SLO, a mirror's DEC; over the line's end, for all of the next one
    for t, n, *code in (10, 1, 0xE6, WSYNC), (20, 1, 7, WSYNC), (30, 1, 0xCE, 0x42, 5), (72, 2, 0xE6, WSYNC), (73, 2, 0xE6, WSYNC), (74, 2, 0xE6, WSYNC):
        r.poke((COLUBK, C0)), r.pad(t), r.b(*code)
        r.want.update({r.line + i: paint(C0) for i in range(n)})
        r.line, r.t = r.line + n, 0
        r.poke((COLUBK, B)), r.next(B)
    # a strobe at the last pixel of a copy twice, and four times as wide: it is whole; 4 clocks before a missile's: that one doesn't come
    r.poke((NUSIZ0, 5), (GRP0, 0xFF)), r.strobe(RESP0, 30), r.next(), r.strobe(RESP0, 37), r.next(B, (28, 16, C0))
    r.poke((NUSIZ0, 7), (HMP0, 0x10)), r.strobe(RESP0, 30), r.next(), r.strobe(HMOVE), r.next(), r.strobe(RESP0, 42), r.next(B, (27, 32, C0))
    r.poke((NUSIZ0, 3), (GRP0, 0)), r.strobe(RESM0, 30), r.next(B)
    r.poke((ENAM0, 2)), r.strobe(RESM0, 35), r.next(B, *[(x, 1, C0) for x in (26, 57, 73)]), r.poke((ENAM0, 0)), r.next(B)
    # a missile let go by a player 4 wide: 11 pixels on
    r.poke((NUSIZ1, 7), (RESMP1, 2)), r.strobe(RESP1, 30), r.next(B)
    r.poke((RESMP1, 0), (ENAM1, 2)), r.next(B, (38, 1, C1)), r.poke((ENAM1, 0), (NUSIZ1, 0)), r.next()
    # an HMOVE amid another's pulses: those end there. One at cycle 75 is the next line's, with its longer blank
    r.poke((NUSIZ0, 0), (HMP0, 0x70), (GRP0, 0x80)), r.strobe(RESP0, 50), r.next(), r.strobe(HMOVE), r.strobe(HMOVE, 9), r.next(B, (80, 1, C0), (0, 8, 0))
    r.strobe(RESP0, 50), r.next(), r.strobe(HMOVE, 75), r.b(0x85, WSYNC), r.want.update({r.line + 1: paint(B, (80, 1, C0), (0, 8, 0))})
    r.line, r.t = r.line + 2, 0
    r.next(B, (80, 1, C0)), r.poke((GRP0, 0)), r.strobe(HMCLR), r.next()
    # a star stops when HMxx gets the number of no pulse to come: 8
    r.poke((HMM0, 0x70), (ENAM0, 2)), r.strobe(RESM0, 54), r.next(), r.strobe(HMOVE), r.poke((HMM0, 0x60), t=24), r.next(), r.next()
    r.poke((HMM0, 0x80), t=31), r.next(), r.next(B, (57, 1, C0)), r.next(B, (57, 1, C0))
    # a fifth colour in a line: the host's four registers are taken, so it looks as the one before it, and those four stay
    r.poke((ENAM0, 0), (COLUBK, 0x10)), r.next(), [r.poke((COLUBK, v), t=40 + 8 * i) for i, v in enumerate((0x36, 0x5C, 0xC6, 0xE8))]
    r.next(0x10, (52, 108, 0x36), (76, 84, 0x5C), (100, 60, 0xC6)), r.poke((COLUBK, B)), r.next(B)
    r.end()
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def bcd(n):
    return n // 10 % 10 << 4 | n % 10


def dec(b):
    return (b >> 4) * 10 + (b & 15)


def sums(sub, a, v, c, d):
    """ADC or SBC #v: A and the flags. In decimal (d) as the NMOS chip has them: ADC's Z is the binary sum's, its N and V come before the high digit is
    mended; SBC's are all the binary difference's"""
    sg = lambda b, m=0x80: (b ^ m) - m                          # with its sign
    s, t = (a - v - 1 + c, sg(a) - sg(v) - 1 + c) if sub else (a + v + c, sg(a) + sg(v) + c)
    A, f = s & 255, N * (s >> 7 & 1) | Z * (s & 255 == 0) | V * (not -128 <= t <= 127) | C * (s >= 0 if sub else s > 255)
    if d and sub:
        A = bcd(dec(a) - dec(v) - 1 + c)
    elif d:
        s, low = dec(a) + dec(v) + c, (a & 15) + (v & 15) + c > 9
        A, f = bcd(s), N * ((a >> 4) + (v >> 4) + low >> 3 & 1) | f & Z | V * (not -8 <= sg(a >> 4, 8) + sg(v >> 4, 8) + low <= 7) | C * (s > 99)
    return A, f | D * d


def cpu(inp):
    """The 6507 (what each result must be: its data sheet and what is known of the NMOS chip's decimal mode and undocumented opcodes) and the RIOT.
    Each result a row of player 0's pixels at 72, the flags one of player 1's at 81"""
    r = Rom(0xF000)
    black(r, 0x40)
    # the fire buttons, latched: SCRIPT let one go before this frame (lat0=0); then not
    for i in range(2):
        r.b(0xA5, 12 + i, 0x29, 0x80), r.strobe(COLUBK), r.next((inp['lat0'], inp['trig1'])[i] << 7)
    r.poke((VBLANK, 0)), r.b(0xA5, 12, 0x29, 0x80), r.strobe(COLUBK), r.next(inp['trig0'] << 7), r.poke((VBLANK, 0x40))
    r.poke((COLUBK, B)), r.strobe(RESP0, 45), r.strobe(RESP1), r.next()

    def poke(a, v):
        r.b(0xA9, v), r.op(STA, a)

    def show(v, *load):
        r.b(*load), r.strobe(GRP0), r.poke((GRP1, 0)), r.next(B, *bits(72, v, C0))

    def run(code, a, p, A, P, m=None, to=None):     # A, the flags and $80 before; after
        r.b(*(() if m is None else (0xA9, m, 0x85, 0x80)), 0xA9, p, 0x48, 0xA9, a, 0x28, *code, 0x08), r.b(0x85, GRP0, 0x68, 0x85, GRP1)
        r.t = 45
        r.next(B, *bits(72, A, C0), *bits(81, P | 0x30, C1))    # (PHP's B and the bit that isn't there)
        if to is not None:
            show(to, 0xA5, 0x80)

    r.t = 2
    poke(0x297, 0x5B), r.next()                                 # T1024T, read 40 lines on
    slow, r.t = r.line, 0
    for d, sub, *avc in ((D, 0, 0x15, 0x27, 0), (D, 0, 0x58, 0x46, 1), (D, 0, 0x79, 0, 1), (D, 0, 0x99, 1, 0), (D, 0, 0x81, 0x92, 0), (D, 0, 0, 0, 0),
                         (D, 1, 0x46, 0x12, 1), (D, 1, 0x40, 0x13, 1), (D, 1, 0x32, 2, 0), (D, 1, 0x12, 0x21, 1), (D, 1, 0x21, 0x34, 1), (D, 1, 0x50, 0x50, 1),
                         (0, 0, 0x50, 0x50, 0), (0, 0, 0xD0, 0x90, 0), (0, 0, 0xFF, 0, 1), (0, 1, 0x50, 0xB0, 1), (0, 1, 0x10, 0x10, 0)):
        run((0xE9 if sub else 0x69, avc[1]), avc[0], d | avc[2], *sums(sub, *avc, d > 0))
    for code, m, a, p, A, P, to in (
            ((0x07, 0x80), 0xC5, 0x21, 0, 0xAB, N | C, 0x8A),   # SLO: ASL, ORA
            ((0x27, 0x80), 0x96, 0x3C, C, 0x2C, C, 0x2D),       # RLA: ROL, AND
            ((0x47, 0x80), 0x5B, 0x2D, 0, 0, Z | C, 0x2D),      # SRE: LSR, EOR
            ((0x67, 0x80), 0x43, 0x5E, 0, 0x80, N | V, 0x21),   # RRA: ROR, ADC
            ((0xC7, 0x80), 0x31, 0x30, 0, 0x30, Z | C, 0x30),   # DCP: DEC, CMP
            ((0xE7, 0x80), 0x0F, 0x05, C, 0xF5, N, 0x10),       # ISC: INC, SBC
            ((0xA2, 0x5D, 0x87, 0x80), 0, 0xF3, C, 0xF3, C, 0x51),              # LDX #, SAX
            ((0xA7, 0x80, 0xCA, 0x86, 0x80), 0x9C, 0, 0, 0x9C, N, 0x9B),        # LAX, DEX, STX
            ((0xA2, 0x6F, 0xCB, 0x12, 0x86, 0x80), 0, 0xD5, 0, 0xD5, C, 0x33),  # LDX #, SBX, STX
            ((0, 0), None, 0x12, V | C, V | C | 0x30, V | C, V | C | 0x30)):    # BRK, a byte left out; there PLA PHA STA $80 RTI
        run(code, a, p, A, P, m, to)
    assert r.line < slow + 39, r.line
    r.skip(slow + 39), r.pad(39), r.op(LDA, 0x284), r.next()    # 3073 cycles after the write: down first a cycle after it, then every 1024
    show(0x5B - 4)
    for code, m, a, p, A, P in (
            ((0x0B, 0x94), 0, 0xE7, 0, 0x84, N | C), ((0x4B, 0x5B), 0, 0xB7, 0, 0x09, C), ((0x6B, 0x7C), 0, 0xFF, C, 0xBE, N | V),              # ANC, ALR, ARR
            ((0xEB, 0x10), 0, 0x30, C, 0x20, C), ((0x24, 0x80), 0xC1, 0x3E, 0, 0x3E, N | V | Z)):               # SBC again, BIT
        run(code, a, p, A, P, m)
    at = r.here() + 9                                           # JMP ($FEFF): its high byte is $FE00's
    run((0x6C, 0xFF, 0xFE), 0x35, 0, 0x35, 0)
    # the stack in the TIA: JSR leaves the four high bits of PC's two bytes in HMP1 and HMP0
    r.strobe(HMCLR), r.b(0xA2, HMP1, 0x9A)
    to = r.here() + 3
    r.b(0x20, to & 255, to >> 8, 0xA2, 0xFF, 0x9A), r.poke((GRP0, 0x80), (GRP1, 0x80)), r.next()
    x0, x1 = (x - (((v >> 4) ^ 8) - 8) for x, v in ((72, to - 1 & 255), (81, to >> 8)))
    r.strobe(HMOVE), r.next(B, (x1, 1, C1), (x0, 1, C0), (0, 8, 0))
    r.strobe(HMCLR), r.strobe(RESP0, 45), r.strobe(RESP1), r.next()

    # cycles, by a timer that goes down each one (TIM1T): X, Y $10; $82, $84 point to $F0E0, $F0F0, $86 to $80
    r.b(0xA2, 0x10, 0xA0, 0x10)
    for i, v in enumerate((0xE0, 0xF0, 0xF0, 0xF0, 0x80, 0)):
        r.b(0xA9, v, 0x85, 0x82 + i)
    r.t = 40
    r.next()
    for n, *code in ((2, 0xEA), (4, 0xBD, 0xE0, 0xF0), (5, 0xBD, 0xF0, 0xF0), (4, 0xB9, 0xE0, 0xF0), (5, 0xB9, 0xF0, 0xF0), (4, 0x1C, 0xE0, 0xF0), (5, 0x1C, 0xF0, 0xF0),
                     (5, 0xB1, 0x82), (6, 0xB1, 0x84), (5, 0x9D, 0x80, 0), (6, 0x91, 0x86), (5, 0xE6, 0x90), (6, 0xF6, 0x80), (6, 0xEE, 0x90, 0), (7, 0xFE, 0x80, 0),
                     (8, 0x13, 0x86), (7, 0x48, 0x68), (12, 0x20, 2, 0xFE), (2, 0xF0, 0), (3, 0xD0, 0), (4, 0xD0, 2, 0xEA, 0xEA)):
        if n == 4 and code[0] == 0xD0:                          # (its next page: the branch at $xxFC)
            fill = (0xF7 - r.here() - 3) & 255
            r.b(0x4C, r.here() + 3 + fill & 255, r.here() + 3 + fill >> 8, *[0] * fill)
        poke(0x294, 0x7F), r.b(*code)
        assert code[0] != 0xD0 or n == 4 or r.here() & 255 > 1
        r.op(LDA, 0x284)
        r.t = 40
        show(0x7F - n - 4)
    # TIM1T past 0: its flag, until it is read; TIM64T: down first a cycle after its write
    poke(0x294, 10), r.op(LDA, 0x285), r.strobe(GRP0), r.pad(r.t + 8), r.op(LDA, 0x285), r.strobe(GRP1), r.next(B, (81, 1, C1))
    r.op(LDA, 0x284), show(0, LDA, 0x85, 2)
    for d, v in (64, 0x6A), (65, 0x69):
        r.t = 2
        poke(0x296, 0x6B), r.pad(2 + d), r.op(LDA, 0x284), r.next()
        show(v)
    # the RIOT's ports: a bit made an output reads as it was written (port A's: a stick pulls it down), the others as the pins are
    a, s = (inp['porta'] << 4 | inp['porta'] >> 4) & 255, switches(inp)
    for port, o, d, v in (0x280, 0xA5, 0xF0, a & (0xA5 | 0x0F)), (0x282, 0x10, 0x34, 0x10 | s & ~0x34):
        poke(port + 1, d), poke(port, o), r.next()
        show(v, LDA, port & 255, 2), show(d, LDA, port + 1 & 255, 2)
        poke(port + 1, 0), poke(port, 0), r.next()
    assert r.line < 247, r.line
    r.end()
    brk = r.here()
    r.b(0x68, 0x48, 0x85, 0x80, 0x40)
    rom = bytearray(4096)
    assert len(r.code) < 0xE00, len(r.code)
    r.put(rom, 0)
    rom[0xEFF], rom[0xE00], rom[0xE02] = at & 255, at >> 8, 0x60
    rom[0xFFE:] = brk & 255, brk >> 8
    return rom, r


def tones(name):
    """Two tones, a colour to know the frame by"""
    r = Rom(0xF000)
    for i, v in enumerate(TONES[name]):
        r.poke((AUDC0 + i, v[0]), (AUDF0 + i, v[1]), (AUDV0 + i, v[2]))
    black(r)
    r.poke((COLUBK, B)), r.next(B), r.end()
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def pots(inp):
    """The four paddles: VBLANK lets them go at line 30, cycle 5; then each line reads all, each a colour: the background, the field, the players"""
    r = Rom(0xF000)
    r.frame()
    r.poke((VBLANK, 0x82), (PF1, 0xFF), (GRP0, 0xFF), (GRP1, 0xFF)), r.next()
    r.strobe(RESP0, 54), r.strobe(RESP1, 60), r.next()          # 99, 117: over the field's second half
    r.skip(29), r.next()
    r.poke((VBLANK, 0)), r.next()
    r.b(0xA2, 200)
    loop = r.here()
    for i, reg in enumerate((COLUBK, COLUPF, COLUP0, COLUP1)):
        r.b(0xA9, 0x80, 0x25, 8 + i, 0x85, reg)                 # LDA #$80, AND INPTi: no test of INPT1 as a button's (hb), so 228 is a line with nothing on it
    r.b(0x85, WSYNC, 0xCA, 0xD0, loop - r.here() - 5 & 255)
    for y in range(200):                                        # a paddle (POT1, 0, 3, 2) is up after 5/3 lines a count, 228 never
        c = [0x80 if pot < 228 and 76 * (y + 1) - 5 + (5 if y else 2) + 8 * i + 5 > pot * 76 * 5 / 3 else 0
             for i, pot in enumerate(inp['pot'][p] for p in (1, 0, 3, 2))]
        r.want[31 + y] = paint(c[0], (16, 32, c[1]), (96, 32, c[1]), (117, 8, c[3]), (99, 8, c[2]))
    r.line, r.t = 231, 4
    r.poke((VBLANK, 0x80), (PF1, 0), (GRP0, 0), (GRP1, 0)), r.b(0xA5, 8, 0x29, 0x80), r.strobe(COLUBK), r.next(), r.next(0)    # held down, all read 0
    r.end()
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


# How a program that has a second button tests INPT1 ($09, $39) and the fire button, INPT4 ($0C, $3C), in either order: BIT, AND, LDY, LDA, LDX, then
# BPL, BMI, BNE, AND #, ROL, ROR, STY, STA, STX (Stella's signatures for a Genesis pad's games and for a joystick's). NEAR: fire, and what is near INPT1's
# (24 29 30: a table of numbers in Space Voyage; 24 39 F0: Bump 'n' Jump). PADDLE: INPT1, and what the paddle games have near fire's: Astroblast's
# LDA INPT4, AND INPT5, BPL; a shape in Demons to Diamonds; LDA INPT4,X, BMI
TESTS = [bytes.fromhex(t) for t in ('240910 240C10', '253930 253C30', 'A43929 A40CD0', 'A5396A A53C2A', 'A60C8C A6098C', '243C8D 24398D', 'A50C8E A5098E',
                                    'A50C29 A509D0', 'A50C6A A5392A')]
NEAR = bytes.fromhex('240C10 242930 A51910 230910 260910 A30930 A70930 A50830 A54930 A50950 2439F0 A5098B A5098F A50985')
PADDLE = bytes.fromhex('240910 A50C250D10 243C7E B53C30')


def hb(inp, test, size=4096, rest=15):
    """The second buttons, as homebrew reads them: INPT0-3, a line of the picture each, and VBLANK never lets the lines go, so one held down
    must stay down. 12K: Omega Race's way, whose grip charges a line; there VBLANK does let them go, and the next cycles read them too"""
    r = Rom(0xF300)
    fa = size == 12288
    b = inp.get('btn', rest)

    def read(b):
        for i in range(4):
            r.b(0xA2, i, 0xB5, 8, 0x29, 0x80), r.strobe(COLUBK), r.next((b >> i & 1) << 7)         # LDX #i, LDA INPT0,X, AND #$80: no test either

    black(r, 0x80 * fa)
    if fa:
        read(0), r.poke((VBLANK, 0))
    read(b), r.skip(200), r.next(), read(b), r.end()
    rom = bytearray(size)
    r.put(rom, size - 4096)
    rom[0x1FE:0x1FE + len(test)] = test                         # (across two sectors, in the first bank)
    return rom, r


def pal(_):
    """312 lines, each pair of them a colour byte of its own: which line is row 0"""
    r = Rom(0xF000)
    r.frame()
    r.b(0xA2, 0)
    loop = r.here()
    r.b(0x86, COLUBK, 0x85, WSYNC, 0xE8, 0xD0, loop - r.here() - 7 & 255)
    for y in range(256):
        r.want[y] = paint(y)
    r.line, r.t = 256, 4
    r.end(312)
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def back(_):
    """20 frames of 312 lines, then of 262: PAL, and NTSC again"""
    r = Rom(0xF000)
    black(r), r.skip(50), r.next()
    for i in range(24):
        r.poke((COLUBK, 0x10 + i * 0x2B)), r.next(0x10 + i * 0x2B & 255)
    r.b(0xE6, 0x80, 0xA9, 20, 0xC5, 0x80, 0x90, 7, 0xA2, 50, 0x85, WSYNC, 0xCA, 0xD0, 0xFB), r.next(), r.end()     # INC $80, LDA #20, CMP $80, BCC
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def novs(inp):
    """No VSYNC, ever: a line's colour is its number (at: row 0's), and a frame is 330 of them; it doesn't make the game PAL"""
    r = Rom(0xF000)
    at = r.here()
    r.b(0x86, COLUBK, 0x85, WSYNC, 0xE8, 0x4C, at & 255, at >> 8)
    r.want = {23 + y: paint(inp['at'] + y & 255) for y in range(224)}
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def card(inp):
    """The memory card on port 2 (SWCHA: bit 3 its clock, bit 2 its data; SWACNT gives the data to the card), as games drive one: a byte read at $1234, $22 more
    written there, read again. Line 30: what was there (card=), 31: what is now, 32: $84, if every byte but the last read was acknowledged"""
    r = Rom(0xF000)
    r.b(0x4C, 0, 0)                                             # over the subroutines
    PA, DA = (0x80, 2), (0x81, 2)                               # SWCHA, SWACNT
    lda = lambda v, *a: r.b(0xA9, v, *(x for at in a for x in (0x8D, *at)))
    start = r.here()
    lda(12, PA, DA), lda(8, PA), lda(0, PA), r.b(0x60)
    stop = r.here()
    lda(8, PA), lda(12, PA), r.b(0x60)
    write = r.here()                                            # A; $82 gathers what wasn't acknowledged
    r.b(0x85, 0x80, 0xA2, 8)
    n = r.here()
    r.b(0xA9, 0, 0x06, 0x80, 0x90, 2, 0xA9, 4, 0x8D, *PA, 0x09, 8, 0x8D, *PA, 0x29, 4, 0x8D, *PA, 0xCA, 0xD0)
    r.b(n - r.here() - 1 & 255)
    lda(8, DA, PA), r.b(0xAD, *PA, 0x29, 4, 0x05, 0x82, 0x85, 0x82), lda(0, PA), lda(12, DA), r.b(0x60)
    read = r.here()                                             # A: the byte, no acknowledge
    lda(8, DA), r.b(0xA2, 8)
    n = r.here()
    lda(8, PA), r.b(0xAD, *PA, 0x4A, 0x4A, 0x4A, 0x26, 0x81), lda(0, PA), r.b(0xCA, 0xD0)
    r.b(n - r.here() - 1 & 255)
    lda(8, PA), lda(0, PA), lda(12, DA), r.b(0xA5, 0x81, 0x60)
    r.code[13:15] = bytes((r.here() & 255, r.here() >> 8))
    jsr = lambda a: r.b(0x20, a & 255, a >> 8)
    def send(*v):
        for x in v:
            r.b(0xA9, x), jsr(write)
    for zp in 0x83, 0x84:
        jsr(start), send(0xA0, 0x12, 0x34), jsr(start), send(0xA1), jsr(read), r.b(0x85, zp), jsr(stop)
        if zp == 0x83:
            jsr(start), send(0xA0, 0x12, 0x34), r.b(0xA5, zp, 0x18, 0x69, 0x22), jsr(write), jsr(stop)
    r.b(0xA5, 0x82, 0x09, 0x84, 0x85, 0x82)                     # (bit 2 is $84's: so shown a bit up)
    r.b(0xA9, 0, 0x8D, *DA)                                     # (the sticks again)
    r.frame()
    r.skip(30)
    for zp, want in (0x83, inp['card']), (0x84, inp['card'] + 0x22 & 255), (0x82, 0x84):
        r.b(0xA5, zp, 0x85, COLUBK)
        r.t += 6
        r.next(want)
    r.poke((COLUBK, 0))
    r.next()
    r.end()
    rom = bytearray(4096)
    r.put(rom, 0)
    return rom, r


def marks(size, org, where, steps, fill=()):
    """A cartridge of banks: its program is in each of `where` (the file's place for the window's $1000), a step's code leaves a byte in A,
    shown from line 40 on, 8 lines each: the bank's mark, or what its RAM had. fill: (offset, byte)..., the marks"""
    r = Rom(org)
    r.frame()
    r.skip(39), r.next()
    for code, v in steps:
        for c in code:
            r.b(*(c if isinstance(c, tuple) else (LDA, c & 255, c >> 8)))
        r.t = 40
        r.next(), r.b(0x85, COLUBK), r.next(v)
        for _ in range(5):
            r.next(v)
        r.next()
    r.end()
    rom = bytearray(size)
    rom[::4096] = b'\x01' * (-(-size // 4096))                   # (banks that have their first 128 bytes twice have RAM there)
    for o in where:
        r.put(rom, o)
    for o, v in fill:
        rom[o] = v
    return rom, r


def sta(a, v=None):             # [LDA #v] STA a
    return (0xA9, v, STA, a & 255, a >> 8) if v is not None else (STA, a & 255, a >> 8)


M = [(0x12 + 0x1E * i) & 0xFE for i in range(256)]              # bank i's mark
RAM = lambda w, rd, v: [sta(w, v), sta(w + 1, v ^ 0xF0), rd]    # a byte written, another beside it, the first read


def banks4(n, hot, ram=(), order=None):                         # 4K banks, each chosen by its hotspot (one past the last: round)
    return marks(n * 4096, 0xF200, [i * 4096 for i in range(n)], [([*hot(i), 0xFFD0], M[i % n]) for i in order or [*range(0, n, 2), *range(1, n, 2)]] + list(ram),
                 [(i * 4096 + 0xFD0, M[i]) for i in range(n)])


def dpc(_):
    """The DPC's: a data fetcher down through its data, plain, swapped and mirrored, masked by its top and bottom, turned; three voices; random numbers.
    (Functions 3 to 6, swapped to turned, are 0 in Stella 7.0: these four rest on the patent the core names)"""
    data, top = bytes((i * 14 + 3) & 0xFF for i in range(2048)), 0x5A
    g = lambda n: data[2047 - n]                                # (it is read backwards)
    x, rnd = 1, []
    for _ in range(13):                                         # 8 bits, shifted in the XNOR of bits 7, 5, 4, 3
        x = x << 1 & 255 | (~(x >> 7 ^ x >> 5 ^ x >> 4 ^ x >> 3) & 1)
        rnd.append(x)
    setup = [sta(0xF041, top), sta(0xF049, top - 3), sta(0xF051, top + 1), sta(0xF059, 2)]          # fetcher 1: $25B, seen from $25A to $258
    c = 0x200 + top
    # fetchers 5 to 7 as voices: up while the count, down from the top once in 60 CPU cycles and round, is over the bottom; read as one level (here twice it)
    voice = lambda i, bottom: [sta(0xF040 + i, 200), sta(0xF048 + i, bottom), sta(0xF058 + i, 0x10), sta(0xF050 + i)]
    level = 0xF004, (0x0A,)
    steps = [([sta(0xF05E, 0), sta(0xF05F, 0), (LDA, 0xF8, 0xFF), 0xFFD0], M[0]), ([(LDA, 0xF9, 0xFF), 0xFFD0], M[1]), ([*voice(5, 0), *level], 8), ([*voice(6, 0), *level], 18),
             ([*voice(7, 0), *level], 30), ([sta(0xF04D, 200), *level], 22), ([sta(0xF04E, 200), *level], 12),
             ([0xF004, *voice(7, 100), *level], 12),            # up for 6000 cycles, 79 lines: 9 steps on still, 11 on no more
             ([*setup, 0xF011], 0), ([0xF009], g(c)), ([0xF019], (g(c - 1) << 4 | g(c - 1) >> 4) & 255),
             ([0xF021], int('{:08b}'.format(g(c - 2))[::-1], 2)), ([0xF011], 0), ([0xF009], g(c - 4)),
             ([sta(0xF051, top), 0xF029], g(c) >> 1 | g(c) << 7 & 255), ([0xF031], g(c - 1) << 1 & 255 | g(c - 1) >> 7),     # turned right, left
             (level, 12), ([sta(0xF070), 0xF000], rnd[0]), (level, 0), ([0xF000] * 5, rnd[6]), ([0xF000] * 3, rnd[9]), ([0xF000] * 3, rnd[12])]
    rom, r = marks(8192 + 2048 + 255, 0xF200, (0, 4096), steps, [(0xFD0, M[0]), (0x1FD0, M[1])])
    rom[8192:10240] = data
    return rom, r


W = 0x100
ROMS = {
    'tia': tia, 'odd': odd, 'cpu': cpu, **{n: lambda _, n=n: tones(n) for n in TONES if n != 'tia'}, 'card': card, 'pots': pots, 'pal': pal, 'back': back, 'novs': novs, 'dpc': dpc,
    **{'hb%d' % i: lambda inp, t=t: hb(inp, t) for i, t in enumerate(TESTS)},
    'hbno': lambda inp: hb(inp, NEAR, rest=0), 'hbpad': lambda inp: hb(inp, PADDLE, rest=0), 'hbfa': lambda inp: hb(inp, TESTS[3], 12288, 0),
    '2k': lambda _: marks(2048 + 2048, 0xF800, (0,), [([0xF610], M[1]), ([0xFFF0], M[2])], [(0xE10, M[1]), (0xFF0, M[2])]),      # (make() takes its half)
    '4k': lambda _: marks(4096, 0xF800, (0,), [([0xF010], M[1]), ([0xF7F0], M[2])], [(0x010, M[1]), (0x7F0, M[2])]),
    'f8': lambda _: banks4(2, lambda i: [0xFFF8 + i]),
    'f6': lambda _: banks4(4, lambda i: [0xFFF6 + i]),
    'f4': lambda _: banks4(8, lambda i: [0xFFF4 + i]),
    'ef': lambda _: banks4(16, lambda i: [0xFFE0 + i]),
    'f0': lambda _: marks(65536, 0xF200, range(0, 65536, 4096), [([0xFFF0, 0xFFD0], M[i]) for i in range(16)],                 # each time the next bank
                          [(i * 4096 + 0xFD0, M[i]) for i in range(16)]),
    # Tarzan's four, known by a routine of its: a jump over that. 3-D Havoc's: the bank's low two bits, the others, then a read that switches
    'jane': lambda _: banks4(4, lambda i: [JANE, 0xFFF0 + (0, 1, 8, 9)[i]]),
    'fc': lambda _: banks4(8, lambda i: [(0xA9, i, 0x8D, 0xF8, 0x1F, 0x4A, 0x4A, 0x8D, 0xF9, 0x1F), 0xFFFC]),
    # in 8K: that routine means nothing; and a bank there isn't
    'f8jane': lambda _: banks4(2, lambda i: [JANE, 0xFFF8 + i]),
    'fc8k': lambda _: banks4(2, lambda i: [(0xA9, i, 0x8D, 0xF8, 0x1F, 0x4A, 0x4A), 0xFFFC], order=(0, 3, 2, 1)),
    # Racer's: the last bank's start address isn't in the window, so it starts in the first
    'f8first': lambda _: first(),
    'fa': lambda _: banks4(3, lambda i: [0xFFF8 + i], ram=[(RAM(0xF0A0, 0xF1A0, 0x74), 0x74)]),
    # the extra 128 bytes of RAM: known by each bank's first 128 bytes, there twice
    'f8sc': lambda _: sc(2, 0xFFF8), 'f6sc': lambda _: sc(4, 0xFFF6), 'f4sc': lambda _: sc(8, 0xFFF4),
    'ua': lambda _: banks4(2, lambda i: [0x220 + 0x20 * i]),    # (read: written they are HMP0 and VSYNC too)
    '0840': lambda _: banks4(2, lambda i: [0x800 + 0x40 * i, 0x800 + 0x40 * i]),
    '0fa0': lambda _: banks4(2, lambda i: [sta(0xFA0 + 0x20 * i)]),
    # Parker's: three windows of 1K, each any of eight banks, and the last bank
    'e0': lambda _: marks(8192, 0xFC00, (4096,), [([sta(0x1FE0 + 8 * w + b), 0xF3D0 + 1024 * w], M[b])
                                                  for w, b in ((0, 3), (1, 5), (2, 1), (0, 0), (2, 6), (1, 2))] + [([0xF7D0], M[2])],
                          [(1024 * b + 0x3D0, M[b]) for b in range(8)]),
    # M Network's: seven banks of 2K or 1K of RAM, then 256 bytes of four RAM banks, the last 1.5K
    'e7': lambda _: marks(16384, 0xFA00, (12288,), [([0xFFE0 + b, 0xF010], M[b]) for b in (2, 0, 6, 5)] + [
        ([0xFFE7, *RAM(0xF020, 0xF420, 0x74)], 0x74), ([0xFFE8, *RAM(0xF805, 0xF905, 0x36)], 0x36),
        ([0xFFEA, *RAM(0xF805, 0xF905, 0xA8)], 0xA8), ([0xFFE8, 0xF905], 0x36), ([0xFFE7, 0xF420], 0x74), ([0xFFE1, 0xF010], M[1])],
        [(2048 * b + 16, M[b]) for b in range(8)]),
    # Activision's: the bank is the address's bit 13. (JSR $D000, DEC $C5: how one of its games is told)
    'fe': lambda _: marks(8192, 0xF200, (0,), [([(0x20, 0, 0xD0, 0xC6, 0xC5), 0xF010], M[0]), ([0xD010], M[1]), ([0xF010], M[0])],
                          [(16, M[0]), (4096 + 16, M[1]), (4096, 0x60)]),
    # CommaVid's: 1K of RAM, read below where it is written, and the last 2K
    'cv2k': lambda _: cv(2048), 'cv4k': lambda _: cv(4096),
    # Tigervision's: a bank of 2K by its number, written to $3F, and the last
    '3f8k': lambda _: tiger(4, (0, 2, 1, 3, 6)), '3f512k': lambda _: tiger(256, (0, 200, 17, 255, 128)),
}


JANE = 0xA9, 1, 0xD0, 4, 0xAD, 0xF1, 0xFF, 0x60                # LDA #1, BNE over a routine: LDA $FFF1, RTS


def first():
    rom, r = banks4(2, lambda i: [0xFFF8 + i])
    rom[0x1FFC:] = 0, 0, 0xF5, 0xFF
    return rom, r


def sc(n, hot):
    rom, r = banks4(n, lambda i: [hot + i], ram=[(RAM(0xF020, 0xF0A0, 0x74), 0x74), ([hot, 0xF0A0], 0x74)])
    for b in range(n):
        rom[4096 * b:4096 * b + 256] = bytes(range(b, b + 128)) * 2
    return rom, r


def cv(size):
    rom, r = marks(4096, 0xF800, (0,), [([(0xA2, 1, 0xA9, 0x74, 0x9D, 0xFF, 0xF3), sta(0xF7FF, 0x36), 0xF000], 0x74), ([0xF3FF], 0x36),
                                        ([0xFFF0], M[2])], [(0xFF0, M[2])])
    return rom[4096 - size:], r


def tiger(n, order):
    return marks(n * 2048, 0xF800, ((n - 2) * 2048,), [([(0xA9, b, 0x85, 0x3F), 0xF7D0], M[b % n]) for b in order], [(b * 2048 + 0x7D0, M[b]) for b in range(n)])


INPUTS = {'at': 0, 'card': 0xFF, 'lat0': 1, 'porta': 0xFF, 'trig0': 1, 'trig1': 1, 'consol': 7, 'sw': 0x3F, 'pot': [228] * 4}


def make(name, inp):
    rom, r = ROMS[name](inp)
    return (rom[2048:] if name == '2k' else rom), r


def check(name, ppm, args):
    inp, first, hues = dict(INPUTS), 23, range(16)
    for k, v in (a.split('=') for a in args):
        if k == 'first':
            first = int(v)
        elif k == 'hues':
            hues = [int(c, 16) for c in v]
        else:
            inp[k] = [int(p, 16) for p in v.split(',')] if k == 'pot' else int(v, 16)
    d = open(ppm, 'rb').read()
    ny = int(d.split(b'\n')[1].split()[1])
    d, seen = d[-ny * 480:], 0
    for line, want in sorted(make(name, inp)[1].want.items()):
        if 0 <= line - first < ny:
            p = d[(line - first) * 480:][:480]
            got = [(p[i] & 15) << 4 | p[i + 1] & 15 for i in range(0, 480, 3)]       # (host.c: a colour byte's hue and luminance)
            want = [hues[c >> 4] << 4 | c & 15 for c in want]
            if got != want:
                x = [i for i in range(160) if got[i] != want[i]]
                sys.exit('FAIL %s: line %d (row %d), pixels %s: %s, want %s' % (name, line, line - first, x[:12], ['%02X' % got[i] for i in x[:12]],
                                                                               ['%02X' % want[i] for i in x[:12]]))
            seen += 1
    if not seen:
        sys.exit('FAIL %s: no line to check' % name)
    print('ok %s: %d lines, every pixel' % (name, seen))


def tone(c):
    """AUDC c's levels, a step each, once round: the shift registers' bits, plain, or what a counter by 31 (18 and 13), by 2 and by 6 makes of them;
    as Stella 7.0 plays them, all 16 at many AUDFs"""
    x, y, z, p4, p5, p9 = 15, 31, 511, [], [], []
    for _ in range(511):
        x, y, z = x << 1 & 15 | (x >> 3 ^ x >> 2) & 1, y << 1 & 31 | (y >> 4 ^ y >> 2) & 1, z << 1 & 511 | (z >> 8 ^ z >> 4) & 1
        p4.append(x & 1), p5.append(y & 1), p9.append(z & 1)
    p4, p5 = p4[:15], p5[:31]
    if c in (3, 15):                                            # the 5 bits' ones clock the 4 bits, or the counter by 6
        n, out = 0, []
        for i in range(31 * 15 * 2):
            n += p5[i % 31]
            out.append(p4[n % 15] if c == 3 else n // 3 & 1)
        return out[:465] if c == 3 else out[:93]
    return {1: p4, 2: [p4[i % 15] for i in range(30) for _ in range((18, 13)[i & 1])], 4: [1, 0], 6: [1] * 18 + [0] * 13, 7: [1 - b for b in p5], 8: p9,
            9: p5, 10: [1] * 18 + [0] * 13, 12: [1] * 3 + [0] * 3, 14: [1] * 49 + [0] * 44, 0: [1], 11: [1], 5: [1, 0], 13: [1] * 3 + [0] * 3}[c]


def sound(name, f):
    """Two clocks a line, the level is the mean of both: at AUDF 1 a step a line"""
    d = open(f, 'rb').read()
    for i, (c, n, v) in enumerate(TONES[name]):
        got = b''.join(d[o + 262 * i:][:262] for o in range(len(d) % 524 + 524, len(d), 524))       # (the first frame is a short one)
        want = bytes(v * b for b in tone(c) for _ in range((n + 1) // 2))
        k = len(got) // len(want) + 2
        both = want, bytes(v - b for b in want)                 # (what toggles may have begun with either level)
        if not any((w * k)[o:o + len(got)] == got for w in both[:1 + (c > 11)] for o in range(len(w))):
            sys.exit('FAIL sound %s: AUDC %d: %s, want %s' % (name, c, got[:48].hex(' '), want[:48].hex(' ')))
    print('ok sound %s: AUDC %d and %d, %d lines each' % (name, *(t[0] for t in TONES[name]), len(got)))


if __name__ == '__main__':
    if sys.argv[1] == 'sound':
        sound(*sys.argv[2:])
    elif len(sys.argv) > 2:
        check(sys.argv[1], sys.argv[2], sys.argv[3:])
    else:
        for n in ROMS:
            open('%s/%s.a26' % (sys.argv[1], n), 'wb').write(make(n, dict(INPUTS))[0])
            print(n)
