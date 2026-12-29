#!/usr/bin/env python3
"""check_video.py TRACE: the video player's timing (the shared player
in RAM, cplayer.asm's mplayer, a record a line) in a cycle trace of the MiSTer fault core
(tb_vplayer.vhd; format: the diag project's docs/design/cycle-trace-format.md):
8-byte records, a header whose byte 15 is the standard, 0 NTSC or 1 PAL.
Exit 0 and "PASS", or 1 and what failed; then the run's numbers (VID_START,
the fields, the WSYNC writes' latest cycle per kind of line, PRIOR's and
COLBK's cycles). Standard library only.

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

Checks (L = 262 or 312; cplayer.h's labels):
 - the 6502 reads $D014 (GTIA's PAL register: bits 1-3 zero on PAL) and the
   standard shows in it;
 - VID_START ($D5F2) is written once (a second is a resync: the player lost
   step), with the machine as its data (video.h's VID_M_*: bit 0 a PAL ANTIC,
   bit 2 an NTSC GTIA; the core's one PAL bit makes both chips one standard:
   $04 NTSC, $01 PAL);
 - the VCOUNT reads fit one line numbering, none above L / 2;
 - every WSYNC ends on cycle 105 of a line (114-cycle lines);
 - every WSYNC is written by cycle 103 of its line, in time to be let go on
   105 of the same line (on 104 or later: the step ran past its line, as
   vsim.c and video_sim.mjs have it; antic.vhdl asserts the halt a cycle
   after the write, wsync_delay, and lets go on 105, wsync_reset). Reported:
   the latest write and its slack (103 - its cycle) for each kind of line:
   the picture's (64 cycles free for the 6502 on a mode F line), the LMS
   lines 32 and 134 (62: ANTIC fetches the LMS address on cycles 6-7 too),
   the other blank ones, the field's last, L-4 to L-1 (the keys, the
   marker, VID_FIELD), and line 0 (DMACTL, the display list);
 - record k of a field (step k is the one after its WSYNC write k + 1 since
   the field's start): its PRIOR ($D01B, $41 or $C1) and COLBK ($D01A, k mod
   256: the test's records say k that way), in steps 1 to L-12 (not in the
   blank lines at the field's end), are written at the end of line k-1, the right-hand
   overscan and ANTIC's horizontal blank (antic.vhdl: 111-16): cycles 105-113
   of line k-1 or 0-20 of line k; a field has L-12 of each and L WSYNC writes
   (the cart's advances); VID_FIELD is written twice a field, after step 200's
   WSYNC (line 199: the cart's bottom slot) and in its last line, and those
   last ones are 114 * L cycles apart;
 - the 6502 runs from RAM from the loader's first opcode on: no instruction
   fetched from the cart ($A000-$BFFF or $D5xx). An instruction fetched from
   p is a read of p that the 6502's next cycle follows with a read of p + 1,
   as every instruction's second cycle does (the player's own reads of the
   cart are each followed by an opcode from RAM); the loader's first is the
   first such at MP_LDR ($0100: `start`'s copy loop reads it once before, its
   STA $0100,X's dummy read);
 - no 6502 access to the cart (S4, S5 or CCTL) in the 3 cycles after its write
   to $D5xx or to WSYNC (core 1's time for its work: cart_engines.h);
 - ANTIC's DMA after VID_START: the display list's first fetch of each
   field is at MP_DLIST ($BE10, one list for both standards) and the
   picture's first line's data ($A010) is fetched in line 32 on both, fields
   114 * L cycles apart;
 - every 6502 access to $D5xx has CCTL asserted.
"""
import struct
import sys
from collections import defaultdict

from mkvid import vplayer

LINE, RELEASE, STEP, HBLANK_LATE, FIRST, LAST_OK, SPLIT = 114, 105, 111, 20, 32, 103, 201   # (SPLIT: WSYNC writes to the first VID_FIELD)
LMS = (32, 134)                                  # the display list's LMS lines: $A010 and $B000
STD = ((262, 0x04), (312, 0x01))                 # per standard: lines a field, VID_START's data (NTSC GTIA; PAL ANTIC)
LAB = vplayer()[0]
DL, DL_END, LDR = LAB['MP_DLIST'], LAB['MP_START'], LAB['MP_LDR']   # the display list (`start` follows it); the loader
PALREG, WSYNC, VCOUNT, COLBK, PRIOR = 0xD014, 0xD40A, 0xD40B, 0xD01A, 0xD01B
IMG, START, FIELD = 0xD5F0, 0xD5F2, 0xD5F4
S4, S5, CCTL = 2, 4, 8
CART = S4 | S5 | CCTL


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
    """(failures, notes) of the records recs of standard std: the failures (strings; none: a pass), the run's numbers."""
    L, mach = STD[std]
    bad, notes, seen = [], [], defaultdict(int)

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
        return bad, notes
    t_start = st[0][0]
    notes.append(f'VID_START at clock {t_start}, data ${st[0][2]:02X}; $D014 read {len(pal)} times: '
                 + ', '.join(f'${d:02X}' for d in sorted({r[2] for r in pal})))

    # RAM: from the loader's first opcode no instruction from the cart, and the cart left alone 3 cycles after a write
    op = [a for a, b in zip(cpu, cpu[1:]) if a[3] & b[3] & 1 and b[1] == a[1] + 1]     # instructions fetched (and some data)
    ram = next((a[0] for a in op if a[1] == LDR), None)
    if ram is None:
        fail('ram', f'no instruction fetched from ${LDR:04X}: the loader never ran')
    for a in op:
        if ram is not None and a[0] >= ram and a[3] & CART:
            fail('ram', f'clock {a[0]}: an instruction fetched from the cart at ${a[1]:04X}')
    for i, r in enumerate(cpu):
        if not r[3] & 1 and (r[1] >> 8 == 0xD5 or r[1] == WSYNC):
            for q in cpu[i + 1:i + 4]:
                if q[0] - r[0] <= 3 and q[3] & CART:
                    fail('quiet', f'clock {q[0]}: the 6502 at ${q[1]:04X} {q[0] - r[0]} cycles after its write to ${r[1]:04X}')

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
        return bad, notes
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
        return bad, notes
    s = fit[0]
    line = lambda t: (((t - A) // LINE + s) % L, (t - A) % LINE)                    # noqa: E731

    # the WSYNC writes' cycles, the latest per kind of line
    kinds = ('picture', f'LMS {LMS[0]}, {LMS[1]}', 'blank', f'{L - 4}-{L - 1}', 'line 0')
    latest = {}
    for r in wr(WSYNC):
        ln, c = line(r[0])
        kind = kinds[4 if ln == 0 else 3 if ln >= L - 4 else 1 if ln in LMS else 0 if FIRST <= ln < FIRST + 192 else 2]
        latest[kind] = max(latest.get(kind, 0), c)
        if c > LAST_OK:
            fail('late', f'clock {r[0]}: WSYNC written on cycle {c} of line {ln}, after {LAST_OK}: its line missed')
    notes.append('WSYNC written by cycle (slack): ' + ', '.join(f'{k} {latest[k]} ({LAST_OK - latest[k]})' for k in kinds if k in latest))

    # the records, by field: nw WSYNC writes since its start, so step nw - 1, record nw - 1
    nw, n, fields, cyc = None, {PRIOR: 0, COLBK: 0}, [], {PRIOR: set(), COLBK: set()}
    for r in cpu:
        if r[0] < t_start or r[3] & 1:
            continue
        if r[1] == FIELD and nw == SPLIT:       # (the top slot's end, in mid-field: the bottom follows)
            continue
        if r[1] in (START, FIELD):
            if nw is not None and (nw, n[PRIOR], n[COLBK]) != (L, L - 12, L - 12):
                fail('field', f'clock {r[0]}: the field before had {n[PRIOR]} PRIORs, {n[COLBK]} COLBKs and {nw} WSYNC writes, '
                              f'want {L - 12}, {L - 12} and {L}')
            nw, n = 0, {PRIOR: 0, COLBK: 0}
            fields.append(r[0])
        elif r[1] == WSYNC and nw is not None:
            nw += 1
        elif r[1] in (PRIOR, COLBK) and nw is not None:
            kb = nw - 1
            n[r[1]] += 1
            if r[1] == PRIOR:
                if r[2] not in (0x41, 0xC1):
                    fail('record', f'clock {r[0]}: PRIOR ${r[2]:02X}')
            elif r[2] != kb & 0xFF:
                fail('record', f'clock {r[0]}: COLBK {r[2]} in record {kb}')
            ln, c = line(r[0])
            cyc[r[1]].add(c if ln == (kb - 1) % L else c + LINE)
            if not (c >= 105 and ln == (kb - 1) % L or c <= HBLANK_LATE and ln == kb % L):
                fail('hblank', f'clock {r[0]}: record {kb}\'s {"PRIOR" if r[1] == PRIOR else "COLBK"} on cycle {c} of line {ln}, '
                               f'not 105-113 of line {(kb - 1) % L} or 0-{HBLANK_LATE} of line {kb % L}')
    if len(fields) < 3:
        fail('field', f'{len(fields)} VID_START/VID_FIELD writes: a run too short (3 are the least: two fields)')
    for a, b in zip(fields[1:], fields[2:]):
        if b - a != LINE * L:
            fail('field', f'VID_FIELD writes at {a} and {b}: {b - a} cycles apart, want {LINE * L}')
    notes.append(f'VID_FIELD at clocks {fields[1:]}: ' + ', '.join(map(str, sorted({b - a for a, b in zip(fields[1:], fields[2:])})))
                 + ' cycles apart')
    notes.append('cycles from the start of line k-1 (114 on: line k): '
                 + ', '.join(f'{n} {min(cyc[a])}-{max(cyc[a])}' for a, n in ((PRIOR, 'PRIOR'), (COLBK, 'COLBK')) if cyc[a]))

    # ANTIC's own fetches: the display list and the picture, per field (a gap of 20 lines splits them)
    def groups(lo, hi):
        g = []
        for r in dma:
            if r[0] > t_start and lo <= r[1] < hi:
                if not g or r[0] - g[-1][-1][0] > 20 * LINE:
                    g.append([])
                g[-1].append(r)
        return g
    dls, pics = groups(DL, DL_END), groups(0xA010, 0xA038)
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
    return bad, notes


def main():
    std, recs = parse(open(sys.argv[1], 'rb').read())
    bad, notes = check(std, recs)
    print('\n'.join(bad + notes) if bad else '\n'.join([f'PASS: {"PAL" if std else "NTSC"}, {len(recs)} cycles'] + notes))
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main())
