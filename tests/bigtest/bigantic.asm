; The ANTIC test cartridge (tests/mkbigtest.py --antic builds BIGANTIC63.CAR):
; what sf2's (Street Fighter II, Flash MegaCart 4 MB) text screens do and no
; other test does: ANTIC fetches a screen's rows AND its character set from
; the cartridge, from $8000-$9FFF. A program can't count what ANTIC reads, so
; the eye does: four blocks of five rows show the same 200 characters,
;   block 1: the rows from the cartridge ($8100), the set from the cartridge ($9000)
;   block 2: the rows from the cartridge,         the set from RAM
;   block 3: the rows from RAM,                   the set from the cartridge
;   block 4: the rows from RAM,                   the set from RAM
; (the RAM's are copies the 6502 made at the start, each byte read twice and
; compared: BAD on the top line counts those that differed). The rows and
; the set are the bank's pattern, so the blocks look like stripes, not like
; text: what counts is that ALL FOUR ARE ALIKE AND STAND STILL. Block 4 is
; the computer's own; a block that differs or flickers has ANTIC reading the
; cartridge wrong: block 2 its rows, block 3 its character set, block 1 both.
;
; The mode on the top line changes every 512 frames (8.5 s):
;   0: the bank never changes: the cart serves it from its RAM buffer;
;      the 6502 runs in RAM
;   1: as sf2: the bank is switched away and back in every vertical blank and
;      before every block, so the cart has to fetch every byte from its
;      flash; the 6502 runs in RAM
;   2: as 0, the 6502 runs in the cartridge (JSR $A000 for ever)
;   3: as 1, the 6502 runs in the cartridge
;
; It runs from RAM at $2000, the OS's interrupt handlers in use (VVBLKI,
; VDSLST). Set by mkbigtest.py: TT, TU, HOME (the bank it shows: the type's
; bank at power-on), OTHER (the bank it switches to and away from at once).

	opt h-
	org $2000

ROWS	= $8100		; the cartridge's: 200 bytes
SET	= $9000		; ... and its 1K character set
RSET	= $3000		; the RAM's copies
RROWS	= $3400

ptr	= $80
dst	= $82
pass	= $86		; modes done (the simulation's count)
errs	= $88		; bytes that read differently twice
frame	= $90		; frames, 16 bits
mode	= $92
dlix	= $93		; the next DLI's number
sava	= $94
savx	= $95

start	sei
	cld
	lda #0
	sta $d40e	; NMIEN
	sta $d20e	; IRQEN
	sta $d400	; DMACTL
	ldx #$1f
clr	sta $80,x
	dex
	bpl clr
; the copies: the set's 1K, the rows' 200 bytes ($100)
	lda #>SET
	ldx #>RSET
	ldy #4
	jsr copy
	lda #>ROWS
	ldx #>RROWS
	ldy #1
	jsr copy
	lda errs
	ldx #35
	jsr puthex
	lda #<dli
	sta $200	; VDSLST
	lda #>dli
	sta $201
	lda #<vbi
	sta $222	; VVBLKI
	lda #>vbi
	sta $223
	lda #<dlist
	sta $d402
	lda #>dlist
	sta $d403
	lda #$0e
	sta $d017	; COLPF1
	lda #$94
	sta $d018	; COLPF2
	lda #0
	sta $d01a	; COLBK
	lda #$22
	sta $d400	; DMACTL: the display on
	lda #$c0
	sta $d40e	; NMIEN: DLI and VBI
loop	lda mode
	and #2
	beq loop
	jsr $a000	; the 6502 in the cartridge: LDA #bank / RTS
	jmp loop

; Y pages from the cartridge's page A to the RAM's page X, each byte read twice
copy	sta ptr+1
	stx dst+1
	lda #0
	sta ptr
	sta dst
	tax
c1	sty sava
	ldy #0
c2	lda (ptr),y
	cmp (ptr),y
	beq c3
	inc errs
c3	sta (dst),y
	iny
	bne c2
	inc ptr+1
	inc dst+1
	ldy sava
	dey
	bne c1
	rts

; the vertical blank: the top line's set, the frame, the mode; mode 1 and 3:
; the bank away and back
vbi	lda #$e0
	sta $d409	; CHBASE: the OS's
	lda #0
	sta dlix
	inc frame
	bne v1
	inc frame+1
	lda frame+1
	and #1
	bne v1
	inc pass
	lda mode
	clc
	adc #1
	and #3
	sta mode
	ora #$10
	sta scr+15
v1	lda mode
	lsr @
	bcc v2
	lda #OTHER
	sta $d500
	lda #HOME
	sta $d500
v2	jmp $e462	; XITVBV

; before each block (on the last of eight blank lines): its character set;
; mode 1 and 3: the bank away and back
dli	sta sava
	stx savx
	ldx dlix
	lda chtab,x
	sta $d40a	; WSYNC
	sta $d409	; CHBASE
	inc dlix
	lda mode
	lsr @
	bcc d1
	lda #OTHER
	sta $d500
	lda #HOME
	sta $d500
d1	ldx savx
	lda sava
	rti
chtab	dta >SET,>RSET,>SET,>RSET

; A as two hex digits at scr + X
puthex	pha
	lsr @
	lsr @
	lsr @
	lsr @
	jsr digit
	sta scr,x
	pla
	and #$0f
	jsr digit
	sta scr+1,x
	rts
digit	cmp #10
	bcc d2
	adc #$16	; A-F: screen codes $21-$26 (the carry is set)
	rts
d2	adc #$10	; 0-9: $10-$19
	rts

dlist	dta $70,$70
	dta $42,a(scr)
	dta $f0
	dta $42,a(ROWS),$02,$02,$02,$02
	dta $f0
	dta $42,a(ROWS),$02,$02,$02,$02
	dta $f0
	dta $42,a(RROWS),$02,$02,$02,$02
	dta $f0
	dta $42,a(RROWS),$02,$02,$02,$02
	dta $41,a(dlist)

;            0123456789012345678901234567890123456789
scr	dta d' ANTIC '
	dta $10+TT,$10+TU
	dta d' MODE 0 BLOCKS ALIKE? BAD 00   '
	.if * - scr <> 40
	.error "the top line is 40"
	.endif
prgend
	.if prgend > $27a0
	.error "the program is longer than its room in the cartridge"
	.endif
