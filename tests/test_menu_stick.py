#!/usr/bin/env python3
"""The menu's sticks (A8PicoCart.asm: wait_for_vsync, which reads the ports all through a frame, and read_joystick), run from the ROM image (rom.h) on a small 6502
with a beam: a stick in either port moves at once and again every 8 frames, a press of fire counts once; a CX22 switched to trak-ball shows itself (vpad.c's
vpad_ways has the rule) and moves the menu the way it is rolled and no other, a line every 4 counts, 20 lines a second at most; beside it at rest, however its lines are,
the other port's stick works; a stick in its place does again. The wait ends on line 2 of every field, none missed, NTSC and PAL."""
import multiprocessing, os, random, re, sys
here = os.path.dirname(os.path.abspath(__file__))
rom = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})\b', open(os.path.join(here, '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'rom.h')).read()))[:8192]
at = rom.index(bytes([0xA5, 0x8B, 0xC9, 0x01, 0xF0])) - 3			# jsr read_joystick / lda trigger_pressed / cmp #1 / beq: the main loop's
READ = rom[at + 1] | rom[at + 2] << 8
INIT = 0xA000 + rom.index(bytes([0xA9, 0x01, 0x85, 0x88, 0xA9, 0x0F, 0x85, 0x89]))
WAIT = re.search(rb'\x20(..)\x20..\x20..\x20..\xF0', rom, re.S).group(1)		# jsr wait_for_vsync / scroll_tick / check_option / GetKey / beq
WAIT = WAIT[0] | WAIT[1] << 8
TRIG0, FIRE, WAY = 0xD010, 0x8B, 0x8C
LINES = 262
clock = 0.0				# cycles since a line 0
port = lambda f: 255	# PORTA at a time, in fields
m = bytearray(65536)
m[0xA000:0xC000] = rom
bad = []


def call(pc):
    a = x = y = n = z = c = 0
    sp = []
    global clock
    for _ in range(60000):
        line = clock / 114 % LINES
        clock += 3.5 * (1.5 if 8 <= line < 200 else 1.1)		# (an instruction, the screen's fetches)
        o, lo, w = m[pc], m[pc + 1], m[pc + 1] | m[pc + 2] << 8
        pc += 1
        if w == 0xD40B: m[w] = int(line) // 2
        elif w == 0xD300: m[w] = port(clock / 114 / LINES)
        mode = o & 0x1F
        if o in (0x60,):
            if not sp:
                return
            pc = sp.pop()
        elif o == 0x20: sp.append(pc + 2); pc = w
        elif o == 0x4C: pc = w
        elif o & 0x1F == 0x10:
            pc += 1
            if ((not n, n, 1, 1, not c, c, not z, z)[o >> 5]): pc += lo - (lo & 128) * 2
        elif o in (0xCA, 0x88, 0xE8, 0xC8, 0xAA, 0xA8, 0x8A, 0x98):
            if o == 0xCA: v = x = x - 1 & 255
            elif o == 0x88: v = y = y - 1 & 255
            elif o == 0xE8: v = x = x + 1 & 255
            elif o == 0xC8: v = y = y + 1 & 255
            elif o == 0xAA: v = x = a
            elif o == 0xA8: v = y = a
            elif o == 0x8A: v = a = x
            else: v = a = y
            n, z = v >> 7, not v
        elif o in (0x4A, 0x0A):
            c, a = (a & 1, a >> 1) if o == 0x4A else (a >> 7, a << 1 & 255)
            n, z = a >> 7, not a
        else:
            imm = mode == 0x09 or o in (0xA0, 0xA2, 0xC0, 0xE0)
            idx = y if o in (0xB6, 0x96, 0xBE) else x
            if imm: e = pc; pc += 1
            elif mode & 0x1C == 0x04: e = lo; pc += 1
            elif mode & 0x1C == 0x14: e = lo + idx & 255; pc += 1
            elif mode & 0x1C == 0x0C: e = w; pc += 2
            elif mode == 0x19: e = w + y; pc += 2
            elif mode & 0x1C == 0x1C: e = w + idx; pc += 2
            else: raise SystemExit('opcode %02X at %04X' % (o, pc - 1))
            k, g = o >> 5, o & 3
            if g == 1:
                if k == 4: m[e] = a; continue
                if k == 6: v = a - m[e]; c = v >= 0; v &= 255
                elif k == 5: v = a = m[e]
                elif k == 0: v = a = a | m[e]
                elif k == 1: v = a = a & m[e]
                elif k == 2: v = a = a ^ m[e]
                elif k == 3: v = a + m[e] + c; c, v = v >> 8, v & 255; a = v
                else: v = a - m[e] - (not c); c, v = v >= 0, v & 255; a = v
            elif g == 0:
                if k == 4: m[e] = y; continue
                if k == 5: v = y = m[e]
                elif k == 6 or k == 7: v = (y if k == 6 else x) - m[e]; c = v >= 0; v &= 255
                else: raise SystemExit('opcode %02X at %04X' % (o, pc))
            else:
                if k == 4: m[e] = x; continue
                if k == 5: v = x = m[e]
                elif k == 2: c, v = m[e] & 1, m[e] >> 1; m[e] = v
                elif k == 0: c, v = m[e] >> 7, m[e] << 1 & 255; m[e] = v
                elif k == 6: v = m[e] = m[e] - 1 & 255
                elif k == 7: v = m[e] = m[e] + 1 & 255
                else: raise SystemExit('opcode %02X at %04X' % (o, pc))
            n, z = v >> 7, not v
    raise SystemExit('no end')


def frame(t0=1, t1=1):
    global clock
    n = int(clock / 114 / LINES)
    call(WAIT)
    line = clock / 114 - LINES * (n + 1)
    check(2 <= line < 3.2, 'the wait ends at line', round(line, 1), 'of', LINES)
    m[TRIG0], m[TRIG0 + 1] = t0, t1
    call(READ)
    return m[WAY], m[FIRE]


class Ball:
    """a CX22 at Trak-ball: an axis's second line its motion, a square wave, its first the direction, latched as that rises (1 right, down); v counts a field"""
    def __init__(self): self.at, self.l, self.v, self.t = [0.3, 0.2], 15, (0, 0), clock / 114 / LINES
    def __call__(self, t):
        for a, v in enumerate(self.v):
            self.at[a] += v * (t - self.t)
            hi, b = int(self.at[a] * 2 + 1e6) & 1, 2 * a
            if hi and not self.l >> (b + 1) & 1: self.l = self.l & ~(1 << b) | (v > 0) << b
            self.l = self.l & ~(2 << b) | hi << (b + 1)
        self.t = t
        return self.l


def check(ok, *what):
    if not ok: bad.append(what); print('FAIL', *what)


def plug(p, a, b=lambda t: 15):		# a in port p, b in the other
    global port
    port = (lambda t: a(t) | b(t) << 4) if p == 0 else (lambda t: b(t) | a(t) << 4)


def fresh():
    m[0:256] = bytes(random.randrange(256) for _ in range(256))		# (what the menu finds there)
    call(INIT)
    plug(0, lambda t: 15)
    [frame() for _ in range(3)]


def stick(p, s, n, b=lambda t: 15):
    plug(p, lambda t: s, b)
    return [frame()[0] for _ in range(n)]


def case(c):
    global LINES, clock, port
    LINES, p, speed = c
    random.seed(1)
    clock = 1140.0
    fresh()
    for b in 1, 2, 4, 8:
        got = stick(p, 15 ^ b, 20) + stick(p, 15, 12)
        check(got == [b] + ([0] * 7 + [b]) * 2 + [0] * 15, 'port', p + 1, 'stick', b, got)
    got = [frame(p, 1 - p)[1] for _ in range(9)] + [frame()[1] for _ in range(3)]
    check(got == [1] + [0] * 11, 'port', p + 1, 'fire', got)
    ball = Ball()
    plug(p, ball)
    ball.v = -speed, -speed
    [frame() for _ in range(20)]
    for x, y, b in (-1, 0, 4), (1, 0, 8), (0, -1, 1), (0, 1, 2):
        ball.v = 0, 0
        [frame() for _ in range(6)]
        ball.v = x * speed, y * speed
        got = [frame()[0] for _ in range(60)]
        n, want = sum(g == b for g in got), min(20, 60 * speed / 4)
        check(sum(got) == n * b and abs(n - want) <= 1.5, 'port', p + 1, 'ball', speed, (x, y), n, 'lines, not', round(want, 1), [g for g in got if g and g != b])
    for rest in range(16):		# at rest, however its lines are, it moves nothing, and the other port's stick does
        ball.v = -speed, -speed
        [frame() for _ in range(4)]
        ball.v = 0, 0
        [frame() for _ in range(6)]
        got = stick(1 - p, 15, 9, lambda t: rest) + stick(1 - p, 13, 4, lambda t: rest) + stick(1 - p, 15, 9, lambda t: rest)
        check(got == [0] * 9 + [2] + [0] * 12, 'port', p + 1, 'ball at rest', rest, got)
        plug(p, ball)
    stick(p, 15, 4), stick(p, 14, 3), stick(p, 15, 9)		# a stick in its place: an up, let go
    got = stick(p, 13, 4) + stick(p, 15, 9)
    check(got == [2] + [0] * 12, 'port', p + 1, 'a stick after the ball', got)
    return bad


if __name__ == '__main__':
    with multiprocessing.Pool(5) as pool:
        bad = sum(pool.map(case, ((262, 0, 0.4), (262, 0, 1), (312, 1, 1.7), (262, 1, 4), (312, 0, 16))), [])
    print('test_menu_stick (the sticks, fire, a trak-ball in either port, NTSC and PAL): %s' % ('FAIL' if bad else 'PASS'))
    sys.exit(bool(bad))
