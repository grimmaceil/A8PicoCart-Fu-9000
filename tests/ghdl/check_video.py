#!/usr/bin/env python3
"""check_video.py TRACE: the video player's timing in a cycle trace of the
MiSTer fault core (tb_vplayer.vhd; format: the diag project's
docs/design/cycle-trace-format.md): 8-byte records, a header whose byte 15
is the standard, 0 NTSC or 1 PAL. Exit 0 and "PASS", or 1 and what failed.
Standard library only.

Time. A scan line is 114 cycles. The reference is ANTIC's own: every WSYNC
the 6502 writes ends (its next instruction's first cycle runs before the
halt, its second repeats in the trace each cycle of it and runs on the last)
on cycle 105 of a line (antic.vhdl: wsync_reset at hcount $D2), so the first
WSYNC's release (the last of those repeated records) puts line starts at its
clock - 105 (mod 114), and every other release must agree. The line NUMBER comes
from the 6502's VCOUNT reads ($D40B), as the HRM (4.10, "End-of-frame
anomaly") and antic.vhdl have it: the count of the next line from cycle 111
of the line before (vcount_increment at hcount $DE), VCOUNT its bits 8-1; on
the last line's cycle 111 the count is the field's lines, 262 or 312 (VCOUNT
131, $83, or 156, $9C: the reset comes one enable later), 0 from cycle 112.
A read's cycle is taken to within one either way, and exactly one numbering
of the lines mod 262/312 must fit every read (they are all tried; none fits:
the standard's line count isn't ANTIC's, or the 6502 saw VCOUNT out of step;
more than one: the reads don't say which line is which, a failure too).

Checks (L = 262 or 312; vplayer.h's labels):
 - the 6502 reads $D014 (GTIA's PAL register: bits 1-3 zero on PAL) and the
   standard shows in it;
 - VID_START ($D5F2) is written once (a second is a resync: the player lost
   step), with the machine as its data (video.h's VID_M_*: bit 0 a PAL ANTIC,
   bit 2 an NTSC GTIA; the core's one PAL bit makes both chips one standard:
   $04 NTSC, $01 PAL);
 - the VCOUNT reads fit one line numbering, none above L / 2;
 - every WSYNC ends on cycle 105 of a line (114-cycle lines);
 - block k of a field (k counts PRIOR writes since VID_START or VID_FIELD):
   its PRIOR ($D01B, $41 or $C1) and COLBK ($D01A, k mod 256: the test's
   blocks say k that way) are written at the end of line k-1, the right-hand
   overscan and ANTIC's horizontal blank (antic.vhdl: 111-16): cycles 105-113
   of line k-1 or 0-20 of line k; a field has L blocks and
   L-1 VID_CLOCK writes, and VID_FIELD writes are 114 * L cycles apart;
 - ANTIC's DMA after VID_START: the display list's first fetch of each
   field is at VP_DLIST ($BE10, one list for both standards) and the
   picture's first line's data ($A000) is fetched in line 32 on both, fields
   114 * L cycles apart;
 - every 6502 access to $D5xx has CCTL asserted.
"""
import struct
import sys
from collections import defaultdict

from mkvid import vplayer

LINE, RELEASE, STEP, HBLANK_LATE, FIRST = 114, 105, 111, 20, 32
STD = ((262, 0x04), (312, 0x01))                 # per standard: lines a field, VID_START's data (NTSC GTIA; PAL ANTIC)
LAB = vplayer()[0]
DL, DL_END = LAB['VP_DLIST'], LAB['VP_START']    # the display list (the code follows it)
PALREG, WSYNC, VCOUNT, COLBK, PRIOR = 0xD014, 0xD40A, 0xD40B, 0xD01A, 0xD01B
CLOCK, START, FIELD = 0xD5F0, 0xD5F2, 0xD5F4
CCTL, S5 = 8, 4


def parse(data):
    """(video byte, [(clock, address, data, flags)] up to the end mark, which must be there; clocks whole)."""
    assert data[:8] == b'A8CYCTRC' and data[8:10] == b'\1\0'
    hl, std = struct.unpack_from('<H', data, 10)[0], data[15]
    recs, hi, prev = [], 0, -1
    for lo, a, d, f in struct.iter_unpack('<IHBB', data[hl:hl + (len(data) - hl) // 8 * 8]):
        n = hi + lo
        if n <= prev:
            hi += 1 << 32
            n += 1 << 32
        if f & 0x30 == 0x30:
            break
        recs.append((n, a, d, f))
        prev = n
    else:
        sys.exit('no end mark: the run stopped early')
    return std, recs


def vcount(L, n, c):
    """VCOUNT in cycle c of line n (0 to L-1) of an ANTIC of L lines."""
    x = n + (c >= STEP)
    return 0 if x == L and c > STEP else x >> 1


def check(std, recs):
    """The failures (strings; none: a pass) of the records recs of standard std."""
    L, mach = STD[std]
    bad, seen = [], defaultdict(int)

    def fail(kind, msg):
        seen[kind] += 1
        if seen[kind] <= 3:
            bad.append(f'{kind}: {msg}' + (' (more of these not shown)' if seen[kind] == 3 else ''))

    cpu = [r for r in recs if r[3] & 0x30 == 0]
    dma = [r for r in recs if r[3] & 0x30 == 0x10 and r[1]]          # (refresh cycles are address 0)
    wr = lambda a: [r for r in cpu if r[1] == a and not r[3] & 1]    # noqa: E731
    for r in cpu:
        if r[1] >> 8 == 0xD5 and not r[3] & CCTL:
            fail('cctl', f'clock {r[0]}: ${r[1]:04X} without CCTL')

    pal = [r for r in cpu if r[1] == PALREG and r[3] & 1]
    if not pal:
        fail('d014', 'the 6502 never reads $D014')
    for r in pal:
        if (r[2] & 0x0E == 0) != bool(std):
            fail('d014', f'clock {r[0]}: $D014 reads ${r[2]:02X}: not a {"PAL" if std else "NTSC"} machine')

    st = wr(START)
    if len(st) != 1:
        fail('start', f'{len(st)} VID_START writes at clocks {[r[0] for r in st[:5]]}, want 1')
    for r in st:
        if r[2] != mach:
            fail('start', f'clock {r[0]}: VID_START data ${r[2]:02X}, want ${mach:02X}')
    if not st:
        return bad
    t_start = st[0][0]

    # line starts: the WSYNC releases
    rel = []
    for i, r in enumerate(cpu[:-3]):             # (the next instruction's opcode, then its operand read again each cycle)
        if r[1] == WSYNC and not r[3] & 1:
            j = i + 3
            while j < len(cpu) and cpu[j][1] == cpu[i + 2][1]:
                j += 1
            if j < len(cpu):
                rel.append(cpu[j - 1][0])
    if not rel:
        fail('wsync', 'no WSYNC release')
        return bad
    A = rel[0] - RELEASE
    for t in rel:
        if (t - A) % LINE != RELEASE:
            fail('wsync', f'clock {t}: a WSYNC ends on cycle {(t - A) % LINE} of its line, not {RELEASE}')

    # the line numbering from VCOUNT: the reads' clocks from the first line start, each to within a cycle
    vc = [(r[0] - A, r[2]) for r in cpu if r[1] == VCOUNT and r[3] & 1]
    if any(v > L >> 1 for _, v in vc):
        fail('vcount', f'a read above {L >> 1}: {max(v for _, v in vc)}')
    ok = lambda s, u, v: any(vcount(L, ((u + d) // LINE + s) % L, (u + d) % LINE) == v for d in (-1, 0, 1))  # noqa: E731
    fit = [s for s in range(L) if all(ok(s, u, v) for u, v in vc)]
    if len(fit) != 1:
        why = f'{len(fit)} numberings of {L} lines (shifts {fit[:4]}): which line is which is not known' if fit else \
            f'no numbering of {L} lines (best: {min(sum(not ok(s, u, v) for u, v in vc) for s in range(L))} wrong)'
        fail('vcount', f'{len(vc)} VCOUNT reads fit {why}')
        return bad
    s = fit[0]
    line = lambda t: (((t - A) // LINE + s) % L, (t - A) % LINE)                    # noqa: E731

    # the blocks, by field
    nfield, k, nclock, fields = 0, None, 0, []
    for r in cpu:
        if r[0] < t_start:
            continue
        if r[1] in (START, FIELD) and not r[3] & 1:
            if k is not None:
                if k != L:
                    fail('field', f'clock {r[0]}: the field before had {k} blocks, want {L}')
                if nclock != L - 1:
                    fail('field', f'clock {r[0]}: the field before had {nclock} VID_CLOCK writes, want {L - 1}')
            k, nclock = 0, 0
            fields.append(r[0])
        elif r[1] == CLOCK and not r[3] & 1:
            nclock += 1
        elif r[1] in (PRIOR, COLBK) and not r[3] & 1 and k is not None:
            kb = k if r[1] == PRIOR else k - 1
            if r[1] == PRIOR:
                k += 1
                if r[2] not in (0x41, 0xC1):
                    fail('block', f'clock {r[0]}: PRIOR ${r[2]:02X}')
            elif r[2] != kb & 0xFF:
                fail('block', f'clock {r[0]}: COLBK {r[2]} in block {kb}')
            ln, c = line(r[0])
            if not (c >= 105 and ln == (kb - 1) % L or c <= HBLANK_LATE and ln == kb % L):
                fail('hblank', f'clock {r[0]}: block {kb}\'s {"PRIOR" if r[1] == PRIOR else "COLBK"} on cycle {c} of line {ln}, '
                               f'not 105-113 of line {(kb - 1) % L} or 0-{HBLANK_LATE} of line {kb % L}')
    if len(fields) < 3:
        fail('field', f'{len(fields)} VID_START/VID_FIELD writes: a run too short (3 are the least: two fields)')
    for a, b in zip(fields[1:], fields[2:]):
        if b - a != LINE * L:
            fail('field', f'VID_FIELD writes at {a} and {b}: {b - a} cycles apart, want {LINE * L}')

    # ANTIC's own fetches: the display list and the picture, per field (a gap of 20 lines splits them)
    def groups(lo, hi):
        g = []
        for r in dma:
            if r[0] > t_start and lo <= r[1] < hi:
                if not g or r[0] - g[-1][-1][0] > 20 * LINE:
                    g.append([])
                g[-1].append(r)
        return g
    dls, pics = groups(DL, DL_END), groups(0xA000, 0xA028)
    for g in dls:
        if g[0][1] != DL:
            fail('dlist', f'clock {g[0][0]}: the display list is fetched from ${g[0][1]:04X}, want ${DL:04X}')
    for g in pics:
        if line(g[0][0])[0] != FIRST:
            fail('picture', f'clock {g[0][0]}: the picture starts in line {line(g[0][0])[0]}, want {FIRST}')
    for gs, what in ((dls, 'display list'), (pics, 'picture')):
        for a, b in zip(gs, gs[1:]):
            if b[0][0] - a[0][0] != LINE * L:
                fail('ANTIC', f'the {what} fetches {b[0][0] - a[0][0]} cycles apart, want {LINE * L}')
    if len(dls) < 3 or len(pics) < 3:
        fail('ANTIC', f'{len(dls)} display lists, {len(pics)} pictures fetched: a run too short (3 each are the least)')
    return bad


def main():
    std, recs = parse(open(sys.argv[1], 'rb').read())
    bad = check(std, recs)
    print('\n'.join(bad) or f'PASS: {"PAL" if std else "NTSC"}, {len(recs)} cycles')
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main())
