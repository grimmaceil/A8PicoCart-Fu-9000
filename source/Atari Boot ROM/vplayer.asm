; A8PicoCart Fu 9000: the video player, the 6502's side (v0.3.8: in RAM).
;
; The 6502 runs only from RAM while a video plays and reads the cart as data,
; never as code: the cart's button (the Pico off the bus, a floating bus)
; can't jam it. ANTIC still takes the display list ($BE10) and the picture
; ($A000-$BE0F: lines 0-101 at $A000, 102-191 at $B000) from the window.
;
; The cart serves an 8-byte record a scan line at $D500-$D507 (video.c,
; vid_build_field) and goes to the next when it sees the 6502's write to
; WSYNC on the bus (A0-A12 $140A, R/W low, no CCTL/S4/S5: core 1 sees every
; bus cycle). Record k:
;   +0 PRIOR k  +1 COLBK k  +2 AUDC1 k        read before STA WSYNC
;   +3 AUDC2 k-1  +4 AUDC3 k-1  +5 AUDC4 k-1  after it (the next record's)
;   +7 MARK while a video plays (the fade field's record LN: 0, the end)
; A field is records 0-LN (LN = 262 or 312, ANTIC's lines); VID_FIELD takes
; the cart to the next field's record 0, VID_START to this field's. Step k
; reads line k's in line k-1, STA WSYNC, then PRIOR, COLBK, AUDC1 at cycles
; 108, 112, 116 (the old blocks' cycles), AUDC2-4 after. The marker is read
; every second line: missing (the cart's button, or the fade's end), POKEY
; silent at once (a click), the screen off, then the menu (gone).
;
; The player reaches RAM through $D5xx: a write to VID_IMG ($D5F0) with page
; n has the cart serve the image's page n at $D500-$D5FF (the address's low
; 8 bits). The loader takes page 1 then page 0, so the cart is left on page
; 0, the sign-in page: +7 WAIT (no field ready yet: VID_START again a field
; later) and 'A8PC' at $D5FC (the menu's reboot stub waits for 'A8' there).
; All the cart writes are made from RAM: the next 3 bus cycles aren't the
; cart's (core 1's time for its work; a 400/800's cart samples every cycle a
; fixed delay after RASTIME falls: bus_timing.h).
;
; No interrupts, no OS: everything is written to the chips directly.
; Design: docs/superpowers/specs/2026-12-19-video-player-ram-design.md

	opt h-f+
	icl 'player.inc'	; what the three players share: the chips, the cart's registers, the zero page; p_start, p_machine, p_menu

VID_STOP	= $D5F1		; write: a key: the cart fades a field, whose last record has no marker
ARMED	= $80		; 1 once every key is up (the key that started us is up)

; ---- the display list: 24 blank lines, then 192 lines of ANTIC mode F
; (GTIA modes 9 and 11, by PRIOR, line by line): the picture is scan lines
; 32-223 on both standards, where the OS has its screen (HRM ch. 6)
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

	p_start			; from the OS (CARTCS): the loader to RAM, which takes the player from $D5xx; init (player.inc)
	.if * > $BFFA
	.error "over the header"
	.endif
	org $BFFA
	.word start		; CARTCS
	.byte 0			; a cartridge
	.byte $04		; start it (no disk boot)
	.word init		; CARTAD

; ---- the image: 2 pages at $0600 (the cart keeps them apart: tools/mkrom.py
; cuts them out of the file, where they follow the window's bytes)
img
	org RAM,img
hpos	.byte 0,20,202,226	; P1 to column 1, P2 from column 77; the hand-back's token
	.byte 0,0,0
	.byte WAIT		; +7: the sign-in page's
gone2	jmp gone

; ---- the loop: steps 1 to LN-4, two a pass (CNT = LASTV - 1: 129 NTSC, 154
; PAL), 60 cycles each of the 64 a mode F line leaves (62 on the LMS lines)
loop
stepa	lda VID_LINE		; the line's record: PRIOR, COLBK, AUDC1
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC		; the cart: the next record
	sta PRIOR		; cycles 108, 112, 116: as the old blocks'
	stx COLBK
	sty AUDC1
	lda VID_LINE+3		; the next record's AUDC2-4: this line's
	sta AUDC2
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	lda MARKER		; every second line: still a video?
	cmp #MARK
	bne gone2
stepb	lda VID_LINE
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC
	sta PRIOR
	stx COLBK
	sty AUDC1
	lda VID_LINE+3
	sta AUDC2
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	dec CNT
	bne loop
; the field's end, blank lines LN-4 to 0 (step(): a line each). LN-4: the keys
	lda SKSTAT		; bits 2, 3: 0 = a key, SHIFT
	ora #$F3
	sta KEYS
	lda TRIG0		; 0: fire, port 1 or 2
	and TRIG1
	lsr @			; C: no fire
	lda CONSOL		; bits 0-2: 0 = START, SELECT, OPTION
	ora #$F8
	and KEYS		; $FF: no key
	adc #0			; 0: no key, no fire
	sta KEYS
	jsr step		; LN-3
	lda MARKER
	cmp #MARK
	beq *+5
	jmp gone
	lda KEYS
	bne down
	lda #1
	sta ARMED		; every key up: a key from now stops the video
	bne up
down	lda ARMED
	beq up
	sta VID_STOP
up	jsr step		; LN-2
	jsr step		; LN-1
	lda MARKER		; line LN-1: the fade's end (or the cart gone)?
	cmp #MARK
	beq *+5
	jmp gone
	lda VCOUNT		; a line late? (130/155 here; the 6502 counts its own lines: never early)
	cmp LASTV
	bne resync
	sta VID_FIELD		; the cart: the next field's record 0
s0	jsr step		; 0
	lda #$22		; line 0 (blank): normal playfield, display list DMA (off
	sta DMACTL		; until the first field: a black screen while the cart gets
	lda #<dlist		; ready), the list again (the 800XL needed it to start)
	sta DLISTL
	lda #>dlist
	sta DLISTH
	ldx LASTV
	dex
	stx CNT
	jmp loop

; ---- in step with the beam (VCOUNT; HRM 4.10): VID_START at the end of
; line LN-2, step 0's WSYNC in LN-1
resync	ldx LASTV		; VCOUNT 129 (154)...
	dex
w1	cpx VCOUNT
	bne w1
	inx			; ...130 (155): from cycle 111 of line 259 (309)
w2	cpx VCOUNT
	bne w2
	lda MACH		; (VID_START's data)
	sta WSYNC		; in line 260 (310)
	sta VID_START
	lda MARKER		; (this instruction's 3 fetches: the cart's time for the write)
	cmp #MARK
	beq s0
	cmp #WAIT		; the cart had no field ready: again
	beq resync
	jmp gone
p0_end
	.if p0_end > RAM+$FC
	.error "page 0's code runs into 'A8PC'"
	.endif
	org RAM+$FC,img+$FC
	.byte 'A8PC'		; $D5FC on the sign-in page: the menu's reboot stub waits for 'A8'

; ---- page 1
	org RAM+$100,img+$100
; the chips and the machine, from RAM
rinit	lda #0
	sta GRACTL
	sta AUDCTL
	sta GRAFM
	sta ARMED
	lda #8			; the console keys readable (speaker bit as the OS keeps it)
	sta CONSOL
	lda #$10		; volume only, level 0: silent
	ldx #6
au	sta AUDC1,x
	dex
	dex
	bpl au
	ldx #3			; four players, quad width, black, over the borders and
pl	lda #$FF		; the picture's margin columns
	sta GRAFP0,x
	sta SIZEP0,x		; (quad: its bits 0-1, GTIA ignores 2-7)
	lda #0
	sta COLPM0,x
	lda hpos,x
	sta HPOSP0,x
	dex
	bpl pl
	p_machine		; (A = 0) DMA off in the blank; LASTV and MACH: ANTIC's and GTIA's standard; the keyboard scan on (player.inc)
	jmp resync

; ---- gone (the cart's button, or the video's end): POKEY silent at once (a
; click) and never written again, the screen off, every key up, then back
; to the cart and a cold start into the menu
gone	lda #$10
	sta AUDC1
	sta AUDC2
	sta AUDC3
	sta AUDC4
	lda #0
	sta DMACTL
	sta PRIOR
	ldx #3
q1	sta GRAFP0,x
	dex
	bpl q1
	p_menu			; every key up, then the menu: the token, the cold start (player.inc)

; one scan line (the field's end's): as the loop's
step	lda VID_LINE
	ldx VID_LINE+1
	ldy VID_LINE+2
	sta WSYNC
	sta PRIOR
	stx COLBK
	sty AUDC1
	lda VID_LINE+3
	sta AUDC2
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	rts
ram_end
	.if ram_end > RAM+512
	.error "the image is over 2 pages"
	.endif
	org img+ram_end-RAM
	.ds RAM+512-ram_end	; (the image: 2 whole pages)
