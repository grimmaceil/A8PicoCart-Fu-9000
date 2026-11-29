; A8PicoCart Fu 9000: the video player, the 6502's side.
;
; The cart serves this at $BE10-$BFFF while a video plays (vplayer.h, made
; by tools/mkrom.py), beside the picture at $A000-$BE0F (lines 0-101 at
; $A000, 102-191 at $B000, 40 bytes each). Each scan line's own code is in
; $D5xx: the cart serves a 40-byte block a line there (video.c, vid_block):
;
;   $D500  LDA #prior / LDX #colbk / LDY #audc1 / STA WSYNC
;          STA PRIOR / STX COLBK / STY AUDC1
;          LDA #audc2 / STA AUDC2 / LDA #audc3 / STA AUDC3
;          LDA #audc4 / STA AUDC4 / JMP next
;
; next is CLOCK_STUB (RAM): STA VID_CLOCK / JMP $D500, the next line's
; block; for the field's last line FRAME_END (the keys), which ends in
; FIELD_STUB (RAM): STA VID_FIELD / JMP $D500, the next field's first
; block; for line 0 FRAME_TOP (OPTION) if the video wants it; QUIT after
; the fade. The writes to the cart are made from RAM so that the three bus
; cycles after each are RAM reads, not the cart's: on a 400/800 the cart
; samples every cycle a fixed delay after RASTIME falls (bus_timing.h),
; and the cart's work for a write must not run into the next cycle it
; answers ($D5xx is decoded late on an 800, too).
;
; Every other field the cart can show each row's two lines the other way
; round (the luminance line where the colour line was, with PRIOR and COLBK
; to match): each scan line then shows its row's luminance one field and its
; colour the next. OPTION switches that, if the video says so.
; No interrupts, no OS: everything is written to the chips directly.
; Design: docs/superpowers/specs/2026-11-29-video-player-design.md

	opt h-f+

DMACTL	= $D400
DLISTL	= $D402
DLISTH	= $D403
WSYNC	= $D40A
VCOUNT	= $D40B
NMIEN	= $D40E
HPOSP0	= $D000
SIZEP0	= $D008
GRAFP0	= $D00D
TRIG0	= $D010
GRAFM	= $D011
COLPM0	= $D012
COLBK	= $D01A
PRIOR	= $D01B
GRACTL	= $D01D
CONSOL	= $D01F
AUDC1	= $D201
AUDC2	= $D203
AUDC3	= $D205
AUDC4	= $D207
AUDCTL	= $D208
IRQEN	= $D20E
SKCTL	= $D20F		; (write)
SKSTAT	= $D20F		; (read)
COLDSV	= $E477

VID_LINE	= $D500	; this line's block
VID_QUIT	= $D5DF	; write: back to the menu (the cart serves it from now)
VID_CLOCK	= $D5F0	; write: the next line's block
VID_STOP	= $D5F1	; write: a key: fade the sound, then QUIT
VID_START	= $D5F2	; write: this field's first block
VID_SWAP	= $D5F3	; write: OPTION pressed: the line swap on or off
VID_FIELD	= $D5F4	; write: the next field's first block

ARMED	= $80		; 1 once no key is down (the key that started us is up)
OPTWAS	= $81		; CONSOL's OPTION bit at the last FRAME_TOP (0 = down)
CLOCK_STUB	= $0600	; STA VID_CLOCK / JMP VID_LINE
FIELD_STUB	= $0606	; STA VID_FIELD / JMP VID_LINE
QUIT_STUB	= $0610	; LDA #$FF / STA VID_QUIT / JMP COLDSV

; ---- the display list: 24 blank lines, then 192 lines of ANTIC mode F
; (GTIA modes 9 and 11, by PRIOR, line by line): the picture's first line
; is scan line 32
	org $BE10
dlist
	.byte $70,$70,$70
	.byte $4F,$00,$A0
	.rept 101
	.byte $0F
	.endr
	.byte $4F,$00,$B0	; (the screen counter can't cross $B000)
	.rept 89
	.byte $0F
	.endr
	.byte $41,<dlist,>dlist

	org $BF00
; ---- the OS starts us (CARTCS), after a cold start and after RESET
start
	sei
	cld
	lda #0
	sta NMIEN
	sta IRQEN
	sta DMACTL
	sta GRACTL
	sta AUDCTL
	sta GRAFM
	sta ARMED
	lda CONSOL
	and #$04
	sta OPTWAS
	ldx #stubs_end-stubs-1	; the stubs to page 6
cs	lda stubs,x
	sta CLOCK_STUB,x
	dex
	bpl cs
	lda #$10		; volume only, level 0: silent
	sta AUDC1
	sta AUDC2
	sta AUDC3
	sta AUDC4
	ldx #3			; four players, quad width, black, over the
pl	lda #$FF		; borders and the picture's margin columns
	sta GRAFP0,x
	lda #3
	sta SIZEP0,x
	lda #0
	sta COLPM0,x
	lda hpos,x
	sta HPOSP0,x
	dex
	bpl pl
	lda #<dlist
	sta DLISTL
	lda #>dlist
	sta DLISTH
	lda #$22		; normal playfield, display list DMA
	sta DMACTL
	lda #3			; keyboard scanning on (as the OS leaves it)
	sta SKCTL
w1	lda VCOUNT		; line 258 or 259...
	cmp #129
	bne w1
w2	lda VCOUNT		; ...line 260
	cmp #130
	bne w2
	sta WSYNC		; line 261: line 0's block writes in its
	sta VID_START	; horizontal blank, before line 0
	jmp VID_LINE

; ---- once a field, in line 261 (vertical blank): the keys that stop it
frame_end
	lda SKSTAT		; bit 2 = 0: a key is down
	and #$04
	beq held
	lda CONSOL		; bits 0-1 = 0: START, SELECT
	and #$03
	cmp #$03
	bne held
	lda TRIG0		; 0: fire
	beq held
	lda #1
	sta ARMED
	jmp FIELD_STUB
held
	lda ARMED
	beq notyet
	sta VID_STOP
notyet
	jmp FIELD_STUB

; ---- once a field, in line 0: OPTION pressed (not held) switches the swap
frame_top
	lda CONSOL
	and #$04
	cmp OPTWAS		; C clear: down now, up before
	sta OPTWAS
	bcs ft_same
	sta VID_SWAP
ft_same
	jmp CLOCK_STUB

; ---- after the fade: screen and sound off, then from RAM: the menu
quit
	lda #0
	sta DMACTL
	sta PRIOR
	sta AUDC1
	sta AUDC2
	sta AUDC3
	sta AUDC4
	ldx #3
q1	sta GRAFP0,x
	dex
	bpl q1
	jmp QUIT_STUB

; copied to CLOCK_STUB at the start: the cart's writes, made from RAM
stubs
	sta VID_CLOCK		; CLOCK_STUB
	jmp VID_LINE
	sta VID_FIELD		; FIELD_STUB
	jmp VID_LINE
	.byte 0,0,0,0
	lda #$FF		; QUIT_STUB: the cart serves the menu from the next cycle
	sta VID_QUIT
	jmp COLDSV
stubs_end
	.if stubs_end-stubs <> QUIT_STUB-CLOCK_STUB+8
	.error "the stubs' layout"
	.endif

init	rts

hpos	.byte 0,20,202,226	; P1 to column 1, P2 from column 77

	org $BFFA
	.word start		; CARTCS
	.byte 0			; a cartridge
	.byte $04		; start it (no disk boot)
	.word init		; CARTAD
