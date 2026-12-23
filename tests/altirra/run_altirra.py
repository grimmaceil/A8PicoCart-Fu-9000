#!/usr/bin/env python3
"""Runs a disk image on an emulated 400/800 (Altirra) with a model of the
A8PicoCart in 400/800 ATR mode (a8pc400.atdevice.in): the real boot ROM's
6502 code against the real Atari OS ROMs, the cartridge side modelled. An
image with the ATR header's write-protect flag is read-only, as on the cart.

Altirra runs in portable mode with a settings file of its own in a temporary
directory, so the user's settings aren't touched. The run stops at a PC
(--done) or after --frames frames; the log has one line pair per command the
trap handled (D1:, and D2: and P: when they are the cartridge's).

--atr2 mounts a second image as D2: (the model then has two drives; without
it D2: goes to the real SIO bus). The model's printer (P:) keeps its text,
which run() returns as 'printer'; with the printer switch off (printer_on
False) P: isn't the cartridge's, and 'real_p' counts the P: commands that
went through the OS's own SIO.

  python run_altirra.py --rom A8PicoCart.rom --os ATARIOSB.ROM --ostype osb \
      --atr disk.atr [--atr2 disk2.atr] [--mem 48K] [--pal] [--done 0x08FF] [--frames 1500]

Environment: ALTIRRA = path to Altirra64.exe.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ALTIRRA = os.environ.get('ALTIRRA', 'Altirra64.exe')	# on PATH, or set ALTIRRA

# window code addresses the trace breakpoints use (A8PicoCart.asm AtrIrq)
TRAP_HOOKED = 0xD53D	# AtrIrq.hooked: a command of ours, before it goes to the cartridge
TRAP_DONE = 0xD59A	# AtrIrq.done: STATUS set


def is_atx(path):
    return path.lower().endswith('.atx')


# the firmware's drive for an ATX (atx.h), in microseconds
ATX_REV_US, ATX_REV_UNITS = 208333, 26042
ATX_CMD_US, ATX_STEP_US, ATX_SETTLE_US = 3200, 5300, 10000
ATX_SECTOR_FM_US, ATX_SECTOR_MFM_US = 9600, 6000
ATX_XFER_US = 1000 + 130 * 521


def atx_tracks(path):
    """An ATX file's tracks: (density, {track: [(number, status, position,
    data's file offset, weak offset or None)]})."""
    d = open(path, 'rb').read()
    assert d[:4] == b'AT8X', 'not an ATX'
    le = lambda off, n: int.from_bytes(d[off:off + n], 'little')
    tracks = {}
    off = le(28, 4)
    while 48 <= off <= len(d) - 32:
        size = le(off, 4)
        if size < 32 or off + size > len(d):
            break
        if le(off + 4, 2) == 0 and d[off + 8] not in tracks:
            secs = []
            at = off + max(le(off + 20, 4), 32)
            while at <= off + size - 8:
                clen = le(at, 4)
                if clen < 8 or at + clen > off + size:
                    break
                if d[at + 4] == 1 and not secs:
                    for i in range(min(le(off + 10, 2), (clen - 8) // 8)):
                        e = at + 8 + 8 * i
                        secs.append([d[e], d[e + 1], le(e + 2, 2) % ATX_REV_UNITS, off + le(e + 4, 4), None])
                elif d[at + 4] == 0x10 and d[at + 5] < len(secs):
                    secs[d[at + 5]][4] = le(at + 6, 2)
                at += clen
            tracks[d[off + 8]] = [tuple(x) for x in secs]
        off += size
    return d[18], tracks


def atx_table(path, clock):
    """The model's atx.tab (a8pc400.atdevice.in): 40 tracks of 32 slots of
    16 bytes. clock: the machine's cycles a second."""
    density, tracks = atx_tracks(path)
    assert density in (0, 1), 'the model serves single and enhanced density ATX images'
    tab = bytearray(40 * 32 * 16)
    for t, secs in tracks.items():
        assert len(secs) <= 32, 'track %d has more sectors than the model has slots (32)' % t
        if t >= 40:
            continue
        for i, (number, status, pos, data, weak) in enumerate(secs):
            cycles = round((pos * ATX_REV_US // ATX_REV_UNITS) * clock / 1e6)
            e = (t * 32 + i) * 16
            tab[e:e + 4] = bytes([number, status, 0 if weak is None or weak > 127 else weak + 1, 0])
            tab[e + 4:e + 8] = cycles.to_bytes(4, 'little')
            tab[e + 8:e + 12] = data.to_bytes(4, 'little')
    return bytes(tab)


def geometry(atr):
    if is_atx(atr):	# (the model's "disk" is the whole file: atx.tab has the offsets)
        density = open(atr, 'rb').read(19)[18]
        return os.path.getsize(atr), 128, 1040 if density == 1 else 720
    hdr = open(atr, 'rb').read(16)
    assert hdr[0] == 0x96 and hdr[1] == 0x02, 'not an ATR'
    size = (hdr[2] | hdr[3] << 8 | hdr[6] << 16) * 16
    # some ATRs' headers claim more than the file holds (twice as much: an
    # old tool's bug); the firmware sizes the disk from the file, so do that
    size = min(size, os.path.getsize(atr) - 16)
    secsize = hdr[4] | hdr[5] << 8
    nsec = size // 128 if secsize == 128 else 3 + (size - 384) // secsize
    return size, secsize, nsec


def write_protected(atr):
    """The ATR header's write-protect flag (byte 15 bit 0), which the firmware
    honours (atr_sio.c)."""
    if is_atx(atr):	# (the model answers an ATX's writes itself)
        return 0
    return open(atr, 'rb').read(16)[15] & 1


# the bus timing scan's map the model's menu gives (BUS_SCAN, $D560), as a
# 400/800's firmware writes it: 40 characters
SCAN_MAP = '44 ######*######.. 72'.ljust(40)


def banner_blob():
    """The menu's banner as the cart sends it (CART_CMD_BANNER): banner.h's
    bytes for $1000 on, the version (version.inc) drawn into the bitmap as
    banner.c does: lines 0-4 from BANNER_VER_X, in BANNER_VER_VALUE."""
    h = open(os.path.join(HERE, '..', '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'banner.h')).read()
    d = lambda n: int(re.search(r'#define %s\s+(\w+)' % n, h).group(1), 0)
    data = bytearray(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', h.split('banner_bin[BANNER_LEN]')[1]))
    font = re.search(r'BANNER_GLYPHS\s+"([^"]*)"', h).group(1)
    glyphs = [[int(v, 16) for v in g.split(', ')] for g in re.findall(r'\{ (\d+, 0x[^}]*) \}', h)]
    assert len(data) == d('BANNER_LEN') and len(glyphs) == len(font)
    ver = re.search(r'\.byte "\s*(v[^"]*)"', open(os.path.join(HERE, '..', '..', 'source', 'Atari Boot ROM', 'version.inc')).read()).group(1)
    x0, w = d('BANNER_VER_X'), d('BANNER_VER_W')
    for y in range(5):
        x = x0
        for c in ver.upper():
            if c not in font:
                continue
            f = glyphs[font.index(c)]
            for i in range(f[0]):
                if f[1 + y] >> (f[0] - 1 - i) & 1 and x < x0 + w:
                    data[y * 40 + x // 4] |= d('BANNER_VER_VALUE') << (6 - 2 * (x & 3))
                x += 1
            x += 1
    return bytes(data)


def banner_offset(rom):
    """Where the firmware writes its diagnostic line in the boot ROM
    (show_status_in_menu): diag_text, from the ROM's labels beside it (rom.h
    has it as A8PicoCart_rom_diag_text); -1 without them."""
    lab = os.path.splitext(rom)[0] + '.lab'
    for line in open(lab) if os.path.exists(lab) else ():
        parts = line.split()
        if len(parts) == 3 and parts[2] == 'DIAG_TEXT':
            return int(parts[1], 16) - 0xA000
    return -1


# the menu's fixed rows: rows 0-4 are under the banner (nothing is written
# there), row 22 the help line (inverse), row 23 the switch line
SWITCH_LINE = ' Option=BASIC P=PRINTER R=REMEMBER K=48K'
HELP_LINE = 'Ret=Run < >=Drive B=Back X=Boot Esc=Find'
SWITCH_ROW, HELP_ROW = 23, 22


# the RAM probe's line per verdict (bank3.h: bank3_verdict_t, bank3_text), as
# the firmware writes it for the usual machines (a card: d16, the model has no
# RD4); the model has one line for "odd" and "rom". "free" is 33 characters:
# BANK3's answer puts its tail after it (bank3_tail, BANK3_TAIL_COL)
RAM_LINES = ('RAM: no probe', 'RAM 16+16+0 S80 free d0 W16+16 r0', 'RAM 16+16+16 SA0 card d16 W16+16 r0',
             'RAM 16+0+0 S40 16K d0 W16+16 r0', 'RAM b3:odd (the model has one line)', 'RAM: XL/XE, no bank 3 RAM',
             'RAM b3:rom (the model has one line)')
assert len(RAM_LINES[1]) == 33
# the firmware's BANK3_AUTO (atari_cart.c; on from the merge of bank3): bank 3
# RAM on by itself at every start of the menu on a 32K 400/800, after K's
# self-test (the start-up's step: REMEMBER's bit 4, then BANK3 with $D500 =
# 3), unless K has switched it off; and BANK3_CARTS (0): no cartridge gets it
BANK3_AUTO = True
BANK3_CARTS = False


def screen_codes(text, inverse=False):
    return bytes((c - 32 if c < 96 else c) | (0x80 if inverse else 0) for c in text.encode('ascii'))


# bank 3's mark (bank3_answer): "K=48K" at the switch line's end, columns
# 35-39, on a 32K 400/800 only, "48K" in inverse while bank 3 RAM is on
# (MARK_AT: the screen's offset of its "4")
MARK, MARK_AT = 'K=48K', SWITCH_ROW * 40 + 37


def switch_line(basic, printer, remember, mark=None):
    """The screen's row 23: the switches beside their keys, each one's word
    in inverse while it's on (BASIC columns 8-12, PRINTER 16-22, REMEMBER
    26-33, 48K 37-39); "K=48K" only with a mark (True on, False off)."""
    row = bytearray(screen_codes(SWITCH_LINE))
    for on, word in ((basic, 'BASIC'), (printer, 'PRINTER'), (remember, 'REMEMBER'), (mark, '48K')):
        at = SWITCH_LINE.index(word)
        if on:
            row[at:at + len(word)] = screen_codes(word, True)
    if mark is None:
        row[35:] = bytes(5)
    return bytes(row)


def switch_names(row):
    """A switch line as words, for a failure's text."""
    for b in (0, 1):
        for p in (0, 1):
            for r in (0, 1):
                for m in (None, False, True):
                    if bytes(row) == switch_line(b, p, r, m):
                        return ' '.join(w if on else w.lower() for w, on in (('BASIC', b), ('PRINTER', p), ('REMEMBER', r))) + \
                            {None: '', False: ' k=48k', True: ' K=48K'}[m]
    return bytes(row).hex(' ')


def fixed_rows(screen, basic, printer, remember, mark=None, search=False):
    """Problems with a saved screen's rows 0-4, 22 and 23: nothing under the
    banner, the help line (its end: search, see help_text), the
    switch line with these switches on (mark: K=48K, see switch_line)."""
    p = []
    if any(screen[0:2] + bytes([screen[2] & 0x7F]) + screen[3:200]):	# (but E:'s cursor, an inverse blank at row 0, column 2)
        p.append('rows 0-4: %s, want nothing under the banner' % screen[0:200].hex(' '))
    row = screen[SWITCH_ROW * 40:SWITCH_ROW * 40 + 40]
    if row != switch_line(basic, printer, remember, mark):
        p.append('row %d, the switch line: "%s", want "%s" (capitals: in inverse, on)'
                 % (SWITCH_ROW, switch_names(row), switch_names(switch_line(basic, printer, remember, mark))))
    row = screen[HELP_ROW * 40:HELP_ROW * 40 + 40]
    if row != help_line(search):
        p.append('row %d, the help line: %s, want "%s" in inverse' % (HELP_ROW, row.hex(' '), help_text(search)))
    return p


def help_text(search=False):
    """Row 22's text (show_diag): the help line; for a search's list (search
    True) "[Search results]" in the place of its last 16 characters, or the
    text search gives (the type list's " X=Boot Esc=Back")."""
    return HELP_LINE[:24] + (search if isinstance(search, str) else '[Search results]' if search else HELP_LINE[24:])


def help_line(search=False):
    """Row 22 as the screen has it: help_text in inverse."""
    return screen_codes(help_text(search), True)


def percom(nsec, secsize):
    dens = 4 if secsize != 128 or nsec == 1040 else 0
    if nsec in (720, 1040):
        spt = 18 if nsec == 720 else 26
        return [40, 1, 0, spt, 0, dens, secsize >> 8, secsize & 0xFF]
    return [1, 1, nsec >> 8, nsec & 0xFF, 0, dens, secsize >> 8, secsize & 0xFF]


def status0(nsec, secsize):
    return 0x20 if secsize == 256 else (0x80 if nsec == 1040 else 0)


def bigcart_msg(name):
    """A message of the firmware's for cartridges over 128K, from bigcart.h."""
    h = open(os.path.join(HERE, '..', '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'bigcart.h')).read()
    return re.search(r'#define\s+%s\s+"([^"]*)"' % name, h).group(1)


PICK_VCS = 200	# bigcart.h: the computer's list's "Atari 2600"; its boards' lines follow


def bigcart_names():
    """{type: its name in the menu's type lists}, from bigcart.h's bigcart_types[] (CAR types) and vcs_types[] (the 2600's)."""
    h = open(os.path.join(HERE, '..', '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'bigcart.h')).read()
    vcs = re.findall(r'\{ "([^"]*)"', h.split('vcs_types[] = {')[1].split('\n};')[0])
    return {int(t): n for t, n in re.findall(r'^\s*\{\s*(\d+),[^\n]*\.name = "([^"]*)"', h, re.M)} | {PICK_VCS + i: n for i, n in enumerate(vcs)}


def bigcart_groups():
    """{CAR type: its group's row (bigcart.h's as; itself without one)}, from bigcart.h's bigcart_types[]."""
    h = open(os.path.join(HERE, '..', '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'bigcart.h')).read()
    h = h.split('bigcart_types[] = {')[1].split('\n};')[0]
    return {int(t): int(a or t) for t, a in re.findall(r'^\s*\{\s*(\d+),(?:[^\n]*\.as = (\d+))?', h, re.M)}


def pattern32(text):
    """text as a 32-byte segment's init_pattern, NUL-padded."""
    assert len(text) < 32
    return ', '.join('$%02X' % c for c in text.encode('ascii').ljust(32, b'\0'))


def make_device(path, disksize, secsize, nsec, busy, wbusy, menu=False, basic=False,
                corrupt=0, wcorrupt=0, csec=0, disk2=None, swap_at_start=False, want=False, pal=False,
                wprot=False, wprot2=False, banner_at=-1,
                remember=False, pending=0, pdrives=0, xexsize=256, xexlen=0,
                cart=False, xex=False, sled=True, ras=True, hold_ms=250, boot_ms=20, printer=True, big=0,
                bank3_off=False, bank3_bad=False, nfiles=None, multi=0,
                prn_gap_ms=10000, txt_lines=0, early_answer=False,
                atx=False, atx_timed=True, tape=0, cas_trap=True, folder=False, pick=(), pick_marks=True):
    """pick: the menu's first file is a cartridge image without a CAR header
    that may be any of these types (CAR numbers, the type list's lines, the
    guess's group first; what follows PICK_VCS is the 2600's list, which
    that line opens): OPEN_ITEM on it answers with their list (PICK;
    empty: no such file); a line of the line above's group (bigcart.h's as)
    has $D501 1 (v0.3.10: the menu's bar spans a group), none with
    pick_marks False (a control); OPEN_ITEM n starts line n's group's row.
    txt_lines: the rows of the text reader's file (text.bin; 0: the menu
    has no text file).
    prn_gap_ms: the pause without printer output after which a record starts
    a new print file (the firmware's is 10 s).
    want: the BASIC switch is on at the start (the menu's OPTION toggle).
    printer: the printer switch is on at the start (key P; off, P: isn't the
    cartridge's).
    corrupt, wcorrupt (0 off, 1 once, 2 always) and csec: the model spoils
    byte 5 of D1: sector csec's data on its way to the 6502 (reads) or from it
    (writes), to test the trap's sums. disk2: (disksize, secsize, nsec) of a
    second image, D2: (the model then has two drives; else one).
    swap_at_start: SELECT held at the first D1: command swaps the drives (the
    firmware wants the key up at one D1: command first). pal: the machine's
    clock, for auto-flip's 1.5 s without a D1: command in machine cycles.
    wprot, wprot2: the first and the second image are write-protected (their
    ATR headers' flag). banner_at: the ROM offset of the firmware's banner
    (banner_offset), which the model's menu blanks at the first command.
    remember: Remember is on at the start; pending: what a power-on would
    start (0 nothing, 1 X=Boot, 2 a cartridge, 3 an XEX, 4 disks, 9 a file
    that is gone); pdrives: the remembered drive list (0 none, 2: the second
    image is D1:, the first D2:); xexsize: xex.bin's size (whole 256-byte
    pages).
    cart: the model starts as the cartridge (game.rom), a game that is
    running. xex: the menu's file is the XEX (xex.bin). The reset button (a
    write of $B7 to $D7FF): it's down for hold_ms, the Pico then boots for
    boot_ms; sled: the firmware serves the reset sled afterwards (on a
    400/800: ras), False: the firmware before it (RD5 high while it boots,
    then the menu). big: the menu's file is a cartridge over 128K: 1 it
    loads (on an XL/XE; a 400/800 gets the XL/XE-only refusal), 2 its
    preflight fails. nfiles: the menu's directory has that many entries (the
    images, then FILE02.ATR, ...; default: the images only). multi: a
    drive list of that many of mkdisktest.py's test disks (2-10), the image
    being one of them. tape: the model's file is a tape (tape.cas, this many
    bytes) and there are no drives; cas_trap False: without the tape's trap
    in the window (a control). atx: the first image is an ATX file (atx.tab beside it);
    atx_timed False: served without the drive's timing (a control). See
    a8pc400.atdevice.in."""
    cycles = lambda ms: int(ms * (1773447 if pal else 1789772) / 1000)
    us = lambda n: round(n * (1773447 if pal else 1789772) / 1e6)
    ndrives = 0 if tape else 2 if disk2 else 1
    disksize2, secsize2, nsec2 = disk2 or (128, 128, 1)	# (a placeholder the model never serves)
    text = open(os.path.join(HERE, 'a8pc400.atdevice.in')).read()
    names = bigcart_names()
    groups = {t: t for t in names} | bigcart_groups()	# (a 2600's line is its own group)
    npick = pick.index(PICK_VCS) + 1 if PICK_VCS in pick else len(pick)
    subs = {'DISKSIZE': disksize, 'SECSIZE': secsize, 'NSEC': nsec, 'BUSY': busy, 'WBUSY': wbusy,
            'STAT0': status0(nsec, secsize), 'MENU': int(menu), 'BASIC': int(basic), 'WANT': int(want),
            'CORRUPT': int(corrupt), 'WCORRUPT': int(wcorrupt), 'CSEC': int(csec),
            'NDRIVES': ndrives, 'NFILES': max(int(nfiles or 0), ndrives, 1),
            'MULTI': int(multi), 'MULTIDRIVES': min(int(multi), 4), 'SELSTART': int(not swap_at_start), 'GAP': int(1.5 * (1773447 if pal else 1789772)), 'DISKSIZE2': disksize2, 'SECSIZE2': secsize2, 'NSEC2': nsec2,
            'STAT02': status0(nsec2, secsize2), 'WPROT': int(wprot), 'WPROT2': int(wprot2), 'BANNERAT': int(banner_at),
            'SCANMAP': ', '.join('$%02X' % c for c in SCAN_MAP.encode('ascii')),
            'B3AUTO': int(BANK3_AUTO), 'B3CARTS': int(BANK3_CARTS),
            'RAMTXT': ', '.join('$%02X' % c for line in RAM_LINES for c in line.encode('ascii').ljust(40, b'\0')),
            'REM': int(remember), 'PEND': int(pending), 'PDRIVES': int(pdrives), 'XEXSIZE': int(xexsize), 'XEXL0': xexlen & 0xff, 'XEXL1': (xexlen >> 8) & 0xff, 'XEXL2': xexlen >> 16,
            'CART': int(cart), 'XEX': int(xex), 'SLED': int(sled),
            'RAS': int(ras), 'HOLD': cycles(hold_ms), 'BOOTC': cycles(boot_ms), 'PRN': int(printer),
            'BIG': int(big),
            'BIGCHK': pattern32(bigcart_msg('BIGCART_MSG_CHECK')),
            'B3OFF': int(bank3_off), 'B3BAD': int(bank3_bad),
            'PRNGAP': cycles(prn_gap_ms), 'CYCLES_MS': cycles(1),
            'HANDOVER': 400, 'EARLY': int(early_answer),
            'TXT': int(txt_lines > 0), 'TXTLINES': max(txt_lines, 23), 'TXTSIZE': max(txt_lines, 23) * 40,
            'TAPE': int(bool(tape)), 'TAPESIZE': tape or 16, 'CASTRAP': int(cas_trap),
            'BANNERSIZE': len(open(os.path.join(os.path.dirname(path), 'banner.bin'), 'rb').read()),
            'FOLDER': int(folder),
            'PICK': int(bool(pick)), 'NPICK': npick, 'NPICK2': len(pick) - npick, 'PICKSIZE': 40 * max(len(pick), 1),
            # (picks: 40 bytes a line: its group's CAR type, its name NUL-padded, the mark last)
            'PICKS': ', '.join('$%02X' % b for i, t in enumerate(pick) for b in bytes([groups[t]]) + names[t].encode('ascii').ljust(38, b'\0')
                               + bytes([int(pick_marks and i > 0 and groups[pick[i - 1]] == groups[t])])) or '0',
            'ATX': int(atx), 'ATXTIME': int(atx_timed), 'DISKOFF': 0 if atx else 16, 'ASPT': 26 if nsec == 1040 else 18,
            'AREV': us(ATX_REV_US), 'ACMD': us(ATX_CMD_US), 'ASTEP': us(ATX_STEP_US), 'ASETTLE': us(ATX_SETTLE_US),
            'ASEC': us(ATX_SECTOR_MFM_US if nsec == 1040 else ATX_SECTOR_FM_US), 'AXFER': us(ATX_XFER_US)}
    for i, v in enumerate(percom(nsec, secsize)):
        subs['PC%d' % i] = v
    for i, v in enumerate(percom(nsec2, secsize2)):
        subs['QC%d' % i] = v
    for k, v in subs.items():
        text = text.replace('@%s@' % k, str(v))
    assert '@' not in text.split('option "name"')[1], 'unfilled template value'
    open(path, 'w').write(text)


def powershell(script, *args):
    r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                        os.path.join(HERE, script)] + list(args), capture_output=True, text=True)
    return r.stdout + r.stderr


def kill_ours(run_dir=None):
    """Ends Altirra processes this harness started (they all have
    /kernelref:a8pctestos on their command line); leaves any others alone.
    With run_dir, only the one using that run folder, so harness runs in
    other folders (other worktrees, at the same time) are left alone."""
    match = '*kernelref:a8pctestos*' if run_dir is None else '*%s*' % os.path.join(run_dir, 'Altirra.ini')
    subprocess.run(['powershell', '-NoProfile', '-Command',
                    "Get-CimInstance Win32_Process -Filter \"Name like 'Altirra%%'\" | "
                    "Where-Object { $_.CommandLine -like '%s' } | " % match +
                    "ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"], capture_output=True)


def run(rom, osrom, ostype, atr, mem='48K', pal=False, done=None, frames=3000, timeout=240,
        busy=2000, wbusy=20000, keep=None, trace=True, extra_cmds=(), shot=None, menu=False,
        hardware='800', basic=False, done_cond=None, basic_rom=None, corrupt=0, wcorrupt=0, csec=0,
        atr2=None, swap_at_start=False, basic_want=False, remember=False, pending=0, pdrives=0,
        game_rom=None, xex=None, cart_runs=False, xex_in_menu=False, sled=True, big=0, big_rom=None,
        hold_ms=250, boot_ms=20, printer_on=True, bank3_off=False, bank3_bad=False, nfiles=None, multi=0,
        prn_gap_ms=10000, text=None, early_answer=False, atx_timed=True, stop_ends=False,
        cas=None, cas_trap=True, folder=False, pick=(), pick_marks=True):
    """pick: the menu's first file is a cartridge image without a header,
    these types its list's lines (see make_device, also pick_marks); the one
    picked starts as game_rom.
    cas: a CAS file: the model then has a tape and no drives (atr may be
    None); cas_trap False: without the tape's trap (a control).
    stop_ends: a CPU that stops (a jam, a BRK: the debugger's window says
    "stopped") ends the run as 'stopped' at once; else it waits out the
    timeout. atr may be an ATX file (.atx; one drive only): the model then serves
    it with the drive's timing; atx_timed False: without (a control).
    printer_on: the cart's printer switch at the start; prn_gap_ms: the
    pause that starts a new print file (see make_device). text: the menu's
    first file is a text file for the reader: (rows, status), each 40 bytes
    of screen codes a row, 23 rows or more: the text's rows, and for each
    of them the status row when it is the page's top row.
    nfiles: the menu's directory has that many entries; multi: a drive list
    of that many quick test disks (see make_device).
    atr2: a second image, D2: (two drives; without it the model has one and
    D2: goes to the real SIO bus). swap_at_start: see make_device. basic_want:
    the cart's BASIC switch is on at the start (basic: Altirra's own BASIC
    setting; basic_rom: the cart's /BASIC-ROM image). game_rom: the model's
    cartridge (8K); xex: its XEX file. What starts them: remember, pending,
    pdrives (Remember, see make_device: pending=2 the cartridge, 3 the XEX);
    cart_runs: the model starts as the cartridge, a game that is running;
    xex_in_menu: the menu's one file is the XEX. sled, hold_ms, boot_ms: the
    reset button, see make_device."""
    d = keep or tempfile.mkdtemp(prefix='a8pc400-')
    os.makedirs(d, exist_ok=True)
    hooked, trapdone = TRAP_HOOKED, TRAP_DONE
    lab = os.path.splitext(rom)[0] + '.lab'	# MADS labels next to the ROM, if there
    if os.path.exists(lab):
        for line in open(lab):
            parts = line.split()
            if len(parts) == 3 and parts[2] in ('ATRIRQ.HOOKED', 'ATRTRAP.HOOKED'):
                hooked = int(parts[1], 16)
            if len(parts) == 3 and parts[2] in ('ATRIRQ.DONE', 'ATRTRAP.DONE'):
                trapdone = int(parts[1], 16)
    shutil.copy(rom, os.path.join(d, 'a8pc.rom'))
    open(os.path.join(d, 'banner.bin'), 'wb').write(banner_blob())
    if cas:
        shutil.copy(cas, os.path.join(d, 'tape.cas'))
        os.chmod(os.path.join(d, 'tape.cas'), 0o666)
    else:	# (the model's segment needs a file)
        open(os.path.join(d, 'tape.cas'), 'wb').write(bytes(16))
    if atr is None:	# (a tape alone: a blank disk the model never serves)
        atr = os.path.join(d, 'blank.atr')
        open(atr, 'wb').write(bytes([0x96, 0x02, 0x08, 0, 0x80, 0]) + bytes(10 + 128))
    shutil.copy(atr, os.path.join(d, 'disk.atr'))
    assert not (is_atx(atr) and atr2) and not (atr2 and is_atx(atr2)), 'the model serves an ATX as its one drive'
    open(os.path.join(d, 'atx.tab'), 'wb').write(
        atx_table(atr, 1773447 if pal else 1789772) if is_atx(atr) else bytes(40 * 32 * 16))
    if atr2:
        shutil.copy(atr2, os.path.join(d, 'disk2.atr'))
    else:	# (the model's segment needs a file)
        open(os.path.join(d, 'disk2.atr'), 'wb').write(bytes(16 + 128))
    # the 400/800's BASIC image from /BASIC-ROM, if the cart has one
    if basic_rom:
        shutil.copy(basic_rom, os.path.join(d, 'basic.rom'))
    else:
        open(os.path.join(d, 'basic.rom'), 'wb').write(bytes(8192))
    # the model's cartridge and XEX (its segments need the files); the XEX as
    # the firmware has it in RAM: its length in 4 bytes, then the file, here
    # filled up to whole 256-byte pages (the model serves it in pages)
    assert not cart_runs or game_rom, 'cart_runs needs game_rom'
    assert not xex_in_menu or xex, 'xex_in_menu needs xex'
    # big: the menu's file is a cartridge over 128K (make_device); big_rom:
    # its image for the model, 32K
    if big_rom:
        shutil.copy(big_rom, os.path.join(d, 'big.rom'))
    else:
        open(os.path.join(d, 'big.rom'), 'wb').write(bytes(32768))
    if game_rom:
        shutil.copy(game_rom, os.path.join(d, 'game.rom'))
    else:
        open(os.path.join(d, 'game.rom'), 'wb').write(bytes(8192))
    xexdata = open(xex, 'rb').read() if xex else b''
    xexlen = len(xexdata)	# (v0.3.14: the size in OPEN_ITEM's and RESUME's answer; the feed is the file's pages alone)
    xexdata += bytes(-len(xexdata) % 256 or (256 if not xexdata else 0))
    open(os.path.join(d, 'xex.bin'), 'wb').write(xexdata)
    # the text reader's file, as the model shows it (its segments need the files)
    rows, stat = text or (bytes(23 * 40), bytes(23 * 40))
    assert len(rows) == len(stat) and len(rows) % 40 == 0 and len(rows) >= 23 * 40, 'text: whole rows, 23 or more'
    open(os.path.join(d, 'text.bin'), 'wb').write(rows)
    open(os.path.join(d, 'textstat.bin'), 'wb').write(stat)
    disksize, secsize, nsec = geometry(atr)
    make_device(os.path.join(d, 'a8pc.atdevice'), disksize, secsize, nsec, busy, wbusy, menu,
                basic_rom is not None, corrupt, wcorrupt, csec, geometry(atr2) if atr2 else None,
                swap_at_start, basic_want, pal, wprot=write_protected(atr),
                wprot2=bool(atr2) and write_protected(atr2), banner_at=banner_offset(rom),
                remember=remember, pending=pending, pdrives=pdrives, xexsize=len(xexdata), xexlen=xexlen,
                cart=cart_runs, xex=xex_in_menu, sled=sled, ras=ostype != 'xl',
                hold_ms=hold_ms, boot_ms=boot_ms, printer=printer_on, big=big, bank3_off=bank3_off, bank3_bad=bank3_bad,
                nfiles=nfiles, multi=multi, prn_gap_ms=prn_gap_ms,
                txt_lines=len(rows) // 40 if text else 0, early_answer=early_answer,
                atx=is_atx(atr), atx_timed=atx_timed,
                tape=os.path.getsize(cas) if cas else 0, cas_trap=cas_trap, folder=folder, pick=pick, pick_marks=pick_marks)
    osdata = open(osrom, 'rb').read()
    assert len(osdata) == (16384 if ostype == 'xl' else 10240), 'OS ROM size'
    nmi = osdata[-6] | osdata[-5] << 8	# $FFFA
    oscopy = os.path.join(d, 'os.rom')
    shutil.copy(osrom, oscopy)
    ini = os.path.join(d, 'Altirra.ini')
    with open(ini, 'w') as f:
        f.write('; Altirra settings file. EDIT AT YOUR OWN RISK.\n\n')
        f.write('[User\\Software\\virtualdub.org\\Altirra\\Firmware\\Available\\8000000000000A8C]\n')
        f.write('"Name" = "a8pctestos"\n')
        f.write('"Path" = "%s"\n' % oscopy.replace('\\', '\\\\'))
        f.write('"Type" = "%s"\n' % ('kernelxl' if ostype == 'xl' else 'kernel800_' + ostype))
        f.write('"Flags" = 0\n\n')
        f.write('[User\\Software\\virtualdub.org\\Altirra\\Profiles\\00000000]\n')
        f.write('"Pause when inactive" = 0\n')
    log = os.path.join(d, 'log.txt')
    res = os.path.join(d, 'res.bin')
    mem_dump = os.path.join(d, 'mem.bin')
    win_dump = os.path.join(d, 'win.bin')	# $D500-$D5FF: the model's window (debugger reads move nothing)
    cmds = os.path.join(d, 'cmds.txt')
    flag_done = os.path.join(d, 'done.flag')
    flag_frames = os.path.join(d, 'frames.flag')
    # (the log stays locked while open, so a flag file says the run is over)
    # (paths unquoted inside the breakpoint commands' quotes: no spaces allowed)
    for path in (d,):
        assert ' ' not in path, 'run directory must not contain spaces: ' + path
    finish = ('.writemem %s 0600 L100; .writemem %s 0 LC000; .writemem %s D500 L100; .logclose; '
              '.writemem %%s 0 L1' % (res, mem_dump, win_dump))
    with open(cmds, 'w') as f:
        f.write('.logopen "%s"\n' % log)
        f.write('lfe CUSTOMDEV\n')	# the model's reports (A8PC_...: see a8pc400.atdevice.in)
        if trace:
            # one pair per command of ours: "device cmd aux" when it reaches the cartridge, then the status
            f.write('bp -n $%04X "? db($23a)*16777216+db($23b)*65536+dw($23c)"\n' % hooked)
            f.write('bp -n $%04X "? db($30)+$A8000"\n' % trapdone)
        # SIO's own exit ($EA0D in OS rev. A and B; the trap leaves another
        # way) after a D1: command frame: the trap missed it
        f.write('bx -n "pc=$EA0D and db($23A)=$31" ".echo A8PC_REAL_SIO_D1"\n')
        # ... and after a P: command frame: the printer went to the real SIO
        # bus (as it must with the cart's printer switched off, and only then)
        f.write('bx -n "pc=$EA0D and db($23A)=$40" ".echo A8PC_REAL_SIO_P"\n')
        if done is not None:
            f.write('bp $%04X "%s"\n' % (done, finish % flag_done))
        if done_cond is not None:	# a debugger condition instead of a PC
            f.write('bx "%s" "%s"\n' % (done_cond, finish % flag_done))
        f.write('bx "pc=$%04X and @frame>=%d" "%s"\n' % (nmi, frames, finish % flag_frames))
        if menu:
            # a menu command's hand-over (the model's $D7FC): nothing serves
            # the bus, so the 6502 must not be in the cartridge. Once, with
            # the registers
            f.write('r @t9 0\n')
            f.write('bx "@t9=0 and pc>=$A000 and pc<$C000 and db($D7FC)=1" "r @t9 1; .echo A8PC_HANDOVER_EXEC; r; g"\n')
        for c in extra_cmds:
            f.write(c + '\n')
        f.write('g\n')
    # Altirra's own command-line syntax: /switch:"value with spaces" (a token
    # that starts with a quote is a file to open), so the line is built here
    q = lambda s: '"%s"' % s
    line = ' '.join([q(ALTIRRA), '/portablealt:' + q(ini), '/hardware:' + hardware, '/kernelref:a8pctestos',
                     # (XL/XE: /nobasic holds OPTION at power-on; /basic doesn't)
                     '/memsize:' + mem, '/basic' if basic else '/nobasic', '/nosiopatch', '/noburstio', '/nofastboot',
                     '/pal' if pal else '/ntsc', '/cleardevices',
                     '/adddevice:' + q('custom,path=' + os.path.join(d, 'a8pc.atdevice')),
                     '/debug', '/debugcmd:' + q('.batch ' + cmds)])
    for path in (log, res, mem_dump, win_dump, flag_done, flag_frames):	# (a used run folder: nothing stale)
        if os.path.exists(path):
            os.remove(path)
    kill_ours(d)	# a run of ours left over from an interrupted session (this folder's)
    # minimised and not activated: runs shouldn't take over the desktop
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 7	# SW_SHOWMINNOACTIVE
    p = subprocess.Popen(line, startupinfo=si)
    t0 = time.time()
    state = 'timeout (wall clock)'
    dialogs = ''
    try:
        while time.time() - t0 < timeout:
            time.sleep(1)
            if p.poll() is not None:
                state = 'altirra exited'
                break
            if os.path.exists(flag_done):
                state = 'done'
                break
            if os.path.exists(flag_frames):
                state = 'frames'
                break
            if int(time.time() - t0) % 3 == 0:	# an error box would wait for a click: stop
                w = powershell('altirra_windows.ps1', '-ProcessId', str(p.pid))
                if '[#32770]' in w:
                    state, dialogs = 'error dialog', w
                    break
                if stop_ends and '[stopped]' in w:
                    time.sleep(1)	# (the run's own end stops it too, and writes its flag)
                    if not os.path.exists(flag_done) and not os.path.exists(flag_frames):
                        state = 'stopped (the CPU hit a jam or a BRK)'
                        break
    finally:
        time.sleep(0.5)
        if p.poll() is None:
            if shot and (state in ('done', 'frames', 'timeout (wall clock)') or state.startswith('stopped')):
                powershell('altirra_shot.ps1', '-ProcessId', str(p.pid), '-Out', shot)
            p.kill()
            p.wait()
    txt = open(log, errors='replace').read() if os.path.exists(log) else ''
    pdrv = open(rom, 'rb').read()[0x1D04]	# the routines' table: pdrv's operand's window offset
    pprn = open(rom, 'rb').read()[0x1D05]	# ... and pprn's
    trace = parse_trace(txt)
    reports = parse_reports(txt)
    win = open(win_dump, 'rb').read() if os.path.exists(win_dump) else None
    if win is not None and (len(win) != 256 or win[0xFC:] != b'A8PC'):
        win = None	# (not in ATR mode at the end)
    if 'A8PC_HANDOVER_EXEC' in txt:
        # (every check of a run wants it 'done' or 'frames': this fails them all)
        state = 'the 6502 ran the cartridge during a hand-over: ' + ' '.join(
            txt.split('A8PC_HANDOVER_EXEC', 1)[1].strip().splitlines()[0].split())
    out = {
        'dir': d, 'state': state, 'log': txt, 'dialogs': dialogs, 'ostype': ostype,
        'res': open(res, 'rb').read() if os.path.exists(res) else None,
        'mem': open(mem_dump, 'rb').read() if os.path.exists(mem_dump) else None,
        # the commands the trap handled: D1:'s as (command, aux, status), and
        # all of them (D2: and P: too) as (device, command, aux, status)
        'commands': [c[1:] for c in trace if c[0] == 0x31],
        'all_commands': trace,
        'win': win,
        # the number of drives the trap passes to the cartridge: the operand
        # of its "cmp #" in the window (pdrv), as the model patched it
        'drives': win[pdrv] if win else None,
        # the device the trap takes as the printer: the operand of its first
        # "cmp #" (pprn), $40, or $FF with the printer switch off
        'pprn': win[pprn] if win else None,
        # the model's reports: times the 6502 read a command's data again (a
        # wrong sum); times the model asked for a write's data again; times
        # the swap key rotated the drives; times auto-flip did; the printer's text
        'retries': len(reports['A8PC_RETRY']) if win else None,
        'resends': len(reports['A8PC_RESEND']) if win else None,
        'swaps': len(reports['A8PC_SWAP']),
        'flips': len(reports['A8PC_FLIP']),	# auto-flips
        'printer': bytes(reports['A8PC_PRN']),
        # ... file by file (a file per print: each A8PC_PRNFILE is where one
        # starts in the text), and the pauses between records in ms
        'printer_files': [bytes(reports['A8PC_PRN'])[a:b] for a, b in
                          zip(reports['A8PC_PRNFILE'], reports['A8PC_PRNFILE'][1:] + [len(reports['A8PC_PRN'])])],
        'printer_gaps': reports['A8PC_PRNGAP'],
        'button': reports['A8PC_BUTTON'],	# the reset button: 1 down, 2 the sled served, 3 the menu (no sled), 4 the menu after the sled
        'missed': sum(line.strip() == 'A8PC_REAL_SIO_D1' for line in txt.splitlines()),	# D1: commands that went to the real SIO bus
        'real_p': sum(line.strip() == 'A8PC_REAL_SIO_P' for line in txt.splitlines()),	# P: commands that did (OS rev. A and B)
        'off': reports['A8PC_OFF'],	# the cartridge switched itself off (X=Boot)
        # the text reader: opened; the bytes written to $D5E0; the commands that ended it; moves with no file open
        'rd_open': reports['A8PC_RDOPEN'], 'rd_moves': reports['A8PC_RDMOVE'], 'rd_close': reports['A8PC_RDCLOSE'],
        'rd_stray': reports['A8PC_RDSTRAY'],
        # the menu's RAM probe, as the model got it: the compares passed at
        # $4000, $6000 and $8000 (a byte each, the first lowest), RAMSIZ, the verdict
        'selftest': reports['A8PC_SELFTEST'],	# the menu's self-test after K: compares passed, as reported
        'bank3': reports['A8PC_BANKRAM'],	# launches with the cart as bank 3's RAM
        # ... bank 3's addresses that read as open bus, and its compares passed
        # in the pass with RD4 high
        'open3': reports['A8PC_OPEN'], 'rdhigh': reports['A8PC_RDHIGH'],
        'updir': reports['A8PC_UPDIR'],	# UP_DIR's: 1 from a folder (folder=True), 0 from the top
        'ram': reports['A8PC_RAM'], 'ramsiz': reports['A8PC_RAMSIZ'], 'verdict': reports['A8PC_VERDICT'],
        'tape_records': len(reports['A8PC_TAPE']),	# the tape's records served
        # an ATX's reads: (the cycle count when it came, sector, the slot read last (99: none), FDC status)
        'atx_reads': [(t, v >> 16, v >> 8 & 0xFF, v & 0xFF) for t, v in zip(reports['A8PC_ATXT'], reports['A8PC_ATXR'])],
    }
    return out


def parse_trace(txt):
    """[(device, command, aux, status)] from the trace breakpoints' lines."""
    cmds = []
    cur = None
    for line in txt.splitlines():
        # "? expr" prints e.g. "db($23a)*16777216+db($23b)*65536+dw($23c) = 827457537 ($31520001)"
        if not line.endswith(')') or ' = ' not in line or '($' not in line:
            continue
        v = int(line.rsplit('($', 1)[1][:-1], 16)
        if line.startswith('db($30)'):
            if cur is not None:
                cmds.append(cur + (v & 0xFF,))
            cur = None
        elif line.startswith('db($23a)'):
            cur = ((v >> 24) & 0xFF, (v >> 16) & 0xFF, v & 0xFFFF)
    return cmds


REPORTS = ('A8PC_ATRMODE', 'A8PC_PRN', 'A8PC_PRNFILE', 'A8PC_PRNGAP', 'A8PC_SWAP', 'A8PC_FLIP', 'A8PC_RETRY', 'A8PC_RESEND', 'A8PC_CART', 'A8PC_XEX',
           'A8PC_BUTTON', 'A8PC_OFF', 'A8PC_BIG', 'A8PC_RAM', 'A8PC_RAMSIZ', 'A8PC_VERDICT', 'A8PC_BANKRAM', 'A8PC_OPEN',
           'A8PC_RDHIGH', 'A8PC_SELFTEST', 'A8PC_RDOPEN', 'A8PC_RDMOVE', 'A8PC_RDCLOSE', 'A8PC_RDSTRAY',
           'A8PC_ATXT', 'A8PC_ATXR', 'A8PC_TAPE', 'A8PC_UPDIR', 'A8PC_PICK', 'A8PC_ACTIVATE')


def parse_reports(txt):
    """{name: [numbers]} from the model's lines in the log ("... A8PC_PRN 65")."""
    out = {name: [] for name in REPORTS}
    for m in re.finditer(r'\b(A8PC_[A-Z]+) (-?\d+)\s*$', txt, re.M):
        if m.group(1) in out:
            out[m.group(1)].append(int(m.group(2)))
    return out


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--rom', required=True)
    ap.add_argument('--os', required=True)
    ap.add_argument('--ostype', choices=['osa', 'osb', 'xl'], required=True)
    ap.add_argument('--atr', required=True)
    ap.add_argument('--atr2', help='a second image, D2:')
    ap.add_argument('--mem', default='48K')
    ap.add_argument('--pal', action='store_true')
    ap.add_argument('--done', type=lambda s: int(s, 0))
    ap.add_argument('--frames', type=int, default=3000)
    ap.add_argument('--keep')
    ap.add_argument('--timeout', type=int, default=240, help='wall clock seconds')
    a = ap.parse_args()
    r = run(a.rom, a.os, a.ostype, a.atr, a.mem, a.pal, a.done, a.frames, timeout=a.timeout, keep=a.keep,
            atr2=a.atr2, hardware='800xl' if a.ostype == 'xl' else '800')
    print('state:', r['state'], ' dir:', r['dir'])
    print('commands through the trap:', len(r['all_commands']), ' drives:', r['drives'], ' swaps:', r['swaps'],
          ' auto-flips:', r['flips'])
    for c in r['all_commands'][:40]:
        print('  device $%02X cmd $%02X aux %d -> $%02X' % c)
    if r['printer']:
        print('printer:', r['printer'])
    if r['res']:
        print('res:', r['res'][:64].hex(' '))
    sys.exit(0 if r['state'] in ('done', 'frames') else 1)
