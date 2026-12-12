; The off/on test cartridge (tests/mkbigtest.py --off builds BIGOFF<type>.CAR,
; for the types a written byte switches off): what sf2 (Street Fighter II,
; Flash MegaCart 4 MB) does at its start, which BIGRAND never does: the
; cartridge switched off and on again for every byte, and the computer's RAM
; under it used at once.
;
; It runs from RAM at $2000 with interrupts off. A pass has a seed (as
; BIGRAND's) and 16 rounds. A round: a random bank and a random page of its
; pattern ($8000-$9FFF, $B800-$BEFF), and for that page
;   1. sf2's copy, its very instructions: the bank on (STX $D500), LDA
;      (src),Y from the cartridge, the cart off (LDX #OFF / STX $D500), STA
;      (dst),Y to the RAM under the cartridge at the same address: the read
;      comes 5 cycles after the cart is on, the write 6 after it is off;
;   2. the cart off: the RAM's page read back: what the pattern must be;
;   3. the page EORed with $FF in the RAM (the cart off: read and written),
;      then read with the cart on (the cartridge's own byte must be there)
;      and off (the RAM's) in turn, each read 5 cycles after its switch;
;   4. a write with the cart ON to the page (a ROM: nothing may change), and
;      the RAM's page once more with the cart off.
; ANTIC fetches eight screen lines from $B800 throughout: the cartridge's or
; the RAM's, as the cart is on or off (the RAM's first page is cleared at
; the start).
;
; On the screen: ERRORS: the RAM under the cartridge read wrong (2, 3, 4);
; WRONG BANK: the cartridge read wrong in 3; BAD SUM: not used.
;
; Set by mkbigtest.py: NBANKS, TT, TU, FFOFF, OFFV (the byte that switches
; the cart off), STARTPASS.

	opt h-
	org $2000

PATTERN	= $b800

ptr	= $80		; the page (ptr is always a page's start)
bank	= $82
pass	= $86		; passes done
errs	= $88		; the RAM under the cartridge read wrong
jerrs	= $8a		; the cartridge read wrong
serrs	= $8c
ferr	= $8e		; a first error is on the screen
s0	= $90		; the generator's state
s1	= $91
round	= $92
want	= $94
flip	= $95		; 0, or $FF: the RAM's page is the pattern EOR $FF

start	sei
	cld
	lda #0
	sta $d40e	; NMIEN
	sta $d20e	; IRQEN
	sta $d400	; DMACTL
	ldx #$ff
	txs
	ldx #$1f
	lda #0
clr	sta $80,x
	dex
	bpl clr
	ldx #OFFV	; the RAM ANTIC shows while the cart is off: cleared
	stx $d500
	ldy #0
	tya
clr2	sta PATTERN,y
	sta PATTERN+$100,y
	iny
	bne clr2
	lda #<dlist
	sta $d402
	lda #>dlist
	sta $d403
	lda #$e0
	sta $d409	; CHBASE: the OS's characters
	lda #$0e
	sta $d017	; COLPF1
	lda #$94
	sta $d018	; COLPF2
	lda #0
	sta $d01a	; COLBK
	lda #$22
	sta $d400	; DMACTL: the display on
	lda #<STARTPASS
	sta pass
	lda #>STARTPASS
	sta pass+1

passlp	lda pass	; this pass's seed (never 0)
	eor #$e1
	sta s0
	lda pass+1
	eor #$ac
	sta s1
	ora s0
	bne seeded
	inc s0
seeded	lda #16
	sta round

roundlp	jsr rnd
	and #NBANKS-1
	.if FFOFF
	cmp #$ff
	bne *+4
	lda #$fe
	.endif
	sta bank
	jsr rnd
	bpl high
	and #$1f	; $8000-$9FFF
	ora #$80
	bne setpg
high	and #7		; $B800-$BEFF
	cmp #7
	bne *+4
	lda #3
	clc
	adc #>PATTERN
setpg	sta ptr+1
	lda #0
	sta flip

; 1. sf2's copy
	ldy #0
copy	ldx bank
	stx $d500
	lda (ptr),y
	ldx #OFFV
	stx $d500
	sta (ptr),y
	iny
	bne copy
; 2. the RAM's page, the cart off
	jsr ramchk
; 3. the page EORed in the RAM, then the cartridge's and the RAM's in turn
	ldy #0
eorlp	lda (ptr),y
	eor #$ff
	sta (ptr),y
	iny
	bne eorlp
	lda #$ff
	sta flip
turn	jsr wanted
	ldx bank
	stx $d500
	lda (ptr),y	; the cartridge's
	ldx #OFFV
	stx $d500
	cmp want
	beq t1
	inc jerrs
	bne *+4
	inc jerrs+1
	jsr first
t1	lda want
	eor #$ff
	sta want
	ldx bank
	stx $d500
	ldx #OFFV
	stx $d500
	lda (ptr),y	; the RAM's
	cmp want
	beq t2
	jsr bad
t2	iny
	bne turn
; 4. a write to the cartridge, on: nothing of the RAM may change
	ldx bank
	stx $d500
	ldy #0
	tya
romwr	sta (ptr),y
	iny
	bne romwr
	ldx #OFFV
	stx $d500
	jsr ramchk
	jsr show
	dec round
	beq *+5
	jmp roundlp
	inc pass
	bne *+4
	inc pass+1
	jmp passlp

; the RAM's page (the cart is off) against the pattern EOR flip
ramchk	ldy #0
rc1	jsr wanted
	eor flip
	cmp (ptr),y
	beq rc2
	jsr bad
rc2	iny
	bne rc1
	rts

; the pattern's byte at ptr + Y in bank: A and want
wanted	tya
	eor bank
	clc
	adc ptr+1
	sta want
	rts

bad	inc errs
	bne *+4
	inc errs+1
; the first error: its bank and address stay on the screen
first	lda ferr
	bne f1
	inc ferr
	lda bank
	ldx #80+25
	jsr puthex
	lda ptr+1
	ldx #80+31
	jsr puthex
	tya
	ldx #80+33
	jsr puthex
f1	rts

; a random byte: 16-bit xorshift (7, 9, 8), period 65535
rnd	lda s1
	lsr @
	lda s0
	ror @
	eor s1
	sta s1
	ror @
	eor s0
	sta s0
	eor s1
	sta s1
	rts

; the numbers on the screen
show	lda pass+1
	ldx #40+6
	jsr puthex
	lda pass
	ldx #40+8
	jsr puthex
	lda bank
	ldx #40+17
	jsr puthex
	lda errs+1
	ldx #80+8
	jsr puthex
	lda errs
	ldx #80+10
	jsr puthex
	lda jerrs+1
	ldx #120+12
	jsr puthex
	lda jerrs
	ldx #120+14
	jmp puthex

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
	bcc d1
	adc #$16	; A-F: screen codes $21-$26 (the carry is set)
	rts
d1	adc #$10	; 0-9: $10-$19
	rts

dlist	dta $70,$70,$70
	dta $42,a(scr)
	dta $02,$02,$02
	dta $70
	dta $42,a(PATTERN)	; eight lines from $B800: the cartridge's or the RAM's
	dta $02,$02,$02,$02,$02,$02,$02
	dta $41,a(dlist)

;            0123456789012345678901234567890123456789
scr	dta d' BIG CART OFF/ON TEST  CAR TYPE '
	dta $10+TT,$10+TU
	dta d'      '
	dta d' PASS 0000  BANK 00                     '
	dta d' RAM BAD 0000 FIRST BANK -- AT ----     '
	dta d' CART BAD 0000                          '
	.if * - scr <> 160
	.error "the screen is four lines of 40"
	.endif
prgend
	.if prgend > $27a0
	.error "the program is longer than its room in the cartridge"
	.endif
