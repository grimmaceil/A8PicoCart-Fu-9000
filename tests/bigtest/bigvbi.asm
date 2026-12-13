; The brief-switch test cartridge (tests/mkbigtest.py --vbi: BIGVBI<type>.CAR),
; for the bus simulation (bus_sim.mjs: bcrun=N anticcart anticads=ns): what
; sf2's (Street Fighter II, Flash MegaCart 4 MB) text screens do, without an
; interrupt: one bank is in sight and everything ANTIC fetches is its ROM;
; the 6502 waits IN the cartridge (the wait's code, where the cartridge has
; this program: nearly every cycle is the cart's, as sf2's $B84B); once a
; frame, at line 248 (sf2's vertical blank), from RAM: the bank away
; (OTHER), EXC * 100 cycles of RAM code (sf2's music: 492-787 cycles), and
; back (HOME). A pass is four frames. The simulation checks every byte the
; 6502 and ANTIC read; the program counts nothing.
;
; Set by mkbigtest.py (--vbi EXC[:OTHER[:VIA]], hex bytes): HOME (the type's
; bank at power-on), EXC (8: a brief switch, as sf2's longest; 40: 4000
; cycles: a switch for good, twice a frame), OTHER (the byte written: a
; bank, or the one that switches the cart off, as sf2's loader), VIA (-1, or
; a second byte written after OTHER's time, for as long again: two visits
; in a row, each brief), SCR (the screen's bank, where it isn't the
; power-on one: the first way back goes there, and the cart's buffer has to
; become its), HOLD (the wait's cycles that are all the cart's, times 5,
; between two that aren't: sf2's wait at $B84B has 1 in 6 not the cart's,
; and its DLIs hold the 6502 in the cart with WSYNC for 144 lines a frame),
; ALT and ALTN (a second screen bank, and the frames a screen stays: sf2's
; menu clicked fast, its animations: the way back goes to the other bank
; every ALTN frames, and the buffer has to be its before the next screen).

	opt h-
	org $2000

CART	= $a050-$2000	; this program, as the cartridge has it
pass	= $86		; passes done (the simulation's)
frames	= $90
now	= $92		; ALTN: the screen's bank now
altc	= $93		; ... frames until it changes

start	sei
	cld
	lda #0
	sta $d40e	; NMIEN
	ldx #$1f
clr	sta $80,x
	dex
	bpl clr
	.if ALTN > 0
	lda #SCR
	sta now
	lda #ALTN
	sta altc
	.endif
frame	lda #20		; line 40: past a long switch's end
	jsr wait+CART
	lda #124	; line 248
	jsr wait+CART
	lda #OTHER
	sta $d500
	jsr away
	.if VIA >= 0
	lda #VIA	; a second bank, as long, before the way back
	sta $d500
	jsr away
	.endif
	.if ALTN > 0
	lda now		; the screen changes every ALTN frames: SCR, ALT, SCR...
	sta $d500
	dec altc
	bne same
	lda #ALTN
	sta altc
	lda now
	eor #SCR^ALT
	sta now
same
	.else
	lda #SCR
	sta $d500
	.endif
	inc frames
	lda frames
	and #3
	bne frame
	inc pass
	bne frame
	inc pass+1
	jmp frame

; EXC * 100 cycles in RAM
away	ldx #EXC
e1	ldy #19
e2	dey
	bne e2
	dex
	bne e1
	rts

; until VCOUNT is A (called in the cartridge: 8 of its 9 cycles are the cart's)
wait
	.if HOLD > 0
	ldx #HOLD
h1	dex
	bne h1
	.endif
	cmp $d40b
	bne wait
	rts
