; The Atari 7800's paddles, measured: for each of the four the scan lines its INPT takes to go high once VBLANK lets the capacitors go (0 to 380 on a 2600, by
; the Stella Programmer's Guide), now, the lowest and the highest so far, and its button; under them a bat for paddle 1 and a ball. SELECT forgets low and high.
; Two frames a measurement: 400 lines are counted by WSYNC. mkpads.py has the bytes. Own code, MIT
	opt h-f+
INPT0 = $08
SWCHA = $280
SWCHB = $282
scr = $2200			; 12 rows of 20 characters
dlp = $2300			; the field's 9 lists, 16 bytes each: ball, bat, end
cnt = $80			; four counts, low bytes, high bytes
low = $88
high = $90
bx = $98
by = $99
dx = $9A
dy = $9B
bat = $9C
hits = $9D
seen = $9E			; four: low and high are there
p = $A2
t = $A3
u = $A4

	org $C000
	:$1000 dta 0
	ins 'gfx.bin'				; $D000 (mkpads.py): the font, a row a page, the last row first; behind it the ball's bytes, for 8 heights, in its zone and the one below; the bat's
	:$800 dta 0
	org $E000
start	sei
	cld
	lda #$07					; MARIA on, the TIA's lines as inputs
	sta $01
	lda #0
	sta $3C
	ldx #$FF
	txs
	lda #$60					; no DMA yet
	sta $3C
	lda #0
	tax
clr	sta scr,x
	sta dlp,x
	cpx #$80
	bcc @+
	sta 0,x
@	inx
	bne clr
	ldx #text_e-text
@	lda text-1,x
	sta scr-1,x
	dex
	bne @-
	; the field's lists
	ldx #0
	ldy #0
@	lda #<$D040					; the ball: direct, palette 1, a byte
	sta dlp,x
	lda #$D0
	sta dlp+2,x
	lda #$3F
	sta dlp+1,x
	lda #200
	sta dlp+3,x
	txa
	clc
	adc #16
	tax
	iny
	cpy #9
	bne @-
	lda #<$D050					; the bat, 16 pixels, in the last
	sta dlp+8*16+4
	lda #$5C
	sta dlp+8*16+5
	lda #$D0
	sta dlp+8*16+6
	lda #2
	sta dx
	sta dy
	lda #40
	sta bx
	lda #0
	sta $20						; black
	sta $38						; offset
	lda #$0F
	sta $22						; 0's colour 2: the text
	lda #$1C
	sta $26						; 1's colour 2: the ball
	lda #$3A
	sta $2A						; 2's colour 2: the bat
	lda #>$D000
	sta $34
	lda #>dll
	sta $2C
	lda #<dll
	sta $30
	bit $28
	bpl *-2
	lda #$43					; the DMA on, 320 pixels, characters of a byte
	sta $3C

frame	lda #$80					; the capacitors down while the work is done
	sta $01
	; ---- the bat: 380 lines all the way left, 142 pixels: 3 / 8 of the count
	lda cnt+4
	sta u
	lda cnt
	asl @
	rol u
	clc
	adc cnt
	sta t
	lda u
	adc cnt+4
	lsr @
	ror t
	lsr @
	ror t
	lsr @
	ror t
	lda #142
	sec
	sbc t
	bcs @+
	lda #0
@	sta bat
	sta dlp+8*16+7
	; ---- the ball
	lda bx
	clc
	adc dx
	cmp #156
	bcc @+
	lda dx
	jsr neg
	sta dx
	clc
	adc bx
@	sta bx
	lda by
	clc
	adc dy
	cmp #60
	bcc down
	cmp #200
	bcs top
	lda bx						; at the bat's height: on it?
	clc
	adc #3
	sec
	sbc bat
	cmp #20
	bcs miss
	inc hits
	lda #-2
	sta dy
	lda #58
	bne down
miss	lda #0
	sta hits
	beq down
top	lda #2
	sta dy
	lda #0
down	sta by
	lda hits
	sta t
	ldy #11*20+2
	lda #0
	jsr dec3
	ldx #8*16					; its zone and the one below have it, the others beside the picture
	lda #200
@	sta dlp+3,x
	pha
	txa
	sec
	sbc #16
	tax
	pla
	bcs @-
	lda by
	and #7
	clc
	adc #<$D040
	sta t
	lda by
	asl @
	and #$70
	tax
	lda t
	sta dlp,x
	clc
	adc #8
	sta dlp+16,x
	lda bx
	sta dlp+3,x
	sta dlp+19,x
	ldx #3						; ---- the numbers
nums	stx p
	lda rows,x
	tay
	lda cnt+4,x
	bne wide
	lda cnt,x
	jmp some
wide	lda cnt,x
	cmp #395-256
	bcc some
	lda #'-'-32					; no paddle: the line never came
	sta scr+3,y
	sta scr+4,y
	sta scr+5,y
	lda #0
	sta seen,x
	jmp butn
some	lda seen,x
	bne both
	inc seen,x
	lda cnt,x
	sta low,x
	sta high,x
	lda cnt+4,x
	sta low+4,x
	sta high+4,x
both	lda cnt,x					; the lowest, the highest
	cmp low,x
	lda cnt+4,x
	sbc low+4,x
	bcs @+
	lda cnt,x
	sta low,x
	lda cnt+4,x
	sta low+4,x
@	lda high,x
	cmp cnt,x
	lda high+4,x
	sbc cnt+4,x
	bcs @+
	lda cnt,x
	sta high,x
	lda cnt+4,x
	sta high+4,x
@	lda cnt,x
	sta t
	lda cnt+4,x
	jsr dec3
	ldx p
	lda low,x
	sta t
	lda low+4,x
	jsr dec3
	ldx p
	lda high,x
	sta t
	lda high+4,x
	jsr dec3
	ldx p
butn	ldy rows,x
	lda SWCHA
	and butt,x
	beq @+
	lda #0
	dta $2C
@	lda #'*'-32
	sta scr+18,y
	dex
	bmi @+
	jmp nums
@	lda SWCHB
	and #2
	bne @+
	sta seen
	sta seen+1
	sta seen+2
	sta seen+3
@
	ldx #0						; ---- the lines go free, 400 of the picture's are counted
	ldy #0
	sta $24
	stx $01
lines	sta $24
	inx
	bne @+
	iny
@	bit INPT0
	bmi @+
	stx cnt
	sty cnt+4
@	bit INPT0+1
	bmi @+
	stx cnt+1
	sty cnt+5
@	bit INPT0+2
	bmi @+
	stx cnt+2
	sty cnt+6
@	bit INPT0+3
	bmi @+
	stx cnt+3
	sty cnt+7
@	cpx #<400
	bne lines
	cpy #>400
	bne lines
	bit $28						; (in the next picture: its end)
	bpl *-2
	jmp frame

neg	eor #$FF
	clc
	adc #1
	rts
dec3	sta u						; u:t to three digits at scr+3,y; y four on
	ldx #0
@	lda t
	sec
	sbc #100
	pha
	lda u
	sbc #0
	bcc @+
	sta u
	pla
	sta t
	inx
	bne @-
@	pla
	jsr put
	ldx #0
	lda t
@	cmp #10
	bcc @+
	sbc #10
	inx
	bne @-
@	pha
	jsr put
	pla
	tax
	jsr put
	iny
	rts
put	txa
	clc
	adc #'0'-32
	sta scr+3,y
	iny
irq	rts
nmi	rti

rows	dta 4*20,5*20,7*20,8*20
butt	dta $80,$40,$08,$04

text	dta 0,0,23,24,16,16,0,48,33,36,36,44,37,0,52,37,51,52,0,0		; 7800 PADDLE TEST
	dta 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 
	dta 0,0,0,46,47,55,0,44,47,55,0,40,41,39,40,0,0,0,0,0		; NOW LOW HIGH
	dta 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 
	dta 17,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 1
	dta 18,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 2
	dta 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 
	dta 19,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 3
	dta 20,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 4
	dta 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; 
	dta 0,51,37,44,37,35,52,26,0,44,47,55,12,0,40,41,39,40,0,0		; SELECT: LOW, HIGH
	dta 40,41,52,51,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0		; HITS
text_e

	.align $100
dll	.rept 3
	dta 7,>none,<none
	.endr
	.rept 12, #
	dta 7,>[tl+:1*7],<[tl+:1*7]
	.endr
	.rept 9, #
	dta 7,>[dlp+:1*16],<[dlp+:1*16]
	.endr
	.rept 8
	dta 7,>none,<none
	.endr
tl	.rept 12, #
	dta <[scr+:1*20],$60,>[scr+:1*20],32-20,40,0,0	; characters, palette 0, 20 of them, at 40
	.endr
none	dta 0,0
	:$FFF8-* dta 0
	dta $FF,$E7					; (the region, the program's first page: the BIOS's)
	dta a(nmi),a(start),a(irq)
