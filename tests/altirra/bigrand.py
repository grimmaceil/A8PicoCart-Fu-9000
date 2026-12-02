#!/usr/bin/env python3
"""The BIGRAND test cartridges (tests/mkbigtest.py --rand) in Altirra's own
cartridge emulation: each runs until its pass count ($86/$87) reaches the
number asked, and its three error counts ($88-$8D) must be 0.

This checks the test: the images, the generated routines and what the
program expects, on an emulated 800 with a cartridge that is always right.
It says nothing about the firmware or its timing: nothing of ours is in the
machine. (The firmware's engines run the same images in the bus simulation:
tests/sim/bus_sim.mjs bcrun=.)

    python tests/altirra/bigrand.py [--passes 10] [--dir build/bigtest] [--types 30,31,32,64,75]

Windows, Altirra 4.40 (ALTIRRA = path to Altirra64.exe, or on PATH), its
built-in OS. The runs go side by side, minimised.
"""
import argparse, os, subprocess, sys, tempfile, time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import mkbigtest

ALTIRRA = os.environ.get('ALTIRRA', 'Altirra64.exe')


def pass_loop(car, t):
    """Where the program, copied to RAM, starts a pass (passlp: lda pass / eor #$e1 / sta s0): by then it has
    set its pass count; before it $86 has whatever the machine's RAM had."""
    body = open(car, 'rb').read()[16:]
    bank_size = mkbigtest.TYPES[t][1]
    at = body.index(bytes([0xA5, 0x86, 0x49, 0xE1, 0x85, 0x90]))
    assert at < bank_size
    return mkbigtest.PROGRAM_AT + (0xC000 - bank_size + at) - mkbigtest.RAND_PROGRAM_IN_CART


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--passes', type=int, default=10)
    ap.add_argument('--dir', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'build', 'bigtest'))
    ap.add_argument('--types', default='30,31,32,64,75')
    ap.add_argument('--timeout', type=int, default=1800)
    a = ap.parse_args()
    q = lambda s: '"%s"' % s
    runs = []
    with tempfile.TemporaryDirectory() as d:
        assert ' ' not in d, 'the run directory must not contain spaces: ' + d
        for t in a.types.split(','):
            car = os.path.abspath(os.path.join(a.dir, 'BIGRAND%s.CAR' % t))
            if not os.path.exists(car):
                raise SystemExit('%s: make it with tests/mkbigtest.py --rand' % car)
            res, flag, cmds, ini = (os.path.join(d, '%s.%s' % (t, x)) for x in ('res', 'flag', 'cmd', 'ini'))
            with open(cmds, 'w') as f:
                f.write('bx "pc=$%04X and dw($86)>=%d" ".writemem %s 80 L10; .writemem %s 0 L1"\n' % (pass_loop(car, int(t)), a.passes, res, flag))
                f.write('g\n')
            line = ' '.join([q(ALTIRRA), '/portablealt:' + q(ini), '/hardware:800', '/memsize:48K', '/nobasic', '/ntsc', '/cleardevices',
                             '/cart', q(car), '/debug', '/debugcmd:' + q('.batch ' + cmds)])
            si = subprocess.STARTUPINFO()
            si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            si.wShowWindow = 7	# minimised, not activated
            runs.append((t, res, flag, subprocess.Popen(line, startupinfo=si)))
        t0, left, fails = time.time(), {r[0] for r in runs}, 0
        while left and time.time() - t0 < a.timeout:
            time.sleep(1)
            for t, res, flag, p in runs:
                if t in left and (os.path.exists(flag) or p.poll() is not None):
                    left.discard(t)
                    time.sleep(0.5)
                    m = open(res, 'rb').read() if os.path.exists(res) else b''
                    if len(m) < 16:
                        print('FAIL BIGRAND%s: Altirra ended without a result' % t); fails += 1
                    else:
                        w = lambda o: m[o] | m[o + 1] << 8
                        ok = w(6) >= a.passes and not (w(8) or w(10) or w(12))
                        print('%s BIGRAND%s: %d passes; ERRORS %d, WRONG BANK %d, BAD SUM %d (%d s)'
                              % ('ok  ' if ok else 'FAIL', t, w(6), w(8), w(10), w(12), time.time() - t0))
                        fails += not ok
        for t in sorted(left):
            print('FAIL BIGRAND%s: no result in %d s' % (t, a.timeout)); fails += 1
        for _, _, _, p in runs:
            if p.poll() is None:
                p.kill()
            p.wait()
    print('bigrand in Altirra: %s' % ('PASS' if not fails else 'FAIL (%d)' % fails))
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
