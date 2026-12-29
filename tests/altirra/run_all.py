#!/usr/bin/env python3
"""400/800 ATR mode in Altirra: the boot ROM's 6502 code (init, the SIO trap,
the RESET hook) against the real 400/800 OS ROMs, with the cartridge modelled
(a8pc400.atdevice.in). Not in the repository: the OS ROMs and Altirra.

  python run_all.py --rom build/A8PicoCart.rom --osdir DIR [--only NAME] [--games DIR] [--part K/N] [--list]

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
never). The "empty sector" runs: two numbered test disks without
directories, each with sectors that are all zeros where the other has data;
the test disk reads them after pauses and without, and D1:'s disk must
change when a sector read after a pause is empty on it and not on the other
disk, and only then (not with the sector empty on both, with one drive, or
from a disk with a DOS 2 directory; with 256-byte sectors the data is in a
sector's second half only). Every other run must see no auto-flip at all.
"menu two drives" starts from the menu with two files, the data disk first:
'>' on the test disk, then on the data disk, and RETURN on the data disk. The
drive list must be what ATR mode serves: the test disk boots as D1:, finds
the data disk in D2:, and the trap passes two drives on. (The keys on the
way: '+' must do nothing, '-' move the highlight up, '<' take the last drive
out; the names run uses INSERT and CLEAR.)
The BASIC runs: BASIC for disk images is a switch the cart keeps, which a tap
of OPTION in the menu turns over; the start-up stub reads it from AW_SHOW.
The model starts with it on or off; the "menu ... BASIC on" runs tap OPTION
(a copy of the ROM whose menu reads a RAM byte for CONSOL). With it on, an
800XL must keep and start its own BASIC; a 1200XL (no BASIC of its own) and
an 800 must start the cart's /BASIC-ROM image if the model has one, else boot
the test disk as with BASIC off. The "menu X" runs press X (boot with no
cartridge image): ATR mode must start with no drives, so no D1: command
comes through the trap, with BASIC as the switch says. With "printer off"
(the model's printer switch starts off) the cartridge has nothing to serve
on an 800 unless BASIC is on and it has a /BASIC-ROM image: it must then go
off altogether (NO_CART answers 0: no window, VIMIRQ the OS's own, the RAM
at $A000 back); with that image and BASIC on, and on an 800XL, ATR mode
starts as before, the trap taking nothing.
The menu's fixed rows are checked wherever a screen is saved: nothing in
rows 0-4 (the banner is there: banner.asm, which the model sends), row 22
the help line in inverse, row 23 the switch line (" Option=BASIC P=PRINTER
R=REMEMBER K=48K", each word in inverse while its switch is on, "K=48K"
only on a 32K 400/800).
The printer switch: "menu P key" presses P three times (off, on, off: the
switch line must follow, and PRINTER ($0C) go out each time), then RETURN on
a test disk that prints. The "printer off" runs start with the switch off.
In all of them P: must go to the real SIO bus: nothing printed by the
model, no P: command through the trap, the trap's printer compare patched
to $FF, CIO's OPEN of P: ending in error 138 (the bus's timeout: no printer
is there), and on OS rev. A and B a P: command frame seen at SIO's own exit
($EA0D). D1: and D2: must still come through the trap, none past it.
The "menu diagnostics key" run: the menu must start quiet (rows 5 and 6 the
list's first rows), show the cartridge's banner and the credit on row 5 and
the bus timing scan's map on row 6 at '?', and hide them again at the third
'?', the list's rows back; row 23, the switch line, must stay as it is throughout; the banner must be the one the ROM had when the menu
started (the model blanks it at the first command, as the firmware changes
it), and the map the one the scan left, though a whole name fetched since
has gone over it in the window. Then RETURN boots the test disk.
The "menu stick left" runs (v0.2.12): the stick's right a page on, its left
a page back, and only on the first page's first entry back as B: in a
folder up a folder (one UP_DIR, and none from page 2; the model's directory
is a folder until then), at the top level nothing (no UP_DIR).
The "write-protected" runs: an image whose ATR header has the write-protect
flag (byte 15 bit 0) must be read-only, as on the cart: its status has bit 3,
its writes are answered $90 and their data isn't on the disk, and its reads
work; the other drive's image, without the flag, is still written.
The "corrupted" runs spoil a byte of one sector's data in the model, on its way to the 6502
or from it, once or every time: the trap's sums must catch it, and the data
be sent again or the command end with $8F. --games
The "reset button" runs (resetbutton.py) press the cart's reset button, which
resets only the cartridge, under a running program (resettest.asm as a disk
game, an XEX game and a cartridge game, with its code or its interrupt
routines in different places; X=Boot; the menu itself), then in most runs the
Atari's RESET: the menu must come back, on an 800 through the firmware's
reset sled, on an 800XL as before. Three controls with the model as the
firmware before the sled must fail. Two runs start with Remember and the
BASIC switch on: the button forgets both (the menu that comes back shows
neither), and R switches Remember on again; the printer switch is as it was
(two more start with it off). --games
adds boot disks of your own (*.atr in DIR): each runs for 25 seconds and
passes if every D1: command the trap handled succeeded (a few programs read
missing sectors on purpose) and leaves a picture of the screen in the run's
directory.
The "remember" runs: the model starts as the cart does after a power-on with
Remember on and something remembered (the menu's REMEMBER command, $0A, says
so once). The menu must show "Starting" and the item's name, send RESUME ($0B)
and go the way RETURN on that item would, with no key pressed: a cartridge (a
small test cartridge that must then run), an XEX (a small program the menu's
loader must load and run), two drives (the test disk as D1: must find the
data disk in D2:), one disk, X=Boot. With a file that is gone the menu must
show the cart's message and, after a key, list the directory, Remember still
on. With Remember on and nothing pending (after a watchdog reboot: a crash, a
UF2) it must list the directory and start nothing; and R in the menu must switch Remember
on and off ("REMEMBER" on the switch line). "printer off": Remember has the
printer switch off, and the menu must show that, a remembered disk print to
the real SIO bus, and a remembered X=Boot switch the cartridge off.
The "type list" runs (v0.3.5): the menu's first file is a 16K cartridge
image without a CAR header, and RETURN on it must list the types that fit
(OPEN_ITEM's answer 9; the model serves bigcart.h's names; v0.3.9: the
groups' rows) in the folder's place under the header "Select ROM/BIN type"
(row 5, inverse), the guess first and highlighted, " X=Boot Esc=Back" at the
help line's end. RETURN must start the guess, down and fire the second (the model
says which type ACTIVATE started); ESC, B and the stick's left (on the
list's first row) must bring the folder back (read again, no UP_DIR) and
start nothing. A model that lists the guess second must fail.
"""
import argparse
import glob
import itertools
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))	# tests/: mkdisktest.py
import formats  # noqa: E402
import mkatrtest  # noqa: E402
import resetbutton  # noqa: E402
import bank3  # noqa: E402
import reader  # noqa: E402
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


OPTION_BYTE = 0x06FF	# option_key_rom: the menu's CONSOL (4 = OPTION up, 0 = held)
STEP_BYTE = 0x06FE	# the harness's own count of the keys it has pressed


def option_key_rom(rom, d):
    """A copy of the ROM whose menu reads OPTION_BYTE instead of CONSOL for
    the OPTION key (check_option), with its labels: the harness taps OPTION by
    writing 4, then 0 there. (The byte is 0 after power-on: OPTION held from
    the start, which must not count as a tap.)"""
    os.makedirs(d, exist_ok=True)
    lab = rom_labels(rom)
    data = bytearray(open(rom, 'rb').read())
    at = lab['CHECK_OPTION.OPTKEY'] - 3 - 0xA000
    assert data[at:at + 3] == b'\xAD\x1F\xD0', 'lda CONSOL not before CHECK_OPTION.OPTKEY'
    data[at + 1:at + 3] = OPTION_BYTE.to_bytes(2, 'little')
    out = os.path.join(d, 'option-key.rom')
    open(out, 'wb').write(data)
    shutil.copy(os.path.splitext(rom)[0] + '.lab', os.path.splitext(out)[0] + '.lab')
    return out


def basic_menu_cmds(rom, d, key, tap=True, screen=None):
    """A menu run with the BASIC switch: with tap, OPTION up, then held (for
    option_key_rom's ROM), and once the menu has BASIC on (and has drawn the
    switch line again, before it comes back to the main loop), the screen is saved
    (basic.bin) and key pressed (a keyboard code: $0C RETURN, $16 X); without
    tap, the screen and the key at once. screen: the screen's address, if
    not a 48K machine's."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    step = lambda n, cond, cmd: 'bx -n "pc=$%04X and db($%04X)=%d%s" "%s; f %04X L1 %02X"' % (
        main, STEP_BYTE, n, ' and ' + cond if cond else '', cmd, STEP_BYTE, n + 1)
    press = '.writemem %s %04X L3C0; f 2fc L1 %02X' % (os.path.join(d, 'basic.bin'), screen or SCREEN, key)
    cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO']]
    if not tap:
        return cmds + [step(0, '', press)]
    return cmds + [step(0, 'db($%02X)=0' % lab['BASIC_ON'], 'f %04X L1 04' % OPTION_BYTE),
                   step(1, 'db($%02X)=4' % lab['OPTION_WAS'], 'f %04X L1 00' % OPTION_BYTE),
                   step(2, 'db($%02X)=1' % lab['BASIC_ON'], '.echo A8PC_BASIC_ON'),
                   step(3, '', press)]


def check_basic_menu(r, d, on, key_cmd, printer=True, started=None):
    """The menu's side of a BASIC run: the switch asked for at the start and
    (on) turned over once, "BASIC" on the switch line in inverse when it's on
    and in normal video when it's off (PRINTER as printer says), then key_cmd
    ($00 open and $24 mount, or $FE X=Boot). started: what the model must
    have reported as ATR mode's drives ([1], or [0] for X=Boot, if not given)."""
    p = []
    # (the trace's first line is the bus scan's command, $30, with whatever
    # A holds when the debugger gets to its first breakpoint's command; and
    # after key_cmd, in ATR mode, the start-up stub runs over the address)
    cmds = menu_commands(r['log'])[1:]
    if key_cmd in cmds:
        cmds = cmds[:len(cmds) - cmds[::-1].index(key_cmd)]
    # (the switch is asked for with Remember's command, $0A, when the menu starts)
    if cmds.count(0x0A) != 1 or cmds.count(0x09) != (1 if on else 0):
        p.append('menu commands %s: want $0A (asked) once and $09 (BASIC) %s'
                 % (' '.join('$%02X' % c for c in cmds), 'once: switched over' if on else 'never'))
    if key_cmd not in cmds or (0x09 in cmds and cmds.index(key_cmd) < len(cmds) - 1 - cmds[::-1].index(0x09)):
        p.append('menu commands %s: want $%02X after the BASIC commands' % (' '.join('$%02X' % c for c in cmds), key_cmd))
    path = os.path.join(d, 'basic.bin')
    if not os.path.exists(path):
        p.append('basic.bin not written')
    else:
        p += run_altirra.fixed_rows(open(path, 'rb').read(), on, printer, False)
    got = run_altirra.parse_reports(r['log'])['A8PC_ATRMODE']
    if started is None:
        started = [0 if key_cmd == 0xFE else 1]
    if got != started:
        p.append('the model started ATR mode with %s drives, want %s' % (got, started))
    return p


def check_xboot(r, basic_on, xl, mem='48K', printer=True):
    """X=Boot: ATR mode with no drives. Nothing came through the trap (the
    OS's boot went to the real SIO bus, where no drive answers), the trap is
    in VIMIRQ, and BASIC is as the switch says. printer: the printer switch
    (the trap's printer compare is $40, or $FF with it off)."""
    p = []
    if r['off']:
        p.append('the model switched the cartridge off')
    if r['pprn'] != (0x40 if printer else 0xFF):
        p.append('the trap\'s printer compare (pprn, as patched): %s, want $%02X'
                 % (r['pprn'], 0x40 if printer else 0xFF))
    if r['state'] != ('done' if basic_on else 'frames'):
        p.append('ended with "%s"' % r['state'])
    if r['all_commands']:
        p.append('%d commands came through the trap' % len(r['all_commands']))
    if r['drives'] != 0:
        p.append('drives (the trap\'s "cmp #", as patched): %s, want 0' % r['drives'])
    if not xl and not r['missed']:
        p.append('no D1: command on the real SIO bus (the OS\'s boot)')
    m = r['mem']
    if m is None:
        return p + ['no memory dump']
    ramtop = {'16K': 0x40, '48K': 0xC0, '64K': 0xC0}[mem]
    for what, got, exp in (('TRAMSZ', m[0x06], 1 if basic_on else 0),
                           ('RAMTOP', m[0x6A], min(ramtop, 0xA0) if basic_on else ramtop),
                           ('VIMIRQ high byte', m[0x217], 0xD5)) + ((('BASICF', m[0x3F8], 0 if basic_on else 1),) if xl else ()):
        if got != exp:
            p.append('%s: $%02X, want $%02X' % (what, got, exp))
    return p


def check_xboot_off(r, mem='48K'):
    """X=Boot on a 400/800 with the printer switched off and no BASIC to
    show: the cartridge has nothing to do and goes off. No ATR mode, no
    window; the OS cold started without a cartridge (all the RAM, its own
    IRQ handler, DOSINI not the trap's) and tried to boot from the real SIO
    bus."""
    p = []
    if r['state'] != 'frames':
        p.append('ended with "%s"' % r['state'])
    if r['off'] != [1]:
        p.append('the model reported "cartridge off" %s, want [1]' % r['off'])
    started = run_altirra.parse_reports(r['log'])['A8PC_ATRMODE']
    if started:
        p.append('the model started ATR mode (%s drives)' % started)
    if r['all_commands']:
        p.append('%d commands came through the trap' % len(r['all_commands']))
    if r['win'] is not None:
        p.append('the trap\'s window is at $D5xx')
    if not r['missed']:
        p.append('no D1: command on the real SIO bus (the OS\'s boot)')
    m = r['mem']
    if m is None:
        return p + ['no memory dump']
    ramtop = {'16K': 0x40, '48K': 0xC0}[mem]
    for what, got, exp in (('TRAMSZ', m[0x06], 0), ('RAMTOP', m[0x6A], ramtop)):
        if got != exp:
            p.append('%s: $%02X, want $%02X' % (what, got, exp))
    for what, got in (('VIMIRQ', m[0x217]), ('DOSINI', m[0x0D])):
        if got == 0xD5:
            p.append('%s points into $D5xx (the trap)' % what)
    return p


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


def check_basic_started(r, ramtop=0xA0):
    """A run that should end in BASIC after the boot (done_cond BASIC_STARTED)."""
    p = [] if r['state'] == 'done' else ['BASIC never started (%s)' % r['state']]
    m, res = r['mem'], r['res']
    if m is not None and res is not None:
        for what, got, exp in (('TRAMSZ', m[0x06], 1), ('RAMTOP', m[0x6A], ramtop),
                               ('DOSINI calls', res[24], 1), ('test disk passes', res[3], 0)):
            if got != exp:
                p.append('%s: $%02X, want $%02X' % (what, got, exp))
    if not r['commands'] or r['missed']:
        p.append('%d D1: commands through the trap, %d past it' % (len(r['commands']), r['missed']))
    return p


# in a cartridge's ROM once the boot's DOSINI has run (the boot clears page 6,
# which held the start-up stub)
# (and in ATR mode: the menu runs there too)
BASIC_STARTED = 'pc>=$A000 and pc<$C000 and db($0600)=0 and db($0618)!=0 and db($D5FC)=$41 and db($D5FD)=$38'
# X=Boot (no disk boots): the OS starts what's at $A000 in ATR mode, and that
# isn't the menu ROM (whose first byte is $AD, and whose init is at $A000 too)
XBOOT_BASIC_STARTED = 'pc=$A000 and db($A000)!=$AD and db($D5FC)=$41 and db($D5FD)=$38'


def menu_commands(log):
    """Commands the menu sent through wait_for_cart (the trace's "? @a+$C0000"),
    without the RAM probe's two ($31, $32: on a 400/800 the menu sends them
    after the scan, every time it starts; bank3.py checks them) and the
    banner's ($0E, 18 of them after the probe: the sim's bannertest and
    test_banner check them)."""
    out = []
    for line in log.splitlines():
        if line.startswith('@a+$C0000 = ') and '($' in line:
            cmd = int(line.rsplit('($', 1)[1][:-1], 16) & 0xFF
            # (the first line is the scan's, with whatever A holds by then: kept,
            # the callers drop it)
            if not out or cmd not in (0x31, 0x32, 0x0E):
                out.append(cmd)
    return out


def menu_cmds(rom):
    lab = rom_labels(rom)
    return ['bp -n $%04X "f 2fc L1 0c"' % lab['START.MAIN_LOOP'],	# RETURN on the first item
            # every command, where wait_for_cart and wait_for_cart_p meet (A = command)
            'bp -n $%04X "? @a+$C0000"' % lab.get('WFC_GO', lab['WAIT_FOR_CART'])]


# a name longer than the menu's line: as the list shows it (the firmware's
# menu_short_name) and whole
LONG_NAME = 'A8PicoCart test disk with a long name - Disk 1.atr'
SHORT_NAME = 'A8PicoCart test disk with a ~k 1.atr'	# 36 characters (NAME_WIDTH)
NAME_WIDTH = 36
SCREEN = 0x9C40	# graphics 0 on a 48K 800 with a cartridge at $A000
LIST_ROW = 5	# the list's first row (DIR_START_ROW): rows 5-21, 17 entries


class menu_names:
    """While this is open, the model's one menu file has these names: short as
    the list shows it, whole for GET_LONG_NAME (the lines marked NAMES in
    a8pc400.atdevice.in)."""
    def __init__(self, short, whole):
        assert len(short) <= NAME_WIDTH and len(whole) <= 217
        pattern = lambda text, size: ', '.join('$%02X' % b for b in text.encode('ascii').ljust(size, bytes(1)))
        self.lines = {'NAMES: short': 'Segment sname: { size: 38, init_pattern: [ %s ] };' % pattern(short, 38),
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
    GET_LONG_NAME commands in $D5E0), then INSERT (SHIFT and >: the drive is
    added; the model's $D5E1 = drives), CLEAR (SHIFT and <: removed; $D5E2 =
    REMOVE_DRIVE commands), '>' (added again), then RETURN. The screen is
    saved as the name's end shows, and after INSERT."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    at = lambda drives, removes: 'pc=$%04X and db($D5E0)>=2 and db($D5E1)=%d and db($D5E2)=%d' % (main, drives, removes)
    return ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bp -n $%04X ".writemem %s %04X L3C0"' % (lab['SCROLL_RESTORE.REDRAW'], os.path.join(d, 'scroll.bin'), SCREEN),
            'bx -n "%s" "f 2fc L1 77"' % at(0, 0),	# INSERT
            'bx -n "%s" ".writemem %s %04X L3C0; f 2fc L1 76"' % (at(1, 0), os.path.join(d, 'plus.bin'), SCREEN),	# CLEAR
            'bx -n "%s" "f 2fc L1 37"' % at(0, 1),	# '>'
            'bx -n "%s" "f 2fc L1 0c"' % at(1, 1)]	# RETURN


screen_codes = run_altirra.screen_codes


# the diagnostics run: the banner as the firmware writes it at power-on (22
# characters), a name whose whole form reaches over the scan's map in the
# window ($D560-$D587), and the '?' key (SHIFT and /)
BANNER = 'R37/25-44 138 e37 t200'
MAP_NAME = 'A name long enough to go over the map of the bus timing scan in the window, ' * 2 + 'Disk 1.atr'
MAP_SHORT = 'A name long enough to go ove~k 1.atr'
KEY_DIAG = 0x66


def banner_rom(rom, d):
    """A copy of the ROM with BANNER where the firmware writes its banner
    (show_status_in_menu): diag_text's first 22 characters, which must be
    blank in the ROM as built. (The model blanks them
    at the menu's first command: the menu must show the banner as it was
    when it started, as the firmware changes it with every command.)"""
    os.makedirs(d, exist_ok=True)
    data = bytearray(open(rom, 'rb').read())
    at = run_altirra.banner_offset(rom)
    assert at >= 0 and data[at:at + 22] == bytes(22), 'no 22 blanks at diag_text in the ROM'
    data[at:at + 22] = screen_codes(BANNER.ljust(22))
    out = os.path.join(d, 'banner.rom')
    open(out, 'wb').write(data)
    shutil.copy(os.path.splitext(rom)[0] + '.lab', os.path.splitext(out)[0] + '.lab')
    return out


def diag_cmds(rom, d):
    """The diagnostics run: once the whole name has been fetched (the model's
    $D5E0), the screen is saved (quiet.bin) and '?' pressed; with the
    diagnostics on (diag_on), saved again (shown.bin) and '?' pressed; with
    them off, saved (hidden.bin) and RETURN pressed. The harness's step is in
    STEP_BYTE."""
    lab = rom_labels(rom)
    at = lambda step, cond: 'pc=$%04X and db($%04X)=%d and %s' % (lab['START.MAIN_LOOP'], STEP_BYTE, step, cond)
    save = lambda name, key, step: '.writemem %s %04X L3C0; f 2fc L1 %02X; f %04X L1 %02X' % (
        os.path.join(d, name), SCREEN, key, STEP_BYTE, step)
    return ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bx -n "%s" "%s"' % (at(0, 'db($D5E0)>=1'), save('quiet.bin', KEY_DIAG, 1)),
            'bx -n "%s" "%s"' % (at(1, 'db($%02X)=1' % lab['DIAG_ON']), save('shown.bin', KEY_DIAG, 2)),
            # (the second '?' shows the RAM probe's line instead of the scan's map:
            # bank3.py checks that page; the third hides them)
            'bx -n "%s" "f 2fc L1 %02X; f %04X L1 03"' % (at(2, 'db($%02X)=2' % lab['DIAG_ON']), KEY_DIAG, STEP_BYTE),
            'bx -n "%s" "%s"' % (at(3, 'db($%02X)=0' % lab['DIAG_ON']), save('hidden.bin', 0x0C, 4))]


def check_diag(r, d):
    p = []
    cmds = menu_commands(r['log'])
    # a whole name fetched (after the scan: the trace's first line is its
    # command, see check_basic_menu), then open and mount
    want = [0x06, 0x00, 0x24]
    it = iter(cmds[1:])
    if not all(any(c == w for c in it) for w in want):
        p.append('menu commands %s: want, in this order, %s' % (' '.join('$%02X' % c for c in cmds),
                                                             ' '.join('$%02X' % c for c in want)))
    # rows 5 and 6: the list's first row (the file's name from column 4) and
    # its second (none: the model has one file); with '?' over them the
    # cartridge's banner and the credit, and the scan's map
    name = (bytes(4) + screen_codes(MAP_SHORT)).ljust(40, bytes(1))
    quiet = (name, bytes(40))
    shown = (screen_codes(BANNER.ljust(40)), screen_codes(run_altirra.SCAN_MAP))
    first = None
    for name, what, (row5, row6) in (('quiet.bin', 'at the start', quiet), ('shown.bin', 'after ?', shown),
                                     ('hidden.bin', 'after ? again', quiet)):
        path = os.path.join(d, name)
        if not os.path.exists(path):
            p.append('%s not written' % name)
            continue
        screen = open(path, 'rb').read()
        for y, exp in ((5, row5), (6, row6)):
            line = screen[y * 40:y * 40 + 40]
            if line != exp:
                p.append('row %d %s: %s, want %s' % (y, what, line.hex(' '), exp.hex(' ')))
        # nothing under the banner, the switch line (the printer on, as the
        # model starts) and the help line are there, and stay as they are;
        # so do the list's other rows (7-21: the model has one file)
        p += ['%s: %s' % (what, x) for x in run_altirra.fixed_rows(screen, False, True, False)]
        first = first or screen
        if screen[:200] != first[:200] or screen[280:] != first[280:] or any(screen[280:880]):
            p.append('rows 0-4, 7-21, 22 or 23 %s: changed' % what)
    return p


# ---- the list: 17 entries a page on rows 5-21, names of 36 characters, the
# drive list's ten disks, rows 5-6 under '?' (the cart's banner, the scan's
# map), the help line's end ("[Search results]" for a search's list) ----
LIST_FILES = 20		# the model's directory in the list run: two pages
LIST_NAME = 'A8PicoCart test disk, 36 chars a.atr'	# entry 0: a name as wide as the list
TAGS = ['D1:', 'D2:', 'D3:', 'D4:', ' 5:', ' 6:', ' 7:', ' 8:', ' 9:', ' 0:']
PM_AT, PM_SIZE = 0x0980, 0x280	# the missiles' and the four players' data (double-line resolution)
KEY = {'>': 0x37, '<': 0x36, '=': 0x0F, '-': 0x0E, 'ret': 0x0C, 'esc': 0x1C, 'b': 0x15, 'a': 0x3F, '?': 0x66,
       '*': 0x07, '+': 0x06, 'ctrl*': 0x87, 'ctrl+': 0x86}
STICK_BYTE = 0x06FC	# stick_rom: the menu's joystick, as bits that are 1 for a direction (4 left, 8 right)


def stick_rom(rom, d):
    """A copy of the ROM whose menu reads STICK_BYTE for port 1's joystick
    (read_joystick's "lda STICK0 / and STICK1 / and #$0F" becomes "lda
    STICK_BYTE / eor #$0F / and STICK1": 0, as RAM is after power-on, is the
    stick at rest; port 2's, at rest in Altirra, still counts), with its
    labels."""
    os.makedirs(d, exist_ok=True)
    data = bytearray(open(rom, 'rb').read())
    code = bytes([0xAD, 0x78, 0x02, 0x2D, 0x79, 0x02, 0x29, 0x0F])
    assert data.count(code) == 1, 'read_joystick: "lda STICK0 / and STICK1 / and #$0F" not found once in the ROM'
    at = data.index(code)
    data[at:at + 8] = bytes([0xAD, STICK_BYTE & 0xFF, STICK_BYTE >> 8, 0x49, 0x0F, 0x2D, 0x79, 0x02])
    out = os.path.join(d, 'stick.rom')
    open(out, 'wb').write(data)
    shutil.copy(os.path.splitext(rom)[0] + '.lab', os.path.splitext(out)[0] + '.lab')
    return out


def stick_back_cmds(rom, folder):
    """The stick's right and left (stick_rom), each when the menu's main loop
    comes round with the list where the move before should have left it: a
    page on; left: a page back (in a folder too); let go; left again on the
    first page's first entry: in a folder up a folder as B does (UP_DIR,
    then the list again at the top level), at the top level nothing; let go.
    Returns the debugger commands and the condition for "done"."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    at = lambda top: 'db($%02X)=%d and db($%02X)=%d' % (lab['TOP_ITEM'], top, lab['CUR_ITEM'], top)
    stick = lambda v: 'f %04X L1 %02X' % (STICK_BYTE, v)
    folder_still = ' and db($%02X)%s0' % (lab['BACK_OK'], '>' if folder else '=')	# (the first left didn't go up)
    steps = [(at(0), stick(8)), (at(17), stick(4)), (at(0) + folder_still, stick(0)), (at(0) + folder_still, stick(4)),
             (at(0), stick(0))]
    cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO']]
    for i, (cond, do) in enumerate(steps):
        cmds.append('bx -n "pc=$%04X and db($%04X)=%d and %s" "%s; f %04X L1 %02X"' % (main, STEP_BYTE, i, cond, do, STEP_BYTE, i + 1))
    return cmds, 'pc=$%04X and db($%04X)=%d' % (main, STEP_BYTE, len(steps))


def saver_cmds(rom):
    """The menu's screen saver: a page on and two down; the OS's count of idle time (ATRACT, 256 fields a step) near its
    end, and the stick's move clears it; near its end again: the command, the model's error, RETURN, and the list with the
    bar where it was. Then a search's list (mode 1), idle past the end: no command."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    at = lambda top, cur, savers: 'db($%02X)=%d and db($%02X)=%d and db($D5E3)=%d' % (lab['TOP_ITEM'], top, lab['CUR_ITEM'], cur, savers)
    stick = lambda v: 'f %04X L1 %02X' % (STICK_BYTE, v)
    idle = lambda v: 'f 4D L1 %02X' % v
    steps = [(at(0, 0, 0), stick(8)), (at(17, 17, 0), stick(2)), (at(17, 18, 0), idle(27)),
             (at(17, 19, 0) + ' and db($4D)=0', stick(0) + '; ' + idle(27)),
             (at(17, 19, 1), 'f %02X L1 01; %s' % (lab['SEARCH_RESULTS_MODE'], idle(27)))]
    cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bx -n "pc=$%04X" "f 2fc L1 0c"' % (lab['WAIT_KEY'] + 5)]
    for i, (cond, do) in enumerate(steps):
        cmds.append('bx -n "pc=$%04X and db($%04X)=%d and %s" "%s; f %04X L1 %02X"' % (main, STEP_BYTE, i, cond, do, STEP_BYTE, i + 1))
    return cmds, 'pc=$%04X and db($%04X)=%d and db($4D)=29' % (main, STEP_BYTE, len(steps))


def list_name(n):
    return LIST_NAME if n == 0 else 'DISK2.ATR' if n == 1 else 'FILE%02d.ATR' % n


def list_row(n, tag=''):
    """A row of the list as the screen has it: the tag in inverse in columns
    0-2 (or nothing), the name from column 4."""
    return ((screen_codes(tag, True) if tag else bytes(3)) + bytes(1) + screen_codes(list_name(n))).ljust(40, bytes(1))


def list_page(top, disks):
    """Rows 5-21 with entries top.. of the model's directory, the first
    `disks` entries being the drive list's."""
    rows = b''
    for n in range(top, top + 17):
        rows += list_row(n, TAGS[n] if n < disks else '') if n < LIST_FILES else bytes(40)
    return rows


def tag_control_rom(rom, d):
    """A copy of the ROM whose list reads its tags from $D522, where they were
    before the names grew to 34 and 36 characters: the control for the list run."""
    os.makedirs(d, exist_ok=True)
    data = bytearray(open(rom, 'rb').read())
    code = bytes([0xA9, 0x28, 0x85, 0x96, 0xA9, 0xD5, 0x85, 0x97])	# mwa #ENTRY_TAG text_out_ptr
    assert data.count(code) == 1, 'output_entry\'s "mwa #$D528 text_out_ptr" not found once in the ROM'
    data[data.index(code) + 1] = 0x22
    out = os.path.join(d, 'tagcontrol.rom')
    open(out, 'wb').write(data)
    shutil.copy(os.path.splitext(rom)[0] + '.lab', os.path.splitext(out)[0] + '.lab')
    return out


def list_cmds(rom, d):
    """The list run's keys, one step each time the menu's main loop (or the
    search box's key loop) comes round with the menu where the last key
    should have left it; STEP_BYTE counts the steps, and the run is done at
    the last. Screens (and the cursor's player/missile data) are saved on the
    way. Returns the debugger commands and the condition for "done"."""
    lab = rom_labels(rom)
    main, box = lab['START.MAIN_LOOP'], lab['GET_SEARCH_STRING.LOOP']
    zp = lambda name, v: 'db($%02X)=%d' % (lab[name], v)
    steps = []	# (pc, condition, commands)
    key = lambda k: 'f 2fc L1 %02X' % KEY[k]
    save = lambda name: '.writemem %s %04X L3C0; .writemem %s %04X L%X' % (
        os.path.join(d, name + '.bin'), SCREEN, os.path.join(d, name + '.pm'), PM_AT, PM_SIZE)
    at = lambda item, drives, top=0: '%s and %s and %s and db($D5E1)=%d' % (
        zp('CUR_ITEM', item), zp('TOP_ITEM', top), zp('SEARCH_RESULTS_MODE', 0), drives)
    # '>' on each of the first ten entries, going down: D1: to D4:, 5 to 9, 0
    for n in range(10):
        steps.append((main, at(n, n), key('>')))
        steps.append((main, at(n, n + 1), key('=')))
    # an eleventh isn't taken
    steps.append((main, at(10, 10), key('>')))
    steps.append((main, at(10, 10), save('tags') + '; ' + key('=')))
    # down to the page's last row, and on to the second page; its end; back up
    for n in range(11, 16):
        steps.append((main, at(n, 10), key('=')))
    steps.append((main, at(16, 10), save('last') + '; ' + key('=')))
    steps.append((main, at(17, 10, 17), save('page2') + '; ' + key('=')))
    steps.append((main, at(18, 10, 17), key('=')))
    steps.append((main, at(19, 10, 17), key('=')))	# (the last entry: down does nothing)
    steps.append((main, at(19, 10, 17), save('end') + '; ' + key('-')))
    steps.append((main, at(18, 10, 17), key('-')))
    steps.append((main, at(17, 10, 17), key('-')))
    # '<': the tenth disk goes
    steps.append((main, at(16, 10), save('back') + '; ' + key('<')))
    # '?': the scan's map over the list's first row, then the RAM probe's
    # line (bank 3 RAM: '?' has three steps since its merge), and off again:
    # the list's first row back
    steps.append((main, at(16, 9), save('removed') + '; ' + key('?')))
    steps.append((main, at(16, 9) + ' and ' + zp('DIAG_ON', 1), save('diag') + '; ' + key('?')))
    steps.append((main, at(16, 9) + ' and ' + zp('DIAG_ON', 2), key('?')))
    # ESC, "a", RETURN: a search's list, "[Search results]" on the help line; '?' there too
    steps.append((main, at(16, 9) + ' and ' + zp('DIAG_ON', 0), save('hidden') + '; ' + key('esc')))
    steps.append((box, zp('SEARCH_TEXT_LEN', 0), save('box') + '; ' + key('a')))
    steps.append((box, zp('SEARCH_TEXT_LEN', 1), key('ret')))
    found = '%s and %s and ' % (zp('SEARCH_RESULTS_MODE', 1), zp('CUR_ITEM', 0))
    steps.append((main, found + zp('DIAG_ON', 0), save('search') + '; ' + key('?')))
    steps.append((main, found + zp('DIAG_ON', 1), save('searchdiag') + '; ' + key('?')))
    steps.append((main, found + zp('DIAG_ON', 2), key('?')))
    steps.append((main, found + zp('DIAG_ON', 0), save('search2') + '; ' + key('b')))
    # B: the directory again, the credit back
    steps.append((main, at(0, 9), save('after') + '; ' + key('*')))
    # a page on and back: '*' (the highlight keeps its row), '*' on the last
    # page (to the last entry), '+' (back, the same row), '+' on the first
    # page (to the first entry); the same with CTRL (cursor right and left),
    # and with the stick (stick_rom: right, left)
    steps.append((main, at(17, 9, 17), save('pgfwd') + '; ' + key('*')))
    steps.append((main, at(19, 9, 17), save('pglast') + '; ' + key('+')))
    steps.append((main, at(2, 9, 0), save('pgback') + '; ' + key('+')))
    steps.append((main, at(0, 9, 0), key('ctrl*')))
    steps.append((main, at(17, 9, 17), key('ctrl+')))
    stick = lambda v: 'f %04X L1 %02X' % (STICK_BYTE, v)
    steps.append((main, at(0, 9, 0), stick(8)))
    steps.append((main, at(17, 9, 17), stick(4)))
    steps.append((main, at(0, 9, 0), stick(0) + '; ' + save('pgend')))
    cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO']]
    for i, (pc, cond, do) in enumerate(steps):
        cmds.append('bx -n "pc=$%04X and db($%04X)=%d and %s" "%s; f %04X L1 %02X"' % (pc, STEP_BYTE, i, cond, do, STEP_BYTE, i + 1))
    return cmds, 'pc=$%04X and db($%04X)=%d' % (main, STEP_BYTE, len(steps))


def check_list(r, d):
    """Problems with the list run: each saved screen's rows 4 to 21, the fixed
    rows, the cursor's bar, and the commands sent."""
    p = []
    if r['state'] != 'done':
        p.append('the keys didn\'t get to their end (%s): step %s' % (r['state'], r['mem'][STEP_BYTE] if r['mem'] else '?'))
    cmds = menu_commands(r['log'])
    if cmds.count(0x07) != 11 or cmds.count(0x08) != 1 or cmds.count(0x05) != 1:
        p.append('menu commands: %d ADD_DRIVE, %d REMOVE_DRIVE, %d SEARCH; want 11, 1, 1'
                 % (cmds.count(0x07), cmds.count(0x08), cmds.count(0x05)))
    diag5 = bytes(40)	# ('?': the model's ROM has no diagnostic line: blanks)
    scan = screen_codes(run_altirra.SCAN_MAP)
    # what, a search's list ("[Search results]" at the help line's end), '?'
    # (rows 5-6: the cart's banner and the credit, the scan's map), rows
    # 5-21, the highlighted row (None: no cursor)
    want = (('tags', False, False, list_page(0, 10), 15), ('last', False, False, list_page(0, 10), 21),
            ('page2', False, False, list_page(17, 10), 5), ('end', False, False, list_page(17, 10), 7),
            ('back', False, False, list_page(0, 10), 21), ('removed', False, False, list_page(0, 9), 21),
            ('diag', False, True, list_page(0, 9), 21), ('hidden', False, False, list_page(0, 9), 21),
            ('box', False, False, None, None),
            ('search', True, False, list_page(0, 9), 5), ('searchdiag', True, True, list_page(0, 9), 5),
            ('search2', True, False, list_page(0, 9), 5), ('after', False, False, list_page(0, 9), 5),
            ('pgfwd', False, False, list_page(17, 9), 5), ('pglast', False, False, list_page(17, 9), 7),
            ('pgback', False, False, list_page(0, 9), 7), ('pgend', False, False, list_page(0, 9), 5))
    for name, search, diag, rows, bar in want:
        path = os.path.join(d, name + '.bin')
        if not os.path.exists(path) or not os.path.exists(os.path.join(d, name + '.pm')):
            p.append('%s.bin or %s.pm not written' % (name, name))
            continue
        screen = open(path, 'rb').read()
        p += ['%s: %s' % (name, x) for x in run_altirra.fixed_rows(screen, False, True, False, search=search)]
        if diag and (screen[200:240] != diag5 or screen[240:280] != scan):
            p.append('%s: rows 5-6: %s, want the cart\'s banner and the credit, then the scan\'s map' % (name, screen[200:280].hex(' ')))
        if rows is None:	# the search box: "Search:" on row 9, the list's other rows as they were
            if screen_codes('Search:') not in screen[9 * 40:10 * 40]:
                p.append('%s: row 9: %s, want the search box' % (name, screen[360:400].hex(' ')))
            got, exp = screen[200:320] + screen[440:880], list_page(0, 9)[:120] + list_page(0, 9)[240:]
            if got != exp:
                p.append('%s: rows 5-7 and 11-21 aren\'t the list' % name)
        else:
            for y in range(2 if diag else 0, 17):
                got, exp = screen[(5 + y) * 40:(6 + y) * 40], rows[y * 40:(y + 1) * 40]
                if got != exp:
                    p.append('%s: row %d: %s, want %s' % (name, 5 + y, got.hex(' '), exp.hex(' ')))
                    break
        if bar is not None and not bar_on(os.path.join(d, name + '.pm'), bar):
            p.append('%s: the cursor\'s players and missile aren\'t a bar on row %d alone' % (name, bar))
    return p


def bar_on(path, bar, rows=1):
    """The cursor's player/missile data saved at path (PM_AT, PM_SIZE) is a
    bar on screen rows bar to bar + rows - 1 alone: four scan lines a row of
    players 0-3 and missiles 0 and 1 (from byte 23: before it the banner's
    star, player 3)."""
    pm = bytearray(open(path, 'rb').read())
    for at in range(0, PM_SIZE, 128):
        pm[at:at + 23] = bytes(23)
    exp = bytearray(PM_SIZE)
    y, h = 0x0C + 4 * (bar + 1), 4 * rows
    exp[y:y + h] = b'\x0f' * h
    for player in range(4):
        exp[128 * (player + 1) + y:128 * (player + 1) + y + h] = b'\xFF' * h
    return pm == exp


# ---- the type list (docs/superpowers/specs/2026-12-18-cart-type-pick-design.md): the menu's first file a 16K
# cartridge image without a CAR header (the model's PICK) ----
# a headerless 16K on an 800 (no right slot cartridge) or an XL/XE, its lines (v0.3.10: a line a type, a group's lines
# together): the guess's group (bigcart_guess: 26, Standard and MegaCart 16K's group, v0.3.9: its lines 2 and 26) first,
# then bigcart_types[]'s other 16K groups in its order (v0.3.25: the most common first; test_bigcart.c checks the firmware's lines); the names and the
# groups are bigcart.h's
PICK_16K = (2, 26, 40, 15, 3, 45, 105, 200)	# (v0.3.23: "Atari 2600" the last)
PICK_LABEL = ' X=Boot Esc=Back'		# the help line's end with the list (show_diag)
PICK_HEAD = 'Select ROM/BIN type'	# ... and its header, row 5 (LIST_ROW) from column 4, in inverse: the names from row 6
PICK_FILES = ('GAME16K.ROM', 'DISK2.ATR', 'FILE02.ATR')	# the folder: the model's entries 0 (menu_names), 1, 2


def pick_cmds(rom, d, how):
    """The type list run's keys, one step each time the menu's main loop comes round where the key before should
    have left it: RETURN on the folder's first file; in the list (search_results_mode 2, the highlight on its first
    line) the screen and the cursor's player/missile data saved (pick), then how: 'ret' RETURN; 'esc' ESC, 'b' B or
    'left' the stick's left (reader.joystick_rom's STICK_BYTE, let go once back), and in the folder again (mode 0,
    the first row) saved again (back); 'fire' down, saved again (pick2, the second group's line, 2), then fire
    (reader.joystick_rom's TRIG_BYTE); 'up' down, saved (pick2), up (into the first group's last line: the bar
    goes to its first, 0), saved again (pick3), then RETURN; 'vcs' a page on (the last line, "Atari
    2600"), saved (pick2), RETURN. Returns the commands and the condition for "done":
    the cartridge running (RETURN, fire, up, vcs) or the last step."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    at = lambda mode, item: 'db($%02X)=%d and db($%02X)=%d' % (lab['SEARCH_RESULTS_MODE'], mode, lab['CUR_ITEM'], item)
    save = lambda name: '.writemem %s %04X L3C0; .writemem %s %04X L%X' % (
        os.path.join(d, name + '.bin'), SCREEN, os.path.join(d, name + '.pm'), PM_AT, PM_SIZE)
    key = lambda k: 'f 2fc L1 %02X' % KEY[k]
    stick = lambda v: 'f %04X L1 %02X' % (reader.STICK_BYTE, v)	# (STICK0: a bit 0 = that way, 4 left)
    steps = [(at(0, 0), key('ret')), (at(2, 0), save('pick') + '; ' + (key('=') if how in ('fire', 'up') else key('*') if how == 'vcs' else stick(0x0B) if how == 'left' else key(how)))]
    if how == 'fire':
        steps.append((at(2, 2), save('pick2') + '; f %04X L1 00' % reader.TRIG_BYTE))
    elif how == 'up':
        steps += [(at(2, 2), save('pick2') + '; ' + key('-')), (at(2, 0), save('pick3') + '; ' + key('ret'))]
    elif how == 'vcs':
        steps.append((at(2, len(PICK_16K) - 1), save('pick2') + '; ' + key('ret')))
    elif how != 'ret':
        steps.append((at(0, 0), save('back') + ('; ' + stick(0x0F) if how == 'left' else '')))
    cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO']]
    if how in ('fire', 'left'):	# the stick at rest, fire up (when the menu starts: the OS has cleared RAM by then)
        cmds.append('bp -n $%04X "f %04X L1 0F; f %04X L1 01"' % (lab['START'], reader.STICK_BYTE, reader.TRIG_BYTE))
    for i, (cond, do) in enumerate(steps):
        cmds.append('bx -n "pc=$%04X and db($%04X)=%d and %s" "%s; f %04X L1 %02X"' % (main, STEP_BYTE, i, cond, do, STEP_BYTE, i + 1))
    return cmds, CART_STARTED if how in ('ret', 'fire', 'up', 'vcs') else 'pc=$%04X and db($%04X)=%d' % (main, STEP_BYTE, len(steps))


def check_pick(r, d, how):
    """The type list run's problems: the list's screen (pick; pick2 after down; pick3 after up) has PICK_HEAD on
    row 5 and PICK_16K's names on rows 6 on in its order, the guess's group first, nothing below them, the cursor's
    bar over the highlighted group's lines (6-7, the guess's two; after down 8 alone, the next group's; after up 6-7
    again), PICK_LABEL at the help line's end; RETURN starts the guess, fire the second group (the model's
    A8PC_PICK: a group's row, the test cartridge runs), "Atari 2600" barred alone (pick2) its own number;
    ESC, B and the stick's left bring the folder back (back: its names, the help line's own end, the bar on its first row; the
    directory read again without UP_DIR) and start nothing (no ACTIVATE). The menu's commands from the first
    OPEN_ITEM on are exactly those."""
    p = []
    names, groups = run_altirra.bigcart_names(), run_altirra.bigcart_groups()
    text = lambda b: ''.join(chr(v + 32 if v < 64 else v - 64 if v < 96 else v) for v in (c & 0x7F for c in b)).rstrip()
    start = how in ('ret', 'fire', 'up', 'vcs')
    want = [('pick', [names[t] for t in PICK_16K], PICK_LABEL, LIST_ROW + 1, 2)]
    if how in ('fire', 'up'):
        want.append(('pick2', want[0][1], PICK_LABEL, LIST_ROW + 3, 1))
    if how == 'vcs':
        want.append(('pick2', want[0][1], PICK_LABEL, LIST_ROW + len(PICK_16K), 1))
    if how == 'up':
        want.append(('pick3', want[0][1], PICK_LABEL, LIST_ROW + 1, 2))
    if not start:
        want.append(('back', PICK_FILES, False, LIST_ROW, 1))
    for f, texts, label, bar, bars in want:
        path = os.path.join(d, f + '.bin')
        if not os.path.exists(path):
            p.append('%s.bin not written' % f)
            continue
        screen = open(path, 'rb').read()
        p += ['%s: %s' % (f, x) for x in run_altirra.fixed_rows(screen, False, True, False, search=label)]
        rows = ([bytes(4) + screen_codes(PICK_HEAD, True)] if label else []) + [bytes(4) + screen_codes(t) for t in texts]
        for y in range(17):
            exp = (rows[y] if y < len(rows) else b'').ljust(40, bytes(1))
            got = screen[(LIST_ROW + y) * 40:(LIST_ROW + y + 1) * 40]
            if got != exp:
                p.append('%s: row %d: "%s", want "%s"%s' % (f, LIST_ROW + y, text(got), text(exp),
                                                         ' (the header, in inverse)' if label and y == 0 else
                                                         ' (the guess first)' if label and y == 1 else ''))
                break
        if not bar_on(os.path.join(d, f + '.pm'), bar, bars):
            p.append('%s: the cursor\'s players and missile aren\'t a bar on rows %d-%d alone' % (f, bar, bar + bars - 1))
    got = run_altirra.parse_reports(r['log'])
    exp = [200 if how == 'vcs' else groups[PICK_16K[2 if how == 'fire' else 0]]] if start else []
    if got['A8PC_PICK'] != exp or got['A8PC_CART'] != [1] * start or got['A8PC_ACTIVATE'] != [1] * start:
        p.append('the model started types %s (A8PC_CART %s, ACTIVATE with sel %s), want %s'
                 % (got['A8PC_PICK'], got['A8PC_CART'], got['A8PC_ACTIVATE'], exp))
    p += check_marker(r, b'CART') if start else [] if r['state'] == 'done' else ['the folder never came back (%s)' % r['state']]
    # (ACTIVATE goes from the reboot stub, not through wait_for_cart: the model's report above)
    sent = [c for c in menu_commands(r['log'])[1:] if c != 0x06]	# (GET_LONG_NAME: the scroll's, when it likes)
    sent = sent[sent.index(0x00):] if 0x00 in sent else sent
    exp = [0x00] + [0x02] * len(PICK_16K) + ([0x00] if start else [0x01] + [0x02] * len(PICK_FILES))
    if sent != exp:
        p.append('menu commands from OPEN_ITEM on: %s, want %s' % (' '.join('$%02X' % c for c in sent),
                                                                   ' '.join('$%02X' % c for c in exp)))
    return p


# ---- the quick test disks (tests/mkdisktest.py): a drive list of five and of
# ten, the swap key taking D1: through all of them, D2:-D4: as they are ----
DT_KEYS = 0x06FD	# the trap's CONSOL in these runs (swap_key_rom): 7 no key, 5 SELECT held
DT_RES = 0x0600	# the test disk's results (disktest.asm): the disks in D1:-D4:, ..., the set's size at +8


def disktest_cmds(lab_path, d, count):
    """Keys for the test disk, one each time it waits for a key (WAITKEY):
    for each disk of the list, a key with SELECT up (D1: must not change),
    then one with SELECT held (D1: must have the next disk), and at the end
    one more with SELECT still held (no second swap). Before each key the
    results and the screen are saved (dtNN.res, dtNN.scr). Returns the
    commands, the "done" condition and the disk D1: must have at each save."""
    lab = {}
    for line in open(lab_path):
        parts = line.split()
        if len(parts) == 3 and parts[0] == '00':
            lab[parts[2]] = int(parts[1], 16)
    wait = lab['WAITKEY']
    want, keys = [1], []
    for n in range(1, count + 1):
        keys.append(7)			# SELECT up: as it was
        want.append(n)
        keys.append(5)			# SELECT held: the next disk, disk 1 after the last
        want.append(n % count + 1)
    keys.append(5)				# still held: no second swap
    want.append(1)
    cmds = ['f %04X L1 07' % DT_KEYS]
    for i in range(len(want)):
        save = '.writemem %s %04X L10; .writemem %s (dw($58)) LF0' % (
            os.path.join(d, 'dt%02d.res' % i), DT_RES, os.path.join(d, 'dt%02d.scr' % i))
        press = '; f %04X L1 %02X; f 2fc L1 21' % (DT_KEYS, keys[i]) if i < len(keys) else ''	# (the space bar)
        cmds.append('bx -n "pc=$%04X and db($%04X)=%d" "%s%s; f %04X L1 %02X"' % (wait, STEP_BYTE, i, save, press, STEP_BYTE, i + 1))
    return cmds, 'pc=$%04X and db($%04X)=%d' % (wait, STEP_BYTE, len(want)), want


def check_disktest(r, d, count, want):
    p = []
    if r['state'] != 'done':
        p.append('the keys didn\'t get to their end (%s)' % r['state'])
    if r['drives'] != min(count, 4):
        p.append('the trap passes %s drives on, want %d' % (r['drives'], min(count, 4)))
    if r['swaps'] != count:
        p.append('the model swapped %d times, want %d' % (r['swaps'], count))
    if r['missed']:
        p.append('%d D1: commands went to the real SIO bus, past the trap' % r['missed'])
    gr2 = lambda text, colour: bytes(((c - 32) & 63) | colour for c in text.encode('ascii'))
    for i, disk in enumerate(want):
        res, scr = os.path.join(d, 'dt%02d.res' % i), os.path.join(d, 'dt%02d.scr' % i)
        if not os.path.exists(res) or not os.path.exists(scr):
            p.append('dt%02d.res or .scr not written' % i)
            break
        res, scr = open(res, 'rb').read(), open(scr, 'rb').read()
        ids = [disk] + [n if n <= count else 0 for n in (2, 3, 4)]
        if list(res[0:4]) != ids or res[8] != count or res[9] != i:
            p.append('read %d: D1:-D4: have disks %s of %d (read %d), want %s of %d'
                     % (i, list(res[0:4]), res[8], res[9], ids, count))
        # the screen says so: rows 2, 4, 5, 6 from column 4, the count on row 8
        rows = {2: gr2('D1:', 0x40) + bytes(1) + gr2('DISK %02d OF %02d' % (disk, count), 0x40),
                8: gr2('READS', 0x80) + bytes(1) + gr2('%03d' % i, 0x80)}
        for n, row in ((2, 4), (3, 5), (4, 6)):
            rows[row] = gr2('D%d:' % n, 0) + bytes(1) + (gr2('DISK %02d' % n, 0) if n <= count else gr2('NO DRIVE', 0xC0))
        for row, exp in rows.items():
            got = scr[row * 20:row * 20 + 20]
            if got != exp.ljust(20, bytes(1)):
                p.append('read %d: screen row %d: %s, want %s' % (i, row, got.hex(' '), exp.ljust(20, bytes(1)).hex(' ')))
                break
    return p


def protected_copy(src, dst):
    """A copy of an ATR with the header's write-protect flag set."""
    data = bytearray(open(src, 'rb').read())
    data[15] |= 1
    open(dst, 'wb').write(data)
    return dst


def check_protected(r, d2):
    """A test disk run with a write-protected image: D1:'s (one drive; d2
    False) or D2:'s (two drives, D1:'s isn't; d2 True). The protected
    drive's status byte 0 has bit 3 and its writes get $90; the test disk
    reports each (code 3 or 13) and that the data isn't on the disk (5, 14;
    D2:'s codes are $20 more), and nothing else: the reads work, and the
    other drive is written."""
    res = r['res']
    if r['state'] != 'done' or res is None:
        return ['did not finish (%s)' % r['state']]
    p = []
    codes = b'\x23\x25' if d2 else b'\x03\x05\x0d\x0e'
    for n in (1, 2):
        got = bytes(res[32 * n:32 * n + min(res[3 + n], 32)])
        if res[3] != 2 or got != codes:
            p.append('pass %d of %d: failure codes "%s", want "%s"' % (n, res[3], got.hex(' '), codes.hex(' ')))
    if res[8] != (0 if d2 else 0x08):
        p.append('D1: status byte 0: $%02X, want $%02X' % (res[8], 0 if d2 else 0x08))
    if d2 and res[31] != 0x28:
        p.append('D2: status byte 0: $%02X, want $28' % res[31])
    prot = 0x32 if d2 else 0x31
    count = mkatrtest.FORMATS['sd'][0]
    refused = written = 0
    for c in r['all_commands']:
        if c[0] not in (0x31, 0x32):
            continue
        write = c[1] in (0x50, 0x57)
        nak = c[0] == 0x31 and c[1] == 0x52 and c[2] in (0, count + 1)	# the disk tries these
        want = 0x90 if write and c[0] == prot else (0x8B if nak else 1)
        if c[3] != want:
            p.append('device $%02X cmd $%02X sector %d -> $%02X, want $%02X' % (c + (want,)))
        refused += write and c[0] == prot
        written += write and c[0] != prot
    # per pass: D1: is written twice, D2: once
    if (refused, written) != ((2, 4) if d2 else (4, 0)):
        p.append('%d writes to the protected drive, %d to the other: want %s' % (refused, written,
                                                                                 '2, 4' if d2 else '4, 0'))
    if r['missed']:
        p.append('%d D1: commands went to the real SIO bus, past the trap' % r['missed'])
    return p


# Remember: what the menu shows, and the two things the model can start
REMEMBER_NAME = 'REMEMBERED ITEM'	# the model's name for what it remembers (rname)
CART_STARTED = 'pc=$A014 and db($A000)=$A9 and db($0600)=$43 and db($0603)=$54'
XEX_STARTED = 'pc=$3014 and db($0600)=$58 and db($0603)=$21'


def test_cart(path):
    """An 8K cartridge that writes "CART" to $0600 and stays at $A014 (start
    $A000, init an RTS at $A020, flags $04: start the cartridge, no disk
    boot)."""
    data = bytearray(b'\xFF' * 8192)
    code = b''.join(b'\xA9' + bytes([c]) + b'\x8D' + bytes([i]) + b'\x06' for i, c in enumerate(b'CART')) + b'\x4C\x14\xA0'
    data[0:len(code)] = code
    data[0x20] = 0x60
    data[0x1FFA:0x2000] = bytes([0x00, 0xA0, 0x00, 0x04, 0x20, 0xA0])
    open(path, 'wb').write(data)
    return path


def test_xex(path):
    """An XEX that writes "XEX!" to $0600 and stays at $3014 (one segment at
    $3000, and the run address)."""
    code = b''.join(b'\xA9' + bytes([c]) + b'\x8D' + bytes([i]) + b'\x06' for i, c in enumerate(b'XEX!')) + b'\x4C\x14\x30'
    end = 0x3000 + len(code) - 1
    open(path, 'wb').write(b'\xFF\xFF\x00\x30' + end.to_bytes(2, 'little') + code + b'\xE0\x02\xE1\x02\x00\x30')
    return path


BIG_STARTED = 'pc=$0667 and db($0600)=$42 and db($0603)=$21'


def test_big_cart(path):
    """A banked cartridge for the model's big cart (four 8K banks, switched as
    an Atarimax's: an access to $D500+n maps bank n, to $D580 takes the
    cartridge off; it starts in the last). Each bank has its number + $B0 at
    $A000. The start code, in bank 3, copies a routine to $0620 and runs it
    there: it maps banks 0 to 3 and keeps each one's first byte ($0610-$0613),
    takes the cartridge off and reads $A000 ($0614), maps bank 3 again
    ($0615), writes "BIG!" to $0600 and stays at $0667."""
    routine = bytes([
        0xA2, 0x00,              # 0620 LDX #0
        0xBD, 0x00, 0xD5,        # 0622 LDA $D500,X
        0xAD, 0x00, 0xA0,        # 0625 LDA $A000
        0x9D, 0x10, 0x06,        # 0628 STA $0610,X
        0xE8, 0xE0, 0x04,        # 062B INX; CPX #4
        0xD0, 0xF2,              # 062E BNE $0622
        0x8D, 0x80, 0xD5,        # 0630 STA $D580 (a write this time)
        0xAD, 0x00, 0xA0, 0x8D, 0x14, 0x06,   # 0633 LDA $A000; STA $0614
        0xAD, 0x03, 0xD5,        # 0639 LDA $D503
        0xAD, 0x00, 0xA0, 0x8D, 0x15, 0x06,   # 063C LDA $A000; STA $0615
    ]) + b''.join(b'\xA9' + bytes([c]) + b'\x8D' + bytes([i]) + b'\x06' for i, c in enumerate(b'BIG!'))
    stay = 0x0620 + len(routine)
    routine += bytes([0xEA] * (0x0667 - stay)) + b'\x4C\x67\x06'
    data = bytearray(b'\xFF' * 32768)
    for bank in range(4):
        data[bank * 8192] = 0xB0 + bank
    b3 = 3 * 8192
    start = bytes([0xA2, 0x00,                    # A010 LDX #0
                   0xBD, 0x40, 0xA0,              # A012 LDA $A040,X
                   0x9D, 0x20, 0x06,              # A015 STA $0620,X
                   0xE8, 0xE0, len(routine),      # A018 INX; CPX #len
                   0xD0, 0xF5,                    # A01B BNE $A012
                   0x4C, 0x20, 0x06])             # A01D JMP $0620
    data[b3 + 0x10:b3 + 0x10 + len(start)] = start
    data[b3 + 0x30] = 0x60                        # A030 the init: RTS
    data[b3 + 0x40:b3 + 0x40 + len(routine)] = routine
    data[b3 + 0x1FFA:b3 + 0x2000] = bytes([0x10, 0xA0, 0x00, 0x04, 0x30, 0xA0])
    open(path, 'wb').write(data)
    return path


def remember_cmds(rom, d):
    """A Remember run: the menu's commands, and the screen as the menu sends
    RESUME (auto.bin)."""
    lab = rom_labels(rom)
    return ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bp -n $%04X ".writemem %s %04X L3C0"' % (lab['START.AUTO_START'], os.path.join(d, 'auto.bin'), SCREEN)]


def screen_row(d, name, y, p):
    path = os.path.join(d, name)
    if not os.path.exists(path):
        p.append('%s not written' % name)
        return None
    return open(path, 'rb').read()[y * 40:y * 40 + 40]


def check_remember(r, d, want_cmds, started=True, printer=True, **reports):
    """A Remember run's menu side: the commands it sent (after the bus scan's)
    start with want_cmds; started: "Starting" and the item's name were on the
    screen, REMEMBER on the switch line (and PRINTER, as printer says), as
    RESUME went out; reports: what the model must have reported, e.g.
    A8PC_CART=[1] (the others: nothing)."""
    p = []
    cmds = menu_commands(r['log'])[1:]
    if cmds[:len(want_cmds)] != list(want_cmds):
        p.append('menu commands %s: want %s first' % (' '.join('$%02X' % c for c in cmds[:8]),
                                                      ' '.join('$%02X' % c for c in want_cmds)))
    if started:
        row = screen_row(d, 'auto.bin', LIST_ROW, p)
        want = screen_codes('Starting ' + REMEMBER_NAME).ljust(40, bytes(1))
        if row is not None and row != want:
            p.append('row %d as RESUME went out: %s, want "Starting %s"' % (LIST_ROW, row.hex(' '), REMEMBER_NAME))
        if os.path.exists(os.path.join(d, 'auto.bin')):
            p += ['as RESUME went out: ' + x for x in
                  run_altirra.fixed_rows(open(os.path.join(d, 'auto.bin'), 'rb').read(), False, printer, True)]
    elif os.path.exists(os.path.join(d, 'auto.bin')):
        p.append('the menu went to its auto-start (auto.bin written)')
    got = run_altirra.parse_reports(r['log'])
    for name in ('A8PC_CART', 'A8PC_XEX', 'A8PC_ATRMODE'):
        if got[name] != reports.get(name, []):
            p.append('the model reported %s %s, want %s' % (name, got[name], reports.get(name, [])))
    return p


def check_marker(r, text):
    """The remembered cartridge or XEX ran: its marker is at $0600."""
    p = [] if r['state'] == 'done' else ['never started (%s)' % r['state']]
    if r['mem'] is not None and r['mem'][0x600:0x600 + len(text)] != text:
        p.append('$0600: %s, want %r' % (r['mem'][0x600:0x600 + len(text)].hex(' '), text))
    return p


def check_names(r, d):
    p = []
    cmds = menu_commands(r['log'])
    # the whole name fetched, the line put back (GET_DIR_ENTRY) and fetched
    # again; then the drive added, the page listed again, the drive removed,
    # listed, added, listed, open and mount
    want = [0x06, 0x02, 0x06, 0x07, 0x02, 0x08, 0x02, 0x07, 0x02, 0x00, 0x24]
    it = iter(cmds)
    if not all(any(c == w for c in it) for w in want) or cmds.count(0x07) != 2 or cmds.count(0x08) != 1:
        p.append('menu commands %s: want, in this order, %s' % (' '.join('$%02X' % c for c in cmds),
                                                             ' '.join('$%02X' % c for c in want)))
    def row(name, y):
        path = os.path.join(d, name)
        if not os.path.exists(path):
            p.append('%s not written' % name)
            return None
        return open(path, 'rb').read()[y * 40:y * 40 + 40]
    line = row('scroll.bin', LIST_ROW)
    if line is not None and (line[4:40] != screen_codes(LONG_NAME[-NAME_WIDTH:]) or line[:4] != bytes(4)):
        p.append('scrolled line: %s, want the name\'s last 36 characters in columns 4-39' % line.hex(' '))
    line = row('plus.bin', LIST_ROW)
    if line is not None and line != screen_codes('D1:', True) + bytes(1) + screen_codes(SHORT_NAME):
        p.append('line after INSERT: %s, want D1: (inverse) and the short name in columns 4-39' % line.hex(' '))
    if os.path.exists(os.path.join(d, 'plus.bin')):
        p += run_altirra.fixed_rows(open(os.path.join(d, 'plus.bin'), 'rb').read(), False, True, False)
    return p


def drives_cmds(rom, d):
    """The two drives run: the directory is the data disk (entry 0) and the
    test disk (1). '+' (nothing: it's no longer a drive key), down ('='), '>'
    (the test disk is D1:), up ('-'), '>' (the data disk is D2:), '<' (D2:
    goes), '>' (the data disk is D2: again), then RETURN on the data disk;
    each key when the menu's main loop comes round with the highlight
    (cur_item), the model's drive count ($D5E1) and the harness's step
    (STEP_BYTE: 1 after '+', 2 after '<') where the last key should have left
    them. The screen is saved before RETURN."""
    lab = rom_labels(rom)
    main = lab['START.MAIN_LOOP']
    at = lambda drives, item, step: 'pc=$%04X and db($D5E1)=%d and db($%02X)=%d and db($%04X)=%d' % (
        main, drives, lab['CUR_ITEM'], item, STEP_BYTE, step)
    return ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
            'bx -n "%s" "f 2fc L1 06; f %04X L1 01"' % (at(0, 0, 0), STEP_BYTE),	# '+'
            'bx -n "%s" "f 2fc L1 0f"' % at(0, 0, 1),	# '=': down
            'bx -n "%s" "f 2fc L1 37"' % at(0, 1, 1),	# '>'
            'bx -n "%s" "f 2fc L1 0e"' % at(1, 1, 1),	# '-': up
            'bx -n "%s" "f 2fc L1 37"' % at(1, 0, 1),	# '>'
            'bx -n "%s" "f 2fc L1 36; f %04X L1 02"' % (at(2, 0, 1), STEP_BYTE),	# '<'
            'bx -n "%s" "f 2fc L1 37"' % at(1, 0, 2),	# '>'
            'bx -n "%s" ".writemem %s %04X L3C0; f 2fc L1 0c"'	# RETURN
            % (at(2, 0, 2), os.path.join(d, 'drives.bin'), SCREEN)]


def check_drives(r, d):
    p = []
    cmds = menu_commands(r['log'])
    # two drives added ('+' adds none), the last removed and added again,
    # then open and mount
    want = [0x07, 0x07, 0x08, 0x07, 0x00, 0x24]
    it = iter(cmds)
    if not all(any(c == w for c in it) for w in want) or cmds.count(0x07) != 3 or cmds.count(0x08) != 1:
        p.append('menu commands %s: want $07 twice, $08, $07, then $00, $24' % ' '.join('$%02X' % c for c in cmds))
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


PRINT_FAILS = b'\x12\x13\x13\x13'	# the test disk's codes when P: isn't there: the OPEN (18), three records (19)


def check_testdisk(r, fmt, mem, clean=True, d2=None, printed=False, disk_id=0, swaps=0, swap_ids=None,
                   flips=0, flip_ids=None, printer_off=False, prn_gap_ms=10000, files=None):
    """Problems with a test disk run, [] if none. prn_gap_ms: the pause
    after which a record starts a new print file in this run's model (the
    firmware's 10 s unless the run asked for another); files: the number of
    print files there must be, None for "as the pauses say". d2: the format of the
    second drive's image ('sd', 'dd'), None with one drive; printed: the disk
    prints; printer_off: the cart's printer is switched off, so what the disk
    prints must go to the real SIO bus, where no printer is: its OPEN of P:
    gets error 138 (the test disk's failure codes are then PRINT_FAILS, and
    nothing else); disk_id: the disk that must have booted; swaps: times the swap key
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
    lost = PRINT_FAILS if printed and printer_off else b''
    want('pass 1 failures', res[4], len(lost))
    want('pass 2 failures', res[5], len(lost))
    if res[32:32 + min(res[4], 32)] != lost or res[64:64 + min(res[5], 32)] != lost:
        p.append('failure codes %s / %s, want %s in each pass' % (res[32:32 + min(res[4], 32)].hex(' ') or 'none',
                                                             res[64:64 + min(res[5], 32)].hex(' ') or 'none',
                                                             lost.hex(' ') or 'none'))
    # the printer switch, as the trap has it: P: ($40) is the cart's, or no device is ($FF)
    want('the trap\'s printer compare (pprn, as patched)', r['pprn'] or 0, 0xFF if printer_off else 0x40)
    if printed:
        # CIO's status for the OPEN of P:, each pass: 1, or with the cart's
        # printer off 138, the timeout of the real SIO bus (no printer there)
        for n in (0, 1):
            want('P: OPEN, pass %d: CIO status' % (n + 1), res[125 + n], 138 if printer_off else 1)
    if printer_off and printed and r['ostype'] != 'xl' and r['real_p'] < 2:
        p.append('%d P: commands at SIO\'s own exit ($EA0D): want one or more in each pass' % r['real_p'])
    if not printer_off and r['real_p']:
        p.append('%d P: commands went to the real SIO bus, past the trap' % r['real_p'])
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
    text = mkatrtest.PRINTED * 2 if printed and not printer_off else b''
    if r['printer'] != text:
        p.append('printed %r, want %r' % (r['printer'], text))
    # a file per print: the first record starts one, and so does each record
    # that comes prn_gap_ms or more after the one before it; together they
    # hold the text, and none is empty
    got = r['printer_files']
    new = [g >= prn_gap_ms for g in r['printer_gaps']]
    if b''.join(got) != r['printer'] or any(not f for f in got):
        p.append('the print files %r do not add up to the text' % got)
    if len(got) != (1 + sum(new) if text else 0):
        p.append('%d print files, want %d: the pauses between records were %s ms, a new file from %d ms'
                 % (len(got), 1 + sum(new) if text else 0, r['printer_gaps'], prn_gap_ms))
    if files is not None and len(got) != files:
        p.append('%d print files, want %d (pauses between records: %s ms)' % (len(got), files, r['printer_gaps']))
    if files == 2 and got != [mkatrtest.PRINTED] * 2:
        p.append('the print files: %r, want each pass\'s text in its own' % got)
    if printed and not printer_off:
        # per pass: OPEN asks the status; 4 records (the long line takes two)
        if sum(c[1] == 0x57 for c in prn) != 8 or sum(c[1] == 0x53 for c in prn) < 2 or [c for c in prn if c[3] != 1]:
            p.append('P: commands through the trap: %s' % ' '.join('$%02X>$%02X' % (c[1], c[3]) for c in prn))
    elif prn:
        p.append('%d P: commands through the trap, and %s' % (len(prn), 'the cart\'s printer is off' if printer_off
                                                             else 'the disk does not print'))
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
    ap.add_argument('--part', default='0/1', help='K/N: of the cases, every N-th from the K-th (tests/bench.py)')
    ap.add_argument('--list', action='store_true', help='print the cases\' names, run nothing')
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    part = [int(x) for x in a.part.split('/')]	# K, N (main has an n of its own)
    seq = itertools.count()
    def pick(name):	# every case asks once, as it would run: --only (a part of its name), then --part (by its
        # number among those), then --list (its name printed instead of the run)
        # Never a tape in Altirra (the user, 2026-12-01: Altirra loads tapes the real 800 never does; a cart
        # loads a CAS file like an XEX): the 8 cases with "tape" in their name are left out here, kept in the code
        if 'tape' in name or (a.only and a.only not in name) or next(seq) % part[1] != part[0]:
            return False
        if a.list:
            print(name, file=sys.__stdout__)
        return not a.list
    if a.list:	# (the names alone)
        sys.stdout = open(os.devnull, 'w')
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
        if osname not in oses or not pick(name):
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
    # goes back to its short form; INSERT puts D1: next to it, CLEAR takes it
    # away, '>' puts it back; RETURN then boots the drive list
    name = 'menu names drives OS-B'
    if 'OS-B NTSC' in oses and pick(name):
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
    # the menu's timing and diagnostic lines: hidden until '?', and hidden
    # again at the next '?'
    name = 'menu diagnostics key OS-B'
    if 'OS-B NTSC' in oses and pick(name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, name.replace(' ', '_'))
        rom = banner_rom(a.rom, d)
        with menu_names(MAP_SHORT, MAP_NAME):
            r = run_altirra.run(rom, path, ostype, disks['sd'], done=done, frames=5000, timeout=300, keep=d,
                                menu=True, extra_cmds=diag_cmds(rom, d))
        p = check_testdisk(r, 'sd', '48K') + check_diag(r, d)
        print('%-28s %s  (menu commands %s; %d D1: commands)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in menu_commands(r['log'])), len(r['commands'])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # the list itself: 17 entries a page on rows 5-21 (20 files: two pages, and
    # back), a 36-character name, the drive list's ten disks with their tags
    # (D1: to D4:, 5: to 9:, 0:; an eleventh not taken; '<' takes the tenth
    # off), the cart's banner and the scan's map over the list's first rows at
    # '?', and "[Search results]" at the help line's end for a search's
    # list; the cursor's bar on the
    # highlighted row. The control: a ROM that reads the tags from where they
    # were ($D522) must fail
    for name, control in (('menu list 17 rows ten disks OS-B', False), ('menu list, control: tags from $D522', True)):
        if 'OS-B NTSC' not in oses or not pick(name):
            continue
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9]+', '_', name))
        rom = stick_rom(a.rom, d)
        if control:
            rom = tag_control_rom(rom, d)
        cmds, cond = list_cmds(rom, d)
        with menu_names(LIST_NAME, LIST_NAME):
            r = run_altirra.run(rom, path, ostype, disks['sd'], frames=6000, timeout=300, keep=d,
                                menu=True, extra_cmds=cmds, done_cond=cond, nfiles=LIST_FILES)
        p = check_list(r, d)
        ok = bool(p) if control else not p
        print('%-36s %s  (%s)' % (name, 'PASS' if ok else 'FAIL',
              ('fails as it must: %d problems, first: %s' % (len(p), p[0])) if control and p else
              'the control passes the checks' if control else
              '%d menu commands, %d screens checked' % (len(menu_commands(r['log'])), len(glob.glob(os.path.join(d, '*.pm'))))))
        if not control:
            for x in p:
                print('    ' + x)
        fails += not ok
    # the stick's left (v0.2.12, the user's rule): a page back while there is
    # one, on the first page to its first entry, and only from there back as
    # B: in a folder up a folder (UP_DIR once, the model's directory a folder
    # until then), at the top level nothing (no UP_DIR); the right a page on
    for name, folder in (('menu stick left in a folder: a page back, then up OS-B', True), ('menu stick left at the top: a page back, then nothing OS-B', False)):
        if 'OS-B NTSC' not in oses or not pick(name):
            continue
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9]+', '_', name))
        rom = stick_rom(a.rom, d)
        cmds, cond = stick_back_cmds(rom, folder)
        r = run_altirra.run(rom, path, ostype, disks['sd'], frames=4000, timeout=200, keep=d,
                            menu=True, extra_cmds=cmds, done_cond=cond, nfiles=LIST_FILES, folder=folder)
        sent = menu_commands(r['log'])
        p = [] if r['state'] == 'done' else ['the moves didn\'t get to their end (%s): step %s' % (r['state'], r['mem'][STEP_BYTE] if r['mem'] else '?')]
        if sent.count(0x03) != folder or r['updir'] != ([1] if folder else []):
            p.append('UP_DIR sent %d times (the model: %s), want %d' % (sent.count(0x03), r['updir'], folder))
        print('%-44s %s  (menu commands %s)' % (name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in sent[1:])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # the menu's screen saver after two minutes without a key or a stick, once; never over a search's list
    name = "menu screen saver, the bar where it was OS-B"
    if 'OS-B NTSC' in oses and pick(name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9]+', '_', name))
        rom = stick_rom(a.rom, d)
        cmds, cond = saver_cmds(rom)
        r = run_altirra.run(rom, path, ostype, disks['sd'], frames=4000, timeout=200, keep=d,
                            menu=True, extra_cmds=cmds, done_cond=cond, nfiles=LIST_FILES)
        sent = menu_commands(r['log'])
        p = [] if r['state'] == 'done' else ['the steps didn\'t get to their end (%s): step %s' % (r['state'], r['mem'][STEP_BYTE] if r['mem'] else '?')]
        if sent.count(0x0F) != 1:
            p.append('the screen saver came %d times, want once' % sent.count(0x0F))
        print('%-44s %s  (menu commands %s)' % (name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in sent[1:])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # the quick test disks for the drive list (mkdisktest.py; the user's set
    # for the real machines): lists of five and of ten, on an 800 and an
    # 800XL. The disk must show each drive's disk, the swap key take D1:
    # through the whole list and round, and D2:-D4: keep disks 2-4. A list
    # of three: D4: isn't the cart's (NO DRIVE). The control: a model whose
    # list is one disk shorter than the set must fail
    import mkdisktest as mkdt
    for name, osname, count, listed in (('test disks, 5 in the list, OS-B', 'OS-B NTSC', 5, 5),
                                        ('test disks, 10 in the list, OS-B', 'OS-B NTSC', 10, 10),
                                        ('test disks, 3 in the list, OS-B', 'OS-B NTSC', 3, 3),
                                        ('test disks, 5 in the list, 800XL', 'XL OS', 5, 5),
                                        ('test disks, 10 in the list, 800XL', 'XL OS', 10, 10),
                                        ('test disks, control: 9 of 10 listed', 'OS-B NTSC', 10, 9)):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9]+', '_', name))
        os.makedirs(d, exist_ok=True)
        lab_path = os.path.join(d, 'disktest.lab')
        set_paths = mkdt.write_set(os.path.join(d, 'set'), count, lab=lab_path)
        rom = swap_key_rom(a.rom, d, DT_KEYS)
        cmds, cond, want = disktest_cmds(lab_path, d, count)
        xl = osname == 'XL OS'
        r = run_altirra.run(rom, path, ostype, set_paths[0], mem='64K' if xl else '48K', frames=9000, timeout=300,
                            keep=d, extra_cmds=cmds, done_cond=cond, multi=listed, hardware='800xl' if xl else '800')
        p = check_disktest(r, d, count, want)
        control = listed != count
        ok = bool(p) if control else not p
        print('%-36s %s  (%s)' % (name, 'PASS' if ok else 'FAIL',
              ('fails as it must: %s' % p[0]) if control and p else 'the control passes the checks' if control else
              '%d reads checked, %d swaps, %d D1: commands' % (len(want), r['swaps'], len(r['commands']))))
        if not control:
            for x in p:
                print('    ' + x)
        fails += not ok
    # the menu's drive list is what ATR mode serves: two files, the test disk
    # the second; '>' on it, then on the first (the data disk), and RETURN on
    # the data disk: the test disk must boot as D1: and find the data disk in D2:
    name = 'menu two drives OS-B'
    if 'OS-B NTSC' in oses and pick(name):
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
    if 'XL OS' in oses and pick(name):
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

    # BASIC for disk images: the cart's switch (the model starts with it on or
    # off; "menu": OPTION is tapped in the menu first, and RETURN pressed).
    # On: an XL/XE keeps its own BASIC, and the OS starts it after the boot
    # (the test disk's DOSVEC never runs); a machine without one (a 400/800;
    # the 1200XL: Altirra's, with the XL OS) gets the cart's /BASIC-ROM image
    # at $A000 if there is one, else boots as with the switch off. Off: the
    # disk boots with RAM at $A000 (on the XL: the runs above and below)
    for name, osname, hw, mem, menu, on, basic_img, starts in (
            ('800XL XL OS BASIC on', 'XL OS', '800xl', '64K', False, True, False, True),
            ('800XL XL OS BASIC on, BASIC-ROM', 'XL OS', '800xl', '64K', False, True, True, True),
            ('menu 800XL XL OS BASIC on', 'XL OS', '800xl', '64K', True, True, False, True),
            ('1200XL XL OS BASIC on, BASIC-ROM', 'XL OS', '1200xl', '64K', False, True, True, True),
            ('1200XL XL OS BASIC on, no BASIC-ROM', 'XL OS', '1200xl', '64K', False, True, False, False),
            ('1200XL XL OS BASIC off, BASIC-ROM', 'XL OS', '1200xl', '64K', False, False, True, False),
            ('800 OS-B BASIC-ROM BASIC on', 'OS-B NTSC', '800', '48K', False, True, True, True),
            ('800 OS-B 16K BASIC-ROM BASIC on', 'OS-B NTSC', '800', '16K', False, True, True, True),
            ('menu 800 OS-B BASIC-ROM BASIC on', 'OS-B NTSC', '800', '48K', True, True, True, True),
            ('800 OS-B BASIC-ROM BASIC off', 'OS-B NTSC', '800', '48K', False, False, True, False),
            ('800 OS-B no BASIC-ROM BASIC on', 'OS-B NTSC', '800', '48K', False, True, False, False)):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        xl = ostype == 'xl'
        img = fake_basic(os.path.join(d, 'fake-basic.rom')) if basic_img else None
        rom = option_key_rom(a.rom, d) if menu else a.rom
        r = run_altirra.run(rom, path, ostype, disks['sd'], mem=mem, frames=6000 if xl else 3000,
                            timeout=300 if xl else 150, keep=d, hardware=hw, basic=xl, basic_rom=img,
                            basic_want=on and not menu, menu=menu,
                            extra_cmds=basic_menu_cmds(rom, d, 0x0C) if menu else (),
                            **(dict(done_cond=BASIC_STARTED) if starts else dict(done=done)))
        if starts:
            p = check_basic_started(r, ramtop=0x40 if mem == '16K' else 0xA0)
            if xl and r['mem'] is not None and r['mem'][0x3F8] != 0:
                p.append('BASICF: $%02X, want $00' % r['mem'][0x3F8])
            # whose BASIC: the cart's image (the fake one's first byte) or the machine's own
            if r['mem'] is not None and (r['mem'][0xA000] == 0x4C) != (hw != '800xl'):
                p.append('$A000 holds $%02X: %s' % (r['mem'][0xA000], 'want the machine\'s own BASIC'
                                                   if hw == '800xl' else 'want the cart\'s image ($4C)'))
        else:
            p = check_testdisk(r, 'sd', '48K')
        if menu:
            p += check_basic_menu(r, d, True, 0x00)
        print('%-36s %s  (%d D1: commands%s)' % (name, 'PASS' if not p else 'FAIL', len(r['commands']),
              '; menu commands ' + ' '.join('$%02X' % c for c in menu_commands(r['log'])) if menu else ''))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # Remember: after a power-on with something remembered the menu starts it
    # by itself (the model says "pending" once): a cartridge, an XEX, the
    # drive list, on each OS; one disk, X=Boot and a file that is gone on
    # OS-B, and there also with the printer switch off, as Remember had it:
    # a disk that prints (to the real SIO bus, then), and X=Boot (the
    # cartridge goes off: it has nothing to serve)
    game = test_cart(os.path.join(out, 'remember-cart.rom'))
    rprn = mkatrtest.variant(disks['sd'], os.path.join(out, 'atrtest-sd-remember-prn.atr'), labels, prn=1)
    xexf = test_xex(os.path.join(out, 'remember.xex'))
    rtwo = mkatrtest.variant(disks['sd'], os.path.join(out, 'atrtest-sd-remember-two.atr'), labels,
                             d2_size=256, d2_seed=mkatrtest.DATA_SEED, prn=1)
    for osname, hw in (('OS-B NTSC', '800'), ('OS-A NTSC', '800'), ('XL OS', '800xl')):
        for kind in ('cart', 'xex', 'xex 16K', 'xex 32K', 'xex 32K K off', 'two drives', 'one disk', 'X=Boot', 'missing file',
                     'one disk, printer off', 'X=Boot, printer off'):
            name = 'remember %s %s' % (kind, osname)
            if osname not in oses or (osname != 'OS-B NTSC' and kind not in ('cart', 'xex', 'two drives')) or not pick(name):
                continue
            path, ostype = oses[osname]
            d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
            os.makedirs(d, exist_ok=True)
            xl = ostype == 'xl'
            common = dict(mem='64K' if xl else kind[4:7] if kind[:4] == 'xex ' else '48K', keep=d, hardware=hw, basic=xl, menu=True, remember=True,
                          extra_cmds=remember_cmds(a.rom, d))
            if kind == 'cart':
                r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, pending=2,
                                    game_rom=game, done_cond=CART_STARTED, **common)
                p = check_marker(r, b'CART') + check_remember(r, d, [0x0A, 0x0B], A8PC_CART=[1])
            elif kind[:3] == 'xex':
                r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, pending=3,
                                    xex=xexf, done_cond=XEX_STARTED, bank3_off=kind[-3:] == 'off', **common)
                p = check_marker(r, b'XEX!') + (check_remember(r, d, [0x0A, 0x0B], A8PC_XEX=[1]) if kind == 'xex' else [])	# (it knows 48K's screen only)
                # the program's OS screen is in RAM (BASICOff): 16K, and 32K without the cart's, had it at $BC40 until v0.4.1.4
                top = {'xex 16K': 0x40, 'xex 32K K off': 0x80}.get(kind, 0xC0)
                if r['mem'] is not None and r['mem'][0x6A] != top:
                    p.append('RAMTOP $%02X, want $%02X' % (r['mem'][0x6A], top))
            elif kind == 'two drives':
                # the drive list: the second file (the test disk) is D1:, the data disk D2:
                r = run_altirra.run(a.rom, path, ostype, disks['data'], done=done, frames=8000 if xl else 5000,
                                    timeout=300, pending=4, pdrives=2, atr2=rtwo, **common)
                p = check_testdisk(r, 'sd', '48K', d2='dd', printed=True) + \
                    check_remember(r, d, [0x0A, 0x0B, 0x24], A8PC_ATRMODE=[2])
            elif kind == 'one disk':
                r = run_altirra.run(a.rom, path, ostype, disks['sd'], done=done, frames=4000, timeout=200,
                                    pending=4, **common)
                p = check_testdisk(r, 'sd', '48K') + check_remember(r, d, [0x0A, 0x0B, 0x24], A8PC_ATRMODE=[1])
            elif kind == 'X=Boot':
                r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=2000, timeout=200, pending=1, **common)
                p = check_xboot(r, False, False) + check_remember(r, d, [0x0A, 0x0B, 0xFE], A8PC_ATRMODE=[0])
            elif kind == 'one disk, printer off':
                r = run_altirra.run(a.rom, path, ostype, rprn, done=done, frames=5000, timeout=250,
                                    pending=4, printer_on=False, **common)
                p = check_testdisk(r, 'sd', '48K', printed=True, printer_off=True) + \
                    check_remember(r, d, [0x0A, 0x0B, 0x24], printer=False, A8PC_ATRMODE=[1])
            elif kind == 'X=Boot, printer off':
                r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=2000, timeout=200, pending=1,
                                    printer_on=False, **common)
                p = check_xboot_off(r) + check_remember(r, d, [0x0A, 0x0B, 0xFE], printer=False)
            else:
                # the file is gone: the cart's message, a key, then the menu's list
                lab = rom_labels(a.rom)
                common['extra_cmds'] = common['extra_cmds'] + [
                    'bp -n $%04X ".writemem %s %04X L3C0; f 2fc L1 21"' % (lab['WAIT_KEY'] + 5, os.path.join(d, 'err.bin'), SCREEN)]
                r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, pending=9,
                                    done=lab['GETKEY'], **common)
                p = ([] if r['state'] == 'done' else ['the menu never listed the directory (%s)' % r['state']]) + \
                    check_remember(r, d, [0x0A, 0x0B, 0x01, 0x02])
                row = screen_row(d, 'err.bin', 9, p)
                if row is not None and row[8:8 + 25] != screen_codes('Remembered file not found'):
                    p.append('the message: %s' % row.hex(' '))
                if r['mem'] is not None:	# (Remember must stay on)
                    p += ['in the menu: ' + x for x in
                          run_altirra.fixed_rows(r['mem'][SCREEN:SCREEN + 960], False, True, True)]
            print('%-36s %s  (menu commands %s; %d D1: commands)' % (name, 'PASS' if not p else 'FAIL',
                  ' '.join('$%02X' % c for c in menu_commands(r['log'])[1:6]), len(r['commands'])))
            for x in p:
                print('    ' + x)
            fails += bool(p)
    # Remember on, but not a power-on (a watchdog reboot: a crash, a UF2): the
    # menu, nothing started. (The cart's button forgets Remember: resetbutton.py)
    # The same with the printer switch off: the menu shows what Remember has
    for name, printer in (('remember on, nothing pending OS-B', True),
                          ('remember on, printer off, nothing pending OS-B', False)):
        if 'OS-B NTSC' not in oses or not pick(name):
            continue
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        lab = rom_labels(a.rom)
        r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, keep=d, menu=True,
                            remember=True, printer_on=printer, done=lab['GETKEY'], extra_cmds=remember_cmds(a.rom, d))
        p = ([] if r['state'] == 'done' else ['the menu never listed the directory (%s)' % r['state']]) + \
            check_remember(r, d, [0x0A, 0x01, 0x02], started=False)
        if 0x0B in menu_commands(r['log']):
            p.append('the menu sent RESUME ($0B)')
        if r['mem'] is not None:
            screen = r['mem'][SCREEN:SCREEN + 960]
            p += run_altirra.fixed_rows(screen, False, printer, True)
            if screen[LIST_ROW * 40 + 4:LIST_ROW * 40 + 12] != screen_codes('DISK.ATR'):
                p.append('the list\'s first row: %s' % screen[LIST_ROW * 40:LIST_ROW * 40 + 40].hex(' '))
        print('%-36s %s  (menu commands %s)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in menu_commands(r['log'])[1:])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # Cartridges over 128K (bigcart.h): the menu's file is one (the model's
    # BIG). On an XL/XE RETURN loads it and the cartridge runs: a test
    # cartridge of four banks that maps each, takes itself off and comes back
    # (the model banks as an Atarimax, as the firmware's engine does). With
    # the preflight failing, and on a 400/800 (OS rev. A and B), the
    # firmware's message must be on the screen (its text from bigcart.h), a
    # key must bring the list back, and no cartridge may start
    bigrom = test_big_cart(os.path.join(out, 'big-cart.rom'))
    for name, osname, big in (('big cart loads and runs XL OS', 'XL OS', 1),
                              ('big cart, flash check failed XL OS', 'XL OS', 2),
                              ('big cart loads and runs OS-B', 'OS-B NTSC', 1),
                              ('big cart loads and runs OS-A', 'OS-A NTSC', 1)):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        xl = ostype == 'xl'
        lab = rom_labels(a.rom)
        main = lab['START.MAIN_LOOP']
        loads = big == 1
        # RETURN once, at the menu's first wait for a key; at the error's
        # wait for a key the screen is saved and a key pressed; the run is
        # over when the cartridge has run, or the menu waits again
        cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
                'bx -n "pc=$%04X and db($%04X)=0" "f 2fc L1 0c; f %04X L1 01"' % (main, STEP_BYTE, STEP_BYTE),
                'bp -n $%04X ".writemem %s %04X L3C0; f 2fc L1 21; f %04X L1 02"' % (
                    lab['WAIT_KEY'] + 5, os.path.join(d, 'err.bin'), SCREEN, STEP_BYTE)]
        r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, keep=d, menu=True,
                            mem='64K' if xl else '48K', hardware='800xl' if xl else '800', basic=xl,
                            big=big, big_rom=bigrom, extra_cmds=cmds,
                            done_cond=BIG_STARTED if loads else 'pc=$%04X and db($%04X)=2' % (main, STEP_BYTE))
        got = run_altirra.parse_reports(r['log'])
        sent = menu_commands(r['log'])[1:]
        p = []
        if loads:
            p += check_marker(r, b'BIG!')
            if r['mem'] is not None:
                m = r['mem']
                if bytes(m[0x610:0x614]) != bytes([0xB0, 0xB1, 0xB2, 0xB3]):
                    p.append('banks 0-3 read %s at $A000, want b0 b1 b2 b3' % bytes(m[0x610:0x614]).hex(' '))
                if m[0x614] in (0xB0, 0xB1, 0xB2, 0xB3):
                    p.append('with the cartridge off $A000 still read $%02X' % m[0x614])
                if m[0x615] != 0xB3:
                    p.append('bank 3 again read $%02X' % m[0x615])
            if got['A8PC_BIG'] != [1]:
                p.append('the model reported A8PC_BIG %s, want [1]' % got['A8PC_BIG'])
            if os.path.exists(os.path.join(d, 'err.bin')):
                p.append('an error was shown')
            if 0x00 not in sent:
                p.append('the menu never sent OPEN_ITEM')
        else:
            want = run_altirra.bigcart_msg('BIGCART_MSG_CHECK')
            if r['state'] != 'done':
                p.append('the menu never came back to its list (%s)' % r['state'])
            row = screen_row(d, 'err.bin', 9, p)
            if row is not None and row[8:8 + len(want)] != screen_codes(want):
                p.append('the message: %s, want "%s"' % (row.hex(' '), want))
            if got['A8PC_BIG'] or got['A8PC_CART']:
                p.append('a cartridge started')
            if sent.count(0x00) != 1 or 0x01 not in sent[sent.index(0x00):] if 0x00 in sent else True:
                p.append('menu commands %s: want OPEN_ITEM once, then the directory again' % ' '.join('$%02X' % c for c in sent))
            if r['mem'] is not None:
                screen = r['mem'][SCREEN:SCREEN + 960]
                p += ['in the menu again: ' + x for x in run_altirra.fixed_rows(screen, False, True, False)]
                if screen[LIST_ROW * 40 + 4:LIST_ROW * 40 + 12] != screen_codes('DISK.ATR'):
                    p.append('the list\'s first row: %s' % screen[LIST_ROW * 40:LIST_ROW * 40 + 40].hex(' '))
        print('%-36s %s  (menu commands %s)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in sent[:8])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # The type list (v0.3.5): RETURN on a cartridge image without a header (GAME16K.ROM, the model's PICK) lists
    # the types that fit (OPEN_ITEM's answer 9) in the folder's place, under its header (v0.3.9: row 5, the list from
    # row 6), a line a type, a group's lines under one bar (v0.3.10), the guess's group first and highlighted,
    # " X=Boot Esc=Back" at the help line's end; RETURN starts the guess, down and fire the second group (the model
    # starts game.rom and says which type), down and up the guess again (up lands on its last line: the bar takes its
    # first); ESC, B and the stick's left bring the folder back and start nothing. "Atari 2600", the last line (v0.3.23). The controls: a model that serves
    # the list with the guess's group second; one that marks no line (the bar one row) must fail
    for name, osname, how, types, marks in (
            ('type list RETURN starts the guess OS-B', 'OS-B NTSC', 'ret', PICK_16K, True),
            ('type list down and fire start the second OS-B', 'OS-B NTSC', 'fire', PICK_16K, True),
            ('type list down, up and RETURN: the guess OS-B', 'OS-B NTSC', 'up', PICK_16K, True),
            ('type list ESC goes back OS-B', 'OS-B NTSC', 'esc', PICK_16K, True),
            ('type list B goes back OS-B', 'OS-B NTSC', 'b', PICK_16K, True),
            ('type list stick left goes back OS-B', 'OS-B NTSC', 'left', PICK_16K, True),
            ('type list Atari 2600, RETURN OS-B', 'OS-B NTSC', 'vcs', PICK_16K, True),
            ('type list Atari 2600, RETURN XL OS', 'XL OS', 'vcs', PICK_16K, True),
            ('type list RETURN starts the guess XL OS', 'XL OS', 'ret', PICK_16K, True),
            ('type list down and fire start the second XL OS', 'XL OS', 'fire', PICK_16K, True),
            ('type list down, up and RETURN: the guess XL OS', 'XL OS', 'up', PICK_16K, True),
            ('type list ESC goes back XL OS', 'XL OS', 'esc', PICK_16K, True),
            ('type list B goes back XL OS', 'XL OS', 'b', PICK_16K, True),
            ('type list stick left goes back XL OS', 'XL OS', 'left', PICK_16K, True),
            ('type list, control: the guess second', 'OS-B NTSC', 'ret', PICK_16K[2:3] + PICK_16K[:2] + PICK_16K[3:], True),
            ('type list, control: no line marked', 'OS-B NTSC', 'ret', PICK_16K, False)):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        xl = ostype == 'xl'
        rom = reader.joystick_rom(a.rom, d) if how in ('fire', 'left') else a.rom
        cmds, cond = pick_cmds(rom, d, how)
        with menu_names(PICK_FILES[0], PICK_FILES[0]):
            r = run_altirra.run(rom, path, ostype, disks['sd'], frames=3000, timeout=150, keep=d, menu=True,
                                mem='64K' if xl else '48K', hardware='800xl' if xl else '800', basic=xl,
                                nfiles=len(PICK_FILES), pick=types, pick_marks=marks, game_rom=game, extra_cmds=cmds, done_cond=cond)
        p = check_pick(r, d, how)
        control = types != PICK_16K or not marks
        ok = bool(p) if control else not p
        print('%-48s %s  (%s)' % (name, 'PASS' if ok else 'FAIL',
              ('fails as it must: %d problems, first: %s' % (len(p), p[0])) if control and p else
              'the control passes the checks' if control else
              'types started %s; menu commands %s' % (run_altirra.parse_reports(r['log'])['A8PC_PICK'],
                                                     ' '.join('$%02X' % c for c in menu_commands(r['log'])[1:]))))
        if not control:
            for x in p:
                print('    ' + x)
        fails += not ok
    # The flash reset (fire held at power-on, then R in the prompt) with
    # Remember and BASIC on and the printer off: the switch line shows them
    # before, and all off but the printer after (the menu asks again). The
    # trigger isn't held in Altirra: the menu is sent to the prompt at its
    # test (check_trig), with R already in CH
    name = 'menu flash reset, remember on, printer off OS-B'
    if 'OS-B NTSC' in oses and pick(name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        lab = rom_labels(a.rom)
        trig = lab['START.CHECK_TRIG']
        cmds = remember_cmds(a.rom, d) + [
            'bp -n $%04X ".writemem %s %04X L3C0; r pc $%04X; f 2fc L1 28"' % (	# lda Trig0, bne: 5 bytes
                trig, os.path.join(d, 'before.bin'), SCREEN, trig + 5)]
        r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, keep=d, menu=True,
                            remember=True, basic_want=True, printer_on=False, done=lab['START.MAIN_LOOP'],
                            extra_cmds=cmds)
        p = ([] if r['state'] == 'done' else ['the menu never got to its main loop (%s)' % r['state']]) +             check_remember(r, d, [0x0A, 0xF0, 0x0A, 0x01, 0x02], started=False)
        if screen_row(d, 'before.bin', 0, p) is not None:
            p += ['before the reset: ' + x for x in
                  run_altirra.fixed_rows(open(os.path.join(d, 'before.bin'), 'rb').read(), True, False, True)]
        if r['mem'] is not None:
            screen = r['mem'][SCREEN:SCREEN + 960]
            p += ['after the reset: ' + x for x in run_altirra.fixed_rows(screen, False, True, False)]
            if screen[LIST_ROW * 40 + 4:LIST_ROW * 40 + 12] != screen_codes('DISK.ATR'):
                p.append("the list's first row: %s" % screen[LIST_ROW * 40:LIST_ROW * 40 + 40].hex(' '))
        print('%-36s %s  (menu commands %s)' % (name, 'PASS' if not p else 'FAIL',
              ' '.join('$%02X' % c for c in menu_commands(r['log'])[1:])))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # R in the menu: Remember on, then off; BASIC is on beside it
    name = 'remember R key OS-B'
    if 'OS-B NTSC' in oses and pick(name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        lab = rom_labels(a.rom)
        main = lab['START.MAIN_LOOP']
        step = lambda n, cond, cmd: 'bx -n "pc=$%04X and db($%04X)=%d%s" "%s; f %04X L1 %02X"' % (
            main, STEP_BYTE, n, ' and ' + cond if cond else '', cmd, STEP_BYTE, n + 1)
        shot = lambda f: '.writemem %s %04X L3C0' % (os.path.join(d, f), SCREEN)
        on = 'db($%02X)=1' % lab['REMEMBER_ON']
        off = 'db($%02X)=0' % lab['REMEMBER_ON']
        cmds = remember_cmds(a.rom, d) + [
            step(0, off, '.echo A8PC_MENU'),
            step(1, off, shot('r0.bin') + '; f 2fc L1 28'),	# R
            step(2, on, '.echo A8PC_R_ON'),
            step(3, '', shot('r1.bin') + '; f 2fc L1 28'),	# R
            step(4, off, '.echo A8PC_R_OFF'),
            step(5, '', shot('r2.bin'))]
        r = run_altirra.run(a.rom, path, ostype, disks['sd'], frames=3000, timeout=150, keep=d, menu=True,
                            basic_want=True, done_cond='pc=$%04X and db($%04X)=6' % (main, STEP_BYTE), extra_cmds=cmds)
        p = ([] if r['state'] == 'done' else ['R did not switch Remember on and off (%s)' % r['state']]) + \
            check_remember(r, d, [0x0A, 0x01, 0x02], started=False)
        mc = menu_commands(r['log'])[1:]
        if mc.count(0x0A) != 3 or 0x0B in mc:
            p.append('menu commands %s: want $0A three times (asked, on, off), no $0B' % ' '.join('$%02X' % c for c in mc))
        for f, want in (('r0.bin', False), ('r1.bin', True), ('r2.bin', False)):
            if screen_row(d, f, 0, p) is not None:
                p += ['%s: %s' % (f, x) for x in
                      run_altirra.fixed_rows(open(os.path.join(d, f), 'rb').read(), True, True, want)]
        print('%-36s %s  (menu commands %s)' % (name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in mc)))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # P in the menu: the cart's printer off, on, off (the switch line follows
    # each time), then RETURN on a disk that prints: with the switch off, to
    # the real SIO bus
    name = 'menu P key, printer off OS-B'
    if 'OS-B NTSC' in oses and pick(name):
        path, ostype = oses['OS-B NTSC']
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        lab = rom_labels(a.rom)
        main = lab['START.MAIN_LOOP']
        step = lambda n, on, key: 'bx -n "pc=$%04X and db($%04X)=%d and db($%02X)=%d" ".writemem %s %04X L3C0; f 2fc L1 %02X; f %04X L1 %02X"' % (
            main, STEP_BYTE, n, lab['PRINTER_ON'], on, os.path.join(d, 'p%d.bin' % n), SCREEN, key, STEP_BYTE, n + 1)
        KEY_P = 0x0A
        cmds = ['bp -n $%04X "? @a+$C0000"' % lab['WFC_GO'],
                step(0, 1, KEY_P), step(1, 0, KEY_P), step(2, 1, KEY_P), step(3, 0, 0x0C)]	# RETURN
        r = run_altirra.run(a.rom, path, ostype, rprn, done=done, frames=5000, timeout=250, keep=d, menu=True,
                            extra_cmds=cmds)
        p = check_testdisk(r, 'sd', '48K', printed=True, printer_off=True)
        mc = menu_commands(r['log'])[1:]
        if 0x00 in mc:
            mc = mc[:mc.index(0x00) + 2]
        if mc.count(0x0C) != 3 or mc.count(0x0A) != 1 or mc[-2:] != [0x00, 0x24] or 0x09 in mc:
            p.append('menu commands %s: want $0A once (asked), $0C three times (P), then $00, $24'
                     % ' '.join('$%02X' % c for c in mc))
        for n, want in enumerate((True, False, True, False)):
            f = 'p%d.bin' % n
            if screen_row(d, f, 0, p) is not None:
                p += ['%s: %s' % (f, x) for x in
                      run_altirra.fixed_rows(open(os.path.join(d, f), 'rb').read(), False, want, False)]
        started = run_altirra.parse_reports(r['log'])['A8PC_ATRMODE']
        if started != [1]:
            p.append('the model started ATR mode with %s drives, want [1]' % started)
        print('%-36s %s  (menu commands %s; %d D1: commands, %d P: through the trap, %d P: on the real bus)'
              % (name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in mc), len(r['commands']),
                 sum(c[0] == 0x40 for c in r['all_commands']), r['real_p']))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # X=Boot: no cartridge image, no drives, but the cart stays (ATR mode with
    # no drives) for the printer and BASIC. No disk is in Altirra's drive: the
    # OS's boot must go to the real SIO bus, not through the trap. With BASIC
    # on, the OS then starts BASIC (the XL's own; on the 800 the cart's image).
    # With the printer switched off the cartridge stays only for BASIC: on an
    # 800 without BASIC to show (the switch off, or no image) it goes off; on
    # an 800XL it stays, as its going off would bring the built-in BASIC in
    for name, osname, hw, mem, on, basic_img, printer in (
            ('menu X 800 OS-B BASIC off', 'OS-B NTSC', '800', '48K', False, True, True),
            ('menu X 800 OS-B 16K BASIC off', 'OS-B NTSC', '800', '16K', False, False, True),
            ('menu X 800 OS-B BASIC-ROM BASIC on', 'OS-B NTSC', '800', '48K', True, True, True),
            ('menu X 800XL XL OS BASIC off', 'XL OS', '800xl', '64K', False, False, True),
            ('menu X 800XL XL OS BASIC on', 'XL OS', '800xl', '64K', True, False, True),
            ('menu X 800 OS-B printer off, BASIC off: cart off', 'OS-B NTSC', '800', '48K', False, True, False),
            ('menu X 800 OS-A printer off, BASIC off: cart off', 'OS-A NTSC', '800', '48K', False, True, False),
            ('menu X 800 OS-B 16K printer off, BASIC off: cart off', 'OS-B NTSC', '800', '16K', False, False, False),
            ('menu X 800 OS-B printer off, no BASIC-ROM BASIC on: cart off', 'OS-B NTSC', '800', '48K', True, False, False),
            ('menu X 800 OS-B printer off, BASIC-ROM BASIC on', 'OS-B NTSC', '800', '48K', True, True, False),
            ('menu X 800XL XL OS printer off, BASIC off', 'XL OS', '800xl', '64K', False, False, False),
            ('menu X 800XL XL OS printer off, BASIC on', 'XL OS', '800xl', '64K', True, False, False)):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        os.makedirs(d, exist_ok=True)
        xl = ostype == 'xl'
        img = fake_basic(os.path.join(d, 'fake-basic.rom')) if basic_img else None
        rom = option_key_rom(a.rom, d)
        goes_off = not xl and not printer and not (on and basic_img)
        r = run_altirra.run(rom, path, ostype, disks['sd'], mem=mem, frames=3000 if xl else 2000,
                            timeout=200, keep=d, hardware=hw, basic=xl, basic_rom=img, menu=True, printer_on=printer,
                            extra_cmds=basic_menu_cmds(rom, d, 0x16, tap=on, screen=0x3C40 if mem == '16K' else None),
                            done_cond=XBOOT_BASIC_STARTED if on and not goes_off else None)
        if goes_off:
            p = check_xboot_off(r, mem) + check_basic_menu(r, d, on, 0xFE, printer, started=[])
        else:
            p = check_xboot(r, on, xl, mem, printer) + check_basic_menu(r, d, on, 0xFE, printer)
        print('%-36s %s  (menu commands %s; %d commands through the trap, %d D1: on the real bus; cart %s)'
              % (name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in menu_commands(r['log'])),
                 len(r['all_commands']), r['missed'], 'off' if r['off'] else 'in ATR mode'))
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
        if osname not in oses or not pick(name):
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
    # auto-flip's empty sector: of sectors 500-503, disk 1 has data in 501
    # and 503, disk 2 in 500 and 503 (a sector with data: zeros and the
    # disk's number in its last byte), the control's disk 2 in 503 only;
    # disk 1 with a DOS 2 directory as well, alone, and both in double
    # density (the data in the sectors' second half, which the test disk
    # doesn't read: it finds zeros, the model must not)
    empty1 = v('empty1', d2_size=128, disk_id=1, flip=3, empty=(501, 503))
    empty2 = v('empty2', d2_size=128, disk_id=2, empty=(500, 503))
    empty2c = v('empty2c', d2_size=128, disk_id=2, empty=(503,))
    emptydos = v('emptydos', d2_size=128, disk_id=1, flip=3, empty=(501, 503), dos_files=10)
    empty0 = v('empty0', disk_id=1, flip=3, empty=(501, 503))	# (one drive)
    vdd = lambda name, **kw: mkatrtest.variant(disks['dd'], os.path.join(out, 'atrtest-dd-%s.atr' % name), labels, **kw)
    empty1dd = vdd('empty1', d2_size=256, disk_id=1, flip=3, empty=(501, 503))
    empty2dd = vdd('empty2', d2_size=256, disk_id=2, empty=(500, 503))
    for name, osname, mem, atr, atr2, keys, chk in (
            ('OS-B NTSC sd two drives, printer', 'OS-B NTSC', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, files=1)),
            ('OS-A NTSC sd two drives, printer', 'OS-A NTSC', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, files=1)),
            ('800XL XL OS sd two drives, printer', 'XL OS', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, files=1)),
            ('OS-B NTSC sd 16K printer', 'OS-B NTSC', '16K', prn, None, False, dict(printed=True, files=1)),
            # a file per print: the test disk's two passes print about half
            # a second apart (one file, above: the firmware starts a new one
            # after 10 s); with the model's pause at 0.3 s, a file each
            ('OS-B NTSC sd 16K printer, a new file after 0.3 s', 'OS-B NTSC', '16K', prn, None, False,
             dict(printed=True, prn_gap_ms=300, files=2)),
            ('800XL XL OS sd two drives, printer, a new file after 0.3 s', 'XL OS', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, prn_gap_ms=300, files=2)),
            # the cart's printer switched off: the same disks print to the
            # real SIO bus (error 138: no printer there), the drives are
            # still the cart's
            ('OS-B NTSC sd two drives, printer off', 'OS-B NTSC', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, printer_off=True)),
            ('OS-A NTSC sd two drives, printer off', 'OS-A NTSC', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, printer_off=True)),
            ('800XL XL OS sd two drives, printer off', 'XL OS', '48K', two, disks['data'], False,
             dict(d2='dd', printed=True, printer_off=True)),
            ('OS-B NTSC sd 16K printer off', 'OS-B NTSC', '16K', prn, None, False,
             dict(printed=True, printer_off=True)),
            # (a disk that doesn't print: nothing changes for it)
            ('OS-B NTSC sd one drive, printer off', 'OS-B NTSC', '48K', sd, None, False, dict(printer_off=True)),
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
             dict(disk_id=1, flip_ids=[1, 1, 1, 1, 1])),
            # (each pass flips twice here too)
            ('OS-B NTSC two disks, empty sector auto-flip', 'OS-B NTSC', '48K', empty1, empty2, False,
             dict(d2='sd', disk_id=1, flips=4, flip_ids=[2, 2, 1, 0, 1])),
            ('800XL XL OS two disks, empty sector auto-flip', 'XL OS', '48K', empty1, empty2, False,
             dict(d2='sd', disk_id=1, flips=4, flip_ids=[2, 2, 1, 0, 1])),
            ('OS-B NTSC two disks, sector empty on both, auto-flip', 'OS-B NTSC', '48K', empty1, empty2c, False,
             dict(d2='sd', disk_id=1, flip_ids=[0, 0, 1, 0, 1])),
            ('OS-B NTSC DOS 2 disk and another, empty sector auto-flip', 'OS-B NTSC', '48K', emptydos, empty2, False,
             dict(d2='sd', disk_id=1, flip_ids=[0, 0, 1, 0, 1])),
            ('OS-B NTSC one disk, empty sector auto-flip', 'OS-B NTSC', '48K', empty0, None, False,
             dict(disk_id=1, flip_ids=[0, 0, 1, 0, 1])),
            ('OS-B NTSC two dd disks, empty sector auto-flip', 'OS-B NTSC', '48K', empty1dd, empty2dd, False,
             dict(fmt='dd', d2='dd', disk_id=1, flips=4, flip_ids=[0, 0, 0, 0, 0]))):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        xl = ostype == 'xl'
        r = run_altirra.run(a.rom if keys is False else swap_key_rom(a.rom, d, keys), path, ostype, atr,
                            mem='64K' if xl else mem, pal='PAL' in osname, done=done,
                            frames=8000 if xl else 5000,	# (the auto-flip check's pauses: 1100 frames)
                            timeout=300 if xl else 150, keep=d, hardware='800xl' if xl else '800', basic=xl,
                            atr2=atr2, printer_on=not chk.get('printer_off'), prn_gap_ms=chk.get('prn_gap_ms', 10000))
        p = check_testdisk(r, chk.pop('fmt', 'sd'), mem, **chk)
        print('%-48s %s  (%d commands through the trap: %d D1:, %d D2:, %d P:; disk %s booted; %d swaps; %d auto-flips; %d bytes printed in %d files; %d P: on the real bus)'
              % (name, 'PASS' if not p else 'FAIL', len(r['all_commands']), len(r['commands']),
                 sum(c[0] == 0x32 for c in r['all_commands']), sum(c[0] == 0x40 for c in r['all_commands']),
                 r['res'][30] if r['res'] else '?', r['swaps'], r['flips'], len(r['printer']), len(r['printer_files']), r['real_p']))
        if os.environ.get('A8PC_GAPS'):
            print('    pauses between records, ms:', r['printer_gaps'])
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # the ATR header's write-protect flag: on D1:'s image (one drive), and on
    # D2:'s with D1:'s unprotected (the runs above: no flag, every write works)
    wp_sd = protected_copy(sd, os.path.join(out, 'atrtest-sd-wp.atr'))
    wp_two = v('wp-two', d2_size=256, d2_seed=mkatrtest.DATA_SEED)
    wp_data = protected_copy(disks['data'], os.path.join(out, 'atrdata-dd-wp.atr'))
    for name, osname, atr, atr2 in (
            ('OS-B NTSC sd write-protected', 'OS-B NTSC', wp_sd, None),
            ('OS-B NTSC sd two drives, D2: write-protected', 'OS-B NTSC', wp_two, wp_data),
            ('800XL XL OS sd write-protected', 'XL OS', wp_sd, None)):
        if osname not in oses or not pick(name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
        xl = ostype == 'xl'
        r = run_altirra.run(a.rom, path, ostype, atr, mem='64K' if xl else '48K', done=done,
                            frames=6000 if xl else 3000, timeout=300 if xl else 150, keep=d,
                            hardware='800xl' if xl else '800', basic=xl, atr2=atr2)
        p = check_protected(r, atr2 is not None)
        print('%-48s %s  (%d commands through the trap; writes answered $90: %d; status byte 0: $%02X%s)'
              % (name, 'PASS' if not p else 'FAIL', len(r['all_commands']),
                 sum(c[1] in (0x50, 0x57) and c[3] == 0x90 for c in r['all_commands']),
                 r['res'][8] if r['res'] else 0, ', D2: $%02X' % r['res'][31] if r['res'] and atr2 else ''))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    # the deferred VBI during a fast load (vbitest.asm), at three answer times:
    # the cart's own, and two that put the reads elsewhere against the frame
    vbi_atr = None
    for name, osname, busy in [('%s %s deferred VBI, answer in %d' % (hw, o, busy), o, busy)
                               for o, hw in (('OS-B NTSC', '800'), ('OS-A NTSC', '800'), ('XL OS', '800XL')) for busy in (25, 500, 1600)]:
        if osname not in oses or not pick(name):
            continue
        if not vbi_atr:
            vbi_atr, obj, lab = (os.path.join(out, 'vbitest.' + e) for e in ('atr', 'obj', 'lab'))
            subprocess.run([MADS, os.path.join(HERE, 'vbitest.asm'), '-o:' + obj, '-t:' + lab], check=True, stdout=subprocess.DEVNULL)
            img = open(obj, 'rb').read().ljust(720 * 128, b'\xE5')
            open(vbi_atr, 'wb').write(mkatrtest.atr_header(len(img), 128) + img)
        path, ostype = oses[osname]
        xl = ostype == 'xl'
        r = run_altirra.run(a.rom, path, ostype, vbi_atr, mem='64K' if xl else '48K', done=rom_labels(vbi_atr[:-3] + 'rom')['DONE'], frames=1500,
                            timeout=150, keep=os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name)), hardware='800xl' if xl else '800', basic=xl, busy=busy)
        res, p = r['res'], []
        if r['state'] != 'done' or not res or res[0] != ord('V'):
            p.append('did not finish (%s)' % r['state'])
        else:
            for what, frames, n in ('the deferred VBI', res[1], res[2]), ("the deferred VBI's own reads", res[6], res[7]):
                if n < frames // 8:	# one in every 8th frame
                    p.append('%s: %d in %d frames of reads, want %d or more' % (what, n, frames, frames // 8))
            if res[3] != 8 or res[4] != 8 or not res[5]:
                p.append("%d good reads of 8 with the VBI off, %d with the program's own, which ran %d times" % (res[3], res[4], res[5]))
            if res[8]:
                p.append("%d of 160 calls came back with another status than theirs: the deferred VBI's own SIO call was inside them" % res[8])
            if r['missed']:
                p.append('%d D1: commands went to the real SIO bus, past the trap' % r['missed'])
        print('%-48s %s  (%s)' % (name, 'PASS' if not p else 'FAIL', 'deferred VBI %d in %d frames, with SIO %d in %d' % (res[2], res[1], res[7], res[6]) if res else r['state']))
        for x in p:
            print('    ' + x)
        fails += bool(p)

    for name, osname, fmt, mem, pal in cases:
        if not pick(name):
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
            if not pick(name):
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
    # the cart's reset button (resetbutton.py)
    fails += resetbutton.run_cases(MADS, a.rom, rom_labels(a.rom), oses, out, pick)
    # bank 3 RAM: the menu's RAM probe on 16K to 48K machines, key K and the
    # launches with the cart as the RAM at $8000-$BFFF (bank3.py)
    fails += bank3.run_cases(a.rom, rom_labels(a.rom), oses, out, disks['sd'], done, sys.modules[__name__], pick)
    # the text reader (reader.py)
    fails += reader.run_cases(a.rom, rom_labels(a.rom), oses, out, disks['sd'], menu_names, pick)
    # the image formats beyond ATR and XFD: ATX (formats.py)
    fails += formats.run_cases(MADS, a.rom, oses, out, pick)
    print('runs in', out)
    print('%d failure(s)' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
