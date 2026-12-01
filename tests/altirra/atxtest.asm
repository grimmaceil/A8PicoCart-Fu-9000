/*
 Test program for ATX images through the A8PicoCart's SIO trap (MADS;
 tests/mkatx.py puts it in the boot sectors of its made-up protected disk,
 whose docstring says what is where). The OS boots it, then it asks the
 drive through SIOV for what copy protection asks for, and leaves what it
 got at $0600 for the harness (formats.py, check_atxtest):

   $00     sector 98 (CRC error): SIO's status, want $90
   $01     ... its data came all the same: 1
   $02,$03 ... the status command's bytes 0 and 1: want bit 2 set, $F7
   $04     sector 111 (not on the disk): $90
   $05     ... the status command's byte 1: $EF
   $08-$0F sector 94 (on its track twice) read eight times back to back:
           each read's byte 0, $A1 or $B2: they must take turns
   $10     sector 128 (weak from byte 64): its first half is as written: 1
   $11     ... its second half differed between two reads: 1
   $12     the frames eight reads of sector 1 took, one after the other: a
           turn of the disk each (208 ms): 100 (NTSC)
   $13     a write to sector 200: $90
   $14     ... the status command's byte 0: bit 3 (write protected)
   $15,$16 sector 132 (long): $90, and the status command's byte 1: $F9
   $17,$18 sector 135 (deleted): $90, $DF
   $19     sector 400 (plain): 1
   $1A     ... its data is right: 1
   $1B     ... the status command's byte 1: $FF
   $1F     $A5: the program got to its end
*/

SIOV	= $E459
RTCLOK	= $12
DDEVIC	= $0300
DUNIT	= $0301
DCOMND	= $0302
DSTATS	= $0303
DBUFLO	= $0304
DTIMLO	= $0306
DBYTLO	= $0308
DAUX1	= $030A

RES	= $0600
BUF	= $0680
BUF2	= $0580		; (the second read of the weak sector)

	opt h-
	org $0700
	.byte 0, [END - $0700 + 127] / 128
	.word $0700, init
	jmp main		; the OS calls this after the boot sectors
init	rts

main	ldx #$3F
	lda #0
@	sta RES,x
	dex
	bpl @-

; ---- the CRC error ----
	ldy #98
	jsr read
	sty RES+$00
	lda #[98*7] & $FF
	jsr check
	sta RES+$01
	jsr status
	lda BUF
	sta RES+$02
	lda BUF+1
	sta RES+$03
; ---- the missing sector ----
	ldy #111
	jsr read
	sty RES+$04
	jsr status
	lda BUF+1
	sta RES+$05
; ---- the duplicate ----
	lda #0
	sta count
dup	ldy #94
	jsr read
	ldx count
	lda BUF
	sta RES+$08,x
	inc count
	lda count
	cmp #8
	bne dup
; ---- weak data ----
	ldy #128
	jsr read
	lda #[128*7] & $FF
	jsr check64
	sta RES+$10
	ldx #127
@	lda BUF,x
	sta BUF2,x
	dex
	bpl @-
	ldy #128
	jsr read
	ldx #127
@	lda BUF,x
	cmp BUF2,x
	bne weak
	dex
	cpx #63
	bne @-
	beq noweak
weak	lda #1
	sta RES+$11
noweak
; ---- the time of a turn ----
	ldy #1
	jsr read
	lda RTCLOK+2
	sta t0
	lda #8
	sta count
turn	ldy #1
	jsr read
	dec count
	bne turn
	lda RTCLOK+2
	sec
	sbc t0
	sta RES+$12
; ---- a write ----
	lda #$80
	sta dir
	lda #'P'
	sta cmd
	ldy #200
	jsr sio
	sty RES+$13
	jsr status
	lda BUF
	sta RES+$14
; ---- long, deleted, plain ----
	ldy #132
	jsr read
	sty RES+$15
	jsr status
	lda BUF+1
	sta RES+$16
	ldy #135
	jsr read
	sty RES+$17
	jsr status
	lda BUF+1
	sta RES+$18
	lda #>400
	sta hi
	ldy #<400
	jsr read
	sty RES+$19
	lda #[400*7] & $FF
	jsr check
	sta RES+$1A
	jsr status
	lda BUF+1
	sta RES+$1B
	lda #$A5
	sta RES+$1F
FINISHED
	jmp FINISHED

; a read of sector Y (+ 256 * hi) into BUF; Y = SIO's status
read	lda #$40
	sta dir
	lda #'R'
	sta cmd
sio	sty DAUX1
	lda hi
	sta DAUX1+1
	lda #128
	sta DBYTLO
	lda #0
	sta DBYTLO+1
	lda #<BUF
	sta DBUFLO
	lda #>BUF
	sta DBUFLO+1
go	lda #$31
	sta DDEVIC
	lda #1
	sta DUNIT
	lda cmd
	sta DCOMND
	lda dir
	sta DSTATS
	lda #15
	sta DTIMLO
	jmp SIOV

; the status command: 4 bytes into BUF
status	lda #$40
	sta dir
	lda #'S'
	sta cmd
	lda #4
	sta DBYTLO
	lda #0
	sta DBYTLO+1
	sta hi
	lda #<BUF
	sta DBUFLO
	lda #>BUF
	sta DBUFLO+1
	bne go

; BUF's 128 bytes (check64: its first 64) are A, A + 13, A + 26 ...: A = 1
check	ldy #128
	bne ck
check64	ldy #64
ck	sty n
	ldx #0
@	cmp BUF,x
	bne bad
	clc
	adc #13
	inx
	cpx n
	bne @-
	lda #1
	rts
bad	lda #0
	rts

count	.byte 0
t0	.byte 0
n	.byte 0
hi	.byte 0
cmd	.byte 0
dir	.byte 0
END
