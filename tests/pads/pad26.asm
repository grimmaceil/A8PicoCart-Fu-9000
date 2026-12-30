; The Atari 2600's paddles of the left port, measured: two bars, paddle 1's and 2's, as high as the scan lines their INPT takes to go high once VBLANK lets the
; capacitors go: 380 lines (the Stella Programmer's Guide), all of the picture's height, all the way left; none all the way right. A mark each tenth, a long
; one at the half: what a game that looks for one picture's 192 lines can see lies under it. A fire button: the bar white. mkpads.py builds it. Own code, MIT
	opt h-f+
VSYNC = 0
VBLANK = 1
WSYNC = 2
NUSIZ0 = 4
COLUP0 = 6
COLUPF = 8
CTRLPF = 10
PF1 = 14
PF2 = 15
RESP0 = 16
RESP1 = 17
GRP0 = 27
GRP1 = 28
c0 = $80			; two counts, a line in two each
h0 = $82			; the bars

	org $F000
start	sei
	cld
	ldx #$FF
	txs
	inx
	txa
@	sta 0,x
	inx
	bne @-
	lda #7						; players four times as wide
	sta NUSIZ0
	sta NUSIZ0+1
	lda #$08
	sta COLUPF
	lda #1
	sta CTRLPF
	sta WSYNC
	:14 nop
	sta RESP0
	:10 nop
	sta RESP1

frame	lda #$82					; the first picture: dumped in its blank, free with its first line
	jsr blank
	lda #0
	sta c0
	sta c0+1
	jsr pict
	lda #2						; its end and the next one's blank: counted on
	jsr blank
	jsr pict
	lda c0
	sta h0
	lda c0+1
	sta h0+1
	jmp frame

blank	ldx #30						; 30 lines, VSYNC's 3, 37
	sta VBLANK
	jsr skip
	lda #2
	sta VSYNC
	ldx #3
	jsr skip
	lda #0
	sta VSYNC
	lda #$4A					; the buttons
	bit $280
	bmi @+
	lda #$0F
@	sta COLUP0
	lda #$9A
	bvs @+						; (V: SWCHA's bit 6)
	lda #$0F
@	sta COLUP0+1
	ldx #37
	jsr skip
	lda #0
	sta VBLANK
	rts
skip	sta WSYNC
	txa
	lsr @
	bcs @+
	bit $08
	bmi sk2
	inc c0
	bcc sk2
@	bit $09
	bmi sk2
	inc c0+1
sk2	dex
	bne skip
	rts

pict	ldy #191
line	sta WSYNC
	cpy h0						; carry: over the bar
	lda #$FF
	adc #0
	sta GRP0
	cpy h0+1
	lda #$FF
	adc #0
	sta GRP1
	lda mark,y
	sta PF1
	tya
	lsr @
	bcs odd
	bit $08
	bmi next
	inc c0
	bcc next
odd	bit $09
	bmi next
	inc c0+1
next	dey
	cpy #255
	bne line
	iny
	sta WSYNC
	sty GRP0
	sty GRP1
	sty PF1
	rts

	.align $100
mark	.rept 192, #
	.if :1=95
	dta $FF
	.elseif [:1%19]=0
	dta $E0
	.else
	dta 0
	.endif
	.endr
	:$FFFA-* dta 0
	dta a(start),a(start),a(start)
