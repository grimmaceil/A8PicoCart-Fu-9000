/*
 A quick test for the drive list's disks (MADS; mkdisktest.py builds the ATRs
 around it): a small boot disk, no DOS, for OS rev. A/B (400/800) and the XL
 OS. Every disk of a set is the same but for its number in its marker sector.

 It shows, in big letters (GRAPHICS 2), which disk D1: has and which D2:, D3:
 and D4: have, by reading each drive's marker sector through SIOV:

   D1: DISK 03 OF 10
   D2: DISK 02          (or NO DRIVE: SIO's error, the drive isn't the cart's;
   D3: DISK 03           or OTHER DISK: no marker there)
   D4: DISK 04
   READS 007

 Any key reads again. With SELECT held at that key the cart puts the list's
 next disk in D1: (the disk swap key: the key must have been up at one read
 before), so the screen shows the next disk at once, and D2:-D4: must stay
 as they are. A drive that didn't answer the first time isn't asked again
 (a missing drive costs SIO's timeout each time); RESET asks all again.

 Each read of D1: is two: a filler sector first, another one each time, then
 the marker. So no burst of D1: reads starts with the sector the burst
 before started with, and the cart's auto-flip (its "the same again after a
 pause" rule) never takes a key press for a retry: without SELECT, D1: must
 not change.

 For the harness: the results are at RES ($0600), and it waits at WAITKEY.
*/
SIOV	= $E459
CIOV	= $E456
DOSVEC	= $0A
SAVMSC	= $58
CH	= $02FC
ICCOM	= $0342
ICBAL	= $0344
ICAX1	= $034A
ICAX2	= $034B
DDEVIC	= $0300
DUNIT	= $0301
DCOMND	= $0302
DSTATS	= $0303
DBUFLO	= $0304
DTIMLO	= $0306
DBYTLO	= $0308
DAUX1	= $030A

MARKER	= 16		; the marker sector: "A8DT", the disk's number, the set's size
FILLER	= 17		; two filler sectors, the same on every disk: 17 and 18

RES	= $0600
RES_ID	= RES		; 4 bytes: the disk in D1:-D4: (0: the drive didn't answer, $FF: no marker)
RES_ERR	= RES+4		; 4 bytes: SIO's status for each drive's last read
RES_TOTAL = RES+8	; the set's size, from D1:'s disk
RES_READS = RES+9	; times the drives were read, less one
buf	= $0400		; a sector (the cassette buffer)

scr	= $80		; word: a place on the screen
colr	= $82		; the colour bits for what is written
drv	= $83		; the drive at hand, 0 = D1:
pass	= $84		; 0: the first time since the start or RESET

	opt h-
	org $0700
boot	.byte 0, [prog_end-boot+127]/128
	.word boot, on_dosini
	mwa #main DOSVEC	; boot continuation
	lda #$FF
	sta RES_READS
	clc
	rts
on_dosini
	rts

main	ldx #$60		; GRAPHICS 2+16 on IOCB 6
	lda #$0C
	sta ICCOM,x
	jsr CIOV
	ldx #$60
	lda #$03
	sta ICCOM,x
	lda #<sname
	sta ICBAL,x
	lda #>sname
	sta ICBAL+1,x
	lda #12
	sta ICAX1,x
	lda #2+16
	sta ICAX2,x
	jsr CIOV
	lda #$FF
	sta CH
	lda #0
	sta pass
	; the fixed texts
	ldx #0
ft	stx drv
	lda fixed,x
	bmi loop
	pha
	lda fixed+1,x
	sta colr
	lda fixed+2,x
	sta ft_str+1
	pla
	tax
	lda #0
	jsr setpos
	ldy #0
ft_str	ldx #0
	jsr puts
	lda drv
	clc
	adc #3
	tax
	bne ft

loop	inc RES_READS
	lda RES_READS		; D1:: a filler sector, another one each time, then the marker
	and #1
	clc
	adc #FILLER
	tax
	lda #1
	jsr sread
	lda #0
	sta drv
	jsr check
	lda #1			; D2:-D4:: all the first time, then those that answered
	sta drv
others	ldx drv
	lda pass
	beq ask
	lda RES_ID,x
	beq next
ask	jsr check
next	inc drv
	lda drv
	cmp #4
	bne others
	lda #1
	sta pass
	jsr show
waitkey	lda CH
	cmp #$FF
	beq waitkey
	lda #$FF
	sta CH
	jmp loop

; the marker sector of drive drv: its disk's number to RES_ID
check	ldx drv
	inx
	txa
	ldx #MARKER
	jsr sread
	ldx drv
	tya
	sta RES_ERR,x
	bmi c_none
	ldy #3
@	lda buf,y
	cmp sig,y
	bne c_other
	dey
	bpl @-
	lda buf+4
	sta RES_ID,x
	cpx #0
	bne @+
	lda buf+5
	sta RES_TOTAL
@	rts
c_none	lda #0
	beq c_set
c_other	lda #$FF
c_set	sta RES_ID,x
	rts

; read sector X of drive A (1-4), 128 bytes, to buf: Y = SIO's status
sread	sta DUNIT
	stx DAUX1
	lda #0
	sta DAUX1+1
	lda #$31
	sta DDEVIC
	lda #'R'
	sta DCOMND
	lda #$40
	sta DSTATS
	mwa #buf DBUFLO
	mwa #128 DBYTLO
	lda #3
	sta DTIMLO
	jmp SIOV

; the four drives' lines, and the count
show	ldx #3
sh_drv	stx drv
	lda drow,x
	tax
	lda #4
	jsr setpos
	ldy #15
	lda #0
@	sta (scr),y
	dey
	bpl @-
	iny
	ldx drv
	lda RES_ID,x
	beq sh_none
	cmp #$FF
	beq sh_other
	lda #0			; a disk: D1:'s in another colour, with the set's size
	cpx #0
	bne @+
	lda #$40
@	sta colr
	ldx #t_disk-strs
	jsr puts
	ldx drv
	lda RES_ID,x
	jsr put2
	ldx drv
	bne sh_next
	ldx #t_of-strs
	jsr puts
	lda RES_TOTAL
	jsr put2
	jmp sh_next
sh_none	lda #$C0
	sta colr
	ldx #t_none-strs
	jsr puts
	jmp sh_next
sh_other
	lda #$C0
	sta colr
	ldx #t_other-strs
	jsr puts
sh_next	ldx drv
	dex
	bpl sh_drv
	ldx #8			; READS nnn
	lda #6
	jsr setpos
	lda #$80
	sta colr
	ldy #0
	lda RES_READS
	ldx #0
@	cmp #100
	bcc @+
	sbc #100
	inx
	bne @-
@	pha
	txa
	ora #$10
	ora colr
	sta (scr),y
	iny
	pla
; A (0-99) as two digits at (scr),y
put2	ldx #0
@	cmp #10
	bcc @+
	sbc #10
	inx
	bne @-
@	pha
	txa
	ora #$10
	ora colr
	sta (scr),y
	iny
	pla
	ora #$10
	ora colr
	sta (scr),y
	iny
	rts

; the text at strs+X (ASCII $20-$5F, a 0 after it) to (scr),y in colour colr
puts	lda strs,x
	beq @+
	sec
	sbc #$20
	and #$3F
	ora colr
	sta (scr),y
	inx
	iny
	bne puts
@	rts

; scr = row X, column A (20 columns a row)
setpos	clc
	adc rowoff,x
	adc SAVMSC
	sta scr
	lda SAVMSC+1
	adc #0
	sta scr+1
	rts

rowoff	.byte 0, 20, 40, 60, 80, 100, 120, 140, 160, 180, 200, 220
drow	.byte 2, 4, 5, 6	; D1:'s row, D2:'s, D3:'s, D4:'s
sig	.byte 'A8DT'
sname	.byte 'S:', $9B
; the fixed texts: row, colour bits, the text's place in strs; $FF ends
fixed	.byte 0, $80, t_title-strs
	.byte 2, $40, t_d1-strs
	.byte 4, $00, t_d2-strs
	.byte 5, $00, t_d3-strs
	.byte 6, $00, t_d4-strs
	.byte 8, $80, t_reads-strs
	.byte 10, $00, t_key-strs
	.byte 11, $00, t_sel-strs
	.byte $FF
strs
t_title	.byte 'A8PICOCART DISK TEST', 0
t_d1	.byte 'D1:', 0
t_d2	.byte 'D2:', 0
t_d3	.byte 'D3:', 0
t_d4	.byte 'D4:', 0
t_reads	.byte 'READS', 0
t_key	.byte 'KEY: READ D1 AGAIN', 0
t_sel	.byte '+SELECT: NEXT DISK', 0
t_disk	.byte 'DISK ', 0
t_of	.byte ' OF ', 0
t_none	.byte 'NO DRIVE', 0
t_other	.byte 'OTHER DISK', 0
	.if * - strs > 255
	.error "the texts must fit one page"
	.endif
prog_end
