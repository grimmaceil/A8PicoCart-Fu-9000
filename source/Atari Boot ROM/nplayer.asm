; A8PicoNES: the NES player, the 6502's side. A copy of vplayer.asm (the
; cart's video player, v0.3.8, which videos keep) with four changes, for a
; NES session's HIP grey (GTIA 9 one field, GTIA 10 the next) and its pads:
;  - rinit: no margin-mask players (GRAFP0-3 0, no SIZEP/HPOSP writes: under
;    GTIA 10 they would show as grey bars), and GTIA 10's colour registers
;    COLPM0-3 and COLPF0-3 ($D012-$D019) set once to $00,$02,...,$0E: field
;    B's code c (0-7) a pixel is luminance 2c; COLBK, the ninth, 0 there too
;    (a NES field's every line has 0). 23 bytes for the 24 of vplayer's
;    loop. The hpos bytes stay: the hand-back's token.
;  - PRIOR once a field (v0.0.13, the cycle notes' option 6): a NES field has
;    one PRIOR on all its picture lines ($41 field A, $81 field B: core 0's
;    vid_build_field), so the steps write AUDC1-4 only (and, Task E4, the
;    sticks), 52 cycles a line of the 64 a mode F line leaves (vplayer's 60:
;    8 back, 12 free a line, 10 on the LMS lines), and after step 0 the
;    player takes the field's from the cart, record 32's +0 ($D5F8 then:
;    the cart serves 256 bytes from record 1), in blank line 0. From the
;    cart, not a 6502 toggle: an
;    underrun replays a field (its window and records) and its PRIOR with it,
;    and a resync's VID_START comes back through s0. The blank lines run
;    under the field's PRIOR too: $81 in a GTIA 10 field, where the records'
;    (video.c) say $41; black either way (COLBK and COLPM0 $00). AUDC1 is
;    written at cycle 108 (vplayer's 116), AUDC2-4 at vplayer's cycles (the
;    stick's pair before them: 8 later than E3's).
;  - the NES picture one to one (v0.0.14, Task P2): NES line y on scan line
;    y + 8, NTSC lines 8-231 (224, scan lines 16-239), PAL 0-238 (239, 8-246:
;    line 247 must not be mode F, HRM 4.6's hi-res last line bug, as s0 never
;    turns playfield DMA off). 224 lines of 40 bytes don't fit an 8K window,
;    so a field is two of the cart's slots: the top (the 8K window: NES lines
;    0-191, records 0-200) and the bottom (NES 192-238 at $B6B8 in its own
;    view, records 201-LN of the field as its 0-...). The split: step 200,
;    in scan line 199 (NES 191, after its playfield fetches), writes
;    VID_FIELD at cycle 107/108 (core 1 to the bottom slot: its own field
;    step, cart_engines.h unchanged), then 6-7 bus cycles not the cart's (the
;    jmp's three fetches and sty AUDC1's, RAM: 6 with VID_FIELD at 108, 7 at
;    107) before ANTIC's line 200 list fetch from the bottom view: a $D5xx
;    write in a display line's horizontal blank, the one in the frame but
;    the sticks' (below). The line loop runs twice: steps 1-199 (entered at
;    stepb: 100 passes, the first stepb alone) and 201 to LN-12 (LASTV - 104
;    less the split's own step: 25 or 50 pairs); one dec CNT / bne ends
;    both, V tells them apart (s0's clv: clear through loop 1; the split's
;    sbc #104 sets it, $82 and $9B less $68 overflow: set through loop 2;
;    nothing in the loops moves V or X), so not X (s0 sets it once: 18, the
;    field end's first pointer) and not VCOUNT (LN-12 is NTSC's line 250,
;    VCOUNT 125, bit 7 clear as in line 199). The display list is core 0's
;    (nes_dlist: both standards' don't fit here beside the start), written
;    into all eight views at the session's first field; $BE10-$BF07 here is
;    its room, zeros. A VID_START (RESET, a resync) re-arms whichever slot core 1 is
;    in: record 0's +6, the tag, says a bottom (1), and then one VID_FIELD
;    more takes core 1 to the next top (a bottom's next is always a top),
;    and a field with DMA off (rinit's: black) before s0. The field end's
;    VID_FIELD comes before its VCOUNT test acts, so a late 6502 (a slip)
;    steps core 1 to a top before its resync: a top view shows meanwhile,
;    never a bottom one at the top of the screen. And the tag again at every
;    field's end (v0.0.21, 5 bytes): a $D5F4 core 1 missed or counted twice
;    (none by count; vsim's missplit, dupsplit, missend) leaves it on a
;    bottom there, its record 0 or (the end's missed, v0.0.23) its last:
;    both tagged 1, one VID_FIELD more takes it to a top and a resync
;    follows (resync's own tag path): never the halves swapped.
;  - no key stop (no ARMED, no VID_STOP): every key is a NES button here, and
;    the Pico decides what ends a session. In its place the record (v0.0.21,
;    Task E3; the owner: the Atari passes the raw inputs, the Pico decides,
;    one read and write a blank line, not a burst): at the field's end one
;    register a blank line, LN-11 to LN-2 (NTSC 251-260, PAL 301-310:
;    vertical blank, ANTIC's only DMA refresh), read and written raw to
;    $D5E0-$D5E9 (VID_IN): PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE,
;    POT0-3, once a field; the Pico makes the pads, the pause and the end of
;    them (vpad.c). SKSTAT a line before KBCODE: a key it shows down has its
;    own code there, practically always (the other order pairs a key struck
;    between the reads with the key before's code: a P left there, a false
;    pause); the Pico takes SKSTAT only with the KBCODE written after it
;    (vpad.h, vpad_in: v0.0.23). The pots: no OS, no VBI here (sei, NMIEN
;    0), so the player strobes POTGO itself, in LN-1 after the four pot
;    reads (LN-5 to LN-2): SKCTL 3's slow scan, a count a line, 228 lines
;    (HRM 5.9); the next
;    reads 258 lines on (PAL 308). Through zero page, no operand modified:
;    lda (RD,x) / sta (WR,x) over 40 bytes of pointers at RD, copied by
;    rinit's way out (rz) from the window part (zsrc). sta (zp,X)'s six
;    cycles touch only zero page before the write; sta $D5E0,x would read
;    the cart first (its 4th cycle reads the uncorrected address). Cycles
;    (refresh 25-57): the write at 71 (LN-11), 59 (LN-10, -8 .. -2), 74
;    (LN-9 .. -3), WSYNC at 83, 71, 86; LN-1: POTGO 61, VID_FIELD 72, WSYNC
;    94. After each write 7 bus cycles not the cart's, RAM's (59 is past
;    refresh's 57).
;  - the sticks every line (v0.0.22, Task E4: an encoder's lines, a
;    trak-ball's or a driving controller's, decoded on the Pico, a sample a
;    line): every step's tail reads PORTA and writes it to VID_IN, ldy PORTA
;    / sty VID_IN between the next record's lda +3 and sta AUDC2 (the one
;    order that keeps it early on every kind of line): written at cycle 7
;    of a mode F line, 9 of an LMS or JVB line (after ANTIC's address fetch
;    at 6-7), 6 of a blank line, 16 of line 200 (the split's tail), read at
;    3 (a blank line 2). Then sta AUDC2's four cycles and lda's three
;    fetches, all RAM: 7 bus cycles not the cart's, and before the HRM's
;    first mode F fetch at 20 (line 200: exactly the rule's 3, 17-19; vsim's
;    26: 7); the cycle before each write the sty's operand fetch (RAM): no
;    cart read before it. LN-11 to LN-2 carry two $D5Ex writes, the stick's
;    at 6, the record's 50 or more cycles on (the record's own PORTA at
;    LN-11 stays: one sample more). Core 0's vt_irq keeps all ten out of the
;    trace's ring (vpad.h's vpad_irq: a write a line would leave the ring
;    3.9 fields); core 1's FIFO 3 pushes a line at most (the stick, the
;    record's write, a marker read).
;  - nothing else: step, resync, the loader, the start and the hand-back
;    are vplayer's code but for the above (the addresses moved).
; Design: docs/superpowers/specs/2026-12-19-nes-grey-first-build-design.md;
; option 6: docs/superpowers/specs/2026-12-21-nes-cycle-budget-notes.md;
; the split: .superpowers/sdd/2026-12-21-ram-then-nes-cartridges/P2-design.md
;
; vplayer.asm's notes, true here but for PRIOR, COLBK and the split (above):
; The 6502 runs only from RAM while a video plays and reads the cart as data,
; never as code: the cart's button (the Pico off the bus, a floating bus)
; can't jam it. ANTIC still takes the display list ($BE10) and the picture
; (NES lines 0-101 at $A000, 102-191 at $B000, 192-238 at $B6B8 of the
; bottom view) from the window.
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
VID_IN	= $D5E0		; write: the ten inputs as read ($D5E0-$D5E9: vpad.h's RAW_*): PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE, POT0-3
POT0	= $D200		; (read) POT0, POT1 port 1's pins 9, 5; POT2, POT3 port 2's: 0-228 (HRM 5.9, 14.4)
POTGO	= $D20B		; (write) the pots' next scan: SKCTL 3's slow scan, a count a line, 228 lines
TOKEN_AT	= $D5EB		; 4 bytes the menu keeps (it never writes them itself); the sled and the video don't
MARK	= $A8		; +7 while a video plays (not $00, $FF, $D5: a floating bus's likely)
WAIT	= $8A		; +7 of the sign-in page
CMD_NOP	= $0D		; CART_CMD_READER_CLOSE: a menu command that does nothing

LASTV	= $81		; VCOUNT in the field's last line: 130 NTSC ANTIC (line 261), 155 PAL (311)
MACH	= $82		; VID_START's data: bit 0 PAL ANTIC (312 lines), bit 2 NTSC GTIA (its hues)
CNT	= $83		; the loop's pairs left
KEYS	= $84		; 0: every key up (gone's wait)
RD	= $85		; 20 bytes: the ten registers' addresses, then WR, 20 more: $D5E0-$D5E9 (rz copies zsrc here)
WR	= RD+20
RAM	= $0600		; the image, 2 pages
LDR	= $0100		; the loader (the stack page's bottom, as the menu's ResetSled)

; ---- the display list's room: core 0 writes the machine's there (nes_dlist,
; nes_video.c: NTSC 234 bytes, PAL 248; ANTIC mode F, GTIA 9 or 10 by PRIOR,
; three LMS lines, the JVB) into every view at the session's first field,
; before DMA is on. Zeros here (MADS fills a gap with $FF), within one 1K
; block (ANTIC's list counter wraps in 1K: HRM 4.6)
	org $BE10
dlist
	.rept 248
	.byte 0
	.endr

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
; the record's 20 pointers, read by rinit's rz (from the window: the player's part is in every view, top and bottom)
; into zero page: RD+X the register, WR+X its $D5Ex, X = 18 (the field end's first line, PORTA) down to 0 (POT3)
zsrc	.word POT0+3,POT0+2,POT0+1,POT0,KBCODE,SKSTAT,CONSOL,TRIG1,TRIG0,PORTA
	.word VID_IN+9,VID_IN+8,VID_IN+7,VID_IN+6,VID_IN+5,VID_IN+4,VID_IN+3,VID_IN+2,VID_IN+1,VID_IN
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

; ---- the loop: steps 1 to 199 (loop 1, entered at stepb, CNT 100) and
; 201 to LN-12 (loop 2, at loop), two a pass, 52 cycles each of the 64 a
; mode F line leaves (62 on the LMS lines): ldy 4, sta WSYNC 4, sty 4, lda 4,
; the stick's ldy/sty 8, sta 4, two lda/sta 16, then stepa's marker test
; (lda 4, cmp 2, bne 2) or stepb's count (dec zp 5, bne 3). Its cart reads:
; +2 before the WSYNC write, +3 at cycle 112, 7 bus cycles after the
; WSYNC's release at 105 (RAM's and POKEY's; the WSYNC write itself at 85,
; 89 on the LMS lines by the HRM's DMA, vsim's 79, 83; then ANTIC's window
; fetches), +4, +5. The stick (the header): PORTA read at the line's 3,
; written to VID_IN at 7 (an LMS line 9, a blank one 6, line 200 16)
loop
stepa	ldy VID_LINE+2		; the line's record: AUDC1
	sta WSYNC		; the cart: the next record
	sty AUDC1		; cycle 108
	lda VID_LINE+3		; the next record's AUDC2-4: this line's
	ldy PORTA		; the sticks, every line (the encoders' samples): read at 3 (a blank line 2),
	sty VID_IN		; written at 7 (an LMS or JVB line 9, blank 6, line 200 16): then sta's 4 and lda's 3
	sta AUDC2		; fetches, RAM, before the cart (the HRM's mode F fetches from 20: line 200 exactly 3)
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	lda MARKER		; every second line: still a video?
	cmp #MARK
	bne gone2
stepb	ldy VID_LINE+2
	sta WSYNC
stb	sty AUDC1		; (the split's way into step 200's tail)
	lda VID_LINE+3
	ldy PORTA
	sty VID_IN
	sta AUDC2
	lda VID_LINE+4
	sta AUDC3
	lda VID_LINE+5
	sta AUDC4
	dec CNT
	bne loop
	bvs fe0			; 2/3 V: loop 2's end (the split's sbc), clear through loop 1 (s0's clv): no X, no VCOUNT
; ---- the split: step 200, in scan line 199 (NES 191, the top slot's last
; line), from loop 1's end (bvs fe0 falls through: V clear). Free CPU
; cycles counted from the WSYNC release at 105 (a mode F line leaves 63, an
; LMS line 61, by the HRM's DMA; vsim's 64, 62): line 198's stepb 199 sty
; AUDC1 4, lda 4, the stick's 8, sta 4, two lda/sta 16, dec 5, bne 2, bvs 2,
; then here 12 + 4: its WSYNC write 61 of 63 (at 101; vsim's 97). Line 199
; after it: sta VID_FIELD at 107/108 (its playfield was fetched by 98: HRM
; 4.14), jmp stb's three fetches and sty AUDC1's opcode and operand (RAM;
; cycle 0, no DMA): 6-7 bus cycles not the cart's, then ANTIC's list fetch
; at line 200's cycle 1 from the bottom view. Step 200's tail is stepb's:
; AUDC1 at line 200's 2, AUDC2-4 from the bottom's record 0 (line 200's),
; the stick at 16 (then sta AUDC2's fetches, exactly 3, before the HRM's
; first playfield fetch at 20), its own dec CNT (hence 104, not 105), then
; loop 2 from stepa 201: its WSYNC write 59 of 61. The cart reads after:
; $D503 at line 200's cycle 8. The 400/800's core 1 works about 82 core
; cycles past the write's PHI2 fall: its next sample about 38 late, in the
; jmp's opcode fetch (RAM), as at the field end's write
split	lda LASTV		; 3   loop 2's pairs, steps 201 to LN-12, and this step's own dec in stepb's tail:
	sbc #104		; 2   LASTV - 104 (26 NTSC, 51 PAL; C = 1: step 198's cmp #MARK); V = 1 ($82, $9B less
	sta CNT			; 3   $68 overflow): loop 2 ends at bvs fe0
	ldy VID_LINE+2		; 4   line 200's AUDC1: the top slot's record 200, its last
	sta WSYNC		; 4   line 199: 61 of 63 cycles (the cart on its last record already: it stays there)
	sta VID_FIELD		; 4   cycle 107/108 of line 199: core 1 to the bottom slot, its record 0
	jmp stb			; 3   step 200's tail in stepb: AUDC1 at line 200's 2, the stick at 16, then loop 2
; the field's end, blank lines LN-12 to 0 (step(): a line each). LN-11 to
; LN-2: the record, one register a line (the owner's rule), lda (RD,x) /
; sta (WR,x) in rws, X 18 down to 0 two at a time (PORTA first, POT3 last);
; the marker between the two (lines LN-11, -9 .. -1: every second, as the
; loop's; LN-1's is the fade's end); POTGO in LN-1, after the pots
fe0	jsr step		; 3   LN-11 (line LN-12 has none: loop 2 ends on a pair)
fe	lda MARKER		; 4   the odd lines: still a video (the fade's end in LN-1, or the cart gone)?
	cmp #MARK		; 2   (C = 1 from here: bcs below)
	bne gone2		; 2
	txa			; 2   X < 0: the ten are written (line LN-1)
	bmi fv			; 2/3
	jsr rws			; 6   an odd line's register, then its step
	jsr rws			; 6   the even line's
	bcs fe			; 3   always: the cmp's C (rws and step move no C)
fv	sta POTGO		; 4   the pots' next scan, at cycle 61 (read LN-5 to LN-2: their next reads 258/308 lines on)
	lda VCOUNT		; a line late? (130/155 here; the 6502 counts its own lines: never early)
	cmp LASTV
fs	sta VID_FIELD		; 4   the cart: the next field's top, record 0. Before the test acts (STA
				;     leaves Z): a late 6502 steps core 1 off the bottom too, so its resync
				;     shows a top view; the tag's way in (Z clear: on to resync)
	bne resync		; 2 / 3 (RAM: 5 bus cycles not the cart's, then the tag's read)
	lda VID_LINE+6		; 4   the tag: a top's 0; 1 if core 1 missed or doubled a $D5F4 (on a
	bne fs			; 3   bottom now): one step more, to a top, then resync (Z clear), as resync's tag path
s0	jsr step		; 0 (its WSYNC took the cart to record 1)
	lda VID_LINE+$F8	; record 32's +0, 31 records on: the first picture line's PRIOR,
	sta PRIOR		; the field's, for all its lines; cycle ~46 of line 0 (blank)
	lda #$22		; line 0 (blank): normal playfield, display list DMA (off
	sta DMACTL		; until the first field: a black screen while the cart gets
	lda #<dlist		; ready), the list again (the 800XL needed it to start)
	sta DLISTL
	lda #>dlist
	sta DLISTH
	lda #100		; 2   loop 1: 100 stepb's (steps 1, 3 .. 199; stepa's 2 .. 198)
	sta CNT			; 3
	clv			; 2   loop 1 (V clear: its end falls into the split)
	ldx #18			; 2   the field end's first pointer (PORTA's), kept through both loops and the split
	jmp stepb		; 3   step 1 (loop 1 ends on a stepb, step 199, line 198)

; ---- in step with the beam (VCOUNT; HRM 4.10): VID_START at the end of
; line LN-2, step 0's WSYNC in LN-1. rz, rinit's way out (after a RESET
; too: the OS's until then): the record's pointers to zero page, RD's 40
rz	ldx #39			; 2
z	lda zsrc,x		; 4   (the window part, read as data)
	sta RD,x		; 4
	dex			; 2
	bpl z			; 3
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
	lda MARKER		; 4   (this instruction's 3 fetches: the cart's time for the write)
	cmp #MARK		; 2
	bne rw			; 2
	lda VID_LINE+6		; 4   record 0's tag: 0 a top slot, 1 a bottom (a RESET found core 1 there)
	beq s0			; 3   a top: on as before
	bne fs			; 3   a bottom: its next, a top, in line LN-1 at cycle ~15; then (Z clear)
				;     resync: a field with DMA off (rinit's), VID_START finds the top
rw	cmp #WAIT		; the cart had no field ready: again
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
	lda #3			; keyboard scanning on (as the OS leaves it), the pots' slow scan (bit 2 0)
	sta SKCTL
	jmp rz			; the record's pointers, then resync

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

; one input at the field's end: register X/2's (zsrc: POT3 at 0 up to PORTA at 18) into its $D5Ex, then the line's
; step. sta (WR,x)'s six cycles touch zero page alone before the write (sta $D5E0,x would read the cart first);
; after it dex, dex and step's ldy fetches: 7 bus cycles from RAM (every such write past refresh's 57: vertical
; blank's only DMA), then a cart read
rws	lda (RD,x)		; 6
	sta (WR,x)		; 6
	dex			; 2
	dex			; 2
; one scan line (the field's end's): as the loop's, the stick's pair too (written at the blank line's 6); stb, stepb's
; tail, is the split's way in
step	ldy VID_LINE+2
	sta WSYNC
	sty AUDC1
	lda VID_LINE+3
	ldy PORTA
	sty VID_IN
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
