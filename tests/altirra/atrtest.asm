/*
 Test disk for the A8PicoCart 400/800 ATR mode (MADS; mkatrtest.py builds the
 ATRs around it). The OS boots it through the cartridge's SIO trap, then it
 checks, through SIOV:
   - status, PERCOM, sector reads against the pattern mkatrtest.py wrote
   - a sector write, read back, and that its neighbour is untouched
   - a read and a write with DBYT = 300 (more than a sector: the trap's
     routines for 257-512 bytes; the cartridge serves any length up to 512)
   - sector 0 and one past the end are refused (NAK, $8B)
   - D2: goes to the real SIO bus (no drive: timeout, $8A), then D1: again;
     or, on a disk built for a cartridge with two drives (d2_size not 0), D2:
     is the cartridge's second image: its status, a sector read against its
     pattern (d2_seed), a write read back, and D1:'s sector of that number
     untouched
   - on a disk built to print (prn_on): three lines through CIO to P: (OPEN,
     PUT RECORD, CLOSE), which the cartridge's printer must keep (the harness
     compares the text). CIO's status for the OPEN goes to RES_PRN: with the
     cartridge's printer switched off it must be 138, the real SIO bus's
     timeout
   - on a disk built for it (swap_on): the disk swap key. The harness runs
     it with a ROM whose trap reads the byte "keys" below for CONSOL. Sector
     1 of D1: is read five times, with SELECT up, held, held, up, held, and
     the disk_id found in each goes to RES_SWAP: with two drives (two test
     disks with different numbers) D1:'s disk must change at each "up, then
     held", and be back at the end
   - on a disk built for it (flip_on): auto-flip, the cartridge's move to
     the next disk when a program asks for the same thing again. The disk
     in D1: is found by a byte of a sector read from it, five times, to
     RES_FLIP. flip_on = 1, for disks mkatrtest.py gave a DOS 2 directory
     (this one's ends in sector 362, the other's in 361; byte 127 of each
     directory sector is the disk's number), as a DOS's file searches:
       1. 361, 362, a file's sector, 361: a found file, the same disk
       2. 362, 361: the whole directory and a new search, the next disk
       3. a status command, 361: again (that disk's directory is one
          sector), so the first disk
       4. a pause, 361, a file's sector, a pause, 361: the same disk
       5. 362, a write, 361: the same disk
     flip_on = 2, for disks without a directory, with sector 1 as a
     program's ID sector (the disk's number is in it):
       1. a pause, sector 1 twice: the same disk
       2. a pause, sector 1: the retry, the next disk
       3. a pause, sector 1: again, the first disk
       4. sector 1 nine times more, a pause, sector 1: the same disk
       5. a write, a pause, sector 1: the same disk
     flip_on = 3, the empty sector: for disks mkatrtest.py gave sectors
     500-503 that are all zeros or have the disk's number in their last
     byte and zeros before it (this one: 500 and 502 empty; the other: 501
     and 502 empty). What is read last goes to RES_FLIP:
       1. a pause, 500: empty here, not on the other disk: that disk
       2. 500 again at once: the same disk
       3. a pause, 501: empty there, not here: the first disk again
       4. 500 at once: no pause, so the same disk, and zeros (0)
       5. a pause, 502 (empty on both), 503: the same disk
     With an other disk whose 500 is empty too, with one drive, or with a
     DOS 2 directory on this disk: this disk every time (0, 0, 1, 0, 1).
     With one drive the disk is the same every time. A pause is 110 frames
     (the cartridge's is 1.5 s)
   - RESET: after the first pass it jumps to WARMSV; the second pass needs
     the trap hooked again through DOSINI
 Results go to $0600 for the test harness, and to the screen. A failure's
 code is the number in the "lda #n / jsr fail" that found it, plus $20 for a
 command to D2:.
*/

SIOV	= $E459
CIOV	= $E456
WARMSV	= $E474
DOSVEC	= $0A
DOSINI	= $0C
RAMTOP	= $6A
RAMSIZ	= $02E4
DVSTAT	= $02EA
DDEVIC	= $0300
DUNIT	= $0301
DCOMND	= $0302
DSTATS	= $0303
DBUFLO	= $0304
DTIMLO	= $0306
DBYTLO	= $0308
DAUX1	= $030A
ICCOM	= $0342
ICBAL	= $0344
ICBLL	= $0348
ICAX1	= $034A
ICAX2	= $034B

RES	= $0600		; results (page 6 survives a warm start)
RES_MAGIC = RES+0	; 'ATR' once pass 1 is done
RES_PASS = RES+3
RES_FAIL1 = RES+4	; failures in pass 1
RES_FAIL2 = RES+5	; failures in pass 2
RES_RAMTOP = RES+6
RES_RAMSIZ = RES+7
RES_STAT = RES+8	; 4 bytes: DVSTAT after the status command
RES_PERCOM = RES+12	; 12 bytes
RES_DOSINI = RES+24	; times DOSINI ran
RES_D2 = RES+25		; D2: status result
RES_S0 = RES+26		; read sector 0 result
RES_SMAX = RES+27	; read sector max+1 result
RES_A000 = RES+28	; 1 if $A000 is RAM
RES_DONE = RES+29	; = pass when that pass is finished
RES_ID	= RES+30	; this disk's disk_id
RES_D2STAT = RES+31	; D2:'s status byte 0 (two drives)
RES_CODES1 = RES+32	; failure codes, pass 1
RES_CODES2 = RES+64	; failure codes, pass 2
RES_SWAP = RES+96	; the swap key check: 5 disk numbers, pass 1; at +8 pass 2
RES_FLIP = RES+112	; the auto-flip check: 5 disk numbers, pass 1; at +8 pass 2
RES_PRN	= RES+125	; CIO's status for P:'s OPEN (a disk that prints), pass 1; at +1 pass 2
RTCLOK	= $12

ptr	= $80
cnt	= $82

	opt h-
	org $0700
boot	.byte 0, [prog_end-boot+127]/128
	.word boot, on_dosini
	mwa #main DOSVEC	; boot continuation
	lda #0
	tax
@	sta RES,x
	inx
	bne @-
	clc
	rts

on_dosini	inc RES_DOSINI
	rts

max_sector	.word 720	; patched by mkatrtest.py
write_sector	.word 700	; patched by mkatrtest.py
sector_size	.word 128	; patched by mkatrtest.py
d2_size	.word 0		; patched: D2:'s sector size if it is the cartridge's (0: it isn't)
d2_seed	.byte 0		; patched: added to the pattern of D2:'s sectors
disk_id	.byte 0		; patched: which disk this is (to RES_ID)
prn_on	.byte 0		; patched: 1 = print through P:
swap_on	.byte 0		; patched: 1 = check the disk swap key
flip_on	.byte 0		; patched: check auto-flip, 1 = with DOS 2 directories, 2 = without, 3 = the empty sector
keys	.byte 7		; what the harness's ROM for that check reads for CONSOL

main	inc RES_PASS
	lda #0
	sta fails
	lda disk_id
	sta RES_ID
	lda RAMTOP
	sta RES_RAMTOP
	lda RAMSIZ
	sta RES_RAMSIZ
	jsr test_a000

	; status
	lda #'S'
	ldx #$40
	jsr sio_d1_buf4
	cpy #1
	beq @+
	lda #1
	jsr fail
@	ldx #3
@	lda DVSTAT,x
	sta RES_STAT,x
	dex
	bpl @-

	; PERCOM
	mwa #RES_PERCOM DBUFLO
	mwa #12 DBYTLO
	lda #'N'
	ldx #$40
	jsr sio_d1
	cpy #1
	beq @+
	lda #2
	jsr fail
@
	; reads: the first sector after the boot sectors, some in the middle, the last
	mwa #[[prog_end-boot+127]/128+1] sec
	jsr check_sector
	mwa #100 sec
	jsr check_sector
	mwa #359 sec
	jsr check_sector
	mwa max_sector sec
	jsr check_sector

	; write a sector, read it back, and check its neighbour
	mwa write_sector sec
	jsr fill_buf_g
	mwa #buf DBUFLO
	mwa sector_size DBYTLO
	lda #'W'
	ldx #$80
	jsr sio_d1_sec
	cpy #1
	beq @+
	lda #3
	jsr fail
@	jsr clear_buf
	jsr read_sec
	cpy #1
	beq @+
	lda #4
	jsr fail
@	jsr check_buf_g
	beq @+
	lda #5
	jsr fail
@	inw sec
	jsr check_sector

	; DBYT = 300: the trap's two-loop routines. Read sector 101: the sector,
	; then whatever follows in the cartridge's buffer, and no byte more
	jsr clear_buf
	mwa #101 sec
	mwa #300 DBYTLO
	jsr rs
	cpy #1
	beq @+
	lda #11
	jsr fail
@	mwa sector_size DBYTLO
	lda #101
	jsr check_pattern
	bne lr_bad
	lda buf+300
	cmp #$EE
	beq @+
lr_bad	lda #12
	jsr fail
@	; write 300 bytes to the sector two after the one written above: the
	; cartridge takes the sector from the first bytes
	lda write_sector
	clc
	adc #2
	sta sec
	lda write_sector+1
	adc #0
	sta sec+1
	jsr fill_buf_g
	mwa #buf DBUFLO
	mwa #300 DBYTLO
	lda #'W'
	ldx #$80
	jsr sio_d1_sec
	cpy #1
	beq @+
	lda #13
	jsr fail
@	jsr clear_buf
	jsr read_sec
	cpy #1
	bne lw_bad
	jsr check_buf_g
	beq @+
lw_bad	lda #14
	jsr fail
@
	; sector 0 and max+1: NAK
	mwa #0 sec
	jsr read_sec128
	sty RES_S0
	cpy #$8B
	beq @+
	lda #6
	jsr fail
@	mwa max_sector sec
	inw sec
	jsr read_sec128
	sty RES_SMAX
	cpy #$8B
	beq @+
	lda #7
	jsr fail
@
	lda d2_size
	ora d2_size+1
	jeq no_d2
	; D2: is the cartridge's second drive, with its own image and sector size
	mwa sector_size save_size
	mwa d2_size sector_size
	lda d2_seed
	sta seed
	lda #2
	sta unit
	lda #'S'
	ldx #$40
	jsr sio_d1_buf4
	sty RES_D2
	cpy #1
	beq @+
	lda #1
	jsr fail
@	lda DVSTAT
	sta RES_D2STAT
	mwa #200 sec
	jsr check_sector
	mwa #300 sec		; a write, read back
	jsr fill_buf_g
	mwa #buf DBUFLO
	mwa sector_size DBYTLO
	lda #'W'
	ldx #$80
	jsr sio_d1_sec
	cpy #1
	beq @+
	lda #3
	jsr fail
@	jsr clear_buf
	jsr read_sec
	cpy #1
	beq @+
	lda #4
	jsr fail
@	jsr check_buf_g
	beq @+
	lda #5
	jsr fail
@	mwa save_size sector_size
	lda #0
	sta seed
	lda #1
	sta unit
	mwa #300 sec		; D1:'s sector 300 is still its own
	jsr check_sector
	jmp d2_done

	; D2: is not the cartridge's: the real SIO bus, no drive -> timeout
no_d2	lda #2
	sta DUNIT
	lda #$31
	sta DDEVIC
	lda #'S'
	sta DCOMND
	lda #$40
	sta DSTATS
	mwa #DVSTAT DBUFLO
	mwa #4 DBYTLO
	lda #1
	sta DTIMLO
	jsr SIOV
	sty RES_D2
	cpy #$8A
	beq @+
	lda #8
	jsr fail
@
d2_done	mwa #100 sec		; and D1: still works after that
	jsr check_sector

	; the printer: OPEN #1,8,0,"P:", three records, CLOSE #1
	lda prn_on
	jeq no_prn
	ldx #$10
	lda #3
	sta ICCOM,x
	lda #<pname
	sta ICBAL,x
	lda #>pname
	sta ICBAL+1,x
	lda #8
	sta ICAX1,x
	lda #0
	sta ICAX2,x
	jsr CIOV
	php
	ldx RES_PASS
	tya
	sta RES_PRN-1,x
	plp
	bpl @+
	lda #18
	jsr fail
@	lda #<prn_1
	ldy #>prn_1
	jsr prn_line
	lda #<prn_2
	ldy #>prn_2
	jsr prn_line
	lda #<prn_3
	ldy #>prn_3
	jsr prn_line
	ldx #$10
	lda #12
	sta ICCOM,x
	jsr CIOV
	bpl @+
	lda #20
	jsr fail
@
no_prn
	; the disk swap key
	lda swap_on
	jeq no_swap
	lda RES_PASS
	asl
	asl
	asl
	clc
	adc #<[RES_SWAP-8]
	sta ptr
	lda #>RES_SWAP
	sta ptr+1
	lda #0
	sta cnt
swl	ldx cnt
	lda swkeys,x
	sta keys
	mwa #1 sec
	jsr read_sec128
	cpy #1
	beq @+
	lda #21
	jsr fail
@	ldy cnt
	lda buf+disk_id-boot
	sta (ptr),y
	inc cnt
	lda cnt
	cmp #5
	bne swl
	lda #7
	sta keys
no_swap
	; auto-flip
	lda flip_on
	jeq no_flip
	lda RES_PASS
	asl
	asl
	asl
	clc
	adc #<[RES_FLIP-8]
	sta ptr
	lda #>RES_FLIP
	sta ptr+1
	lda #0
	sta cnt
	lda flip_on
	cmp #2
	jeq flip_probe
	cmp #3
	jeq flip_empty
	lda #127		; DOS 2 directories: the disk's number in each sector
	sta flip_at
	jsr rd361		; 1. a file that is there
	jsr rd362
	jsr rd100
	jsr rd361
	jsr flip_id
	jsr rd362		; 2. one that isn't: the whole directory, then the next search
	jsr rd361
	jsr flip_id
	lda #'S'		; 3. and again, a status command before it
	ldx #$40
	jsr sio_d1_buf4
	jsr rd361
	jsr flip_id
	jsr pause		; 4. a file's open, a pause, another's
	jsr rd361
	jsr rd100
	jsr pause
	jsr rd361
	jsr flip_id
	jsr rd362		; 5. a write after the directory
	jsr flip_write
	jsr rd361
	jsr flip_id
	jmp no_flip
flip_probe
	lda #disk_id-boot	; no directories: the disk's number in sector 1
	sta flip_at
	jsr pause		; 1. a probe, and again at once
	jsr rd1
	jsr rd1
	jsr flip_id
	jsr pause		; 2. after a pause: the retry
	jsr rd1
	jsr flip_id
	jsr pause		; 3. again
	jsr rd1
	jsr flip_id
	lda #9			; 4. more than a probe (10 reads with the last)
	sta cnt2
@	jsr rd1
	dec cnt2
	bne @-
	jsr pause
	jsr rd1
	jsr flip_id
	jsr flip_write		; 5. a write after the probe
	jsr pause
	jsr rd1
	jsr flip_id
	jmp no_flip
flip_empty
	lda #127		; the empty sector: the disk's number ends a sector with data
	sta flip_at
	jsr pause		; 1. after a pause, a sector this disk has nothing in
	jsr rd500
	jsr flip_id
	jsr rd500		; 2. and again at once
	jsr flip_id
	jsr pause		; 3. after a pause, one that disk has nothing in
	jsr rd501
	jsr flip_id
	jsr rd500		; 4. the first one, without a pause
	jsr flip_id
	jsr pause		; 5. after a pause, one no disk has anything in, then one with data
	jsr rd502
	jsr rd503
	jsr flip_id
no_flip

	; report
	ldx RES_PASS
	lda fails
	sta RES_FAIL1-1,x
	mwa #RES_CODES1 ptr	; failure codes
	cpx #1
	beq @+
	mwa #RES_CODES2 ptr
@	ldy #31
@	lda codes,y
	sta (ptr),y
	dey
	bpl @-
	lda fails
	bne bad
	mwa #msg_pass ICBAL
	jmp prt
bad	mwa #msg_fail ICBAL
prt	lda RES_PASS
	ora #'0'
	sta msg_pass+5
	sta msg_fail+5
	mwa #40 ICBLL
	lda #9
	sta ICCOM
	ldx #0
	jsr CIOV
	lda RES_PASS
	sta RES_DONE
	cmp #1
	bne finished
	lda #'A'
	sta RES_MAGIC
	lda #'T'
	sta RES_MAGIC+1
	lda #'R'
	sta RES_MAGIC+2
	jmp WARMSV		; as RESET does
finished
	jmp finished

; ---- helpers ----
prn_line			; PUT RECORD #1: the line at A/Y, up to its EOL
	ldx #$10
	sta ICBAL,x
	tya
	sta ICBAL+1,x
	lda #9
	sta ICCOM,x
	lda #120
	sta ICBLL,x
	lda #0
	sta ICBLL+1,x
	jsr CIOV
	bpl @+
	lda #19
	jsr fail
@	rts

rd1	mwa #1 sec		; auto-flip: read a sector (128 bytes)
	jmp flip_rd
rd100	mwa #100 sec
	jmp flip_rd
rd361	mwa #361 sec
	jmp flip_rd
rd500	mwa #500 sec
	jmp flip_rd
rd501	mwa #501 sec
	jmp flip_rd
rd502	mwa #502 sec
	jmp flip_rd
rd503	mwa #503 sec
	jmp flip_rd
rd362	mwa #362 sec
flip_rd	jsr read_sec128
	cpy #1
	beq @+
	lda #22
	jsr fail
@	rts

flip_id	ldx flip_at		; the disk that sector came from, to RES_FLIP
	lda buf,x
	ldy cnt
	sta (ptr),y
	inc cnt
	rts

flip_write			; write a sector no check reads
	lda write_sector
	clc
	adc #4
	sta sec
	lda write_sector+1
	adc #0
	sta sec+1
	mwa #buf DBUFLO
	mwa sector_size DBYTLO
	lda #'W'
	ldx #$80
	jsr sio_d1_sec
	cpy #1
	beq @+
	lda #23
	jsr fail
@	rts

pause	lda RTCLOK+2		; 110 frames: 1.8 s (NTSC), 2.2 s (PAL)
	clc
	adc #110
@	cmp RTCLOK+2
	bne @-
	rts

fail	ldy unit		; record failure code A (+ $20: a D2: command)
	cpy #2
	bne @+
	ora #$20
@	ldy fails
	cpy #32
	bcs @+
	sta codes,y
@	inc fails
	rts

test_a000			; $A000 RAM? (only for the 48K case; harmless otherwise)
	lda #0
	sta RES_A000
	lda $A000
	pha
	lda #$5A
	sta $A000
	cmp $A000
	bne @+
	lda #$A5
	sta $A000
	cmp $A000
	bne @+
	inc RES_A000
@	pla
	sta $A000
	rts

sio_d1_buf4			; command A, DSTATS X, 4 bytes to DVSTAT
	pha
	mwa #DVSTAT DBUFLO
	mwa #4 DBYTLO
	pla
sio_d1	sta DCOMND		; command A, DSTATS X, aux = 0
	lda #0
	sta DAUX1
	sta DAUX1+1
	beq sio_go
sio_d1_sec			; command A, DSTATS X, aux = sec
	sta DCOMND
	mwa sec DAUX1
sio_go	stx DSTATS
	lda #$31
	sta DDEVIC
	lda unit
	sta DUNIT
	lda #7
	sta DTIMLO
	jmp SIOV

read_sec128			; read sector sec, 128 bytes
	mwa #128 DBYTLO
	jmp rs
read_sec			; read sector sec (its size) into buf
	jsr sec_bytes
rs	mwa #buf DBUFLO
	lda #'R'
	ldx #$40
	jmp sio_d1_sec

sec_bytes			; DBYT = size of sector sec (1-3: 128)
	mwa sector_size DBYTLO
	lda sec+1
	bne @+
	lda sec
	cmp #4
	bcs @+
	mwa #128 DBYTLO
@	rts

check_sector			; read sector sec and check mkatrtest.py's pattern
	jsr clear_buf
	jsr read_sec
	cpy #1
	beq @+
	lda #9
	jmp fail
@	lda sec+1		; pattern: byte i = sec_lo + $55*sec_hi + seed + 7*i
	asl
	asl
	asl
	asl
	sta tmp			; $10*hi
	lda sec+1
	asl
	asl			; $04*hi
	clc
	adc tmp
	clc
	adc sec+1		; $15*hi
	asl
	asl			; $54*hi
	clc
	adc sec+1		; $55*hi
	clc
	adc sec
	clc
	adc seed
	jsr check_pattern
	beq @+
	lda #10
	jmp fail
@	rts

check_pattern			; Z = 1 if buf[i] = A + 7i for i < DBYT (128 or 256)
	ldy #0
@	cmp buf,y
	bne cp_x
	clc
	adc #7
	iny
	cpy DBYTLO		; (256: 0, so the whole page)
	bne @-
	lda #0
cp_x	rts

fill_buf_g			; buf[i] = $A5 + 3i
	ldy #0
	lda #$A5
@	sta buf,y
	clc
	adc #3
	iny
	bne @-
	rts

check_buf_g			; Z = 1 if buf[i] = $A5 + 3i for i < sector size (128 or 256)
	ldy #0
	lda #$A5
@	cmp buf,y
	bne cg_x
	clc
	adc #3
	iny
	cpy sector_size		; (256: 0, so the whole page)
	bne @-
	lda #0
cg_x	rts

clear_buf
	lda #$EE
	ldy #0
@	sta buf,y
	sta buf+256,y
	iny
	bne @-
	rts

msg_pass .byte 'PASS 0: 400/800 ATR mode OK',$9B
msg_fail .byte 'FAIL 0: 400/800 ATR mode errors',$9B

; the printed lines (run_all.py has the text they must become): a short one;
; one longer than the printer's 40-character records; TAB, inverse and
; control characters
swkeys	.byte 7, 5, 5, 7, 5	; CONSOL for the swap key check: 5 = SELECT held
pname	.byte 'P:',$9B
prn_1	.byte 'A8PICOCART P: TEST',$9B
prn_2	.byte '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz',$9B
prn_3	.byte 'TAB',$7F,$C9,$CE,$D6,$1D,'END',$9B

sec	.word 0
unit	.byte 1		; the drive sio_go talks to
seed	.byte 0		; of the pattern check_sector expects
save_size .word 0
flip_at	.byte 0		; where in the sector flip_id finds the disk's number
cnt2	.byte 0
tmp	.byte 0
fails	.byte 0
codes	.ds 32
prog_end
buf	= [prog_end+$FF]&$FF00	; 512 bytes, not on the disk
