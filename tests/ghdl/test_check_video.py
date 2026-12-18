#!/usr/bin/env python3
"""check_video.py's tests: VCOUNT's model against the HRM's numbers (4.10,
"End-of-frame anomaly"), and an ideal trace of the player (built here, one
event at a time, as vplayer.asm and ANTIC make them: the machine measured
from VCOUNT (m1 until 130, m2 until neither 130 nor 131), the resync's wait
for the last line's VCOUNT, a block's WSYNC, release on cycle 105, PRIOR on
107, COLBK on 111, VID_CLOCK on cycle 28 of the next line), which must pass
on both standards, and the same trace broken one way each, which must fail
(the controls). python tests/ghdl/test_check_video.py; standard library only.
"""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_video as cv  # noqa: E402

T0 = 114 * 3 + 7        # line 0 starts here (the lines' phase is 7)


def trace(std, lines=None, start=None, prior=107, pal_reg=None, first=None, dl=None, blocks=None, twice=False, cctl=cv.CCTL,
          blip=111, vreads='all', skew=0):
    """An ideal trace of standard std (bytes); the keywords break it: lines (ANTIC's lines a field),
    start (VID_START's data), prior (the cycle of a block's PRIOR write), pal_reg ($D014's data),
    first (the picture's first line), dl (the display list's start), blocks (the 6502's lines a field),
    twice (a second VID_START), cctl (the flag of a $D5xx access), blip (the cycle of the last line on
    which VCOUNT reads lines / 2), vreads ('top': only frame_top's VCOUNT reads, line 0's), skew (VCOUNT's
    reads give the value of that many cycles later). The numbers are the documented ones, not check_video's:
    lines a field, VID_START's data (video.h's VID_M_*), the picture's first line, the display list."""
    L, mach = ((262, 0x04), (312, 0x01))[std]
    LA = lines or L                                     # ANTIC's own line count
    first, dl, B = first or 32, dl or 0xBE10, blocks or LA
    ev, dma = {}, {}

    def put(t, a, d, f):
        assert t not in ev, (t, a)
        ev[t] = (a, d, f)

    at = lambda n, c: T0 + 114 * n + c                  # noqa: E731
    rd = lambda t, a, d: put(t, a, d, 0x01 | (cctl if a >> 8 == 0xD5 else 0))   # noqa: E731
    wr = lambda t, a, d: put(t, a, d, cctl if a >> 8 == 0xD5 else 0)                # noqa: E731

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
        rd(t + 1, 0xD509, 0x8D)
        n, c = divmod(t - T0, 114)
        for u in range(t + 2, at(n + (c >= 104), 105) + 1):         # the operand's read, held and repeated
            rd(u, 0xD50A, 0x1B)
        return at(n + (c >= 104), 105)

    rd(100, cv.PALREG, pal_reg if pal_reg is not None else (0x01 if std else 0x0F))
    t = poll(at(LA - 6, 3), 7, lambda v: v == 130)      # m1 (CPX VCOUNT / BNE)
    t += (at(LA - 1, blip) - t) % 11                    # m2 (LDA VCOUNT / LSR / CMP / BEQ), in step with the last line's blip
    t = poll(t, 11, lambda v: v >> 1 != 65)
    last = (LA - 1) >> 1                                # the resync: ANTIC's last line's VCOUNT (the player's LASTV)
    t = poll(poll(t, 7, lambda v: v == last - 1), 7, lambda v: v == last)
    rel = wsync(t)
    nb = (rel - T0) // 114 + 1                          # field 0's block 0 runs in this line, ANTIC's last
    wr(rel + 10, cv.START, start if start is not None else mach)
    if twice:
        wr(rel + 11 + 114 * 4, cv.START, mach)
    for f in range(4):                                  # 4 fields
        for k in range(B):
            S = at(nb + f * B + k, 0)
            wsync(S + 44)
            ev[S + prior] = (cv.PRIOR, 0xC1 if k & 1 else 0x41, 0)      # (over the halt's reads, where a test breaks it)
            ev[S + prior + 4] = (cv.COLBK, k & 255, 0)
            if k == 0 or (k == B - 1 and vreads == 'all'):              # frame_top's VCOUNT check (line 0), frame_end's (the last)
                rd(S + 138, cv.VCOUNT, vc(S + 138))
            wr(S + 142 + 8 * (k == B - 1), cv.FIELD if k == B - 1 else cv.CLOCK, 0)
        n0 = nb + 1 + f * LA                            # the field's line 0, ANTIC's
        for i in range((first - 8) // 8):               # the blank lines' display list bytes
            dma[at(n0 + 8 + 8 * i, 1)] = (dl + i, 0x70, 0x15)
        for j in range(2):
            for b in range(40):
                dma[at(n0 + first + j, 12 + b)] = (0xA000 + 40 * j + b, 0x55, 0x15)
    recs = sorted({**dma, **ev}.items())                # (the 6502's cycle, where both)
    hdr = b'A8CYCTRC' + struct.pack('<HHHBBIH', 1, 24, 8, 0, std, 0, 0) + bytes(2)
    return hdr + b''.join(struct.pack('<IHBB', t, *e) for t, e in recs) + struct.pack('<IHBB', recs[-1][0] + 1, 0, 0, 0x30)


def run(data):
    return cv.check(*cv.parse(data))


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

    def test_ambiguous(self):               # only line 0's reads (0 on lines 0 and 1): two numberings fit, which is a failure
        self.broken(trace(0, vreads='top'), 'vcount')

    def test_field_length(self):
        self.broken(trace(1, blocks=315), 'field')      # the 6502's fields of 315 lines, ANTIC's of 312

    def test_resync(self):
        self.broken(trace(1, twice=True), 'start')

    def test_picture_and_list(self):
        for std in (0, 1):
            self.broken(trace(std, first=56), 'picture')        # v0.3.1's PAL picture, 24 lines low
            self.broken(trace(std, dl=0xBE13), 'dlist')         # a display list that doesn't start at VP_DLIST

    def test_truncated(self):               # a run that died before the end mark must not pass on what it got
        with self.assertRaises(SystemExit):
            cv.parse(trace(1)[:-8])

    def test_cctl(self):
        self.broken(trace(0, cctl=0), 'cctl')


if __name__ == '__main__':
    unittest.main()
