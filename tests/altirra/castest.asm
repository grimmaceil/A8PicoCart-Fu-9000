/*
 Test program for tapes (CAS files) through the A8PicoCart (MADS;
 tests/mkcas.py puts it in the boot file of its made-up tape, whose
 docstring says what follows it). The OS's cassette boot loads it through
 the cartridge's VBI trap; it then reads the tape as programs do, through
 SIOV (device $60) and through CIO ("C:"), and leaves what it got at $0600
 for the harness (formats.py, check_castest):

   $00     1: the boot file was loaded and started
   $01     T1, a full record, read through SIOV: SIO's status, want 1
   $02     ... its 128 bytes are pattern 1: 1
   $03     ... it starts $55 $55 $FC: 1
   $04     T2, the record with a wrong checksum: $8F
   $05     ... its bytes came all the same (pattern 2): 1
   $06     T3, a record of 40 bytes (DBYT = 40): 1
   $07     ... its bytes are 7 + 3i: 1
   $08,$09 CASFLG and CRITIC after that: 0, 0
   $0A     OPEN #1,4,0,"C:": CIO's status, 1
   $0B     306 bytes read from it (two full records and a part record): 1
   $0C     ... they are patterns 3, 4 and 5: 1
   $0D     one byte more: 136, the end of the file
   $0E     CLOSE: 1
   $10     1: the first pass is over; the program then jumps to WARMSV, as
           RESET does
   $11     1: the second pass has started (the OS came back through
           DOSVEC): the trap must have hooked the VBI again (CASINI)
   $12     T4, a full record: 1
   $13     ... its bytes are pattern 6: 1
   $14     a read at the tape's end: $8A
   $1E     1 while the OS waits for the key at "C:"'s OPEN (the harness
           presses one then)
   $1F     $A5: the program got to its end
*/

SIOV	= $E459
CIOV	= $E456
WARMSV	= $E474
DOSVEC	= $0A
CRITIC	= $42
DDEVIC	= $0300
DUNIT	= $0301
DCOMND	= $0302
DSTATS	= $0303
DBUFLO	= $0304
DTIMLO	= $0306
DBYTLO	= $0308
DAUX1	= $030A
DAUX2	= $030B
CASFLG	= $030F
ICCOM	= $0342
ICBAL	= $0344
ICBLL	= $0348
ICAX1	= $034A
ICAX2	= $034B

RES	= $0600
BUF	= $4000		; a record: $55 $55, the control byte, 128 bytes
FILE	= $4100		; what "C:" gives

	opt h-
	org $0700
	.byte 0, [END - $0700 + 127] / 128
	.word $0700, init
	jmp setup		; the OS calls this after the boot file,
init	rts			; then init, then (after its try at a disk boot) DOSVEC
setup	lda #<main		; (a boot program that never came back from here
	sta DOSVEC		; would leave the OS in the middle of its boot: its
	lda #>main		; RESET would then be a cold start)
	sta DOSVEC+1
	clc
	rts

main	ldx #$3F
	lda #0
@	sta RES,x
	dex
	bpl @-
	inc RES+$00
; ---- T1 ----
	lda #131
	jsr read
	sty RES+$01
	lda #37*1
	jsr check
	sta RES+$02
	lda BUF
	cmp #$55
	bne @+
	lda BUF+1
	cmp #$55
	bne @+
	lda BUF+2
	cmp #$FC
	bne @+
	inc RES+$03
@
; ---- T2: a wrong checksum ----
	lda #131
	jsr read
	sty RES+$04
	lda #37*2
	jsr check
	sta RES+$05
; ---- T3: 40 bytes ----
	lda #40
	jsr read
	sty RES+$06
	ldx #0
	lda #7
@	cmp BUF,x
	bne t3bad
	clc
	adc #3
	inx
	cpx #40
	bne @-
	inc RES+$07
t3bad	lda CASFLG
	sta RES+$08
	lda CRITIC
	sta RES+$09
; ---- "C:" through CIO ----
	ldx #$10
	lda #3			; OPEN
	sta ICCOM,x
	lda #<name
	sta ICBAL,x
	lda #>name
	sta ICBAL+1,x
	lda #4
	sta ICAX1,x
	lda #0
	sta ICAX2,x
	inc RES+$1E		; (the handler beeps and waits for a key)
	jsr CIOV
	sty RES+$0A
	lda #0
	sta RES+$1E
	ldx #$10
	lda #7			; GET CHARACTERS
	sta ICCOM,x
	lda #<FILE
	sta ICBAL,x
	lda #>FILE
	sta ICBAL+1,x
	lda #<306
	sta ICBLL,x
	lda #>306
	sta ICBLL+1,x
	jsr CIOV
	sty RES+$0B
	ldx #0			; 128 of pattern 3, 128 of pattern 4, 50 of pattern 5
	lda #37*3
@	cmp FILE,x
	bne fbad
	clc
	adc #5
	inx
	bpl @-
	ldx #0
	lda #[37*4] & $FF
@	cmp FILE+128,x
	bne fbad
	clc
	adc #5
	inx
	bpl @-
	ldx #0
	lda #[37*5] & $FF
@	cmp FILE+256,x
	bne fbad
	clc
	adc #5
	inx
	cpx #50
	bne @-
	inc RES+$0C
fbad	ldx #$10
	lda #1
	sta ICBLL,x
	lda #0
	sta ICBLL+1,x
	jsr CIOV		; one byte more: the end of the file
	sty RES+$0D
	ldx #$10
	lda #12			; CLOSE
	sta ICCOM,x
	jsr CIOV
	sty RES+$0E
; ---- RESET ----
	inc RES+$10
	lda #<pass2
	sta DOSVEC
	lda #>pass2
	sta DOSVEC+1
	jmp WARMSV
pass2	inc RES+$11
	lda #131
	jsr read
	sty RES+$12
	lda #[37*6] & $FF
	jsr check
	sta RES+$13
	lda #131
	jsr read
	sty RES+$14
	lda #$A5
	sta RES+$1F
FINISHED
	jmp FINISHED

; SIO's read of the tape's next record, A bytes, into BUF; Y = its status
read	sta DBYTLO
	lda #0
	sta DBYTLO+1
	sta DUNIT
	sta DAUX1
	lda #$60
	sta DDEVIC
	lda #'R'
	sta DCOMND
	lda #$40
	sta DSTATS
	lda #<BUF
	sta DBUFLO
	lda #>BUF
	sta DBUFLO+1
	lda #35
	sta DTIMLO
	lda #$80		; short gaps: the motor stays on
	sta DAUX2
	jmp SIOV

; BUF's 128 data bytes are A, A + 5, A + 10 ...: A = 1
check	ldx #0
@	cmp BUF+3,x
	bne bad
	clc
	adc #5
	inx
	bpl @-
	lda #1
	rts
bad	lda #0
	rts

name	.byte 'C:', $9B
END
