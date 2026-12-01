"""Bank 3 RAM in Altirra (docs/superpowers/specs/2026-11-29-bank3-design.md),
with the real OS ROMs and the cart's model (a8pc400.atdevice.in).

The RAM probe (do_ram_probe) on an 800 with 16K to 48K, and on an 800XL,
which has no probe. Each run starts the menu, presses '?' twice (the
diagnostics' second page: the RAM line on row 6), keeps the screen, and
presses RETURN on the test disk, which must then boot and pass as it does
without the probe: the probe changes no RAM. Checked: the compares the
probe passed at $4000, $6000 and $8000 and the OS's RAMSIZ, as the model
got them (CART_CMD_RAM_REPORT); the model's verdict (the firmware's
bank3_decide, with the Pico's view of the bus taken as whole: the model has
no bus); the line on row 6.

The switch (key K) and the launches. K is pressed, its line on row 6 is
kept, then a launch key. On a 32K 800 the cart must then be the RAM at
$8000-$BFFF (the model's two RAM layers; "A8PC_BANKRAM" in the log):
- the test disk (RETURN) boots and finds what a 48K 800 has: RAMTOP and
  RAMSIZ $C0, RAM at $A000;
- X=Boot: the trap in place, RAMTOP $C0; with the printer switched off the
  cart is nothing but the RAM, and the OS's own power-on test counts 48K;
- an XEX whose only segment is at $9000: it runs there, finds RAMTOP $C0
  and reads back what it writes at $8000, $A123 and $BB00.
Controls: with the switch off the same XEX never starts and the test disk
finds 32K; K twice leaves it as it started; on a 48K and on a 16K 800 K is
refused with its reason, and the machine is as it was. How the switch
starts on a 32K machine is the firmware's BANK3_AUTO (run_altirra.BANK3_AUTO:
on by itself, K switches it off), so the cases say which state they want
and K is pressed as often as that takes.

Used by run_all.py (run_cases)."""
import os

import run_altirra

KEY_DIAG, KEY_RETURN, KEY_K, KEY_X = 0x66, 0x0C, 0x05, 0x16
STEP_BYTE = 0x06FE	# the harness's count of the keys it has pressed (as run_all.py's)
SCREENS = {'16K': 0x3C40, '24K': 0x5C40, '32K': 0x7C40, '40K': 0x9C40, '48K': 0x9C40, '64K': 0x9C40}

# (name, OS, hardware, memory, compares passed at $4000/$6000/$8000, RAMSIZ,
# verdict, what the test disk must find)
# 40K: RAM to $9FFF, so the lower half of bank 3 answers: a card. 24K: an 8K
# card in the second slot
CASES = (
    ('800 OS-B 48K: card', 'OS-B NTSC', '800', '48K', (16, 16, 16), 0xA0, 2, '48K'),
    ('800 OS-B 32K: free', 'OS-B NTSC', '800', '32K', (16, 16, 0), 0x80, 1, '32K'),
    ('800 OS-B 16K: no bank 2', 'OS-B NTSC', '800', '16K', (0, 0, 0), 0x40, 3, '16K'),
    ('800 OS-B 40K: card', 'OS-B NTSC', '800', '40K', (16, 16, 16), 0xA0, 2, '40K'),
    ('800 OS-B 24K: odd', 'OS-B NTSC', '800', '24K', (16, 0, 0), 0x60, 4, None),
    ('800 OS-A 32K: free', 'OS-A NTSC', '800', '32K', (16, 16, 0), 0x80, 1, '32K'),
    ('800 OS-A 48K: card', 'OS-A NTSC', '800', '48K', (16, 16, 16), 0xA0, 2, '48K'),
    ('800XL: no probe', 'XL OS', '800xl', '64K', None, None, 5, '48K'),
)

# (name, OS, memory, the switch wanted: 'on', 'off', 'back' (switched over
# twice: as it started) or 'refused' (K pressed once on a machine that can't
# have it), the launch, must pass)
# The firmware's BANK3_AUTO (run_altirra.BANK3_AUTO) decides how the switch
# starts on a 32K machine, so how often K is pressed for 'on' and 'off'.
# launches: 'disk' RETURN on the test disk; 'x' X=Boot; 'xoff' X=Boot with the
# printer switched off (the cart has nothing to do but the RAM); 'xex' RETURN
# on the bank 3 XEX
LAUNCHES = (
    ('800 OS-B 32K, on, the test disk: 48K', 'OS-B NTSC', '32K', 'on', 'disk', True),
    ('800 OS-A 32K, on, the test disk: 48K', 'OS-A NTSC', '32K', 'on', 'disk', True),
    ('800 OS-B 32K, off, the test disk: 32K', 'OS-B NTSC', '32K', 'off', 'disk', True),
    ('800 OS-B 32K, K twice, the test disk', 'OS-B NTSC', '32K', 'back', 'disk', True),
    ('800 OS-B 48K, K: refused, a RAM card', 'OS-B NTSC', '48K', 'refused', 'disk', True),
    ('800 OS-B 16K, K: refused, 16K', 'OS-B NTSC', '16K', 'refused', 'disk', True),
    ('800 OS-B 32K, on, X=Boot: 48K', 'OS-B NTSC', '32K', 'on', 'x', True),
    ('800 OS-B 32K, on, X=Boot, printer off: only the RAM, 48K', 'OS-B NTSC', '32K', 'on', 'xoff', True),
    ('800 OS-A 32K, on, X=Boot, printer off: only the RAM, 48K', 'OS-A NTSC', '32K', 'on', 'xoff', True),
    ('800 OS-B 32K, on, an XEX at $9000', 'OS-B NTSC', '32K', 'on', 'xex', True),
    ('800 OS-A 32K, on, an XEX at $9000', 'OS-A NTSC', '32K', 'on', 'xex', True),
    ('control: 800 OS-B 32K, off, the XEX at $9000 must not start', 'OS-B NTSC', '32K', 'off', 'xex', False),
)


def switch_plan(want):
    """(times K is pressed, the switch after each press, the switch at the
    launch) for a 32K machine; 'refused': one press, never on."""
    start = run_altirra.BANK3_AUTO
    if want == 'refused':
        return 1, [None], False
    presses = {'on': 0 if start else 1, 'off': 1 if start else 0, 'back': 2}[want]
    states = [start != (n % 2 == 0) for n in range(presses)]
    return presses, states, states[-1] if states else start


XEX_AT = 0x9000
XEX_STARTED = 'pc=$%04X and db($0600)=$58 and db($0603)=$21' % (XEX_AT + 0x40)


def bank3_xex(path):
    """An XEX with one segment at $9000, in bank 3: it keeps RAMTOP at $0604,
    writes $5A to $A123, $C3 to $8000 and $3C to $BB00 and keeps what it
    reads back at $0605-$0607 (each after another byte has been on the bus),
    then writes "XEX!" to $0600 and stays at $9040."""
    code = bytes([0xA5, 0x6A, 0x8D, 0x04, 0x06])
    for n, (addr, value) in enumerate(((0xA123, 0x5A), (0x8000, 0xC3), (0xBB00, 0x3C))):
        lo, hi = addr & 0xFF, addr >> 8
        code += bytes([0xA9, value, 0x8D, lo, hi, 0xA9, 0x00, 0xAD, lo, hi, 0x8D, 0x05 + n, 0x06])
    code += b''.join(b'\xA9' + bytes([c]) + b'\x8D' + bytes([i]) + b'\x06' for i, c in enumerate(b'XEX!'))
    assert len(code) == 0x40
    code += bytes([0x4C, 0x40, XEX_AT >> 8])
    end = XEX_AT + len(code) - 1
    open(path, 'wb').write(b'\xFF\xFF' + XEX_AT.to_bytes(2, 'little') + end.to_bytes(2, 'little') + code
                           + b'\xE0\x02\xE1\x02' + XEX_AT.to_bytes(2, 'little'))
    return path


def _steps(labels):
    at = lambda step, cond: 'pc=$%04X and db($%04X)=%d and %s' % (labels['START.MAIN_LOOP'], STEP_BYTE, step, cond)
    press = lambda key, step: 'f 2fc L1 %02X; f %04X L1 %02X' % (key, STEP_BYTE, step)
    return at, press


def probe_cmds(labels, d, screen):
    at, press = _steps(labels)
    diag = lambda v: 'db($%02X)=%d' % (labels['DIAG_ON'], v)
    return ['bp -n $%04X "? @a+$C0000"' % labels['WFC_GO'],
            'bx -n "%s" "%s"' % (at(0, diag(0)), press(KEY_DIAG, 1)),
            'bx -n "%s" "%s"' % (at(1, diag(1)), press(KEY_DIAG, 2)),
            'bx -n "%s" ".writemem %s %04X L3C0; %s"' % (at(2, diag(2)), os.path.join(d, 'ram.bin'), screen, press(KEY_RETURN, 3))]


def launch_cmds(labels, d, screen, states, launch_key):
    """K pressed once per entry of states (each press once the one before
    has its line on row 6: "48K: ON", "48K: off" or "48K: no, ..."), the
    screen kept with the last line, then the launch key."""
    at, press = _steps(labels)
    row6 = screen + 240
    # the line after a press: "48" in screen codes, and its 6th character
    line = lambda on: 'db($%04X)=$14 and db($%04X)=$18 and db($%04X)=$%02X' % (
        row6, row6 + 1, row6 + 5, {True: 0x2F, False: 0x6F, None: 0x6E}[on])
    cmds = ['bp -n $%04X "? @a+$C0000"' % labels['WFC_GO']]
    cond = 'db($%04X)=0' % row6	# (blank until K)
    for n, on in enumerate(states):
        cmds.append('bx -n "%s" "%s"' % (at(n, cond), press(KEY_K, n + 1)))
        cond = line(on)
    save = '.writemem %s %04X L3C0; ' % (os.path.join(d, 'k.bin'), screen) if states else ''
    cmds.append('bx -n "%s" "%s%s"' % (at(len(states), cond), save, press(launch_key, len(states) + 1)))
    return cmds


def check_probe(r, d, passes, ramsiz, verdict):
    p = []
    if passes is None:
        if r['ram'] or r['verdict']:
            p.append('a probe report on an XL/XE (compares %s, verdict %s): want none' % (r['ram'], r['verdict']))
    else:
        want = passes[0] | passes[1] << 8 | passes[2] << 16
        if r['ram'] != [want]:
            p.append('compares passed at $4000/$6000/$8000: %s, want one report, %s' % (
                ', '.join('%d/%d/%d' % (v & 255, v >> 8 & 255, v >> 16) for v in r['ram']) or 'no report', '%d/%d/%d' % passes))
        if r['ramsiz'] != [ramsiz]:
            p.append('RAMSIZ reported: %s, want $%02X' % (' '.join('$%02X' % v for v in r['ramsiz']) or 'none', ramsiz))
        if r['verdict'] != [verdict]:
            p.append('verdict %s, want %d' % (r['verdict'], verdict))
        # bank 3's four addresses read as open bus (their own high bytes) where
        # nothing is there, and as RAM's bytes where a card is; the pass with
        # RD4 high finds what the first did (Altirra's 800 has no RD4 from
        # this device: on the real machine a card must then pass nothing)
        empty = passes[2] == 0
        if r['open3'] != [4 if empty else 0]:
            p.append('bank 3 addresses read as open bus: %s, want %d' % (r['open3'], 4 if empty else 0))
        if r['rdhigh'] != [passes[2]]:
            p.append('bank 3 compares passed in the RD4 pass: %s, want %d' % (r['rdhigh'], passes[2]))
    path = os.path.join(d, 'ram.bin')
    if not os.path.exists(path):
        return p + ['the screen with the RAM line was not saved (the second "?")']
    row6 = open(path, 'rb').read()[240:280]
    # ("free" with BANK3_AUTO: the switch is on by itself, and the line says so)
    exp = run_altirra.screen_codes(run_altirra.RAM_LINES[7 if verdict == 1 and run_altirra.BANK3_AUTO else verdict]).ljust(40, b'\0')
    if row6 != exp:
        p.append('row 6 after "?" twice: %s, want the RAM line %s' % (row6.hex(' '), exp.hex(' ')))
    return p


def check_launch(r, d, mem, line, launch, served, checks):
    p = []
    if line is not None:
        path = os.path.join(d, 'k.bin')
        if not os.path.exists(path):
            p.append('the screen with K\'s line was not saved')
        else:
            row6 = open(path, 'rb').read()[240:280]
            exp = run_altirra.screen_codes(run_altirra.K_LINES[line]).ljust(40, b'\0')
            if row6 != exp:
                p.append('row 6 after K: %s, want %s' % (row6.hex(' '), exp.hex(' ')))
            # bank 3's mark: "48K" in the gap of the logo's top line (row 0,
            # columns 17-19) while it is on, blank otherwise; the rest of the
            # row is the logo's
            row0 = open(path, 'rb').read()[0:40]
            logo = run_altirra.screen_codes('   _   ___ ___ _       ___          _   ')
            mark = run_altirra.screen_codes('48K') if line == 0 else bytes(3)
            if row0 != logo[:17] + mark + logo[20:]:
                p.append('row 0 after K: %s, want the logo with %s at columns 17-19' % (row0.hex(' '), 'its "48K"' if line == 0 else 'blanks'))
    if r['bank3'] != ([1] if served else []):
        p.append('launches with bank 3 RAM: %s, want %s' % (r['bank3'], [1] if served else []))
    # each time K switched it on, the menu's self-test of the cart's RAM ran
    # first and passed all 16 compares (the real code, through the model's RAM)
    if any(v != 16 for v in r['selftest']):
        p.append('the self-test after K reported %s compares: want 16 each time' % r['selftest'])
    if served and not run_altirra.BANK3_AUTO and not r['selftest']:
        p.append('bank 3 went on without the self-test')
    now = '48K' if served else mem	# what the machine is for the program
    if launch == 'disk':
        p += checks.check_testdisk(r, 'sd', now)
    elif launch == 'x':
        p += checks.check_xboot(r, False, False, now)
    elif launch == 'xoff':
        p += checks.check_xboot_off(r, now)
    else:
        if r['state'] != 'done':
            return p + ['the XEX never started (%s)' % r['state']]
        m = r['mem']
        if m is None:
            return p + ['no memory dump']
        if m[0x600:0x604] != b'XEX!':
            p.append('$0600: %s, want "XEX!"' % m[0x600:0x604].hex(' '))
        for what, got, exp in (('RAMTOP as the XEX found it', m[0x604], 0xC0), ('$A123 read back', m[0x605], 0x5A),
                               ('$8000 read back', m[0x606], 0xC3), ('$BB00 read back', m[0x607], 0x3C)):
            if got != exp:
                p.append('%s: $%02X, want $%02X' % (what, got, exp))
    return p


def run_cases(rom, labels, oses, out, disk, done, checks, only=None):
    """Runs the cases whose OS is there; prints a line each; returns the
    number of unexpected results. disk, done: run_all.py's test disk and its
    end address; checks: its module (check_testdisk, check_xboot,
    check_xboot_off)."""
    fails = 0
    for n, (what, osname, hardware, mem, passes, ramsiz, verdict, disk_mem) in enumerate(CASES):
        name = 'RAM probe %s' % what
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, 'bank3_%02d' % n)
        os.makedirs(d, exist_ok=True)
        r = run_altirra.run(rom, path, ostype, disk, mem=mem, hardware=hardware, done=done, frames=5000, timeout=300,
                            keep=d, menu=True, extra_cmds=probe_cmds(labels, d, SCREENS[mem]))
        p = check_probe(r, d, passes, ramsiz, verdict)
        # with BANK3_AUTO the 32K machine's disk gets bank 3 RAM unasked
        auto = run_altirra.BANK3_AUTO and verdict == 1
        if r['bank3'] != ([1] if auto else []):
            p.append('launches with bank 3 RAM: %s, want %s' % (r['bank3'], [1] if auto else []))
        if disk_mem:
            p += checks.check_testdisk(r, 'sd', '48K' if auto else disk_mem)
        elif r['state'] != 'done':
            p.append('the test disk did not finish (%s)' % r['state'])
        print('%-40s %s  (compares %s, RAMSIZ %s, verdict %s)' % (
            name, 'PASS' if not p else 'FAIL',
            ' '.join('%d/%d/%d' % (v & 255, v >> 8 & 255, v >> 16) for v in r['ram']) or 'none',
            ' '.join('$%02X' % v for v in r['ramsiz']) or 'none', ' '.join(map(str, r['verdict'])) or 'none'))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    for n, (what, osname, mem, want, launch, must_pass) in enumerate(LAUNCHES):
        name = 'bank 3 %s' % what
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, 'bank3_launch_%02d' % n)
        os.makedirs(d, exist_ok=True)
        key = {'disk': KEY_RETURN, 'x': KEY_X, 'xoff': KEY_X, 'xex': KEY_RETURN}[launch]
        presses, states, served = switch_plan(want)
        # K's last line: on, off, or the machine's reason
        line = None if not presses else {'48K': 2, '16K': 3}[mem] if want == 'refused' else 0 if served else 1
        cmds = launch_cmds(labels, d, SCREENS[mem], states, key)
        if launch == 'xex':
            r = run_altirra.run(rom, path, ostype, disk, mem=mem, frames=3000, timeout=200, keep=d, menu=True,
                                xex=bank3_xex(os.path.join(d, 'bank3.xex')), xex_in_menu=True, done_cond=XEX_STARTED,
                                extra_cmds=cmds)
        elif launch == 'disk':
            r = run_altirra.run(rom, path, ostype, disk, mem=mem, done=done, frames=5000, timeout=300, keep=d, menu=True,
                                extra_cmds=cmds)
        else:
            r = run_altirra.run(rom, path, ostype, disk, mem=mem, frames=2000, timeout=200, keep=d, menu=True,
                                printer_on=launch == 'x', extra_cmds=cmds)
        p = check_launch(r, d, mem, line, launch, served, checks)
        ok = (not p) == must_pass
        print('%-64s %s  (K pressed %d times; bank 3 launches: %s; ended "%s")' % (name, 'PASS' if ok else 'FAIL', presses, r['bank3'] or 'none', r['state']))
        if must_pass:
            for x in p:
                print('    ' + x)
        elif p:
            print('    as it must: ' + p[0])
        else:
            print('    it passed, but this control must fail')
        fails += not ok
    # Under a cartridge (step 4), with the firmware's BANK3_AUTO: Remember
    # starts its 8K cartridge at power-on, with no key. On a 32K 800 the cart
    # is then also the RAM at $8000-$9FFF: the OS counts 40K (RAMSIZ $A0), as
    # on a 48K 800 with a cartridge. On a 16K 800 nothing changes ($40)
    for n, (osname, mem, served, ramsiz) in enumerate((('OS-B NTSC', '32K', True, 0xA0), ('OS-A NTSC', '32K', True, 0xA0),
                                                       ('OS-B NTSC', '16K', False, 0x40))):
        name = 'bank 3 800 %s %s, Remember starts a cartridge: RAMSIZ $%02X' % (osname.split()[0], mem, ramsiz)
        if not run_altirra.BANK3_AUTO or osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, 'bank3_cart_%02d' % n)
        os.makedirs(d, exist_ok=True)
        r = run_altirra.run(rom, path, ostype, disk, mem=mem, frames=3000, timeout=200, keep=d, menu=True, remember=True, pending=2,
                            game_rom=checks.test_cart(os.path.join(d, 'cart.rom')), done_cond=checks.CART_STARTED,
                            extra_cmds=['bp -n $%04X "? @a+$C0000"' % labels['WFC_GO']])
        p = checks.check_marker(r, b'CART')
        if r['bank3'] != ([1] if served else []):
            p.append('launches with bank 3 RAM: %s, want %s' % (r['bank3'], [1] if served else []))
        if r['mem'] is not None and (r['mem'][0x2E4], r['mem'][0x6A]) != (ramsiz, ramsiz):
            p.append('RAMSIZ $%02X, RAMTOP $%02X: want $%02X both' % (r['mem'][0x2E4], r['mem'][0x6A], ramsiz))
        print('%-64s %s  (bank 3 launches: %s; ended "%s")' % (name, 'PASS' if not p else 'FAIL', r['bank3'] or 'none', r['state']))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    # Remember with bank 3's switch (the record's flags bit 3), a power-on
    # with a disk to start: on a 32K 800 with it on, the menu's REMEMBER
    # offers it, the menu runs K's self-test (BANK3, $D500 = 3), the "48K"
    # mark and K's line are on the screen as RESUME goes out, and the disk
    # gets 48K. With it off the commands are as before (REMEMBER, RESUME,
    # MOUNT), and the disk gets 32K; on a 48K 800 (a RAM card) no offer. A
    # failed self-test (bad: the model's RAM takes no writes) starts nothing:
    # the menu lists its folder, with why on row 6 and no mark
    for n, (what, osname, mem, b3rem, served) in enumerate((
            ('Remember with bank 3 on: the self-test, then 48K', 'OS-B NTSC', '32K', True, True),
            ('Remember with bank 3 off: as before', 'OS-B NTSC', '32K', False, False),
            ('Remember with bank 3 on, a RAM card: no offer', 'OS-B NTSC', '48K', True, False),
            ('Remember with bank 3 on, the self-test fails: no start', 'OS-B NTSC', '32K', True, 'bad'))):
        name = 'bank 3 800 %s, %s' % (mem, what)
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, 'bank3_remember_%02d' % n)
        os.makedirs(d, exist_ok=True)
        screen = SCREENS[mem]
        cmds = ['bp -n $%04X "? @a+$C0000"' % labels['WFC_GO'],
                'bp -n $%04X ".writemem %s %04X L3C0"' % (labels['START.AUTO_START'], os.path.join(d, 'auto.bin'), screen)]
        if served == 'bad':
            # (the menu then lists the folder and waits for a key: GETKEY)
            r = run_altirra.run(rom, path, ostype, disk, mem=mem, done=labels['GETKEY'], frames=3000, timeout=200, keep=d,
                                menu=True, remember=True, pending=4, bank3_rem=True, bank3_bad=True,
                                extra_cmds=cmds + ['bp -n $%04X ".writemem %s %04X L3C0"' % (labels['GETKEY'], os.path.join(d, 'menu.bin'), screen)])
            p = [] if r['state'] == 'done' else ['the menu never listed its folder (%s)' % r['state']]
            cmd = checks.menu_commands(r['log'])[1:]
            if cmd[:4] != [0x0A, 0x33, 0x33, 0x01] or 0x0B in cmd:
                p.append('menu commands %s: want $0A $33 $33 $01, and no RESUME' % ' '.join('$%02X' % c for c in cmd[:8]))
            if r['selftest'] != [0] or r['bank3']:
                p.append('self-tests %s, bank 3 launches %s: want [0] and none' % (r['selftest'], r['bank3']))
            if os.path.exists(os.path.join(d, 'auto.bin')):
                p.append('the menu went to its auto-start (auto.bin written)')
            path_menu = os.path.join(d, 'menu.bin')
            if not os.path.exists(path_menu):
                p.append('the menu\'s screen was not saved')
            else:
                scr = open(path_menu, 'rb').read()
                logo = run_altirra.screen_codes('   _   ___ ___ _       ___          _   ')
                if scr[0:40] != logo:
                    p.append('row 0: %s, want the logo without the mark' % scr[0:40].hex(' '))
                if scr[240:245] != run_altirra.screen_codes('48K: '):
                    p.append('row 6: %s, want the switch\'s line' % scr[240:280].hex(' '))
            print('%-64s %s  (menu commands %s; self-tests %s; ended "%s")' % (
                name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in cmd[:6]), r['selftest'] or 'none', r['state']))
            for x in p:
                print('    ' + x)
            fails += bool(p)
            continue
        r = run_altirra.run(rom, path, ostype, disk, mem=mem, done=done, frames=5000, timeout=300, keep=d, menu=True,
                            remember=True, pending=4, bank3_rem=b3rem, extra_cmds=cmds)
        p = []
        cmd = checks.menu_commands(r['log'])[1:]
        want = [0x0A, 0x33, 0x33, 0x0B, 0x24] if served else [0x0A, 0x0B, 0x24]
        if cmd[:len(want)] != want:
            p.append('menu commands %s: want %s first' % (' '.join('$%02X' % c for c in cmd[:8]), ' '.join('$%02X' % c for c in want)))
        if r['selftest'] != ([16] if served else []):
            p.append('self-tests reported %s, want %s' % (r['selftest'], [16] if served else []))
        if r['bank3'] != ([1] if served else []):
            p.append('launches with bank 3 RAM: %s, want %s' % (r['bank3'], [1] if served else []))
        p += checks.check_testdisk(r, 'sd', '48K' if served or mem == '48K' else mem)
        path_auto = os.path.join(d, 'auto.bin')
        if not os.path.exists(path_auto):
            p.append('the screen as RESUME went out was not saved')
        else:
            scr = open(path_auto, 'rb').read()
            logo = run_altirra.screen_codes('   _   ___ ___ _       ___          _   ')
            mark = run_altirra.screen_codes('48K') if served else bytes(3)
            if scr[0:40] != logo[:17] + mark + logo[20:]:
                p.append('row 0 as RESUME went out: %s, want the logo with %s' % (scr[0:40].hex(' '), '"48K"' if served else 'no mark'))
            row6 = scr[240:280]
            want6 = run_altirra.screen_codes(run_altirra.K_LINES[0]).ljust(40, bytes(1)) if served else bytes(40)
            if row6 != want6:
                p.append('row 6 as RESUME went out: %s, want %s' % (row6.hex(' '), 'the "ON" line' if served else 'blank'))
        print('%-64s %s  (menu commands %s; self-tests %s; bank 3 launches %s; ended "%s")' % (
            name, 'PASS' if not p else 'FAIL', ' '.join('$%02X' % c for c in cmd[:6]), r['selftest'] or 'none',
            r['bank3'] or 'none', r['state']))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    return fails
