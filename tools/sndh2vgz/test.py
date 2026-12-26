#!/usr/bin/env python3
"""sndh2vgz's tests, on Windows (the .exe is built first where a source is newer).

  python tools/sndh2vgz/test.py

Tunes made up here, a few lines of 68000 each, show the register writes with their times, the names, the tag, the lengths, what is refused and that the rest goes on.
MUS_DIR: a folder with tunes/sndh/ (the study's 39 tunes) and vgz/ (what its Linux build made of them, NAME-01.vgz ...): the same bytes, unpacked, but for the tag's place. SKIP without."""
import gzip, os, re, struct, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

if os.name != 'nt': print('SKIP sndh2vgz: a Windows program'); sys.exit(0)
H = Path(__file__).resolve().parent; EXE = H / 'build' / 'sndh2vgz.exe'; bad = 0

def ok(what, got, want=True):
    global bad
    bad += got != want; print('PASS' if got == want else 'FAIL', what)
    if got != want: print('  got ', str(got)[:900], '\n  want', str(want)[:900])

def run(*a):        # (a wait for a key would be the timeout)
    p = subprocess.run([EXE, *a], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900); return p.returncode, p.stdout.decode('utf-8').replace('\r', '')

# --- a tune: three branches (init, exit, play), the tags, the code. d0 at init is the subtune; the file lies at $10002
w = lambda *v: b''.join(struct.pack('>H', x & 0xffff) for x in v)
ym = lambda r, v: w(0x11FC, r, 0x8800, 0x11FC, v, 0x8802)                        # move.b #r,$8800.w  move.b #v,$8802.w
up = lambda r, a: w(0x5238, a, 0x11FC, r, 0x8800, 0x11F8, a, 0x8802)             # addq.b #1,a.w      move.b #r,$8800.w  move.b a.w,$8802.w
RTS, RTE, HERE, ILLEGAL = w(0x4E75), w(0x4E73), w(0x60FE), w(0x4AFC)
INIT = ym(7, 0x3E) + w(0x11FC, 0, 0x8800, 0x11C0, 0x8802) + RTS                  # voice A on, its period the subtune's number
PLAY = up(8, 0x2000) + RTS                                                       # its volume: how many calls so far
def tune(tags=b'', init=INIT, play=PLAY, irq=b'', rate=b'TC50\0'):
    t = b'SNDH' + tags + rate + b'HDNS'; t += b'\0' * (len(t) & 1); a = 12 + len(t)
    if irq: init = w(0x21FC, 1, 2 + a, 0x134) + b''.join(w(0x11FC, v, r) for r, v in ((0xFA07, 32), (0xFA13, 32), (0xFA1F, 100), (0xFA19, 7))) + init     # timer A: 2457600/200/100 Hz
    i = a + len(irq); p = i + len(init)
    return w(0x6000, i - 2, 0x6000, p - 2 - 6, 0x6000, p - 10) + t + irq + init + play
frms = lambda *n: b'FRMS' + struct.pack('>%dI' % len(n), *n)
CALL = 44100 * 313 * 512 // 8021247        # samples between two calls at 50 Hz: an ST's field

def ice(d):        # packed by ICE 2.4's rules as one run of plain bytes. It is read from the end: the byte $80 (no bits left in this one), 32 bits (a run; its length), the bytes
    return b'ICE!' + struct.pack('>II', 12 + len(d) + 5, len(d)) + d + struct.pack('<I', 0x1FFFF << 15 | len(d) - 270) + b'\x80'

def parts(d):       # header without the two places, the tag, the writes: the study's build has the tag behind them
    g, i = 0x14 + struct.unpack_from('<I', d, 0x14)[0], 0x34 + struct.unpack_from('<I', d, 0x34)[0]; e = g + 12 + struct.unpack_from('<I', d, g + 8)[0]
    return d[:0x14] + d[0x18:0x34] + d[0x38:0x100], d[g:e], d[i:g if g > i else len(d)]

def vgm(f):        # the register writes [(time, register, value)], the length, the tag's strings, the header
    d = gzip.open(f).read(); i, t, ev = 0x34 + struct.unpack_from('<I', d, 0x34)[0], 0, []
    while d[i] != 0x66:
        c = d[i]
        if c == 0x61: t += d[i + 1] | d[i + 2] << 8; i += 3
        elif c & 0xF0 == 0x70: t += (c & 15) + 1; i += 1
        elif c == 0xA0: ev.append((t, d[i + 1], d[i + 2])); i += 3
        else: raise ValueError('command %02x' % c)
    g = 0x14 + struct.unpack_from('<I', d, 0x14)[0]; h = struct.unpack_from('<13I', d)
    e = g + 12 + struct.unpack_from('<I', d, g + 8)[0]; assert g == 0x100 and d[g:g + 4] == b'Gd3 ' and e == 0x34 + struct.unpack_from('<I', d, 0x34)[0] and i + 1 == len(d) and h[0] == 0x206d6756 and h[1] == len(d) - 4 and h[6] == t
    s = d[g + 12:e].decode('utf-16le').split('\0'); return ev, t, (s[0], s[4], s[6], s[8]), d
START = lambda k: [(0, r, {0: k, 7: 0x3E}.get(r, 0)) for r in range(14)]        # init: all registers once
calls = lambda n: [(k * CALL, 8, (k + 1) & 31) for k in range(n)]
names = lambda d: sorted(str(f.relative_to(d)) for f in d.rglob('*.vgz'))

def made(T):
    def put(name, d): f = T / name; f.parent.mkdir(exist_ok=True); f.write_bytes(d); return f
    f = put('a/x.sndh', tune(b'TITLMade up\0COMMNobody\0YEAR1999\0' + frms(100))); r = run(f); o = T / 'a' / 'Made up.vgz'
    ok('one subtune: exit code, name without a number', (r[0], names(T / 'a')), (0, ['Made up.vgz'])); ev, n, tag, plain = vgm(o)
    ok('one subtune: every write at its time, the length', (ev, n), (START(1) + calls(100), 100 * CALL)); ok('title, author, year', tag, ('Made up', 'Atari ST', 'Nobody', '1999'))

    irq = up(11, 0x2002) + ym(1, 0) + ym(0, 0) + ym(0, 0x40) + RTE        # a timer's writes, one of them a period of 0: the voice's tone starts again
    run(put('b/x.sndh', tune(b'TITLTimer\0' + frms(50), irq=irq))); at = [-(-44100 * 100 * k // 12288) for k in range(1, 200)]
    want = START(1) + sorted([(t, *e) for k, t in enumerate(at, 1) if t <= 50 * CALL for e in ((11, k & 255), (0, 0), (0, 0x40), (0x1E, 1))] + calls(50), key=lambda e: e[0])
    ok("a timer's writes at its own rate, between the calls'", vgm(T / 'b' / 'Timer.vgz')[0], want)

    r = run(put('c/x.sndh', tune(b'TITLMany\0##99' + frms(*range(1, 100))))); v = [vgm(T / 'c' / ('Many %02d.vgz' % k)) for k in range(1, 100)]
    ok('99 subtunes: 99 files, each its own', (r[0], len(names(T / 'c')), [(e[0], e[1], e[2][0]) for e in v]), (0, 99, [(START(k) + calls(k), k * CALL, 'Many (%d/99)' % k) for k in range(1, 100)]))
    ok('0 subtunes: played as one', (run(put('d/x.sndh', tune(b'TITLNone\0##00' + frms(9))))[0], names(T / 'd')), (0, ['None.vgz']))
    run(put('e/1.sndh', tune(b'TIME' + w(2))), put('e/2.sndh', tune()))
    ok('the length in seconds; none known: 180 s', [vgm(T / 'e' / n)[1] for n in ('1.vgz', '2.vgz')], [100 * CALL, 180 * 44100])

    r = run(put('Łódź 東京/Ünï – ♫.sndh', tune(frms(5))), put('Łódź 東京/y.sndh', tune(b'TITLF\x81r Stra\x9Een: 1/2?\0' + frms(5)))); d = T / 'Łódź 東京'
    ok('names outside ASCII, a title with what a file name can\'t have', (r[0], names(d)), (0, ['Für Straßen_ 1_2_.vgz', 'Ünï – ♫.vgz'])); ok('... and said so', '東京\\Ünï – ♫.vgz' in r[1])
    ok('... the tag has the title as it is', vgm(d / 'Für Straßen_ 1_2_.vgz')[2][0], 'Für Straßen: 1/2?')

    put('f/One.sndh', tune(frms(5))), put('f/in/TWO.SND', tune(frms(5))), put('f/in/read.me', b'not a tune')
    ok('a folder and the ones in it', (run(T / 'f')[0], names(T / 'f')), (0, ['One.vgz', 'in\\TWO.vgz']))
    (T / 'g').mkdir(); r = run(T / 'g'); ok('a folder without one: said', (r[0], 'g: no .sndh' in r[1]), (1, True))

    o.write_bytes(b'mine'); r = run(T / 'a', put('h/x.sndh', tune(b'TITLNext\0' + frms(5))))
    ok('a file that is there stays, said, and on with the rest', (r[0], 'Made up.vgz: there already' in r[1], o.read_bytes(), names(T / 'h')), (1, True, b'mine', ['Next.vgz']))

    t = tune(b'TITLMade up\0COMMNobody\0YEAR1999\0' + frms(100)); p = ice(t + bytes(300)); run(put('i/x.sndh', p)); ok('packed (ICE): as unpacked', vgm(T / 'i' / 'Made up.vgz')[3], plain)

    wrong = {'loops.sndh': tune(init=HERE), 'illegal.sndh': tune(init=ILLEGAL), 'call.sndh': tune(play=up(8, 0x2000) + w(0x0C38, 9, 0x2000, 0x6602) + ILLEGAL + RTS), 'timer.sndh': tune(irq=HERE),
             'rate 0.sndh': tune(rate=b'TC0\0'), 'rate 60000.sndh': tune(rate=b'TC60000\0'), 'rate -5.sndh': tune(rate=b'TC-5\0'), 'text.sndh': b'just some text, no tune at all', 'empty.sndh': b'',
             'cut.sndh': p[:-40], 'spoiled.sndh': p[:-1] + b'\0', 'garbage.sndh': p[:-5] + bytes(range(7, 11)) + b'\x80', 'big.sndh': b'ICE!' + struct.pack('>II', 40, 0x7fffffff) + bytes(range(1, 29))}
    for n, d in wrong.items(): put('j/' + n, d)
    put('j/zz.sndh', tune(b'TITLLast\0' + frms(5))); t0 = time.time(); r = run(T / 'j' / 'missing.sndh', T / 'j'); print(re.sub(r'(?m)^.*\\', '  ', r[1]), end='')
    ok("what can't be run, isn't a tune, is cut or missing: a line each, no file", (r[0], [n for n in [*wrong, 'missing.sndh'] if '\\%s: ' % n not in r[1]], names(T / 'j')), (1, [], ['Last.vgz'])); print('  %.1f s' % (time.time() - t0))

    r = run(put('k/x.sndh', tune(b'TITLThree\0##03' + frms(5, 5, 5), init=w(0xB03C, 2, 0x67FE) + INIT)))        # cmp.b #2,d0  beq.s *
    ok("one subtune of three can't be run: the others are there", (r[0], 'x.sndh: subtune 2' in r[1], names(T / 'k')), (1, True, ['Three 01.vgz', 'Three 03.vgz']))

    si = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0); c = subprocess.CREATE_NEW_CONSOLE
    ok('a window of its own, but from a script: no wait for a key', [subprocess.call([EXE, *a], startupinfo=si, creationflags=c, timeout=60) for a in ([T / 'h' / 'x.sndh'], [])], [1, 1])

def real(T, D):
    for f in (D / 'tunes' / 'sndh').iterdir(): (T / f.stem).mkdir(); (T / f.stem / f.name).write_bytes(f.read_bytes())
    t0 = time.time(); rs = list(ThreadPoolExecutor(os.cpu_count()).map(run, sorted(T.iterdir()))); r, o = max(x[0] for x in rs), ''.join(x[1] for x in rs if x[0]); s = time.time() - t0; bad, n, size, ref = [], 0, 0, 0
    for d in sorted(T.iterdir()):
        a, b = sorted(d.glob('*.vgz')), sorted(f for f in (D / 'vgz').iterdir() if re.fullmatch(re.escape(d.name) + r'-\d\d\.vgz', f.name))
        same = [parts(gzip.open(x).read()) == parts(gzip.open(y).read()) for x, y in zip(a, b)]; n += sum(same); size += sum(f.stat().st_size for f in a); ref += sum(f.stat().st_size for f in b)
        if len(a) != len(b) or not all(same) or not a: bad.append((d.name, len(a), len(b), same))
    ok("the study's tunes: %d files the same as the Linux build's, %.1f MB (its %.1f), %.0f s" % (n, size / 1e6, ref / 1e6, s), (r, bad), (0, []))
    if r: print(o[-2000:])

src = [f for f in H.rglob('*') if f.is_file() and f.suffix in ('.cpp', '.h', '.c', '.inc', '.bat') and f.parent != EXE.parent]
if not EXE.exists() or EXE.stat().st_mtime < max(f.stat().st_mtime for f in src): subprocess.run([H / 'build.bat'], stdin=subprocess.DEVNULL)
if not EXE.exists(): print('FAIL no', EXE); sys.exit(1)
with tempfile.TemporaryDirectory() as t: made(Path(t))
if os.environ.get('MUS_DIR'):
    with tempfile.TemporaryDirectory() as t: real(Path(t), Path(os.environ['MUS_DIR']))
else: print("SKIP the study's tunes: no MUS_DIR")
print('sndh2vgz:', 'FAIL, %d' % bad if bad else 'PASS'); sys.exit(bad > 0)
