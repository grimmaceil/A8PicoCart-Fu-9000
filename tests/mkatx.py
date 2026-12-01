#!/usr/bin/env python3
"""Makes the made-up ATX (VAPI) image the tests use: a single density disk
of 40 tracks whose tracks 5 to 7 hold what copy protection does, everything
else plain. No program of anyone's is in it.

  python tests/mkatx.py OUT.atx [--boot BOOT.bin] [--plain OUT.atr]

Every sector's byte i is pat(sector, i) = (sector * 7 + i * 13) & $FF,
except where said below; --boot puts a boot program in sectors 1.. (128
bytes each, as the OS loads them). --plain writes the same disk as an ATR:
what a copy without the protection would be (each sector once and good; a
sector with no data as zeros).

A track's 18 sector headers are 1440 units apart from 200 (one turn is
26042 units of 8 us), in the 810's order 1 3 5 ... 17 2 4 ... 18.

  track 5 (sectors 91-108)
    93  (number 3)  isn't there: its place has a second sector 94
    94  (number 4)  twice, half a turn apart: at 1640 its byte 0 is $A1, at
                    14600 it is $B2 (the rest as pat)
    98  (number 8)  CRC error (status $08); its data is there
  track 6 (sectors 109-126)
    111 (number 3)  isn't in the list
    113 (number 5)  in the list with "record not found" (status $10), no data
  track 7 (sectors 127-144)
    128 (number 2)  weak from byte 64 on (a chunk $10)
    132 (number 6)  a long sector: status $06 (lost data, DRQ), a chunk $11
    135 (number 9)  a deleted data mark (status $20)
"""
import struct
import sys

SPT, TRACKS, SECSIZE, REV = 18, 40, 128, 26042
ORDER = [1, 3, 5, 7, 9, 11, 13, 15, 17, 2, 4, 6, 8, 10, 12, 14, 16, 18]
FIRST_POS, SPACING = 200, 1440
POS_A, POS_B = FIRST_POS + 1 * SPACING, FIRST_POS + 10 * SPACING	# track 5's two sectors 94
WEAK_FROM = 64


def pat(sector, i):
    return (sector * 7 + i * 13) & 0xFF


def plain_sector(sector, boot=b''):
    at = (sector - 1) * SECSIZE
    if at < len(boot):
        return boot[at:at + SECSIZE].ljust(SECSIZE, b'\0')
    return bytes(pat(sector, i) for i in range(SECSIZE))


def track_sectors(track, boot=b''):
    """[(number, status, position, data or None, weak offset or None, long)]"""
    out = []
    for slot, number in enumerate(ORDER):
        sector = track * SPT + number
        data = plain_sector(sector, boot)
        status, weak, long_ = 0, None, False
        if track == 5:
            if number == 3:		# a second sector 4 in its place
                number, data = 4, b'\xA1' + plain_sector(94)[1:]
            elif number == 4:
                data = b'\xB2' + data[1:]
            elif number == 8:
                status = 0x08
        elif track == 6:
            if number == 3:
                continue
            if number == 5:
                status, data = 0x10, None
        elif track == 7:
            if number == 2:
                weak = WEAK_FROM
            elif number == 6:
                status, long_ = 0x06, True
            elif number == 9:
                status = 0x20
        out.append((number, status, FIRST_POS + slot * SPACING, data, weak, long_))
    return out


def track_record(track, boot=b''):
    secs = track_sectors(track, boot)
    head = 32
    list_len = 8 + 8 * len(secs)
    data_at = head + list_len + 8		# after the sector list and the data chunk's header
    entries, blob = b'', b''
    extra = b''
    for index, (number, status, pos, data, weak, long_) in enumerate(secs):
        start = 0
        if data is not None:
            start = data_at + len(blob)
            blob += data
        entries += struct.pack('<BBHI', number, status | (0x40 if weak is not None or long_ else 0), pos, start)
        if weak is not None:
            extra += struct.pack('<IBBH', 8, 0x10, index, weak)
        if long_:
            extra += struct.pack('<IBBH', 8, 0x11, index, 1)
    chunks = struct.pack('<IBBH', list_len, 0x01, 0, 0) + entries
    chunks += struct.pack('<IBBH', 8 + len(blob), 0x00, 0, 0) + blob
    chunks += extra + struct.pack('<IBBH', 0, 0, 0, 0)
    size = head + len(chunks)
    rec = struct.pack('<IHHBBHHHII8x', size, 0, 0, track, 0, len(secs), 0, 0, 0, head)
    assert len(rec) == head
    return rec + chunks


def image(boot=b''):
    body = b''.join(track_record(t, boot) for t in range(TRACKS))
    header = b'AT8X' + struct.pack('<HHHHIHBBIHHII12x', 1, 1, 0x5450, 0, 0, 0, 0, 0, 0, 0, 0, 48, 48 + len(body))
    assert len(header) == 48
    return header + body


def plain_atr(boot=b''):
    """The same disk without its protection, as an ATR."""
    data = bytearray()
    for sector in range(1, TRACKS * SPT + 1):
        track, number = divmod(sector - 1, SPT)
        s = plain_sector(sector, boot)
        if (track, number + 1) in ((5, 3), (6, 3), (6, 5)):
            s = bytes(SECSIZE)
        data += s
    paras = len(data) // 16
    return bytes([0x96, 0x02, paras & 0xFF, paras >> 8 & 0xFF, SECSIZE, 0, paras >> 16, 0]) + bytes(8) + bytes(data)


if __name__ == '__main__':
    args = sys.argv[1:]
    boot = b''
    if '--boot' in args:
        i = args.index('--boot')
        boot = open(args[i + 1], 'rb').read()
        del args[i:i + 2]
    plain = None
    if '--plain' in args:
        i = args.index('--plain')
        plain = args[i + 1]
        del args[i:i + 2]
    open(args[0], 'wb').write(image(boot))
    if plain:
        open(plain, 'wb').write(plain_atr(boot))
