; A8PicoCart Fu 9000: what the three RAM players share, byte for byte: vplayer.asm (videos), nplayer.asm (the NES's)
; and cplayer.asm (the colour player: Game Boy, 2600, music) include this once, at their top. The chips' and the
; cart's addresses, the zero page, and three pieces of code as macros, each used once a player, where its bytes
; belong. A macro's labels are its own (MADS); `.def :name` makes the ones a player or tools/mkrom.py names.
; a5player.asm is not one of them: the 6502 runs from the cartridge there, and its zero page is another.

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
TRIG1	= $D011		; (read; GRAFM when written)
GRAFM	= $D011
COLPM0	= $D012
PALREG	= $D014		; GTIA (read): bits 1-3 are 0 on PAL, 1 on NTSC
COLBK	= $D01A
PRIOR	= $D01B
GRACTL	= $D01D
CONSOL	= $D01F
POT0	= $D200		; (read) POT0, POT1 port 1's pins 9, 5; POT2, POT3 port 2's: 0-228 (HRM 5.9, 14.4)
AUDC1	= $D201
AUDC2	= $D203
AUDC3	= $D205
AUDC4	= $D207
AUDCTL	= $D208
KBCODE	= $D209		; (read) the last key's code (SKSTAT bit 2: one is down)
POTGO	= $D20B		; (write) the pots' next scan: SKCTL 3's slow scan, a count a line, 228 lines
SKCTL	= $D20F		; (write)
SKSTAT	= $D20F		; (read)
PORTA	= $D300		; (read) the sticks: port 1 bits 0-3, port 2 4-7, 0 = pushed
COLDSV	= $E477

VID_LINE	= $D500		; the line's record
MARKER	= $D507
VID_QUIT	= $D5DF		; write: back to the menu (also ends the reset sled; to the menu itself: a command)
VID_IN	= $D5E0		; write: the ten inputs as read ($D5E0-$D5E9: vpad.h's RAW_*): PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE, POT0-3
TOKEN_AT	= $D5EB		; 4 bytes the menu keeps (it never writes them itself); the sled and a session don't
VID_IMG	= $D5F0		; write: the image's page (the data) at $D5xx
VID_START	= $D5F2		; write: this field's record 0; A is the machine (MACH)
VID_FIELD	= $D5F4		; write: the next field's record 0 (where a field is two slots: the next slot's)
MARK	= $A8		; +7 while a session runs (not $00, $FF, $D5: a floating bus's likely)
WAIT	= $8A		; +7 of the sign-in page
CMD_NOP	= $0D		; CART_CMD_READER_CLOSE: a menu command that does nothing

LASTV	= $81		; VCOUNT in the field's last line: 130 NTSC ANTIC (line 261), 155 PAL (311)
MACH	= $82		; VID_START's data: bit 0 PAL ANTIC (312 lines), bit 2 NTSC GTIA (its hues)
CNT	= $83		; the loop's pairs left (loop 1's where there are two)
KEYS	= $84		; 0: every key up
RD	= $85		; 20 bytes: the ten registers' addresses, then WR, 20 more: $D5E0-$D5E9 (rz copies zsrc here)
WR	= RD+20
LDR	= $0100		; the loader (the stack page's bottom, as the menu's ResetSled)
RAM	= $0600		; the image, 2 pages

; ---- p_start: the OS starts us (CARTCS), after a cold start and after RESET: the only cart code the 6502 runs
; (~0.25 ms); the loader to RAM, which takes the player from $D5xx (a write to VID_IMG with page n has the cart
; serve the image's page n there). Then init, the header's CARTAD
	.macro p_start
	.def :start
	sei
	cld			; (binary ADC, SBC)
	lda #0
	sta NMIEN
	ldx #ldr_end-ldsrc-1
sl	lda ldsrc,x
	sta LDR,x
	dex
	bpl sl
	jmp LDR
	.def :ldsrc
	org LDR,ldsrc
	ldx #1
	stx VID_IMG		; page 1...
	dex
c1	lda VID_LINE,x
	sta RAM+256,x
	inx
	bne c1
	stx VID_IMG		; ...then page 0 (the cart stays on it: the sign-in page)
	nop
c0	lda VID_LINE,x
	sta RAM,x
	inx
	bne c0
	jmp rinit
ldr_r
	org ldsrc+ldr_r-LDR
	.def :ldr_end
	.def :init
	rts			; CARTAD: the OS calls it before CARTCS
	.endm

; ---- p_machine, in rinit with A = 0. ANTIC makes the frame, GTIA's PAL register says only whose hues (HRM ch. 4,
; "Mixed PAL/NTSC systems"). ANTIC by VCOUNT (HRM 4.10; antic.vhdl): it steps on cycle 111 of the line before;
; NTSC's runs 0-130 and reads 131 only on cycle 111 of line 261, PAL's runs on to 155: after 130 the first value
; not 130 or 131 is 0 on NTSC, 132 on PAL
	.macro p_machine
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
	lda #3			; keyboard scanning on (as the OS leaves it), the pots' slow scan (bit 2 0)
	sta SKCTL
	.endm

; ---- p_menu, gone's end (POKEY silent and the screen off by then, the player's own): every key up, then back to
; the cart and a cold start into the menu
	.macro p_menu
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
; the menu: $11 at $D500 and the 4-byte token kept at TOKEN_AT (a random bus: 1 in 2^40 a round). Else a write to
; $D5DF ends the reset sled (400/800, after the cart's button) or the session (VID_QUIT), and the menu comes next
; (to the menu itself it's a command that does nothing)
	.def :hb
	ldx #3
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
	.endm
