#!/usr/bin/env python3
"""400/800 ATR mode in Altirra: the boot ROM's 6502 code (init, the SIO trap,
the RESET hook) against the real 400/800 OS ROMs, with the cartridge modelled
(a8pc400.atdevice.in). Not in the repository: the OS ROMs and Altirra.

  python run_all.py --rom build/A8PicoCart.rom --osdir DIR [--only NAME] [--games DIR]

--osdir holds the four 400/800 OS ROMs, found by CRC32 (any file names).
Altirra comes from $ALTIRRA (default: see run_altirra.py), MADS from $MADS.

The test disk (atrtest.asm) runs its checks twice, the second time after a
warm start (RESET), and reports through page 6; see atrtest.asm. The "menu"
runs start from the menu instead (the model answers its commands with a
directory of its images: one ATR, or two) and press RETURN: on an 800 the menu must take the
400/800 path and boot the test disk; so must an 800XL (if --osdir also holds
the XL OS rev. 2 or 3), which also runs the test disks with the XL OS: every
machine uses the SIO trap. Every test disk run has one drive unless it says
otherwise: D2: must then time out on the real SIO bus, and no command but
D1:'s may come through the trap. The "two drives" runs give the model a
second image (a data disk with 256-byte sectors) as D2:, which the test disk
checks, and have the test disk print three lines through CIO's P:, which the
model's printer must keep as the firmware would (the "printer" run: the same
with one drive, on a 16K machine). The "swap key" runs have two numbered
test disks and a copy of the ROM whose trap reads a byte of the test disk's
for CONSOL: the disk reads D1:'s sector 1 with SELECT up, held, held, up,
held, and D1:'s disk must change at each "up, then held" (with one drive:
never). "SELECT held from the start" has a ROM whose trap always reads SELECT
as held: the first disk must boot and nothing be swapped, as the key has to
be seen up first. The "auto-flip" runs have two numbered test disks that
read D1: as a program does that asks for the same thing again, with DOS 2
directories ("DOS 2 disks": a file search that starts again) and without (a
short read, a pause, the same read): D1:'s disk must change exactly when the
firmware's rule (atr_dev.h, atr_drives_search) says so (with one drive:
never). Every other run must see no auto-flip at all.
"menu two drives" starts from the menu with two files, the data disk first:
'+' on the test disk, then on the data disk, and RETURN on the data disk. The
drive list must be what ATR mode serves: the test disk boots as D1:, finds
the data disk in D2:, and the trap passes two drives on.
The "corrupted" runs spoil a byte of one sector's data in the model, on its way to the 6502
or from it, once or every time: the trap's sums must catch it, and the data
be sent again or the command end with $8F. --games
adds boot disks of your own (*.atr in DIR): each runs for 25 seconds and
passes if every D1: command the trap handled succeeded (a few programs read
missing sectors on purpose) and leaves a picture of the screen in the run's
directory.
"""
import argparse
import glob
import os
import re
import shutil
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mkatrtest  # noqa: E402
import run_altirra  # noqa: E402

MADS = os.environ.get('MADS', 'mads')	# MADS 2.1.9: on PATH, or set MADS

OS_CRC = {
    0xC1B3BB02: ('osa', 'OS-A NTSC'),
    0x72B3FED4: ('osa', 'OS-A PAL'),
    0x0E86D61D: ('osb', 'OS-B NTSC'),
    0x0C913DFC: ('osb', 'OS-B PAL'),
}
XL_OS_CRC = (0x1F9CD270, 0x29F133F7)	# XL/XE OS rev. 2, rev. 3


def find_os(osdir):
    found = {}
    for path in glob.glob(os.path.join(osdir, '*')):
        if os.path.isfile(path) and os.path.getsize(path) in (10240, 16384):
            crc = zlib.crc32(open(path, 'rb').read())
            if crc in OS_CRC:
                found[OS_CRC[crc][1]] = (path, OS_CRC[crc][0])
            if crc in XL_OS_CRC:
                found['XL OS'] = (path, 'xl')
    return found


def rom_labels(rom):
    labels = {}
    lab = os.path.splitext(rom)[0] + '.lab'
    for line in open(lab):
        parts = line.split()
        if len(parts) == 3 and parts[0] == '00':
            labels[parts[2]] = int(parts[1], 16)
    return labels


def option_held_rom(rom, d):
    """A copy of the ROM whose start-up stub reads 0 for CONSOL (OPTION held;
    a debugger breakpoint there runs its commands too late), with its labels."""
    os.makedirs(d, exist_ok=True)
    lab = rom_labels(rom)
    data = bytearray(open(rom, 'rb').read())
    at = lab['ATRSTUBSTART'] - 0xA000 + lab['ATRRAMSTUB.OPTKEY'] - 3 - lab['ATRRAMSTUB']
    assert data[at:at + 3] == b'\xAD\x1F\xD0', 'lda CONSOL not before ATRRAMSTUB.OPTKEY'
    data[at:at + 3] = b'\xA9\x00\xEA'	# lda #0, nop
    out = os.path.join(d, 'option-held.rom')
    open(out, 'wb').write(data)
    shutil.copy(os.path.splitext(rom)[0] + '.lab', os.path.splitext(out)[0] + '.lab')
    return out


def swap_key_rom(rom, d, keys=None):
    """A copy of the ROM whose trap, for the console keys it sends with every
    command (lda CONSOL in AtrIrq.hooked), reads the byte at address keys
    instead, or with keys None always "SELECT held" (lda #5); with its labels.
    (A debugger breakpoint there runs its commands too late.)"""
    os.makedirs(d, exist_ok=True)
    lab = rom_labels(rom)
    data = bytearray(open(rom, 'rb').read())
    win = lab['ATRWINSTART'] - 0xA000 - 0xD500	# ROM offset of a window address, less the address
    at = data.find(b'\xAD\x1F\xD0\x09\x80', win + lab['ATRIRQ.HOOKED'], win + lab['ATRIRQ.GO'] + 1)
    assert at >= 0 and at + 5 == win + lab['ATRIRQ.GO'], 'lda CONSOL / ora #$80 not before ATRIRQ.GO'
    if keys is None:
        data[at:at + 3] = b'\xA9\x05\xEA'	# lda #5 (START and OPTION up, SELECT held), nop
    else:
        data[at + 1:at + 3] = keys.to_bytes(2, 'little')	# lda keys
    out = os.path.join(d, 'swap-key.rom')
    open(out, 'wb').write(data)
    shutil.copy(os.path.splitext(rom)[0] + '.lab', os.path.splitext(out)[0] + '.lab')
    return out


def fake_basic(path):
    """An 8K cartridge standing in for BASIC (none is distributed with the
    tests): its start, $A000, is a JMP to itself; init an RTS at $BFF0; flags
    $05 (boot the disk, then start the cartridge), as Atari BASIC's."""
    data = bytearray(b'\xFF' * 8192)
    data[0:3] = b'\x4C\x00\xA0'
    data[0x1FF0] = 0x60
    data[0x1FFA:0x2000] = bytes([0x00, 0xA0, 0x00, 0x05, 0xF0, 0xBF])
    open(path, 'wb').write(data)
    return path


def check_basic_started(r):
    """A run that should end in BASIC after the boot (done_cond BASIC_STARTED)."""
    p = [] if r['state'] == 'done' else ['BASIC never started (%s)' % r['state']]
    m, res = r['mem'], r['res']
    if m is not None and res is not None:
        for what, got, exp in (('TRAMSZ', m[0x06], 1), ('RAMTOP', m[0x6A], 0xA0),
                               ('DOSINI calls', res[24], 1), ('test disk passes', res[3], 0)):
            if got != exp:
                p.append('%s: $%02X, want $%02X' % (what, got, exp))
    if not r['commands'] or r['missed']:
        p.append('%d D1: commands through the trap, %d past it' % (len(r['commands']), r['missed']))
    return p


# in a cartridge's ROM once the boot's DOSINI has run (the boot clears page 6,
# which held the start-up stub)
BASIC_STARTED = 'pc>=$A000 and pc<$C000 and db($0600)=0 and db($0618)!=0'


def menu_commands(log):
    """Commands the menu sent through wait_for_cart (the trace's "? @a+$C0000")."""
    out = []
    for line in log.splitlines():
        if line.startswith('@a+$C0000 = ') and '($' in line:
            out.append(int(line.rsplit('($', 1)[1][:-1], 16) & 0xFF)
    return out


def menu_cmds(rom):
    lab = rom_labels(rom)
    return ['bp -n $%04X "f 2fc L1 0c"' % lab['START.MAIN_LOOP'],	# RETURN on the first item
            # every command, where wait_for_cart and wait_for_cart_p meet (A = command)
            'bp -n $%04X "? @a+$C0000"' % lab.get('WFC_GO', lab['WAIT_FOR_CART'])]


# a name longer than the menu's line: as the list shows it (the firmware's
# menu_short_name) and whole
LONG_NAME = 'A8PicoCart test disk with a long name - Disk 1.atr'
SHORT_NAME = 'A8PicoCart test disk wi~k 1.atr'
SCREEN = 0x9C40	# graphics 0 on a 48K 800 with a cartridge at $A000
LIST_ROW = 7	# the list's first row (DIR_START_ROW)


class menu_names:
    """While this is open, the model's one menu file has these names: short as
    the list shows it, whole for GET_LONG_NAME (the lines marked NAMES in
    a8pc400.atdevice.in)."""
    def __init__(self, short, whole):
        assert len(short) <= 31 and len(whole) <= 217
        pattern = lambda text, size: ', '.join('$%02X' % b for b in text.encode('ascii').ljust(size, bytes(1)))
        self.lines = {'NAMES: short': 'Segment sname: { size: 32, init_pattern: [ %s ] };' % pattern(short, 32),
                      'NAMES: whole': 'Segment lname: { size: 224, init_pattern: [ %s ] };' % pattern(whole, 224),
                      'NAMES: length': '\tlonglen = %d;' % len(whole)}

    def __enter__(self):
        self.make_device = make_device = run_altirra.make_device
        def with_names(path, *args, **kwargs):
            make_device(path, *args, **kwargs)
            text = open(path).read().split('\n')
            for mark, line in self.lines.items():
                at = [i for i, l in enumerate(text) if l.endswith('// ' + mark)]
                assert len(at) == 1, 'a8pc400.atdevice.in: one line marked ' + mark
                text[at[0]] = line
            open(path, 'w').write('\n'.join(text))
        run_altirra.make_device = with_names

    def __exit__(self, *exc):
        run_altirra.make_device = self.make_device


def names_cmds(rom, d):
    """The names and drives run: the menu is left alone until the highlighted
    name has scrolled to its end and gone back once (the model counts the
    GET_LONG_NAME commands in $D5E0), then '+' (the model's $D5E1 = drives),
    then RETURN. The screen is saved as the name's end shows, and after '+'."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    return ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bp -n $%04X ".writemem %s %04X L3C0"' % (lab['SCROLL_RESTORE.REDRAW'], os.path.join(d, 'scroll.bin'), SCREEN),
            'bx -n "pc=$%04X and db($D5E0)>=2 and db($D5E1)=0" "f 2fc L1 06"' % main,	# '+'
            'bx -n "pc=$%04X and db($D5E0)>=2 and db($D5E1)=1" ".writemem %s %04X L3C0; f 2fc L1 0c"'	# RETURN
            % (main, os.path.join(d, 'plus.bin'), SCREEN)]


def screen_codes(text, inverse=False):
    return bytes((c - 32 if c < 96 else c) | (0x80 if inverse else 0) for c in text.encode('ascii'))


def check_names(r, d):
    p = []
    cmds = menu_commands(r['log'])
    # the whole name fetched, the line put back (GET_DIR_ENTRY) and fetched
    # again; then the drive added, the page listed again, open and mount
    want = [0x06, 0x02, 0x06, 0x07, 0x02, 0x00, 0x24]
    it = iter(cmds)
    if not all(any(c == w for c in it) for w in want):
        p.append('menu commands %s: want, in this order, %s' % (' '.join('$%02X' % c for c in cmds),
                                                             ' '.join('$%02X' % c for c in want)))
    def row(name, y):
        path = os.path.join(d, name)
        if not os.path.exists(path):
            p.append('%s not written' % name)
            return None
        return open(path, 'rb').read()[y * 40:y * 40 + 40]
    line = row('scroll.bin', LIST_ROW)
    if line is not None and (line[4:35] != screen_codes(LONG_NAME[-31:]) or line[:4] != bytes(4)):
        p.append('scrolled line: %s, want the name\'s last 31 characters' % line.hex(' '))
    line = row('plus.bin', LIST_ROW)
    if line is not None and line[:35] != screen_codes('D1:', True) + bytes(1) + screen_codes(SHORT_NAME):
        p.append('line after +: %s, want D1: (inverse) and the short name' % line.hex(' '))
    line = row('plus.bin', 23)
    if line is not None and screen_codes('+/-=Drive', True) not in line:
        p.append('help line: no +/-=Drive')
    return p


def drives_cmds(rom, d):
    """The two drives run: the directory is the data disk (entry 0) and the
    test disk (1). Down, '+' (the test disk is D1:), up, '+' (the data disk
    is D2:), then RETURN on the data disk; each key when the menu's main loop
    comes round with the highlight (cur_item) and the model's drive count
    ($D5E1) where the last key should have left them. The screen is saved
    before RETURN."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    at = lambda drives, item: 'pc=$%04X and db($D5E1)=%d and db($%02X)=%d' % (main, drives, lab['CUR_ITEM'], item)
    return ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bx -n "%s" "f 2fc L1 0f"' % at(0, 0),	# '=': down
            'bx -n "%s" "f 2fc L1 06"' % at(0, 1),	# '+'
            'bx -n "%s" "f 2fc L1 8e"' % at(1, 1),	# cursor up
            'bx -n "%s" "f 2fc L1 06"' % at(1, 0),	# '+'
            'bx -n "pc=$%04X and db($D5E1)=2" ".writemem %s %04X L3C0; f 2fc L1 0c"'	# RETURN
            % (main, os.path.join(d, 'drives.bin'), SCREEN)]


def check_drives(r, d):
    p = []
    cmds = menu_commands(r['log'])
    # two drives added, then open and mount
    want = [0x07, 0x07, 0x00, 0x24]
    it = iter(cmds)
    if not all(any(c == w for c in it) for w in want) or cmds.count(0x07) != 2 or 0x08 in cmds:
        p.append('menu commands %s: want $07 twice, then $00, $24' % ' '.join('$%02X' % c for c in cmds))
    path = os.path.join(d, 'drives.bin')
    if not os.path.exists(path):
        p.append('drives.bin not written')
    else:
        screen = open(path, 'rb').read()
        for y, drive, name in ((LIST_ROW, 'D2:', 'DISK.ATR'), (LIST_ROW + 1, 'D1:', 'DISK2.ATR')):
            line = screen[y * 40:y * 40 + 40]
            if line[:4 + len(name) + 1] != screen_codes(drive, True) + bytes(1) + screen_codes(name) + bytes(1):
                p.append('row %d: %s, want %s (inverse) and %s' % (y, line.hex(' '), drive, name))
    started = run_altirra.parse_reports(r['log'])['A8PC_ATRMODE']
    if started != [2]:
        p.append('the model started ATR mode with %s drives, want [2]' % started)
    return p


def check_testdisk(r, fmt, mem, clean=True, d2=None, printed=False, disk_id=0, swaps=0, swap_ids=None,
                   flips=0, flip_ids=None):
    """Problems with a test disk run, [] if none. d2: the format of the
    second drive's image ('sd', 'dd'), None with one drive; printed: the disk
    prints; disk_id: the disk that must have booted; swaps: times the swap key
    must have rotated the drives; swap_ids: the disks the swap key check must
    have found in D1: (each pass), None if the disk doesn't do that check;
    flips, flip_ids: the same for auto-flip and its check."""
    res = r['res']
    if r['state'] != 'done' or res is None:
        return ['did not finish (%s)' % r['state']]
    p = []
    if r['missed']:
        p.append('%d D1: commands went to the real SIO bus, past the trap' % r['missed'])
    want = lambda what, got, exp: p.append('%s: $%02X, want $%02X' % (what, got, exp)) if got != exp else None
    if bytes(res[0:3]) != b'ATR':
        p.append('pass 1 did not finish')
    want('passes', res[3], 2)
    want('pass 1 failures', res[4], 0)
    want('pass 2 failures', res[5], 0)
    if res[4] or res[5]:
        p.append('failure codes %s / %s' % (res[32:32 + res[4]].hex(' '), res[64:64 + res[5]].hex(' ')))
    ramtop = {'16K': 0x40, '32K': 0x80, '40K': 0xA0, '48K': 0xC0}[mem]
    want('RAMTOP', res[6], ramtop)
    want('RAMSIZ', res[7], ramtop)
    want('$A000 is RAM', res[28], 1 if mem == '48K' else 0)
    stat0 = {'sd': 0, 'ed': 0x80, 'dd': 0x20}[fmt]
    want('status byte 0', res[8], stat0)
    count, size = mkatrtest.FORMATS[fmt]
    percom = run_altirra.percom(count, size)
    if list(res[12:20]) != percom:
        p.append('PERCOM %s, want %s' % (res[12:20].hex(' '), bytes(percom).hex(' ')))
    want('DOSINI calls', res[24], 2)
    want('disk booted', res[30], disk_id)
    want('drives (the trap\'s "cmp #", as patched)', r['drives'] or 0, 2 if d2 else 1)
    want('times the drives were swapped', r['swaps'], swaps)
    for n in (0, 1):
        got = list(res[96 + 8 * n:96 + 8 * n + 5])
        if got != list(swap_ids or [0] * 5):
            p.append('swap key check, pass %d: D1: had disks %s, want %s' % (n + 1, got, swap_ids))
    want('auto-flips', r['flips'], flips)
    for n in (0, 1):
        got = list(res[112 + 8 * n:112 + 8 * n + 5])
        if got != list(flip_ids or [0] * 5):
            p.append('auto-flip check, pass %d: D1: had disks %s, want %s' % (n + 1, got, flip_ids))
    others = [c for c in r['all_commands'] if c[0] != 0x31]
    d2cmds = [c for c in others if c[0] == 0x32]
    prn = [c for c in others if c[0] == 0x40]
    if d2:
        # D2: is the cartridge's: status, a read, a write and its read back, twice
        want('D2: status', res[25], 1)
        want('D2: status byte 0', res[31], {'sd': 0, 'dd': 0x20}[d2])
        if [c[1] for c in d2cmds] != [0x53, 0x52, 0x57, 0x52] * 2 or [c for c in d2cmds if c[3] != 1]:
            p.append('D2: commands through the trap: %s' % ' '.join('$%02X>$%02X' % (c[1], c[3]) for c in d2cmds))
    else:
        want('D2: status', res[25], 0x8A)	# the real SIO bus: no drive
        if d2cmds:
            p.append('%d D2: commands came through the trap' % len(d2cmds))
    if len(others) != len(d2cmds) + len(prn):
        p.append('commands for other devices through the trap: %s'
                 % ' '.join(sorted(set('$%02X' % c[0] for c in others))))
    # the printer's text, once per pass; P: commands only if the disk prints
    text = mkatrtest.PRINTED * 2 if printed else b''
    if r['printer'] != text:
        p.append('printed %r, want %r' % (r['printer'], text))
    if printed:
        # per pass: OPEN asks the status; 4 records (the long line takes two)
        if sum(c[1] == 0x57 for c in prn) != 8 or sum(c[1] == 0x53 for c in prn) < 2 or [c for c in prn if c[3] != 1]:
            p.append('P: commands through the trap: %s' % ' '.join('$%02X>$%02X' % (c[1], c[3]) for c in prn))
    elif prn:
        p.append('%d P: commands, and the disk does not print' % len(prn))
    want('sector 0', res[26], 0x8B)
    want('sector max+1', res[27], 0x8B)
    # no data was sent twice (the model counts; nothing is spoiled here)
    if clean and (r.get('retries') or r.get('resends')):
        p.append('data read again %s times, write data sent again %s times: want 0, 0'
                 % (r['retries'], r['resends']))
    return p


def check_corrupt(r, fmt, mem, csec, write, always):
    """A test disk run with sector csec's data spoiled in the model (reads:
    on the way to the 6502; writes: from it), once per command or always."""
    res = r['res']
    if r['state'] != 'done' or res is None:
        return ['did not finish (%s)' % r['state']]
    hit = [c for c in r['commands'] if c[1] == csec and c[0] == (0x57 if write else 0x52)]
    p = []
    if not always:
        p = check_testdisk(r, fmt, mem, clean=False)	# nothing may show
        if [c for c in r['commands'] if c[2] not in (1, 0x8B)]:
            p.append('a command failed')
    else:
        # the test disk reports the commands that failed: reads of the sector
        # (code 9, twice a pass), or the write (3) and then its data not on
        # the disk (5); nothing else
        codes = b'\x03\x05' if write else b'\x09\x09'
        for n in (1, 2):
            got = bytes(res[32 * n:32 * n + min(res[3 + n], 32)])
            if res[3] != 2 or got != codes:
                p.append('pass %d of %d: failure codes "%s", want "%s"' % (n, res[3], got.hex(' '), codes.hex(' ')))
        for c in r['commands']:
            nak = c[0] == 0x52 and c[1] in (0, mkatrtest.FORMATS[fmt][0] + 1)	# the disk tries these
            want = 0x8F if c in hit else (0x8B if nak else 1)
            if c[2] != want:
                p.append('cmd $%02X sector %d -> $%02X, want $%02X' % (c + (want,)))
        if r['missed']:
            p.append('%d D1: commands went to the real SIO bus, past the trap' % r['missed'])
    # the model's counts: a read is read again once (once) or twice (always:
    # three tries); a write's data is asked for again once or twice
    n = len(hit) * (2 if always else 1)
    want = (0, n) if write else (n, 0)
    if not hit:
        p.append('no %s of sector %d in the trace' % ('write' if write else 'read', csec))
    if (r['retries'], r['resends']) != want:
        p.append('data read again %s times, write data sent again %s times: want %d, %d'
                 % (r['retries'], r['resends'], want[0], want[1]))
    return p


def check_game(r):
    if r['state'] not in ('done', 'frames', 'timeout (wall clock)'):
        return ['did not run to the end (%s) %s' % (r['state'], r.get('dialogs', ''))]
    # (a program that turns the VBI off never reaches the frame count: the
    # wall clock stops it, and the screenshot shows what it was doing)
    if not r['commands']:
        return ['no D1: commands reached the cartridge']
    if r['missed']:
        return ['%d D1: commands went to the real SIO bus, past the trap' % r['missed']]
    bad = [c for c in r['commands'] if c[2] != 1]
    if bad:
        return ['%d of %d D1: commands failed, first: cmd $%02X sector %d -> $%02X'
                % (len(bad), len(r['commands']), *bad[0])]
    return []


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rom', required=True)
    ap.add_argument('--osdir', default=os.path.join(HERE, 'roms'),
                    help='folder with your own OS ROMs, found by CRC (default: tests/altirra/roms, see its README)')
    ap.add_argument('--games')
    ap.add_argument('--only')
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    out = a.out or tempfile.mkdtemp(prefix='a8pc400-runs-')
    oses = find_os(a.osdir)
    missing = [n for _, n in OS_CRC.values() if n not in oses]
    if missing:
        print('missing OS ROMs (skipped):', ', '.join(missing))
    disks, labels = mkatrtest.build(MADS, out)
    done = labels['FINISHED']

    cases = []
    for osname in sorted(n for n in oses if n != 'XL OS'):
        pal = 'PAL' in osname
        for fmt in ('sd', 'ed', 'dd'):
            cases.append(('%s %s 48K' % (osname, fmt), osname, fmt, '48K', pal))
        if osname == 'OS-B NTSC' or osname == 'OS-A NTSC':
            for mem in ('16K', '32K', '40K'):
                cases.append(('%s sd %s' % (osname, mem), osname, 'sd', mem, pal))
    if 'XL OS' in oses:	# an 800XL, 64K, OPTION not held: the cart turns BASIC off, RAM at $A000
        for fmt in ('sd', 'ed', 'dd'):
            cases.append(('800XL XL OS %s' % fmt, 'XL OS', fmt, '48K', False))
    games = sorted(glob.glob(os.path.join(a.games, '*.atr'))) if a.games else []

    fails = 0
    # the menu: an 800 boots the test disk through the 400/800 path
    for osname in ('OS-B NTSC', 'OS-A NTSC'):
        name = 'menu %s sd 48K' % osname
        if osname not in oses or (a.only and a.only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, name.replace(' ', '_'))
        r = run_altirra.run(a.rom, path, ostype, disks['sd'], done=done, frames=4000, timeout=200, keep=d,
                            menu=True, extra_cmds=menu_cmds(a.rom))
        p = check_testdisk(r, 'sd', '48K')
        cmds = menu_commands(r['log'])
        if 0x00 not in cmds or 0x24 not in cmds[cmds.index(0x00):] or 0x10 in cmds:
            p.append('menu commands %s: want open ($00), then mount 400/800 ($24), no $10'
                     % ' '.join('$%02X' % c for c in cmds))
        print('%-28s %s  (menu commands %s; %d D1: commands)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in cmds), len(r['commands'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # the menu's names and drives: a name longer than the line scrolls and
    # goes back to its short form; '+' puts D1: next to it; RETURN then boots
    # the drive list
    name = 'menu names drives OS-B'
    if 'OS-B NTSC' in oses and not (a.only and a.only not in name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, name.replace(' ', '_'))
        with menu_names(SHORT_NAME, LONG_NAME):
            r = run_altirra.run(a.rom, path, ostype, disks['sd'], done=done, frames=5000, timeout=300, keep=d,
                                menu=True, extra_cmds=names_cmds(a.rom, d))
        p = check_testdisk(r, 'sd', '48K') + check_names(r, d)
        print('%-28s %s  (menu commands %s; %d D1: commands)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in menu_commands(r['log'])), len(r['commands'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # the menu's drive list is what ATR mode serves: two files, the test disk
    # the second; '+' on it, then on the first (the data disk), and RETURN on
    # the data disk: the test disk must boot as D1: and find the data disk in D2:
    name = 'menu two drives OS-B'
    if 'OS-B NTSC' in oses and not (a.only and a.only not in name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, name.replace(' ', '_'))
        two = mkatrtest.variant(disks['sd'], os.path.join(out, 'atrtest-sd-menu-two.atr'), labels,
                                d2_size=256, d2_seed=mkatrtest.DATA_SEED, prn=1)
        r = run_altirra.run(a.rom, path, ostype, disks['data'], done=done, frames=5000, timeout=300, keep=d,
                            menu=True, extra_cmds=drives_cmds(a.rom, d), atr2=two)
        p = check_testdisk(r, 'sd', '48K', d2='dd', printed=True) + check_drives(r, d)
        print('%-28s %s  (menu commands %s; %d D1: commands, %d D2:; %s drives)'
              % (name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in menu_commands(r['log'])),
                 len(r['commands']), sum(c[0] == 0x32 for c in r['all_commands']), r['drives']))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # the menu on an XL/XE: the XL/XE path, unchanged
    name = 'menu 800XL XL OS'
    if 'XL OS' in oses and not (a.only and a.only not in name):
        path, ostype = oses['XL OS']
        d = os.path.join(out, name.replace(' ', '_'))
        # BASIC on at power-on (OPTION not held): the ATR start-up stub must
        # turn it off (PORTB bit 1, BASICF), or the test disk finds no RAM at
        # $A000 and its RESET pass ends in BASIC
        r = run_altirra.run(a.rom, path, 'xl', disks['sd'], mem='64K', done=done, frames=6000, timeout=300,
                            keep=d, menu=True, hardware='800xl', basic=True, extra_cmds=menu_cmds(a.rom))
        p = check_testdisk(r, 'sd', '48K')
        cmds = menu_commands(r['log'])
        if 0x00 not in cmds or 0x24 not in cmds[cmds.index(0x00):] or 0x10 in cmds:
            p.append('menu commands %s: want open ($00), then mount ($24), no $10 (the old XL/XE path)'
                     % ' '.join('$%02X' % c for c in cmds))
        print('%-28s %s  (menu commands %s; %d D1: commands)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in cmds), len(r['commands'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # an XL/XE with OPTION held as the ATR starts: BASIC stays on, and the OS
    # starts it after the boot (the test disk's DOSVEC never runs)
    name = '800XL XL OS OPTION held'
    if 'XL OS' in oses and not (a.only and a.only not in name):
        path, ostype = oses['XL OS']
        d = os.path.join(out, name.replace(' ', '_'))
        r = run_altirra.run(option_held_rom(a.rom, d), path, 'xl', disks['sd'], mem='64K', frames=3000,
                            timeout=200, keep=d, hardware='800xl', basic=True, done_cond=BASIC_STARTED)
        p = check_basic_started(r)
        if r['mem'] is not None and r['mem'][0x3F8] != 0:
            p.append('BASICF: $%02X, want $00' % r['mem'][0x3F8])
        print('%-28s %s  (%d D1: commands)' % (name, 'PASS' if not p else 'FAIL', len(r['commands'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # a 400/800 with a BASIC image in the cart's /BASIC-ROM: with OPTION held
    # the cart shows it at $A000, and the OS starts it after the boot; with
    # OPTION up, or OPTION held and no image, the disk boots as before
    for name, held, basic_img in (('800 OS-B BASIC-ROM OPTION held', True, True),
                                  ('800 OS-B BASIC-ROM OPTION up', False, True),
                                  ('800 OS-B no BASIC-ROM OPTION held', True, False)):
        if 'OS-B NTSC' not in oses or (a.only and a.only not in name):
            continue
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, name.replace(' ', '_'))
        os.makedirs(d, exist_ok=True)
        rom = option_held_rom(a.rom, d) if held else a.rom
        img = fake_basic(os.path.join(d, 'fake-basic.rom')) if basic_img else None
        if held and basic_img:
            r = run_altirra.run(rom, path, ostype, disks['sd'], frames=3000, timeout=150, keep=d,
                                basic_rom=img, done_cond=BASIC_STARTED)
            p = check_basic_started(r)
        else:
            r = run_altirra.run(rom, path, ostype, disks['sd'], done=done, frames=3000, timeout=150, keep=d,
                                basic_rom=img)
            p = check_testdisk(r, 'sd', '48K')
        print('%-28s %s  (%d D1: commands)' % (name, 'PASS' if not p else 'FAIL', len(r['commands'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # a byte of one sector's data spoiled in the model: the trap's sums. The
    # sectors are ones the test disk reads (100) and writes (WRITE_SECTOR)
    wsec = {f: mkatrtest.FORMATS[f][0] - 20 for f in mkatrtest.FORMATS}
    for name, osname, fmt, write, always in (
            ('OS-B NTSC sd read corrupted once', 'OS-B NTSC', 'sd', False, False),
            ('OS-B NTSC sd read corrupted always', 'OS-B NTSC', 'sd', False, True),
            ('OS-B NTSC dd read corrupted once', 'OS-B NTSC', 'dd', False, False),
            ('OS-B NTSC sd write corrupted once', 'OS-B NTSC', 'sd', True, False),
            ('OS-B NTSC sd write corrupted always', 'OS-B NTSC', 'sd', True, True),
            ('OS-B NTSC dd write corrupted always', 'OS-B NTSC', 'dd', True, True),
            ('800XL XL OS sd read corrupted once', 'XL OS', 'sd', False, False),
            ('800XL XL OS sd write corrupted once', 'XL OS', 'sd', True, False)):
        if osname not in oses or (a.only and a.only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, name.replace(' ', '_'))
        xl = ostype == 'xl'
        csec = wsec[fmt] if write else 100
        r = run_altirra.run(a.rom, path, ostype, disks[fmt], mem='64K' if xl else '48K', done=done,
                            frames=6000 if xl else 3000, timeout=300 if xl else 150, keep=d,
                            hardware='800xl' if xl else '800', basic=xl,
                            corrupt=0 if write else 1 + always, wcorrupt=1 + always if write else 0, csec=csec)
        p = check_corrupt(r, fmt, '48K', csec, write, always)
        print('%-36s %s  (%d D1: commands; data read again %s times, write data sent again %s times)'
              % (name, 'PASS' if not p else 'FAIL', len(r['commands']), r['retries'], r['resends']))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # two drives, the printer, the swap key. Test disks built for these: one
    # that expects D2: to be the data disk and prints; one that only prints;
    # and two numbered ones that each expect the other as D2:
    sd = disks['sd']
    v = lambda name, **kw: mkatrtest.variant(sd, os.path.join(out, 'atrtest-sd-%s.atr' % name), labels, **kw)
    two = v('two', d2_size=256, d2_seed=mkatrtest.DATA_SEED, prn=1)
    prn = v('prn', prn=1)
    disk1 = v('disk1', d2_size=128, disk_id=1)
    disk2 = v('disk2', d2_size=128, disk_id=2)
    swap1 = v('swap1', d2_size=128, disk_id=1, swap=1)
    swap0 = v('swap0', disk_id=1, swap=1)	# (one drive)
    # auto-flip: two disks with DOS 2 directories (10 files: a search ends in
    # sector 362; 3 files: in 361), and two without
    dos1 = v('dos1', d2_size=128, disk_id=1, flip=1, dos_files=10)
    dos2 = v('dos2', d2_size=128, disk_id=2, dos_files=3)
    dos0 = v('dos0', disk_id=1, flip=1, dos_files=10)	# (one drive)
    probe1 = v('probe1', d2_size=128, disk_id=1, flip=2)
    probe0 = v('probe0', disk_id=1, flip=2)	# (one drive)
    for name, osname, mem, atr, atr2, keys, chk in (
            ('OS-B NTSC sd two drives, printer', 'OS-B NTSC', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True)),
            ('OS-A NTSC sd two drives, printer', 'OS-A NTSC', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True)),
            ('800XL XL OS sd two drives, printer', 'XL OS', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True)),
            ('OS-B NTSC sd 16K printer', 'OS-B NTSC', '16K', prn, None, False, dict(printed=True)),
            ('OS-B NTSC two disks', 'OS-B NTSC', '48K', disk1, disk2, False,
             dict(d2='sd', disk_id=1)),
            ('OS-B NTSC two disks, SELECT held from the start', 'OS-B NTSC', '48K', disk1, disk2, None,
             dict(d2='sd', disk_id=1)),
            # (each pass swaps twice, so the disks are back where they were)
            ('OS-B NTSC two disks, swap key', 'OS-B NTSC', '48K', swap1, disk2, labels['KEYS'],
             dict(d2='sd', disk_id=1, swaps=4, swap_ids=[1, 2, 2, 2, 1])),
            ('800XL XL OS two disks, swap key', 'XL OS', '48K', swap1, disk2, labels['KEYS'],
             dict(d2='sd', disk_id=1, swaps=4, swap_ids=[1, 2, 2, 2, 1])),
            ('OS-B NTSC one disk, swap key', 'OS-B NTSC', '48K', swap0, None, labels['KEYS'],
             dict(disk_id=1, swap_ids=[1, 1, 1, 1, 1])),
            # (each pass flips twice, so the disks are back where they were)
            ('OS-B NTSC two DOS 2 disks, auto-flip', 'OS-B NTSC', '48K', dos1, dos2, False,
             dict(d2='sd', disk_id=1, flips=4, flip_ids=[1, 2, 1, 1, 1])),
            ('800XL XL OS two DOS 2 disks, auto-flip', 'XL OS', '48K', dos1, dos2, False,
             dict(d2='sd', disk_id=1, flips=4, flip_ids=[1, 2, 1, 1, 1])),
            ('OS-B NTSC one DOS 2 disk, auto-flip', 'OS-B NTSC', '48K', dos0, None, False,
             dict(disk_id=1, flip_ids=[1, 1, 1, 1, 1])),
            ('OS-B NTSC two disks, auto-flip', 'OS-B NTSC', '48K', probe1, disk2, False,
             dict(d2='sd', disk_id=1, flips=4, flip_ids=[1, 2, 1, 1, 1])),
            ('800XL XL OS two disks, auto-flip', 'XL OS', '48K', probe1, disk2, False,
             dict(d2='sd', disk_id=1, flips=4, flip_ids=[1, 2, 1, 1, 1])),
            ('OS-B NTSC one disk, auto-flip', 'OS-B NTSC', '48K', probe0, None, False,
             dict(disk_id=1, flip_ids=[1, 1, 1, 1, 1]))):
        if osname not in oses or (a.only and a.only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        xl = ostype == 'xl'
        r = run_altirra.run(a.rom if keys is False else swap_key_rom(a.rom, d, keys), path, ostype, atr,
                            mem='64K' if xl else mem, pal='PAL' in osname, done=done,
                            frames=8000 if xl else 5000,	# (the auto-flip check's pauses: 1100 frames)
                            timeout=300 if xl else 150, keep=d, hardware='800xl' if xl else '800', basic=xl,
                            atr2=atr2)
        p = check_testdisk(r, 'sd', mem, **chk)
        print('%-48s %s  (%d commands through the trap: %d D1:, %d D2:, %d P:; disk %s booted; %d swaps; %d auto-flips; %d bytes printed)'
              % (name, 'PASS' if not p else 'FAIL', len(r['all_commands']), len(r['commands']),
                 sum(c[0] == 0x32 for c in r['all_commands']), sum(c[0] == 0x40 for c in r['all_commands']),
                 r['res'][30] if r['res'] else '?', r['swaps'], r['flips'], len(r['printer'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    for name, osname, fmt, mem, pal in cases:
        if a.only and a.only not in name:
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        xl = ostype == 'xl'	# (the XL OS's D2: timeout on the real SIO bus takes longer)
        r = run_altirra.run(a.rom, path, ostype, disks[fmt], mem='64K' if xl else mem, pal=pal, done=done,
                            frames=6000 if xl else 3000, timeout=300 if xl else 150, keep=d,
                            hardware='800xl' if xl else '800', basic=xl)
        p = check_testdisk(r, fmt, mem)
        n = len(r['commands'])
        print('%-28s %s  (%d D1: commands)' % (name, 'PASS' if not p else 'FAIL', n))
        for x in p:
            print('    ' + x)
        if r.get('dialogs'):
            print('    Altirra windows: ' + r['dialogs'].strip().replace('\n', ' | '))
        fails += bool(p)

    for g in games:
        for osname in ('OS-B NTSC',):
            if osname not in oses:
                continue
            name = '%s %s' % (osname, os.path.basename(g))
            if a.only and a.only not in name:
                continue
            path, ostype = oses[osname]
            d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name)[:60])
            r = run_altirra.run(a.rom, path, ostype, g, mem='48K', done=None, frames=1500,
                                timeout=120, keep=d, shot=os.path.join(d, 'screen.png'))
            p = check_game(r)
            print('%-48s %s  (%d D1: commands)' % (name[:48], 'PASS' if not p else 'FAIL', len(r['commands'])))
            for x in p:
                print('    ' + x)
            fails += bool(p)
    print('runs in', out)
    print('%d failure(s)' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
