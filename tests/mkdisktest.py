#!/usr/bin/env python3
"""Builds the quick test disks for the drive list: a set of small bootable
ATRs (18 sectors, 2.3K each; no DOS) that show which disk D1: has and which
D2:, D3: and D4: have, and read again at any key, so that SELECT held at a
key shows the cart putting the list's next disk in D1: (disktest.asm has the
program and what its screen says).

  python tests/mkdisktest.py OUTDIR [--count N] [--prefix NAME]

writes NAME-01.ATR ... NAME-NN.ATR (N = 2-10, default 10; NAME default
"DTnn", nn = N: DT10-01.ATR, ...). The disks of a set differ only in the
number in their marker sector, and each says how many the set has.
--lab FILE also writes MADS's labels (the Altirra test wants WAITKEY).

MADS: $MADS, else mads on PATH. The images aren't for git: generate them.
"""
import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MADS = os.environ.get('MADS', 'mads')
SECTORS, MARKER, FILLER = 18, 16, 17	# as disktest.asm has them
LOAD = 0x0700


def assemble(lab=None):
    """disktest.asm's code (from $0700), and its labels if lab is given."""
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, 'disktest.bin')
        labf = lab or os.path.join(tmp, 'disktest.lab')
        r = subprocess.run([MADS, os.path.join(HERE, 'disktest.asm'), '-o:' + out, '-t:' + labf],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit('MADS: ' + r.stdout[-1500:] + r.stderr[-500:])
        return open(out, 'rb').read()


def image(code, number, count):
    """Disk `number` of a set of `count`: the ATR's bytes."""
    boot = (len(code) + 127) // 128
    assert code[1] == boot and code[2] | code[3] << 8 == LOAD, 'disktest.asm: the boot header'
    assert boot < MARKER, 'the program has grown into the marker sector: move MARKER and FILLER'
    data = bytearray(SECTORS * 128)
    data[:len(code)] = code
    text = b'A8DT' + bytes([number, count]) + (' A8PicoCart drive list test disk %d of %d ' % (number, count)).encode('ascii')
    data[(MARKER - 1) * 128:MARKER * 128] = (text * 4)[:128]
    for n in (0, 1):	# the two filler sectors: the same on every disk, and not empty
        data[(FILLER - 1 + n) * 128:(FILLER + n) * 128] = bytes([0x55 if n == 0 else 0xAA]) * 128
    paragraphs = len(data) // 16
    header = bytes([0x96, 0x02, paragraphs & 0xFF, paragraphs >> 8, 128, 0]) + bytes(10)
    return header + bytes(data)


def write_set(outdir, count=10, prefix=None, lab=None):
    """Writes the set and returns its paths, disk 1 first."""
    assert 2 <= count <= 10, 'a set has 2 to 10 disks'
    prefix = prefix or 'DT%02d' % count
    assert len(prefix) <= 5, 'the prefix: 5 characters at most (8.3 names)'
    os.makedirs(outdir, exist_ok=True)
    code = assemble(lab)
    paths = []
    for n in range(1, count + 1):
        paths.append(os.path.join(outdir, '%s-%02d.ATR' % (prefix, n)))
        open(paths[-1], 'wb').write(image(code, n, count))
    return paths


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('outdir')
    ap.add_argument('--count', type=int, default=10)
    ap.add_argument('--prefix')
    ap.add_argument('--lab')
    a = ap.parse_args()
    for p in write_set(a.outdir, a.count, a.prefix, a.lab):
        print(p, os.path.getsize(p), 'bytes')
