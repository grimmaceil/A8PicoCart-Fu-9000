/*
 The menu's banner, in Atari RAM: the cart sends it when the menu starts
 (CART_CMD_BANNER: A8PicoCart.asm, banner_load). tools/mkbanner.py assembles
 this with what it makes from tools/banner/banner-320x40.png: bitmap.bin, the
 art in ANTIC mode E (160x40, 2 bits a pixel, black background), kernel.asm,
 the DLI's raster kernel that writes COLPF0-2 for each line and within lines
 at counted cycles, and gen.inc; and turns it into the cart's banner.h.
 Everything an NMI runs is here in RAM, never in the cart's space: while the
 cart works on a command it doesn't answer the bus, and the 6502 waits in RAM
 (wait_for_cart). The menu calls BN_ON when the banner is to show (after its
 RAM probe, after an error from a disk's mount, back from the text reader)
 and BN_OFF before anything else has the screen: the reader, and every
 hand-over to a program (disable_pmg), which then finds the OS's display
 list, NMIEN and DLI vector as a cold start leaves them.
 The display: 24 blank lines (a DLI on the last), the banner's 40 mode E
 lines, then rows 5-23 of the OS's GR.0 screen (LMS: SAVMSC + 200). The DLI
 runs all 40 lines (the CPU is the kernel's until the text starts), then
 sets the text's colours and the twinkling star's next shape: player 3 at
 the art's big starburst on the banner's lines 0-13, given back to the
 cursor below them (the kernel's writes on lines 14-16: setup_pmg's
 position, size and colour).
*/
	icl 'banner.inc'
	icl 'gen.inc'			; STAR_HPOS: tools/mkbanner.py, from the art

VDSLST	= $0200
SDLSTL	= $0230
SAVMSC	= $58
RTCLOK3	= $14			; the OS's frame counter, low byte
DLISTL	= $D402
NMIEN	= $D40E
HPOSP3	= $D003
SIZEP3	= $D00B
COLPM3	= $D015
COLPF1	= $D017
COLPF2	= $D018
STAR_DATA = $0B80 + 16		; player 3 (A8PicoCart.asm: PMBuffer $0800, two-line resolution) from the banner's line 0 (scan line 32)
STAR_ROWS = 7			; ... lines 0-13
STAR_STEP = 4			; frames a shape shows

	opt h-
	org BN_BITMAP
	opt f+
	ins 'bitmap.bin'
	.if * <> BN_DLIST
	.error "the bitmap is 1600 bytes"
	.endif
dlist	.byte $70,$70,$F0		; 24 blank lines, a DLI on the last: the kernel
	.byte $4E
	.word BN_BITMAP
	:39 .byte $0E
	.byte $42			; GR.0's rows 5-23
dltext	.word 0
	:18 .byte $02
	.byte $41
	.word dlist
	.if [dlist & $FC00] <> [[* - 1] & $FC00] || * <> BN_ON
	.error "the display list: in one 1K block, 69 bytes"
	.endif
	jmp on
	jmp off

on	lda SDLSTL		; the OS's display list and DLI vector, for off
	sta osdl
	lda SDLSTL+1
	sta osdl+1
	lda VDSLST
	sta osvd
	lda VDSLST+1
	sta osvd+1
	lda #<dli
	sta VDSLST
	lda #>dli
	sta VDSLST+1
	clc			; the text: the OS's screen from its row 5
	lda SAVMSC
	adc #<200
	sta dltext
	lda SAVMSC+1
	adc #0
	sta dltext+1
	lda #$C0		; DLIs on (the OS's display list has none), and the VBI
	sta NMIEN
	lda #<dlist
	ldx #>dlist
	bne setdl		; (always)
off	jsr osdisp		; the OS's display list from the next frame on, then
	lda #$40		; (still in the vertical blank: no DLI on the way) the
	sta NMIEN		; VBI alone, and the OS's DLI vector
	lda osvd
	sta VDSLST
	lda osvd+1
	sta VDSLST+1
	rts
osdisp	lda osdl
	ldx osdl+1
; display list A/X from the next frame: written in the vertical blank, after
; the OS's copy of SDLSTL, to ANTIC too (whole: never half an address)
setdl	ldy RTCLOK3
@	cpy RTCLOK3
	beq @-
	sta SDLSTL
	sta DLISTL
	stx SDLSTL+1
	stx DLISTL+1
	rts

; the kernel: the DLI on scan line 31, from the OS's NMI handler (cycle 28-36)
dli	pha
	txa
	pha
	tya
	pha
	lda #STAR_HPOS		; player 3 is the star on lines 0-13
	sta HPOSP3
	lda #0
	sta SIZEP3
	lda starc
	sta COLPM3
	icl 'kernel.asm'	; line 0's colours (in this blank line), then lines 0-39, each to its STA WSYNC
	lda #BN_TEXT		; the text's colours, as the OS's shadows (COLOR1, COLOR2)
	sta COLPF1
	lda #0
	sta COLPF2
	dec stt			; the star: a new shape every STAR_STEP frames
	bne @+
	lda #STAR_STEP
	sta stt
	lda stf
	sec
	sbc #8
	bcs set
	lda #[.len star] - 8
set	sta stf
	tax
	lda star,x
	sta starc
@	ldx stf			; this one into player 3 every frame (the cursor's
	ldy #0			; clearing wipes it)
@	lda star+1,x
	sta STAR_DATA,y
	inx
	iny
	cpy #STAR_ROWS
	bne @-
	pla
	tay
	pla
	tax
	pla
	rti

; the star's steps, last to first: its colour, then its rows (two lines each,
; bit 4 the starburst's middle); the art's own starburst shows through
.local	star
	.byte $0A, $00,$00,$10,$00,$00,$00,$00	; a glint
	.byte $0C, $00,$10,$38,$10,$00,$00,$00	; a small cross
	.byte $0F, $10,$38,$FE,$38,$10,$00,$00	; the flash
	.byte $0C, $00,$10,$38,$10,$00,$00,$00
	.byte $0A, $00,$00,$10,$00,$00,$00,$00
	.byte $00, $00,$00,$00,$00,$00,$00,$00	; a rest
	.byte $00, $00,$00,$00,$00,$00,$00,$00
	.byte $00, $00,$00,$00,$00,$00,$00,$00
	.byte $00, $00,$00,$00,$00,$00,$00,$00
.endl
starc	.byte 0			; this shape's colour (the DLI's first writes)
stf	.byte 0			; its offset in star
stt	.byte 1			; frames to the next
osdl	.word 0
osvd	.word 0
