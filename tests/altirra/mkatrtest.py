#!/usr/bin/env python3
"""Builds the 400/800 ATR mode test disks around atrtest.asm.

  python mkatrtest.py <mads.exe> <outdir>

Writes atrtest-sd.atr (720 x 128), atrtest-ed.atr (1040 x 128) and
atrtest-dd.atr (720 x 256, sectors 1-3 of 128 bytes). Sectors after the boot
program hold a pattern atrtest.asm checks: byte i of sector s is
(s_lo + $55 * s_hi + 7i) & $FF.

Also atrdata-dd.atr, a disk for D2: with no program: 720 x 256, every sector
that pattern plus DATA_SEED. variant() makes a copy of a test disk with other
settings: D2: being the cartridge's (its sector size and pattern seed), a
disk number for the harness to tell disks apart, printing through P:, the
swap key check, the auto-flip check (with a DOS 2 directory in sectors
360-368, or with empty sectors among 500-503, if asked for).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

FORMATS = {
    'sd': (720, 128),
    'ed': (1040, 128),
    'dd': (720, 256),
}


DATA_SEED = 0x3C	# the data disk's pattern
BASE = 0x0700	# where the boot program loads

# what the test disk prints with prn=1 (prn_1 to prn_3 in atrtest.asm), as the
# cartridge's printer must keep it: an EOL becomes CR LF, TAB a tab, inverse
# characters normal ones, a control character '.'; the second line takes two
# of the printer's 40-character records
PRINTED = (b'A8PICOCART P: TEST\r\n'
           b'0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz\r\n'
           b'TAB\tINV.END\r\n')


def pattern(sec, size, seed=0):
    start = (sec + 0x55 * (sec >> 8) + seed) & 0xFF
    return bytes((start + 7 * i) & 0xFF for i in range(size))


def atr_header(nbytes, size):
    paras = nbytes // 16
    return bytes([0x96, 0x02, paras & 0xFF, (paras >> 8) & 0xFF, size & 0xFF, size >> 8,
                  (paras >> 16) & 0xFF]) + bytes(9)


def data_disk(path, count=720, size=256, seed=DATA_SEED):
    """A disk of pattern sectors only (for D2:)."""
    data = b''.join(pattern(sec, sec_size(sec, size), seed) for sec in range(1, count + 1))
    open(path, 'wb').write(atr_header(len(data), size) + data)
    return path


def dos2_directory(data, files, disk_id):
    """A DOS 2 VTOC and directory with `files` entries (0-64) in sectors
    360-368 of a single density image (data: the ATR file's bytes), and the
    disk's number in byte 127 of each directory sector (atrtest.asm finds the
    disk by it; in a full sector that's the last character of a file's name).
    A file search on it ends at sector 361 + files // 8 (368 at most)."""
    at = lambda sec: 16 + (sec - 1) * 128
    data[at(360):at(369)] = bytes(9 * 128)
    data[at(360):at(360) + 5] = bytes([2, 707 & 0xFF, 707 >> 8, 600 & 0xFF, 600 >> 8])
    for n in range(files):
        e = at(361) + 16 * n
        data[e:e + 16] = bytes([0x42, 5, 0, 4 + 5 * n, 0]) + b'FILE%02d  DAT' % n
    for sec in range(361, 369):
        data[at(sec) + 127] = disk_id


EMPTY_SECTORS = range(500, 504)	# atrtest.asm's empty sector check (flip_on = 3)


def empty_sectors(data, with_data, disk_id, at=None):
    """Sectors 500-503 of an image (data: the ATR file's bytes) for the
    empty sector check: all zeros, but for those in with_data, which get the
    disk's number in byte `at` (None: the sector's last byte)."""
    size = data[4] | data[5] << 8
    for sec in EMPTY_SECTORS:
        off = 16 + 384 + (sec - 4) * size
        data[off:off + size] = bytes(size)
        if sec in with_data:
            data[off + (size - 1 if at is None else at)] = disk_id


def variant(src, dst, labels, d2_size=0, d2_seed=0, disk_id=0, prn=0, swap=0, flip=0, dos_files=None,
            empty=None, empty_at=None):
    """A copy of test disk src with these settings (atrtest.asm: d2_size,
    d2_seed, disk_id, prn_on, swap_on, flip_on; all in the first boot
    sector). dos_files: give the disk (single density) a DOS 2 directory with
    that many files. empty: make sectors 500-503 empty but for these, which
    get disk_id in byte empty_at (empty_sectors)."""
    data = bytearray(open(src, 'rb').read())
    for label, value, n in (('D2_SIZE', d2_size, 2), ('D2_SEED', d2_seed, 1), ('DISK_ID', disk_id, 1),
                            ('PRN_ON', prn, 1), ('SWAP_ON', swap, 1), ('FLIP_ON', flip, 1)):
        off = labels[label] - BASE
        assert off + n <= 128, label
        data[16 + off:16 + off + n] = value.to_bytes(n, 'little')
    if dos_files is not None:
        dos2_directory(data, dos_files, disk_id)
    if empty is not None:
        empty_sectors(data, empty, disk_id, empty_at)
    open(dst, 'wb').write(data)
    return dst


def sec_size(sec, size):
    return 128 if sec <= 3 else size


def assemble(mads, outdir):
    obj = os.path.join(outdir, 'atrtest.obj')
    lab = os.path.join(outdir, 'atrtest.lab')
    subprocess.run([mads, os.path.join(HERE, 'atrtest.asm'), '-o:' + obj, '-t:' + lab],
                   check=True, stdout=subprocess.DEVNULL)
    labels = {}
    for line in open(lab):
        parts = line.split()
        if len(parts) == 3 and parts[0] == '00':
            labels[parts[2]] = int(parts[1], 16)
    return bytearray(open(obj, 'rb').read()), labels


def build(mads, outdir):
    os.makedirs(outdir, exist_ok=True)
    prog, labels = assemble(mads, outdir)
    base = BASE
    nboot = prog[1]
    assert nboot * 128 >= len(prog), (nboot, len(prog))
    out = {}
    for name, (count, size) in FORMATS.items():
        p = bytearray(prog)

        def poke(label, value):
            off = labels[label] - base
            p[off] = value & 0xFF
            p[off + 1] = value >> 8

        poke('MAX_SECTOR', count)
        poke('WRITE_SECTOR', count - 20)
        poke('SECTOR_SIZE', size)
        p += bytes(nboot * 128 - len(p))
        data = bytearray()
        for sec in range(1, count + 1):
            n = sec_size(sec, size)
            if sec <= nboot:
                chunk = p[(sec - 1) * 128:sec * 128]
                data += chunk + bytes(n - 128)	# the OS boot reads 128 bytes of each
            else:
                data += pattern(sec, n)
        path = os.path.join(outdir, 'atrtest-%s.atr' % name)
        open(path, 'wb').write(atr_header(len(data), size) + data)
        out[name] = path
    out['data'] = data_disk(os.path.join(outdir, 'atrdata-dd.atr'))
    return out, labels


if __name__ == '__main__':
    paths, labels = build(sys.argv[1], sys.argv[2])
    for k, v in paths.items():
        print(k, v)
    print('FINISHED = $%04X' % labels['FINISHED'])
