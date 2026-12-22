; A8PicoNES: the NES player, the 6502's side. A copy of vplayer.asm (the
; cart's video player, v0.3.8, which videos keep) with three changes, for a
; NES session's HIP grey (GTIA 9 one field, GTIA 10 the next) and its pads:
;  - rinit: no margin-mask players (GRAFP0-3 0, no SIZEP/HPOSP writes: under
;    GTIA 10 they would show as grey bars), and GTIA 10's colour registers
;    COLPM0-3 and COLPF0-3 ($D012-$D019) set once to $00,$02,...,$0E: field
;    B's code c (0-7) a pixel is luminance 2c; COLBK, the ninth, 0 there too
;    (a NES field's every line has 0). 23 bytes for the 24 of vplayer's
;    loop. The hpos bytes stay: the hand-back's token.
;  - PRIOR once a field (v0.0.13, the cycle notes' option 6): a NES field has
;    one PRIOR on all its picture lines ($41 field A, $81 field B: core 0's
;    vid_build_field), so the steps write AUDC1-4 only, 44 cycles a line of
;    the 64 a mode F line leaves (vplayer's 60: 16 back, 20 free a line, 18
;    on the LMS lines), and after step 0 the player takes the field's from
;    the cart, record 32's +0 ($D5F8 then: the cart serves 256 bytes from
;    record 1), in blank line 0. From the cart, not a 6502 toggle: an
;    underrun replays a field (its window and records) and its PRIOR with it,
;    and a resync's VID_START comes back through s0. The blank lines (0-31,
;    224-261) run under the field's PRIOR too: $81 in a GTIA 10 field, where
;    the records' (video.c) say $41; black either way (COLBK and COLPM0 $00).
;    AUDC1 is written at cycle 108 (vplayer's 116), AUDC2-4 8 cycles sooner.
;  - no key stop (no ARMED, no VID_STOP): every key is a NES button here, and
;    the Pico decides what ends a session. In its place, at the field's end,
;    in blank lines LN-4 and LN-3, PORTA, TRIG0, TRIG1, CONSOL, SKSTAT and
;    KBCODE raw to $D5F8-$D5FD (VID_IN), once a field; the Pico makes the
;    two pads, the pause and the end of them (nes_video.c). Three loads and
;    stores a line, 24 cycles, where the key test took 33 (LN-4) and up to
;    15 (LN-3): the two lines' WSYNC writes at cycles 72 and 80 (counted;
;    88 and 96 with PRIOR and COLBK in the step), before 104.
;  - nothing else: the loop (at vplayer's address), step, resync, the loader,
;    the display list and the hand-back are vplayer's code but for the above
;    (the addresses after the changes moved; $BE10-$BFFF byte for byte).
; Design: docs/superpowers/specs/2026-12-19-nes-grey-first-build-design.md;
; option 6: docs/superpowers/specs/2026-12-21-nes-cycle-budget-notes.md
;
; vplayer.asm's notes, true here but for PRIOR and COLBK (above):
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

DMACTL	= $D400
DLISTL	= $D402
DLISTH	= $D403
WSYNC	= $D40A
VCOUNT	= $D40B
PALREG	= $D014		; GTIA: bits 1-3 are 0 on PAL, 1 on NTSC
NMIEN	= $D40E
GRAFP0	= $D00D
TRIG0	= $D010
TRIG1	= $D011		; (read; GRAFM when written)
GRAFM	= $D011
COLPM0	= $D012
COLBK	= $D01A
PRIOR	= $D01B
GRACTL	= $D01D
CONSOL	= $D01F
PORTA	= $D300		; (read) the sticks: player 1 bits 0-3, player 2 4-7, 0 = pushed
AUDC1	= $D201
AUDC2	= $D203
AUDC3	= $D205
AUDC4	= $D207
AUDCTL	= $D208
KBCODE	= $D209		; (read) the last key's code (SKSTAT bit 2: one is down)
SKCTL	= $D20F		; (write)
SKSTAT	= $D20F		; (read)
COLDSV	= $E477

VID_LINE	= $D500		; the line's record
MARKER	= $D507
VID_QUIT	= $D5DF		; write: back to the menu (also ends the reset sled; to the menu itself: a command)
VID_IMG	= $D5F0		; write: the image's page (the data) at $D5xx
VID_START	= $D5F2		; write: this field's record 0; A is the machine (MACH)
VID_FIELD	= $D5F4		; write: the next field's record 0
VID_IN	= $D5F8		; write: PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE as read ($D5F8-$D5FD)
TOKEN_AT	= $D5EB		; 4 bytes the menu keeps (it never writes them itself); the sled and the video don't
MARK	= $A8		; +7 while a video plays (not $00, $FF, $D5: a floating bus's likely)
WAIT	= $8A		; +7 of the sign-in page
CMD_NOP	= $0D		; CART_CMD_READER_CLOSE: a menu command that does nothing

LASTV	= $81		; VCOUNT in the field's last line: 130 NTSC ANTIC (line 261), 155 PAL (311)
MACH	= $82		; VID_START's data: bit 0 PAL ANTIC (312 lines), bit 2 NTSC GTIA (its hues)
CNT	= $83		; the loop's pairs left
KEYS	= $84		; 0: every key up (gone's wait)
RAM	= $0600		; the image, 2 pages
LDR	= $0100		; the loader (the stack page's bottom, as the menu's ResetSled)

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

; ---- the OS starts us (CARTCS), after a cold start and after RESET: the
; only cart code the 6502 runs (~0.25 ms); the loader to RAM, which takes
; the player from $D5xx
start	sei
	cld			; (binary ADC: the keys)
	lda #0
	sta NMIEN
	ldx #ldr_end-ldsrc-1
sl	lda ldsrc,x
	sta LDR,x
	dex
	bpl sl
	jmp LDR
ldsrc
	org LDR,ldsrc
	ldx #1
	stx VID_IMG		; page 1...
	dex
c1	lda VID_LINE,x
	sta RAM+256,x
	inx
	bne c1
	stx VID_IMG		; ...then page 0 (the cart stays on it)
	nop
c0	lda VID_LINE,x
	sta RAM,x
	inx
	bne c0
	jmp rinit
ldr_r
	org ldsrc+ldr_r-LDR
ldr_end

init	rts			; CARTAD: the OS calls it before CARTCS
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
hpos	.byte 0,20,202,226	; (vplayer's player positions) the hand-back's token
	.byte 0,0,0
	.byte WAIT		; +7: the sign-in page's
gone2	jmp gone

; ---- the loop: steps 1 to LN-4, two a pass (CNT = LASTV - 1: 129 NTSC, 154
; PAL), 44 cycles each of the 64 a mode F line leaves (62 on the LMS lines):
; ldy 4, sta WSYNC 4, sty 4, three lda/sta 24, then stepa's marker test
; (lda 4, cmp 2, bne 2) or stepb's count (dec zp 5, bne 3). Its cart reads:
; +2 before the WSYNC write, +3 at cycle 112 (7 bus cycles after it, RAM's
; and POKEY's), +4, +5
loop
stepa	ldy VID_LINE+2		; the line's record: AUDC1
	sta WSYNC		; the cart: the next record
	sty AUDC1		; cycle 108
	lda VID_LINE+3		; the next record's AUDC2-4: this line's
	sta AUDC2
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	lda MARKER		; every second line: still a video?
	cmp #MARK
	bne gone2
stepb	ldy VID_LINE+2
	sta WSYNC
	sty AUDC1
	lda VID_LINE+3
	sta AUDC2
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	dec CNT
	bne loop
; the field's end, blank lines LN-4 to 0 (step(): a line each). LN-4 and
; LN-3: the inputs, raw (each write from RAM, the next 3 bus cycles RAM's:
; core 1's time)
	lda PORTA
	sta VID_IN
	lda TRIG0		; 0: fire, port 1
	sta VID_IN+1
	lda TRIG1		; port 2
	sta VID_IN+2
	jsr step		; LN-3
	lda MARKER
	cmp #MARK
	beq *+5
	jmp gone
	lda CONSOL		; bits 0-2: 0 = START, SELECT, OPTION
	sta VID_IN+3
	lda SKSTAT		; bits 2, 3: 0 = a key, SHIFT
	sta VID_IN+4
	lda KBCODE
	sta VID_IN+5
	jsr step		; LN-2
	jsr step		; LN-1
	lda MARKER		; line LN-1: the fade's end (or the cart gone)?
	cmp #MARK
	beq *+5
	jmp gone
	lda VCOUNT		; a line late? (130/155 here; the 6502 counts its own lines: never early)
	cmp LASTV
	bne resync
	sta VID_FIELD		; the cart: the next field's record 0
s0	jsr step		; 0 (its WSYNC took the cart to record 1)
	lda VID_LINE+$F8	; record 32's +0, 31 records on: the first picture line's PRIOR,
	sta PRIOR		; the field's, for all its lines; cycle ~35 of line 0 (blank)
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
	sta COLBK		; (once: the steps don't write it)
	lda #8			; the console keys readable (speaker bit as the OS keeps it)
	sta CONSOL
	lda #$10		; volume only, level 0: silent
	ldx #6
au	sta AUDC1,x
	dex
	dex
	bpl au
	lda #0			; no players
	ldx #3
g	sta GRAFP0,x
	dex
	bpl g
	ldx #7			; COLPM0-3, COLPF0-3: $00,$02,...,$0E (GTIA 10's codes 0-7)
c	txa
	asl @
	sta COLPM0,x
	dex
	bpl c			; (out with A = 0: DMA off below)
; The machine: ANTIC makes the frame, GTIA's PAL register says only whose
; hues (HRM ch. 4, "Mixed PAL/NTSC systems"). ANTIC by VCOUNT (HRM 4.10;
; antic.vhdl): it steps on cycle 111 of the line before; NTSC's runs 0-130
; and reads 131 only on cycle 111 of line 261, PAL's runs on to 155: after
; 130 the first value not 130 or 131 is 0 on NTSC, 132 on PAL
	ldx #130
m1	cpx VCOUNT		; line 260 (both)
	bne m1
	sta DMACTL		; DMA off (A = 0) in vertical blank, where ANTIC's last instruction
			; is the OS list's JVB (HRM ch. 6, "Opening the vertical border")
m2	lda VCOUNT
	lsr @			; (130, 131: 65)
	cmp #65
	beq m2			; out with 0 or 66: C = PAL ANTIC
	bcc nt
	ldx #155
nt	stx LASTV
	lda PALREG		; GTIA: bit 1 is 1 on NTSC, 0 on PAL
	and #2
	rol @			; bit 2: NTSC GTIA; bit 0: C
	sta MACH
	lda #3			; keyboard scanning on (as the OS leaves it)
	sta SKCTL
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
qk	lda SKSTAT		; every key up first: the menu mustn't see it
	ora #$F3		; (fire held at its start asks to reset the flash)
	sta KEYS
	lda TRIG0
	and TRIG1
	lsr @
	lda CONSOL
	ora #$F8
	and KEYS
	adc #0
	bne qk
; the menu: $11 at $D500 and the 4-byte token kept at TOKEN_AT (a random bus:
; 1 in 2^40 a round). Else a write to $D5DF ends the reset sled (400/800,
; after the cart's button) or the video (VID_QUIT), and the menu comes next
; (to the menu itself it's a command that does nothing)
hb	ldx #3
ht	lda hpos,x
	sta TOKEN_AT,x
	dex
	bpl ht
	jsr field
	lda VID_LINE
	cmp #$11
	bne hq
	ldx #3
hc	lda TOKEN_AT,x
	cmp hpos,x
	bne hq
	dex
	bpl hc
	jmp COLDSV
hq	lda #CMD_NOP
	sta VID_QUIT
	jsr field
	jmp hb
field	lda VCOUNT		; a field: line 0...
	bne field
f2	lda VCOUNT		; ...to line 2
	beq f2
	rts

; one scan line (the field's end's): as the loop's
step	ldy VID_LINE+2
	sta WSYNC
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
