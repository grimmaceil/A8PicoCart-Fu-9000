#!/usr/bin/env python3
"""
Makes the bank-walking test cartridges for carts over 128K: one CAR per
type the firmware serves (bigcart.h), each with every bank filled with a
pattern of its own and a small program (tests/bigtest/bigtest.asm) that
runs from RAM, walks all the banks for ever and counts what it finds wrong.

    python tests/mkbigtest.py [--out DIR] [--types 42,75,...] [--spoil TYPE:BANK:ADDR]
    python tests/mkbigtest.py --rand [--start-pass N] [...]      (BIGRAND<type>.CAR)

Needs MADS (the MADS environment variable, or mads on PATH). The images
are made for testing only and aren't committed.

What the program checks in every bank, every pass:
  - the switch is made by code IN the cartridge (JSR $A004: the same code
    in every bank), so the opcode after it is fetched from the new bank in
    the very next bus cycle; that code returns the bank's number from
    $A001. Then JSR $A000 (LDA #bank, RTS);
  - every pattern byte: (low address byte EOR bank) + high address byte,
    at $A800-$BEFF, and for the 16K types at $8000-$9FFF as well;
  - the sum of the bank's code area ($A000-$A7FF and $BF00-$BFFF) against
    the sum the image has at $A7FC, plus the bank's number.
So every byte of the image is read once a pass. And ANTIC fetches eight
screen lines from $B000 of the bank being checked, all the time.

On the screen (the first four lines; the rest is the cartridge's pattern):
    BIG CART BANK TEST    CAR TYPE 42
    PASS 0003   BANK 5A            passes done, the bank being checked (hex)
    ERRORS 0000  FIRST BANK -- AT ----    wrong pattern bytes; the first error's place
    WRONG BANK 0000   BAD SUM 0000

--spoil TYPE:BANK:ADDR flips a bit of one pattern byte, for a control: the
program must then count one error a pass and show that bank and address.

--rand makes the random-access test instead (tests/bigtest/bigrand.asm):
BIGRAND<type>.CAR. Random banks, a routine of about 1700 instructions of
straight-line code in every bank (made here, different in each, run from
the bank itself: on a cart served from flash every cycle of it is a flash
fetch), 256 reads at random addresses of the bank's pattern, and hops from
bank to bank by code in the cartridge. Its screen has the pass's seed as
well; --start-pass N (hex) starts at that pass, to repeat one. "BAD SUM"
there counts routines that came back with the wrong result. With --rand,
--spoil of an address in $A800-$B7FF spoils that bank's routine.

--off makes the off/on test (tests/bigtest/bigoff.asm): BIGOFF<type>.CAR, for
the types with 16K banks that a written byte switches off: the cart switched
on and off for every byte as sf2 does, and the computer's RAM under it used
at once. --antic makes the ANTIC test (tests/bigtest/bigantic.asm):
BIGANTIC<type>.CAR (63 and 28 if no type is given): ANTIC fetches a
screen's rows and character set from the cartridge, and GTIA's collisions
count the wrong ones (the picture and what a count means: bigantic.asm).
--vbi EXC makes the brief-switch test for the bus simulation
(tests/bigtest/bigvbi.asm): BIGVBI<type>.CAR: the bank away for EXC * 100
cycles once a frame, as sf2's music call (8), or for good (40); :OTHER
(hex) the byte written for "away" (ff: a Flash MegaCart off), :VIA a second
one after it, for as long again (empty: none), :SCR (hex) the screen's bank
where it isn't the power-on one, :HOLD the wait's cart-only turns between
two cycles that aren't the cart's (2: about sf2's share), :ALT (hex) a second
screen bank and :ALTN the frames a screen stays before the other comes.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
# CAR type: (name, bank size, banks, the bank from the address of a $D5xx access?)
TYPES = {
    42: ('Atarimax 1 MB (old)', 8192, 128, True),
    75: ('Atarimax 1 MB (new)', 8192, 128, True),
    30: ('MegaCart 256K', 16384, 16, False),
    31: ('MegaCart 512K', 16384, 32, False),
    32: ('MegaCart 1 MB', 16384, 64, False),
    64: ('MegaCart 2 MB', 16384, 128, False),
    61: ('MegaMax 2 MB', 16384, 128, True),
}
# ... and the types the 400/800's one engine serves besides (bigcart.h), --rand only: (name, bank size, the
# banks the test uses, by address?, and what is the type's own):
#   cctl   the low byte of the $D5xx address it listens at
#   inv    the bank is the address's low bits inverted: the test's bank L is the image's bank total - 1 - L
#   total  the image's banks, where the test can't reach them all (SpartaDOS X 128K: $D5E0-$D5E7 has the upper 64K)
#   xegs   the banks are 8K at $8000-$9FFF, the image's last 8K stays at $A000-$BFFF
#   sic    the byte written needs bit 5 ($8000-$9FFF on)
#   xegs8f the byte written has bit 3 set (XEGS 64K banks 8-15: its software writes 8-15)
#   ffoff  the byte $FF switches the cart off (Flash MegaCart 4 MB): the test uses banks 0-254 (bigrand.asm, FFOFF);
#          the cart starts in bank 254 (every bank has the start code and the vectors)
FAMILIES = {
    8: ('Williams 64K', 8192, 8, True, {}),
    22: ('Williams 32K', 8192, 4, True, {}),
    9: ('Express 64K', 8192, 8, True, {'cctl': 0x70, 'inv': True}),
    10: ('Diamond 64K', 8192, 8, True, {'cctl': 0xD0, 'inv': True}),
    11: ('SpartaDOS X 64K', 8192, 8, True, {'cctl': 0xE0, 'inv': True}),
    43: ('SpartaDOS X 128K', 8192, 8, True, {'cctl': 0xE0, 'inv': True, 'total': 16}),
    41: ('Atarimax 128K', 8192, 16, True, {}),
    50: ('Turbosoft 64K', 8192, 8, True, {}),
    51: ('Turbosoft 128K', 8192, 16, True, {}),
    17: ('Atrax 128K', 8192, 16, False, {}),
    27: ('MegaCart 32K', 16384, 2, False, {}),
    28: ('MegaCart 64K', 16384, 4, False, {}),
    29: ('MegaCart 128K', 16384, 8, False, {}),
    54: ('SIC! 128K', 16384, 8, False, {'sic': True}),
    55: ('SIC! 256K', 16384, 16, False, {'sic': True}),
    56: ('SIC! 512K', 16384, 32, False, {'sic': True}),
    12: ('XEGS 32K', 8192, 4, False, {'xegs': True}),
    13: ('XEGS 64K', 8192, 8, False, {'xegs': True}),
    14: ('XEGS 128K', 8192, 16, False, {'xegs': True}),
    23: ('XEGS 256K', 8192, 32, False, {'xegs': True}),
    24: ('XEGS 512K', 8192, 64, False, {'xegs': True}),
    25: ('XEGS 1 MB', 8192, 128, False, {'xegs': True}),
    33: ('Switchable XEGS 32K', 8192, 4, False, {'xegs': True}),
    34: ('Switchable XEGS 64K', 8192, 8, False, {'xegs': True}),
    35: ('Switchable XEGS 128K', 8192, 16, False, {'xegs': True}),
    36: ('Switchable XEGS 256K', 8192, 32, False, {'xegs': True}),
    37: ('Switchable XEGS 512K', 8192, 64, False, {'xegs': True}),
    38: ('Switchable XEGS 1 MB', 8192, 128, False, {'xegs': True}),
    67: ('XEGS 64K (banks 8-15)', 8192, 8, False, {'xegs': True, 'xegs8f': True}),
    63: ('Flash MegaCart 4 MB', 16384, 256, False, {'ffoff': True}),
    # J(atari)Cart: any access to $D500-$D5FF, A0-A6 the bank (A7: off), as Atarimax 1 MB (new)
    104: ('J(atari)Cart 8K', 8192, 1, True, {}),
    105: ('J(atari)Cart 16K', 8192, 2, True, {}),
    106: ('J(atari)Cart 32K', 8192, 4, True, {}),
    107: ('J(atari)Cart 64K', 8192, 8, True, {}),
    108: ('J(atari)Cart 128K', 8192, 16, True, {}),
    109: ('J(atari)Cart 256K', 8192, 32, True, {}),
    110: ('J(atari)Cart 512K', 8192, 64, True, {}),
    111: ('J(atari)Cart 1 MB', 8192, 128, True, {}),
}
BIG = tuple(TYPES)
OFF_TYPES = (63, 27, 28, 29, 30, 31, 32, 64)	# --off, --antic: 16K banks, the bank and "off" from a written byte
for _t, _f in FAMILIES.items():
    TYPES[_t] = _f[:4]


def family(car_type):
    return FAMILIES[car_type][4] if car_type in FAMILIES else {}
PROGRAM_AT = 0x2000		# where the program runs
PROGRAM_IN_CART = 0xA040	# where the cartridge has it
PROGRAM_ROOM = 0xA7FA - PROGRAM_IN_CART


def pattern(bank, addr):
    return (((addr & 0xFF) ^ bank) + (addr >> 8)) & 0xFF


def assemble(car_type, tmp, source='bigtest.asm', room=PROGRAM_ROOM, defines=()):
    name, bank_size, banks, by_addr = TYPES[car_type]
    mads = os.environ.get('MADS') or shutil.which('mads')
    if not mads:
        sys.exit('MADS not found: set the MADS environment variable')
    out = os.path.join(tmp, 'bigtest%d.bin' % car_type)
    r = subprocess.run([mads, os.path.join(HERE, 'bigtest', source), '-o:' + out,
                        '-d:BYADDR=%d' % by_addr, '-d:TWOHALF=%d' % (bank_size == 16384),
                        '-d:NBANKS=%d' % banks, '-d:TT=%d' % (car_type // 10), '-d:TU=%d' % (car_type % 10),
                        '-d:XEGS=%d' % bool(family(car_type).get('xegs')), '-d:FFOFF=%d' % bool(family(car_type).get('ffoff'))] + list(defines),
                       capture_output=True, text=True)
    if r.returncode or not os.path.exists(out):
        sys.exit('MADS failed:\n' + r.stdout + r.stderr)
    prog = open(out, 'rb').read()
    assert len(prog) <= room, 'the program is %d bytes, room for %d' % (len(prog), room)
    return prog


# ---- the random-access test (bigrand.asm) ----
RAND_PROGRAM_IN_CART = 0xA050
RAND_ROUTINE_AT, RAND_ROUTINE_END = 0xA800, 0xB800	# each bank's own code
RAND_PATTERN_AT, RAND_PATTERN_END = 0xB800, 0xBF00	# what it and the program read


def routine(bank, d=0):
    """(d: 0, or -$2000 for banks at $8000-$9FFF: every address that much lower.)
    A bank's routine: straight-line 6502 code that fills $A800-$B7FF,
    worked through here as it is made (A and the carry), so that its last
    EOR leaves A = bank EOR $5A. Entered with A = 0, the carry clear and
    $F0/$F1 = $B800. Every memory operand reads the bank's own pattern."""
    seed = [(bank * 2654435761 + 12345) & 0xFFFFFFFF]

    def rnd(n):
        seed[0] = (seed[0] * 1103515245 + 12345) & 0xFFFFFFFF
        return (seed[0] >> 16) % n

    out = bytearray()
    a, c, x, y = 0, 0, 0, 0
    room = RAND_ROUTINE_END - RAND_ROUTINE_AT

    def adc(m):
        nonlocal a, c
        t = a + m + c
        a, c = t & 0xFF, t >> 8

    out += bytes([0xA2, 0x00, 0xA0, 0x00])		# LDX #0 / LDY #0
    while len(out) < room - 24:
        k = rnd(13)
        if k == 0:
            m = rnd(256); out += bytes([0x49, m]); a ^= m			# EOR #
        elif k == 1:
            m = rnd(256); out += bytes([0x69, m]); adc(m)			# ADC #
        elif k == 2:
            out += bytes([0x18]); c = 0						# CLC
        elif k == 3:
            out += bytes([0x2A]); a, c = ((a << 1) | c) & 0xFF, a >> 7		# ROL A
        elif k == 4:
            x = rnd(256); out += bytes([0xA2, x])				# LDX #
        elif k == 5:
            y = rnd(256); out += bytes([0xA0, y])				# LDY #
        elif k in (6, 7):							# EOR abs / ADC abs
            ad = RAND_PATTERN_AT + rnd(RAND_PATTERN_END - RAND_PATTERN_AT) + d
            m = pattern(bank, ad)
            if k == 6:
                out += bytes([0x4D, ad & 0xFF, ad >> 8]); a ^= m
            else:
                out += bytes([0x6D, ad & 0xFF, ad >> 8]); adc(m)
        elif k == 8:								# EOR abs,X
            ad = RAND_PATTERN_AT + rnd(RAND_PATTERN_END - RAND_PATTERN_AT - 256) + d
            out += bytes([0x5D, ad & 0xFF, ad >> 8]); a ^= pattern(bank, ad + x)
        elif k == 9:								# ADC (zp),Y
            out += bytes([0x71, 0xF0]); adc(pattern(bank, RAND_PATTERN_AT + d + y))
        elif k == 10:								# BCC or BCS over an EOR #
            m = rnd(256)
            op = 0x90 if rnd(2) else 0xB0
            out += bytes([op, 0x02, 0x49, m])
            if (op == 0x90) != (c == 0):
                a ^= m
        elif k == 11:								# JMP over a few bytes
            n = 1 + rnd(4)
            to = RAND_ROUTINE_AT + d + len(out) + 3 + n
            out += bytes([0x4C, to & 0xFF, to >> 8]) + bytes([0x02] * n)	# (a jam, if the 6502 ever lands there)
        else:
            m = rnd(256); out += bytes([0x38, 0x69, m]); c = 1; adc(m)		# SEC / ADC #
    out += bytes([0x49, a ^ bank ^ 0x5A, 0x60])					# EOR # / RTS
    assert len(out) <= room
    return bytes(out) + bytes([0x02] * (room - len(out)))


def rand_image(car_type, prog):
    name, bank_size, banks, by_addr = TYPES[car_type]
    f = family(car_type)
    xegs, total = bool(f.get('xegs')), f.get('total', banks)
    base = 0x8000 if xegs else 0xC000 - bank_size		# a bank's first address
    code = 0x8000 if xegs else 0xA000				# ... and its code's
    d = code - 0xA000
    cctl = f.get('cctl', 0)
    area = bytearray(b'\xFF' * 0x800)
    area[0:3] = bytes([0xA9, 0x00, 0x60])					# A000 LDA #bank / RTS
    bit = 0x20 if f.get('sic') else 0x08 if f.get('xegs8f') else 0	# a bit the written byte needs
    sw = bytes([0x9D, cctl, 0xD5]) if by_addr else bytes([0x09, bit, 0x8D, 0x00, 0xD5]) if bit else bytes([0x8D, 0x00, 0xD5])
    sw += bytes([0xAD, 0x01, code >> 8, 0x60])					# A004 the switch, LDA $A001 / RTS, from the new bank
    area[4:4 + len(sw)] = sw
    assert len(sw) <= 9
    area[0x0C] = 0x60								# A00C the cartridge's init (SIC, XEGS 8-15: the switch's RTS is there)
    pages = (len(prog) + 255) // 256
    start = bytes([0xA9, RAND_PROGRAM_IN_CART & 0xFF, 0x85, 0x80, 0xA9, RAND_PROGRAM_IN_CART >> 8, 0x85, 0x81,
                   0xA9, PROGRAM_AT & 0xFF, 0x85, 0x82, 0xA9, PROGRAM_AT >> 8, 0x85, 0x83,
                   0xA2, pages, 0xA0, 0x00,
                   0xB1, 0x80, 0x91, 0x82, 0xC8, 0xD0, 0xF9,			# LDA ($80),Y / STA ($82),Y / INY / BNE
                   0xE6, 0x81, 0xE6, 0x83, 0xCA, 0xD0, 0xF2,			# INC $81 / INC $83 / DEX / BNE
                   0x4C, PROGRAM_AT & 0xFF, PROGRAM_AT >> 8])
    assert 0x10 + len(start) <= 0x38
    area[0x10:0x10 + len(start)] = start
    ch = code >> 8
    if by_addr:		# A038 the hop: to bank X, its number, to bank Y, EOR its number
        hop = bytes([0x9D, cctl, 0xD5, 0xAD, 0x01, ch, 0x99, cctl, 0xD5, 0x4D, 0x01, ch, 0x60])
    elif bit:		# TXA / ORA #bit / STA $D500 / TYA / ORA #bit / TAY / LDA $A001 / STY $D500 / EOR $A001 / RTS
        hop = bytes([0x8A, 0x09, bit, 0x8D, 0x00, 0xD5, 0x98, 0x09, bit, 0xA8, 0xAD, 0x01, ch, 0x8C, 0x00, 0xD5, 0x4D, 0x01, ch, 0x60])
    else:
        hop = bytes([0x8E, 0x00, 0xD5, 0xAD, 0x01, ch, 0x8C, 0x00, 0xD5, 0x4D, 0x01, ch, 0x60])
    area[0x38:0x38 + len(hop)] = hop
    off = RAND_PROGRAM_IN_CART - 0xA000
    assert 0x38 + len(hop) <= off and off + len(prog) <= 0x800
    area[off:off + len(prog)] = prog
    top = bytearray(b'\xFF' * 0x100)
    top[0xFA:0x100] = bytes([0x10, 0xA0, 0x00, 0x04, 0x0C, 0xA0])
    body = bytearray()
    lo = bytes(range(256))
    for phys in range(total):
        # the test's number of this bank of the image (one it can't reach: a number of its own)
        bank = (total - 1 - phys if phys >= total - banks else banks + phys) if f.get('inv') else phys
        b = bytearray(bank_size)
        for page in range(base >> 8, (base + bank_size) >> 8):
            o = (page << 8) - base
            b[o:o + 256] = bytes(((v ^ bank) + page) & 0xFF for v in lo)
        o = code - base
        b[o:o + 0x800] = area
        b[o + 1] = bank
        b[RAND_ROUTINE_AT + d - base:RAND_ROUTINE_END + d - base] = routine(bank, d)
        # the vectors: at $BFFA. XEGS: only the image's last 8K is ever there (in the others the same place is
        # $9FFA, and the 0 the OS reads at $9FFC would make an 800 take the cartridge for a right-slot one)
        b[code + 0x1F00 - base:code + 0x2000 - base] = top if not xegs or phys == total - 1 else bytes([0xFF] * 0x100)
        body += b
    return body


def code_area(car_type, prog):
    """The 2K at $A000 and the page at $BF00, as bank 0 has them (the other
    banks differ in the byte at $A001, their number)."""
    by_addr = TYPES[car_type][3]
    a = bytearray(b'\xFF' * 0x800)
    a[0:3] = bytes([0xA9, 0x00, 0x60])				# A000 LDA #bank / RTS
    a[4:11] = bytes([0x9D if by_addr else 0x8D, 0x00, 0xD5,	# A004 STA $D500,X or STA $D500
                     0xAD, 0x01, 0xA0, 0x60])			# A007 LDA $A001 / RTS: fetched from the new bank
    a[0x0C] = 0x60							# A00C the cartridge's init: RTS
    pages = (len(prog) + 255) // 256
    # The cartridge is ROM, so a copy loop can't step its own addresses: one loop
    # per page instead, generated here
    code = bytearray()
    for p in range(pages):
        src = PROGRAM_IN_CART + 256 * p
        dst = PROGRAM_AT + 256 * p
        code += bytes([0xA2, 0x00, 0xBD, src & 0xFF, src >> 8, 0x9D, dst & 0xFF, dst >> 8, 0xE8, 0xD0, 0xF7])
    code += bytes([0x4C, PROGRAM_AT & 0xFF, PROGRAM_AT >> 8])		# JMP $2000
    assert 0x10 + len(code) <= 0x40, 'the start code is %d bytes' % len(code)
    a[0x10:0x10 + len(code)] = code
    a[0x40:0x40 + len(prog)] = prog
    top = bytearray(b'\xFF' * 0x100)
    top[0xFA:0x100] = bytes([0x10, 0xA0, 0x00, 0x04, 0x0C, 0xA0])	# start $A010, a cartridge, start it, init $A00C
    # The area's sum for bank 0 is kept in the area itself, at $A7FC: a word
    # W = 256h + l that is the sum of everything with it in place, so
    # rest = W - h - l = 255h. Two spare bytes before it bring rest to a
    # multiple of 255 (below 255 * 256)
    for s1 in range(256):
        a[0x7FA], a[0x7FB], a[0x7FC], a[0x7FD] = s1, s1, 0, 0
        rest = (sum(a) + sum(top)) & 0xFFFF
        if rest % 255 == 0 and rest // 255 < 256:
            a[0x7FD] = rest // 255
            break
    else:
        raise SystemExit('no sum word found for the code area')
    assert (sum(a) + sum(top)) & 0xFFFF == a[0x7FC] | a[0x7FD] << 8
    return a, top


def image(car_type, prog):
    name, bank_size, banks, by_addr = TYPES[car_type]
    area, top = code_area(car_type, prog)
    base = 0xC000 - bank_size		# the bank's first address: $A000 or $8000
    body = bytearray()
    lo = bytes(range(256))
    for bank in range(banks):
        b = bytearray(bank_size)
        for page in range(base >> 8, 0xC0):
            off = (page << 8) - base
            b[off:off + 256] = bytes(((x ^ bank) + page) & 0xFF for x in lo)
        off = 0xA000 - base
        b[off:off + 0x800] = area
        b[off + 1] = bank
        b[0xBF00 - base:0xC000 - base] = top
        body += b
    return body


def car(car_type, body):
    return b'CART' + car_type.to_bytes(4, 'big') + (sum(body) & 0xFFFFFFFF).to_bytes(4, 'big') + bytes(4) + bytes(body)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(HERE, '..', 'build', 'bigtest'))
    ap.add_argument('--types', help='default: the seven types over 128K; with --rand all')
    ap.add_argument('--spoil', help='TYPE:BANK:ADDR (hex bank and address): one bit of that byte flipped')
    ap.add_argument('--rand', action='store_true', help='the random-access test (BIGRAND<type>.CAR)')
    ap.add_argument('--start-pass', default='0', help='--rand: the first pass (hex), to repeat a seed')
    ap.add_argument('--off', action='store_true', help='the off/on test (BIGOFF<type>.CAR): 16K banks switched by a written byte')
    ap.add_argument('--antic', action='store_true', help="the ANTIC test (BIGANTIC63.CAR): the screen's rows and character set from the cartridge")
    ap.add_argument('--vbi', metavar='EXC[:OTHER[:VIA[:SCR[:HOLD[:ALT:ALTN]]]]]', help="the brief-switch test for the bus simulation (BIGVBI<type>.CAR): the bank away for EXC * 100 cycles once a frame")
    a = ap.parse_args()
    a.types = a.types or ('63,28' if a.antic or a.vbi else ','.join(str(t) for t in (OFF_TYPES if a.off else TYPES if a.rand else BIG)))
    os.makedirs(a.out, exist_ok=True)
    spoil = None
    if a.spoil:
        t, b, ad = a.spoil.split(':')
        spoil = (int(t), int(b, 16), int(ad, 16))
    with tempfile.TemporaryDirectory() as tmp:
        for t in (int(x) for x in a.types.split(',')):
            name, bank_size, banks, by_addr = TYPES[t]
            if t in FAMILIES and not (a.rand or a.off or a.antic or a.vbi):
                sys.exit('type %d: only with --rand' % t)
            if a.off or a.antic or a.vbi:	# (BIGRAND's image, with another program)
                if t not in OFF_TYPES:
                    sys.exit('type %d: --off and --antic are for %s' % (t, ', '.join(str(x) for x in OFF_TYPES)))
                ffoff = family(t).get('ffoff')
                defs = ['-d:STARTPASS=0', '-d:OFFV=%d' % (0xFF if ffoff else 0x80), '-d:HOME=%d' % (254 if ffoff else 0), '-d:OTHER=%d' % (0 if ffoff else 1)]
                if a.vbi:	# EXC, and OTHER and VIA if given (hex)
                    v = a.vbi.split(':')
                    defs = defs[:3] + ['-d:EXC=%d' % int(v[0]), '-d:OTHER=%d' % (int(v[1], 16) if len(v) > 1 and v[1] else 0 if ffoff else 1), '-d:VIA=%d' % (int(v[2], 16) if len(v) > 2 and v[2] else -1),
                                        '-d:SCR=%d' % (int(v[3], 16) if len(v) > 3 and v[3] else 254 if ffoff else 0), '-d:HOLD=%d' % (int(v[4]) if len(v) > 4 and v[4] else 0),
                                        '-d:ALT=%d' % (int(v[5], 16) if len(v) > 5 else 0), '-d:ALTN=%d' % (int(v[6]) if len(v) > 6 else 0)]
                body = rand_image(t, assemble(t, tmp, 'bigoff.asm' if a.off else 'bigvbi.asm' if a.vbi else 'bigantic.asm', 0xA800 - RAND_PROGRAM_IN_CART, defs))
                if a.antic:	# the picture, in the bank it shows: four rows of 40 at $8100, the character set at $9000
                    at = (254 if ffoff else 0) * bank_size
                    for r in range(4):
                        gap = [0x40 if r & 1 else 0x00] * 4
                        body[at + 0x100 + 40 * r:at + 0x100 + 40 * r + 40] = bytes(sum(([c] * 4 + gap for c in (0x15, 0x2A, 0x7F, 0x15, 0x2A)), []))
                    body[at + 0x1000:at + 0x1400] = bytes(b for c in range(128) for b in [{0x00: 0, 0x40: 0, 0x15: 0x55, 0x2A: 0xAA}.get(c, 0xFF)] * 8)
                stem = ('BIGOFF%d' if a.off else 'BIGVBI%d' if a.vbi else 'BIGANTIC%d') % t
            elif a.rand:
                body = rand_image(t, assemble(t, tmp, 'bigrand.asm', 0xA800 - RAND_PROGRAM_IN_CART,
                                              ['-d:STARTPASS=%d' % int(a.start_pass, 16)]))
                stem = 'BIGRAND%d' % t
            else:
                body = image(t, assemble(t, tmp))
                stem = 'BIGTEST%d' % t
            fn = stem + '.CAR'
            if spoil and spoil[0] == t:
                base = 0x8000 if family(t).get('xegs') else 0xC000 - bank_size
                body[spoil[1] * bank_size + spoil[2] - base] ^= 0x10
                fn = stem + '-SPOILT.CAR'
            path = os.path.join(a.out, fn)
            open(path, 'wb').write(car(t, body))
            print('%s: CAR type %d, %s, %d banks of %dK, %d bytes' % (path, t, name, banks, bank_size // 1024, len(body) + 16))


if __name__ == '__main__':
    main()
