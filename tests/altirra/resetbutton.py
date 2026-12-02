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
Remember and the BASIC switch on (the menu shows both on row 23, the switch
line), a game is started and the button pressed: the menu that comes back
must show neither, and R must switch Remember on again (BASIC stays off).
The printer switch is the one the button keeps: PRINTER on the switch line
must be as it was, on in these cases, and off in the "printer off" ones,
which start with it off.

"The firmware before" cases are controls with the model behaving as the
firmware did before the reset sled (RD5 high while the Pico boots, then the
menu's ROM at once): they must fail, each for the reason found then.

On a 400/800 every run also watches for the menu's ROM being run from
where the program was (the 6502 in $A000-$BFFF after the menu's ROM came
back, before RESET: not from the menu's start), which is how the firmware
before the sled failed a cartridge game. Where the 6502 goes from there
depends on the menu's bytes at that address: with the menu ROM of 16302bb
(md5 7c1fd4f9) the cartridge game's run ends in a jam at $000B, with the
ROMs that have the switch line on row 22 (0e13b062, 83946aba) it comes
through to the menu after RESET. So the control fails on the cause, not on
what it happened to lead to with one ROM. With the sled the 6502 never
meets the menu's ROM there.
"""
import os
import shutil
import subprocess
import sys

import mkatrtest
import run_altirra

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import mkcas  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
LIST_ROW = 5	# the menu's first directory row (DIR_START_ROW)
NAME = 'DISK.ATR'	# the model's first directory entry
SCREEN = 0x9C40	# graphics 0 with a cartridge at $A000 (48K or more)
KEY_R = 0x28

# resettest.asm's mode bits
IRQ, HIGH_LOOP, HIGH_VBI, PAGE6, RAM_LOOP, LATE_IRQ = 1, 2, 4, 8, 16, 32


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
             remember=False, printer=True):
    """One run. kind: 'atr', 'xex', 'cart' (resettest.asm that way), 'cas' (it
    as a tape's boot file: every VBI then goes through the tape's trap), 'xboot'
    (X in the menu, the button 6 s later) or 'menu' (the button with the menu
    up). reset: the RESET key, wait frames after the cartridge serves again.
    sled: False is the firmware before the reset sled. remember (with 'xex'):
    Remember and the BASIC switch are on at the start; the screen is saved
    before the game is started (before.bin), in the menu that comes back
    (after.bin), where R is then pressed, and with Remember on again
    (ron.bin), and rows 0, 22 (the switch line) and 23 of all three are
    checked. printer: the printer switch at the start, which must be the
    same on all three. Returns (problems, the run)."""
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
    elif kind == 'cas':
        # the same program as a tape's boot file (the cassette boot's header
        # is the disk boot's), loaded through the tape's VBI trap; a key for
        # the OS's wait after its beep: SPACE into CH while its cassette boot
        # flag (CASSBT) is set
        boot = open(build(mads, 'atr', mode, d), 'rb').read()[16:]
        kw = dict(cas=os.path.join(d, 'resettest.cas'))
        frames = max(frames, 3000)	# (the OS's leader wait before the first record: ~10 s)
        open(kw['cas'], 'wb').write(mkcas.boot_tape(boot[:boot[1] * 128]))
        osdata = open(osrom, 'rb').read()
        cmds.append('bx -n "pc=$%04X and db($2fc)=$ff and db($%04X)>0" "e 2fc 21"'
                    % (osdata[-6] | osdata[-5] << 8, 0x03EA if xl else 0x4B))
    elif kind == 'xex' and remember:
        # RETURN on the file once the menu has been up a while, the screen
        # saved first
        kw = dict(menu=True, xex=build(mads, 'xex', mode, d), xex_in_menu=True, remember=True, basic_want=True,
                  printer_on=printer)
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
        # back in the menu: a few rounds of its main loop (@t2 counts them),
        # the screen saved and R pressed; with Remember on (the menu's
        # remember_on) a few rounds more, saved again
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
    if not xl:
        # (400/800) the menu's ROM run from where the program was: the 6502
        # in it after it came back without the sled (phase 3), before RESET.
        # Once, with the registers
        cmds += ['r @t3 0',
                 'bx "@t3=0 and @t1=0 and db($D7FE)=3 and pc>=$A000 and pc<$C000" "r @t3 1; .echo A8PC_ROM_UNDER; r; g"']
    r = run_altirra.run(rom, osrom, ostype, atr, mem='64K' if xl else '48K', frames=frames, timeout=150, keep=d,
                        hardware='800xl' if xl else '800', basic=xl, trace=False, extra_cmds=cmds,
                        done_cond=done_cond, sled=sled, **kw)
    p = []
    log = r['log']
    if 'A8PC_ROM_UNDER' in log:
        where = log.split('A8PC_ROM_UNDER', 1)[1].strip().splitlines()[0]
        p.append('the 6502 ran the menu\'s ROM from where the program was, before RESET: ' + ' '.join(where.split()))
    if 'A8PC_JAM' in log:
        where = log.split('A8PC_JAM', 1)[1].strip().splitlines()[0]
        p.insert(0, 'the 6502 ran into a jam opcode: ' + ' '.join(where.split()))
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
            p += ['%s: %s' % (what, x) for x in run_altirra.fixed_rows(open(path, 'rb').read(), basic, printer, rem)]
        # the menu asked once when it came back ($0A), and once more at R
        since = [int(line.rsplit('($', 1)[1][:-1], 16) & 0xFF for line in log.splitlines()
                 if line.startswith('@a+$C0000 = ') and '($' in line]
        if since.count(0x0A) != 2 or 0x0B in since or 0x09 in since:
            p.append('menu commands since the button: %s, want $0A twice (asked, R), no $0B, no $09'
                     % ' '.join('$%02X' % c for c in since))
    return p, r


# (name, machine, kind, mode, RESET pressed, the firmware's sled, must pass);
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
    # the button forgets Remember (and the BASIC switch)
    ('Remember on, XEX game, RESET: forgotten, R switches it on again', 'OS-B NTSC', 'xex', 0, True, True, True),
    ('Remember on, XEX game, RESET: forgotten, R switches it on again', 'XL OS', 'xex', 0, True, True, True),
    # ... but keeps the printer switch
    ('Remember on, printer off, XEX game, RESET: forgotten, the printer still off', 'OS-B NTSC', 'xex', 0, True, True, True),
    ('Remember on, printer off, XEX game, RESET: forgotten, the printer still off', 'XL OS', 'xex', 0, True, True, True),
    # controls, the firmware before: the menu's RESET routine (CASINI) calls
    # its wait code in page 6; the menu's ROM appears under the running
    # cartridge game; RD5 high with the bus undriven under a VBI routine
    ('the firmware before: XEX game that uses page 6, RESET', 'OS-B NTSC', 'xex', PAGE6, True, False, False),
    ('the firmware before: cartridge game, RESET', 'OS-B NTSC', 'cart', 0, True, False, False),
    ('the firmware before: disk game, VBI routine at $B100, RESET', 'OS-B NTSC', 'atr', HIGH_VBI, True, False, False),
    # a tape: the program booted from a CAS file. With a tape the VBI is the
    # trap's, 60 times a second: its routine must not be in the cartridge's
    # window, which nobody drives while the button is down (in 838eb7a it
    # was: a jam within a frame, every time)
    ('tape game, RESET', 'OS-B NTSC', 'cas', 0, True, True, True),
    ('tape game, RESET', 'OS-A NTSC', 'cas', 0, True, True, True),
    ('tape game, RESET', 'XL OS', 'cas', 0, True, True, True),
    # an XL/XE (RESET is a real reset there; no sled, RD5 low until the menu is served)
    ('disk game, RESET', 'XL OS', 'atr', 0, True, True, True),
    ('XEX game that uses page 6, RESET', 'XL OS', 'xex', PAGE6, True, True, True),
    ('cartridge game, RESET', 'XL OS', 'cart', 0, True, True, True),
    ('X=Boot, RESET', 'XL OS', 'xboot', 0, True, True, True),
]


def run_cases(mads, rom, labels, oses, out, only=None):
    """Runs the cases whose machine's OS is there (oses: run_all.find_os);
    prints a line each; returns the number of unexpected results."""
    fails = 0
    for n, (what, osname, kind, mode, reset, sled, must_pass) in enumerate(CASES):
        name = 'reset button %s: %s' % ('800XL' if osname == 'XL OS' else '800 ' + osname.split()[0], what)
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        p, r = run_case(mads, rom, labels, path, ostype, os.path.join(out, 'reset_button_%02d' % n), kind, mode, reset, sled,
                        remember=what.startswith('Remember on'), printer='printer off' not in what)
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
