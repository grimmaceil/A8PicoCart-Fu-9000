#!/usr/bin/env python3
"""Makes the made-up CAS (cassette) image the tests use. No program of
anyone's is in it.

  python tests/mkcas.py OUT.cas [--boot BOOT.bin]

The tape, in the order a recorder plays it ('FUJI', a 'baud' chunk of 600,
then 'data' chunks, each a record as it is on the tape: $55 $55, a control
byte, 128 bytes, the checksum):

  the boot file    --boot's program (tests/altirra/castest.asm: its first
                   six bytes are the boot header) in full records ($FC),
                   as the OS's cassette boot loads it, then the
                   end-of-file record ($FE): the boot reads on to it
  T1               a full record of pattern 1
  T2               a full record of pattern 2 with a wrong checksum
  T3               a record of a program's own: 40 bytes, 7 + 3i, and the
                   checksum (41 bytes in all)
  the C: file      what CIO reads from "C:": two full records (patterns 3
                   and 4), a part record ($FA) with 50 bytes of pattern 5,
                   the end-of-file record ($FE)
  T4               a full record of pattern 6 (read after RESET)

Pattern n's byte i is (37n + 5i) & $FF.
"""
import struct
import sys

FILE_BYTES = 128 + 128 + 50		# what the C: file holds
OWN_BYTES = 40


def checksum(data):
    s = 0
    for b in data:
        s += b
        s = (s & 0xFF) + (s >> 8)
    return s


def pattern(n, count=128):
    return bytes((37 * n + 5 * i) & 0xFF for i in range(count))


def chunk(kind, aux, data=b''):
    return kind + struct.pack('<HH', len(data), aux) + data


def record(control, data, gap=250, spoil=False):
    assert len(data) == 128
    r = bytes([0x55, 0x55, control]) + data
    return chunk(b'data', gap, r + bytes([checksum(r) ^ (1 if spoil else 0)]))


def boot_tape(boot):
    """A tape with just a boot file: the program in full records, then the
    end-of-file record."""
    out = chunk(b'FUJI', 0, b'A8PicoCart test tape') + chunk(b'baud', 600)
    boot = boot + bytes(-len(boot) % 128)
    for i in range(0, len(boot), 128):
        out += record(0xFC, boot[i:i + 128], gap=20000 if i == 0 else 250)
    return out + record(0xFE, bytes(128))


def image(boot=b''):
    out = chunk(b'FUJI', 0, b'A8PicoCart test tape') + chunk(b'baud', 600)
    boot = boot + bytes(-len(boot) % 128)
    for i in range(0, len(boot), 128):
        out += record(0xFC, boot[i:i + 128], gap=20000 if i == 0 else 250)
    out += record(0xFE, bytes(128))
    out += record(0xFC, pattern(1), gap=3000)
    out += record(0xFC, pattern(2), spoil=True)
    own = bytes((7 + 3 * i) & 0xFF for i in range(OWN_BYTES))
    out += chunk(b'data', 250, own + bytes([checksum(own)]))
    out += record(0xFC, pattern(3), gap=20000)
    out += record(0xFC, pattern(4))
    out += record(0xFA, pattern(5, 50) + bytes(77) + bytes([50]))
    out += record(0xFE, bytes(128))
    out += record(0xFC, pattern(6), gap=3000)
    return out


if __name__ == '__main__':
    args = sys.argv[1:]
    boot = b''
    if '--boot' in args:
        i = args.index('--boot')
        boot = open(args[i + 1], 'rb').read()
        del args[i:i + 2]
    open(args[0], 'wb').write(image(boot))
