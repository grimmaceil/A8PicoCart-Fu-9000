#!/usr/bin/env python3
"""The colour player, the 6502's side of a Game Boy, 2600 or music session (FW/cplayer.h, from cplayer.asm), cycle by cycle:
its own bytes on a 6502 that makes its bus cycles, ANTIC's DMA stealing some, and core 1's records. 20 runs: the three
players, NTSC and PAL ANTIC, each machine's two pictures (music has one), WSYNC's release at 104 and at 105. From the OS's jump to
START through the loader and rinit, three fields, the last with the end marker, to gone's mute. Checked against the
hardware's register numbers, typed in here, never the player's own labels:
 - set once: the players over the 2600's border, the colours, PRIOR, POKEY, exactly these registers and values;
 - on every line each of the six registers once, with its record's byte, on the design's cycle (its section 2);
 - every WSYNC write by cycle 103; no read of the cart by the 6502 in the 3 bus cycles after its write to the cart or
   to WSYNC (core 1's time for its work), nor by ANTIC after one to the cart;
 - the rest of a field's writes, in order: the split, the ten inputs a line each, the next field, POTGO, the list, DMA; the Game
   Boy's white, music's second colour, the next record's +0, first in each of the field end's lines and in line 0.
Then the marker gone in mid-field (the cart's button), in loop 1 and in loop 2: muted within a line of it. And three
controls, each of which must fail: two NOPs in the loop, a wrong record byte +0, a wrong +1.
python3 tests/test_cplayer.py"""
import collections
import os
import re
import sys

FW = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source', 'Pico VSCode Project', 'a8_pico_cart')
H = open(os.path.join(FW, 'cplayer.h')).read()
DEF = {n: int(v, 0) for n, v in re.findall(r'#define (\w+)\s+(0x[0-9A-F]+|\d+)', H)}
ARR = {n: bytes(int(b, 16) for b in re.findall(r'0x(\w\w)', t)) for n, t in re.findall(r'(\w+)\[\w+\] = \{(.*?)\}', H, re.S)}

# record +0 to +5: COLPF0, COLPF1, then the 2600's COLPF2, COLBK, AUDC1, AUDC2 or the Game Boy's AUDC1-4
REG = {'AP': (0xD016, 0xD017, 0xD018, 0xD01A, 0xD201, 0xD203), 'GP': (0xD016, 0xD017, 0xD201, 0xD203, 0xD205, 0xD207),
       'MP': (0xD01B, 0xD01A, 0xD201, 0xD203, 0xD205, 0xD207)}		# music: PRIOR, COLBK, AUDC1-4
COLOURS = {'AP': 4, 'GP': 2, 'MP': 2}
# ... and where each lands on a picture line, WSYNC's release at 105 and at 104 (minus: the line before's, less 114)
LAND = {'line': ((-6, -7), (-2, -3), (3, 2), (11, 10), (19, 18), (47, 43)),
        'lms': ((-6, -7), (-2, -3), (3, 2), (13, 12), (23, 21), (55, 51)),		# ANTIC's address fetch at 6-7
        'split': ((-2, -3), (3, 2), (9, 8), (17, 16), (39, 35), (65, 63))}		# scan line 200: VID_FIELD first
# music's: its line 200 has a plain instruction (one view, one list); a view's lines whose instruction has an address
LANDS = {'AP': LAND, 'GP': LAND, 'MP': {**LAND, 'split': ((-2, -3), (3, 2), (7, 6), (15, 14), (31, 27), (61, 59))}}
# rinit's: HPOSP0-3, SIZEP0-3 (quad: 32 clocks each: 16-47 and 208-239, the border to the picture's 48-207), GRAFP0-3,
# GRAFM, COLPM0-3 (black), COLPF2 (the 2600's and the Game Boy's come with the field), COLBK, PRIOR (players in front, no GTIA mode), GRACTL,
# CONSOL, AUDC1-4 (volume only, 0), AUDCTL, SKCTL (keyboard, slow pots), DMACTL, NMIEN
ONCE = {0xD000: 16, 0xD001: 208, 0xD002: 16, 0xD003: 208, **dict.fromkeys(range(0xD008, 0xD00C), 0xFF),
        **dict.fromkeys(range(0xD00D, 0xD011), 0xFF), 0xD011: 0, **dict.fromkeys(range(0xD012, 0xD016), 0), 0xD018: 14,
        0xD01A: 0, 0xD01B: 1, 0xD01D: 0, 0xD01F: 8, 0xD201: 16, 0xD203: 16, 0xD205: 16, 0xD207: 16, 0xD208: 0,
        0xD20F: 3, 0xD400: 0, 0xD40E: 0}
ONCES = {'AP': ONCE, 'GP': ONCE, 'MP': {**ONCE, 0xD017: 14, 0xD018: 0}}		# music: COLPF1, COLPF2: white text on black
MUTE = {0xD201: 16, 0xD203: 16, 0xD205: 16, 0xD207: 16, 0xD400: 0, 0xD01A: 0, 0xD01B: 0, **dict.fromkeys(range(0xD00D, 0xD011), 0)}
INPUTS = (0xD300, 0xD010, 0xD011, 0xD01F, 0xD20F, 0xD209, 0xD200, 0xD201, 0xD202, 0xD203)	# vpad.h's RAW_*: to $D5E0-$D5E9
MARK, WAIT = 0xA8, 0x8A

LD = {0xAD: 'A abs', 0xAE: 'X abs', 0xAC: 'Y abs', 0xBD: 'A abx', 0xA9: 'A imm', 0xA2: 'X imm', 0xA5: 'A zp', 0xA6: 'X zp', 0xA1: 'A izx'}
ST = {0x8D: 'A abs', 0x8E: 'X abs', 0x8C: 'Y abs', 0x9D: 'A abx', 0x85: 'A zp', 0x86: 'X zp', 0x95: 'A zpx', 0x81: 'A izx'}
CMP = {0xC9: 'A imm', 0xC5: 'A zp', 0xEC: 'X abs'}
BR = {0xD0: 'Z0', 0xF0: 'Z1', 0x30: 'N1', 0x10: 'N0', 0xB0: 'C1', 0x90: 'C0'}


def run(p, pal, y0, ny, early, fault=None, stop=None, F=3):
    """the errors, and the latest WSYNC write's cycle; stop: the field and record the marker is gone from"""
    name = {'AP': 'aplayer', 'GP': 'gplayer', 'MP': 'mplayer'}[p]
    LMS = (32, 134) if p == 'MP' else (y0 + 8, 110, 200)
    D = {n[3:]: v for n, v in DEF.items() if n.startswith(p)}
    LN, first = 312 if pal else 262, y0 + 8
    img, m, r = ARR[name + '_img'], bytearray(65536), dict(A=0, X=0, Y=0, N=0, Z=0, C=0)
    m[D['BASE']:0xC000] = ARR[name + '_bin']
    bad, wr, stack = [], [], []
    clk, dl, page, slot, k0, starts, late, at = 0, False, 0, 0, 0, 0, 0, 0	# page: of the image at $D5xx, None once a field is on
    t5 = tw = -9		# the last write to the cart, and that or one to WSYNC

    def dma(t):		# 1 refresh, 2 a fetch from the cart (antic.vhdl's cycles: tests/ghdl/README.md)
        l, c = t // 114 % LN, t % 114
        pic = first <= l < first + ny
        if 25 <= c <= 57 and c % 4 == 1:
            return 1
        if dl and 8 <= l <= first + ny and (c == 1 and (l >= first or l % 8 == 0) or c in (6, 7) and l in LMS + (first + ny,)
                                            and l >= first or pic and 20 <= c <= 98 and c % 2 == 0):
            return 2
        return 0

    def tick():		# the 6502's next cycle
        nonlocal clk
        while d := dma(clk):
            if d == 2 and clk - t5 <= 3:
                bad.append(('ANTIC reads the cart soon after a write', clk // 114 % LN, clk % 114))
            clk += 1
        clk += 1
        return clk - 1

    def rec(f, k, i):	# field f's record k: every byte its field's, line's and register's own
        return f * 7 + k * 5 + i * 31 + 1 & 255

    def rd(a):
        nonlocal at
        t, at = tick(), a
        l, c = t // 114 % LN, t % 114
        if (a >> 8 == 0xD5 or 0xA000 <= a < 0xC000) and t - tw <= 3:
            bad.append(('reads the cart soon after a write', hex(a), l, c))
        if a >> 8 == 0xD5:
            if page is not None:
                return img[page << 8 | a & 255]
            f, bot = divmod(slot, 2)
            k, i = k0 + ((a & 255) >> 3) + 201 * bot, a & 7
            if i == 6:
                return bot		# the tag
            if i == 7:
                return 0 if (f, k) >= (stop or (F - 1, LN)) else MARK
            return rec(f, k, i) ^ (fault == 'rec%d' % i and (f, k) == (1, 120))
        if a == 0xD40B:		# VCOUNT steps on cycle 111; past the last line it reads 131 (156) for that one cycle (HRM 4.10)
            return (l + (c >= 111)) % (LN + (c == 111)) >> 1
        if a == 0xD014:
            return 1 if pal else 15
        return INPUTS.index(a) * 16 + 9 if a in INPUTS else m[a]

    def wrt(a, v):
        nonlocal clk, dl, page, slot, k0, starts, late, t5, tw
        t = tick()
        l, c = divmod(t, 114)
        m[a] = v
        if a == 0xD40A:
            late, tw = max(late, c), t
            if c > 103:
                bad.append(('WSYNC late', l % LN, c))
            k0 = min(k0 + 1, LN - 201 if slot & 1 else 200)	# core 1's next record, at most the slot's last
            clk = (l + (c > 103)) * 114 + 105 - early
        elif 0xD000 <= a < 0xD600:
            wr.append((t, a, v))
            if a == 0xD400:
                dl = v == 0x22
            if a >= 0xD500:
                t5 = tw = t
                if a == 0xD5F0:
                    page = v & 1
                elif a == 0xD5F4:
                    slot, k0 = slot + 1, 0
                elif a == 0xD5F2:	# the first: no field yet (the image's WAIT again)
                    starts, k0 = starts + 1, 0
                    page = None if starts > 1 else 0

    def ea(mode, store=False):	# the operand's address, its cycles made
        nonlocal pc
        a = pc
        pc += 2 if mode in ('abs', 'abx') else 1
        if mode == 'imm':
            return a
        a = rd(a)
        if mode in ('zpx', 'izx'):
            rd(a)
            a = a + r['X'] & 255
        if mode == 'izx':
            a = rd(a) | rd(a + 1 & 255) << 8
        if mode in ('abs', 'abx'):
            a |= rd(pc - 1) << 8
        if mode == 'abx':
            b, a = a, a + r['X']
            if store or a >> 8 != b >> 8:
                rd(b & 0xFF00 | a & 255)	# the address before its carry
        return a

    def nz(v):
        r['N'], r['Z'] = v >> 7 & 1, int(v & 255 == 0)
        return v & 255

    pc, gone = D['START'], None
    while not (gone and at == 0xD20F):		# to gone's first read of the keys (SKSTAT), past its mute
        if fault == 'nops' and pc == D['STEPA']:
            for _ in range(4):
                tick()
        if pc == D['GONE']:
            gone = len(wr)
        if clk > (F + 5) * LN * 114:
            return bad + [('never left',)], late
        o = rd(pc)
        pc += 1
        if o in LD:
            r[LD[o][0]] = nz(rd(ea(LD[o][2:])))
        elif o in ST:
            wrt(ea(ST[o][2:], True), r[ST[o][0]])
        elif o in CMP:
            d = r[CMP[o][0]] - rd(ea(CMP[o][2:]))
            r['C'] = int(d >= 0)
            nz(d)
        elif o == 0xE9:		# sbc #
            d = r['A'] - rd(ea('imm')) - 1 + r['C']
            r['C'], r['A'] = int(d >= 0), nz(d)
        elif o == 0x29:		# and #
            r['A'] = nz(r['A'] & rd(ea('imm')))
        elif o == 0xC6:		# dec zp
            a = ea('zp')
            v = rd(a)
            wrt(a, v)
            wrt(a, nz(v - 1))
        elif o in BR:
            d = rd(pc)
            pc += 1
            if r[BR[o][0]] == int(BR[o][1]):
                rd(pc)
                a = pc + d - 256 * (d > 127)
                if a >> 8 != pc >> 8:
                    rd(pc)
                pc = a
        elif o in (0x4C, 0x20):	# jmp, jsr
            a = rd(pc)
            if o == 0x20:
                stack.append(pc + 2)
                tick(), tick(), tick()
            pc = a | rd(pc + 1) << 8
        elif o == 0x60:
            for _ in range(5):
                tick()
            pc = stack.pop()
        else:			# the one-byte ones: 2 cycles, the second reads the next byte
            rd(pc)
            if o == 0xCA:
                r['X'] = nz(r['X'] - 1)
            elif o == 0xE8:
                r['X'] = nz(r['X'] + 1)
            elif o == 0x8A:
                r['A'] = nz(r['X'])
            elif o == 0x4A:
                r['C'], r['A'] = r['A'] & 1, nz(r['A'] >> 1)
            elif o == 0x2A:
                r['C'], r['A'] = r['A'] >> 7, nz(r['A'] << 1 | r['C'])
            elif o not in (0x78, 0xD8, 0xEA):
                return bad + [('opcode', hex(o), hex(pc - 1))], late

    on = [j for j, w in enumerate(wr) if w[1] == 0xD5F2]	# the VID_STARTs: the second has a field
    once = {a: v for t, a, v in wr[:on[0]] if a < 0xD500}
    if once != ONCES[p]:
        bad.append(('set once', {hex(a): (once.get(a), ONCES[p].get(a)) for a in once.keys() | ONCES[p] if once.get(a) != ONCES[p].get(a)}))
    if [wr[j][2] for j in on] != [1 if pal else 4] * 2:
        bad.append(('VID_START', [wr[j] for j in on]))
    mute = {a: v for t, a, v in wr[gone:]}
    if mute != MUTE:
        bad.append(('mute', mute))
    f0 = next((t for t, a, v in wr if (a, v) == (0xD400, 0x22)), 0) // 114	# field 0's line 0
    if stop:
        l = wr[gone][0] // 114 - f0 - stop[0] * LN
        return bad + [('gone in line', l)] * (abs(l - stop[1]) > 1), late
    got, rest = collections.defaultdict(list), []
    for t, a, v in wr[on[1] + 1:gone]:
        if a in REG[p]:
            l, c = divmod(t + 9, 114)		# (from cycle 105 on: the next line's)
            got[(l - f0, REG[p].index(a))].append((c - 9, v))
        else:
            l, c = divmod(t, 114)
            rest.append((l - f0, a, v if a != 0xD5F4 and a != 0xD20B else None))
            if a == 0xD5F4 and (l - f0) % LN == 199 and not 99 <= c <= 110:		# past line 199's last fetch, before line 200's first
                bad.append(('split', c))
    want = []
    for f in range(F):
        b = f * LN
        white = lambda l: [(b + l, 0xD016 if p == 'MP' else 0xD018, rec(f, l + 1, 0))] * (p != 'AP')
        want += white(0) + [(b, 0xD20B, None), (b, 0xD400, 0x22), (b, 0xD402, 0x10), (b, 0xD403, 0xBE), (b + 199, 0xD5F4, None)]
        want += [w for i in range(10) for w in (*white(LN - 11 + i), (b + LN - 11 + i, 0xD5E0 + i, i * 16 + 9))] + white(LN - 1) + [(b + LN - 1, 0xD5F4, None)] * (f < F - 1)
        for l in range(LN):
            pic = first <= l < first + ny
            kind = 'split' if l == 200 else 'lms' if l in LMS else 'line'
            for i in range(6):
                w = got.pop((b + l, i), [])
                if i < 2 and not 1 <= l <= LN - 12:		# the field's end (step): COLPF0, COLPF1 show nothing there
                    ok = not w
                elif len(w) != 1:
                    ok = False
                elif w[0][1] != rec(f, l + (i > 2), i):
                    bad.append(('value', i, f, l, w[0][1], rec(f, l + (i > 2), i)))
                    continue
                else:		# a blank line: a colour before the picture's first clock (cycle 24)
                    ok = w[0][0] == LANDS[p][kind][i][early] if pic else i >= COLOURS[p] or w[0][0] < 24
                if not ok:
                    bad.append(('lands', i, f, l, w))
    if got or rest != want:
        bad.append(('other writes', dict(got), [(a, b) for a, b in zip(rest, want) if a != b][:3], len(rest), len(want)))
    return bad, late


def main():
    for p, name in (('AP', 'aplayer'), ('GP', 'gplayer'), ('MP', 'mplayer')):
        img = ARR[name + '_img']
        assert len(img) == 512 and img[7] == WAIT and img[0xFC:0x100] == b'A8PC' and DEF[p + '_MARK'] == MARK, name
        assert DEF[p + '_LEN'] == len(ARR[name + '_bin']) == 0xC000 - DEF[p + '_BASE'], name
    fails, latest = 0, 0
    for p, y0, ny in (('AP', 8, 224), ('AP', 0, 239), ('GP', 12, 216), ('GP', 48, 144), ('MP', 24, 192)):
        for pal in (0, 1):
            for early in (0, 1):
                bad, late = run(p, pal, y0, ny, early)
                latest = max(latest, late)
                if bad:
                    fails += 1
                    print(p, 'PAL' if pal else 'NTSC', ny, 'lines, release', 105 - early, ':', len(bad), 'errors:', bad[:3])
    for p, y0, ny in (('AP', 8, 224), ('GP', 12, 216), ('MP', 24, 192)):
        for k in (100, 220):
            bad = run(p, 0, y0, ny, 0, stop=(1, k))[0]
            if bad:
                fails += 1
                print(p, 'the marker gone from record', k, ':', bad[:3])
    if fails:
        sys.exit('test_cplayer.py: FAIL')
    for fault, want in (('nops', 'WSYNC late'), ('rec0', ('value', 0)), ('rec1', ('value', 1))):
        for p, y0, ny in (('AP', 8, 224), ('GP', 12, 216), ('MP', 24, 192)):
            bad = run(p, 0, y0, ny, 0, fault)[0]
            if not (bad and bad[0][0] == want if fault == 'nops' else [b[:2] for b in bad] == [want]):
                fails += 1
                print('control', fault, p, 'not caught:', bad[:3])
    if fails:
        sys.exit('test_cplayer.py: FAIL')
    print(f'test_cplayer.py (the colour player, 20 runs: every write by value and cycle, the latest WSYNC at {latest} of 103; 3 controls fail): PASS')


if __name__ == '__main__':
    main()
