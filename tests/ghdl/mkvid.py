#!/usr/bin/env python3
"""The GHDL video test's inputs (run_vplayer.py calls it; by hand:
python mkvid.py OUTDIR):

OUTDIR/vplayer.car  an 8K .car (type 1) for the 400/800 core: one picture at
    $A000-$BE0F (vid_fill_screen's layout: lines 0-101 at $A000, 102-191 at
    $B000, 40 bytes each) and the REAL player, vplayer.h's bytes, at $BE10,
    one for both standards (one display list: the cart patches nothing).
    Two header bytes differ from the cart's: $BFFD gets bit 7 and $BFFE-F
    point at the player's `start`, so the 400/800 OS (rev B) enters it 65
    cycles after the reset (a diagnostic cartridge; tests/ghdl/README.md says
    why), not after its ~0.2 s boot.
OUTDIR/blocks.txt  tb_vplayer's blocks: 40 bytes a line, a line a row, 262
    NTSC rows then 312 PAL (VID_START's bit 0, a PAL ANTIC, picks), built as
    video.c's vid_block/vid_build_field do (its block_tpl is read from
    video.c, the picture's first line, VID_FIRST, from video.h: 32 on both)
    from a made-up field: PRIOR $41 (luminance) or $C1 (hue) alternating on
    the picture's 192 lines, silent AUDCs, the jumps vplayer.h's. COLBK is
    the row's number mod 256, not a colour: check_video.py reads which block
    a write belongs to from it.
Standard library only.
"""
import re
import struct
import sys
from pathlib import Path

FW = Path(__file__).resolve().parents[2] / 'source' / 'Pico VSCode Project' / 'a8_pico_cart'
LINES = (262, 312)                               # a field's blocks: an NTSC ANTIC's lines, a PAL one's
# video.c's B_PRIOR, B_COLBK, B_AUDC1-4, B_JMP: the template's bytes to patch
B_PRIOR, B_COLBK, B_AUDC, B_JMP = 0x01, 0x03, (0x05, 0x13, 0x18, 0x1D), 0x22


def vplayer():
    h = (FW / 'vplayer.h').read_text()
    lab = {m[0]: int(m[1], 0) for m in re.findall(r'#define (VP_\w+)\s+(0x[0-9A-Fa-f]+|\d+)', h)}
    body = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', h[h.index('vplayer_bin'):]))
    assert len(body) == lab['VP_LEN'] == 0x2000 - (lab['VP_BASE'] - 0xA000), len(body)
    return lab, body


def car():
    lab, body = vplayer()
    img = bytearray(0x2000)
    for j in range(192):                         # the picture: line j's bytes differ from every other's
        at = j * 40 if j < 102 else 0x1000 + (j - 102) * 40
        img[at:at + 40] = bytes((j * 7 + i * 3 + 1) & 0xFF for i in range(40))
    img[lab['VP_BASE'] - 0xA000:] = body
    img[0x1FFD] |= 0x80                          # the diagnostic cartridge's entry: ($BFFE)
    img[0x1FFE:0x2000] = struct.pack('<H', lab['VP_START'])
    return b'CART' + struct.pack('>III', 1, sum(img) & 0xFFFFFFFF, 0) + bytes(img)


def blocks():
    lab, _ = vplayer()
    c = (FW / 'video.c').read_text()
    first = int(re.search(r'#define VID_FIRST\s+(\d+)', (FW / 'video.h').read_text())[1])
    tpl = bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})', re.search(r'block_tpl\[VID_STRIDE\] = \{(.*?)\};', c, re.S)[1])).ljust(40, b'\0')
    out = []
    for lines in LINES:
        for k in range(lines):
            j = k - first
            b = bytearray(tpl)
            b[B_PRIOR] = 0xC1 if 0 <= j < 192 and j & 1 else 0x41
            b[B_COLBK] = k & 0xFF
            for a in B_AUDC:
                b[a] = 0x10                      # volume only, level 0
            jmp = lab['VP_FRAME_END'] if k == lines - 1 else lab['VP_FRAME_TOP'] if k == 0 else lab['VP_CLOCK_STUB']
            b[B_JMP:B_JMP + 2] = struct.pack('<H', jmp)
            out.append(' '.join(map(str, b)))
    return '\n'.join(out) + '\n'


def make(out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    (out / 'vplayer.car').write_bytes(car())
    (out / 'blocks.txt').write_text(blocks())


if __name__ == '__main__':
    make(sys.argv[1])
