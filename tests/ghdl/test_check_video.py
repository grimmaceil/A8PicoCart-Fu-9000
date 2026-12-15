#!/usr/bin/env python3
"""check_video.py's tests: an ideal trace of the player (built here, one
event at a time, as the design says the 6502 and ANTIC make them: the
numbers are vplayer.asm's: a block's WSYNC, release on cycle 105, PRIOR on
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


def trace(std, lines=None, start=None, prior=107, pal_reg=None, first=None, dl=None, blocks=None, twice=False, cctl=cv.CCTL):
    """An ideal trace of standard std (bytes); the keywords break it: lines (ANTIC's lines a field),
    start (VID_START's data), prior (the cycle of a block's PRIOR write), pal_reg ($D014's data),
    first (the picture's first line), dl (the display list's start), blocks (the 6502's lines a field),
    twice (a second VID_START), cctl (the flag of a $D5xx access)."""
    L, last, f0, d0 = cv.STD[std]
    LA = lines or L                                     # ANTIC's own line count
    first, dl, B = first or f0, dl or d0, blocks or LA
    ev, dma = {}, {}

    def put(t, a, d, f):
        assert t not in ev, (t, a)
        ev[t] = (a, d, f)

    at = lambda n, c: T0 + 114 * n + c                  # noqa: E731
    vc = lambda n, c: ((n + (c >= 111)) % LA) >> 1      # noqa: E731
    rd = lambda t, a, d: put(t, a, d, 0x01 | (cctl if a >> 8 == 0xD5 else 0))   # noqa: E731
    wr = lambda t, a, d: put(t, a, d, cctl if a >> 8 == 0xD5 else 0)                # noqa: E731

    def wsync(t):                                       # STA WSYNC at t, the next opcode held, released on 105
        wr(t, cv.WSYNC, 0)
        rd(t + 1, 0xD509, 0x8D)
        n, c = divmod(t - T0, 114)
        for u in range(t + 2, at(n + (c >= 104), 105) + 1):         # the operand's read, held and repeated
            rd(u, 0xD50A, 0x1B)
        return at(n + (c >= 104), 105)

    rd(100, cv.PALREG, pal_reg if pal_reg is not None else (0x01 if std else 0x0F))
    t = at(LA - 6, 3)                                   # resync: poll VCOUNT up to line LA-3's end, WSYNC, START
    while divmod(t - T0, 114) < (LA - 3, 111):
        rd(t, cv.VCOUNT, vc(*divmod(t - T0, 114)))
        t += 7
    rd(t, cv.VCOUNT, vc(*divmod(t - T0, 114)))
    rel = wsync(t + 4)
    wr(rel + 10, cv.START, start if start is not None else last)
    if twice:
        wr(rel + 11 + 114 * 4, cv.START, last)
    for f in range(4):                                  # 4 fields
        for k in range(B):
            S = at(LA - 1 + f * B + k, 0)
            wsync(S + 44)
            ev[S + prior] = (cv.PRIOR, 0xC1 if k & 1 else 0x41, 0)      # (over the halt's reads, where a test breaks it)
            ev[S + prior + 4] = (cv.COLBK, k & 255, 0)
            if k in (0, B - 1):
                rd(S + 138, cv.VCOUNT, vc(*divmod(S + 138 - T0, 114)))
            wr(S + 142 + 8 * (k == B - 1), cv.FIELD if k == B - 1 else cv.CLOCK, 0)
        n0 = (f + 1) * LA                               # the field's line 0, ANTIC's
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
    def test_good(self):
        for std in (0, 1):
            self.assertEqual(run(trace(std)), [], std)

    def broken(self, data, kind):
        bad = run(data)
        self.assertTrue(any(b.startswith(kind) for b in bad), (kind, bad))

    def test_wrong_standard(self):          # a PAL run (line count, $D014, last) read as NTSC, and the other way
        for std in (0, 1):
            d = bytearray(trace(std))
            d[15] = 1 - std
            self.assertTrue(run(bytes(d)), std)
        self.broken(trace(1, start=130), 'start')       # VID_START's data of the other standard
        self.broken(trace(1, pal_reg=0x0F), 'd014')     # a PAL player that read an NTSC machine

    def test_prior_mid_line(self):
        for std in (0, 1):
            self.broken(trace(std, prior=50), 'hblank')
            self.broken(trace(std, prior=107 + 40), 'hblank')   # (cycle 33 of line k)

    def test_300_line_field(self):
        self.broken(trace(1, lines=300), 'vcount')
        self.broken(trace(0, lines=300), 'vcount')

    def test_field_length(self):
        self.broken(trace(1, blocks=315), 'field')      # the 6502's fields of 315 lines, ANTIC's of 312

    def test_resync(self):
        self.broken(trace(1, twice=True), 'start')

    def test_picture_and_list(self):
        self.broken(trace(1, first=48), 'picture')              # PAL's picture where NTSC's list would put it...
        self.broken(trace(1, dl=0xBE13), 'dlist')               # NTSC's display list on PAL

    def test_truncated(self):               # a run that died before the end mark must not pass on what it got
        with self.assertRaises(SystemExit):
            cv.parse(trace(1)[:-8])

    def test_cctl(self):
        self.broken(trace(0, cctl=0), 'cctl')


if __name__ == '__main__':
    unittest.main()
