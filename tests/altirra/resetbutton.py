#!/usr/bin/env python3
"""The cart's reset button, in Altirra (run_all.py runs these; see its text
and docs/400-800-PORT.md, "The reset button").

The button resets only the cartridge (the Pico's RUN pin): the Atari goes on
with its program. Each case starts a program (resettest.asm: from a disk
image through the SIO trap, from an XEX file through the menu's loader, or as
a cartridge; or X=Boot, or just the menu), has the model press the button
(a8pc400.atdevice.in, press: the cartridge is gone for 250 ms, boots for 20
ms more, then serves again), in most cases presses the Atari's RESET 40
frames after the cartridge is back, and passes when the menu is up again: the
6502 in the menu's main loop with the directory's first name on the screen,
after the button, and not stopped by a jam opcode on the way (a 400/800's
RESET is an interrupt, which a jammed 6502 doesn't take).

The "Remember on" cases: the button forgets Remember. The model starts with
Remember and the BASIC switch on (the menu shows both at the top), a game is
started and the button pressed: the menu that comes back must show neither,
and R must switch Remember on again (BASIC stays off).

The "RESET again" cases: a program that gets to the sled by itself is cold
started by the button alone, and the RESET that the user presses after the
button out of habit then comes while the OS cold starts or the menu starts
(here 28 to 32 frames after the cartridge is back: in the frame or two the
menu takes to draw its screen, where RESET once ran the menu's RESET routine
before its wait code was in page 6). The menu must be up after it.

The "takes RESET for itself" cases: the program points CASINI (with BOOT? =
3), DOSINI and DOSVEC at a routine of its own that never returns. After the
button, RESET must still end in the menu: on a 400/800 the OS's warm start
calls the cartridge's init before any of them, and that is the sled, which
cold starts; an XL/XE's OS cold starts when it finds the cartridge changed.

"The firmware before" cases are controls with the model behaving as the
firmware did before the reset sled (RD5 high while the Pico boots, then the
menu's ROM at once): they must fail, each for the reason found then. One of
them now passes, and must: an XEX game that overwrote page 6, where the
menu's RESET routine called its wait code. The routine now brings the wait
code with it, so the menu's ROM gets there without the sled too.
"""
import os
import shutil
import subprocess

import mkatrtest
import run_altirra

HERE = os.path.dirname(os.path.abspath(__file__))
LIST_ROW = 7	# the menu's first directory row
NAME = 'DISK.ATR'	# the model's first directory entry
SCREEN = 0x9C40	# graphics 0 with a cartridge at $A000 (48K or more)
TOP_LINE = '   _   ___ ___ _       ___          _   '
KEY_R = 0x28


def top_line(basic, remember):
    """The screen's row 0: the logo's first line, with "BASIC" (columns
    17-21) and "REMEMBER" (27-34) in inverse if they're on."""
    row = bytearray(ord(c) - 0x20 for c in TOP_LINE)
    for on, at, text in ((basic, 17, 'BASIC'), (remember, 27, 'REMEMBER')):
        if on:
            row[at:at + len(text)] = bytes((ord(c) - 0x20) | 0x80 for c in text)
    return bytes(row)

# resettest.asm's mode bits
IRQ, HIGH_LOOP, HIGH_VBI, PAGE6, RAM_LOOP, LATE_IRQ, TAKES_RESET = 1, 2, 4, 8, 16, 32, 64


def build(mads, kind, mode, out):
    """resettest.asm as a boot disk ('atr'), an XEX file ('xex') or an 8K
    cartridge ('cart') with this mode byte; returns the file's path."""
    obj, lab = os.path.join(out, kind + '.obj'), os.path.join(out, kind + '.lab')
    args = [mads, os.path.join(HERE, 'resettest.asm'), '-o:' + obj, '-t:' + lab]
    args += {'atr': [], 'xex': ['-d:XEX=1'], 'cart': ['-d:CART=1']}[kind]
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)
    labels = {p[2]: int(p[1], 16) for p in (line.split() for line in open(lab)) if len(p) == 3 and p[0] == '00'}
    data = bytearray(open(obj, 'rb').read())
    base = {'atr': 0x0700, 'xex': 0x2000, 'cart': 0xA000}[kind]
    data[labels['MODE'] - base] = mode
    if kind == 'atr':
        assert data[1] * 128 >= len(data)
        img = bytes(data).ljust(720 * 128, b'\xE5')
        path = os.path.join(out, 'resettest.atr')
        open(path, 'wb').write(mkatrtest.atr_header(len(img), 128) + img)
    elif kind == 'xex':
        end = base + len(data) - 1
        path = os.path.join(out, 'resettest.xex')
        open(path, 'wb').write(bytes([0xFF, 0xFF, base & 0xFF, base >> 8, end & 0xFF, end >> 8]) + bytes(data)
                               + bytes([0xE0, 0x02, 0xE1, 0x02, labels['MAIN'] & 0xFF, labels['MAIN'] >> 8]))
    else:
        assert len(data) == 8192
        path = os.path.join(out, 'resettest.rom')
        open(path, 'wb').write(data)
    return path


def run_case(mads, rom, labels, osrom, ostype, d, kind, mode=0, reset=True, sled=True, wait=40, frames=1500,
             remember=False):
    """One run. kind: 'atr', 'xex', 'cart' (resettest.asm that way), 'xboot'
    (X in the menu, the button 6 s later) or 'menu' (the button with the menu
    up). reset: the RESET key, wait frames after the cartridge serves again.
    sled: False is the firmware before the reset sled. remember (with 'xex'):
    Remember and the BASIC switch are on at the start; the screen is saved
    before the game is started (before.bin), in the menu that comes back
    (after.bin), where R is then pressed, and with Remember on again
    (ron.bin), and all three top lines are checked. Returns (problems, the
    run)."""
    if os.path.exists(d):
        shutil.rmtree(d)	# (a used run folder's flag files would end the run at once)
    os.makedirs(d)
    main = labels['START.MAIN_LOOP']
    xl = ostype == 'xl'
    blank = os.path.join(d, 'blank.atr')
    open(blank, 'wb').write(mkatrtest.atr_header(720 * 128, 128) + bytes(720 * 128))
    atr, kw = blank, {}
    # the model's $D7FE: 0 until the button, 1 down, 2 the sled is served, 3
    # the menu (no sled), 4 the menu after the sled; $D7FD: frames since the
    # cartridge served again. @t0: the debugger pressed the button; @t1: RESET
    cmds = ['r @t0 0', 'r @t1 0',
            # the menu's commands (A where wait_for_cart and wait_for_cart_p meet), once the cartridge is
            # back (for the report only: the debugger's lines don't come in order)
            'bx -n "pc=$%04X and db($D7FE)>=2" "? @a+$C0000"' % labels.get('WFC_GO', labels['WAIT_FOR_CART'])]
    if kind == 'atr':
        atr = build(mads, 'atr', mode, d)
    elif kind == 'xex' and remember:
        # RETURN on the file once the menu has been up a while (the top line
        # is drawn in the main loop), the screen saved first
        kw = dict(menu=True, xex=build(mads, 'xex', mode, d), xex_in_menu=True, remember=True, basic_want=True)
        cmds.append('bx -n "pc=$%04X and db($D7FE)=0 and @frame>=300" ".writemem %s %04X L3C0; f 2fc L1 0c"'
                    % (main, os.path.join(d, 'before.bin'), SCREEN))
    elif kind == 'xex':
        kw = dict(menu=True, xex=build(mads, 'xex', mode, d), xex_in_menu=True)
        cmds.append('bx -n "pc=$%04X and db($D7FE)=0" "f 2fc L1 0c"' % main)	# RETURN on the file
    elif kind == 'cart':
        kw = dict(game_rom=build(mads, 'cart', mode, d), cart_runs=True)
    elif kind == 'xboot':
        kw = dict(menu=True)
        cmds.append('bx -n "pc=$%04X and db($D7FE)=0 and @frame<300" "f 2fc L1 16"' % main)	# X
        cmds.append('bx "@t0=0 and @frame>=700" "r @t0 1; e d7ff b7; g"')
    elif kind == 'menu':
        kw = dict(menu=True)
        cmds.append('bx "@t0=0 and @frame>=400" "r @t0 1; e d7ff b7; g"')
    else:
        raise ValueError(kind)
    if reset:
        cmds.append('bx "@t1=0 and db($D7FE)>=2 and db($D7FD)>=%d" "r @t1 1; .echo A8PC_RESETKEY; .warmreset; g"' % wait)
    done_cond = 'pc=$%04X and db($D7FE)>=3 and @t1=%d' % (main, int(reset))
    if remember:
        # back in the menu: a few rounds of its main loop (@t2 counts them;
        # the top line is drawn there), the screen saved and R pressed; with
        # Remember on (the menu's remember_on) a few rounds more, saved again
        back = done_cond
        step = lambda n, cond, cmd: 'bx "%s and @t2=%d%s" "r @t2 %d; %sg"' % (back, n, cond, n + 1, cmd)
        ron = ' and db($%02X)=1' % labels['REMEMBER_ON']
        cmds += ['r @t2 0', step(0, '', ''), step(1, '', ''),
                 step(2, '', '.writemem %s %04X L3C0; f 2fc L1 %02X; ' % (os.path.join(d, 'after.bin'), SCREEN, KEY_R)),
                 step(3, ron, ''), step(4, ron, ''),
                 step(5, ron, '.writemem %s %04X L3C0; ' % (os.path.join(d, 'ron.bin'), SCREEN))]
        done_cond = back + ' and @t2=6'
    # a jam opcode about to run: only a power cycle gets a 400/800 out of that
    j = lambda n: os.path.join(d, n)
    cmds.append('bx "db($D7FE)>=1 and (db(pc)&$0F)=2 and (db(pc)&$90)!=$80" ".echo A8PC_JAM; r; '
                '.writemem %s 0600 L100; .writemem %s 0 LC000; .writemem %s D500 L100; .logclose; .writemem %s 0 L1"'
                % (j('res.bin'), j('mem.bin'), j('win.bin'), j('done.flag')))
    r = run_altirra.run(rom, osrom, ostype, atr, mem='64K' if xl else '48K', frames=frames, timeout=150, keep=d,
                        hardware='800xl' if xl else '800', basic=xl, trace=False, extra_cmds=cmds,
                        done_cond=done_cond, sled=sled, **kw)
    p = []
    log = r['log']
    if 'A8PC_JAM' in log:
        where = log.split('A8PC_JAM', 1)[1].strip().splitlines()[0]
        p.append('the 6502 ran into a jam opcode: ' + ' '.join(where.split()))
    elif r['state'] != 'done':
        p.append('the menu never came back (%s; the button %s)' % (r['state'], r['button']))
    else:
        m = r['mem']
        screen = m[0x58] | m[0x59] << 8
        row = bytes(m[screen + LIST_ROW * 40:screen + LIST_ROW * 40 + 40])
        if bytes(ord(c) - 0x20 for c in NAME) not in row:
            p.append('the menu\'s list is not on the screen (row %d: %s)' % (LIST_ROW, row.hex()))
        want = [1, 2, 4] if sled and not xl else [1, 3]
        if r['button'] != want:
            p.append('the button went %s, want %s' % (r['button'], want))
        if reset != ('A8PC_RESETKEY' in log):
            p.append('RESET was %spressed' % ('' if 'A8PC_RESETKEY' in log else 'not '))
    if remember:
        for name, what, basic, rem in (('before.bin', 'before the game', True, True),
                                       ('after.bin', 'in the menu after the button', False, False),
                                       ('ron.bin', 'after R', False, True)):
            path = os.path.join(d, name)
            if not os.path.exists(path):
                p.append('%s: the screen was not saved (%s)' % (what, name))
                continue
            row = open(path, 'rb').read()[:40]
            if row != top_line(basic, rem):
                p.append('top line %s: %s, want %s and %s' % (what, row.hex(' '), 'BASIC' if basic else 'no BASIC',
                                                           'REMEMBER' if rem else 'no REMEMBER'))
        # the menu asked once when it came back ($0A), and once more at R
        since = [int(line.rsplit('($', 1)[1][:-1], 16) & 0xFF for line in log.splitlines()
                 if line.startswith('@a+$C0000 = ') and '($' in line]
        if since.count(0x0A) != 2 or 0x0B in since or 0x09 in since:
            p.append('menu commands since the button: %s, want $0A twice (asked, R), no $0B, no $09'
                     % ' '.join('$%02X' % c for c in since))
    return p, r


# (name, machine, kind, mode, RESET pressed, the firmware's sled, must pass,
# and optionally the frames from the cartridge serving again to RESET: 40);
# a name that starts with "Remember on" is run with remember=True
CASES = [
    # the 800 with this firmware: back in the menu every time
    ('disk game, RESET', 'OS-B NTSC', 'atr', 0, True, True, True),
    ('disk game, RESET', 'OS-A NTSC', 'atr', 0, True, True, True),
    ('disk game, IRQs from after the button: no RESET needed', 'OS-B NTSC', 'atr', LATE_IRQ, False, True, True),
    ('disk game running at $B000: no RESET needed', 'OS-B NTSC', 'atr', HIGH_LOOP, False, True, True),
    ('disk game, VBI routine at $B100: no RESET needed', 'OS-B NTSC', 'atr', HIGH_VBI, False, True, True),
    ('XEX game, RESET', 'OS-B NTSC', 'xex', 0, True, True, True),
    ('XEX game that uses page 6, RESET', 'OS-B NTSC', 'xex', PAGE6, True, True, True),
    ('XEX game that uses page 6, RESET', 'OS-A NTSC', 'xex', PAGE6, True, True, True),
    ('cartridge game: no RESET needed', 'OS-B NTSC', 'cart', 0, False, True, True),
    ('cartridge game: no RESET needed', 'OS-A NTSC', 'cart', 0, False, True, True),
    ('cartridge game with a VBI routine: no RESET needed', 'OS-B NTSC', 'cart', HIGH_VBI, False, True, True),
    ('cartridge game running in RAM, RESET', 'OS-B NTSC', 'cart', RAM_LOOP, True, True, True),
    ('X=Boot, RESET', 'OS-B NTSC', 'xboot', 0, True, True, True),
    ('the menu: no RESET needed', 'OS-B NTSC', 'menu', 0, False, True, True),
    ('the menu, RESET', 'OS-B NTSC', 'menu', 0, True, True, True),
    # whatever the program left in the OS's RESET vectors
    ('disk game that takes RESET for itself, RESET', 'OS-B NTSC', 'atr', TAKES_RESET, True, True, True),
    ('disk game that takes RESET for itself, RESET', 'OS-A NTSC', 'atr', TAKES_RESET, True, True, True),
    ('XEX game that takes RESET for itself, RESET', 'OS-B NTSC', 'xex', TAKES_RESET, True, True, True),
    ('XEX game that takes RESET for itself, RESET', 'OS-A NTSC', 'xex', TAKES_RESET, True, True, True),
    # RESET again, while the menu that came by itself is starting
    ('cartridge game, RESET again 28 frames on', 'OS-B NTSC', 'cart', 0, True, True, True, 28),
    ('cartridge game, RESET again 29 frames on', 'OS-B NTSC', 'cart', 0, True, True, True, 29),
    ('cartridge game, RESET again 30 frames on', 'OS-B NTSC', 'cart', 0, True, True, True, 30),
    ('cartridge game, RESET again 31 frames on', 'OS-B NTSC', 'cart', 0, True, True, True, 31),
    ('cartridge game, RESET again 32 frames on', 'OS-B NTSC', 'cart', 0, True, True, True, 32),
    ('cartridge game, RESET again 30 frames on', 'OS-A NTSC', 'cart', 0, True, True, True, 30),
    ('the menu, RESET again 30 frames on', 'OS-B NTSC', 'menu', 0, True, True, True, 30),
    # the button forgets Remember (and the BASIC switch)
    ('Remember on, XEX game, RESET: forgotten, R switches it on again', 'OS-B NTSC', 'xex', 0, True, True, True),
    ('Remember on, XEX game, RESET: forgotten, R switches it on again', 'XL OS', 'xex', 0, True, True, True),
    # controls, the firmware before: the menu's RESET routine (CASINI) called
    # its wait code in page 6 (it brings it along now: this one passes); the
    # program's own RESET routine runs; the menu's ROM appears under the
    # running cartridge game; RD5 high with the bus undriven under a VBI routine
    ('the firmware before, with this ROM: XEX game that uses page 6, RESET', 'OS-B NTSC', 'xex', PAGE6, True, False, True),
    ('the firmware before: XEX game that takes RESET for itself, RESET', 'OS-B NTSC', 'xex', TAKES_RESET, True, False, False),
    ('the firmware before: cartridge game, RESET', 'OS-B NTSC', 'cart', 0, True, False, False),
    ('the firmware before: disk game, VBI routine at $B100, RESET', 'OS-B NTSC', 'atr', HIGH_VBI, True, False, False),
    # an XL/XE (RESET is a real reset there; no sled, RD5 low until the menu is served)
    ('disk game, RESET', 'XL OS', 'atr', 0, True, True, True),
    ('XEX game that uses page 6, RESET', 'XL OS', 'xex', PAGE6, True, True, True),
    ('cartridge game, RESET', 'XL OS', 'cart', 0, True, True, True),
    ('X=Boot, RESET', 'XL OS', 'xboot', 0, True, True, True),
    ('disk game that takes RESET for itself, RESET', 'XL OS', 'atr', TAKES_RESET, True, True, True),
    ('XEX game that takes RESET for itself, RESET', 'XL OS', 'xex', TAKES_RESET, True, True, True),
]


def run_cases(mads, rom, labels, oses, out, only=None):
    """Runs the cases whose machine's OS is there (oses: run_all.find_os);
    prints a line each; returns the number of unexpected results."""
    fails = 0
    for n, (what, osname, kind, mode, reset, sled, must_pass, *wait) in enumerate(CASES):
        name = 'reset button %s: %s' % ('800XL' if osname == 'XL OS' else '800 ' + osname.split()[0], what)
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        p, r = run_case(mads, rom, labels, path, ostype, os.path.join(out, 'reset_button_%02d' % n), kind, mode, reset, sled,
                        remember=what.startswith('Remember on'), **({'wait': wait[0]} if wait else {}))
        ok = (not p) == must_pass
        cmds = [int(line.rsplit('($', 1)[1][:-1], 16) & 0xFF for line in r['log'].splitlines()
                if line.startswith('@a+$C0000 = ') and '($' in line]
        print('%-76s %s  (the button: %s; menu commands since: %s)' % (
            name, 'PASS' if ok else 'FAIL', ' '.join(map(str, r['button'])), ' '.join('$%02X' % c for c in cmds) or 'none'))
        if must_pass:
            for x in p:
                print('    ' + x)
        elif p:
            print('    as it must: ' + p[0])
        else:
            print('    the menu came back, but this control must fail')
        if r.get('dialogs'):
            print('    Altirra windows: ' + r['dialogs'].strip().replace('\n', ' | '))
        fails += not ok
    return fails
