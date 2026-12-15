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
; block; for line 0 FRAME_TOP (a sync check, the display list again); for
; the field's last line FRAME_END (a sync check, the keys), which ends in
; FIELD_STUB (RAM): STA VID_FIELD / JMP $D500, the next field's first
; block; QUIT after the fade. The writes to the cart (all of them) are
; made from RAM so that the three bus cycles after each are RAM reads, not the cart's: on a 400/800 the cart
; samples every cycle a fixed delay after RASTIME falls (bus_timing.h),
; and the cart's work for a write must not run into the next cycle it
; answers ($D5xx is decoded late on an 800, too).
;
; It mends itself: VCOUNT is checked once a field in two lines (a slip of a
; line either way shows in one of them), and before VID_START has reached
; the cart its $D5xx block is JMP RESYNC: either way the 6502 waits for the
; frame's end again and restarts the field (VID_START).
;
; No interrupts, no OS: everything is written to the chips directly.
; Design: docs/superpowers/specs/2026-11-29-video-player-design.md

	opt h-f+

DMACTL	= $D400
DLISTL	= $D402
DLISTH	= $D403
WSYNC	= $D40A
VCOUNT	= $D40B
PALREG	= $D014		; GTIA: bits 1-3 are 0 on PAL, 1 on NTSC
NMIEN	= $D40E
HPOSP0	= $D000
SIZEP0	= $D008
GRAFP0	= $D00D
TRIG0	= $D010
TRIG1	= $D011		; (read; GRAFM when written)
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
VID_START	= $D5F2	; write: this field's first block; A is the last line's VCOUNT (130
			; NTSC, 155 PAL): the cart makes fields of 262 or 312 lines from the
			; first one it sees, and starts at the next
VID_FIELD	= $D5F4	; write: the next field's first block

ARMED	= $80		; 1 once no key is down (the key that started us is up)
LASTV	= $81		; VCOUNT in the field's last line: 130 NTSC (line 261), 155 PAL (311)
DLLO	= $82		; the display list's low byte: NTSC's 3 blank lines, or PAL's 6
CLOCK_STUB	= $0600	; STA VID_CLOCK / JMP VID_LINE
START_STUB	= $0606	; STA VID_START / JMP VID_LINE
STOP_STUB	= $060C	; STA VID_STOP, then on into FIELD_STUB
FIELD_STUB	= $060F	; STA VID_FIELD / JMP VID_LINE
QUIT_STUB	= $0615	; STA VID_QUIT, wait for the menu's ROM, JMP COLDSV

; ---- the display list: 24 blank lines, then 192 lines of ANTIC mode F
; (GTIA modes 9 and 11, by PRIOR, line by line): the picture's first line
; is scan line 32 (NTSC; PAL's list starts three blank lines earlier, at
; dlist_pal: scan line 56, the picture in the middle of its 312 lines)
	org $BE10
dlist_pal
	.byte $70,$70,$70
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
	.byte $41
jvb	.byte <dlist,>dlist	; (the cart patches the low byte for PAL)

; (the code follows the display list)
; ---- the OS starts us (CARTCS), after a cold start and after RESET
start
	sei			; (no IRQs, no decimal arithmetic here)
	lda #0
	sta NMIEN
	sta DMACTL
	sta GRACTL
	sta AUDCTL
	sta GRAFM
	sta ARMED
	lda #8			; the console keys readable (speaker bit as the OS keeps it)
	sta CONSOL
	ldx #stubs_end-stubs-1	; the stubs to page 6
cs	lda stubs,x
	sta CLOCK_STUB,x
	dex
	bpl cs
	lda #$10		; volume only, level 0: silent
	ldx #6
au	sta AUDC1,x
	dex
	dex
	bpl au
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
	ldx #130		; the machine: NTSC's last line's VCOUNT and display list...
	ldy #<dlist
	lda PALREG		; (bit 1 is 0 on PAL)
	and #$0E
	bne ntsc
	ldx #155		; ...or PAL's
	ldy #<dlist_pal
ntsc	stx LASTV
	sty DLLO
	jsr setdl
	lda #$22		; normal playfield, display list DMA
	sta DMACTL
	lda #3			; keyboard scanning on (as the OS leaves it)
	sta SKCTL
resync
	ldx LASTV		; line 258 or 259 (NTSC; PAL 308, 309)...
	dex
w1	cpx VCOUNT
	bne w1
	inx			; ...line 260 (310)
w2	cpx VCOUNT
	bne w2
	txa			; (VID_START's data: the last line's VCOUNT, 130 or 155)
	sta WSYNC		; line 261 (311): line 0's block writes in its
	jmp START_STUB	; horizontal blank, before line 0

; ---- once a field, in line 261 (vertical blank): in step? the keys
frame_end
	lda VCOUNT		; line 261: 130 (a line late shows here)
	cmp LASTV
	bne resync
	lda SKSTAT		; bit 2 = 0: a key is down; bit 3 = 0: SHIFT
	and #$0C
	cmp #$0C
	bne held
	lda CONSOL		; bits 0-2 = 0: START, SELECT, OPTION
	and #$07
	cmp #$07
	bne held
	lda TRIG0		; 0: fire, port 1 or 2
	and TRIG1
	beq held
	sta ARMED		; (1)
notyet	jmp FIELD_STUB
held	lda ARMED
	beq notyet
	jmp STOP_STUB

; ---- once a field, in line 0: in step? (a line early shows here), and
; the display list again (should ANTIC ever have lost it)
frame_top
	lda VCOUNT
	bne resync
	jsr setdl
	jmp CLOCK_STUB
setdl	lda DLLO
	sta DLISTL
	lda #>dlist
	sta DLISTH
	rts

; ---- after the fade: screen and sound off, then from RAM: the menu
quit
	lda #0
	sta DMACTL
	sta PRIOR
	ldx #6			; AUDC4, 3, 2, 1 (every other register)
q0	sta AUDC1,x
	dex
	dex
	bpl q0
	ldx #3
q1	sta GRAFP0,x
	dex
	bpl q1
qk	lda SKSTAT		; every key up first: the menu mustn't see it
	and #$0C		; (fire held at its start asks to reset the flash)
	cmp #$0C
	bne qk
	lda CONSOL
	and #$07
	cmp #$07
	bne qk
	lda TRIG0
	and TRIG1
	beq qk
	jmp QUIT_STUB

; copied to CLOCK_STUB at the start: the cart's writes, made from RAM
stubs
	sta VID_CLOCK		; CLOCK_STUB
	jmp VID_LINE
	sta VID_START		; START_STUB
	jmp VID_LINE
	sta VID_STOP		; STOP_STUB (the three bus cycles after it are the next
				; instruction's, in RAM)
	sta VID_FIELD		; FIELD_STUB
	jmp VID_LINE
	sta VID_QUIT		; QUIT_STUB: the cart goes back to the menu's ROM...
qw	lda VID_LINE		; ...which answers $11 at $D500 when it's served:
	cmp #$11		; the OS's cold start reads the cartridge's bytes
	bne qw			; at once
	jmp COLDSV
stubs_end
	.if stubs_end-stubs <> QUIT_STUB-CLOCK_STUB+13
	.error "the stubs' layout"
	.endif

init	= setdl			; (CARTAD: any RTS will do; this one only rewrites the display list pointer)

hpos	.byte 0,20,202,226	; P1 to column 1, P2 from column 77

	org $BFFA
	.word start		; CARTCS
	.byte 0			; a cartridge
	.byte $04		; start it (no disk boot)
	.word init		; CARTAD
