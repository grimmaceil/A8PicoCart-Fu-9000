#!/usr/bin/env python3
"""The GHDL video test's inputs (run_vplayer.py calls it; by hand:
python mkvid.py OUTDIR):

OUTDIR/vplayer.car  an 8K .car (type 1) for the 400/800 core: one picture at
    $A000-$BE0F (vid_fill_screen's layout: lines 0-101 at $A000, 102-191 at
    $B000, 40 bytes each) and the window's bytes of the REAL player,
    vplayer.h's vplayer_bin, at $BE10 (the display list, `start` and its
    loader, the header), one for both standards (one display list: the cart
    patches nothing). Two header bytes differ from the cart's: $BFFD gets
    bit 7 and $BFFE-F point at the player's `start`, so the 400/800 OS (rev
    B) enters it 65 cycles after the reset (a diagnostic cartridge;
    tests/ghdl/README.md says why), not after its ~0.2 s boot.
OUTDIR/cart.txt  tb_vplayer's $D5xx bytes, 8 a row: the player's RAM image
    (vplayer.h's vplayer_img: pages 0 and 1, what VID_IMG serves), then a
    field's records for an NTSC ANTIC (263) and for a PAL one (313: VID_START's
    bit 0 picks), built as video.c's vid_build_field does (VID_FIRST,
    VID_STRIDE, VID_MARK and the PRIORs from video.h) from a made-up field:
    APAC (PRIOR $41 luminance, $C1 hue on the picture's odd lines), not
    swapped, not the fade's (the marker on every record), silent (level 0:
    AUDC $10). COLBK is the record's number mod 256 on every line, not a
    colour: check_video.py reads which record a write belongs to from it.
Standard library only.
"""
import re
import struct
import sys
from pathlib import Path

FW = Path(__file__).resolve().parents[2] / 'source' / 'Pico VSCode Project' / 'a8_pico_cart'
LINES = (262, 312)                               # a field's lines: an NTSC ANTIC's, a PAL one's (records: one more)


def vplayer():
    """vplayer.h: its labels, the window's bytes ($BE10-$BFFF) and the RAM image (2 pages)."""
    h = (FW / 'vplayer.h').read_text()
    lab = {m[0]: int(m[1], 0) for m in re.findall(r'#define (VP_\w+)\s+(0x[0-9A-Fa-f]+|\d+)', h)}
    win, img = (bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', m))
                for m in re.findall(r'vplayer_(?:bin|img)\[\w+\] = \{(.*?)\};', h, re.S))
    assert len(win) == lab['VP_LEN'] == 0xC000 - lab['VP_BASE'] and len(img) == 512, (len(win), len(img))
    return lab, win, img


def car():
    lab, win, _ = vplayer()
    img = bytearray(0x2000)
    for j in range(192):                         # the picture: line j's bytes differ from every other's
        at = j * 40 if j < 102 else 0x1000 + (j - 102) * 40
        img[at:at + 40] = bytes((j * 7 + i * 3 + 1) & 0xFF for i in range(40))
    img[lab['VP_BASE'] - 0xA000:] = win
    img[0x1FFD] |= 0x80                          # the diagnostic cartridge's entry: ($BFFE)
    img[0x1FFE:0x2000] = struct.pack('<H', lab['VP_START'])
    return b'CART' + struct.pack('>III', 1, sum(img) & 0xFFFFFFFF, 0) + bytes(img)


def cart():
    v = {m[0]: int(m[1], 0) for m in re.findall(r'#define (VID_\w+)\s+(0x[0-9A-Fa-f]+|\d+)', (FW / 'video.h').read_text())}
    S, first = v['VID_STRIDE'], v['VID_FIRST']
    out = bytearray(vplayer()[2])
    for n in LINES:                              # vid_build_field(f, n, colbk, audio, apac 1, swap 0, end 0)
        r = bytearray((n + 1) * S)
        for k in range(n):
            j = k - first
            r[k * S:k * S + 3] = (v['VID_PRIOR_HUE'] if 0 <= j < 192 and j & 1 else v['VID_PRIOR_LUM'], k & 0xFF, 0x10)
            r[k * S + 7] = v['VID_MARK']
            r[k * S + S + 3:k * S + S + 6] = b'\x10\x10\x10'   # line k's AUDC2-4: the next record's
        r[n * S + 7] = v['VID_MARK']             # record n: the last line's AUDC2-4 and the marker
        out += r
    return '\n'.join(' '.join(map(str, out[i:i + 8])) for i in range(0, len(out), 8)) + '\n'


def make(out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    (out / 'vplayer.car').write_bytes(car())
    (out / 'cart.txt').write_text(cart())


if __name__ == '__main__':
    make(sys.argv[1])
