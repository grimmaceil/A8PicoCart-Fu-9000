#!/usr/bin/env python3
"""The image formats beyond ATR and XFD, through the cartridge's SIO trap
(the Altirra model, a8pc400.atdevice.in), against the real OS ROMs.

ATX (VAPI, protected disks). The made-up disk of tests/mkatx.py with
atxtest.asm in its boot sectors: the OS boots it through the trap, and the
program asks for what copy protection asks for (a CRC error with its data
and status, a missing sector, a sector that is on its track twice, weak
data, the time a turn of the disk takes, a write). Run on OS rev. A, rev. B
and the XL OS. Two controls must fail: the same ATX served without the
drive's timing, and the disk as a plain ATR (a copy without the protection).

CAS (tapes). The made-up tape of tests/mkcas.py with castest.asm as its
boot file: the OS's cassette boot loads it through the cartridge's VBI
trap (the harness presses the key the OS waits for after its beep), and
the program reads the rest of the tape through SIOV and through CIO's C:,
then again after a warm start. Run on OS rev. A, rev. B and the XL OS. A
control must fail: the same tape in a cart without the tape's trap (the
OS then waits for a real recorder).

run_all.py runs these cases (run_cases). With real images, which aren't in
git:

  python tests/altirra/formats.py --rom build/rom/A8PicoCart.rom --images DIR
      [--osdir tests/altirra/roms] [--out DIR] [--secs 90] [--only TEXT]

each .atx in DIR is run twice on an 800 (OS rev. B, 48K) and on an 800XL:
through the trap, and in Altirra's own drive with no cartridge (its 810
emulation is the reference). A pass means the program did the same: it
asked both drives for the same sectors and got the same answers to the
end, nothing went past the trap, the CPU still runs, and the RAM it loaded
is the same. A third run serves the image without the timing: for a disk
whose protection needs the timing that must come out different (it is
reported, not judged: not every ATX has such a check). Screenshots of all
three are kept in the run folder. Each .cas in DIR is run through the trap
and in Altirra's own recorder (at the tape's real speed, so the reference
runs for --tapesecs, 420 by default: give a tape its playing time and a
minute); a pass: the tape's records were served (all but two at most: a
program needn't read its last end-of-file record), the run didn't stop,
and the RAM at the end is the reference's.
Environment: ALTIRRA, MADS.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..'))
import mkatx  # noqa: E402
import mkcas  # noqa: E402
import run_altirra  # noqa: E402


def build_atxtest(mads, out):
    """(the made-up ATX with atxtest.asm in its boot sectors, the same disk
    as a plain ATR, the program's FINISHED address)"""
    os.makedirs(out, exist_ok=True)
    obj, lab = os.path.join(out, 'atxtest.obj'), os.path.join(out, 'atxtest.lab')
    subprocess.run([mads, os.path.join(HERE, 'atxtest.asm'), '-o:' + obj, '-t:' + lab],
                   check=True, stdout=subprocess.DEVNULL)
    finished = None
    for line in open(lab):
        parts = line.split()
        if len(parts) == 3 and parts[2] == 'FINISHED':
            finished = int(parts[1], 16)
    boot = open(obj, 'rb').read()
    assert boot[1] * 128 >= len(boot)
    atx, atr = os.path.join(out, 'atxtest.atx'), os.path.join(out, 'atxtest-plain.atr')
    open(atx, 'wb').write(mkatx.image(boot))
    open(atr, 'wb').write(mkatx.plain_atr(boot))
    return atx, atr, finished


def check_atxtest(r, pal=False):
    """Problems with a run of atxtest.asm (its header says what is where)."""
    p = []
    res = r['res']
    if r['state'] != 'done' or res is None:
        return ['the test program didn\'t finish: %s' % r['state']]
    if res[0x1F] != 0xA5:
        p.append('no end marker')
    if r['missed']:
        p.append('%d D1: commands went past the trap' % r['missed'])
    if res[0x00] != 0x90 or res[0x01] != 1:
        p.append('sector 98 (CRC error): status $%02X, data ok %d; want $90 with its data' % (res[0], res[1]))
    if not res[0x02] & 4 or res[0x03] != 0xF7:
        p.append('the status command after it: %02X %02X, want bit 2 and $F7' % (res[2], res[3]))
    if res[0x04] != 0x90 or res[0x05] != 0xEF:
        p.append('sector 111 (not there): status $%02X, FDC $%02X; want $90, $EF' % (res[4], res[5]))
    dup = list(res[0x08:0x10])
    if any(b not in (0xA1, 0xB2) for b in dup) or any(a == b for a, b in zip(dup, dup[1:])):
        p.append('sector 94 read eight times back to back: %s; want $A1 and $B2 taking turns' % ' '.join('%02X' % b for b in dup))
    if res[0x10] != 1 or res[0x11] != 1:
        p.append('sector 128 (weak): first half as written %d, second half changed %d; want 1, 1' % (res[0x10], res[0x11]))
    want = 8 * 0.208333 * (49.86 if pal else 59.92)
    if abs(res[0x12] - want) > 3:
        p.append('eight reads of sector 1 took %d frames; want %.0f (a turn of the disk each)' % (res[0x12], want))
    if res[0x13] != 0x90 or not res[0x14] & 8:
        p.append('a write: status $%02X, drive status $%02X; want $90 and bit 3' % (res[0x13], res[0x14]))
    if res[0x15] != 0x90 or res[0x16] != 0xF9:
        p.append('sector 132 (long): status $%02X, FDC $%02X; want $90, $F9' % (res[0x15], res[0x16]))
    if res[0x17] != 0x90 or res[0x18] != 0xDF:
        p.append('sector 135 (deleted): status $%02X, FDC $%02X; want $90, $DF' % (res[0x17], res[0x18]))
    if res[0x19] != 1 or res[0x1A] != 1 or res[0x1B] != 0xFF:
        p.append('sector 400 (plain): status $%02X, data ok %d, FDC $%02X; want 1, 1, $FF' % (res[0x19], res[0x1A], res[0x1B]))
    return p


def atx_trace(r, path, clock=1789772):
    """Writes a run's ATX reads for tests/atx_replay.c, which gives them to
    the firmware's atx.c: a line each, the time the read came (us), the
    sector, and what the model answered: the slot of the track's sector
    list it read last (99: none) and the FDC status. The times keep the
    disk's angle: whole turns are added, and cycles become us turn by turn."""
    rev_c, rev_us = round(run_altirra.ATX_REV_US * clock / 1e6), run_altirra.ATX_REV_US
    with open(path, 'w', newline='\n') as f:
        for t, sector, slot, fdc in r['atx_reads']:
            c = t + rev_c * 1000
            f.write('%d %d %d %d\n' % ((c // rev_c) * rev_us + round((c % rev_c) * rev_us / rev_c), sector, slot, fdc))


# (what, the OS, the image: 'atx' or 'atr', with the drive's timing, must pass)
ATX_CASES = [
    ('800 OS-B', 'OS-B NTSC', 'atx', True, True),
    ('800 OS-A', 'OS-A NTSC', 'atx', True, True),
    ('800XL', 'XL OS', 'atx', True, True),
    ('800 OS-B, control: no timing', 'OS-B NTSC', 'atx', False, False),
    ('800 OS-B, control: a plain ATR copy', 'OS-B NTSC', 'atr', True, False),
]


def run_cases(mads, rom, oses, out, only=None):
    """Runs the made-up image cases whose OS is there (oses:
    run_all.find_os); prints a line each; returns the number of unexpected
    results."""
    fails = 0
    atx, atr, finished = build_atxtest(mads, out)
    for n, (what, osname, image, timed, must_pass) in enumerate(ATX_CASES):
        name = 'ATX made-up disk, %s' % what
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        xl = ostype == 'xl'
        r = run_altirra.run(rom, path, ostype, atx if image == 'atx' else atr, mem='64K' if xl else '48K',
                            done=finished, frames=3000, timeout=200, keep=os.path.join(out, 'atx_%02d' % n),
                            hardware='800xl' if xl else '800', basic=xl, atx_timed=timed)
        p = check_atxtest(r)
        ok = (not p) == must_pass
        if n == 0:	# (tests/atx_altirra.trace is a copy of this: see tests/README.md)
            atx_trace(r, os.path.join(out, 'atxtest.trace'))
        print('%-52s %s  (%d D1: commands, %d ATX reads)' % (name, 'PASS' if ok else 'FAIL', len(r['commands']), len(r['atx_reads'])))
        if must_pass:
            for x in p:
                print('    ' + x)
        elif p:
            print('    as it must: ' + p[0])
        else:
            print('    every check passed, but this control must fail')
        if r.get('dialogs'):
            print('    Altirra windows: ' + r['dialogs'].strip().replace('\n', ' | '))
        fails += not ok
    return fails + run_cas_cases(mads, rom, oses, out, only)


# ---- tapes ----

def build_castest(mads, out):
    """(the made-up tape with castest.asm as its boot file, the program's
    FINISHED address)"""
    os.makedirs(out, exist_ok=True)
    obj, lab = os.path.join(out, 'castest.obj'), os.path.join(out, 'castest.lab')
    subprocess.run([mads, os.path.join(HERE, 'castest.asm'), '-o:' + obj, '-t:' + lab],
                   check=True, stdout=subprocess.DEVNULL)
    finished = None
    for line in open(lab):
        parts = line.split()
        if len(parts) == 3 and parts[2] == 'FINISHED':
            finished = int(parts[1], 16)
    boot = open(obj, 'rb').read()
    assert boot[1] * 128 >= len(boot)
    cas = os.path.join(out, 'castest.cas')
    open(cas, 'wb').write(mkcas.image(boot))
    return cas, finished, boot[1]


def key_cmds(osrom, xl, marker=None, every=None):
    """Debugger commands that press a key (SPACE into CH, $02FC, as the
    keyboard's IRQ would) where a tape's user must: while the OS's cassette
    boot waits after its beep (its flag CASSBT, $4B, on the XL OS $03EA),
    and while the byte at `marker` is 1 (castest.asm sets it around its
    OPEN of C:). every: also whenever CH is empty at a frame whose number's
    low bits (this mask) are 0, for a program's own OPEN of C:."""
    osdata = open(osrom, 'rb').read()
    nmi = osdata[-6] | osdata[-5] << 8
    cmds = ['bx -n "pc=$%04X and db($2fc)=$ff and db($%04X)>0" "e 2fc 21"' % (nmi, 0x03EA if xl else 0x4B)]
    if marker is not None:
        cmds.append('bx -n "pc=$%04X and db($2fc)=$ff and db($%04X)=1" "e 2fc 21"' % (nmi, marker))
    if every is not None:
        cmds.append('bx -n "pc=$%04X and db($2fc)=$ff and (@frame&$%X)=0" "e 2fc 21"' % (nmi, every))
    return cmds


def check_castest(r, records):
    """Problems with a run of castest.asm (its header says what is where).
    records: the tape's records the run must have been served."""
    p = []
    res = r['res']
    if r['state'] != 'done' or res is None:
        return ['the test program didn\'t finish: %s (%d of the tape\'s records served)' % (r['state'], r['tape_records'])]
    want = [(0x00, 1, 'the boot file started'), (0x01, 1, 'T1 through SIOV'), (0x02, 1, 'T1\'s data'), (0x03, 1, 'T1 starts $55 $55 $FC'),
            (0x04, 0x8F, 'T2 (a wrong checksum)'), (0x05, 1, 'T2\'s data came all the same'), (0x06, 1, 'T3 (40 bytes)'),
            (0x07, 1, 'T3\'s data'), (0x08, 0, 'CASFLG after the trap'), (0x09, 0, 'CRITIC after the trap'),
            (0x0A, 1, 'OPEN "C:"'), (0x0C, 1, 'the C: file\'s 306 bytes'), (0x0D, 136, 'a byte past the file\'s end'),
            (0x0E, 1, 'CLOSE'), (0x10, 1, 'the first pass ended'), (0x11, 1, 'the second pass, after the warm start'),
            (0x12, 1, 'T4 after the warm start'), (0x13, 1, 'T4\'s data'), (0x14, 0x8A, 'a read at the tape\'s end'),
            (0x1F, 0xA5, 'the end marker')]
    for at, value, what in want:
        if res[at] != value:
            p.append('%s: $%02X, want $%02X' % (what, res[at], value))
    if res[0x0B] not in (1, 3):
        p.append('reading the C: file: status $%02X, want 1' % res[0x0B])
    if r['tape_records'] != records:
        p.append('%d records served, the tape has %d' % (r['tape_records'], records))
    return p


# (what, the OS, with the tape's trap, must pass)
CAS_CASES = [
    ('800 OS-B', 'OS-B NTSC', True, True),
    ('800 OS-A', 'OS-A NTSC', True, True),
    ('800XL', 'XL OS', True, True),
    ('800 OS-B, control: no tape trap', 'OS-B NTSC', False, False),
]


def run_cas_cases(mads, rom, oses, out, only=None):
    fails = 0
    cas, finished, nboot = build_castest(mads, out)
    for n, (what, osname, trap, must_pass) in enumerate(CAS_CASES):
        name = 'CAS made-up tape, %s' % what
        if osname not in oses or (only and only not in name):
            continue
        path, ostype = oses[osname]
        xl = ostype == 'xl'
        r = run_altirra.run(rom, path, ostype, None, mem='64K' if xl else '48K', done=finished, frames=6000,
                            timeout=300, keep=os.path.join(out, 'cas_%02d' % n), hardware='800xl' if xl else '800',
                            basic=xl, cas=cas, cas_trap=trap, extra_cmds=key_cmds(path, xl, marker=0x061E))
        p = check_castest(r, nboot + 1 + 8)
        ok = (not p) == must_pass
        print('%-52s %s  (%d records served)' % (name, 'PASS' if ok else 'FAIL', r['tape_records']))
        if must_pass:
            for x in p:
                print('    ' + x)
        elif p:
            print('    as it must: ' + p[0])
        else:
            print('    every check passed, but this control must fail')
        if r.get('dialogs'):
            print('    Altirra windows: ' + r['dialogs'].strip().replace('\n', ' | '))
        fails += not ok
    # the BASIC switch on: the tape isn't booted (BASIC's CLOAD reads it)
    name = 'CAS made-up tape, 800XL, BASIC on: no boot'
    if 'XL OS' in oses and not (only and only not in name):
        path, ostype = oses['XL OS']
        r = run_altirra.run(rom, path, ostype, None, mem='64K', frames=900, timeout=120, keep=os.path.join(out, 'cas_basic'),
                            hardware='800xl', basic=True, basic_want=True, cas=cas, extra_cmds=key_cmds(path, True))
        p = []
        if r['state'] != 'frames' or r['mem'] is None:
            p.append('the run ended as "%s"' % r['state'])
        else:
            if r['tape_records']:
                p.append('%d records were read: the tape was booted' % r['tape_records'])
            if r['mem'][0x03E9]:
                p.append("the OS's cassette boot flag ($03E9) is set")
            if r['mem'][0x6A] != 0xA0:
                p.append('RAMTOP is $%02X, want $A0 (BASIC in)' % r['mem'][0x6A])
            if r['win'] is None or r['win'][0xFA] & 0x0C != 0x0C:
                p.append("AW_SHOW doesn't read 'a tape' and 'BASIC wanted'")
        print('%-52s %s' % (name, 'PASS' if not p else 'FAIL'))
        for x in p:
            print('    ' + x)
        fails += bool(p)
    return fails


def tape_records(cas):
    d = open(cas, 'rb').read()
    n, off = 0, 0
    while off + 8 <= len(d):
        length = d[off + 4] | d[off + 5] << 8
        n += d[off:off + 4] == b'data' and length > 0
        off += 8 + length
    return n


def tape_secs(cas):
    # the tape's own playing time: each data chunk's gap (aux, ms) + its
    # bytes at the baud of the last 'baud' chunk (10 bits a byte)
    d = open(cas, 'rb').read()
    t, baud, off = 0.0, 600, 0
    while off + 8 <= len(d):
        length, aux = d[off + 4] | d[off + 5] << 8, d[off + 6] | d[off + 7] << 8
        if d[off:off + 4] == b'baud' and aux:
            baud = aux
        elif d[off:off + 4] == b'data':
            t += aux / 1000 + length * 10 / baud
        off += 8 + length
    return t


def real_tapes(rom, oses, images, out, secs, tapesecs, only=None):
    fails = 0
    for image in sorted(glob.glob(os.path.join(images, '*.cas'))):
        for osname, hardware in (('OS-B NTSC', '800'), ('XL OS', '800xl')):
            name = '%s, %s' % (os.path.basename(image), '800XL' if osname == 'XL OS' else '800 OS-B')
            if osname not in oses or (only and only not in name):
                continue
            path, ostype = oses[osname]
            xl = ostype == 'xl'
            tag = re.sub(r'[^A-Za-z0-9]', '_', name)
            keys = key_cmds(path, xl, every=0x7F)
            trap = run_altirra.run(rom, path, ostype, None, mem='64K' if xl else '48K', frames=secs * 60, timeout=secs * 4,
                                   keep=os.path.join(out, tag + '_trap'), hardware=hardware, basic=xl, cas=image,
                                   stop_ends=True, extra_cmds=keys, shot=os.path.join(out, tag + '_trap.png'))
            # the recorder plays in real time: the tape's length and a minute
            # for the program, not --tapesecs for every tape
            rs = min(tapesecs, int(tape_secs(image)) + 60)
            ref = plain_run(image, path, ostype, rs * 60, os.path.join(out, tag + '_ref'), rs * 3, hardware,
                            shot=os.path.join(out, tag + '_ref.png'), extra_args=('/casautoboot',), extra_cmds=keys)
            p = []
            if trap['state'] != 'frames':
                p.append('through the trap the run ended as "%s"' % trap['state'])
            if ref['state'] != 'frames':
                p.append('the reference run ended as "%s"' % ref['state'])
            # (a program needn't read its last end-of-file record)
            if trap['tape_records'] < tape_records(image) - 2:
                p.append('%d records served, the tape has %d' % (trap['tape_records'], tape_records(image)))
            diff = ram_difference(trap['mem'], ref['mem'])
            if diff > 0.02:
                p.append('%.1f%% of the RAM at $0700-$BFFF differs from the reference run\'s' % (100 * diff))
            print('%-36s %s  (%d of %d records served; RAM differs %.2f%%)'
                  % (name, 'PASS' if not p else 'FAIL', trap['tape_records'], tape_records(image), 100 * diff))
            for x in p:
                print('    ' + x)
            fails += bool(p)
    return fails


# ---- real images against Altirra's own drive ----

def plain_run(image, osrom, ostype, frames, d, timeout, hardware, shot=None, extra_args=(), mem=None, extra_cmds=()):
    """Runs image in Altirra's own drive (or recorder: extra_args) with no
    cartridge, the debugger tracing each SIO call's command frame and
    status as run_altirra.run's trace does. Returns {'state', 'commands':
    [(device, command, aux, status)], 'mem': RAM $0000-$BFFF at the end}."""
    os.makedirs(d, exist_ok=True)
    xl = ostype == 'xl'
    osdata = open(osrom, 'rb').read()
    nmi = osdata[-6] | osdata[-5] << 8
    oscopy = os.path.join(d, 'os.rom')
    shutil.copy(osrom, oscopy)
    img = os.path.join(d, 'image' + os.path.splitext(image)[1].lower())
    shutil.copy(image, img)
    os.chmod(img, 0o666)
    ini, log, memf, cmds, flag = (os.path.join(d, n) for n in ('Altirra.ini', 'log.txt', 'mem.bin', 'cmds.txt', 'frames.flag'))
    for path in (log, memf, flag):
        if os.path.exists(path):
            os.remove(path)
    with open(ini, 'w') as f:
        f.write('; Altirra settings file. EDIT AT YOUR OWN RISK.\n\n')
        f.write('[User\\Software\\virtualdub.org\\Altirra\\Firmware\\Available\\8000000000000A8C]\n')
        f.write('"Name" = "a8pctestos"\n"Path" = "%s"\n' % oscopy.replace('\\', '\\\\'))
        f.write('"Type" = "%s"\n"Flags" = 0\n\n' % ('kernelxl' if xl else 'kernel800_' + ostype))
        f.write('[User\\Software\\virtualdub.org\\Altirra\\Profiles\\00000000]\n"Pause when inactive" = 0\n')
    # SIO's exit: $EA0D in OS rev. A and B; the XL OS's SIO returns into its
    # wrapper at $C95E. The command frame is still at $023A, the status in $30
    sio_exit = 0xC95E if xl else 0xEA0D
    with open(cmds, 'w') as f:
        f.write('.logopen "%s"\n' % log)
        f.write('bp -n $%04X "? db($23a)*16777216+db($23b)*65536+dw($23c); ? db($30)+$A8000"\n' % sio_exit)
        f.write('bx "pc=$%04X and @frame>=%d" ".writemem %s 0 LC000; .logclose; .writemem %s 0 L1"\n' % (nmi, frames, memf, flag))
        for c in extra_cmds:
            f.write(c + '\n')
        f.write('g\n')
    q = lambda s: '"%s"' % s
    line = ' '.join([q(run_altirra.ALTIRRA), '/portablealt:' + q(ini), '/hardware:' + hardware, '/kernelref:a8pctestos',
                     '/memsize:' + (mem or ('64K' if xl else '48K')), '/nobasic', '/nosiopatch', '/noburstio', '/nofastboot', '/ntsc',
                     '/cleardevices'] + list(extra_args) + ['/debug', '/debugcmd:' + q('.batch ' + cmds), q(img)])
    run_altirra.kill_ours(d)
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 7
    p = subprocess.Popen(line, startupinfo=si)
    t0 = time.time()
    state = 'timeout (wall clock)'
    try:
        while time.time() - t0 < timeout:
            time.sleep(1)
            if p.poll() is not None:
                state = 'altirra exited'
                break
            if os.path.exists(flag):
                state = 'frames'
                break
            if int(time.time() - t0) % 5 == 0:	# a jam or a BRK stops the debugger: no need to wait
                w = run_altirra.powershell('altirra_windows.ps1', '-ProcessId', str(p.pid))
                if '[stopped]' in w and not os.path.exists(flag):
                    time.sleep(1)
                    if not os.path.exists(flag):
                        state = 'stopped (the CPU hit a jam or a BRK)'
                        break
    finally:
        time.sleep(0.5)
        if p.poll() is None:
            if shot:
                run_altirra.powershell('altirra_shot.ps1', '-ProcessId', str(p.pid), '-Out', shot)
            p.kill()
            p.wait()
    txt = open(log, errors='replace').read() if os.path.exists(log) else ''
    return {'state': state, 'commands': run_altirra.parse_trace(txt), 'log': txt,
            'mem': open(memf, 'rb').read() if os.path.exists(memf) else None}


def ram_difference(a, b, lo=0x0700, hi=0xC000):
    """The share of RAM bytes lo..hi-1 that differ between two dumps."""
    if a is None or b is None or len(a) < hi or len(b) < hi:
        return 1.0
    return sum(x != y for x, y in zip(a[lo:hi], b[lo:hi])) / (hi - lo)


def compare_disk(trap, ref):
    """Problems with a trap run of a disk against Altirra's own drive."""
    p = []
    if trap['state'] != 'frames':
        p.append('through the trap the run ended as "%s"' % trap['state'])
    if ref['state'] != 'frames':
        p.append('the reference run ended as "%s"' % ref['state'])
    if trap.get('missed'):
        p.append('%d D1: commands went past the trap' % trap['missed'])
    # the sector reads, in order, with their statuses. (The OS's first
    # command, the status command, isn't compared: the reference's trace,
    # taken at SIO's exit, shows a read of sector 1 in its place.)
    a = [c for c in trap['all_commands'] if c[0] == 0x31 and c[1] == 0x52]
    b = [c for c in ref['commands'] if c[0] == 0x31 and c[1] == 0x52]
    if len(b) == len(a) + 1 and b[0] == b[1]:
        b = b[1:]
    if a != b:
        n = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        fmt = lambda c: 'cmd $%02X aux %d -> $%02X' % c[1:] if c else 'nothing'
        p.append('the D1: sector reads differ at number %d of %d (reference: %d): the trap %s, Altirra\'s drive %s'
                 % (n + 1, len(a), len(b), fmt(a[n] if n < len(a) else None), fmt(b[n] if n < len(b) else None)))
    diff = ram_difference(trap['mem'], ref['mem'])
    if diff > 0.02:
        p.append('%.1f%% of the RAM at $0700-$BFFF differs from the reference run\'s' % (100 * diff))
    return p


def real_images(rom, oses, images, out, secs, only=None):
    fails = 0
    frames = secs * 60
    for image in sorted(glob.glob(os.path.join(images, '*.atx'))):
        for osname, hardware in (('OS-B NTSC', '800'), ('XL OS', '800xl')):
            name = '%s, %s' % (os.path.basename(image), '800XL' if osname == 'XL OS' else '800 OS-B')
            if osname not in oses or (only and only not in name):
                continue
            path, ostype = oses[osname]
            xl = ostype == 'xl'
            tag = re.sub(r'[^A-Za-z0-9]', '_', name)
            # (Altirra's 810 with its sector timing on: by default it answers as fast as it can)
            ref = plain_run(image, path, ostype, frames, os.path.join(out, tag + '_ref'), secs * 4, hardware,
                            shot=os.path.join(out, tag + '_ref.png'), extra_args=('/diskemu:810', '/accuratedisk'))
            runs = {}
            for timed in (True, False):
                d = os.path.join(out, tag + ('_trap' if timed else '_untimed'))
                runs[timed] = run_altirra.run(rom, path, ostype, image, mem='64K' if xl else '48K', frames=frames,
                                              timeout=secs * 4, keep=d, hardware=hardware, basic=xl, atx_timed=timed, stop_ends=True,
                                              shot=os.path.join(out, tag + ('_trap.png' if timed else '_untimed.png')))
            p = compare_disk(runs[True], ref)
            atx_trace(runs[True], os.path.join(out, tag + '.trace'))
            bad = sum(1 for r in runs[True]['atx_reads'] if r[3])
            print('%-36s %s  (%d D1: commands, %d of them reads that ended with an error; RAM differs %.2f%%)'
                  % (name, 'PASS' if not p else 'FAIL', len(runs[True]['commands']), bad,
                     100 * ram_difference(runs[True]['mem'], ref['mem'])))
            for x in p:
                print('    ' + x)
            c = compare_disk(runs[False], ref)
            print('    without the drive\'s timing: ' + (c[0] if c else 'the same as the reference (this disk doesn\'t check the timing)'))
            fails += bool(p)
    return fails


def main():
    from run_all import find_os, MADS
    ap = argparse.ArgumentParser()
    ap.add_argument('--rom', required=True)
    ap.add_argument('--osdir', default=os.path.join(HERE, 'roms'))
    ap.add_argument('--images', help='a folder of real .atx and .cas images (not in git)')
    ap.add_argument('--tapesecs', type=int, default=420, help='how long a tape\'s reference run plays')
    ap.add_argument('--out', default=None)
    ap.add_argument('--secs', type=int, default=90)
    ap.add_argument('--only')
    a = ap.parse_args()
    out = a.out or tempfile.mkdtemp(prefix='a8pc-formats-')
    os.makedirs(out, exist_ok=True)
    oses = find_os(a.osdir)
    fails = 0
    if a.images:
        fails += real_images(a.rom, oses, a.images, out, a.secs, a.only)
        fails += real_tapes(a.rom, oses, a.images, out, a.secs, a.tapesecs, a.only)
    else:
        fails += run_cases(MADS, a.rom, oses, out, a.only)
    print('runs in', out)
    print('%d failure(s)' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
