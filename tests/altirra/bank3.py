"""Bank 3 RAM in Altirra (docs/superpowers/specs/2026-11-29-bank3-design.md):
the menu's RAM probe (do_ram_probe) under the real OS ROMs on an 800 with
16K to 48K, and on an 800XL, which has no probe.

Each run starts the menu, presses '?' twice (the diagnostics' second page:
the RAM line on row 6), keeps the screen, and presses RETURN on the test
disk, which must then boot and pass as it does without the probe: the probe
changes no RAM. Checked: the compares the probe passed at $4000, $6000 and
$8000 and the OS's RAMSIZ, as the model got them (CART_CMD_RAM_REPORT); the
model's verdict (the firmware's bank3_decide, with the Pico's view of the
bus taken as whole: the model has no bus); the line on row 6.

Used by run_all.py (run_cases)."""
import os

import run_altirra

KEY_DIAG, KEY_RETURN = 0x66, 0x0C
STEP_BYTE = 0x06FE	# the harness's count of the keys it has pressed (as run_all.py's)

# (name, OS, hardware, memory, the screen's address in the menu, compares
# passed at $4000/$6000/$8000, RAMSIZ, verdict, what the test disk must find)
# 40K: RAM to $9FFF, so the lower half of bank 3 answers: a card. 24K: an 8K
# card in the second slot
CASES = (
    ('800 OS-B 48K: card', 'OS-B NTSC', '800', '48K', 0x9C40, (16, 16, 16), 0xA0, 2, '48K'),
    ('800 OS-B 32K: free', 'OS-B NTSC', '800', '32K', 0x7C40, (16, 16, 0), 0x80, 1, '32K'),
    ('800 OS-B 16K: no bank 2', 'OS-B NTSC', '800', '16K', 0x3C40, (0, 0, 0), 0x40, 3, '16K'),
    ('800 OS-B 40K: card', 'OS-B NTSC', '800', '40K', 0x9C40, (16, 16, 16), 0xA0, 2, '40K'),
    ('800 OS-B 24K: odd', 'OS-B NTSC', '800', '24K', 0x5C40, (16, 0, 0), 0x60, 4, None),
    ('800 OS-A 32K: free', 'OS-A NTSC', '800', '32K', 0x7C40, (16, 16, 0), 0x80, 1, '32K'),
    ('800 OS-A 48K: card', 'OS-A NTSC', '800', '48K', 0x9C40, (16, 16, 16), 0xA0, 2, '48K'),
    ('800XL: no probe', 'XL OS', '800xl', '64K', 0x9C40, None, None, 5, '48K'),
)


def probe_cmds(labels, d, screen):
    at = lambda step, cond: 'pc=$%04X and db($%04X)=%d and %s' % (labels['START.MAIN_LOOP'], STEP_BYTE, step, cond)
    press = lambda key, step: 'f 2fc L1 %02X; f %04X L1 %02X' % (key, STEP_BYTE, step)
    diag = lambda v: 'db($%02X)=%d' % (labels['DIAG_ON'], v)
    return ['bp -n $%04X "? @a+$C0000"' % labels['WFC_GO'],
            'bx -n "%s" "%s"' % (at(0, diag(0)), press(KEY_DIAG, 1)),
            'bx -n "%s" "%s"' % (at(1, diag(1)), press(KEY_DIAG, 2)),
            'bx -n "%s" ".writemem %s %04X L3C0; %s"' % (at(2, diag(2)), os.path.join(d, 'ram.bin'), screen, press(KEY_RETURN, 3))]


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
    path = os.path.join(d, 'ram.bin')
    if not os.path.exists(path):
        return p + ['the screen with the RAM line was not saved (the second "?")']
    row6 = open(path, 'rb').read()[240:280]
    exp = run_altirra.screen_codes(run_altirra.RAM_LINES[verdict]).ljust(40, b'\0')
    if row6 != exp:
        p.append('row 6 after "?" twice: %s, want the RAM line %s' % (row6.hex(' '), exp.hex(' ')))
    return p


def run_cases(rom, labels, oses, out, disk, done, check_testdisk, only=None):
    """Runs the cases whose OS is there; prints a line each; returns the
    number of failures. disk, done, check_testdisk: run_all.py's test disk,
    its end address and its checks."""
    fails = 0
    for n, (what, osname, hardware, mem, screen, passes, ramsiz, verdict, disk_mem) in enumerate(CASES):
        name = 'RAM probe %s' % what
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        d = os.path.join(out, 'bank3_%02d' % n)
        os.makedirs(d, exist_ok=True)
        r = run_altirra.run(rom, path, ostype, disk, mem=mem, hardware=hardware, done=done, frames=5000, timeout=300,
                            keep=d, menu=True, extra_cmds=probe_cmds(labels, d, screen))
        p = check_probe(r, d, passes, ramsiz, verdict)
        if disk_mem:
            p += check_testdisk(r, 'sd', disk_mem)
        elif r['state'] != 'done':
            p.append('the test disk did not finish (%s)' % r['state'])
        print('%-40s %s  (compares %s, RAMSIZ %s, verdict %s)' % (
            name, 'PASS' if not p else 'FAIL',
            ' '.join('%d/%d/%d' % (v & 255, v >> 8 & 255, v >> 16) for v in r['ram']) or 'none',
            ' '.join('$%02X' % v for v in r['ramsiz']) or 'none', ' '.join(map(str, r['verdict'])) or 'none'))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    return fails
