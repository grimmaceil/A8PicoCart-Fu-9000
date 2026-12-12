; The random-access test cartridge for carts over 128K (tests/mkbigtest.py
; --rand assembles this once per cart type and builds BIGRAND<type>.CAR).
; bigtest.asm walks the banks in order; this one jumps about, and runs long
; stretches of code from the banks themselves, so that on a cart served from
; flash nearly every bus cycle is an opcode or operand fetch from flash.
;
; It runs from RAM at $2000 with interrupts off. Each pass has a seed (the
; pass number EOR $ACE1, on the screen) for a 16-bit xorshift generator, and
; 256 rounds. A round:
;   1. a random bank, switched to by code in the cartridge ($A004: the next
;      opcode comes from the new bank at once; it returns the bank's number);
;   2. JSR $A800: the bank's own routine, about 1700 instructions of
;      straight-line code made by mkbigtest.py (immediate, absolute,
;      absolute,X and (zp),Y operands, the last three reading the bank's
;      pattern; branches and jumps forward), different in every bank, ending
;      with A = bank EOR $5A;
;   3. 256 reads at random addresses of the bank's pattern, by LDA (zp),Y and
;      LDA abs,X in turn, each compared with what the byte must be;
;   4. two hops by code in the cartridge ($A038): from this bank to another
;      random bank and back, and from bank 0 (which the firmware keeps in
;      RAM) to that bank and back to bank 0; each bank's number is read on
;      the way, so the result says whether both switches took.
; ANTIC fetches eight screen lines from $B800 of the current bank throughout.
;
; Set by mkbigtest.py: BYADDR, TWOHALF, NBANKS, TT, TU as bigtest.asm's, and
; STARTPASS (the first pass's number: to repeat a pass seen on the screen).
;
; A bank, as mkbigtest.py makes it (the CPU's addresses):
;   $A000  LDA #bank / RTS
;   $A004  STA $D500,X (BYADDR) or STA $D500 / LDA $A001 / RTS
;   $A038  the hop: to bank X, LDA $A001, to bank Y, EOR $A001, RTS
;   $A010  the start code, $A050 this program
;   $A800-$B7FF  the bank's routine
;   $B800-$BEFF (and $8000-$9FFF if TWOHALF): the pattern,
;   (low address byte EOR bank) + high address byte
;   $BF00-$BFFF  $FF, and the cartridge's vectors at $BFFA

	opt h-
	org $2000

; FFOFF (Flash MegaCart 4 MB): the byte $FF switches the cart off: bank 254
; is taken for it (banks 0-254 are tested; the image's bank 255 is never shown)
; XEGS (mkbigtest.py): the banks are 8K at $8000-$9FFF (the image's last 8K
; stays at $A000-$BFFF: this program's copy and the start code come from
; there): everything of a bank is $2000 lower
BASE	= $a000-XEGS*$2000
SWITCH	= BASE+4
HOP	= BASE+$38
ROUTINE	= BASE+$800
PATTERN	= BASE+$1800

ptr	= $80		; the byte being read (ptr is always a page's start)
bank	= $82
cold	= $83		; the other bank of the hops
pass	= $86		; passes done
errs	= $88		; pattern bytes read wrong
jerrs	= $8a		; wrong bank after a switch or a hop
serrs	= $8c		; a bank's routine came back with the wrong result
ferr	= $8e		; a first error is on the screen
s0	= $90		; the generator's state
s1	= $91
round	= $92
cnt	= $93
want	= $94
zptr	= $f0		; for the routines' (zp),Y: $B800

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
	sta zptr
	lda #>PATTERN
	sta zptr+1
	lda #<dlist
	sta $d402
	lda #>dlist
	sta $d403
	lda #$e0
	sta $d409	; CHBASE: the OS's characters
	lda #$0e
	sta $d017	; COLPF1
	lda #$34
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
seeded	lda s1
	ldx #40+26
	jsr puthex
	lda s0
	ldx #40+28
	jsr puthex
	lda #0
	sta round	; 256 rounds

roundlp	jsr rnd
	and #NBANKS-1
	.if FFOFF
	cmp #$ff
	bne *+4
	lda #$fe
	.endif
	sta bank
	tax
	jsr SWITCH	; the switch, and the next opcode from the new bank
	cmp bank
	beq r1
	jsr wrong
r1	lda #0		; the bank's own code
	clc
	jsr ROUTINE
	eor bank
	cmp #$5a
	beq r2
	inc serrs
	bne *+4
	inc serrs+1
	lda #>ROUTINE
	sta ptr+1
	ldy #0
	jsr first
r2	lda #0		; 256 reads at random addresses
	sta cnt
rdlp	jsr rnd
	tay
	jsr rnd
	.if TWOHALF
	bpl high
	and #$1f	; $8000-$9FFF
	ora #$80
	bne setpg
high
	.endif
	and #7		; $B800-$BEFF
	cmp #7
	bne *+4
	lda #3
	clc
	adc #>PATTERN
setpg	sta ptr+1
	tya
	eor bank
	clc
	adc ptr+1
	sta want
	lda cnt
	lsr @
	bcc viaabs
	lda (ptr),y
	jmp cmpit
viaabs	lda ptr+1
	sta absop+2
	tya
	tax
absop	lda $ff00,x
cmpit	cmp want
	beq r3
	inc errs
	bne *+4
	inc errs+1
	jsr first
r3	dec cnt
	bne rdlp
	jsr rnd		; the hops: this bank, another, and back
	and #NBANKS-1
	.if FFOFF
	cmp #$ff
	bne *+4
	lda #$fe
	.endif
	sta cold
	tax
	ldy bank
	jsr HOP
	eor bank
	cmp cold
	beq r4
	jsr wrong
r4	lda #0		; ... and bank 0 (in RAM), that bank, bank 0
	tax
	jsr SWITCH
	cmp #0
	beq r5
	jsr wrong
r5	ldx cold
	ldy #0
	jsr HOP
	cmp cold
	beq r6
	jsr wrong
r6	jsr show
	dec round
	beq *+5
	jmp roundlp
	inc pass
	bne *+4
	inc pass+1
	jmp passlp

; a switch or a hop ended in the wrong bank
wrong	inc jerrs
	bne *+4
	inc jerrs+1
	lda #>SWITCH
	sta ptr+1
	ldy #<SWITCH
; the first error: its bank and address (ptr's page, Y) stay on the screen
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
	dta $42,a(PATTERN)	; eight lines from the cartridge's current bank
	dta $02,$02,$02,$02,$02,$02,$02
	dta $41,a(dlist)

;            0123456789012345678901234567890123456789
scr	dta d' BIG CART RANDOM TEST  CAR TYPE '
	dta $10+TT,$10+TU
	dta d'      '
	dta d' PASS 0000  BANK 00  SEED 0000          '
	dta d' ERRORS 0000  FIRST BANK -- AT ----     '
	dta d' WRONG BANK 0000   BAD SUM 0000         '
	.if * - scr <> 160
	.error "the screen is four lines of 40"
	.endif
prgend
	.if prgend > $27a0
	.error "the program is longer than its room in the cartridge"
	.endif
