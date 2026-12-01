; A bank-walking test cartridge for carts over 128K (tests/mkbigtest.py
; assembles this once per cart type and builds the CAR around it).
;
; It runs from RAM at $2000 (the cartridge's start code copies it there),
; with interrupts off, and loops for ever:
;   for each bank: switch to it from code IN the cartridge, so that the
;   very next opcode is fetched from the new bank (JSR $A004: every bank has
;   the same code there, and its own number at $A001); JSR $A000 (LDA #bank,
;   RTS); compare every pattern byte of the bank with what it must be; add
;   up the bank's code area and compare with the sum the image has for it.
; The screen: four lines in RAM (the type, the pass, the bank, the errors and
; where the first one was), then eight lines that ANTIC fetches from the
; cartridge itself, $B000 of whatever bank is being checked.
;
; Set by mkbigtest.py: BYADDR (1: the bank from the address of an access to
; $D5xx, 0: from the byte written there), TWOHALF (1: 16K banks at
; $8000-$BFFF, 0: 8K at $A000-$BFFF), NBANKS, TT and TU (the CAR type's two
; digits).
;
; A bank, as mkbigtest.py makes it (the CPU's addresses):
;   $A000  LDA #bank / RTS
;   $A004  STA $D500,X (BYADDR) or STA $D500 / LDA $A001 / RTS
;   $A010  the start code, $A040 this program; $A7FC the code area's sum
;   $BF00-$BFFF  $FF, and the cartridge's vectors at $BFFA
;   everywhere else ($8000-$9FFF if TWOHALF, $A800-$BEFF): the pattern,
;   (low address byte EOR bank) + high address byte

	opt h-
	org $2000

ptr	= $80		; the byte being checked
bank	= $82
endpg	= $83
sum	= $84		; the code area's sum
pass	= $86		; passes done
errs	= $88		; pattern bytes wrong
jerrs	= $8a		; wrong bank after a switch (the opcode fetched at once, or JSR $A000)
serrs	= $8c		; code area sums wrong
ferr	= $8e		; a first error is on the screen
sbase	= $90		; the code area's sum for bank 0 (from the image)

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
	lda $a7fc	; (the same in every bank)
	sta sbase
	lda $a7fd
	sta sbase+1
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

passlp	lda #0
	sta bank
banklp	ldx bank
	txa
	jsr $a004	; the switch, and the next opcode from the new bank
	cmp bank
	bne jbad
	jsr $a000
	cmp bank
	beq jok
jbad	inc jerrs
	bne *+4
	inc jerrs+1
	lda #$a0
	sta ptr+1
	ldy #0
	jsr first
jok
	.if TWOHALF
	lda #$80
	ldx #$a0
	jsr check
	.endif
	lda #$a8
	ldx #$bf
	jsr check
	lda #0
	sta sum
	sta sum+1
	lda #$a0
	ldx #$a8
	jsr addup
	lda #$bf
	ldx #$c0
	jsr addup
	lda bank	; this bank's sum: bank 0's and its number
	clc
	adc sbase
	tax
	lda sbase+1
	adc #0
	cmp sum+1
	bne sbad
	cpx sum
	beq sok
sbad	inc serrs
	bne *+4
	inc serrs+1
	lda #$a7
	sta ptr+1
	ldy #$fc
	jsr first
sok	jsr show
	inc bank
	lda bank
	cmp #NBANKS
	bne banklp
	inc pass
	bne passlp
	inc pass+1
	jmp passlp

; pages A to X-1: every byte against the pattern
check	sta ptr+1
	stx endpg
	ldy #0
	sty ptr
c1	tya
	eor bank
	clc
	adc ptr+1
	cmp (ptr),y
	bne cbad
c2	iny
	bne c1
	inc ptr+1
	lda ptr+1
	cmp endpg
	bne c1
	rts
cbad	inc errs
	bne *+4
	inc errs+1
	jsr first
	jmp c2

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

; pages A to X-1 added to sum
addup	sta ptr+1
	stx endpg
	ldy #0
	sty ptr
a1	lda (ptr),y
	clc
	adc sum
	sta sum
	bcc a2
	inc sum+1
a2	iny
	bne a1
	inc ptr+1
	lda ptr+1
	cmp endpg
	bne a1
	rts

; the numbers on the screen
show	lda pass+1
	ldx #40+6
	jsr puthex
	lda pass
	ldx #40+8
	jsr puthex
	lda bank
	ldx #40+18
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
	jsr puthex
	lda serrs+1
	ldx #120+27
	jsr puthex
	lda serrs
	ldx #120+29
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
	dta $42,a($b000)	; eight lines from the cartridge's current bank
	dta $02,$02,$02,$02,$02,$02,$02
	dta $41,a(dlist)

;            0123456789012345678901234567890123456789
scr	dta d' BIG CART BANK TEST    CAR TYPE '
	dta $10+TT,$10+TU
	dta d'      '
	dta d' PASS 0000   BANK 00                    '
	dta d' ERRORS 0000  FIRST BANK -- AT ----     '
	dta d' WRONG BANK 0000   BAD SUM 0000         '
	.if * - scr <> 160
	.error "the screen is four lines of 40"
	.endif
prgend
	.if prgend > $27c0
	.error "the program is longer than its room in the cartridge"
	.endif
