#!/usr/bin/env python3
"""check_video.py's tests: VCOUNT's model against the HRM's numbers (4.10,
"End-of-frame anomaly"), and an ideal trace of the shared player (built
here, one event at a time, as cplayer.asm's mplayer and ANTIC make them: `start`'s
JMP to the loader at $0100, the loader's two VID_IMG pages, the machine
measured from VCOUNT (m1 until 130, m2 until neither 130 nor 131), the
resync's wait for the last line's VCOUNT and its WSYNC, VID_START, then a
step a line: the record's three reads, STA WSYNC (released on cycle 105),
PRIOR on 107, COLBK on 111 (neither in line 0 and the field's last 11), the
next record's AUDC2-4 reads, the marker every second line, step 200's
VID_FIELD on 107 with its PRIOR and COLBK a store later, the field's end's
VCOUNT read and VID_FIELD in its last line; each read of the cart followed by an
opcode from RAM), which must pass on both standards, and the same trace
broken one way each, which must fail (the controls). The WSYNC writes'
cycles are the core's latest (tests/ghdl/README.md, the runs of
2026-12-19). python tests/ghdl/test_check_video.py; standard library only.
"""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_video as cv  # noqa: E402
from mkvid import vplayer  # noqa: E402

T0 = 114 * 3 + 7        # line 0 starts here (the lines' phase is 7)
LAB, _, IMG = vplayer()
RAM, MARKER, MARK = 0x0610, 0xD507, 0xA8                            # (an opcode's address in RAM: any)
W = {'picture': 99, 'lms': 101, 'blank': 85, 'last': 89, 'line 0': 94}   # a WSYNC write's cycle by its line's kind: the core's latest


def kind(ln, L):        # a line's kind: 0, the field's last 4, the LMS lines (32, 134), the picture's (32-223), blank
    return 'line 0' if ln == 0 else 'last' if ln >= L - 4 else 'lms' if ln in (32, 134) else \
        'picture' if 32 <= ln < 224 else 'blank'


def trace(std, lines=None, start=None, prior=107, pal_reg=None, first=None, dl=None, steps=None, twice=False, cctl=cv.CCTL,
          blip=111, vreads='all', skew=0, late=None, ldr=None, fetch=None, gap=4, split=True):
    """An ideal trace of standard std (bytes); the keywords break it: lines (ANTIC's lines a field),
    start (VID_START's data), prior (the cycle of a step's PRIOR write), pal_reg ($D014's data),
    first (the picture's first line), dl (the display list's start), steps (the 6502's lines a field),
    twice (a second VID_START), cctl (the flag of a $D5xx access), blip (the cycle of the last line on
    which VCOUNT reads lines / 2), vreads ('end': only the field's end's VCOUNT reads, line L-1's), skew
    (VCOUNT's reads give the value of that many cycles later), late (the LMS lines' WSYNC write cycle),
    ldr (where `start` jumps), fetch (an instruction fetched from there in field 1), gap (cycles from
    VID_START's write to the marker's read), split (False: step 200 writes no PRIOR and COLBK). The numbers are the documented ones, not check_video's:
    lines a field, VID_START's data (video.h's VID_M_*), the picture's first line, the display list."""
    L, mach = ((262, 0x04), (312, 0x01))[std]
    LA = lines or L                                     # ANTIC's own line count
    first, dl, B, ldr = first or 32, dl or 0xBE10, steps or LA, ldr or LAB['MP_LDR']
    ev, dma = {}, {}

    def put(t, a, d, f):
        assert t not in ev, (t, a)
        ev[t] = (a, d, f)

    at = lambda n, c: T0 + 114 * n + c                  # noqa: E731
    sel = lambda a: cctl if a >> 8 == 0xD5 else cv.S5 if a >> 13 == 5 else 0   # noqa: E731
    rd = lambda t, a, d: put(t, a, d, 0x01 | sel(a))    # noqa: E731
    wr = lambda t, a, d: put(t, a, d, sel(a))           # noqa: E731

    def rc(t, a, d):                                    # LDA from the cart: its read, then the next opcode from RAM
        rd(t, a, d)
        rd(t + 1, RAM, 0x8D)

    def vc(t):          # VCOUNT at t, the HRM's: the next line's from cycle 111; the last line's: LA / 2 on `blip`, 0 from 112
        n, c = divmod(t + skew - T0, 114)
        n %= LA
        if n == LA - 1:
            return LA >> 1 if c == blip else 0 if c > 111 else n >> 1
        return (n + (c >= 111)) >> 1

    def poll(t, step, done):                            # a VCOUNT loop of `step` cycles a read, until done(VCOUNT)
        while True:
            v = vc(t)
            if vreads == 'all':
                rd(t, cv.VCOUNT, v)
            if done(v):
                return t + step
            t += step

    def wsync(t):                                       # STA WSYNC at t, the next opcode held, released on 105
        wr(t, cv.WSYNC, 0)
        rd(t + 1, RAM, 0x8D)
        n, c = divmod(t - T0, 114)
        for u in range(t + 2, at(n + (c > 104), 105) + 1):          # the operand's read, held and repeated (a write
            rd(u, RAM + 1, 0x1B)                                    # on 104 goes on at once: `late` shows alone)
        return at(n + (c > 104), 105)

    rd(14, LAB['MP_LDR'], 0x03)                         # `start`'s copy loop's last STA $0100,X: its dummy read, the write
    wr(15, LAB['MP_LDR'], 0xA2)
    for i, d in enumerate((0x4C, ldr & 255, ldr >> 8)):  # `start`'s JMP LDR, from the window
        rd(17 + i, LAB['MP_LDSRC'] - 3 + i, d)
    rd(20, ldr, 0xA2)                                   # the loader's first instruction (LDX #1): from here the 6502 runs from RAM
    rd(21, ldr + 1, 0x01)
    for p in (1, 0):                                    # VID_IMG p, then the page, 14 cycles a byte (LDA abs,X / STA abs,X / INX / BNE)
        t = 25 + 3600 * (1 - p)
        wr(t, cv.IMG, p)
        for x in range(256):
            rc(t + 6 + 14 * x, 0xD500 + x, IMG[256 * p + x])
    t = poll(at(LA - 6, 3), 7, lambda v: v == 130)      # m1 (CPX VCOUNT / BNE)
    t += (at(LA - 1, blip) - t) % 11                    # m2 (LDA VCOUNT / LSR / CMP / BEQ), in step with the last line's blip
    t = poll(t, 11, lambda v: v >> 1 != 65)
    rd(t + 6, cv.PALREG, pal_reg if pal_reg is not None else (0x01 if std else 0x0F))
    last = (LA - 1) >> 1                                # the resync: ANTIC's last line's VCOUNT (the player's LASTV)
    t = poll(poll(t + 31, 7, lambda v: v == last - 1) + 1, 7, lambda v: v == last)
    rel = wsync(t + 2)                                  # (LDA MACH, STA WSYNC), let go in line LA-2
    wr(rel + 2, cv.START, start if start is not None else mach)
    rc(rel + 2 + gap, MARKER, MARK)
    if twice:
        wr(rel + 3 + 114 * 4, cv.START, mach)
    S0 = rel - 105 + 114                                # line LA-1: field 0's record 0's step
    for i in range(4 * B):                              # 4 fields of the 6502's, B steps each
        k, S = i % B, S0 + 114 * i                      # record k: its step's WSYNC in line k-1
        if k == 0 and i:                                # the field's end (line B-1): the VCOUNT check, VID_FIELD
            rd(S + 44, cv.VCOUNT, vc(S + 44))
            wr(S + 53, cv.FIELD, 0)
        w = late if late is not None and (k - 1) % B in (32, 134) else W[kind((k - 1) % B, B)]
        P = 0xC1 if 0 <= k - 32 < 192 and k & 1 else 0x41
        rc(S + w - 12, 0xD500, P)
        rc(S + w - 8, 0xD501, k & 255)
        rc(S + w - 4, 0xD502, 0x10)
        wsync(S + w)
        if k == 200:                                    # the split: the top slot's last record, the bottom slot
            wr(S + 107, cv.FIELD, 0)
        if 0 < k <= B - 12 and (k, split) != (200, False):      # (over the halt's reads, where a test breaks it)
            ev[S + prior + 4 * (k == 200)] = (cv.PRIOR, P, 0)
            ev[S + prior + 4 + 5 * (k == 200)] = (cv.COLBK, k & 255, 0)
        for j in range(3):
            rc(S + 119 + 8 * j, 0xD503 + j, 0x10)       # the next record's AUDC2-4
        if k & 1 and k <= B - 4 or k in (B - 3, B - 1):  # the loop's line A, the field's end's two
            rc(S + 143 + 6 * (k > B - 4), MARKER, MARK)
    if fetch:                                           # field 1's line 100: JMP from the cart
        rd(S0 + 114 * (B + 101) + 60, fetch, 0x4C)
        rd(S0 + 114 * (B + 101) + 61, fetch + 1, 0x00)
    for f in range(4):
        n0 = (S0 - T0) // 114 + 1 + f * LA              # the field's line 0, ANTIC's
        for i in range((first - 8) // 8):               # the blank lines' display list bytes
            dma[at(n0 + 8 + 8 * i, 1)] = (dl + i, 0x70, 0x15)
        for j in range(2):
            for b in range(40):
                dma[at(n0 + first + j, 12 + b)] = (0xA010 + 40 * j + b, 0x55, 0x15)
    recs = sorted({**dma, **ev}.items())                # (the 6502's cycle, where both)
    hdr = b'A8CYCTRC' + struct.pack('<HHHBBIH', 1, 24, 8, 0, std, 0, 0) + bytes(2)
    return hdr + b''.join(struct.pack('<IHBB', t, *e) for t, e in recs) + struct.pack('<IHBB', recs[-1][0] + 1, 0, 0, 0x30)


def run(data):
    return cv.check(*cv.parse(data))[0]


class T(unittest.TestCase):
    def test_vcount(self):                  # the HRM's numbers (4.10, "End-of-frame anomaly"): (lines, line, cycle) -> VCOUNT
        for args, v in (((262, 259, 110), 129), ((262, 259, 111), 130), ((262, 261, 110), 130), ((262, 261, 111), 131),
                        ((262, 261, 112), 0), ((262, 0, 111), 0), ((262, 1, 111), 1),
                        ((312, 261, 111), 131), ((312, 263, 110), 131), ((312, 263, 111), 132), ((312, 311, 110), 155),
                        ((312, 311, 111), 156), ((312, 311, 112), 0)):
            self.assertEqual(cv.vcount(*args), v, args)

    def test_good(self):
        for std in (0, 1):
            self.assertEqual(run(trace(std)), [], std)

    def test_notes(self):                   # the latest WSYNC write per kind of line, as the trace has them
        for std, L in ((0, 262), (1, 312)):
            notes = cv.check(*cv.parse(trace(std)))[1]
            self.assertIn(f'WSYNC written by cycle (slack): picture 99 (4), LMS 32, 134 101 (2), blank 85 (18), '
                          f'{L - 4}-{L - 1} 89 (14), line 0 94 (9)', notes, std)

    def broken(self, data, kind):
        bad = run(data)
        self.assertTrue(any(b.startswith(kind) for b in bad), (kind, bad))

    def test_wrong_standard(self):          # a PAL run (line count, $D014, VID_START) read as NTSC, and the other way
        for std in (0, 1):
            d = bytearray(trace(std))
            d[15] = 1 - std
            self.assertTrue(run(bytes(d)), std)
        self.broken(trace(1, pal_reg=0x0F), 'd014')     # a PAL player that read an NTSC machine

    def test_start_data(self):              # VID_START's data: the other standard's, the two mixed machines', v0.3.1's 130/155
        for std in (0, 1):
            for d in (0x00, 0x01, 0x04, 0x05, 130, 155):
                if d != cv.STD[std][1]:
                    self.broken(trace(std, start=d), 'start')

    def test_prior_mid_line(self):
        for std in (0, 1):
            self.broken(trace(std, prior=50), 'hblank')
            self.broken(trace(std, prior=107 + 40), 'hblank')   # (cycle 33 of line k)

    def test_late_wsync(self):              # the LMS lines' WSYNC on 104: the line missed
        for std in (0, 1):
            self.broken(trace(std, late=104), 'late')
            self.assertEqual(run(trace(std, late=103)), [], std)

    def test_300_line_field(self):
        self.broken(trace(1, lines=300), 'vcount')
        self.broken(trace(0, lines=300), 'vcount')

    def test_blip(self):                    # NTSC's 131 on the last line's cycle 105, not 111: no line numbering fits
        self.broken(trace(0, blip=105), 'vcount')

    def test_skew(self):                    # a read's cycle is known to within one (the core's record against the read's moment)
        for std in (0, 1):
            for s in (-1, 1):
                self.assertEqual(run(trace(std, skew=s)), [], (std, s))
            for s in (-2, 2):
                self.broken(trace(std, skew=s), 'vcount')

    def test_ambiguous(self):               # only the field's end's reads (130 on lines 260 and 261): two numberings fit, a failure
        self.broken(trace(0, vreads='end'), 'vcount')

    def test_field_length(self):
        self.broken(trace(1, steps=315), 'field')       # the 6502's fields of 315 lines, ANTIC's of 312

    def test_split(self):                   # a line without its registers, the split's
        for std in (0, 1):
            self.broken(trace(std, split=False), 'field')

    def test_resync(self):
        self.broken(trace(1, twice=True), 'start')

    def test_ram(self):                     # no jump to the loader; an instruction from $D5xx, from the window
        self.broken(trace(0, ldr=0x0200), 'ram')
        for a in (0xD500, 0xBE10):
            self.broken(trace(1, fetch=a), 'ram')

    def test_quiet(self):                   # the marker read 3 cycles after VID_START: in core 1's time
        self.broken(trace(0, gap=3), 'quiet')

    def test_picture_and_list(self):
        for std in (0, 1):
            self.broken(trace(std, first=56), 'picture')        # v0.3.1's PAL picture, 24 lines low
            self.broken(trace(std, dl=0xBE13), 'dlist')         # a display list that doesn't start at MP_DLIST

    def test_truncated(self):               # a run that died before the end mark must not pass on what it got
        with self.assertRaises(SystemExit):
            cv.parse(trace(1)[:-8])

    def test_cctl(self):
        self.broken(trace(0, cctl=0), 'cctl')


if __name__ == '__main__':
    unittest.main()
