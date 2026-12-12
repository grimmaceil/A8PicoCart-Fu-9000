#!/usr/bin/env python3
"""A cartridge's start from the menu on an 800 with OS rev. B: what ANTIC is left
with (docs/cart-survey.md, v0.2.20).

The OS's cold start turns ANTIC's display list DMA off (DMACTL = 0), and ANTIC
then repeats the instruction it had last (Altirra Hardware Reference Manual,
"Suspended display list DMA"). The menu starts a cartridge straight after a
vertical blank, so that instruction was its display list's last, the JVB; bit 6
is cleared across the blank: a jump. A program that turns the DMA on again in
the first cycles of a scan line (after the instruction's slot, cycle 1, and
before the address's, 6 and 7) gets that jump run with the first two bytes of
its own display list as the address: its display never shows. TheCart's test
images write DMACTL at cycle 3 of a scan line on a machine with RAM to $9FFF
(bank 3 under an 8K cartridge), at cycle 101 with RAM to $7FFF.

Altirra 4.40 doesn't show the lost display. What it shows, to the cycle, is
the 6502's side, and that is checked here, with the real menu ROM and the
tests' model of the cartridge (a8pc400.atdevice.in), bank 3 under the
cartridge or not:
- the menu turns the display list DMA off itself before the start, in scan
  lines 8 to 23 (its list's first blank lines, $70: no jump, no address, no
  DLI): the instruction ANTIC then repeats. Before v0.2.20 only the OS did,
  at scan line 6, after the JVB: this check fails there;
- the cartridge then starts, and its display list runs.
Reported: where the cartridge's own write to DMACTL comes (scan line, cycle).

    python tests/altirra/launchdl.py --rom build/rom/A8PicoCart.rom [--os OSB.rom] [--car IMAGE.car] [--out DIR]

--car: an 8K-window image's first 8K instead of this file's own small
cartridge (TheCart's test images: never committed). ALTIRRA = Altirra64.exe.
"""
import argparse
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_altirra  # noqa: E402


def own_cart():
    """8K: its init never returns (as TheCart's): a page copied to $0600, and from there its own display list,
    DMACTL, and the background from VCOUNT for ever."""
    c = bytearray(8192)
    c[0:6] = bytes([0xFF, 0xFF, 0, 0, 0, 0])
    c[6:0x17] = bytes([0xA0, 0x00, 0x8C, 0x0E, 0xD4,			# LDY #0 / STY NMIEN
                       0xB9, 0x40, 0xA0, 0x99, 0x00, 0x06, 0xC8, 0xD0, 0xF7,	# LDA $A040,Y / STA $0600,Y / INY / BNE
                       0x4C, 0x00, 0x06])					# JMP $0600
    prog = bytes([0xA9, 0x30, 0x8D, 0x02, 0xD4, 0xA9, 0x06, 0x8D, 0x03, 0xD4,	# DLIST = $0630
                  0xA9, 0x22, 0x8D, 0x00, 0xD4,					# DMACTL = $22
                  0xA9, 0xE0, 0x8D, 0x09, 0xD4, 0xA9, 0x0E, 0x8D, 0x17, 0xD0,	# CHBASE, COLPF1
                  0xAD, 0x0B, 0xD4, 0x8D, 0x1A, 0xD0, 0x4C, 0x19, 0x06])	# LDA VCOUNT / STA COLBK / JMP
    c[0x40:0x40 + len(prog)] = prog
    c[0x70:0x79] = bytes([0x70, 0x70, 0x70, 0x42, 0x40, 0x06, 0x41, 0x30, 0x06])	# at $0630
    c[0x80:0x88] = bytes(run_altirra.screen_codes('LAUNCHDL'))			# at $0640
    c[0x1FFE:0x2000] = bytes([0x06, 0xA0])
    return bytes(c)


def one(rom, osrom, cart, b3, d):
    os.makedirs(d, exist_ok=True)
    big = os.path.join(d, 'cart4.rom')
    open(big, 'wb').write(cart * 4)		# (the model's cartridge of four 8K banks: this one in each)
    # the model: bank 3's RAM also under this cartridge (or under none), and the firmware's line before a start
    # ($D5A0: the menu then waits 60 frames and starts straight after a vertical blank)
    carts, md = run_altirra.BANK3_CARTS, run_altirra.make_device
    def make_device(path, *a, **k):
        md(path, *a, **k)
        t = open(path).read()
        assert '(sel == 1 && 1)' in t and 'sel = 3;\n\t\t\td5.write_byte(1, 1);' in t, 'the model changed'
        t = t.replace('(sel == 1 && 1)', '(sel == 1 || sel == 3)' if b3 else '0')
        t = t.replace('sel = 3;\n\t\t\td5.write_byte(1, 1);', 'sel = 3;\n\t\t\td5.write_byte(1, 1);\n\t\t\td5.write_byte($A0, $43);')
        open(path, 'w').write(t)
    run_altirra.BANK3_CARTS, run_altirra.make_device = True, make_device
    lab = {}
    for line in open(os.path.splitext(rom)[0] + '.lab'):
        p = line.split()
        if len(p) == 3 and re.fullmatch(r'[0-9A-Fa-f]{4}', p[1]):
            lab[p[2]] = int(p[1], 16)
    flag = os.path.join(d, 'done.flag')
    cmds = ['bx -n "pc=$%04X and db($06FE)=0" "f 2fc L1 0c; f 06FE L1 01"' % lab['START.MAIN_LOOP'],	# RETURN, once
            'bx -n "db(pc)=$8D and dw(pc+1)=$D400 and pc>=$A000 and pc<$C000" "r"',	# the menu's write to DMACTL
            'bp -n $%04X "r"' % lab['REBOOT_TO_SELECTED_CART'],
            'bx -n "pc=$F27D and x=0" "r"',						# the OS's (rev. B)
            'bx -n "db(pc)=$8D and dw(pc+1)=$D400 and pc>=$0600 and pc<$0700" "r"',	# the cartridge's
            'bx "pc>=$0600 and pc<$0700 and @frame>=400" ".antic; .writemem %s 0 LC000; .logclose; .writemem %s 0 L1"'
            % (os.path.join(d, 'mem.bin'), flag)]
    blank = os.path.join(d, 'b.atr')
    open(blank, 'wb').write(bytes([0x96, 0x02, 0x80, 0x16, 0x80, 0]) + bytes(10 + 720 * 128))
    try:
        r = run_altirra.run(rom, osrom, 'osb', blank, frames=3000, timeout=120, keep=d, menu=True, mem='32K',
                            hardware='800', big=1, big_rom=big, extra_cmds=cmds)
    finally:
        run_altirra.BANK3_CARTS, run_altirra.make_device = carts, md
    at = {}		# (frame, scan line, cycle, A): the menu's last write before the start, the others' first
    for m in re.finditer(r'\(\s*(\d+):\s*(\d+),\s*(\d+)\) A=([0-9A-F]{2}).*?  ([0-9A-F]{4}): ', r['log']):
        pc = int(m.group(5), 16)
        k = ('menu' if 0xA000 <= pc < 0xC000 else 'stub' if pc == lab['REBOOT_TO_SELECTED_CART'] else
             'os' if pc == 0xF27D else 'cart' if 0x0600 <= pc < 0x0700 else None)
        if k and (k not in at or (k == 'menu' and 'stub' not in at)):
            at[k] = (int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4), 16))
    p = []
    if r['state'] != 'done' or 'cart' not in at:
        p.append('the cartridge never wrote DMACTL (%s)' % r['state'])
    if 'menu' not in at or at['menu'][3] != 0 or 'stub' not in at or at['menu'][0] != at['stub'][0]:
        p.append('the menu never turned the display list DMA off: the OS did%s, after the list\'s JVB'
                 % (' at scan line %d' % at['os'][1] if 'os' in at else ''))
    elif not 8 <= at['menu'][1] <= 23:
        p.append('the menu\'s DMACTL = 0 at scan line %d (frame %d), the start at %s: want scan lines 8-23, before the start'
                 % (at['menu'][1], at['menu'][0], at.get('stub')))
    m = re.search(r'DLIST\s*=\s*([0-9A-F]{4})', r['log'])
    if not m or m.group(1)[:2] != '06':
        p.append('ANTIC\'s display list pointer at the end: %s, want the cartridge\'s, $06xx' % (m.group(1) if m else 'none'))
    if (r['bank3'] == [1]) != b3:
        p.append('the model reported A8PC_BANKRAM %s' % r['bank3'])
    where = 'its DMACTL write at scan line %d, cycle %d' % (at['cart'][1], at['cart'][2] + 3) if 'cart' in at else ''
    return p, where


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rom', required=True)
    ap.add_argument('--os', default=os.path.join(HERE, 'roms', 'osb_ntsc.rom'))
    ap.add_argument('--car')
    ap.add_argument('--out')
    a = ap.parse_args()
    out = a.out or tempfile.mkdtemp(prefix='a8pc-launchdl-')
    cart = open(a.car, 'rb').read()[16:16 + 8192] if a.car else own_cart()
    fails = 0
    for name, b3 in (('bank 3 under the cartridge', True), ('no bank 3', False)):
        p, where = one(a.rom, a.os, cart, b3, os.path.join(out, 'b3' if b3 else 'nob3'))
        print('launch, %-28s %s  (%s)' % (name + ':', 'PASS' if not p else 'FAIL', where))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    if not a.out:
        shutil.rmtree(out, ignore_errors=True)
    print('%d failure(s)' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
