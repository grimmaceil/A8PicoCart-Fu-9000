# trk_check.py TMP TUNES SAME FUZZ IT2PLAY: run_trk.sh's four parts over the programs in TMP (fast, asan, refx); a line a part, FAIL with its tunes
import math, os, struct, subprocess, sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
T, tunes, SAME, FUZZ, IT2 = sys.argv[1], open(sys.argv[2]).read().split('\n')[:-1], int(sys.argv[3]), sys.argv[4], sys.argv[5]
bad = 0
def fail(*a):
    global bad
    bad = 1; print('FAIL', *a, flush=True)
def run(p, *a, **env):
    r = subprocess.run([f'{T}/{p}', *map(str, a)], capture_output=True, timeout=900, env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0', **{k: str(v) for k, v in env.items()}})
    return r.returncode, r.stdout, r.stderr.decode('latin-1')
def all_of(f, l): return list(ThreadPoolExecutor(4).map(f, l))
name = os.path.basename

# --- reference: the voices tick by tick (F ord row frame speed bpm; V channel sample volume period place)
def ticks(b):
    out = []
    for x in b.decode('latin-1').split('\n'):
        if x.startswith('F '): out.append((x, []))
        elif x.startswith('V '): out[-1][1].append(x.split())
    return out
def ref(f):
    (ra, a, _), (rb, b, e) = run('refx', f, 1500, 's'), run('fast', f, 1500, 's')
    if ra == 3: return 'refused by both' if rb == 3 else 'taken, refused by libxmp', ''
    if rb: return ('refused here' if rb == 3 else 'crash'), b.decode('latin-1')[:80] + e[:80]
    A, B = ticks(a), ticks(b); place = 0; diff = ''
    if not A: return 'no ticks', ''
    for (fa, va), (fb, vb) in zip(A, B):
        if fa != fb: return 'the flow differs', f'{fa} | {fb}'
        k = {}
        for v in vb: k.setdefault((v[1], v[2]), []).append(v)
        for v in va:
            c = k.get((v[1], v[2]), [])
            if any(abs(int(v[3]) - int(w[3])) <= 1 and abs(float(v[4]) - float(w[4])) <= .002 * float(v[4]) + .01 and abs(float(v[5]) - float(w[5])) <= 2 + .001 * float(v[5]) for w in c): continue
            if len(c) == 1 and v[3:5] == c[0][3:5]: place += 1
            elif not diff: diff = f'{fa}: {" ".join(v)} | {c}'
    return ('differs', diff) if diff or len(A) != len(B) else ('same, but for places' if place else 'same', '')
xmp = [f for f in tunes if '/test-dev/' in f]
res = all_of(ref, xmp); c = Counter(r[0] for r in res)
print('reference:', ', '.join(f'{v} {k}' for k, v in c.most_common()), flush=True)
if os.environ.get('V'): [print(name(f), *r) for f, r in zip(xmp, res) if r[0] not in ('same', 'refused by both')]
if c['same'] + c['same, but for places'] < SAME or c['crash']: fail('reference: under', SAME, 'the same, or a crash', [name(f) for f, r in zip(xmp, res) if r[0] == 'crash'])
def promises(f):
    a = [run('asan', f, 600, 'f', LINES=l, RATE=r) for l, r in ((262, 15700), (312, 15557))]
    return [x for x in a if x[0] not in (0, 3)], a[0]
res = all_of(promises, tunes)
print('music.h\'s promises, 600 fields at 262 and at 312 lines:', sum(not r[0] and r[1][0] == 0 for r in res), 'tunes,', sum(r[1][0] == 3 for r in res), 'refused')
for f, r in zip(tunes, res):
    for x in r[0]: fail(name(f), x[0], x[1].decode('latin-1')[-200:].strip(), *[l for l in x[2].split('\n') if 'rror' in l or '#1 ' in l or '#2 ' in l][:4])
def ends(f): return run('fast', f, 1800, 'e')
no = []; n = 0; most = 0
for f, r in zip(tunes, all_of(ends, tunes)):
    for l in r[1].decode('latin-1').split('\n'):
        w = l[len(f):].split()
        if r[0] or len(w) < 6: continue
        n += 1; most = max(most, float(w[4]))
        if 'NO END' in l: no.append(name(f) + ' ' + w[3])
print(f'ends: {n - len(no)} of {n} tunes, the last after {most:.0f} s')
if no: fail('no end within 30 minutes:', no)

# --- cut, and changed at random
def cut(f): return run('asan', f, 0, 'c'), run('asan', f, FUZZ, 'z')
res = all_of(cut, tunes); played = 0
for f, r in zip(tunes, res):
    for x in r:
        played += int(x[1].split(b' played')[0].split(b'\n')[-1] or 0) if b' played' in x[1] else 0
        if x[0] not in (0, 3): fail(name(f), x[0], x[1].decode('latin-1')[:200].strip(), *[l for l in x[2].split('\n') if 'rror' in l or '#1 ' in l or '#2 ' in l][:4])
print(f'cut: {len(tunes)} tunes at 25, 50, 75% and {FUZZ} times changed: {played} played, the others refused')

# --- med4: the synth sound's command E (MED's own player, proplayer.a's f_0e: the waveform list goes on from that line, a note's too; libxmp leaves it out).
# A made-up tune: list 0 1 2 END, a step a tick; row 0 a note with E02, row 4 E01 alone, row 8 a note without
def med4():
    b = lambda n, *v: b''.join(x.to_bytes(n, 'big') for x in v)
    pat = bytes([13, 4, 15]) + b(2, 8) + b'\0' + b(4, 1 << 31 | 1 << 23, 1 << 31 | 1 << 27) + bytes.fromhex('80c1 8e02 8e01 80c1')
    syn = b'MSH\0' + b(2, 0xffff, 0, 0, 0, 0, 2, 4) + bytes([1, 1]) + b(2, 3) + b'\x40\xff' + b'\0\1\2\xff' + b(4, 40, 74, 108) + (b(2, 16) + bytes(range(32))) * 3
    return b'MED\4\x80\x80\x7f\0' + b(2, 1, 1) + b'\0' + b(2, 33) + b'\0\x08' + b(2, 6) + bytes(20) + b'\x40' * 17 + pat + b(8, 1 << 62) + b(4, len(syn)) + b(2, 0xffff) + syn
open(f'{T}/synth.med', 'wb').write(med4())
r = run('fast', f'{T}/synth.med', 96, 's'); w = ''.join(v[0][2] if v else '-' for _, v in ticks(r[1]))
print('med4: the waveforms, tick by tick:', w or r)
if w != '2' * 24 + '1' + '2' * 23 + '01' + '2' * 46: fail('med4: command E')

# --- alias: a saw of 32 values at 978 Hz held for 2 s: its overtones over the Atari's 7,850 Hz fold back between the true ones; how loud, to 6 kHz
def saw(period):
    o = b'saw'.ljust(20, b'\0')
    for i in range(31): o += struct.pack('>22sHBBHH', b'', 0 if i else 16, 0, 64, 0, 1 if i else 16)
    o += bytes([1, 127]) + bytes(128) + b'M.K.' + struct.pack('>HH', period, 1 << 12) + bytes(1020)
    return o + bytes((127 - 8 * i) & 255 for i in range(32))
def tone(x, f, rate):		# the power at f, under a Hann window
    c = s = 0; n = len(x)
    for i, v in enumerate(x):
        w = v * (1 - math.cos(2 * math.pi * i / n)); c += w * math.cos(2 * math.pi * f * i / rate); s += w * math.sin(2 * math.pi * f * i / rate)
    return c * c + s * s
open(f'{T}/saw.mod', 'wb').write(saw(113))
r = run('fast', f'{T}/saw.mod', 180, 'f', f'{T}/saw.raw')
if r[0]: fail('alias:', r)
else:
    x = open(f'{T}/saw.raw', 'rb').read(); x = struct.unpack(f'<{len(x) // 4}i', x)[15700:31400]; f0 = 977.75		# (libxmp's B-3: a period of 113.4)
    true, false = (sum(tone(x, f, 15700) for f in l if 0 < f < 6000) for l in ([h * f0 for h in range(1, 8)], [15700 - h * f0 for h in range(8, 16)]))
    db = 10 * math.log10(false / true)
    print(f'alias: a saw at 978 Hz: its false tones {db:.1f} dB')
    if db > -40: fail('alias')

# --- steps: the same saw at 259 Hz, as an Amiga plays it: each value held. Every overtone to 6 kHz as loud as the held wave's own (a line between the values: 9 dB less up there)
open(f'{T}/low.mod', 'wb').write(saw(428))
r = run('fast', f'{T}/low.mod', 180, 'f', f'{T}/low.raw')
if r[0]: fail('steps:', r)
else:
    x = open(f'{T}/low.raw', 'rb').read(); x = struct.unpack(f'<{len(x) // 4}i', x)[15700:31400]; f0 = 3546895 / 428 / 32
    def held(k): a = sum((127 - 8 * i) * complex(math.cos(math.pi * k * i / 16), -math.sin(math.pi * k * i / 16)) for i in range(32)); return (abs(a) * math.sin(math.pi * k / 32) / k) ** 2
    d = [10 * math.log10(tone(x, k * f0, 15700) / held(k)) for k in range(1, 24)]; off = max(d) - min(d)
    print(f'steps: a saw at 259 Hz: its 23 overtones within {off:.1f} dB of the held wave')
    if off > 1.5: fail('steps')

# --- tempo: one click a row (speed 2), BPM 130: 2 x 2.5 / 130 s a row
def it():
    rows, speed, bpm = 64, 2, 130
    pat = b''.join(b'\x81\x03\x3c\x01\x00' if r % 8 == 0 else b'\x00' for r in range(rows))
    smp = b'IMPS' + bytes(12) + b'\0' + bytes([64, 1, 64]) + b'click'.ljust(26, b'\0') + b'\1\x20'
    norders = 180 * bpm * 2 // 5 // speed // rows + 2
    orders = bytes(norders - 1) + b'\xff'
    off = 192 + norders + 8
    data = off + 80
    patat = data + 64
    smp += struct.pack('<IIIIIII', 64, 0, 0, 8363, 0, 0, data) + bytes([0, 0, 0, 0])
    smp = smp[:80].ljust(80, b'\0')
    head = b'IMPM' + b'BPM 130'.ljust(26, b'\0') + b'\x04\x10' + struct.pack('<HHHHHHHH', norders, 0, 1, 1, 0x214, 0x214, 9, 0) + bytes([128, 48, speed, bpm, 128, 0]) + bytes(10)
    return head + b'\x20' * 64 + b'\x40' * 64 + orders + struct.pack('<II', off, patat) + smp + b'\x7f' * 60 + bytes(4) + struct.pack('<HHI', len(pat), rows, 0) + pat, speed * 8 * 2.5 / bpm
def clicks(x, rate, gap):		# the first output over a quarter of the highest, then gap seconds nothing counts
    hi = max(map(abs, x)) / 4; at = []; i = 0
    while i < len(x):
        if abs(x[i]) > hi: at.append(i / rate); i += int(gap * rate)
        else: i += 1
    return at
data, row = it()
open(f'{T}/bpm130.it', 'wb').write(data)
RATE = 15700
r = run('fast', f'{T}/bpm130.it', 180 * RATE // 262, 'f', f'{T}/bpm.raw')
if r[0]: fail('tempo:', r)
else:
    x = open(f'{T}/bpm.raw', 'rb').read(); a = clicks(struct.unpack(f'<{len(x) // 4}i', x), RATE, row * .7)
    off = max(abs(t - a[0] - i * row) for i, t in enumerate(a)) * 1000
    print(f'tempo: BPM 130, {len(a)} clicks in 180 s, the worst {off:.2f} ms from its time')
    if off > 2 or len(a) < 180 / row - 2: fail('tempo')
    if os.path.isdir(IT2):		# it2play, its high quality driver at 47,202
        q = f'"{IT2}"'
        os.system(f'gcc -O2 -w -DNDEBUG -DAUDIODRIVER_SDL -I{q} "{os.path.dirname(os.path.abspath(sys.argv[0]))}/trk_it2.c" {q}/*.c {q}/it2drivers/*.c {q}/loaders/*.c {q}/loaders/mmcmp/*.c -ffast-math -lm -lpthread -o {T}/it2')
        x = run('it2', f'{T}/bpm130.it', 180)[1]; b = clicks(struct.unpack(f'<{len(x) // 2}h', x), 47202, row * .7)
        off = max(abs((s - a[0]) - (t - b[0])) for s, t in zip(a, b)) * 1000 if b else 99
        print(f'tempo: {len(b)} clicks by it2play, the worst {off:.2f} ms apart')
        if off > 2 or abs(len(a) - len(b)) > 1: fail('tempo against it2play')
    else: print('SKIP tempo: no it2play')
sys.exit(bad)
