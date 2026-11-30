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
Controls: without K the same XEX never starts, and the test disk finds 32K
(the probe's "free" run above); K twice is off again; on a 48K and on a 16K
800 K is refused with its reason, and the machine is as it was.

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

# (name, OS, memory, times K is pressed, K's line (run_altirra.K_LINES), the
# launch, bank 3 served, must pass)
# launches: 'disk' RETURN on the test disk; 'x' X=Boot; 'xoff' X=Boot with the
# printer switched off (the cart has nothing to do but the RAM); 'xex' RETURN
# on the bank 3 XEX
LAUNCHES = (
    ('800 OS-B 32K, K, the test disk: 48K', 'OS-B NTSC', '32K', 1, 0, 'disk', True, True),
    ('800 OS-A 32K, K, the test disk: 48K', 'OS-A NTSC', '32K', 1, 0, 'disk', True, True),
    ('800 OS-B 32K, K twice: off, 32K', 'OS-B NTSC', '32K', 2, 1, 'disk', False, True),
    ('800 OS-B 48K, K: refused, a RAM card', 'OS-B NTSC', '48K', 1, 2, 'disk', False, True),
    ('800 OS-B 16K, K: refused, 16K', 'OS-B NTSC', '16K', 1, 3, 'disk', False, True),
    ('800 OS-B 32K, K, X=Boot: 48K', 'OS-B NTSC', '32K', 1, 0, 'x', True, True),
    ('800 OS-B 32K, K, X=Boot, printer off: only the RAM, 48K', 'OS-B NTSC', '32K', 1, 0, 'xoff', True, True),
    ('800 OS-A 32K, K, X=Boot, printer off: only the RAM, 48K', 'OS-A NTSC', '32K', 1, 0, 'xoff', True, True),
    ('800 OS-B 32K, K, an XEX at $9000', 'OS-B NTSC', '32K', 1, 0, 'xex', True, True),
    ('800 OS-A 32K, K, an XEX at $9000', 'OS-A NTSC', '32K', 1, 0, 'xex', True, True),
    ('control: 800 OS-B 32K, no K, the XEX at $9000 must not start', 'OS-B NTSC', '32K', 0, None, 'xex', False, False),
)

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


def launch_cmds(labels, d, screen, presses, launch_key):
    """K pressed `presses` times (each once the last one's line is on row 6:
    it starts with "48K:" and its 6th character is O or o for on and off, n
    for a refusal), the screen kept, then the launch key."""
    at, press = _steps(labels)
    row6 = screen + 240
    drawn = 'db($%04X)=$14 and db($%04X)=$18' % (row6, row6 + 1)	# "48" in screen codes
    cmds = ['bp -n $%04X "? @a+$C0000"' % labels['WFC_GO']]
    step = 0
    for n in range(presses):
        # (the second press waits for the first one's line: row 6 is blank before)
        cond = 'db($%04X)=0' % row6 if n == 0 else drawn + ' and db($%04X)=$2F' % (row6 + 5)	# "O" of "ON"
        cmds.append('bx -n "%s" "%s"' % (at(step, cond), press(KEY_K, step + 1)))
        step += 1
    if presses:
        last = drawn + ' and db($%04X)=$%02X' % (row6 + 5, 0x6F if presses == 2 else 0)	# "o" of "off"
        if presses == 1:
            last = drawn
        cmds.append('bx -n "%s" ".writemem %s %04X L3C0; %s"' % (at(step, last), os.path.join(d, 'k.bin'), screen, press(launch_key, step + 1)))
    else:
        cmds.append('bx -n "%s" "%s"' % (at(step, 'db($%04X)=0' % row6), press(launch_key, step + 1)))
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
    if r['bank3']:
        p.append('the model served bank 3 RAM, with the switch never pressed')
    path = os.path.join(d, 'ram.bin')
    if not os.path.exists(path):
        return p + ['the screen with the RAM line was not saved (the second "?")']
    row6 = open(path, 'rb').read()[240:280]
    exp = run_altirra.screen_codes(run_altirra.RAM_LINES[verdict]).ljust(40, b'\0')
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
    if r['bank3'] != ([1] if served else []):
        p.append('launches with bank 3 RAM: %s, want %s' % (r['bank3'], [1] if served else []))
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
        if disk_mem:
            p += checks.check_testdisk(r, 'sd', disk_mem)
        elif r['state'] != 'done':
            p.append('the test disk did not finish (%s)' % r['state'])
        print('%-40s %s  (compares %s, RAMSIZ %s, verdict %s)' % (
            name, 'PASS' if not p else 'FAIL',
            ' '.join('%d/%d/%d' % (v & 255, v >> 8 & 255, v >> 16) for v in r['ram']) or 'none',
            ' '.join('$%02X' % v for v in r['ramsiz']) or 'none', ' '.join(map(str, r['verdict'])) or 'none'))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    for n, (what, osname, mem, presses, line, launch, served, must_pass) in enumerate(LAUNCHES):
        name = 'bank 3 %s' % what
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, 'bank3_launch_%02d' % n)
        os.makedirs(d, exist_ok=True)
        key = {'disk': KEY_RETURN, 'x': KEY_X, 'xoff': KEY_X, 'xex': KEY_RETURN}[launch]
        cmds = launch_cmds(labels, d, SCREENS[mem], presses, key)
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
        print('%-64s %s  (bank 3 launches: %s; ended "%s")' % (name, 'PASS' if ok else 'FAIL', r['bank3'] or 'none', r['state']))
        if must_pass:
            for x in p:
                print('    ' + x)
        elif p:
            print('    as it must: ' + p[0])
        else:
            print('    it passed, but this control must fail')
        fails += not ok
    return fails
