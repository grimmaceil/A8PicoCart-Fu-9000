; A8PicoCart: the Atari 5200's player, the 6502's side (docs/superpowers/specs/2026-12-26-atari5200-design.md): $BC00-$BDFF, the same in every field.
; The 6502 runs FROM the cartridge here, as in no other player: the field's stream at $BE00/$BF00 is its program (a5200/a52.c), $BFC0-$BFFF the fixed
; end: the slide, the wait for line 0 at $BFEE, the header, whose both vectors are START.
; tools/mkrom.py makes a5player.h of it.

	opt h-f+

DMACTL	= $D400
DLISTL	= $D402
DLISTH	= $D403
PMBASE	= $D407
VCOUNT	= $D40B
NMIEN	= $D40E
GRAFP0	= $D00D
TRIG0	= $D010
TRIG1	= $D011
COLBK	= $D01A
PRIOR	= $D01B
VDELAY	= $D01C
CONSOL	= $D01F
AUDC1	= $D201
IRQEN	= $D20E
SKCTL	= $D20F		; (read: SKSTAT)
PORTB	= $D301
COLDSV	= $E477

A5_QUIT	= $D5DF		; write: back to the menu (the menu's own: a command, CMD_NOP)
A5_GO	= $D5EA		; write, not 0: every register once more in the next field (the start, a RESET); at the first, START's JMP fill becomes JMP go
A5_RD	= $D5EF		; write: the cartridge off the bus ($8000-$BFFF the RAM's), the next write: on again
TOKEN_AT = $D5EB		; 4 bytes the menu keeps (it never writes them itself); the sled and a session don't
CMD_NOP	= $0D
FIX	= $BFEE		; the wait for line 0
P	= $80		; the filler's pointer
KEYS	= $82
RAM	= $0600

	org $BC00
; from the OS (the header's init: before the screen is opened), cold and after RESET. It doesn't return
start	sei
	cld
	lda #0
	sta NMIEN
	sta IRQEN
	sta DMACTL
	lda PORTB		; an XL's BASIC out of the RAM's way (a 400/800: port 4's data, inputs)
	ora #2
	sta PORTB
	ldx #ram_end-RAM-1
s1	lda src,x
	sta RAM,x
	dex
	bne s1
	lda src
	sta RAM
	jmp fill		; (once a session: at the first A5_GO core 0 makes these 3 bytes JMP go, a52_open.c: the RAM is filled, and a RESET keeps the cartridge on the bus)
go	ldx #$FF
	txs
	inx
	stx DLISTL		; what a field's stream leaves alone: the list and the players' page, always the window's start
	stx VDELAY		; (0 as the OS left it; the game's comes with the every-register field A5_GO asks for: the window's players have no delay in them, GTIA makes it)
	stx CONSOL		; (0: the keys can be read)
	lda #$80
	sta DLISTH
	sta PMBASE
	lda #3
	sta SKCTL
	sta A5_GO
	jmp FIX

; ---- in RAM
src
	org RAM,src
; the RAM under the window: TAX all over and JMP GONE at its end. The cart's button takes the cartridge away under the running 6502, which then
; goes on here. $AA, as a JMP or JSR cut in its address goes to $AAAA then, here again
fill	lda #0
	sta A5_RD
	tay
	sta P
	lda #$80
	sta P+1
f1	lda #$AA
f2	sta (P),y
	iny
	bne f2
	inc P+1
	lda P+1
	cmp #$C0
	bne f1
	ldx #2
f3	lda jgone,x
	sta $BFFD,x
	dex
	bpl f3
	stx A5_RD
	jmp go
jgone	jmp gone
; the end (ESC: a field that is JMP GONE; the button): silence, black, every key up, then the menu, as cplayer.asm's gone
gone	lda #0
	sta DMACTL
	sta COLBK
	sta PRIOR
	ldx #7
g1	sta AUDC1,x		; (AUDC1-4, AUDF2-4, AUDCTL)
	dex
	bpl g1
	ldx #4
g2	sta GRAFP0,x
	dex
	bpl g2
qk	lda SKCTL		; every key up first: the menu mustn't see it (fire held at its start asks to reset the flash)
	ora #$F3
	sta KEYS
	lda TRIG0
	and TRIG1
	lsr @
	lda CONSOL
	ora #$F8
	and KEYS
	adc #0
	bne qk
; the menu: $11 at $D500 and the 4-byte token kept (a random bus: 1 in 2^40 a round). Else a write to $D5DF ends the reset sled (400/800, after
; the cart's button) or the session, and the menu comes next
hb	ldx #3
ht	lda fill,x		; (any four bytes)
	sta TOKEN_AT,x
	dex
	bpl ht
	jsr field
	lda $D500
	cmp #$11
	bne hq
	ldx #3
hc	lda TOKEN_AT,x
	cmp fill,x
	bne hq
	dex
	bpl hc
	jmp COLDSV
hq	lda #CMD_NOP
	sta A5_QUIT
	jsr field
	jmp hb
field	lda VCOUNT		; a field: line 0...
	bne field
f4	lda VCOUNT		; ...to line 2
	beq f4
	rts
ram_end
	.if ram_end > RAM+255
	.error "over what START copies"
	.endif
	org src+ram_end-RAM
	.if * > $BDFC
	.error "over the player's two pages"
	.endif
	.ds $BDFC-*
	.byte 'A8PC'		; the cartridge's last page is $D5xx's too: the menu's reboot stub waits for this at $D5FC
