#!/usr/bin/env python3
"""The text reader, in Altirra (run_all.py runs these; see its text and
docs/superpowers/specs/2026-11-29-printer-reader-design.md).

What is tested here is the 6502's side, the menu ROM's `reader`, against the
real OS ROMs: RETURN on a .TXT file opens it (OPEN_ITEM answers 7), the
screen is pointed at the page in the cartridge's window ($B400: the address
in the OS's own display list), the keys send the moves ($D5E0: 1 a line down,
$FF a line up, 23 a page on, $E9 a page back) from RAM and nothing else does, ESC leaves with READER_CLOSE
and the menu is as it was, to the byte; RETURN opens it again; and RESET
while it is open ends in the menu. The stick and the trigger are tested with
a copy of the ROM whose menu reads two RAM bytes for them (Altirra's own
aren't moved by the harness).

The model (a8pc400.atdevice.in) stands in for the cartridge: its page shows
23 rows of a made-up file from the top row on and a status row, and moves
with each write to $D5E0. The page is read as ANTIC gets it, from $B400 in
the cartridge's window. The firmware's side (what is on the page, the
wrapping, the file, which core serves when) is in the unit tests and the bus
simulation: Altirra has neither the Pico nor bus timing.
"""
import os
import re

import run_altirra

SCREEN = 0x9C40		# graphics 0 with a cartridge at $A000 (48K or more)
DLIST = 0x9C20		# ... and its display list: $70 $70 $70 $42 lo hi ...
PAGE = 0xB400		# the reader's page (READER_PAGE)
STEP_BYTE = 0x06FE	# the harness's count of the keys it has pressed
STICK_BYTE = 0x06FC	# joystick_rom: port 1's stick as STICK0 has it (0 = that way) ...
TRIG_BYTE = 0x06FD	# ... and TRIG0
ROWS, COLS, LINES = 23, 40, 60
KEY_RETURN, KEY_ESC, KEY_DOWN, KEY_UP, KEY_CTRL_DOWN, KEY_CTRL_UP, KEY_X, KEY_SPACE = 0x0C, 0x1C, 0x0F, 0x0E, 0x8F, 0x8E, 0x16, 0x21
KEY_STAR, KEY_PLUS, KEY_CTRL_STAR, KEY_CTRL_PLUS = 0x07, 0x06, 0x87, 0x86	# * and + (CTRL: cursor right and left): a page on, a page back
NAME = 'README.TXT'
LIST_ROW = 5	# the list's first row (DIR_START_ROW; 6 until menu-48k's 17 rows, 7 until the ten-disk menu's 16)


def codes(text, inverse=False):
    return run_altirra.screen_codes(text.ljust(COLS)[:COLS], inverse)


def make_text():
    """The model's file: LINES rows, and the status row for each top row."""
    rows = b''.join(codes('Line %03d of the test text %s' % (n + 1, '.' * (n % 9))) for n in range(LINES))
    stat = b''.join(codes(' %-17s L%-6d %3d%% Esc=Back' % (NAME, n + 1, min(100, (n + ROWS) * 100 // LINES)), True)
                    for n in range(LINES))
    return rows, stat


def page_at(text, top):
    rows, stat = text
    return rows[top * COLS:(top + ROWS) * COLS] + stat[top * COLS:(top + 1) * COLS]


def joystick_rom(rom, d):
    """A copy of the ROM whose menu reads STICK_BYTE for PORTA (sticks: "lda
    PORTA / eor #$FF" becomes "lda STICK_BYTE / eor #$0F") and TRIG_BYTE for
    TRIG0 in read_joystick (and nowhere else: the trigger test at the menu's
    start stays the real one)."""
    data = bytearray(open(rom, 'rb').read())
    lab = {}
    for line in open(os.path.splitext(rom)[0] + '.lab'):
        parts = line.split()
        if len(parts) == 3 and parts[0] == '00':
            lab[parts[2]] = int(parts[1], 16)
    a, b = lab['READ_JOYSTICK'] - 0xA000, lab['CHECK_OPTION'] - 0xA000
    body = bytes(data[a:b])
    trig, stick = bytes([0xAD, 0x10, 0xD0]), bytes([0xAD, 0x00, 0xD3, 0x49, 0xFF])	# lda Trig0, lda PORTA / eor #$FF
    assert body.count(trig) == 1 and body.count(stick) == 1, 'read_joystick, sticks: one lda Trig0, one lda PORTA'
    body = body.replace(trig, bytes([0xAD, TRIG_BYTE & 0xFF, TRIG_BYTE >> 8]))
    body = body.replace(stick, bytes([0xAD, STICK_BYTE & 0xFF, STICK_BYTE >> 8, 0x49, 0x0F]))
    data[a:b] = body
    out = os.path.join(d, 'joystick.rom')
    os.makedirs(d, exist_ok=True)
    open(out, 'wb').write(data)
    lab_out = os.path.join(d, 'joystick.lab')
    open(lab_out, 'w').write(open(os.path.splitext(rom)[0] + '.lab').read())
    return out


def broken_rom(rom, labels, d, how):
    """Controls: a copy of the ROM with the reader broken. 'up': cursor up
    sends 1, a line down; 'screen': leaving doesn't put the screen's address
    back in the display list."""
    data = bytearray(open(rom, 'rb').read())
    if how == 'up':
        at = labels['READER.UP'] - 0xA000
        assert data[at:at + 2] == bytes([0xA9, 0xFF]), 'reader.up: lda #$FF'
        data[at + 1] = 1
    else:
        at = labels['READER.LEAVE'] - 0xA000	# jsr wait_for_vsync / lda sm_ptr / ldx sm_ptr+1 / jsr set_screen
        assert data[at] == 0x20 and data[at + 3:at + 8] == bytes([0xA5, 0x58, 0xA6, 0x59, 0x20]), 'reader.leave'
        data[at + 7:at + 10] = bytes([0xEA] * 3)
    os.makedirs(d, exist_ok=True)
    out = os.path.join(d, 'broken.rom')
    open(out, 'wb').write(data)
    open(os.path.join(d, 'broken.lab'), 'w').write(open(os.path.splitext(rom)[0] + '.lab').read())
    return out


def run_case(rom, labels, osrom, ostype, d, atr, menu_names, kind, early_answer=False):
    """kind: 'keys' (open, the keys, leave, open again, leave), 'reset'
    (RESET while open), 'stick' (the stick and the trigger). early_answer:
    the model answers before the hand-over is over (a control). Returns
    (problems, run)."""
    os.makedirs(d, exist_ok=True)
    xl = ostype == 'xl'
    text = make_text()
    main, loop = labels['START.MAIN_LOOP'], labels['READER.LOOP']
    j = lambda n: os.path.join(d, n)
    cmds = ['bp -n $%04X "? @a+$C0000"' % labels.get('WFC_GO', labels['WAIT_FOR_CART'])]
    n = [0]

    def step(pc, what, cond=''):
        """at pc, with the count at n: what, and the count goes up"""
        cmds.append('bx -n "pc=$%04X and db($%04X)=%d%s" "%sf %04X L1 %02X"'
                    % (pc, STEP_BYTE, n[0], cond, what, STEP_BYTE, n[0] + 1))
        n[0] += 1

    key = lambda k: 'f 2fc L1 %02X; ' % k
    shot = lambda f: '.writemem %s %04X L3C0; .writemem %s %04X L20; ' % (j(f + '.scr'), SCREEN, j(f + '.dl'), DLIST)
    page = lambda f: '.writemem %s %04X L3C0; .writemem %s %04X L20; ' % (j(f + '.page'), PAGE, j(f + '.dl'), DLIST)
    pages = []		# (file, the top row it must show)
    want_moves, want_close, opens = [], [], 0
    top = 0
    use_rom = rom
    if kind == 'stick':
        use_rom = joystick_rom(rom, d)
        # (set when the menu starts: the OS has cleared RAM by then)
        cmds.append('bp -n $%04X "f %04X L1 0F; f %04X L1 01"' % (labels['START'], STICK_BYTE, TRIG_BYTE))
        stick = lambda v: 'f %04X L1 %02X; ' % (STICK_BYTE, v)
        trig = lambda v: 'f %04X L1 %02X; ' % (TRIG_BYTE, v)
        # the menu's list a while, then the trigger: the file opens
        step(main, shot('m0') + trig(0), ' and @frame>=300')
        opens += 1
        step(loop, page('p0') + trig(1))
        pages.append(('p0', 0))
        # the stick down, held for 30 frames: the first move at once, then
        # one every 8 frames (read_joystick's repeat); then let go
        step(loop, stick(0x0D) + 'r @t1 @frame; ')
        step(loop, stick(0x0F), ' and @frame>=@t1+30')
        step(loop, 'r @t1 @frame; ', '')
        step(loop, page('p1') + stick(0x0E) + 'r @t1 @frame; ', ' and @frame>=@t1+12')	# ... and up, for 4 frames
        step(loop, stick(0x0F), ' and @frame>=@t1+4')
        step(loop, 'r @t1 @frame; ')
        # right for 4 frames: a page on; left for 4: a page back
        step(loop, page('p2') + stick(0x07) + 'r @t1 @frame; ', ' and @frame>=@t1+12')
        step(loop, stick(0x0F), ' and @frame>=@t1+4')
        step(loop, 'r @t1 @frame; ')
        step(loop, page('p3') + stick(0x0B) + 'r @t1 @frame; ', ' and @frame>=@t1+12')
        step(loop, stick(0x0F), ' and @frame>=@t1+4')
        step(loop, 'r @t1 @frame; ')
        step(loop, page('p4') + trig(0), ' and @frame>=@t1+12')	# the trigger: leave
        want_close.append(0x0D)
        step(main, shot('m1') + trig(1))
        step(main, '')
    else:
        step(main, shot('m0') + key(KEY_RETURN), ' and @frame>=300')
        opens += 1
        seq = [(KEY_DOWN, 1), (KEY_CTRL_DOWN, 1), (KEY_DOWN, 1), (KEY_UP, -1), (KEY_X, 0), (KEY_SPACE, 0),
               (KEY_CTRL_UP, -1), (KEY_UP, -1), (KEY_UP, -1), (KEY_DOWN, 1),
               # a page on, twice (the second stops at the file's end), a page
               # back, twice (the second stops at its start), and on again
               (KEY_STAR, ROWS), (KEY_CTRL_STAR, ROWS), (KEY_PLUS, -ROWS), (KEY_CTRL_PLUS, -ROWS), (KEY_STAR, ROWS),
               (KEY_UP, -1)]
        if kind == 'reset':
            seq = seq[:3]
        f = 'p0'
        for i, (k, move) in enumerate(seq):
            step(loop, page(f) + key(k))
            pages.append((f, top))
            if move:
                want_moves.append(move & 0xFF)
                top = max(0, min(LINES - ROWS, top + move))
            f = 'p%d' % (i + 1)
        if kind == 'reset':
            # RESET with the file open: the OS's warm start, the menu again
            step(loop, page(f) + 'r @t2 1; .echo A8PC_RESETKEY; .warmreset; ')
            pages.append((f, top))
            want_close.append(0x04)		# the menu's RESET routine: ROOT_DIR
            step(main, shot('m1'), ' and @t2=1')
        else:
            step(loop, page(f) + key(KEY_ESC))
            pages.append((f, top))
            want_close.append(0x0D)
            # the menu again, as it was; RETURN: the file again, from its start
            step(main, shot('m1') + key(KEY_RETURN))
            opens += 1
            step(loop, page('q0') + key(KEY_DOWN))
            pages.append(('q0', 0))
            want_moves.append(1)
            step(loop, page('q1') + key(KEY_ESC))
            pages.append(('q1', 1))
            want_close.append(0x0D)
            step(main, shot('m2'))
    done_cond = 'pc=$%04X and db($%04X)=%d' % (main, STEP_BYTE, n[0])
    cmds = ['r @t1 0', 'r @t2 0'] + cmds
    with menu_names(NAME, NAME):
        r = run_altirra.run(use_rom, osrom, ostype, atr, mem='64K' if xl else '48K', frames=4000, timeout=200, keep=d,
                            hardware='800xl' if xl else '800', basic=xl, trace=False, menu=True, extra_cmds=cmds,
                            done_cond=done_cond, text=text, early_answer=early_answer)
    p = []
    if r['state'] != 'done':
        p.append('the run did not finish (%s): the harness got to step %s of %d'
                 % (r['state'], r['res'][STEP_BYTE - 0x600] if r['res'] else '?', n[0]))
    rd = lambda f: open(j(f), 'rb').read() if os.path.exists(j(f)) else None
    lms = lambda f: (rd(f)[4] | rd(f)[5] << 8) if rd(f) else None
    # in the menu: the screen is the OS's; while open: the page
    for f in ['m0', 'm1'] + (['m2'] if kind == 'keys' else []):
        if rd(f + '.dl') is None:
            p.append('%s: the menu was not reached' % f)
        elif rd(f + '.dl')[:4] != bytes([0x70, 0x70, 0x70, 0x42]) or lms(f + '.dl') != SCREEN:
            p.append('%s: in the menu the display list starts %s, want 70 70 70 42 and the screen at $%04X'
                     % (f, rd(f + '.dl')[:6].hex(' '), SCREEN))
    for f, t in pages:
        got = rd(f + '.page')
        if got is None:
            p.append('%s: the reader\'s loop was not reached' % f)
            continue
        if lms(f + '.dl') != PAGE:
            p.append('%s: with the file open the display list has the screen at $%04X, want $%04X' % (f, lms(f + '.dl') or 0, PAGE))
        if got != page_at(text, t):
            first = bytes(got[:COLS])
            tops = [k for k in range(LINES - ROWS + 1) if got == page_at(text, k)]
            p.append('%s: the page at $%04X shows %s, want the file from row %d'
                     % (f, PAGE, 'the file from row %d' % tops[0] if tops else 'row 0 = ' + first.hex(' '), t))
    # the moves, the opens and what ended them, as the cartridge got them
    if r['rd_moves'] != want_moves:
        p.append('moves written to $D5E0: %s, want %s' % (r['rd_moves'], want_moves))
    if kind == 'stick':
        # held 30 frames at a move every 8: 4 or 5 down; 4 frames: one up
        downs = [m for m in r['rd_moves'] if m == 1]
        ups = [m for m in r['rd_moves'] if m == 0xFF]
        p.pop() if p and p[-1].startswith('moves written') else None
        if not (4 <= len(downs) <= 5) or len(ups) != 1 or r['rd_moves'] != downs + ups + [ROWS, 256 - ROWS]:
            p.append('moves from the stick: %s, want 4 or 5 down (held 30 frames), one up, a page on (right), a page back (left)'
                     % r['rd_moves'])
        if rd('p3.page') is not None and rd('p3.page') != page_at(text, len(downs) - 1 + ROWS):
            p.append('p3: the page after the stick was right doesn\'t show row %d on top' % (len(downs) - 1 + ROWS))
        if rd('p4.page') is not None and rd('p4.page') != page_at(text, len(downs) - 1):
            p.append('p4: the page after the stick was left doesn\'t show row %d on top' % (len(downs) - 1))
        if rd('p1.page') is not None and rd('p1.page') != page_at(text, len(downs)):
            p.append('p1: the page after the stick was down doesn\'t show row %d on top' % len(downs))
        if rd('p2.page') is not None and rd('p2.page') != page_at(text, len(downs) - 1):
            p.append('p2: the page after the stick was up doesn\'t show row %d on top' % (len(downs) - 1))
    if len(r['rd_open']) != opens:
        p.append('the file was opened %d times, want %d' % (len(r['rd_open']), opens))
    if r['rd_close'] != want_close:
        p.append('the reader was ended by commands %s, want %s' % (r['rd_close'], want_close))
    if r['rd_stray']:
        p.append('%d writes to $D5E0 with no file open' % len(r['rd_stray']))
    # the menu after the reader: its screen as before it, to the byte
    m0, m1 = rd('m0.scr'), rd('m1.scr')
    if m0 is not None:
        p += ['m0: ' + x for x in run_altirra.fixed_rows(m0, False, True, False)]
        if codes(NAME)[:len(NAME)] not in m0[LIST_ROW * COLS:(LIST_ROW + 1) * COLS]:
            p.append('m0: the list\'s first row doesn\'t show %s' % NAME)
    if kind != 'reset' and m0 is not None and m1 is not None and m0 != m1:
        rows = [y for y in range(24) if m0[y * COLS:(y + 1) * COLS] != m1[y * COLS:(y + 1) * COLS]]
        p.append('the menu\'s screen after the reader differs from before it in rows %s' % rows)
    if kind == 'keys' and rd('m2.scr') is not None and rd('m2.scr') != m0:
        p.append('the menu\'s screen after the second time differs from the first')
    if kind == 'reset':
        if 'A8PC_RESETKEY' not in r['log']:
            p.append('RESET was not pressed')
        if m1 is not None:
            p += ['after RESET: ' + x for x in run_altirra.fixed_rows(m1, False, True, False)]
            if codes(NAME)[:len(NAME)] not in m1[LIST_ROW * COLS:(LIST_ROW + 1) * COLS]:
                p.append('after RESET: the list\'s first row doesn\'t show %s' % NAME)
    return p, r


# (name, kind, control or None): the controls must fail
CASES = [
    ('open, keys, leave, again', 'keys', None),
    ('RESET while open', 'reset', None),
    ('the stick and the trigger', 'stick', None),
    ('control: cursor up sends a line down', 'keys', 'up'),
    ('control: the screen address not put back on leaving', 'keys', 'screen'),
    ('control: the cart answers before the hand-over is over', 'keys', 'early'),
]


def run_cases(rom, labels, oses, out, atr, menu_names, pick):
    """Runs the cases on OS rev. B (an 800) and the XL OS (an 800XL), where
    the OS ROMs are there; prints a line each; returns the failures."""
    fails = 0
    if 'READER.LOOP' not in labels:
        print('text reader: the ROM has no reader (no READER.LOOP label): FAIL')
        return 1
    for osname in ('OS-B NTSC', 'XL OS'):
        for what, kind, control in CASES:
            name = 'text reader %s: %s' % ('800XL' if osname == 'XL OS' else '800 ' + osname.split()[0], what)
            if osname not in oses or (control and osname != 'OS-B NTSC') or not pick(name):
                continue
            path, ostype = oses[osname]
            d = os.path.join(out, re.sub(r'[^A-Za-z0-9._()-]', '_', name))
            use = broken_rom(rom, labels, d, control) if control in ('up', 'screen') else rom
            p, r = run_case(use, labels, path, ostype, d, atr, menu_names, kind, early_answer=control == 'early')
            if control:
                p = [] if p else ['this control must fail, and it passed']
                if not p and r['state'] != 'done':
                    print('    as it must: ' + r['state'][:120])
            cmds = [int(line.rsplit('($', 1)[1][:-1], 16) & 0xFF for line in r['log'].splitlines()
                    if line.startswith('@a+$C0000 = ') and '($' in line]
            print('%-52s %s  (opened %d times; moves %s; ended by %s; menu commands %s)' % (
                name, 'PASS' if not p else 'FAIL', len(r['rd_open']), ' '.join('%d' % (m - 256 if m > 127 else m) for m in r['rd_moves']) or 'none',
                ' '.join('$%02X' % c for c in r['rd_close']) or 'nothing', ' '.join('$%02X' % c for c in cmds[-8:])))
            for x in p:
                print('    ' + x)
            if r.get('dialogs'):
                print('    Altirra windows: ' + r['dialogs'].strip().replace('\n', ' | '))
            fails += bool(p)
    return fails
