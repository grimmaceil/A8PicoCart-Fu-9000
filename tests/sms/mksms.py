#!/usr/bin/env python3
"""Made-up Master System games (own code, own letters): each one's picture names what it tests and says, line by line, the value a Master System
gives (WANT, from the documents: the design's section 10) and the value the core gave (GOT). run_sms.sh keeps their hashes; looked at by eye first.
  mksms.py DIR    DIR/NAME.sms, prints the names:
    plain         32K: the BIOS's stack and its mark at $C000, the RAM's mirror, the video RAM's read buffer, tiles turned round, the Y scroll's wrap
                  at 224, a count of frames; no interrupt between EI and DI, and the status polled with interrupts on, which now and then has the
                  frame's flag before the interrupt does
    sega          128K: every bank in every slot, its 32 sectors in their order; the first 1K stays; numbers past the size; $DFFF
    ram           the cartridge's RAM by $FFFC, over a ROM whose bank still changes
    code          128K, Codemasters' mapper and header: $0000, $4000, $8000, the first 1K moves, $FFFF is RAM
    pak4          1 MB without a header, the 4PAK's mapper: $3FFE moves the third slot too
    k48           48K: the banks past its end are the first again
    split         line interrupts: where they come, and two that scroll a third of the picture each, from the next line on
    locks         R0's bits: columns 24-31 keep still, rows 0-1 too, column 0 is blank, sprites 8 to the left, one half out; sprites of 8 x 16, below twice the size
    tall          224 lines: the name table's place, its wrap at 256, the frame interrupt's line, V's jump, a sprite after one at $D0
    drop          224 lines and 192 in turn, 16 frames each: the smaller picture must leave nothing of the larger above and below it
    colours       all 64, half of them put in by a line interrupt
    sprites       8 and 9 on a line, two side by side, two that touch, two that do in the blank column 0, in frames drawn and not; which one is in
                  front, and behind what
    keys          every button of two pads (run_sms.sh presses them), PAUSE and its line, RESET, the region's levels, no FM
    hihat         the noise at its fastest: clocked by a third tone of period 1, itself silent
    tone          the PSG: three tones, both noises, all at once, a period of 1 and with it the 16 volumes
    worst         for the speed gate, the dearest picture: every tile before the sprites, eight of them on every line at twice the size; under it a
                  loop that copies. (Over the gate, and in no game: with 224 lines 15.04 ms, no field late; with nothing but DAA, the dearest
                  opcode for its clocks, 15.6, none late; with both 16.6 and 9 fields of 240 late)"""
import random
import re
import struct
import sys

# ---------------------------------------------------------------- the assembler: opcodes by their text; n a byte, nn a word, e a jump
R, OPS = 'b c d e h l (hl) a'.split(), {}
for i, r in enumerate(R):
    OPS.update({f'ld {r},{s}': [0x40 + i * 8 + j] for j, s in enumerate(R)})
    OPS.update({f'ld {r},n': [6 + i * 8], f'inc {r}': [4 + i * 8], f'dec {r}': [5 + i * 8]})
    for j, o in enumerate(('add a,', 'adc a,', 'sub ', 'sbc a,', 'and ', 'xor ', 'or ', 'cp ')):
        OPS[o + r], OPS[o + 'n'] = [0x80 + j * 8 + i], [0xC6 + j * 8]
for i, r in enumerate(('bc', 'de', 'hl', 'sp')):
    OPS.update({f'ld {r},nn': [1 + i * 16], f'inc {r}': [3 + i * 16], f'dec {r}': [11 + i * 16], f'add hl,{r}': [9 + i * 16]})
for i, r in enumerate(('bc', 'de', 'hl', 'af')):
    OPS.update({f'pop {r}': [0xC1 + i * 16], f'push {r}': [0xC5 + i * 16]})
for i, c in enumerate(('nz', 'z', 'nc', 'c')):
    OPS[f'jr {c},e'] = [0x20 + i * 8]
OPS.update({'nop': [0], 'rlca': [7], 'rrca': [15], 'djnz e': [16], 'jr e': [24], 'halt': [0x76], 'jp nn': [0xC3], 'ret': [0xC9], 'call nn': [0xCD],
            'out (n),a': [0xD3], 'in a,(n)': [0xDB], 'jp (hl)': [0xE9], 'di': [0xF3], 'ei': [0xFB], 'ld (de),a': [0x12], 'ld (nn),hl': [0x22],
            'ld hl,(nn)': [0x2A], 'ld (nn),a': [0x32], 'ld a,(nn)': [0x3A], 'neg': [0xED, 0x44], 'retn': [0xED, 0x45], 'im 1': [0xED, 0x56],
            'ld (nn),sp': [0xED, 0x73], 'ldir': [0xED, 0xB0], 'otir': [0xED, 0xB3]})


def assemble(rom, text, names, table):
    """text into rom from 0 on, "label: op : op ; comment"; org A; say X,Y,TEXT: a call of print, the text's place in the name table, the text"""
    at, fix = 0, []
    for s in (s.strip() for line in text.splitlines() for s in re.split(r':(?=\s|$)', line.split(';')[0])):
        if re.fullmatch(r'\w+', s) and s not in OPS:
            names[s] = at
            continue
        if m := re.fullmatch(r'say (\d+),(\d+),(.*)', s):
            d = struct.pack('<BHH', 0xCD, 0, 0x4000 | table + int(m[2]) * 64 + int(m[1]) * 2) + m[3].encode() + b'\0'
            rom[at:at + len(d)] = d
            fix.append((at + 1, 'nn', 'print'))
            at += len(d)
            continue
        if s.startswith('org '):
            at = int(s[4:])
            continue
        m = re.fullmatch(r'(.*?[ (,])([\w$+]+)((?:\)(?:,\w+)?)?)', s)
        for op, kind in [(s, '')] + ([(m[1] + k + m[3], k) for k in ('n', 'nn', 'e')] if m else []):
            if op in OPS:
                break
        else:
            if s:
                sys.exit(f'mksms.py: what is "{s}"?')
            continue
        rom[at:at + len(OPS[op])] = OPS[op]
        at += len(OPS[op])
        if kind:
            fix.append((at, kind, m[2]))
        at += len(kind.replace('e', 'n'))
    assert at <= 0x2000, at
    for a, kind, x in fix:
        v = eval(x.replace('$', '0x'), {}, names)
        if kind == 'nn':
            rom[a:a + 2] = struct.pack('<H', v)
        else:
            v -= a + 1 if kind == 'e' else 0
            assert -128 <= v < 256, x
            rom[a] = v & 255


# ---------------------------------------------------------------- what every game has. $C100 the frames counted, $C101 the last one's status, $C102
# the one's before, $C103 PAUSEs, $C104 V at the frame's interrupt, $C105 at a PAUSE, $C110 SP at the start, $C112 what $C000 had
START = '''
        di : ld ($C110),sp : ld a,($C000) : ld ($C112),a : ld sp,$DFF0 : im 1 : jp main
        org 56 : jp irq
        org 102 : push af : ld a,($C103) : inc a : ld ($C103),a : in a,($7E) : ld ($C105),a : pop af : retn
        org 128
main:   ld hl,regs : ld bc,$16BF : otir                         ; R0-R10, the display off
        ld hl,$4000 : call addr : ld hl,tiles : ld bc,3072      ; 96 tiles, the rest of the video RAM 0
ma1:    ld a,(hl) : out ($BE),a : inc hl : dec bc : ld a,b : or c : jr nz,ma1
        ld bc,13312
ma2:    xor a : out ($BE),a : dec bc : ld a,b : or c : jr nz,ma2
        ld hl,$7F00 : call addr : ld a,$D0 : out ($BE),a        ; no sprite
        ld hl,$C000 : call addr : ld hl,pal : ld bc,$20BE : otir
        ld hl,probe : ld de,$C800 : ld bc,64 : ldir
        jp game
addr:   ld a,l : out ($BF),a : ld a,h : out ($BF),a : ret       ; HL to the VDP: an address, or $80 + a register and its value
print:  pop hl : ld a,(hl) : out ($BF),a : inc hl : ld a,(hl) : out ($BF),a
pr1:    inc hl : ld a,(hl) : or a : jr z,pr2 : call put : jr pr1
pr2:    inc hl : jp (hl)
hex:    push af : ld a,32 : call put : pop af                   ; a space and A
        push af : rrca : rrca : rrca : rrca : call dig : pop af
dig:    and 15 : cp 10 : jr c,di1 : add a,7
di1:    add a,48
put:    out ($BE),a : xor a : out ($BE),a : ret
show:   ld hl,$81E0                                             ; the display and the frame's interrupt on
shw:    in a,($BF) : call addr : ei : ret
wait:   push bc : ld a,($C100) : ld b,a                         ; the next frame's interrupt
wa1:    halt : ld a,($C100) : cp b : jr z,wa1 : pop bc : ret
; in RAM, as slot 0 may change: bank B into the register at DE; A: what HL sees there, a byte of C sectors, each turned by its place; 0 into the register
probe:  push de : ld a,b : ld (de),a : ld b,c : ld de,512 : xor a
pb1:    rlca : add a,(hl) : add hl,de : djnz pb1
        pop de : ld b,a : xor a : ld (de),a : ld a,b : ret
'''
IRQ = '''
irq:    push af : ld a,($C101) : ld ($C102),a : in a,($BF) : ld ($C101),a : in a,($7E) : ld ($C104),a
        ld a,($C100) : inc a : ld ($C100),a : pop af : ei : ret
'''
# letters of 5 x 7, a row a digit of base 32
FONT = dict(zip('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-+=/', '''ehhvhhh uhhuhhu ehggghe uhhhhhu vgguggv vgguggg ehgnhhe hhhvhhh e44444e 72222ic
    hikokih ggggggv hrllhhh hpljhhh ehhhhhe uhhuggg ehhhlid uhhukih fgge11u v444444 hhhhhhe hhhhha4 hhhllla hha4ahh hha4444 v1248gv ehjlphe 4c4444e
    eh1248v v2421he 26aiv22 vgu11he 68guhhe v124888 ehhehhe ehhf12c 00000cc 0000c48 000v000 044v440 00v0v00 01248g0'''.split()))
glyph = lambda c: [int(r, 32) << 2 for r in FONT.get(c, '0000000')] + [0] if c != '[' else [0xC0] * 8     # ([: a bar as high as its row)
# tiles 0-15 all of one colour, 32-95 ASCII's in colour 15
TILES = b''.join(bytes(255 * (n >> p & 1) for p in range(4)) * 8 for n in range(16)) + bytes(512) + \
    b''.join(bytes(g for g in glyph(chr(c)) for _ in range(4)) for c in range(32, 96))
PAL = bytes.fromhex('001001200405151A292A2D1F3A3E2F3F') * 2              # from black to white, both halves
REGS = bytes(x for r, v in enumerate((6, 0x80, 255, 255, 255, 255, 0xFB, 0, 0, 0, 255)) for x in (v, 0x80 + r))


def cart(size, text, pal=PAL, table=0x3800):
    """a ROM: the program with its data at $2000, and in every bank a byte at $1D0 of each sector, so that probe sees the bank's number in its
    sectors 2-31 (bank 0's are what is there, but the last)"""
    random.seed(1)
    rom, names = bytearray(size), {'tiles': 0x2000, 'regs': 0x2C00, 'pal': 0x2C20, 'pal2': 0x2C40, 'steps': 0x2D00}
    assemble(rom, START + ('' if 'irq:' in text else IRQ) + 'game:' + text, names, table)
    rom[0x2000:0x2C00], rom[0x2C00:0x2C16], rom[0x2C20:0x2C20 + len(pal)] = TILES, REGS, pal
    for b in range(size >> 14):
        at, x = range((b << 14) + 0x1D0, (b + 1) << 14, 512), 0
        for a in at if b else ():
            rom[a] = random.randrange(256)
        for a in at[2:31]:
            x = (x << 1 | x >> 7) + rom[a] & 255
        rom[at[31]] = b - (x << 1 | x >> 7) & 255
    return rom


def save(name, rom, header=True):
    if header:
        size = {32: 12, 48: 12, 128: 15}[len(rom) >> 10]        # (48K has no code of its own)
        total = sum(rom[:0x7FF0]) + (sum(rom[0x8000:]) if size == 15 else 0)
        rom[0x7FF0:0x8000] = b'TMR SEGA\0\0' + struct.pack('<H', total & 0xFFFF) + bytes((0, 0, 0, 0x40 | size))
    open(f'{sys.argv[1]}/{name}.sms', 'wb').write(rom)
    print(name)


def want(y, name, value, code):
    """a line of the picture: code leaves its value in A"""
    return f'\n{code} : push af\nsay 2,{y},{name:<14} WANT {value:02X} GOT\npop af : call hex\n'


def probe(bank, register, first, sectors=30):
    return f'ld bc,{bank * 256 + sectors} : ld hl,{first} : ld de,{register} : call $C800'


def banks(title, registers, start, tests, number=range(8), seen=range(8)):
    """the mappers' picture: the slots at the start, then the banks number in each slot by its register, seen the banks that should show"""
    slot = 0x5D0, 0x45D0, 0x85D0
    t = f'\nsay 2,1,{title}\n' + ''.join(want(2 + s, f'SLOT {s} AT START', start[s], probe(0, 0xD000, slot[s])) for s in (1, 2))
    t += '\nsay 2,6,WANT  ' + ' '.join(f'{b:02X}' for b in seen) + '\n'
    for s in range(3):
        t += f'say 2,{7 + s},SLOT{s}\n' + ''.join(probe(b, registers[s], slot[s]) + ' : call hex\n' for b in number)
    return t + ''.join(want(11 + i, *x) for i, x in enumerate(tests)) + '\ncall show\nstop: jr stop\n'


def sprites(*s):
    """the sprite table: (line, x, tile) each"""
    out = lambda b: ''.join(f'ld a,{v} : out ($BE),a\n' for v in b)
    return '\nld hl,$7F00 : call addr\n' + out([y - 1 & 255 for y, _, _ in s] + [0xD0]) + 'ld hl,$7F80 : call addr\n' + out([v for _, x, t in s for v in (x, t)])


def games():
    save('plain', cart(32768, '\nsay 2,1,PLAIN 32K\n' + want(3, 'SP LOW', 0xF0, 'ld a,($C110)') + want(4, 'SP HIGH', 0xDF, 'ld a,($C111)') +
         want(5, 'C000 AT START', 0xAB, 'ld a,($C112)') + want(6, 'C123 AT E123', 0x5A, 'ld a,$5A : ld ($C123),a : ld a,($E123)') +
         want(7, 'VRAM, 5TH READ', 255, 'ld hl,$0020 : call addr' + ' : in a,($BE)' * 5) + '\nsay 2,11,TURNED ROUND\nld a,32 : call put' +
         ''.join(f' : ld a,70 : out ($BE),a : ld a,{v} : out ($BE),a' for v in (0, 2, 4, 6)) + '''
        say 2,27,ROW 27 IS ABOVE ROW 0
        ld hl,$89D8 : call addr : call show                     ; the Y scroll 216: from row 27 on
''' + want(13, 'TAKEN AT EI,DI', 0, 'call wait : ld a,($C100) : ld b,a : di : pl2: in a,($7E) : cp $C0 : jr nz,pl2 : pl4: inc a : jr nz,pl4 : ei : di : ld a,($C100) : sub b : ei') +
         want(14, 'POLLED FOR', 0x80, 'pl3: in a,($BF) : and $80 : jr z,pl3') + '''
loop:   call wait
''' + want(8, 'V BEFORE D5', 0xDA, 'ld a,0 : pl1: ld b,a : in a,($7E) : cp b : jr nc,pl1 : ld a,b') + '''
        say 2,9,FRAME
        ld a,($C100) : call hex : jr loop
'''))

    # the first 1K's two sectors of bank 5 where the whole slot moves
    random.seed(1)
    marks = [random.randrange(256) for _ in range(5 * 32)][4 * 32:]
    moved = (marks[0] << 1 | marks[0] >> 7) + marks[1] & 255
    save('sega', cart(131072, banks('SEGA MAPPER 128K', (0xFFFD, 0xFFFE, 0xFFFF), (0, 1, 2), (
        ('BANK 0B', 3, probe(0x0B, 0xFFFF, 0x85D0)), ('DFFF AFTER 06', 6, 'ld a,6 : ld ($FFFF),a : ld a,($DFFF)'))).replace('call show', '''
        say 2,13,THE FIRST 1K STAYS
        ''' + probe(0, 0xFFFD, 0x1D0, 2) + ' : call hex : ' + probe(5, 0xFFFD, 0x1D0, 2) + ' : call hex : call show')))

    rom = cart(32768, '\nsay 2,1,CARTRIDGE RAM\n' + ''.join(want(3 + i, *x) for i, x in enumerate((
        ('ROM AT 8000', 0xF3, 'ld a,($8000)'),
        ('WRITTEN', 0xF3, 'ld a,$5A : ld ($8000),a : ld a,($8000)'),
        ('RAM ON, 8000', 0x5A, 'ld a,8 : ld ($FFFC),a : ld a,$5A : ld ($8000),a : ld a,$A5 : ld ($BFFF),a : ld a,($8000)'),
        ('RAM ON, BFFF', 0xA5, 'ld a,($BFFF)'),
        ('BANK 1 IN FFFF', 0x5A, 'ld a,1 : ld ($FFFF),a : ld a,($8000)'),
        ('ROM, BANK 1', 0x11, 'xor a : ld ($FFFC),a : ld ($8000),a : ld a,($8000)'),
        ('RAM ON AGAIN', 0x5A, 'ld a,8 : ld ($FFFC),a : ld a,($8000)')))) + '\ncall show\nstop: jr stop\n')
    rom[0x4000] = 0x11
    save('ram', rom)

    rom = cart(131072, banks('CODEMASTERS MAPPER 128K', (0, 0x4000, 0x8000), (0, 1, 0), (
        ('FFFF IS RAM', 0, probe(5, 0xFFFF, 0x85D0)), ('BANK 0B', 3, probe(0x0B, 0x8000, 0x85D0)), ('FIRST 1K MOVES', moved, probe(5, 0, 0x1D0, 2)))))
    x = sum(struct.unpack('<8192H', rom[:0x4000])) & 0xFFFF
    rom[0x7FE0:0x7FEA] = b'\x08\x24\x12\x26\0\0' + struct.pack('<HH', x, 65536 - x)     # its header: banks, a date, the sum and what makes it 65,536
    save('code', rom)

    save('pak4', cart(1 << 20, banks('4PAK MAPPER 1 MB', (0x3FFE, 0x7FFF, 0xBFFF), (0, 1, 2), (
        ('FFFF IS RAM', 0, probe(5, 0xFFFF, 0x85D0)), ('FIRST 1K MOVES', moved, probe(5, 0x3FFE, 0x1D0, 2)),
        ('BFFF 3 3FFE 10', 0x13, 'ld a,3 : ld ($BFFF),a : ' + probe(0x10, 0x3FFE, 0x85D0)), ('THEN 3FFE 20', 0x23, probe(0x20, 0x3FFE, 0x85D0)),
        ('THEN 3FFE 00', 3, probe(0, 0x3FFE, 0x85D0))), range(0, 72, 9), range(0, 72, 9))), False)

    save('k48', cart(49152, banks('48K', (0xFFFD, 0xFFFE, 0xFFFF), (0, 1, 2), (), range(8), (0, 1, 2, 0) * 2)))

    bars = lambda y, s: f'say 0,{y},{("[" + s).ljust(8) * 4}\n'
    save('split', cart(32768, '\nsay 2,1,LINE INTERRUPTS\n' + bars(7, '') + ''.join(bars(y, ('RIGHT', 'LEFT')[y // 16]) for y in range(8, 24)) + '''
        ld hl,$8AC0 : call addr : ld hl,$8016 : call addr : call show   ; one, in line 192: before the frame's in 193
        call wait : call wait
''' + want(3, 'LINE, R10 C0', 0xC0, 'ld a,($C120)') + want(4, 'FRAME', 0xC1, 'ld a,($C121)') + '''
        ld hl,$8A0F : call addr : call wait : call wait : call wait
''' + want(5, 'R10 0F, COUNT', 12, 'ld a,($C123)') + '''
        ld hl,$8A3F : call addr                                 ; lines 63, 127, 191: the scroll from 64 and from 128 on
stop:   jr stop
irq:    push af : in a,($BF) : rlca : jr nc,line
        in a,($7E) : ld ($C121),a
        ld a,($C122) : ld ($C123),a
        xor a : ld ($C122),a : out ($BF),a : ld a,$88 : out ($BF),a : xor a : out ($BF),a : ld a,$89 : out ($BF),a
        ld a,($C100) : inc a : ld ($C100),a : pop af : ei : ret
line:   in a,($7E) : ld ($C120),a
        ld a,($C122) : inc a : ld ($C122),a : dec a : ld a,($C100) : jr z,li1 : neg
li1:    out ($BF),a : ld a,$88 : out ($BF),a
        ld a,4 : out ($BF),a : ld a,$89 : out ($BF),a           ; the Y scroll waits for the next frame, and is 0 again by then: nothing jumps
        pop af : ei : ret
'''))

    save('locks', cart(32768, '''
        ld hl,$7800 : call addr : ld d,65 : ld e,28             ; row r: a bar and letter A + r every 8 columns
lo1:    ld b,32
lo2:    ld a,b : and 7 : ld c,91 : jr z,lo3 : ld c,d : cp 2 : jr z,lo3 : ld c,32
lo3:    ld a,c : call put : djnz lo2 : inc d : dec e : jr nz,lo1
        say 2,3,R0 BITS 7,6,5,3
        ld hl,$80FE : call addr : ld hl,$8810 : call addr : ld hl,$8914 : call addr : ld hl,$8A5F : call addr   ; X 16, Y 20, line 95
''' + sprites((40, 100, 67), (120, 100, 67), (40, 4, 67)) + '''
        ld hl,$81E2 : call shw
stop:   jr stop
irq:    push af : in a,($BF) : rlca : ld a,$E3 : jr nc,ir1 : dec a                      ; R1: sprites twice the size from line 96 on
ir1:    out ($BF),a : ld a,$81 : out ($BF),a : pop af : ei : ret
'''))

    save('tall', cart(32768, ''.join(f'\nsay 2,{y},{y:02X}' for y in range(27)) + '''
        say 6,31,ROW 1F IS THE TOP
        say 6,1,224 LINES
        say 6,26,ROW 1A IS THE LAST
        say 6,12,A SPRITE AFTER D0
        ld hl,$7F00 : call addr : ld a,$D0 : out ($BE),a : ld a,103 : out ($BE),a
        ld hl,$7F82 : call addr : ld a,200 : out ($BE),a : ld a,50 : out ($BE),a
        ld hl,$89F8 : call addr : ld hl,$81F0 : call shw : call wait : call wait
        say 6,3,FRAME WANT E1 GOT
        ld a,($C104) : call hex
        say 6,4,V BEFORE E5 WANT EA GOT
        call wait : ld a,0
ta1:    ld b,a : in a,($7E) : cp b : jr nc,ta1 : ld a,b : call hex
stop:   jr stop
''', table=0x3700))

    save('drop', cart(32768, ''.join(f'\nsay 0,{y},{("[" * 8 + f"{y:02X}  ") * 2}[[[[[[[[' for y in range(32)) + '''
        say 3,14, 224 LINES, THEN 192 
        call show                                               ; (a name table of 224 lines is 4 rows above one of 192)
loop:   call wait : ld a,($C100) : and 16 : ld hl,$81F0 : jr z,dr1 : ld l,$E0
dr1:    call addr : jr loop
''', table=0x3700))

    save('colours', cart(32768, '''
        say 2,1,64 COLOURS
        say 2,3,00 TO 0F
        say 2,7,10 TO 1F
        say 2,13,20 TO 2F
        say 2,17,30 TO 3F
        ld d,0 : ld hl,$7900 : call block : ld hl,$7B80 : call block
        ld d,8 : ld hl,$7A00 : call block : ld hl,$7C80 : call block
        ld hl,$8A5F : call addr : ld hl,$8016 : call addr : call show
stop:   jr stop
block:  ld e,3                                                  ; 16 colours of two tiles, three rows
bl1:    call addr : ld b,32
bl2:    ld a,32 : sub b : rrca : and 15 : out ($BE),a : ld a,d : out ($BE),a : djnz bl2
        ld bc,64 : add hl,bc : dec e : jr nz,bl1 : ret
irq:    push af : push bc : push hl : ld hl,pal2 : in a,($BF) : rlca : jr nc,ir1       ; line 95's: the other 32, in lines 96 to 99
        ld hl,pal
ir1:    xor a : out ($BF),a : ld a,$C0 : out ($BF),a : ld bc,$20BE : otir : pop hl : pop bc : pop af : ei : ret
''', bytes(range(64))))

    line = lambda y, n: [(y, 16 + 24 * i, 49 + i) for i in range(n)]
    save('sprites', cart(32768, '\nsay 2,1,SPRITES, STATUS OF TWO FRAMES\ncall show\n' + ''.join(f'ld hl,{r0} : call addr : call wait' + sprites(*s) +
         'call wait : call wait\n' + want(3 + i, name, v, 'call both') for i, (name, v, s, r0) in enumerate((
             ('8 ON A LINE', 0, line(80, 8), 0x8006), ('9 ON A LINE', 0x44, line(80, 9), 0x8006),
             ('SIDE BY SIDE', 0, ((80, 100, 15), (80, 108, 15)), 0x8006), ('TOUCH BY ONE', 0x22, ((80, 100, 15), (80, 107, 15)), 0x8006),
             ('IN BLANK COL 0', 0, ((80, 0, 15), (80, 0, 15)), 0x8026)))) + '''
        ld hl,$8006 : call addr
        say 2,8,EIGHT
        say 2,11,NINE, THE LAST IS LOST
        say 2,14,THE FIRST IN FRONT
        say 2,17,BEHIND LETTERS, BEFORE THEM
        say 14,19,AAAA
        ld hl,$7CC8 : call addr : ld b,4                        ; four that sprites go behind
spr1:   ld a,65 : out ($BE),a : ld a,$10 : out ($BE),a : djnz spr1
''' + sprites(*line(72, 8), *line(96, 9), (120, 40, 4), (120, 44, 9), (152, 40, 6), (152, 120, 6)) + '''
stop:   jr stop
both:   ld a,($C101) : and $60 : rrca : rrca : rrca : rrca : ld b,a : ld a,($C102) : and $60 : or b : ret      ; the frame's before, the last's
'''))

    save('keys', cart(32768, '\nsay 2,1,PADS, PAUSE, RESET\n' + want(10, 'DD AFTER 3F F5', 0xC0, 'ld a,$F5 : out ($3F),a : in a,($DD) : and $C0') +
         want(11, 'DD AFTER 3F 55', 0, 'ld a,$55 : out ($3F),a : in a,($DD) : and $C0') + '''
        ld a,$FF : out ($3F),a : ld h,a : ld l,a : ld ($C130),hl : call show
loop:   call wait
''' + want(3, 'PAUSES', 2, 'ld a,($C103)') + want(8, 'V AT A PAUSE', 0xFF, 'ld a,($C105)') + want(4, 'DC, ALL SEEN', 0, 'in a,($DC) : ld hl,$C130 : and (hl) : ld (hl),a') +
         want(5, 'DD, ALL SEEN', 0xE0, 'in a,($DD) : ld hl,$C131 : and (hl) : ld (hl),a') +
         want(12, 'NO FM, 3E 04', 0xFF, 'ld a,4 : out ($3E),a : ld a,1 : out ($F2),a : in a,($F2) : ld b,a : xor a : out ($3E),a : ld a,b') + '''
        say 2,6,DC AND DD NOW
        in a,($DC) : call hex : in a,($DD) : call hex : jp loop
'''))

    steps = (('TONE 0, 440 HZ', '8E0F90'), ('TONE 1, 880 HZ', '9FAF07B0'), ('TONE 2, 220 HZ', 'BFCC1FD0'), ('WHITE NOISE', 'DFE5F0'),
             ('NOISE BY TONE 2', 'E3F0'), ('ALL FOUR, 8 DB DOWN', 'E594B4D4F4'), ('TONE 0, PERIOD 1', '8100BFDFFF90'))
    rom = cart(32768, '\nsay 2,1,THE PSG, 16 FRAMES EACH\n' + ''.join(f'say 4,{3 + i},{s}\n' for i, (s, _) in enumerate(steps)) + '''
        say 4,11,ITS 16 VOLUMES
        ld hl,steps : ld ($C140),hl : ld hl,$7884 : ld ($C142),hl : call show
loop:   call wait : ld a,($C100) : and 15 : jr nz,loop
        ld hl,($C140) : ld a,(hl) : or a : jr z,vols
        ld b,a : inc hl : ld c,$7F : otir : ld ($C140),hl       ; the step's writes
        ld hl,($C142) : ld de,64 : add hl,de : ld ($C142),hl : call addr : ld a,45 : call put : jr loop
vols:   ld b,16
vo1:    ld a,b : add a,$8F : out ($7F),a : ld c,0
vo2:    dec c : jr nz,vo2 : djnz vo1                            ; 4,096 clocks each
stop:   jr stop
''')
    data = b''.join(bytes((len(s) // 2,)) + bytes.fromhex(s) for _, s in steps)
    rom[0x2D00:0x2D00 + len(data)] = data
    save('tone', rom)

    save('hihat', cart(32768, '''
        say 2,1,THE NOISE BY TONE 2 AT PERIOD 1
        ld a,$C1 : out ($7F),a : xor a : out ($7F),a : ld a,$E7 : out ($7F),a : ld a,$F0 : out ($7F),a : call show
stop:   jr stop
'''))

    save('worst', cart(32768, '''
        ld hl,$7800 : call addr : ld de,896
wo1:    ld a,e : and 7 : add a,65 : out ($BE),a : ld a,$10 : out ($BE),a : dec de : ld a,d : or e : jr nz,wo1
''' + sprites(*((y, 16 + 24 * i, 14) for y in range(0, 192, 32) for i in range(8))) + '''
        ld hl,$8813 : call addr : ld hl,$81E3 : call shw : ld hl,$2000 : ld de,$C800
stop:   ''' + 'ld a,(hl) : inc l : ld (de),a : inc e : ' * 25 + 'jp stop\n'))

    # the cartridge's RAM filled from its first byte + 1 on, as mkgb.py's save.gb (video_sim.mjs's saved=)
    save('save', cart(32768, '''
        say 2,1,THE CARTRIDGE RAM
        call show : ld a,8 : ld ($FFFC),a : ld a,($8000) : inc a : ld e,a : ld hl,$8000
page:   ld a,e : ld b,0
byte:   ld (hl),a : inc hl : inc a : djnz byte
        inc e : ld a,h : cp $C0 : jr nz,page
stop:   jr stop
'''))


if __name__ == '__main__':
    games()
