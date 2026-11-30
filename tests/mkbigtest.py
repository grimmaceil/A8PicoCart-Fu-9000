#!/usr/bin/env python3
"""
Makes the bank-walking test cartridges for carts over 128K: one CAR per
type the firmware serves (bigcart.h), each with every bank filled with a
pattern of its own and a small program (tests/bigtest/bigtest.asm) that
runs from RAM, walks all the banks for ever and counts what it finds wrong.

    python tests/mkbigtest.py [--out DIR] [--types 42,75,...] [--spoil TYPE:BANK:ADDR]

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
PROGRAM_AT = 0x2000		# where the program runs
PROGRAM_IN_CART = 0xA040	# where the cartridge has it
PROGRAM_ROOM = 0xA7FA - PROGRAM_IN_CART


def pattern(bank, addr):
    return (((addr & 0xFF) ^ bank) + (addr >> 8)) & 0xFF


def assemble(car_type, tmp):
    name, bank_size, banks, by_addr = TYPES[car_type]
    mads = os.environ.get('MADS') or shutil.which('mads')
    if not mads:
        sys.exit('MADS not found: set the MADS environment variable')
    out = os.path.join(tmp, 'bigtest%d.bin' % car_type)
    r = subprocess.run([mads, os.path.join(HERE, 'bigtest', 'bigtest.asm'), '-o:' + out,
                        '-d:BYADDR=%d' % by_addr, '-d:TWOHALF=%d' % (bank_size == 16384),
                        '-d:NBANKS=%d' % banks, '-d:TT=%d' % (car_type // 10), '-d:TU=%d' % (car_type % 10)],
                       capture_output=True, text=True)
    if r.returncode or not os.path.exists(out):
        sys.exit('MADS failed:\n' + r.stdout + r.stderr)
    prog = open(out, 'rb').read()
    assert len(prog) <= PROGRAM_ROOM, 'the program is %d bytes, room for %d' % (len(prog), PROGRAM_ROOM)
    return prog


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
    ap.add_argument('--types', default=','.join(str(t) for t in TYPES))
    ap.add_argument('--spoil', help='TYPE:BANK:ADDR (hex bank and address): one bit of that byte flipped')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    spoil = None
    if a.spoil:
        t, b, ad = a.spoil.split(':')
        spoil = (int(t), int(b, 16), int(ad, 16))
    with tempfile.TemporaryDirectory() as tmp:
        for t in (int(x) for x in a.types.split(',')):
            name, bank_size, banks, by_addr = TYPES[t]
            body = image(t, assemble(t, tmp))
            fn = 'BIGTEST%d.CAR' % t
            if spoil and spoil[0] == t:
                base = 0xC000 - bank_size
                body[spoil[1] * bank_size + spoil[2] - base] ^= 0x10
                fn = 'BIGTEST%d-SPOILT.CAR' % t
            path = os.path.join(a.out, fn)
            open(path, 'wb').write(car(t, body))
            print('%s: CAR type %d, %s, %d banks of %dK' % (path, t, name, banks, bank_size // 1024))


if __name__ == '__main__':
    main()
