; The ANTIC test cartridge (tests/mkbigtest.py --antic: BIGANTIC<type>.CAR):
; what sf2's (Street Fighter II, Flash MegaCart 4 MB) text screens do and no
; other test does: ANTIC fetches a screen's rows AND its character set from
; the cartridge ($8000-$9FFF), in ANTIC mode 4. A program can't read what
; ANTIC read, so GTIA's collisions tell it.
;
; Four blocks of four rows show the same picture: five bars (red, green,
; blue, red, green: COLPF0, 1, 2), four characters wide, with gaps of four
; characters between and after them:
;   block 1: the rows from the cartridge ($8100), the set from the cartridge ($9000)
;   block 2: the rows from the cartridge,         the set from RAM
;   block 3: the rows from RAM,                   the set from the cartridge
;   block 4: the rows from RAM,                   the set from RAM (the control)
; (the RAM's are copies the 6502 made at the start, each byte read twice:
; the two digits at the second line's end count bytes that differed).
; Over the five gaps stand the four players and two missiles, black, behind
; the playfield, from top to bottom (GRAFP/GRAFM, no DMA). The gaps'
; characters ($00, $40) are empty and EVERY other character of the set but
; the bars' ($15, $2A) is solid, so a wrong row byte in a gap, or a wrong
; byte of the set for a gap's character, puts playfield under a player: a
; collision (half of all cells are watched; a wrong byte in a bar shows as
; a hole or a wrong colour and isn't counted). The DLI before each block
; clears the collisions (HITCLR), the one after it (block 4: the vertical
; blank) reads them: a block with any in a frame counts 1.
;
; The top four lines: a mode each, the one running marked >, and its four
; blocks' counts (hex: frames with a collision, since the start):
;   >0 BUFFER 6502 RAM 0000 0000 0000 0000pp     pp: passes (all four modes)
;    1 FLASH  6502 RAM 0000 0000 0000 0000cc     cc: copy bytes that differed
;    2 BUFFER 6502 CRT ...
;    3 FLASH  6502 CRT ...
; BUFFER: the bank never changes: the cart serves it from its RAM buffer.
; FLASH: as sf2: the bank is switched away and back in every vertical blank
; and before every block: the cart has to fetch every byte from its flash.
; 6502 CRT: the 6502 calls into the cartridge all the time (JSR $A000).
; The mode changes every 512 frames (8.5 s). Block 4's count must stay 0000
; (nothing of it is the cartridge's); a count in block 2 and not 3: ANTIC
; reads the cartridge's rows wrong; in 3 and not 2: its character set.
;
; It runs from RAM at $2000, the OS's interrupt handlers in use (VVBLKI,
; VDSLST). Set by mkbigtest.py: HOME (the bank it shows: the type's bank at
; power-on; mkbigtest.py puts the rows and the set there), OTHER (the bank
; it switches to and away from at once).

	opt h-
	org $2000

ROWS	= $8100		; the cartridge's: 4 rows of 40
SET	= $9000		; ... and its 1K character set
RSET	= $3000		; the RAM's copies
RROWS	= $3400

ptr	= $80
dst	= $82
pass	= $86
errs	= $88		; copy bytes that read differently twice
frame	= $90		; frames, 16 bits
mode	= $92
dlix	= $93		; the next DLI's number = the block just shown
sava	= $94
savx	= $95
cnt	= $a0		; 4 modes x 4 blocks, 16 bits each

start	sei
	cld
	lda #0
	sta $d40e	; NMIEN
	sta $d20e	; IRQEN
	sta $d400	; DMACTL
	ldx #$3f
clr	sta $80,x
	dex
	bpl clr
	lda #>SET	; the copies: the set's 1K, the rows' page
	ldx #>RSET
	ldy #4
	jsr copy
	lda #>ROWS
	ldx #>RROWS
	ldy #1
	jsr copy
	ldx #$1d	; GTIA: the players and missiles over the gaps
g1	lda gtia,x
	sta $d000,x
	dex
	bpl g1
	lda #<dli
	sta $200	; VDSLST
	lda #>dli
	sta $201
	lda #<vbi
	sta $222	; VVBLKI
	lda #>vbi
	sta $223
	lda #<dlist
	sta $d402
	lda #>dlist
	sta $d403
	lda #$22
	sta $d400	; DMACTL: the display on
	lda #$c0
	sta $d40e	; NMIEN: DLI and VBI
; for ever: the marker, the running mode's counts, the passes and the copy's count
loop	ldx #3
m1	jsr line
	ldy #0
	tya
	cpx mode
	bne m2
	lda #$1e	; >
m2	sta (ptr),y
	dex
	bpl m1
	ldx mode
	jsr line
	txa
	asl @
	asl @
	asl @
	tax
	ldy #19
m3	lda cnt+1,x
	jsr hex2
	lda cnt,x
	jsr hex2
	iny
	inx
	inx
	cpy #39
	bcc m3
	ldx #0
	jsr line
	ldy #38
	lda pass
	jsr hex2
	ldx #1
	jsr line
	ldy #38
	lda errs
	jsr hex2
	lda mode
	and #2
	beq loop
	jsr $a000	; the 6502 in the cartridge: LDA #bank / RTS
	jmp loop

; ptr = the top lines' line X
line	lda rlo,x
	sta ptr
	lda rhi,x
	sta ptr+1
	rts
rlo	dta <scr,<(scr+40),<(scr+80),<(scr+120)
rhi	dta >scr,>(scr+40),>(scr+80),>(scr+120)

; A as two hex digits at (ptr),Y; Y past them
hex2	pha
	lsr @
	lsr @
	lsr @
	lsr @
	jsr digit
	pla
	and #$0f
digit	cmp #10
	bcc d2
	adc #$16	; A-F: screen codes $21-$26 (the carry is set)
	bne d3
d2	adc #$10	; 0-9: $10-$19
d3	sta (ptr),y
	iny
	rts

; Y pages from the cartridge's page A to the RAM's page X, each byte read twice
copy	sta dst+3
	stx dst+1
	lda #0
	sta dst+2
	sta dst
	tax
c1	lda (dst+2,x)
	cmp (dst+2,x)
	beq c3
	inc errs
c3	sta (dst,x)
	inc dst+2
	inc dst
	bne c1
	inc dst+3
	inc dst+1
	dey
	bne c1
	rts

; the block just shown (dlix: 1-4; 0: the top lines, not counted): a player or missile met playfield: its count;
; and the collisions cleared for the next
collect	lda $d000	; M0PF
	ora $d001	; M1PF
	ora $d004	; P0PF-P3PF
	ora $d005
	ora $d006
	ora $d007
	sta $d01e	; HITCLR
	beq co9
	lda dlix
	beq co9
	lda mode
	asl @
	asl @
	adc dlix
	asl @
	tax
	inc cnt-2,x
	bne co9
	inc cnt-1,x
co9	rts

; the bank away and back (the modes with FLASH)
switch	lda mode
	lsr @
	bcc s9
	lda #OTHER
	sta $d500
	lda #HOME
	sta $d500
s9	rts

; the vertical blank: block 4's collisions, the top lines' set, the frame, the mode
vbi	jsr collect
	lda #0
	sta dlix
	lda #$e0
	sta $d409	; CHBASE: the OS's
	inc frame
	bne v1
	inc frame+1
	lda frame+1
	lsr @
	bcs v1
	inc mode
	lda mode
	and #3
	sta mode
	bne v1
	inc pass
v1	jsr switch
	jmp $e462	; XITVBV

; on the seventh of the eight blank lines before a block ($e0,$00: the DLI, its switch and CHBASE's store, ~110
; cycles from the line's cycle 8 with the switch, end in the blank lines; v2 had it on the eighth: WSYNC then came
; in the block's first line and CHBASE after that line's fetches: block 1's top line in the OS's set, Altirra too):
; the collisions of the block before, this one's set
dli	sta sava
	stx savx
	jsr collect
	jsr switch	; (in the blank line: ANTIC fetches nothing of the cartridge's there)
	ldx dlix
	lda chtab,x
	sta $d40a	; WSYNC
	sta $d409	; CHBASE
	inc dlix
	ldx savx
	lda sava
	rti
chtab	dta >SET,>RSET,>SET,>RSET

; GTIA, $D000-$D01D: the players (16 colour clocks wide) at the first four gaps, missiles 0 and 1 (8 wide) at the
; fifth; all black, behind the playfield
gtia	dta 64,96,128,160,192,200,0,0	; HPOSP0-3, HPOSM0-3
	dta 1,1,1,1,$0f			; SIZEP0-3, SIZEM
	dta $ff,$ff,$ff,$ff,$0f		; GRAFP0-3, GRAFM
	dta 0,0,0,0			; COLPM0-3
	dta $34,$ca,$84,$0e,0		; COLPF0-3, COLBK
	dta 4,0,0			; PRIOR, VDELAY, GRACTL

dlist	dta $70,$70
	dta $42,a(scr),$02,$02,$02
	dta $e0,$00
	dta $44,a(ROWS),$04,$04,$04
	dta $e0,$00
	dta $44,a(ROWS),$04,$04,$04
	dta $e0,$00
	dta $44,a(RROWS),$04,$04,$04
	dta $e0,$00
	dta $44,a(RROWS),$04,$04,$04
	dta $41,a(dlist)

;            0123456789012345678901234567890123456789
scr	dta d' 0 BUFFER 6502 RAM 0000 0000 0000 0000  '
	dta d' 1 FLASH  6502 RAM 0000 0000 0000 0000  '
	dta d' 2 BUFFER 6502 CRT 0000 0000 0000 0000  '
	dta d' 3 FLASH  6502 CRT 0000 0000 0000 0000  '
	.if * - scr <> 160
	.error "the top lines are four of 40"
	.endif
prgend
	.if prgend > $27a0
	.error "the program is longer than its room in the cartridge"
	.endif
