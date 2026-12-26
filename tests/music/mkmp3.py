#!/usr/bin/env python3
# MP3 files for run_mp3.sh, no music of anyone's: mkmp3.py OUT writes those made here, bit by bit:
#   dice_*	valid frames whose contents are thrown: every rate, mode, block type, table, scale factor length, with a reservoir: beside minimp3
#   tag_*, gap_*	tags, cuts and junk, whose text, length and loudness run_mp3.sh knows
#   bad_*	files that lie
# mkmp3.py OUT FFMPEG [MODULE ...] those LAME makes, by ffmpeg, of sweeps, noise, chords and clicks, and of trackers' modules at full band: OUT/*.mp3
import math, os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
HZ = [11025, 12000, 8000, 22050, 24000, 16000, 44100, 48000, 32000]		# by MPEG version (2.5, 2, 1) and the header's rate
KBIT = [[0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160], [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320]]
HIGH = [0, 1, 2, 2, 0, 3, 3, 5, 5, 5, 7, 7, 7, 15, 0, 15] + [14 + (1 << n) for n in (1, 2, 3, 4, 6, 8, 10, 13, 4, 5, 6, 7, 8, 9, 11, 13)]		# a table's highest value
MONO, STEREO, MS, IS, BOTH = 'mono', 'stereo', 'ms', 'is', 'both'

class Bits:
    def __init__(self): self.v = self.n = 0
    def put(self, v, n): self.v, self.n = self.v << n | v, self.n + n
    def bytes(self): return self.v.to_bytes(self.n // 8, 'big')

def frames(r, rate, mode, count, kbit=0, even=0, layer=1, wild=0):
    """count frames of thrown contents. even: all the same loudness and long blocks; wild: the side information thrown too"""
    ver, sr, hz = (0, 2, 3)[rate // 3], rate % 3, HZ[rate]; v1 = ver == 3; two = mode != MONO; side = (32 if two else 17) if v1 else (17 if two else 9)
    out, carry, was = [], 0, [[0, 0], [0, 0]]
    for _ in range(count):
        ext = 0 if even or r.random() < .2 else {MS: 2, IS: 1, BOTH: 3}.get(mode, 0); crc = not even and r.random() < .3; pad = r.random() < .5
        b = KBIT[v1].index(kbit) if kbit else r.randint(1, 14)
        n = (144000 if v1 else 72000) * KBIT[v1][b] // hz + pad; main = n - 4 - 2 * crc - side
        h = 0x7FF << 21 | ver << 19 | layer << 17 | (not crc) << 16 | b << 12 | sr << 10 | pad << 9 | (3 if not two else 1 if mode in (MS, IS, BOTH) else 0) << 6 | ext << 4 | 4
        room, s, used = (carry + main) * 8, Bits(), 0
        s.put(carry, 9 if v1 else 8), s.put(0, (3 if two else 5) if v1 else (2 if two else 1))
        for c in range(1 + two if v1 else 0): s.put(r.getrandbits(4), 4)
        parts = (1 + v1) * (1 + two); share = [r.random() + .1 for _ in range(parts)]; full = 1 if even else r.choice((1, .95, .6, .2))
        for g in range(1 + v1):
            for c in range(1 + two):
                bits = min(4095, int(room * full * share[g * (1 + two) + c] / sum(share)))
                if even: bits = min(4095, room // parts)
                used += bits
                if c and mode != STEREO: t = was[0]		# joint stereo: both the same blocks
                else:
                    t, mixed = was[c]
                    t = 0 if even else r.choice({0: (0, 0, 1), 1: (2,), 2: (2, 3), 3: (0, 1)}[t]); mixed = r.randint(0, 1) if t == 1 else mixed if t else 0
                    was[c] = t = [t, mixed]
                kind, mixed = t; big = 200 if even else r.choice((0, 5, 30, 100, 200, 288)); tab = [r.choice([x for x in range(32) if x not in (4, 14)]) for _ in range(3)]
                if even: tab = [7, 7, 7]
                high = max(HIGH[x] for x in tab) if big else 1
                want = (.3 if even else r.uniform(.03, .4)) / math.sqrt(1 + big * (1 if high < 16 else .05))
                s.put(bits, 12), s.put(big, 9), s.put(max(0, min(255, round(210 + 4 * math.log2(want / max(1, high) ** (4 / 3))))), 8)
                s.put(0 if bits < 200 or even else r.getrandbits(4 if v1 else 9), 4 if v1 else 9)
                s.put(kind > 0, 1)
                if kind: s.put(kind, 2), s.put(mixed, 1), s.put(tab[0], 5), s.put(tab[1], 5), s.put(r.getrandbits(9) & 0o333, 9)
                else: s.put(tab[0] << 10 | tab[1] << 5 | tab[2], 15), s.put(r.getrandbits(7), 7)
                s.put(0 if even else r.getrandbits(2), 2 if v1 else 1), s.put(r.getrandbits(1), 1)
        assert s.n == side * 8, (s.n, side)
        carry = min(carry + main - (used + 7) // 8, 511 if v1 else 255)
        out.append(h.to_bytes(4, 'big') + r.randbytes(2 * crc) + (r.randbytes(side) if wild else s.bytes()) + r.randbytes(main))
    return out

def seven(n): return bytes(n >> s & 127 for s in (21, 14, 7, 0))
def id3(ver, items, flags=0, pad=300):		# (name, its bytes) ...
    b = b''
    for k, v in items: b += k + (len(v).to_bytes(3, 'big') if ver == 2 else (seven(len(v)) if ver == 4 else len(v).to_bytes(4, 'big')) + b'\0\0') + v
    b += bytes(pad); return b'ID3' + bytes((ver, 0, flags)) + seven(len(b)) + b + (b'3DI' + bytes((ver, 0, flags)) + seven(len(b)) if flags & 16 else b'')
def old(title, author): return b'TAG' + title.ljust(30, b'\0') + author.ljust(30, b' ') + bytes(65)

def made(out):
    def put(name, *parts): open(os.path.join(out, name + '.mp3'), 'wb').write(b''.join(x if isinstance(x, bytes) else b''.join(x) for x in parts))
    r = random.Random(1)
    for i, hz in enumerate(HZ):
        for m in (MONO, STEREO, MS, IS, BOTH): put('dice_%d_%s' % (hz, m), frames(r, i, m, 60 if i > 5 else 40))
    tune = lambda n=200, rate=6, kbit=128, mode=STEREO: frames(r, rate, mode, n, kbit, 1)
    picture = b'\0image/jpeg\0\3\0' + r.randbytes(700000)
    put('tag_big', id3(3, [(b'APIC', picture), (b'TIT2', b'\0A title'), (b'TPE1', b'\0An author')]), tune())
    put('tag_two', id3(3, [(b'TIT2', b'\0The first')]), id3(4, [(b'TIT2', b'\3The second'), (b'TPE1', b'\3Its author')], 16), tune())
    put('tag_utf16', id3(3, [(b'TPE1', b'\1\xff\xfe' + 'Dvo\u0159\xe1k \u2013 \u65e5\u672c'.encode('utf-16le')), (b'TIT2', b'\1\xfe\xff' + 'F\xfcr \xc9lise\u2019s'.encode('utf-16be'))]), tune())
    put('tag_utf8', id3(4, [(b'TIT2', b'\3' + '\u0141\xf3d\u017a \U0001f600 x'.encode()), (b'TPE1', b'\2' + '\xc5ngstr\xf6m'.encode('utf-16be'))]), tune(mode=MONO))
    put('tag_22', id3(2, [(b'TT2', b'\0Caf\xe9'), (b'TP1', b'\0' + b'Long ' * 20)]), tune())
    put('tag_zero', id3(3, [(b'TIT2', b'\1\xff\0\xfeP\0i\0')], 0x80), tune())
    put('tag_ext', b'ID3\3\0\x40' + seven(10 + 14) + (6).to_bytes(4, 'big') + bytes(6) + b'TIT2\0\0\0\4\0\0\0Ext', tune())
    put('tag_old', tune(), old(b'Old \xe4', b'Someone'))
    put('tag_none', tune(kbit=320))
    put('tag_vbr', frames(r, 6, MONO, 400)), put('tag_long', frames(r, 7, MONO, 4500, 32, 1))		# (over the frames mp3_open looks at)
    t = tune(400); whole = b''.join(t)
    put('gap_none', whole), put('gap_cut', whole[len(whole) // 4 + 100:])
    put('gap_junk', t[:100], r.randbytes(700), t[100:200], b'\xff' * 3000, t[200:300], r.randbytes(60000), t[300:])
    put('gap_heads', t[:100], bytes.fromhex('FFFB9064') * 10000, t[100:])		# (the slowest to look through: each a header, none with another behind its frame)
    put('gap_late', r.randbytes(200000), t)
    put('gap_joined', t[:200], id3(3, [(b'APIC', picture)]), tune(200, 3, 64))
    put('gap_big', b''.join(tune(6000, 7, 320)))			# 5.7 MB: the list by pieces of 2 KB
    a = tune(20); one = b''.join(a); head = lambda h: h.to_bytes(4, 'big')
    put('bad_empty', b''), put('bad_1', b'\xff'), put('bad_4', head(0xFFFB9064)), put('bad_head', head(0xFFFB9064) * 3000), put('bad_ff', b'\xff' * 70000), put('bad_text', b'No music here. ' * 900)
    put('bad_layer1', head(0xFFFF9064) + bytes(9000)), put('bad_layer2', head(0xFFFD9064) + bytes(9000)), put('bad_free', (head(0xFFFB0064) + bytes(400)) * 40)
    put('bad_tag', b'ID3\3\0\0' + seven(1 << 27) + one), put('bad_tagend', one, b'ID3\3\0\0'), put('bad_frames', b'ID3\3\0\0' + seven(5000) + b'TIT2' + b'\xff' * 5000 + one)
    put('bad_sizes', id3(3, [(b'TIT2', b'\1'), (b'TPE1', b'\3\xc3'), (b'XXXX', b'')]), one), put('bad_last', one, a[0][:4])
    for i in range(9): put('bad_wild%d' % HZ[i], frames(r, i, r.choice((MONO, STEREO, BOTH)), 150, wild=1))

SOUND = {	# left | right, s seconds of it
    'sweep': "0.8*sin(2*PI*20*8/6.6*(exp(t*6.6/8)-1))|0.8*sin(2*PI*14000*8/-6.6*(exp(t*-6.6/8)-1))",
    'noise': 'random(0)*1.6-.8|random(1)*1.6-.8',
    'low': 'random(0)*2-1|random(1)*2-1',			# (all its bits under 7.5 kHz: the most work)
    'chord': '+'.join('.11*sin(2*PI*%d*t)' % f for f in (55, 110, 220, 277, 330, 440, 880, 3520)) + '|' + '+'.join('.11*sin(2*PI*%d*t)' % f for f in (82, 165, 247, 415, 1245, 2489, 4978, 6000)),
    'clicks': 'exp(-150*mod(t,.13))*(random(0)*1.8-.9)|exp(-150*mod(t+.05,.17))*(random(1)*1.8-.9)',
    'square': '.9*sgn(sin(2*PI*50*t))|.9*sgn(sin(2*PI*50*t+.3))*sgn(sin(2*PI*801*t))'}
def lame(out, ffmpeg, modules):
    jobs = []
    def job(src, name, hz, *enc): jobs.append(src + ['-ar', str(hz), '-c:a', 'libmp3lame', *enc, '-map_metadata', '-1', os.path.join(out, name + '.mp3')])
    def sound(s): return ['-f', 'lavfi', '-i', "aevalsrc='%s':s=48000:d=8" % SOUND[s]] + (['-af', 'lowpass=7200:p=2,lowpass=7200:p=2,lowpass=7200:p=2'] if s == 'low' else [])
    for s in SOUND:
        for hz in (44100, 48000):
            for k in (128, 192, 320):
                for j in (0, 1): job(sound(s), '%s_%d_%d%s' % (s, hz, k, '_js' if j else ''), hz, '-b:a', '%dk' % k, '-joint_stereo', str(j))
    for hz, ks in ((32000, (32, 64, 320)), (24000, (16, 64, 160)), (22050, (8, 56, 160)), (16000, (8, 32, 160)), (12000, (8, 64)), (11025, (8, 64)), (8000, (8, 64))):
        for k in ks:
            for s in ('sweep', 'noise', 'clicks', 'chord'): job(sound(s), '%s_%d_%d' % (s, hz, k), hz, '-b:a', '%dk' % k, '-joint_stereo', '1', *(('-ac', '1') if k < 32 else ()))
    for s in SOUND:
        for q in (0, 4, 9): job(sound(s), '%s_v%d' % (s, q), 44100, '-q:a', str(q))
        job(sound(s), s + '_abr', 48000, '-b:a', '160k', '-abr', '1', '-write_xing', '0'), job(sound(s), s + '_mono', 44100, '-b:a', '96k', '-ac', '1', '-reservoir', '0')
    for i, m in enumerate(modules):
        for hz, k in ((44100, 128), (48000, 128), (44100, 192), (48000, 192), (44100, 320), (48000, 320)):
            job(['-t', '20', '-i', m], 'module%d_%d_%d' % (i, hz, k), hz, '-b:a', '%dk' % k, '-joint_stereo', str(int(k < 320)))
    with ThreadPoolExecutor(8) as x:
        for p in x.map(lambda a: subprocess.run([ffmpeg, '-v', 'error', '-nostdin', '-y'] + a, capture_output=True, text=True), jobs):
            if p.returncode or p.stderr: print(p.stderr[:300], file=sys.stderr)
    print(len(jobs), 'files')

os.makedirs(sys.argv[1], exist_ok=True)
made(sys.argv[1]) if len(sys.argv) == 2 else lame(sys.argv[1], sys.argv[2], sys.argv[3:])
