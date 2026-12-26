; A8PicoCart: the colour player, the 6502's side of a Game Boy, Atari 2600 or
; music session: nplayer.asm (the NES's) with vplayer.asm's line loop back in it.
; tools/mkrom.py assembles it three times, GB=1 for the Game Boy, GB=0 for the
; 2600: only four register addresses differ (REG2 to REG5, below); GB=1 with MUS=1
; for music: +0 is PRIOR (the line's GTIA mode), +1 COLBK (its colour), +2 to +5
; AUDC1-4, over 192 lines of ANTIC mode F, both views from one window.
;
; The picture is ANTIC mode E: 160 pixels, four colours a line, a pixel's
; code 0-3 COLBK, COLPF0, COLPF1, COLPF2. The cart serves an 8-byte record a
; scan line at $D500-$D507 and goes to the next when it sees the 6502's
; write to WSYNC. Its six register bytes and where the loop lands them
; (cycles of line k; in brackets a line where ANTIC also fetches an address):
;   record k    +0  108 of line k-1   COLPF0: COLUPF     dark grey
;               +1  112 of line k-1   COLPF1: COLUP0     light grey
;               +2    3               COLPF2: COLUP1     AUDC1
;   record k+1  +3   11 (13)          COLBK:  COLUBK     AUDC2
;               +4   19 (23)          AUDC1:  channel 0  AUDC3
;               +5   47 (55)          AUDC2:  channel 1  AUDC4
;                                     (the 2600)         (the Game Boy)
; (With WSYNC's release at cycle 104, not 105, all come 1 to 4 earlier.) The
; picture shows from cycle 24 to 104 (clocks 48-207), so a colour never
; changes inside it. +6 is the slot's tag (0 a top, 1 a bottom), +7 MARK
; while the session runs (0 in its last field's last record).
;
; THE LOOP IS FULL. Six loads and stores 48 cycles, WSYNC 4, the marker's
; test or the count 8: 60 of the 64 ANTIC leaves of a mode E line, 62 where
; it fetches an address. The WSYNC write comes at 100, 102 there; past 103 it
; would lose a line. One cycle is spare: no seventh write, and no stick a
; line as nplayer has: the inputs are read once a field.
; tests/test_cplayer.py runs these bytes and checks every write's cycle.
;
; What nplayer hasn't:
;  - loop 2, the lines after the split, has its own code: at 60 cycles
;    nothing is left for nplayer's test of which half a shared loop is in.
;    That makes a third page, but core 1 serves two (VID_IMG, the data's bit
;    0), so loop 2 and the blank lines' step travel in the window's part and
;    rinit copies them to $0500.
;  - X is a colour in the loops, so the inputs' index is loaded after them
;    (fe0), and step leaves REG0 and REG1 out: COLPF0 and COLPF1 show nothing
;    in a blank line, and X lives on through it.
;  - players over the border. ANTIC shows COLBK beside the 160 pixels, where a
;    TIA shows black: two black ones, quad width (32 clocks), at 16 and 208
;    cover clocks 16-47 and 208-239, the border as far as a TV shows it. Set
;    once: no cycles a line. They hide nothing on the Game Boy, whose COLBK is
;    black.
;  - PRIOR once and for all ($01: players in front, no GTIA mode); on the Game
;    Boy COLPF2, its white, too ($0E, rinit; on the 2600 the first step
;    writes over it).
;  - POTGO in line 0, not LN-1.
; The rest is nplayer's, with its reasons there: the loader, the sign-in page
; (WAIT: no field yet; 'A8PC' for the menu's reboot stub), a field in two of
; the cart's slots, the top (scan lines to 199, records 0-200) and the bottom
; (its own view, records 201-LN as 0 on), the tag that mends a lost VID_FIELD,
; the ten raw inputs, a blank line each, ESC decided by the Pico (the marker
; goes), the hand-back to the menu. The display list is core 0's, a new one
; with each picture (cv_dlist, cvideo.c). LN is 262 or 312, ANTIC's lines.
;
; The 6502 runs only from RAM and reads the cart as data, so the cart's button
; (a floating bus) can't jam it. After each write to the cart 3 bus cycles or
; more aren't the cart's: core 1's time for its work.
; Design: docs/superpowers/specs/2026-12-23-gb-2600-design.md, sections 2, 3

	opt h-f+

DMACTL	= $D400
DLISTL	= $D402
DLISTH	= $D403
WSYNC	= $D40A
VCOUNT	= $D40B
PALREG	= $D014		; GTIA (read): bits 1-3 are 0 on PAL, 1 on NTSC
NMIEN	= $D40E
HPOSP0	= $D000
SIZEP0	= $D008
GRAFP0	= $D00D
TRIG0	= $D010
TRIG1	= $D011		; (read; GRAFM when written)
GRAFM	= $D011
COLPM0	= $D012
COLPF0	= $D016
COLPF1	= $D017
COLPF2	= $D018
COLBK	= $D01A
PRIOR	= $D01B
GRACTL	= $D01D
CONSOL	= $D01F
PORTA	= $D300		; (read) the sticks: port 1 bits 0-3, port 2 4-7, 0 = pushed
AUDC1	= $D201
AUDC2	= $D203
AUDC3	= $D205
AUDC4	= $D207
AUDCTL	= $D208
KBCODE	= $D209		; (read) the last key's code (SKSTAT bit 2: one is down)
SKCTL	= $D20F		; (write)
SKSTAT	= $D20F		; (read)
POT0	= $D200		; (read) POT0, POT1 port 1's pins 9, 5; POT2, POT3 port 2's: 0-228 (HRM 5.9, 14.4)
POTGO	= $D20B		; (write) the pots' next scan: SKCTL 3's slow scan, a count a line, 228 lines
COLDSV	= $E477

; the six registers, a record's +0 to +5 (the header's table)
	.if MUS			; music: the line's GTIA mode and its colour, as vplayer
REG0	= PRIOR
REG1	= COLBK
	.else
REG0	= COLPF0
REG1	= COLPF1
	.endif
	.if GB
REG2	= AUDC1
REG3	= AUDC2
REG4	= AUDC3
REG5	= AUDC4
	.else
REG2	= COLPF2
REG3	= COLBK
REG4	= AUDC1
REG5	= AUDC2
	.endif

VID_LINE	= $D500		; the line's record
MARKER	= $D507
VID_QUIT	= $D5DF		; write: back to the menu (also ends the reset sled; to the menu itself: a command)
VID_IN	= $D5E0		; write: the ten inputs as read ($D5E0-$D5E9: vpad.h's RAW_*): PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE, POT0-3
VID_IMG	= $D5F0		; write: the image's page (the data) at $D5xx
VID_START	= $D5F2		; write: this field's record 0; A is the machine (MACH)
VID_FIELD	= $D5F4		; write: the next slot's record 0
TOKEN_AT	= $D5EB		; 4 bytes the menu keeps (it never writes them itself); the sled and a session don't
MARK	= $A8		; +7 while a session runs (not $00, $FF, $D5: a floating bus's likely)
WAIT	= $8A		; +7 of the sign-in page
CMD_NOP	= $0D		; CART_CMD_READER_CLOSE: a menu command that does nothing

LASTV	= $81		; VCOUNT in the field's last line: 130 NTSC ANTIC (line 261), 155 PAL (311)
MACH	= $82		; VID_START's data: bit 0 PAL ANTIC (312 lines), bit 2 NTSC GTIA (its hues)
CNT	= $83		; loop 1's pairs left
KEYS	= $84		; 0: every key up (gone's wait)
RD	= $85		; 20 bytes: the ten registers' addresses, then WR, 20 more: $D5E0-$D5E9 (rz copies zsrc here)
WR	= RD+20
CNT2	= $B0		; loop 2's pairs left
LDR	= $0100		; the loader (the stack page's bottom, as the menu's ResetSled)
L2RAM	= $0500		; loop 2, rws and step (rinit copies them from the window)
RAM	= $0600		; the image, 2 pages

; ---- the display list's room: core 0 writes a picture's there with the
; picture (157 to 248 bytes), DMA off until the first. Zeros here (MADS fills
; a gap with $FF), within one 1K block (ANTIC's list counter wraps in 1K: HRM
; 4.6)
	org $BE10
dlist
	.if MUS			; music: vplayer's list, 192 lines of mode F at scan line 32, but from $A010: so the
	.byte $70,$70,$70	; picture is one piece of 7,680 bytes, $A010-$BE0F, its row 102 at $B000 (the
	.byte $4F,$10,$A0	; screen counter can't cross $B000: the second address)
	.rept 101
	.byte $0F
	.endr
	.byte $4F,$00,$B0
	.rept 89
	.byte $0F
	.endr
	.byte $41,<dlist,>dlist
	.rept 248-(3+3+101+3+89+3)
	.byte 0
	.endr
	.else
	.rept 248
	.byte 0
	.endr
	.endif

; ---- the OS starts us (CARTCS), after a cold start and after RESET: the
; only cart code the 6502 runs (~0.25 ms); the loader to RAM, which takes
; the player from $D5xx
start	sei
	cld			; (binary SBC, ADC)
	lda #0
	sta NMIEN
	ldx #ldr_end-ldsrc-1
sl	lda ldsrc,x
	sta LDR,x
	dex
	bpl sl
	jmp LDR
ldsrc
	org LDR,ldsrc
	ldx #1
	stx VID_IMG		; page 1...
	dex
c1	lda VID_LINE,x
	sta RAM+256,x
	inx
	bne c1
	stx VID_IMG		; ...then page 0 (the cart stays on it: the sign-in page)
	nop
c0	lda VID_LINE,x
	sta RAM,x
	inx
	bne c0
	jmp rinit
ldr_r
	org ldsrc+ldr_r-LDR
ldr_end

init	rts			; CARTAD: the OS calls it before CARTCS
; what rinit reads from the window as data (it is in every view, top and
; bottom). The inputs' 20 pointers (rz, into zero page): RD+X the register,
; WR+X its $D5Ex, X = 18 (the field end's first line, PORTA) down to 0 (POT3)
zsrc	.word POT0+3,POT0+2,POT0+1,POT0,KBCODE,SKSTAT,CONSOL,TRIG1,TRIG0,PORTA
	.word VID_IN+9,VID_IN+8,VID_IN+7,VID_IN+6,VID_IN+5,VID_IN+4,VID_IN+3,VID_IN+2,VID_IN+1,VID_IN
; and the third piece, at $0500. Loop 2: steps 201 to LN-12, two a pass (CNT2
; 25 or 50), after the split (from its jmp) to the field's end (fe0). A step
; is loop 1's, cycle for cycle (its comments there), and as tight to the
; picture's end; the blank lines after it leave time to spare
l2src
	org L2RAM,l2src
loop2	lda VID_LINE
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC
	sta REG0
	stx REG1
	sty REG2
	lda VID_LINE+3
	sta REG3
	lda VID_LINE+4
	sta REG4
	lda VID_LINE+5
	sta REG5
	lda MARKER
	cmp #MARK
	bne g2b
	lda VID_LINE
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC
	sta REG0
	stx REG1
	sty REG2
	lda VID_LINE+3
	sta REG3
	lda VID_LINE+4
	sta REG4
	lda VID_LINE+5
	sta REG5
	dec CNT2
	bne loop2
	jmp fe0
g2b	jmp gone
; one input at the field's end: register X/2's (zsrc: POT3 at 0 up to PORTA
; at 18) into its $D5Ex, then the line's step. sta (WR,x)'s six cycles touch
; zero page alone before the write (sta $D5E0,x would read the cart first);
; after it dex, dex and step's ldy fetches: 7 bus cycles from RAM, refresh's
; perhaps among them, then a cart read
rws	lda (RD,x)		; 6
	sta (WR,x)		; 6
	dex			; 2
	dex			; 2
; a blank line's step (the field's end): four registers, without REG0 and
; REG1 (the header): X is the inputs' index here
step	ldy VID_LINE+2
	sta WSYNC
	sty REG2
	lda VID_LINE+3
	sta REG3
	lda VID_LINE+4
	sta REG4
	lda VID_LINE+5
	sta REG5
	rts
l2r
	org l2src+l2r-L2RAM
l2end
	.if * > $BFFA
	.error "over the header"
	.endif
	org $BFFA
	.word start		; CARTCS
	.byte 0			; a cartridge
	.byte $04		; start it (no disk boot)
	.word init		; CARTAD

; ---- the image: 2 pages at $0600 (the cart keeps them apart: tools/mkrom.py
; cuts them out of the file, where they follow the window's bytes)
img
	org RAM,img
hpos	.byte 16,208,16,208	; the players' positions, two on each side; also the hand-back's token (any four bytes)
gone2	jmp gone		; (here, as page 0 is full; so the sign-in page's +6 is no tag: nothing reads it, +7 not MARK)
	.byte WAIT		; +7: the sign-in page's

; ---- loop 1: steps 1 to 199, two a pass, entered at stepb (CNT 100). Step k
; begins in line k-1. The first number is the instruction's cycles, the
; second its write's (an LMS line's in brackets), as in the header
loop
stepa	lda VID_LINE		; 4   record k, read in line k-1
	ldx VID_LINE+1		; 4
	ldy VID_LINE+2		; 4
	sta WSYNC		; 4   100 (102; 103 the last that will do): the cart goes to record k+1
	sta REG0		; 4   108  the 6502 runs again from 105, past line k-1's picture
	stx REG1		; 4   112
	sty REG2		; 4   3 of line k
	lda VID_LINE+3		; 4   record k+1: the rest of line k's
	sta REG3		; 4   11 (13)  the 2600's last colour: the picture shows from 24
	lda VID_LINE+4		; 4
	sta REG4		; 4   19 (23)
	lda VID_LINE+5		; 4
	sta REG5		; 4   47 (55)
	lda MARKER		; 4   every second line: still a session?
	cmp #MARK		; 2
	bne gone2		; 2
stepb	lda VID_LINE		;     the same again
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC
	sta REG0
	stx REG1
	sty REG2
	lda VID_LINE+3
	sta REG3
	lda VID_LINE+4
	sta REG4
	lda VID_LINE+5
	sta REG5
	dec CNT			; 5
	bne loop		; 3
; ---- the split: step 200, in scan line 199 (row 191, the top slot's last),
; from loop 1's end. VID_FIELD at 108 (107): line 199's last picture fetch was
; at 98, ANTIC's next is line 200's list instruction at its cycle 1, from the
; bottom view: 6 (7) bus cycles not the cart's between. So the registers come
; a store later than on any other line: 112, 3, 9, 17, 39, 65; the colours
; still before 24. No count and no marker, as VID_FIELD and the jmp have
; their cycles: the next WSYNC write at 101
split	lda VID_LINE		;     record 200, the top slot's last (the cart stays on it at the WSYNC write)
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC		; 4   99
	sta VID_FIELD		; 4   108  the cart: the bottom slot, its record 0 (the field's 201)
	sta REG0
	stx REG1
	sty REG2
	lda VID_LINE+3
	sta REG3
	lda VID_LINE+4
	sta REG4
	lda VID_LINE+5
	sta REG5
	jmp loop2		; 3
; ---- the field's end, blank lines LN-11 to 0 (step(): a line each). LN-11 to
; LN-2: the inputs, one register a line, X 18 down to 0 two at a time (PORTA
; first, POT3 last), written at cycle 65 (LN-11), 48 (LN-10, -8 .. -2), 66
; (LN-9 .. -3), WSYNC by 78; the marker in every second line (LN-11, -9 .. -1;
; LN-1's is the end's)
fe0	jsr step		; 3   LN-11 (line LN-12 has none: loop 2 ends on a pair)
	ldx #18			; 2   (the loops had colours in X)
fe	lda MARKER		; 4   the odd lines: still a session (the end in LN-1, or the cart gone)?
	cmp #MARK		; 2   (C = 1 from here: bcs below)
	bne g3			; 2
	txa			; 2   X < 0: the ten are written (line LN-1)
	bmi fv			; 2/3
	jsr rws			; 6   an odd line's register, then its step
	jsr rws			; 6   the even line's
	bcs fe			; 3   always: the cmp's C (rws and step move no C)
fv	lda VCOUNT		; 4   a line late? (130/155 here; the 6502 counts its own lines: never early)
	cmp LASTV		; 3
fs	sta VID_FIELD		; 4   60  the cart: the next field's top, record 0. Before the test acts (STA
				;     leaves Z): a late 6502 steps core 1 off the bottom too, so its resync
				;     shows a top view; the tag's way in (Z clear: on to resync)
	bne resync		; 2/3 (RAM: 5 bus cycles not the cart's, then the tag's read)
	lda VID_LINE+6		; 4   the tag: a top's 0; 1 if core 1 missed or doubled a $D5F4 (on a
	bne fs			; 2/3 bottom now): one step more, to a top, then resync (Z clear), as resync's tag path
s0	jsr step		; 6   step 0 (its WSYNC takes the cart to record 1)
	sta POTGO		; 4   line 0: the pots' next scan, 228 lines; read from LN-5 on
	lda #$22		; normal playfield, display list DMA (off until the first
	sta DMACTL		; field: a black screen while the cart gets ready), the
	lda #<dlist		; list again (the 800XL needed it to start)
	sta DLISTL
	lda #>dlist
	sta DLISTH
	lda #100		; 2   loop 1: 100 stepb's (steps 1, 3 .. 199; stepa's 2 .. 198)
	sta CNT			; 3
	lda LASTV		; 3   loop 2's pairs, steps 201 to LN-12: LASTV - 105, 25 NTSC, 50 PAL
	sbc #105		; 2   (C = 1: every way to s0 is by a cmp that was equal)
	sta CNT2		; 3
	jmp stepb		; 3   step 1 (loop 1 ends on a stepb, step 199, line 198)

; ---- in step with the beam (VCOUNT; HRM 4.10): VID_START at the end of
; line LN-2, step 0's WSYNC in LN-1
resync	ldx LASTV		; VCOUNT 129 (154)...
	dex
w1	cpx VCOUNT
	bne w1
	inx			; ...130 (155): from cycle 111 of line 259 (309)
w2	cpx VCOUNT
	bne w2
	lda MACH		; (VID_START's data)
	sta WSYNC		; in line 260 (310)
	sta VID_START
	lda MARKER		; 4   (this instruction's 3 fetches: the cart's time for the write)
	cmp #MARK		; 2
	bne rw			; 2
	lda VID_LINE+6		; 4   record 0's tag: 0 a top slot, 1 a bottom (a RESET found core 1 there)
	beq s0			; 3   a top: on as before
	bne fs			; 3   a bottom: its next, a top, in line LN-1 at cycle ~15; then (Z clear)
				;     resync: a field with DMA off (rinit's), VID_START finds the top
p0_end
	.if p0_end > RAM+$FC
	.error "page 0's code runs into 'A8PC'"
	.endif
	org RAM+$FC,img+$FC
	.byte 'A8PC'		; $D5FC on the sign-in page: the menu's reboot stub waits for 'A8'

; ---- page 1
	org RAM+$100,img+$100
rw	cmp #WAIT		; (resync's) the cart had no field ready: again
	beq resync
g3	jmp gone
; the chips and the machine, from RAM
rinit	lda #0
	sta GRACTL		; (no player DMA: GRAFP0-3 stay as written)
	sta AUDCTL
	sta GRAFM
	sta COLBK		; (the Game Boy's for good: no step writes it)
	.if MUS
	sta COLPF2		; (music: the text lines' ground)
	.endif
	lda #8			; the console keys readable (speaker bit as the OS keeps it)
	sta CONSOL
	lda #$10		; volume only, level 0: silent
	ldx #6
au	sta AUDC1,x
	dex
	dex
	bpl au
	ldx #3			; four players, quad width, black, two on each border
pl	lda #$FF
	sta GRAFP0,x
	sta SIZEP0,x		; (quad: its bits 0-1, GTIA ignores 2-7)
	lda #0
	sta COLPM0,x
	lda hpos,x
	sta HPOSP0,x
	dex
	bpl pl
	ldx #l2end-l2src	; the third piece to $0500 (129 bytes)
c2	lda l2src-1,x
	sta L2RAM-1,x
	dex
	bne c2
	lda #$0E		; the Game Boy's white; music: the text's luminance
	.if MUS
	sta COLPF1
	.else
	sta COLPF2
	.endif
	lda #1			; players in front of the playfield, no GTIA mode
	sta PRIOR
	lda #0
; The machine: ANTIC makes the frame, GTIA's PAL register says only whose
; hues (HRM ch. 4, "Mixed PAL/NTSC systems"). ANTIC by VCOUNT (HRM 4.10;
; antic.vhdl): it steps on cycle 111 of the line before; NTSC's runs 0-130
; and reads 131 only on cycle 111 of line 261, PAL's runs on to 155: after
; 130 the first value not 130 or 131 is 0 on NTSC, 132 on PAL
	ldx #130
m1	cpx VCOUNT		; line 260 (both)
	bne m1
	sta DMACTL		; DMA off (A = 0) in vertical blank, where ANTIC's last instruction
			; is the OS list's JVB (HRM ch. 6, "Opening the vertical border")
m2	lda VCOUNT
	lsr @			; (130, 131: 65)
	cmp #65
	beq m2			; out with 0 or 66: C = PAL ANTIC
	bcc nt
	ldx #155
nt	stx LASTV
	lda PALREG		; GTIA: bit 1 is 1 on NTSC, 0 on PAL
	and #2
	rol @			; bit 2: NTSC GTIA; bit 0: C
	sta MACH
	lda #3			; keyboard scanning on (as the OS leaves it), the pots' slow scan (bit 2 0)
	sta SKCTL
	ldx #39			; the inputs' pointers to zero page, RD's 40
z	lda zsrc,x
	sta RD,x
	dex
	bpl z
	jmp resync

; ---- gone (the cart's button, or the session's end): POKEY silent at once (a
; click) and never written again, the screen off and black (the 2600's COLBK
; too), every key up, then back to the cart and a cold start into the menu
gone	lda #$10
	sta AUDC1
	sta AUDC2
	sta AUDC3
	sta AUDC4
	lda #0
	sta DMACTL
	sta COLBK
	sta PRIOR
	ldx #3
q1	sta GRAFP0,x
	dex
	bpl q1
qk	lda SKSTAT		; every key up first: the menu mustn't see it
	ora #$F3		; (fire held at its start asks to reset the flash)
	sta KEYS
	lda TRIG0
	and TRIG1
	lsr @
	lda CONSOL
	ora #$F8
	and KEYS
	adc #0
	bne qk
; the menu: $11 at $D500 and the 4-byte token kept at TOKEN_AT (a random bus:
; 1 in 2^40 a round). Else a write to $D5DF ends the reset sled (400/800,
; after the cart's button) or the session (VID_QUIT), and the menu comes next
; (to the menu itself it's a command that does nothing)
hb	ldx #3
ht	lda hpos,x
	sta TOKEN_AT,x
	dex
	bpl ht
	jsr field
	lda VID_LINE
	cmp #$11
	bne hq
	ldx #3
hc	lda TOKEN_AT,x
	cmp hpos,x
	bne hq
	dex
	bpl hc
	jmp COLDSV
hq	lda #CMD_NOP
	sta VID_QUIT
	jsr field
	jmp hb
field	lda VCOUNT		; a field: line 0...
	bne field
f2	lda VCOUNT		; ...to line 2
	beq f2
	rts
ram_end
	.if ram_end > RAM+512
	.error "the image is over 2 pages"
	.endif
	org img+ram_end-RAM
	.ds RAM+512-ram_end	; (the image: 2 whole pages)
