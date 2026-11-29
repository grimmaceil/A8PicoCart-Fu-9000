/*
 A "game" for the reset button tests (MADS; run_all.py builds it three ways):
 a boot disk for the 400/800 ATR mode (the default), an XEX file for the
 menu's loader (-d:XEX=1), and an 8K cartridge (-d:CART=1). It sets itself up
 as its mode byte says, tells the harness's model to press the cart's reset
 button (a write of $B7 to $D7FF), and loops:
   bit 0  a POKEY timer 1 IRQ, about 1000 a second, handled in RAM (in ATR
          mode every IRQ goes through the cartridge's window at $D500)
   bit 1  the loop runs at $B000: the RAM a 48K machine has under the
          cartridge (not as a cartridge: it runs in its ROM anyway)
   bit 2  a deferred VBI routine at $B100 (as a cartridge: in its ROM)
   bit 3  page 6 is filled with $02, a jam opcode: the menu's wait code
          lives there, and its RESET routine (CASINI) calls it
   bit 4  (cartridge) the loop runs in RAM, at $0500
   bit 5  the timer's IRQs start 25 frames after the button goes down (the
          harness's button is down for 15), as a key pressed then would
   bit 6  the program takes RESET for itself: CASINI (with BOOT? = 3),
          DOSINI and DOSVEC all point at a routine of its own that never
          returns (not as a cartridge: the routine would be in its ROM)
*/

SETVBV	= $E45C
XITVBV	= $E462
CASINI	= $02
BOOTQ	= $09
DOSVEC	= $0A
DOSINI	= $0C
CAUGHT	= $CE		; counts while the program's own RESET routine runs
POKMSK	= $10
RTCLOK	= $14		; the frame counter's low byte
VTIMR1	= $0210
AUDF1	= $D200
AUDCTL	= $D208
STIMER	= $D209
IRQEN	= $D20E
ALIVE	= $CB		; counts while the loop runs
TICKS	= $CC		; the timer's IRQs
VBIS	= $CD		; the VBI routine's calls
BUTTON	= $D7FF		; the harness's model: $B7 presses the reset button

	opt h-
	.ifdef CART
	opt f+
	org $A000
	jmp main
	.else
	.ifdef XEX
	org $2000
	jmp main
	.else
	org $0700
boot	.byte 0, [prog_end-boot+127]/128
	.word boot, on_dosini
	mwa #main DOSVEC	; boot continuation
	clc
on_dosini
	rts
	.endif
	.endif

mode	.byte 0			; patched by run_all.py

main	lda mode
	and #1
	beq noirq
	jsr irqon
noirq	lda mode
	and #8
	beq nopage6
	ldx #0
	lda #$02
@	sta $0600,x
	inx
	bne @-
nopage6
	.ifndef CART		; (the cartridge's code stays where it was: where the
	lda mode		; "firmware before" control ends depends on it)
	and #$40
	beq novec
	mwa #taken CASINI
	mwa #taken DOSINI
	mwa #taken DOSVEC
	lda #3
	sta BOOTQ
novec
	.endif
	lda mode
	and #4
	beq novbi
	.ifdef CART
	ldx #>vbi
	ldy #<vbi
	.else
	ldx #5
@	lda vbi,x
	sta $B100,x
	dex
	bpl @-
	ldx #$B1
	ldy #$00
	.endif
	lda #7			; deferred
	jsr SETVBV
novbi
	.ifdef CART
	lda mode
	and #$10
	beq here
	ldx #9
@	lda ramloop,x
	sta $0500,x
	dex
	bpl @-
	jmp $0500
	.else
	lda mode
	and #2
	beq here
	ldx #9
@	lda hiloop,x
	sta $B000,x
	dex
	bpl @-
	jmp $B000
	.endif
here	lda #$B7
	sta BUTTON
	lda mode
	and #$20
	beq loop
	lda RTCLOK
	clc
	adc #25
@	cmp RTCLOK
	bne @-
	jsr irqon
loop	inc ALIVE
	jmp loop

irqon	sei
	mwa #timer VTIMR1
	lda #0
	sta AUDCTL
	lda #63
	sta AUDF1
	lda POKMSK
	ora #1
	sta POKMSK
	sta IRQEN
	sta STIMER
	cli
	rts

timer	inc TICKS
	pla
	rti

	.ifdef CART
vbi	inc VBIS
	jmp XITVBV
ramloop	.byte $A9, $B7, $8D, <BUTTON, >BUTTON	; lda #$B7 / sta BUTTON
	.byte $E6, ALIVE, $4C, $05, $05		; inc ALIVE / jmp $0505
init	rts
	org $BFFA
	.word main		; CARTCS
	.byte 0, 4		; CART, CARTFG: start the cartridge
	.word init		; CARTAD
	.else
hiloop	.byte $A9, $B7, $8D, <BUTTON, >BUTTON	; lda #$B7 / sta BUTTON
	.byte $E6, ALIVE, $4C, $05, $B0		; inc ALIVE / jmp $B005
vbi	.byte $E6, VBIS, $4C, <XITVBV, >XITVBV, $EA	; inc VBIS / jmp XITVBV
taken	inc CAUGHT
	jmp taken
	.endif
prog_end
