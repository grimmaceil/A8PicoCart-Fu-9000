#!/usr/bin/env python3
"""The menu's banner: tools/banner/banner-320x40.png on the Atari, in ANTIC
mode E (160x40, 2 bits a pixel, black background) with its colours changed
for every line and within lines by a display-list interrupt's raster kernel,
the credits drawn in, a twinkling star (player 3), and the RAM code that
shows it (source/Atari Boot ROM/banner.asm). Writes (never edit them):

  source/Pico VSCode Project/a8_pico_cart/banner.h  what the cart sends at
      the menu's start (CART_CMD_BANNER), the version's place and font
  tools/banner/preview.png  the result in the 800's colours: the art, then 3
      colours a line, then with the changes within lines (2x, 4x)
  build/banner/             kernel.asm, bitmap.bin, banner.bin/.lab/.lst

  MADS=/path/to/mads python tools/mkbanner.py [--check]   (--check: compare banner.h)

The colours: Altirra 4.40's default NTSC palette, measured from its screen
(a test cartridge showing the 128 colours as bands, the window captured and
each band's middle read). The timing: the Altirra Hardware Reference Manual
(scan line timing, DMA, WSYNC, GTIA's colour register delay); Altirra itself
shows the result (tests/altirra), the real 800 has the last word.
"""
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
SRC = os.path.join(REPO, 'source', 'Atari Boot ROM')
FW = os.path.join(REPO, 'source', 'Pico VSCode Project', 'a8_pico_cart')
OUT = os.path.join(REPO, 'build', 'banner')
ART = os.path.join(HERE, 'banner', 'banner-320x40.png')
MADS = os.environ.get('MADS', 'mads')

# ---- Altirra 4.40's default NTSC palette: colour $hl -> PAL[$hl >> 1] (hue h, luminance l)
PAL = np.array([
    (0, 0, 0), (22, 21, 23), (62, 60, 63), (103, 100, 106), (131, 126, 133), (170, 164, 173), (205, 198, 210), (243, 235, 248),
    (0, 2, 0), (7, 42, 0), (54, 79, 0), (98, 117, 0), (127, 142, 0), (167, 179, 39), (203, 213, 85), (242, 249, 129),
    (12, 0, 0), (61, 24, 0), (101, 61, 0), (143, 100, 0), (170, 126, 0), (210, 163, 58), (245, 197, 100), (255, 234, 143),
    (40, 0, 0), (90, 0, 0), (131, 41, 0), (173, 82, 22), (200, 109, 57), (240, 147, 101), (255, 182, 140), (255, 219, 180),
    (54, 0, 0), (103, 0, 0), (144, 24, 41), (187, 69, 86), (214, 96, 114), (254, 135, 155), (255, 170, 191), (255, 208, 231),
    (51, 0, 16), (99, 2, 61), (140, 26, 101), (183, 66, 142), (210, 93, 169), (250, 132, 209), (255, 167, 244), (255, 204, 255),
    (26, 10, 66), (76, 21, 109), (119, 39, 147), (161, 74, 187), (189, 100, 214), (229, 137, 253), (255, 171, 255), (255, 208, 255),
    (0, 19, 95), (34, 31, 137), (81, 52, 174), (125, 86, 214), (153, 111, 241), (193, 148, 255), (229, 182, 255), (255, 218, 255),
    (0, 20, 99), (0, 35, 141), (18, 62, 178), (76, 98, 218), (106, 124, 244), (148, 161, 255), (185, 194, 255), (224, 231, 255),
    (0, 14, 77), (0, 37, 120), (0, 72, 157), (0, 110, 197), (42, 136, 224), (96, 174, 255), (137, 208, 255), (179, 244, 255),
    (0, 4, 33), (0, 44, 77), (0, 82, 116), (0, 121, 157), (0, 147, 184), (34, 185, 223), (94, 219, 255), (142, 255, 255),
    (0, 11, 0), (0, 53, 18), (0, 91, 60), (0, 130, 103), (0, 156, 131), (0, 194, 171), (74, 227, 208), (127, 255, 246),
    (0, 18, 0), (0, 59, 0), (0, 95, 0), (0, 134, 43), (0, 159, 74), (38, 197, 117), (97, 230, 154), (144, 255, 194),
    (0, 15, 0), (0, 57, 0), (0, 93, 0), (0, 131, 0), (49, 156, 13), (101, 193, 70), (142, 227, 110), (183, 255, 152),
    (0, 5, 0), (0, 47, 0), (35, 83, 0), (83, 121, 0), (112, 146, 0), (154, 183, 41), (190, 217, 86), (229, 253, 130),
    (3, 0, 0), (50, 30, 0), (90, 67, 0), (132, 105, 0), (159, 131, 0), (199, 168, 49), (234, 202, 93), (255, 239, 136),
], float)


def lab(rgb):
    """sRGB 0-255 (..., 3) -> CIE Lab (D65)"""
    c = np.asarray(rgb, float) / 255
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    xyz = c @ np.array([[0.4124, 0.2126, 0.0193], [0.3576, 0.7152, 0.1192], [0.1805, 0.0722, 0.9505]])
    xyz /= (0.9505, 1.0, 1.089)
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PLAB = lab(PAL)

# ---- the credits and the version (the user's layout, 2026-12-03): a pixel font in
# mode-E pixels, 5 lines tall; letters 3 wide but M 5, K, N, A 4, I, '.' and ' ' 1
GLYPH = {
    'A': '.##.#..######..##..#', 'C': '####..#..#..###', 'E': '####..##.#..###', 'G': '####..#.##.####',
    'I': '#####', 'K': '#..##.#.##..#.#.#..#', 'L': '#..#..#..#..###', 'M': '#...###.###.#.##...##...#',
    'N': '#..###.##.###..##..#', 'O': '####.##.##.####', 'R': '####.###.#.##.#', 'S': '####..###..####',
    'T': '###.#..#..#..#.', 'V': '#.##.##.##.#.#.', '.': '....#', ' ': '.....',
    '0': '####.##.##.####', '1': '.#.##..#..#.###', '2': '###..#####..###', '3': '###..####..####',
    '4': '#.##.####..#..#', '5': '####..###..####', '6': '####..####.####', '7': '###..#..#..#..#',
    '8': '####.#####.####', '9': '####.####..####',
}


def gw(c):
    return len(GLYPH[c]) // 5


def text_w(s):
    return sum(gw(c) for c in s) + len(s) - 1


def glyph_pixels(s, x0):
    """(x, row) of each pixel of s from x0"""
    x = x0
    for c in s:
        w, g = gw(c), GLYPH[c]
        for r in range(5):
            for i in range(w):
                if g[r * w + i] == '#':
                    yield x + i, r
        x += w + 1


CREDIT_L, CREDIT_R, CREDIT_Y = 'ELECTROTRAINS 2023', 'MIKE GRIMM 2026', 35
COOL = [(200, 240, 255), (160, 210, 255), (130, 180, 255), (120, 150, 255), (140, 120, 240)]	# light blue to violet, as "PicoCart"
WARM = [(255, 240, 120), (255, 210, 80), (255, 170, 50), (250, 130, 40), (240, 90, 40)]		# yellow to orange, as "Fu 9000"
VER_X, VER_W, VER_RGB = 15, 5 * 3 + 2 + 6, (170, 220, 255)	# the version: lines 0-4 from column 15, light blue; 7 characters (vX.Y.ZZ: 5 of 3 pixels, 2 stops of 1, 6 gaps)
VER_REG = 0				# ... in COLPF0 (2-bit value 1), which lines 0-4 keep light blue up to the box's end

# ---- the 800's scan line (Altirra Hardware Reference Manual, "Scan line timing"):
# 114 cycles; missile DMA at 0, a mode line's display list instruction at 1 (every
# mode E line is one), the players at 2-5, an LMS's address at 6-7 (the banner's
# first line), mode E's 40 bytes at the even cycles 20-98 (normal width), refresh
# at 25, 29 ... 57 (odd cycles: never pushed). Line -1 is the blank line of the DLI.
def dma(line):
    s = {0, 2, 3, 4, 5} | set(range(25, 58, 4))
    if line >= 0:
        s |= {1} | set(range(20, 99, 2))
        if line == 0:
            s |= {6, 7}
    return s


# A line's code starts after the last line's STA WSYNC, which writes at cycle 99-103
# (padded so: every line starts alike): the CPU runs the next instruction's first
# cycle then (shown as -10), waits to cycle 105 (-9 to -1: still the last line's),
# then has the line's free cycles
STREAM = {L: list(range(-10, 0)) + [c for c in range(114) if c not in dma(L)] for L in range(40)}
WSYNC_LO, WSYNC_HI = 99, 103


def pixel(t):
    """a colour register written at cycle t: the first pixel with the new colour
    (Altirra shows it at position 2t + 1, pixel 0 at position $30: two colour
    clocks after the manual's 2t - 1; measured on this banner, tests/altirra)"""
    return 2 * t - 47


BOUNDS = {L: sorted({pixel(t) for t in STREAM[L] if 24 <= t <= 101}) for L in range(40)}
COLPF = (0xD016, 0xD017, 0xD018)
HPOSP3, SIZEP3, COLPM3 = 0xD003, 0xD00B, 0xD015
# the star's player back as the cursor's (setup_pmg in A8PicoCart.asm), below the star
RESTORE = {14: [(HPOSP3, 0xA0)], 15: [(SIZEP3, 0x03)], 16: [(COLPM3, 0x48)]}
# The colour match: hue and chroma first, to keep the art's saturation (the
# user, v0.2.11: "more saturated", "Fu 9000" came out brown from the nearest
# colour in Lab). In CIE LCh: a hue's difference counts 3x, chroma under the
# art's 2x and over it 1x (greys stay grey), lightness 1x darker (a dark warm
# colour reads as brown) and 0.4x lighter. The banner keeps 85% of the art's
# chroma this way, its hues 7.7 degrees off on average (v0.2.7's: 81%, 10.5)
KL, KC, KH = (1.0, 0.4), (2.0, 1.0), 3.0


def match(a):
    """the cost of each Atari colour for each Lab colour in a: (..., 128)"""
    a, b = a[..., None, :], PLAB
    C1, C2 = np.hypot(a[..., 1], a[..., 2]), np.hypot(b[..., 1], b[..., 2])
    dh = np.arctan2(a[..., 2], a[..., 1]) - np.arctan2(b[..., 2], b[..., 1])
    dH = 2 * np.sqrt(C1 * C2) * np.sin(dh / 2)
    dL = np.where(b[..., 0] < a[..., 0], KL[0], KL[1]) * (a[..., 0] - b[..., 0])
    dC = np.where(C2 < C1, KC[0], KC[1]) * (C1 - C2)
    return np.sqrt(dL ** 2 + dC ** 2 + (KH * dH) ** 2)


RISK = 2	# pixels each side of a change that may see either colour (the real 800 vs this model)


def schedule(L, events, extra=()):
    """The code of banner line L: events [(b, reg, colour)], b = 0 before the
    line, else the first pixel of the new colour (sorted); extra [(addr, value)]
    after them. -> (asm lines, each event's real first pixel) or None"""
    st, pos, regs, out, real = STREAM[L], 0, {'a': None, 'x': None, 'y': None}, [], []
    todo = [(b, COLPF[r], 2 * v) for b, r, v in events] + [(None, a, v) for a, v in extra]	# (colour index -> its value)

    def load(i, keep):
        """a register for todo[i]'s value: one no write up to i needs"""
        need = [v for _, _, v in todo[i:]]
        free = [k for k in 'axy' if k != keep and (regs[k] is None or regs[k] not in need[:need.index(todo[i][2]) + 1])]
        if not free:
            return None
        k = max(free, key=lambda k: need.index(regs[k]) if regs[k] in need else 99)
        regs[k] = todo[i][2]
        out.append('ld%s #$%02X' % (k, todo[i][2]))
        return k

    def delay(d):
        out.extend(['nop'] * (d // 2 - (d & 1)) + (['bit $00'] if d & 1 else []))

    for i, (b, addr, v) in enumerate(todo):
        k = next((k for k in 'axy' if regs[k] == v), None)
        if k is None:
            k = load(i, None)
            pos += 2
        if b:
            want = (b + 47 + 1) // 2		# the cycle that shows from pixel b (or the next)
            j = next((j for j in range(pos + 3, len(st)) if st[j] >= want), len(st) - 1)
            d = max(0, j - pos - 3)
            # loads for the next writes in the wait, into registers no write before them needs
            for n in range(i + 1, len(todo)):
                if d < 2:
                    break
                if todo[n][2] in regs.values():
                    continue
                before = {regs[k]} | {x[2] for x in todo[i + 1:n]}
                spare = [r for r in 'axy' if r != k and regs[r] not in before]
                if not spare:
                    break
                r = spare[0]
                regs[r] = todo[n][2]
                out.append('ld%s #$%02X' % (r, todo[n][2]))
                pos += 2
                d -= 2
            d = 2 if d == 1 else d
            delay(d)
            pos += d
        t = st[pos + 3]
        if b == 0 and t > 23:
            return None
        out.append('st%s $%04X' % (k, addr))
        pos += 4
        real.append(0 if not b else pixel(t))
    j = next((j for j in range(pos + 3, len(st)) if st[j] >= WSYNC_LO), None)
    if j is None:
        return None
    d = j - pos - 3
    d = 2 if d == 1 else d
    if st[pos + d + 3] > WSYNC_HI:
        return None
    delay(d)
    out.append('sta $D40A')
    return out, real


class Line:
    """one banner line's colours: the registers' colours as the line starts
    (None: not set), its writes [(b, reg, colour index 0-127)] (b = 0: before
    the line), their real first pixels, its code. prev: the line above, which
    may take this line's writes before it (after its own last use of that
    register: hblank cycles are few); line 0's go in the DLI's blank line"""

    def __init__(self, L, D, start, zoned, prev, forced=()):
        self.L, self.D, self.start, self.zoned, self.prev = L, D, list(start), zoned, prev
        self.events, self.real, self.code, self.forced, self.pre = [], [], None, list(forced), {}

    def regcost(self, events, real, start=None):
        """per register, the cost of each pixel in its colour there (a change's
        RISK pixels: the worse of its two colours)"""
        D, out = self.D, []
        for r in range(3):
            c0 = (start or self.start)[r]
            edges = [(x, v) for (b, rr, v), x in zip(events, real) if rr == r]
            c0 = next((v for x, v in edges if x == 0), c0)
            cost = np.full(160, 1e4) if c0 is None else D[:, c0].copy()
            prev = c0
            for x, v in sorted(e for e in edges if e[0] > 0):
                cost[x:] = D[x:, v]
                lo, hi = max(0, x - RISK), min(160, x + RISK)
                if prev is not None:
                    cost[lo:hi] = np.maximum(D[lo:hi, prev], D[lo:hi, v])
                prev = v
            out.append(cost)
        return np.array(out)

    def evaluate(self, events, real, start=None):
        allc = np.vstack([self.D[:, 0][None], self.regcost(events, real, start)])
        return allc.min(0).sum(), allc.argmin(0)

    def try_events(self, events, start=None):
        events = sorted(events, key=lambda e: (e[0], e[1]))
        s = schedule(self.L, events, RESTORE.get(self.L, ()))
        if s is None:
            return None
        return self.evaluate(events, s[1], start)[0], events, s

    def take(self, t):
        self.cost, self.events, (self.code, self.real) = t
        self.pix = self.evaluate(self.events, self.real)[1]

    def end_colours(self):
        col = list(self.start)
        for (b, r, v), x in sorted(zip(self.events, self.real), key=lambda e: e[1]):
            col[r] = v
        return col

    def hoist(self, r, c, apply=False):
        """colour c in register r before this line, written by the line above
        after its last pixel in r: True if it fits there (line 0: the DLI's line)"""
        p = self.prev
        if p is None:
            if apply:
                self.pre[r] = c
            return len(self.pre) < 3 or r in self.pre
        if not p.zoned:
            return False
        used = np.nonzero(p.pix == r + 1)[0]
        lo = used.max() + RISK + 1 if len(used) else 0
        lo = max([lo] + [x + 1 for (bb, rr, vv), x in zip(p.events, p.real) if rr == r])	# (after its last write there)
        for b in BOUNDS[p.L]:
            if b >= lo and not any(e[0] == b for e in p.events):
                t = p.try_events(p.events + [(b, r, c)])
                if t and t[0] <= p.cost + 0.5:
                    if apply:
                        p.take(t)
                    return True
        return False

    def candidates(self):
        D, L = self.D, self.L
        allc = np.vstack([D[:, 0][None], self.regcost(self.events, self.real)])
        cur = allc.min(0)
        C = np.concatenate([[0], np.cumsum(cur)])
        bounds = [0] + (BOUNDS[L] if self.zoned else [])
        out = []
        for r in range(3):
            A = np.minimum(np.delete(allc, r + 1, 0).min(0)[:, None], D)
            S = np.vstack([np.zeros(128), np.cumsum(A, 0)])
            xs = sorted(x for (b, rr, v), x in zip(self.events, self.real) if rr == r and x > 0)
            had = {x for (b, rr, v), x in zip(self.events, self.real) if rr == r}
            for i, b1 in enumerate(bounds):
                if L < 5 and r == VER_REG and b1 <= VER_X + VER_W + RISK:
                    continue	# (the version's colour: COLPF0 light blue to its box's end)
                if b1 in had:
                    continue
                e = next((x for x in xs if x > b1), 160)
                g = (C[e] - C[b1]) - (S[e] - S[b1])
                c = int(g.argmax())
                if g[c] > 1:
                    out.append((g[c], [(b1, r, c)]))
                old = self.colour_at(r, b1)
                b2s = [b for b in bounds[i + 1:] if b < e]
                if old is None or not b2s:
                    continue
                g2 = (C[b2s] - C[b1])[:, None] - (S[b2s] - S[b1])
                for k, b2 in enumerate(b2s):
                    c = int(g2[k].argmax())
                    if g2[k, c] > 1 and c != old:
                        out.append((g2[k, c], [(b1, r, c), (b2, r, old)]))
        out.sort(key=lambda x: -x[0])
        return out

    def colour_at(self, r, x):
        c = self.start[r]
        for (b, rr, v), y in sorted(zip(self.events, self.real), key=lambda e: e[1]):
            if rr == r and y <= x:
                c = v
        return c

    def plan(self):
        D = self.D
        for b, r, v in self.forced:
            if self.hoist(r, v, True):
                self.start[r] = v
            else:
                self.events.append((b, r, v))
        t = self.try_events(self.events)
        assert t, 'line %d: the forced writes don\'t fit' % self.L
        self.take(t)
        while True:
            best, tried = None, 0
            for g, ev in self.candidates():
                if tried > 60 or (best and tried > 8):
                    break
                tried += 1
                if len(ev) == 1 and ev[0][0] == 0 and self.hoist(ev[0][1], ev[0][2]):
                    st = list(self.start)
                    st[ev[0][1]] = ev[0][2]
                    t = self.try_events(self.events, st)
                    kind = 'hoist'
                else:
                    t = self.try_events(self.events + ev)
                    kind = 'add'
                if t and self.cost - t[0] > 2 and (best is None or t[0] < best[0][0]):
                    best = (t, kind, ev)
            if best is None:
                break
            t, kind, ev = best
            if kind == 'hoist':
                b, r, v = ev[0]
                self.hoist(r, v, True)
                self.start[r] = v
            self.take(t)
        # each write's colour again, with the others as they are
        for _ in range(2):
            for i, (b, r, v) in enumerate(list(self.events)):
                if (b, r, v) in self.forced:
                    continue
                allc = np.vstack([D[:, 0][None], self.regcost(self.events, self.real)])
                others = np.delete(allc, r + 1, 0).min(0)
                x = self.real[i]
                e = min([y for (bb, rr, vv), y in zip(self.events, self.real) if rr == r and y > x] + [160])
                c = int(np.minimum(others[x:e, None], D[x:e, :]).sum(0).argmin())
                if c != v:
                    t = self.try_events(self.events[:i] + [(b, r, c)] + self.events[i + 1:])
                    if t and t[0] < self.cost:
                        self.take(t)
        return self

    def colours(self):
        """per pixel, the colour index it shows (0 = black)"""
        col = np.zeros((4, 160), int)
        for r in range(3):
            col[r + 1] = self.colour_at(r, -1) or 0
        for (b, r, v), x in sorted(zip(self.events, self.real), key=lambda e: e[1]):
            col[r + 1, x:] = v
        return col[self.pix, np.arange(160)]


def target():
    """the art as mode E's 160x40, credits and version box drawn in: RGB floats"""
    im = np.asarray(Image.open(ART).convert('RGB'), float)
    assert im.shape == (40, 320, 3), im.shape
    t = (im[:, 0::2] + im[:, 1::2]) / 2
    for s, x0, cols in ((CREDIT_L, 2, COOL), (CREDIT_R, 158 - text_w(CREDIT_R), WARM)):
        for x, r in glyph_pixels(s, x0):
            t[CREDIT_Y + r, x] = cols[r]
    t[0:6, VER_X - 4:VER_X + VER_W + 4] = 0	# the version's box, and the stars beside it (they read as stops)
    return t


def plan(t, zoned):
    tl = lab(t)
    vcol = int(((PLAB - lab(np.array(VER_RGB, float))) ** 2).sum(1).argmin())
    lines, start = [], [None, None, None]
    for L in range(40):
        D = match(tl[L])
        forced = [(0, VER_REG, vcol)] if L < 5 and start[VER_REG] != vcol else []
        ln = Line(L, D, start, zoned, lines[-1] if lines else None, forced).plan()
        lines.append(ln)
        start = ln.end_colours()
    for a, b in zip(lines, lines[1:]):	# (each line starts with the colours the one above leaves)
        assert all(x is None or x == y for x, y in zip(b.start, a.end_colours())), 'line %d: its start colours' % b.L
    return lines, vcol


def render(lines):
    return np.array([PAL[ln.colours()] for ln in lines])


def bitmap(lines):
    """mode E's bytes: 4 pixels a byte, the leftmost in bits 7-6"""
    pix = np.array([ln.pix for ln in lines]).reshape(40, 40, 4)
    return bytes((pix[..., 0] << 6 | pix[..., 1] << 4 | pix[..., 2] << 2 | pix[..., 3]).astype(np.uint8).ravel())


def star_hpos(t):
    """player 3's position for the star: bit 4 (its middle) on the art's
    starburst, the brightest spot of lines 0-12 around the middle"""
    y = t[0:13, 60:100].sum(2)
    y = y[:-2] + y[1:-1] + y[2:]
    x = int(np.unravel_index(y.argmax(), y.shape)[1]) + 60
    return 0x30 + x - 3


def kernel_asm(lines):
    out = ['; tools/mkbanner.py made this from tools/banner/banner-320x40.png: the',
           "; banner's raster kernel (banner.asm's DLI). Don't edit.",
           "; (blank line 31) line 0's colours"]
    for r, c in sorted(lines[0].pre.items()):
        out += ['\tlda #$%02X' % (2 * c), '\tsta $%04X' % COLPF[r]]
    out.append('\tsta $D40A')
    for ln in lines:
        ev = sorted(zip(ln.events, ln.real), key=lambda e: (e[1], e[0][1]))
        out.append('; line %d: %s' % (ln.L, ', '.join('COLPF%d $%02X %s' % (r, 2 * v, 'before' if b == 0 else 'from %d' % x)
                                                   for (b, r, v), x in ev) or 'as line %d' % (ln.L - 1)))
        out += ['\t' + c for c in ln.code]
    return '\n'.join(out) + '\n'


def c_bytes(data):
    return [('  ' + ', '.join('0x%02x' % b for b in data[i:i + 12]) + ',') for i in range(0, len(data), 12)]


def banner_h(bin, ver_value):
    font = '0123456789V.'
    lines = ["// The menu's banner (CART_CMD_BANNER): made by tools/mkbanner.py from",
             "// tools/banner/banner-320x40.png and source/Atari Boot ROM/banner.asm. Don't edit.",
             '#ifndef BANNER_H', '#define BANNER_H',
             '#define BANNER_ADDR\t\t0x%04X\t// in Atari RAM (banner.inc: BN_BITMAP, the bitmap first)' % 0x1000,
             '#define BANNER_LEN\t\t%d' % len(bin),
             '#define BANNER_VER_X\t%d\t// the version, drawn by the cart: from this mode E pixel, lines 0-4,' % VER_X,
             '#define BANNER_VER_VALUE\t%d\t// ... in this colour register (COLPF0 + value - 1),' % ver_value,
             '#define BANNER_VER_W\t%d\t// ... in at most this many pixels (black in the art)' % VER_W,
             "#define BANNER_GLYPHS\t\"%s\"\t// its font: each glyph's width, then its 5 rows (bit 0 the rightmost pixel)" % font,
             'static const unsigned char banner_glyph[%d][6] = {' % len(font)]
    for ch in font:
        w, g = gw(ch), GLYPH[ch]
        rows = [int(g[r * w:(r + 1) * w].replace('#', '1').replace('.', '0'), 2) for r in range(5)]
        lines.append('  { %d, %s },\t// %s' % (w, ', '.join('0x%02x' % v for v in rows), ch))
    lines += ['};', 'static const unsigned char banner_bin[BANNER_LEN] = {'] + c_bytes(bin)
    lines[-1] = lines[-1].rstrip(',')
    lines += ['};', '#endif', '']
    return '\r\n'.join(lines)


def mads(src, name):
    binf, lab, lst = (os.path.join(OUT, name + x) for x in ('.bin', '.lab', '.lst'))
    r = subprocess.run([MADS, src, '-o:' + binf, '-t:' + lab, '-l:' + lst, '-i:' + OUT, '-i:' + SRC],
                       cwd=OUT, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-2000:], r.stderr[-500:])
        sys.exit(r.returncode)
    labels = {}
    for line in open(lab):
        m = re.match(r'\s*[0-9A-F]+\s+([0-9A-F]{4})\s+(\S+)', line)
        if m:
            labels[m.group(2).upper()] = int(m.group(1), 16)
    return open(binf, 'rb').read(), labels


def main():
    check = '--check' in sys.argv
    os.makedirs(OUT, exist_ok=True)
    t = target()
    flat, _ = plan(t, False)
    zoned, vcol = plan(t, True)
    for name, ls in (('3 a line', flat), ('zoned', zoned)):
        print('%-9s cost %.0f, writes within lines %d' % (name, sum(l.cost for l in ls),
              sum(1 for l in ls for e in l.events if e[0])))
    open(os.path.join(OUT, 'bitmap.bin'), 'wb').write(bitmap(zoned))
    open(os.path.join(OUT, 'kernel.asm'), 'w').write(kernel_asm(zoned))
    open(os.path.join(OUT, 'gen.inc'), 'w').write('; tools/mkbanner.py: from the art\nSTAR_HPOS = $%02X\n' % star_hpos(t))
    bin, lab = mads(os.path.join(SRC, 'banner.asm'), 'banner')
    print('banner: $1000-$%04X, %d bytes (kernel from $%04X), %d chunks of 216'
          % (0x1000 + len(bin) - 1, len(bin), lab['DLI'], -(-len(bin) // 216)))
    ok = True
    h = banner_h(bin, VER_REG + 1)
    path = os.path.join(FW, 'banner.h')
    old = open(path, newline='').read() if os.path.exists(path) else None
    if check:
        ok = old == h
        print('banner.h ' + ('matches' if ok else 'DIFFERS'))
    else:
        open(path, 'w', newline='').write(h)
        print('banner.h written' + (' (unchanged)' if old == h else ''))
        # the preview: the art, 3 colours a line, with changes within lines; 2x wide pixels
        rows = [t, render(flat), render(zoned)]
        gap = np.zeros((4, 160, 3))
        pic = np.concatenate([np.concatenate([r, gap]) for r in rows])[:-4]
        pic = np.repeat(pic, 2, 1)
        img = Image.fromarray(np.clip(pic, 0, 255).astype(np.uint8))
        img.resize((img.width * 4, img.height * 4), Image.NEAREST).save(os.path.join(HERE, 'banner', 'preview.png'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
