/*
 The deferred VBI during a fast load (MADS; a boot disk for the 400/800 ATR
 mode, run_all.py builds it). The OS skips a VBI's deferred part (VVBLKD)
 for the whole of an SIO call (CRITIC, or I set). From a slow drive one
 lands between two calls now and then. Through the cartridge a load is over
 in a few frames, at the reads' own rhythm against the frame, and may get
 none: Mr. Robot's title unhooks its VBI routine there, and crashes after
 the load if it's still hooked. So every 8th frame the trap's exit waits for
 the VBI, when it's near (A8PicoCart.asm, AtrIrq.vbi).
   1. READS reads of sector 1, back to back, with a deferred routine that
      counts: the frames they took to $0601, its calls to $0602;
   2. 8 reads with the VBI off, RTCLOK 0: the wait must end by itself. The
      good ones to $0603;
   3. 8 reads with the program's own VBI routine in VVBLKI, which leaves
      RTCLOK at 0: the good ones to $0604, its calls to $0605;
   4. READS reads of a sector the disk hasn't (status $8B), with a deferred
      routine that calls SIO itself, for sector 2, and puts back the DCB, as
      it must with a drive too: the frames to $0606, its good reads to $0607.
      The outer call must be over by then: Y and N, its status, are $8B's
      each time (to $0608 how often they weren't).
 $0600 = 'V' at the end, and the program loops at "done".
*/

SIOV	= $E459
SETVBV	= $E45C
XITVBV	= $E462
DOSVEC	= $0A
RTCLOK	= $14		; the frame counter's low byte
VVBLKI	= $0222
DDEVIC	= $0300
NMIEN	= $D40E
RES	= $0600
READS	= 160
BUF	= $0900
BUF2	= $0980

	opt h-
	org $0700
boot	.byte 0, [prog_end-boot+127]/128
	.word boot, on_dosini
	mwa #main DOSVEC	; boot continuation
	clc
on_dosini
	rts

main	ldx #11			; D1:, read sector 1 to BUF
@	lda dcb,x
	sta DDEVIC,x
	dex
	bpl @-
	ldy #<vbi		; 1.
	ldx #>vbi
	jsr load
	sta RES+1
	sty RES+2

	lda #0			; 2.
	sta NMIEN
	sta RTCLOK
	jsr eight
	sty RES+3

	mwa VVBLKI oldvbi	; 3. (NMIEN is off)
	mwa #myvbi VVBLKI
	lda #$40
	sta NMIEN
	lda #0
	sta vbis
	jsr eight
	sty RES+4
	lda vbis
	sta RES+5
	lda #0
	sta NMIEN
	mwa oldvbi VVBLKI
	lda #$40
	sta NMIEN

	mwa #999 DDEVIC+10	; 4.
	ldy #<siovbi
	ldx #>siovbi
	jsr load
	sta RES+6
	sty RES+7
	lda wrong
	sta RES+8
	lda #'V'
	sta RES
done	jmp done

load	lda #7			; READS reads, the deferred routine at X/Y; A = the
	jsr SETVBV		; frames they took, Y = its count
	lda RTCLOK		; from a VBI on
@	cmp RTCLOK
	beq @-
	lda #0
	sta vbis
	sta wrong
	lda RTCLOK
	sta t0
	lda #READS
	sta count
@	jsr read
	bpl ok			; (N as SIO leaves it)
	cpy #$8B
	beq next
ok	inc wrong
next	dec count
	bne @-
	ldy vbis		; (first: a VBI now would count both)
	lda RTCLOK
	sec
	sbc t0
	rts

eight	lda #8			; 8 reads; Y = the good ones
	sta count
	lda #0
	sta good
e1	jsr read
	bmi e2
	inc good
e2	dec count
	bne e1
	ldy good
	rts

read	lda #$40		; SIO changes DSTATS
	sta DDEVIC+3
	jmp SIOV

vbi	inc vbis
	jmp XITVBV

siovbi	ldx #11			; the DCB: kept, and sector 2 to BUF2
@	lda DDEVIC,x
	sta kept,x
	lda dcb2,x
	sta DDEVIC,x
	dex
	bpl @-
	jsr SIOV
	bmi @+
	inc vbis
@	ldx #11
@	lda kept,x
	sta DDEVIC,x
	dex
	bpl @-
	jmp XITVBV

myvbi	inc vbis		; in VVBLKI's place: no OS VBI, RTCLOK stays
	pla
	tay
	pla
	tax
	pla
	rti

dcb	.byte $31, 1, 'R', $40
	.word BUF
	.byte 7, 0
	.word 128, 1
dcb2	.byte $31, 1, 'R', $40
	.word BUF2
	.byte 7, 0
	.word 128, 2
kept	:12 .byte 0
t0	.byte 0
count	.byte 0
good	.byte 0
vbis	.byte 0
wrong	.byte 0
oldvbi	.word 0
prog_end
