/**
 * The cartridge engine, a 400/800's and from v0.2.19 an XL/XE's too: every
 * cartridge image, 2K to 2 MB, of every type (bigcart.h's descriptions): two
 * bare loops on the purple Pico clone's two cores. THE MACHINE is the bank
 * side's bus timing and nothing else: its parameters (the sample point, the
 * cycle: bigcart.c, bigcart_park) and, where pin S is PHI2 (an XL/XE), a
 * wait for its rise before the polls for its fall (bc8_bankx: the bank side
 * assembled a second time with that; bc8_bank, a 400/800's, has the
 * instructions it had). The read loop is the same code on both: it never
 * looks at pin S in a read. An XL/XE has no bank 3 and no $9FFC patch: its
 * views have no RAM row and the image's own byte. Every byte the 6502 reads comes straight from the
 * board's Boya BY25Q128 flash (the uncached XIP window), found through the
 * view in sight: a row of words for each 8K. bigcart.c makes the views,
 * checks the image at the run's flash clock (clk_sys 250 MHz, the flash at
 * 125 MHz) and starts both loops; docs/400-800-PORT.md, "Carts over 128K".
 * Nothing of an image is loaded into RAM; the one 16K buffer below has the
 * bank in sight as core 1 gets to it.
 *
 * The read loop is the one loop for $8000-$BFFF, 8K at a time by what the
 * view's row says: a ROM in flash, a ROM in RAM (the buffer, a piece
 * bigcart.h put together), or RAM (bank 3: read and written, where the
 * cartridge shows nothing).
 *
 * RAM code, entered once and never left (the cart's button resets the Pico).
 * While the loops run nothing else does: interrupts off on both cores, no
 * call, no stack, no flash code, and no flash read but the bytes the 6502
 * asks for (tests/ram_only.sh; the bus simulation watches every access).
 * They serve bytes and take bank writes: they count, time and log nothing.
 *
 * THE LOOKUP (the user's design). A view is what one state of the
 * cartridge shows: a row for $A000-$BFFF, or two (the type shows
 * $8000-$9FFF, or bank 3's RAM is there): $8000-$9FFF's, then, 80 bytes
 * on, $A000-$BFFF's. A row has a word for each 512-byte piece its 8K lies
 * in, = where the piece is (a file sector in flash, the block of $FF, a
 * piece put together in RAM, the RAM itself), less the piece's offset in
 * the 8K. One word, the shared pointer, names the view in sight. Core 1
 * alone writes it, at a switch and never else; core 0 reads it. A read is
 *     A = A0-A12; piece = row[(A + hdr) >> 9]; byte = piece[A]
 * (hdr, r5: the file's header: 16 for a CAR, which puts the 8K's byte 0 at
 * offset 16 of its first piece, so an 8K touches 17 pieces and that one add
 * can't be saved; 0 for a file without one. A row is 20 words, 17 of them
 * used; word 17 says RAM, word 18 of a view which 8Ks are the cart's. The
 * words have the header in them, so the byte's place is the word + A0-A12.)
 *
 * CORE 0: THE READ LOOP (bc_read8: views of one row, $A000-$BFFF, S5;
 * bc_read16: of two, $8000-$BFFF, S4 and S5: a type that shows $8000-$9FFF,
 * and every type with bank 3's RAM). Its instructions and cycles are
 * v0.2.15's (the header from a register; a write's polls keep it). It writes one register, GPIO_OUT
 * (and a written byte to RAM that a row names): D0-D7's direction is core
 * 1's. Cycles of clk_sys, 4 ns; X: the flash load, 48-49 on the user's
 * board (phase 0: 20 flash clocks and the SSI's own 8-9): 192-196 ns; an
 * XL/XE's from 2026-12-12 through the XIP cache (bigcart.c, BC_NOCACHE): 2-3
 * cycles more for a byte the cache hasn't, 2 cycles, as from RAM, for one it has. In
 * brackets the loops before 2026-12-02's tightening.
 *
 * A read is two samples: sample 1's A0-A12 (ands: one instruction, and the
 * sample is gone) for the lookup, then sample 2 less that A0-A12: where the
 * two have the same address the result's A0-A12 are 0 and its other bits
 * are sample 2's, so one tst with A0-A12 | the select says "the same
 * address, and selected" (a borrow, where they differ, leaves a bit set in
 * A0-A12).
 *
 * The first read after the cart wasn't selected (the poll that sees S4/S5
 * low has sample 1):
 *   the poll            ldr lsls bcc(taken)                  5   16K, S4: ldr lsls bcc bpl(taken) 6, mov (its mask) 1
 *   the lookup          ands adds lsrs lsls                  4   16K, S5: adds 5 (its row)                       [5]
 *   the bank's row      ldr [sp]                             2   the shared pointer
 *   row[(A + 16) >> 9]  ldr                                  2
 *   sample 2            ldr                                  2
 *   the same, selected  subs tst bne                         3
 *   the byte            ldrb                                 X
 *   on D0-D7            lsls str                             3
 * from that poll's sample: 8K 19 + X [20], 16K S5 20 + X, S4 21 + X [21].
 * The poll adds 0-4 (16K 0-5), its last of eight 0-5 (0-6) [0-6, 0-7].
 * Only this read loads the shared pointer: a bank write is a cycle that
 * isn't the cart's, so the read after it is always a first read.
 *
 * A read after a read (the old byte stays on D0-D7 until the new one's store):
 *   the poll            ldr eors tst bne(taken)              6   5 a poll while nothing moves
 *   let the lines cross mov                                  1   (r7: the mask sample 2 is tested with; 16K: $A000's row)
 *   sample 1            ldr                                  2   A0-A12
 *   the lookup          ands adds lsrs lsls                  4                                                   [5]
 *   row[..]             ldr                                  2   16K: ldr ldr 4: both halves' (r6: $8000's row, r7: $A000's)
 *   8K: a cycle more    nop                                  1   between the samples
 *   sample 2            ldr                                  2
 *   8K: the same, selected   subs tst bne                    3                                                   [5]
 *   16K: which 8K       subs lsls, bcc(taken) or bcc bmi     4   S5 of sample 2: $A000; S4: $8000; neither: not the cart's
 *        the same       lsls bne                             2
 *   the byte            ldrb                                 X
 *   on D0-D7            lsls str                             3
 * from the sample of the poll that saw the address move: 8K 22 + X [24],
 * 16K 26 + X, both halves [25, 26]. The poll adds 0-5, its last of fourteen
 * 0-6 [0-7]. At the worst: 8K 77 cycles, 308 ns [80]; 16K 81 cycles,
 * 324 ns [82]; a first read 73, 292 ns (16K 76, 304 ns) [75, 77].
 *
 * What is between the address and the load, and why it stays:
 * - the mov's cycle: sample 1 comes 7 cycles (28 ns) after the poll, so
 *   that the lines that move after the first have crossed;
 * - sample 2 and its test: the 800's lines don't cross together, and a
 *   flash load started on a half-changed address costs the whole cycle.
 *   Sample 2 comes 9 cycles (36 ns; 16K: 10, 40 ns) after sample 1 [9 and
 *   7 cycles]: an address that stays that long is taken for
 *   the read's (the bus simulation holds a wrong one for 25 ns, and its
 *   polls come 4 cycles apart where the count is 5: the 8K loop's cycle
 *   between the samples and the 16K loop's two row loads before sample 2
 *   are for that; 16K banks gain no cycle by it). A sample 2 with another
 *   address: a new sample 1, and S4/S5 looked at (high: the polls for a
 *   select): 16 cycles to the next test;
 * - the selects come from sample 2, the later one: S4/S5 are the 74LS42's
 *   outputs, 15-30 ns behind the address. The cart has no A13: the test
 *   that tells $8000 from $A000 also tells that the cycle isn't the
 *   cart's, and that it must know.
 * After the byte: sample 3 (the address left, or the select: to the polls
 * for a select), R/W (after the store: nothing a read waits for), then
 * polls 5 cycles apart for the next address, for ever.
 *
 * RAM AND ROM FROM RAM: THE SAME READ. An 8K's row can name RAM: all its 17
 * words and word 17 = the RAM's address. Nothing in the read tells them
 * apart: the same instructions, and the load takes 2 cycles instead of X:
 * first read 21 (16K 22-23), after a read 24 (28). That is
 * emulate_atr400_b3's read (the loop proven on the user's 800 with bank 3's
 * RAM and BASIC's ROM from RAM: one pointer chosen, one byte fetched),
 * started when the select comes instead of at the scan's sample point.
 *
 * A WRITE (R/W low in sample 3; D0-D7 stay inputs: core 1). The row's word
 * 17 says whether its 8K is RAM. A ROM: nothing. RAM: as emulate_atr400_b3
 * latches it (finding 21): two polls for the address (as the hold's), then
 * polls 7 cycles apart until pin S falls (28 ns; the loop it copies: 28-32);
 * the sample two polls before the one with pin S low has the 6502's byte:
 * stored if its address is still the read's, 9 cycles from the poll that
 * saw the fall. Then twelve polls 5 cycles apart (240 ns): past pin S's low
 * time, to where the next cycle's address is on the bus. A line moved: a
 * read like any other, 4 cycles more than after a read. None moved: the
 * same place is written again (INC's second write), and the polls for pin S
 * take it.
 *
 * CORE 1: THE BANK SIDE (bc8_bank, or an XL/XE's bc8_bankx, with its
 * parameters behind it, copied from flash to the 4K RAM bank at 0x20040000
 * where nothing of core 0's is; the shared pointer is in the 4K bank at
 * 0x20041000). One loop for every type: what a
 * type is, is in the views and in the switch table bigcart.h makes of its
 * description. It watches pin S, the selects and CCTL:
 * - D0-D7 are outputs from the scan's sample point, if a select that counts
 *   is low in a read there (R/W high), to the pin S fall: on 8 cycles after
 *   that sample, before core 0's byte from flash (a byte from RAM is in
 *   GPIO_OUT by then and shows when they go on); inputs again 9 cycles after
 *   the sample that sees pin S low (the 6502 has taken the byte at PHI2's
 *   fall, a gate before pin S's), whatever the bus has then: the last
 *   cycle's address, select and R/W stay on it until the next address comes
 *   (the bus simulation, the user's 800: 62 ns after PHI2's fall at the
 *   latest). After the fill's read in the cart's own cycle: right after it,
 *   up to some 150 ns after the fall (.L_step).
 * - A $D5xx access counts from the scan's sample point to 10 cycles before
 *   the cycle's end (its own SysTick, cleared at the fall), pin S high,
 *   confirmed by a second sample (finding 4: CCTL comes late on a 400/800).
 * - THE SWITCH: the access's v (by address: A0-A7; by count: how many
 *   accesses, modulo the type's; by data: the byte written, at an address
 *   that counts) is looked up in the switch table, 256 words: the view that
 *   v shows, stored to the shared pointer; 0: nothing. By address: in the
 *   middle of the cycle, 42 cycles from the poll that has CCTL low [38]. By
 *   data: polls 4 cycles apart, three registers in turn (the third to the
 *   first: 5); the sample two before the one with pin S low has the byte
 *   (finding 21). From the pin S fall to the pointer's store: 0-5 cycles to
 *   the poll that sees it, 9-10 to the store: 15 cycles, 60 ns at most [14].
 *   Core 0 loads the pointer 7 cycles after the poll that sees S4/S5 low
 *   again: at 70 ns after that fall at the very earliest, 110-160 ns on the
 *   user's 800.
 * - What else a switch needs comes after the cycle's fall, in the wait for
 *   the sample point (5 cycles a cycle to see there is none; 14-20 for a
 *   view, 47 when its 8Ks go on or off, of the wait's 53): the fill from its
 *   start, and, from the view's word 18, the selects that count and RD4 and
 *   RD5. An 8K that is "off" has RD low and its select doesn't count: D0-D7
 *   stay inputs there whatever core 0 writes to GPIO_OUT (its row is the
 *   block of $FF). With bank 3 nothing goes off: the view has the RAM's row
 *   there, RD4 and RD5 stay high, both selects count.
 * - Bounty Bob (.Lb_sel): its banks switch at reads of the cartridge, so the
 *   view is changed in place, nine words: see there.
 * It reads GPIO, RAM and, for the buffer, flash.
 * - AN XL/XE (bc8_bankx): pin S is PHI2: low for the cycle's first half
 *   (279 ns, 70 cycles), where a 400/800's RASTIME is low for 100-150 ns.
 *   The fall is the same edge and everything is timed from it as on a
 *   400/800: the sample point BC8_XL_SAMPLE cycles on (53, fixed: no scan
 *   there; the address is in 140 ns after the fall at the latest and the
 *   MMU's S4/S5 with it, the sample comes 220 ns after it or later), D0-D7
 *   outputs 8 cycles after it in a read of the cart, the fill's step or
 *   Bounty Bob's copy from it. What differs: PHI2 is still low there. So the
 *   sample's test for "not the cart's" leaves pin S out (0x19 for 0x1b), and
 *   what ends in the cycle's first half goes through ten instructions
 *   (_rise) that wait for PHI2 high before the polls for the fall (_high):
 *   if it is less than 90 cycles since core 1 had the fall, three of them
 *   poll for the rise (0-5 cycles from the rise to the first poll for the
 *   fall); later PHI2 has risen, and the polls follow at once (a step that
 *   ran to the cycle's end must not wait out the next cycle's low half). The
 *   fill's flash step and Bounty Bob's copy end in the second half and go to
 *   the polls at once. A $D5xx
 *   access counts with PHI2 high, as with RASTIME high: from the rise on.
 *   D0-D7 inputs 9 cycles after the sample that sees PHI2 low, as on a
 *   400/800.
 *
 * THE BUFFER: 16K in RAM for the view in sight. Core 1 fills it in cycles
 * that are not the cart's: it decides at the scan's sample point (where
 * every loop of this firmware takes a cycle's selects), with S4, S5 and
 * CCTL high, so core 0 has no byte to load in that cycle. One such cycle
 * reads four bytes (flash, or a piece in RAM), the next stores them. And in
 * the cart's own cycles too (.L_step, both machines): the read late in the
 * cycle, behind core 0's load, the four bytes before it stored with it:
 * four bytes every two bus cycles, a bank whole some 8300 of them (4.6 ms)
 * after its stay whatever the 6502 does. From
 * the pin S fall: core 1 has it 13 cycles later at most, the sample 66
 * after that (the user's 800), the read starts 19 on and takes X: it ends
 * before the next fall, and core 0's next load can't start before the next
 * cycle's select and 16 cycles more. No flag passes between the cores, so
 * core 0 gives no cycle to it. After the read core 1 asks the time: within
 * the cycle, it polls pin S as ever; past its end (the read had to wait:
 * core 0 loading for an address that then left the cart), the fall has
 * been, and it waits what is left to the scan's sample point of the cycle
 * it is in. The steps that read no flash end before the fall. It first
 * copies the view to one of its own and points the shared pointer there;
 * when a piece is whole in the buffer, its word in that view becomes the
 * buffer's place: core 0's same lookup then loads the byte from RAM in 2
 * cycles instead of X, with no compare. A switch: the shared pointer to the
 * new view in the table; THE BUFFER STAYS with the view it has until the
 * new one has been in sight for 2048 bus cycles (the cart's own count
 * too): then the fill starts again, for it. Back at the buffer's view before that (a
 * bank away for a music call once a frame, the cart off and on): back to
 * core 1's own view, the buffer's bytes at once (BC8_VIEW). An 8K that is RAM (its row's word 17) is left
 * alone. An image of 16K or less is whole in the buffer after 8192
 * cycles that aren't the cart's at most.
 *
 * GPIO_IN: A0-A12 0-12, D0-D7 13-20, CCTL 21, pin S 22, R/W 23, S4 24, S5 25.
 */

	.syntax	unified
	.cpu	cortex-m0plus
	.thumb

#define GPIO_IN		0x04
#define GPIO_OUT	0x10
#define OE_SET		0x24
#define OE_CLR		0x28
#define ROW_RAM		68		/* a row's word 17 (bigcart.h, BC8_ROW_RAM): not 0: its 8K is RAM, at that address, and written */
#define ROW_FLAGS	72		/* a view's word 18 (BC8_ROW_FLAGS): bit 0: S4 counts and RD4 is high, bit 1: S5 and RD5 */
#define ROW2		80		/* a view's second row ($A000-$BFFF of two): a row's 20 words (BC8_ROW_WORDS; 32 before v0.3.12: each
						   use an imm8, the same encoding and cycles) */

@ =========================================================================
@ core 0: the read loop
@ r0 sample 1, then its A0-A12; r1 0x1fff (A0-A12; lr has it too; 16K, a
@ read after a read: sample 2 less r0); r2 the piece's word, then the byte;
@ r3 sample 2 less r0 (16K, a read after a read: $8000-$9FFF's word), in
@ the hold the read's sample 3; r4 SIO; r5 16 (the CAR header); r6 the bank's row; r7 the mask
@ in use: outside the hold A0-A12 | the select a sample 2 or 3 is tested
@ with (16K, a read after a read: $A000's row instead), in the hold r10; r8
@ A0-A12 | S5; r9 A0-A12 | S4; r10 A0-A12, R/W, S4, S5: what the hold's
@ polls compare; r11 (16K) r6 + ROW2: $A000-$BFFF's row; sp the shared
@ pointer's address

@ r2 = where the row has the piece of the byte at r0
	.macro	BC8_PIECE
	adds	r2, r0, r5				@ (the CAR file's header)
	lsrs	r2, r2, #9
	lsls	r2, r2, #2
	.endm

@ the byte at r0 of the piece \w to D0-D7, and on (\m: the mask for sample 3)
	.macro	BC8_OUT name, w=r2, m
	ldrb	r2, [\w, r0]			@ the byte (the core waits for the flash)
	lsls	r2, r2, #13
	str	r2, [r4, #GPIO_OUT]
	.ifnb	\m
	mov	r7, \m
	.endif
	b	.L\name\()_post
	.endm

@ The first read after the cart wasn't selected: r0 = the poll's sample with
@ this select low (sample 1), r7 = A0-A12 | this select; \half: ROW2 for
@ $A000-$BFFF's row of a 16K bank. Sample 2 must have the same address and
@ the select (a select can be low for a moment: not a read)
	.macro	BC8_FIRST name, half
	ands	r0, r1					@ A0-A12
	BC8_PIECE
	.if	\half
	adds	r2, #\half
	.endif
	ldr	r6, [sp]				@ the bank's row: the shared pointer
	ldr	r2, [r6, r2]			@ row[(A + 16) >> 9]
	ldr	r3, [r4, #GPIO_IN]		@ sample 2
	subs	r3, r3, r0
	tst	r3, r7
	bne	.L\name\()_again
	BC8_OUT	\name
	.endm

@ void \name(uint32_t **shared)
	.macro	BC8_READ name, two
	.section	.ram_deferred.\name, "ax", %progbits
	.align	2
	.global	\name
	.thumb_func
	.type	\name, %function
\name:
	mov	sp, r0						@ the shared pointer
	movs	r5, r1						@ the file's header: 16 (a CAR) or 0
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	ldr	r1, =0x00001fff				@ A0-A12
	mov	lr, r1
	ldr	r0, =0x02001fff				@ ... | S5
	mov	r8, r0
	.if	\two
	ldr	r0, =0x01001fff				@ ... | S4
	mov	r9, r0
	.endif
	ldr	r0, =0x03801fff				@ A0-A12, R/W, S4, S5
	mov	r10, r0
@ ---- not selected: polls for a select, 4 cycles apart (two selects: 5) ----
.L\name\()_idle0:
	mov	r7, r8
.L\name\()_idle:
	.rept	7
	ldr	r0, [r4, #GPIO_IN]
	lsls	r2, r0, #7				@ C = S5, N = S4
	bcc	.L\name\()_s5i
	.if	\two
	bpl	.L\name\()_s4i
	.endif
	.endr
	ldr	r0, [r4, #GPIO_IN]
	lsls	r2, r0, #7
	.if	\two
	bcc	.L\name\()_s5i
	bmi	.L\name\()_idle
.L\name\()_s4i:
	mov	r7, r9
	BC8_FIRST	\name, 0
.L\name\()_s5i:
	BC8_FIRST	\name, ROW2
	.else
	bcs	.L\name\()_idle
.L\name\()_s5i:
	BC8_FIRST	\name, 0
	.endif
@ ---- the byte is out ----
@ r0 = its A0-A12, r7 = A0-A12 | its select. Sample 3 (it stays in r3): the
@ address or the select gone during the load: not this cycle's byte. R/W
@ low: a write
.L\name\()_post:
	.if	\two
	mov	r1, lr						@ (a read after a read has sample 2 there)
	movs	r2, r6
	adds	r2, #ROW2
	mov	r11, r2						@ $A000-$BFFF's row
	.endif
	ldr	r3, [r4, #GPIO_IN]
	subs	r2, r3, r0
	tst	r2, r7
	bne	.L\name\()_idle0
	mov	r7, r10
	lsls	r2, r3, #9				@ C = R/W
	bcc	.L\name\()_wr
@ the hold: polls 5 cycles apart, until the address, R/W or a select moves
.L\name\()_hold:
	.rept	13
	ldr	r2, [r4, #GPIO_IN]
	eors	r2, r3
	tst	r2, r7
	bne	.L\name\()_s1x
	.endr
	ldr	r2, [r4, #GPIO_IN]
	eors	r2, r3
	tst	r2, r7
	beq	.L\name\()_hold
	nop								@ (as the branch the other polls take)
@ ---- a read after a read ----
.L\name\()_s1x:
	.if	\two
	mov	r7, r11						@ (the lines cross meanwhile)
	.else
	mov	r7, r8
	.endif
.L\name\()_s1w:
	ldr	r0, [r4, #GPIO_IN]			@ sample 1
.L\name\()_t0:
	ands	r0, r1					@ A0-A12
	BC8_PIECE
	.if	\two
	ldr	r3, [r6, r2]			@ row[(A + 16) >> 9] of $8000-$9FFF
	ldr	r2, [r7, r2]			@ ... and of $A000-$BFFF
	ldr	r1, [r4, #GPIO_IN]			@ sample 2, 10 cycles (40 ns) after sample 1
	subs	r1, r1, r0
	lsls	r1, r1, #7				@ C = S5, N = S4
	bcc	5f						@ $A000-$BFFF
	bmi	.L\name\()_none			@ neither: not the cart's
	lsls	r1, r1, #12				@ A0-A12 the same in both?
	bne	.L\name\()_again
	BC8_OUT	\name, r3, r9
5:	lsls	r1, r1, #12
	bne	.L\name\()_again
	BC8_OUT	\name, r2, r8
	.else
	ldr	r2, [r6, r2]			@ row[(A + 16) >> 9]
	nop							@ (sample 2 comes 9 cycles, 36 ns, after sample 1)
	ldr	r3, [r4, #GPIO_IN]			@ sample 2
	subs	r3, r3, r0
	tst	r3, r7					@ the same A0-A12, and S5 low?
	bne	.L\name\()_again
	BC8_OUT	\name
	.endif
@ sample 2 had another address, or the select was gone: a new sample 1, if
@ the cart is selected
.L\name\()_again:
	.if	\two
	mov	r1, lr
	movs	r7, r6
	adds	r7, #ROW2
	.endif
	ldr	r0, [r4, #GPIO_IN]
	lsls	r2, r0, #7				@ C = S5, N = S4
	bcc	.L\name\()_t0
	.if	\two
	bpl	.L\name\()_t0
	.endif
.L\name\()_none:
	.if	\two
	mov	r1, lr
	.endif
	b	.L\name\()_idle0
@ ---- a write ----
@ r3 = the sample (R/W low), r0 its A0-A12, r7 = r10. A ROM's 8K: nothing,
@ the hold. The RAM's: r2 = the byte's place. Polls 5 cycles apart, as in
@ the hold: another address, or a read: a read like any other (through 7:).
@ Two of them; then polls 7 cycles apart until pin S falls (it has been high
@ for 100 ns and more by then): the sample two polls before the one that
@ sees it low has the 6502's byte (finding 21; emulate_atr400_b3's
@ CAPTURE_WRITE), stored if its address is still the read's. Then twelve
@ polls, to where the scan samples a cycle's address: if no line has moved
@ the 6502 writes the same place again (INC's two writes), and the polls
@ for pin S take that byte too. (r1, r6 and r7 are the polls' here: r7 from
@ r10 after them, r6 from r12 and r1 at 7:)
.L\name\()_wr:
	.if	\two
	lsls	r2, r3, #7				@ N = S4
	bpl	1f						@ $8000-$9FFF: the first row
	movs	r2, #ROW_RAM + ROW2
	b	2f
1:	movs	r2, #ROW_RAM
2:	ldr	r2, [r6, r2]
	.else
	ldr	r2, [r6, #ROW_RAM]
	.endif
	cmp	r2, #0
	bne	1f
	b	.L\name\()_hold
1:	adds	r2, r2, r0
	mov	r12, r6
	b	.L\name\()_ww2
.L\name\()_ww:
	.rept	10
	ldr	r1, [r4, #GPIO_IN]
	eors	r1, r3
	tst	r1, r7
	bne	7f
	.endr
.L\name\()_ww2:
	.rept	2
	ldr	r1, [r4, #GPIO_IN]
	eors	r1, r3
	tst	r1, r7
	bne	7f
	.endr
	ldr	r0, [r4, #GPIO_IN]
	movs	r1, r0
3:	movs	r6, r1
	movs	r1, r0
	ldr	r0, [r4, #GPIO_IN]
	lsls	r7, r0, #10				@ C = pin S
	bcs	3b
	mov	r7, r10
	movs	r1, r6
	eors	r1, r3
	tst	r1, r7
	bne	.L\name\()_ww
	lsrs	r6, r6, #13				@ D0-D7
	strb	r6, [r2]
	b	.L\name\()_ww
7:	mov	r6, r12
	mov	r1, lr
	b	.L\name\()_s1x
	.pool
	.size	\name, . - \name
	.endm

	BC8_READ	bc_read8, 0
	BC8_READ	bc_read16, 1

@ =========================================================================
@ core 0 on a 400/800: THE TIMED READ LOOP (2026-12-24; docs/superpowers/specs/2026-12-24-cartridge-engine-214-design.md), at the
@ cartridges' own clock: 214.3 MHz, 4.667 ns a cycle, a bus cycle 119.7 of them, the flash at 107.1, a byte from it 50-52 (X).
@ It doesn't look for a moved address: every bus cycle has ONE sample of it, RAS_AT cycles after the poll that sees pin S low
@ (where the menu's scan starts: 180 ns), then the lookup, the load, the byte. Whether the cycle is the cart's isn't asked
@ first: a load for nothing is thrown away, and D0-D7's direction is core 1's. From the sample to the byte on D0-D7:
@   ldr 1, ands adds lsrs lsls 4, ldr 2, ldrb X, lsls str 2 = 9 + X; two selects: lsls bcc 2-3 more
@ and 0-2 for the poll that sees the fall. The address 180 ns after PHI2's fall: the byte 75-90 ns before the next.
@ The cycle, from that poll: D0-D7 inputs 5 on (this core always sees the fall; core 1 may be in a flash read); the shared
@ pointer RAS_AT - 2 on (core 1's store of a switch by data is 15 after the fall at the latest); the sample. After the byte: R/W:
@ a write goes on at _wr; a byte from flash: the polls for the fall, 10 cycles before it at the least; one from RAM: polls for
@ an address that comes late (a new lookup), then those.
@ r0 the sample, then its A0-A12; r1 (lr) 0x1fff; r2 the piece's place, the byte; r3 the sample after it; r4 SIO; r5 16 or 0
@ (the CAR header); r6 the bank's row (r7 \two: $A000-$BFFF's); r7 the piece's word; r8 D0-D7; r10
@ A0-A12, R/W, S4, S5; sp the shared pointer's address
#define RAS_AT		38
	.macro	RAS_BYTE name, row
	ands	r0, r1					@ A0-A12
	BC8_PIECE
	ldr	r7, [\row, r2]
	ldrb	r2, [r7, r0]			@ the byte (the core waits for the flash)
	lsls	r2, r2, #13
	str	r2, [r4, #GPIO_OUT]
	.endm
@ void \name(uint32_t **shared, uint32_t hdr)
	.macro	RAS_READ name, two
	.section	.ram_deferred.\name, "ax", %progbits
	.align	2
	.global	\name
	.thumb_func
	.type	\name, %function
\name:
	mov	sp, r0
	movs	r5, r1
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	ldr	r1, =0x00001fff
	mov	lr, r1
	movs	r0, #0xff
	lsls	r0, r0, #13
	mov	r8, r0
	ldr	r0, =0x03801fff
	mov	r10, r0
@ ---- pin S high: its fall, polls 3 cycles apart ----
.L\name\()_high:
	.rept	12						@ (36 cycles: from the byte to the fall are 23 at the most)
	ldr	r3, [r4, #GPIO_IN]
	lsls	r3, r3, #10				@ C = pin S
	bcc	.L\name\()_fell
	.endr
	b	.L\name\()_high
.L\name\()_fell:
	mov	r3, r8
	str	r3, [r4, #OE_CLR]			@ the cycle is over: D0-D7 inputs
	.rept	9						@ 6 cycles from the poll to here
	nop
	.endr
.L\name\()_put:						@ (from a write: 15)
	.rept	RAS_AT - 17 - 2 * \two
	nop
	.endr
	ldr	r6, [sp]				@ the bank's row: the shared pointer
	.if	\two
	movs	r7, r6
	adds	r7, #ROW2				@ $A000-$BFFF's
	.endif
	ldr	r0, [r4, #GPIO_IN]			@ THE SAMPLE
.L\name\()_new:
	.if	\two
	lsls	r3, r0, #7				@ C = S5
	bcc	5f
	RAS_BYTE	\name, r6
	b	.L\name\()_post
5:	RAS_BYTE	\name, r7
	.else
	RAS_BYTE	\name, r6
	.endif
@ ---- the byte is out ----
.L\name\()_post:
	ldr	r3, [r4, #GPIO_IN]
	lsls	r2, r3, #9				@ C = R/W
	bcc	.L\name\()_wr
	lsls	r2, r7, #3				@ C: the piece is in RAM (0x20......)
	bcc	.L\name\()_high
@ from RAM: early in the cycle. An address (or select) that moves now: its byte. 7 polls 6 apart, to some 100 cycles after the fall
	movs	r2, r3
	ands	r2, r1
	cmp	r2, r0
	bne	.L\name\()_late
	mov	r7, r10
	.rept	7
	ldr	r0, [r4, #GPIO_IN]
	lsls	r2, r0, #10
	bcc	.L\name\()_fell
	movs	r2, r0
	eors	r2, r3
	tst	r2, r7
	bne	.L\name\()_late0
	.endr
	b	.L\name\()_high
.L\name\()_late0:
	movs	r3, r0
.L\name\()_late:
	movs	r0, r3
	.if	\two
	movs	r7, r6
	adds	r7, #ROW2
	.endif
	b	.L\name\()_new
@ ---- a write (r3: the sample with R/W low) ----
@ To RAM in the view, the select low: r2 = that 8K's place; anything else: the fall. Polls 3 cycles apart, four registers in turn:
@ the sample three before the one with pin S low (9 cycles, 42 ns) has the 6502's byte and its address
.L\name\()_wr:
	lsls	r2, r3, #7				@ C = S5, N = S4
	.if	\two
	bcc	1f
	bmi	9f
	ldr	r2, [r6, #ROW_RAM]
	b	2f
1:	adds	r6, #ROW2
	ldr	r2, [r6, #ROW_RAM]
2:
	.else
	bcs	9f
	ldr	r2, [r6, #ROW_RAM]
	.endif
	cmp	r2, #0
	bne	1f
9:	b	.L\name\()_high
1:	ldr	r0, [r4, #GPIO_IN]
	movs	r3, r0
	movs	r6, r0
	movs	r7, r0
3:	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = pin S
	bcc	4f
	ldr	r3, [r4, #GPIO_IN]
	lsls	r1, r3, #10
	bcc	5f
	ldr	r6, [r4, #GPIO_IN]
	lsls	r1, r6, #10
	bcc	6f
	ldr	r7, [r4, #GPIO_IN]
	lsls	r1, r7, #10
	bcs	3b
	b	8f
4:	movs	r0, r3
	b	7f
5:	movs	r0, r6
	b	7f
6:	movs	r0, r7
8:	nop
	nop
7:	mov	r1, lr						@ 7 cycles from the poll, each way
	movs	r3, r0
	ands	r3, r1
	lsrs	r0, r0, #13				@ D0-D7
	strb	r0, [r2, r3]
	b	.L\name\()_put
	.pool
	.size	\name, . - \name
	.endm

	RAS_READ	bc_ras8, 0
	RAS_READ	bc_ras16, 1

@ =========================================================================
@ core 1: the bank side. Position-independent, in flash: bigcart.c copies
@ bc8_bank_start..bc8_bank_end (an XL/XE: bc8_bankx_...) to the RAM bank at
@ 0x20040000, fills in the parameters at its end (bc8_bank_par) and starts
@ core 1 at its start. BC8_BANK name, xl: xl 0: a 400/800 (pin S is RASTIME);
@ 1: an XL/XE (PHI2): the sample's mask and the wait for the rise, no more.
@ r4 SIO, r5 the shared pointer's address, r6 how the type switches (by
@ address or count: bit 31; by data: 0x3fc, D0-D7's place in a table's
@ index), r7 the selects that count (S4's and S5's bits; 0: the cart is off),
@ r8 D0-D7's mask, r9 the switch table, r10 this core's SysTick, sp the
@ parameters (bigcart.c's bc8_bank_t). r11 the fill's state: a, 16 to 8204:
@ the next four bytes' place, as the read loop counts it; a + 1: they are
@ read, and go to the buffer in the next step; 1: this 8K is done; 3: all
@ is; 5: the bank's row is being copied; 7: it is copied; 9: another view is
@ in sight and the buffer stays (BC8_VIEW). r12 the piece a is
@ in (the row's word less 16: the flash), lr the 8K's place in the buffer, less 16
#define CVR			8		/* SYST_CVR, from r10 */
#define P_LUT		0		/* the switch table: 256 words: the view an access's v shows, or 0: none */
#define P_SHARED	4
#define P_MASK		8		/* by address: bit 31; by data: 0x3fc (D0-D7, shifted to a word's place in the table) */
#define P_ROWSZ		12		/* a view: 80 bytes (one row) or 160 */
#define P_SEL		16		/* the selects that count at the start: S4's and S5's bits */
#define P_CC_HI		20		/* a $D5xx access counts while P_CC_LO < CVR <= P_CC_HI */
#define P_CC_LO		24
#define P_END		28		/* SysTick's value at the cycle's end */
#define P_BUF		32		/* the buffer */
#define P_LIVE		36		/* core 1's own view: 40 words */
#define P_HALF		40		/* the 8K being filled: 0, with two rows then 1 */
#define P_ROW		44		/* ... its row, in core 1's own */
#define P_COPY		48		/* words of the view still to copy, negative */
#define P_WORD		52		/* four bytes read, on their way to the buffer */
#define P_SMP		56		/* cycles from the fall, as core 1 has it, to the scan's sample point */
#define P_BANK		60		/* the view (in the table) the buffer is for */
#define P_ADJ		64		/* the file's header less 16: 0 or -16 */
#define P_AMASK		68		/* by data: the $D5xx addresses that count: amask, aval << 8 */
#define P_CNTN		72		/* by count: the count's top + 1 (0: not by count) */
#define P_CNT		76		/* ... the count */
#define P_BB		80		/* Bounty Bob: its states' views (P_BBV; 0: not that) */
#define P_BBST		84		/* ... the state: $8000's 4K bank, $9000's << 2 */
#define P_PEND		88		/* a view switched to in this cycle, to be taken up after its fall (0: none) */
#define P_GO		92		/* 0: wait (core 1 is started when the cartridge is made ready); not 0: ACTIVATE: go */
#define P_SAVE		96		/* the fill's state (r11) put aside while another view than the buffer's is in sight */
#define P_STAY		100		/* ... and the bus cycles that view must still stay before the buffer is its */
#define BC8_STAY	2048	/* (sf2's music call, a bank away once a frame: 492-787 bus cycles in all); every bus cycle counts but a $D5xx access (.L_sel) */
#define P_BBV		104		/* Bounty Bob: its 16 states' views, whole addresses as the switch table's (bigcart.h, bc8_view_at) */
#define P_SIZE		168

@ D0-D7 outputs, if in the sample r0 a select that counts is low and R/W
@ high (r1, r2)
	.macro	BC8_OE
	mvns	r1, r0
	tst	r1, r7
	beq	1f
	lsls	r1, r0, #9				@ C = R/W
	bcc	1f
	mov	r2, r8
	str	r2, [r4, #OE_SET]
1:
	.endm

@ SysTick counts from the fall (r1)
	.macro	BC8_FELL
	mov	r1, r10
	str	r1, [r1, #CVR]
	.endm

@ The fill starts again: the view to copy first (r2, r3)
	.macro	BC8_REFILL
	ldr	r3, [sp, #P_ROWSZ]
	lsrs	r3, r3, #2				@ the view's words: 20 or 40 (4 a step: 5 or 10 steps)
	rsbs	r3, r3, #0
	str	r3, [sp, #P_COPY]
	movs	r3, #5
	mov	r11, r3
	.endm

@ After a switch (the shared pointer has it already), r1 = the view: after the cycle's fall, in the wait for the
@ sample point (up to 47 cycles of its 53; the store itself is the only thing a switch does in its cycle). THE
@ BUFFER STAYS WITH ITS VIEW (P_BANK) until another has stayed in sight for BC8_STAY bus cycles (.L_stay):
@ a switch to another view puts the fill's state aside (P_SAVE; r12, lr and the buffer stay as
@ they are) and starts that count, from its start at every such switch (A, B, C: C's stay counts from C's
@ switch); the new view's bytes come from flash meanwhile. Back at the buffer's view: the state back, and the
@ shared pointer to core 1's own, if that is copied: what the buffer has is read from RAM in the next cycle, and
@ a fill under way goes on. (sf2's text screens: the bank away for its music once a frame; its loader: the cart
@ off and on for every byte.) At every switch, if the view's 8Ks go on or off: the selects that count, D0-D7
@ inputs, and RD4 and RD5 by their pads' output override in IO_BANK0's GPIO26_CTRL and GPIO27_CTRL (3: high, 2:
@ low; 5: the pin's function, SIO) (r0-r3)
	.macro	BC8_VIEW
	ldr	r2, [sp, #P_BANK]
	mov	r3, r11
	cmp	r1, r2
	bne	3f
	cmp	r3, #9					@ the buffer's view: back from another?
	bne	1f
	ldr	r3, [sp, #P_SAVE]
	mov	r11, r3
1:	cmp	r3, #5
	beq	4f
	cmp	r3, #7
	beq	4f
	ldr	r2, [sp, #P_LIVE]
	str	r2, [r5]
	b	4f
3:	cmp	r3, #9					@ another view: the fill's state aside, if it isn't
	beq	2f
	str	r3, [sp, #P_SAVE]
	movs	r3, #9
	mov	r11, r3
2:	movs	r3, #BC8_STAY >> 8
	lsls	r3, r3, #8
	str	r3, [sp, #P_STAY]
4:	ldr	r3, [r1, #ROW_FLAGS]
	lsls	r0, r3, #24				@ S4's and S5's bits
	cmp	r0, r7
	beq	5f
	movs	r7, r0
	mov	r2, r8
	str	r2, [r4, #OE_CLR]
	ldr	r2, =0x400140d4
	movs	r1, #1
	ands	r1, r3
	adds	r1, #2
	lsls	r1, r1, #8
	adds	r1, #5
	str	r1, [r2, #0]				@ RD4
	lsrs	r3, r3, #1
	adds	r3, #2
	lsls	r3, r3, #8
	adds	r3, #5
	str	r3, [r2, #8]				@ RD5
5:
	.endm

@ by data: a write. Polls 4 cycles apart, r0, r2 and r3 in turn (r3 to r0:
@ 5): the sample two before the one with pin S low has the byte. D0-D6 the
@ bank (16K banks: 256 bytes a row), D7 the cart off
	.macro	BC8_PUT s
	lsrs	r1, \s, #11
	ands	r1, r6					@ D7-D0, times 4
	add	r1, r9
	ldr	r1, [r1]
	str	r1, [r5]					@ THE SWITCH: 9-10 cycles after the sample that saw the fall
	.endm
@ An XL/XE's read for the buffer in a cycle that is the cart's: r1 = the state before it (a, or a + 1: four bytes
@ wait), r3 = the four bytes read: those that wait go to the buffer, r3 waits, the state is the next place's + 1
@ (r0, r1; not r2)
	.macro	BC8_KEEP
	lsls	r0, r1, #30
	beq	2f
	subs	r1, #1
	add	r1, lr
	ldr	r0, [sp, #P_WORD]
	str	r0, [r1, #0]
	mov	r0, lr
	subs	r1, r1, r0
	adds	r1, #4
2:	str	r3, [sp, #P_WORD]
	adds	r1, #1
	mov	r11, r1
	.endm
@ A piece's word in r2, for the bank side's own reads: one in flash is in the cached window (0x10......: the read
@ loop's bytes come through the XIP cache, bigcart.c): around the cache, through the window that allocates nothing
@ (0x13......), so that the buffer's fill pushes none of the read loop's lines out. One in RAM (0x20......): as it
@ is (r0). An XL/XE's only: a 400/800's views name the uncached window (its margin: bigcart.c)
	.macro	BC8_NOC
	lsrs	r0, r2, #29				@ RAM: 1
	subs	r0, #1
	lsrs	r0, r0, #30				@ flash: 3
	lsls	r0, r0, #24
	orrs	r2, r0
	.endm
	.macro	BC8_BANK name, xl
	.section	.text.\name, "ax", %progbits
	.align	2
	.global	\name\()_start, \name, \name\()_par, \name\()_end
\name\()_start:
	.thumb_func
	.type	\name, %function
\name:
	cpsid	i
	adr	r0, \name\()_par
	mov	sp, r0
1:	ldr	r0, [sp, #P_GO]				@ started at OPEN_ITEM, so that ACTIVATE has no core to start: the OS sizes the
	cmp	r0, #0						@ RAM, bank 3's with it, 0.2 ms after the launch
	beq	1b
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	ldr	r5, [sp, #P_SHARED]
	ldr	r6, [sp, #P_MASK]
	ldr	r7, [sp, #P_SEL]			@ the cart is on
	movs	r0, #0xff
	lsls	r0, r0, #13
	mov	r8, r0						@ D0-D7
	ldr	r0, [sp, #P_LUT]
	mov	r9, r0
	movs	r0, #3						@ the power-on view is whole in the buffer, and the shared pointer at core
	mov	r11, r0						@ 1's own view of it (bigcart.h, bc8_preload): nothing to fill
	ldr	r1, =0xe000e010				@ this core's SysTick: no interrupt, the core's clock
	mov	r10, r1
	movs	r0, #0
	str	r0, [r1, #0]
	ldr	r0, =0x00ffffff
	str	r0, [r1, #4]
	str	r0, [r1, #CVR]
	movs	r0, #5
	str	r0, [r1, #0]
@ ---- the cycle: the fall, the sample point, the fall ----
@ at the start: the first fall
	b	.L\name\()_rise
.L\name\()_fell:
	BC8_FELL
	mov	r2, r8
	str	r2, [r4, #OE_CLR]			@ the cycle is over: D0-D7 inputs
	ldr	r1, [sp, #P_PEND]			@ a switch in it?
	cmp	r1, #0
	beq	.L\name\()_wait
	b	.L\name\()_pend
@ to the scan's sample point, where the selects are surely in: D0-D7
@ outputs for the rest of the cycle, if it is a read of the cart (after a
@ bank write by data: from here)
.L\name\()_wait:
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_CC_HI]
	cmp	r1, r2
	bhi	.L\name\()_wait
.L\name\()_smp:
	ldr	r0, [r4, #GPIO_IN]
	BC8_OE
@ ---- BC8_BUF: one step for the buffer, in a cycle that isn't the cart's ----
@ r0 = the scan's sample. S4, S5 and CCTL high (and not $x5xx: a bank write
@ whose CCTL is still to come): core 0 loads nothing in this cycle. Four
@ bytes from flash, at a (r1): 12 cycles to the read, 12 from its end to the
@ polls for pin S. (A 400/800 leaves CCTL out of the first test: a $D5xx
@ access with CCTL low is sent to the polls by the $x5xx test, 13 cycles from
@ the sample, 1 fewer than through .L_sel, so that .L_sel's way to Bounty Bob's
@ copy, the 800's tightest, keeps its cycles with the cart's own step there)
	lsrs	r1, r0, #21				@ CCTL, pin S, R/W, S4, S5
	.if	\xl
	movs	r2, #0x19				@ (PHI2 is still low here)
	.else
	movs	r2, #0x1a
	.endif
	bics	r2, r1
	bne	.L\name\()_sel
	lsls	r1, r0, #19
	lsrs	r1, r1, #27
	cmp	r1, #0x15
	beq	.L\name\()_rise
	mov	r1, r11
	lsls	r3, r1, #30
	bne	8f							@ not a read's turn
	mov	r2, r12
	ldr	r3, [r2, r1]				@ four bytes: flash
	str	r3, [sp, #P_WORD]
	adds	r1, #1						@ (to the buffer in the next step)
	mov	r11, r1
	mov	r1, r10						@ the time: within the cycle: pin S as ever
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_END]
	cmp	r1, r2
	bhi	.L\name\()_high
	subs	r2, r2, r1				@ past its end (the read had to wait), by so many cycles: the fall has been.
	BC8_FELL							@ Its time: now; and what is left to the scan's sample point of this cycle
	ldr	r1, [sp, #P_SMP]
	subs	r1, r1, r2
	ble	2f
1:	subs	r1, #3					@ (3 cycles a turn)
	bhi	1b
2:	b	.L\name\()_smp
8:	b	.L\name\()_other
	.if	\xl
@ ---- an XL/XE: pin S is PHI2, still low at the sample point (bigcart.h, BC8_XL_SAMPLE) where a 400/800's
@ RASTIME is high again: its rise first, then the polls for its fall. By the time: until 90 cycles after the
@ fall as core 1 has it (the sample point and 37: PHI2 rises 70 after its fall, and falls again 140 after it:
@ 100 or more after core 1 had it) a low PHI2 is this cycle's first half; from then on PHI2 has risen, and a
@ low one is the next fall, which the polls take (a step that ran to the cycle's end: the view's copy after a
@ switch by data, whose sample point is 15 cycles late). Not from the fill's flash step or Bounty Bob's copy,
@ which end in the second half ----
.L\name\()_rise:
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_CC_HI]
	subs	r2, #37
	cmp	r1, r2
	bls	2f
1:	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = PHI2
	bcc	1b
	b	.L\name\()_high
2:	b	.L\name\()_chk				@ (past the cycle's end? .L_late)
	.endif
@ ---- a select or CCTL low at the sample point (r0; a 400/800: a select): Bounty Bob: an access to $8FF6-$8FF9 picks $8000's 4K,
@ to $9FF6-$9FF9 $9000's. The read loop may have this very view in its registers (the access is a read of the
@ cartridge, and so may the next cycle be: it loads the shared pointer only after a cycle that isn't the cart's),
@ so nothing is switched: the shared pointer stays at core 1's own view for good (bigcart.c starts it there), and
@ the nine words of the 4K that changes (the row's words 0-8 or 8-16; word 8 has both 4Ks' bytes) are copied
@ into it from the table's view of the two banks: the read loop loads a row's word anew at every read, this
@ cycle's long before the sample point, the next cycle's after its address has come. Then the fill from its start
@ (words that have the buffer's place already are copied onto themselves) ----
@ 71 cycles from the sample (72 before v0.3.13: its view by a shift, its views 256 bytes apart; now every type's views
@ are packed alike and its state's view is a whole address in its table, as the switch table's): done before the
@ cycle's fall (accesses to these places in cycles on end would else each take the fall later than the one before)
.L\name\()_sel:
	ldr	r1, [sp, #P_BB]
	.if	\xl
	lsls	r2, r0, #11				@ C = CCTL: a $D5xx access: its window is next, 5 cycles from here as it ever was (a
	bcc	.L\name\()_rise				@ switch by data in the cycle right after another is caught with no cycle to spare)
	cmp	r1, #0
	bne	3f
	b	.L\name\()_step				@ (a cycle that is the cart's: the buffer's step)
3:
	.else
	cmp	r1, #0
	beq	.L\name\()_step				@ (a select low, CCTL high: the cart's cycle, the buffer's step)
	.endif
	lsls	r2, r0, #7				@ N = S4
	bmi	.L\name\()_rise
	adds	r0, #10					@ A0-A11 + 10: $FF6-$FF9 are $000-$003 then, and nothing else is; their carry
	lsls	r2, r0, #20				@ flips A12's bit (2 cycles fewer than a compare with $FF6 from the pool)
	lsrs	r2, r2, #20
	cmp	r2, #3
	bhi	.L\name\()_rise
	ldr	r3, [sp, #P_BBST]
	lsls	r0, r0, #19				@ N = A12's bit after the carry: A12 low
	bmi	1f
	lsls	r2, r2, #2				@ $9000's 4K: the row's words 8-16
	movs	r0, #3
	ands	r3, r0
	orrs	r3, r2
	movs	r0, #32
	b	2f
1:	movs	r0, #12
	ands	r3, r0
	orrs	r3, r2
	movs	r0, #0
2:	str	r3, [sp, #P_BBST]
	lsls	r3, r3, #2
	ldr	r1, [r1, r3]			@ the state's view: a whole address, as every type's switch has it
	adds	r1, r1, r0				@ from: the table's view of the two
	ldr	r3, [sp, #P_LIVE]
	adds	r3, r3, r0				@ to: core 1's own
	.rept	3
	ldmia	r1!, {r0, r2, r6}
	stmia	r3!, {r0, r2, r6}
	.endr
	ldr	r6, [sp, #P_MASK]
	movs	r0, #7
	mov	r11, r0
@ pin S high: its fall, or CCTL low
	.if	\xl == 0
.L\name\()_rise:							@ (a 400/800: the same place: pin S is high at the sample point)
	.endif
.L\name\()_high:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = pin S, N = CCTL
	bcc	.L\name\()_fell
	bmi	.L\name\()_high
@ ---- a $D5xx access: CCTL low, pin S high. In the window? ----
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_CC_HI]
	cmp	r1, r2
	bhi	.L\name\()_high
	ldr	r2, [sp, #P_CC_LO]
	cmp	r1, r2
	bls	.L\name\()_high
	ldr	r0, [r4, #GPIO_IN]			@ two samples: CCTL, pin S, R/W and A0-A7 the same
	ldr	r1, [r4, #GPIO_IN]
	lsls	r2, r0, #10				@ C = pin S, N = CCTL
	bcc	.L\name\()_high
	bmi	.L\name\()_high
	eors	r1, r0
	ldr	r2, =0x00e000ff
	tst	r1, r2
	bne	.L\name\()_high
	cmp	r6, #0
	bpl	.L\name\()_data
@ by address: v = A0-A7; by count: the accesses so far
	uxtb	r1, r0
	ldr	r2, [sp, #P_CNTN]
	cmp	r2, #0
	beq	2f
	ldr	r1, [sp, #P_CNT]
	adds	r1, #1
	cmp	r1, r2
	blo	1f
	movs	r1, #0
1:	str	r1, [sp, #P_CNT]
2:	lsls	r1, r1, #2
	add	r1, r9
	ldr	r1, [r1]
	cmp	r1, #0
	beq	.L\name\()_rest					@ not this type's
	str	r1, [r5]					@ THE SWITCH: the view to the shared pointer
	str	r1, [sp, #P_PEND]
@ the rest of this cycle, to the fall
.L\name\()_rest:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcs	.L\name\()_rest
	b	.L\name\()_fell
	.pool
	.if	\xl == 0
@ ---- r0 = the sample, a select low, CCTL high (.L_sel) ----
@ A 400/800, not Bounty Bob: THE FILL RUNS IN THE CART'S OWN CYCLES TOO, its flash read late in the cycle, behind
@ core 0's load, as an XL/XE's (.L_step there): four bytes every two bus cycles, a bank whole some 8300 cycles
@ (4.6 ms) after its stay, whatever the 6502 does. The stay's count runs here too (the stay: 2048 bus cycles); a
@ piece's end, the 8K's last 16 bytes and the view's copy wait for a free cycle. Bounty Bob's way through .L_sel
@ keeps its cycles (the 800's tightest: its copy). The 800's numbers (the bus simulation at the user's 800's
@ timing: the address 180 ns after PHI2's fall, core 0's flash loads start up to 284 ns after it, 71 cycles):
@ - THE READ starts 45 cycles before the cycle's end on core 1's clock, or as soon as the way here gets there (from
@   the sample: 37 cycles, 44 with four bytes waiting; the sample is 58-66 after core 1 had the fall, 2-18 after
@   it): 101-128 cycles after pin S's fall. Never before core 0's load: one started later than 88 cycles after
@   PHI2's fall has its byte on the bus after the fall, too late whatever this read does. The SSI serves them in
@   turn: core 1's waits for core 0's (to 119 at the latest);
@ - it ends 150-178 after pin S's fall: after the fall, so D0-D7 are let go 3 cycles later, 55-171 ns after
@   PHI2's fall (125 behind core 0's load and core 1 at the fall 5 cycles late; the simulation: 153 at the latest),
@   where a 400/800 has the next cycle's address at 140-180 ns, the RAM cards' cycles kept off the cartridge's
@   side by the 74LS243s, and the 6502's writes on the bus from PHI2's rise, 279 ns (v0.2.30: 62 at the latest;
@   an EPROM cartridge holds the bus until its select is gone and its tDF: some 100 ns). The next cycle's first
@   load starts some 18 cycles after its address, past 200 ns, and finds the SSI free (this read ends by 160 ns);
@ - the fall was not seen: core 1's time is set from the cycle's length (.L_late3), the next cycle gets its sample
@   and D0-D7 and NO step: the polls take its fall, the time is right again before the next read. A $D5xx access
@   in that cycle counts from its sample point as ever, up to 40 cycles later than after a fall that was seen
.L\name\()_step:
	mov	r1, r11
	cmp	r1, #16
	blo	5f					@ 1, 3, 5, 7, 9
	movs	r2, r1					@ a: nothing waits for the buffer: the four bytes' place
	lsls	r3, r1, #30
	beq	1f
	adds	r2, #3					@ a + 1: four bytes wait; the next place, a + 4
	ldr	r0, [sp, #P_ADJ]
	adds	r0, r0, r2
	lsls	r0, r0, #23
	beq	9f					@ a piece's end (its store and the row's word): a free cycle's
	lsrs	r0, r1, #13
	bne	9f					@ ... or the 8K's (its last 16 bytes)
1:	mov	r3, r12
	adds	r3, r3, r2				@ ... in the piece
	lsrs	r0, r3, #29				@ (flash: 0x13......; RAM: 0x20......)
	bne	3f
	ldr	r0, [sp, #P_END]
	adds	r0, #45
2:	mov	r2, r10
	ldr	r2, [r2, #CVR]
	cmp	r2, r0
	bhi	2b					@ (45 cycles before the end on core 1's clock)
	ldr	r3, [r3]				@ four bytes: flash (after core 0's load, if it has one)
	mov	r2, r8
	str	r2, [r4, #OE_CLR]			@ the cycle is over: D0-D7 inputs
	mov	r0, r10
	ldr	r2, [r0, #CVR]				@ the time, for .L_late3;
	str	r0, [r0, #CVR]				@ ... SysTick counts from here
	BC8_KEEP
	b	.L\name\()_late3
3:	ldr	r3, [r3]				@ a piece in RAM (a view filled again has the buffer's own): no wait, the cycle goes on
	BC8_KEEP
9:	b	.L\name\()_rise
5:	cmp	r1, #9
	bne	9b					@ (1, 3, 5, 7: an 8K's end, the view's copy: a free cycle's)
	b	.L\name\()_stay				@ 9: the stay's count
	.endif
.L\name\()_data:
	lsls	r1, r0, #9				@ C = R/W
	bcs	.L\name\()_rest					@ a read of $D5xx: nothing
	ldr	r1, [sp, #P_AMASK]
	uxtb	r2, r1
	ands	r2, r0
	lsrs	r1, r1, #8
	cmp	r2, r1
	bne	.L\name\()_rest					@ not one of its addresses
	movs	r2, r0
	movs	r3, r0
1:	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = pin S
	bcc	5f
	ldr	r2, [r4, #GPIO_IN]
	lsls	r1, r2, #10
	bcc	6f
	ldr	r3, [r4, #GPIO_IN]
	lsls	r1, r3, #10
	bcs	1b
	BC8_PUT	r0
	b	7f
5:	BC8_PUT	r2
	b	7f
6:	BC8_PUT	r3
7:	mov	r2, r10
	str	r2, [r2, #CVR]				@ SysTick counts from the fall
	.if	\xl
@ An XL/XE: RD4 AND RD5 AT ONCE, if this view's 8Ks go on or off: 17 and 23 cycles after the pointer's store,
@ before the stay's logic, not after it (the bus simulation: 112-192 ns after PHI2's fall; before: 192-270). A real cartridge's
@ latch has them with the fall; the MMU makes S4/S5 of them and the address, and the next cycle's address comes
@ 100-140 ns after the fall (ANTIC's later): a read of the cartridge in the cycle right after an "on" write had its
@ select only with RD5, some 250 ns into the cycle (sf2's sample and raster interrupts switch the cart off and on
@ all the time, with ANTIC's fetches between). BC8_VIEW then finds the selects as they are and does nothing
	ldr	r3, [r1, #ROW_FLAGS]
	lsls	r0, r3, #24				@ S4's and S5's bits
	cmp	r0, r7
	beq	8f
	movs	r7, r0
	ldr	r2, =0x400140d4
	movs	r0, #1
	ands	r0, r3
	adds	r0, #2
	lsls	r0, r0, #8
	adds	r0, #5
	str	r0, [r2, #0]				@ RD4
	lsrs	r3, r3, #1
	adds	r3, #2
	lsls	r3, r3, #8
	adds	r3, #5
	str	r3, [r2, #8]				@ RD5
8:
	.endif
	b	.L\name\()_view
	.pool
@ ---- a switch in the cycle that ended (r1 = the view) ----
.L\name\()_pend:
	movs	r0, #0
	str	r0, [sp, #P_PEND]
.L\name\()_view:
	BC8_VIEW
	b	.L\name\()_wait
	.pool
	.pool
	.if	\xl
@ ---- r0 = the sample, a select low, CCTL high ----
@ An XL/XE, not Bounty Bob: THE FILL RUNS IN THE CART'S OWN CYCLES TOO (a select low, CCTL high: not a $D5xx
@ access, whose window is next): a bank is whole in RAM some 8300 bus cycles (4.6 ms) after its stay, whatever
@ the 6502 does (sf2's text screens: 240 lines of display, 144 of them held by WSYNC in the bank, the wait 1 cycle
@ in 6 in RAM: some 1500 free cycles a frame; a screen that changes faster than the fill took was read from
@ flash, late for ANTIC). The steps that read no flash (the stay's count: so the stay is 2048 bus cycles, 1.1 ms;
@ the view's copy, a piece's end) run as in a free cycle. THE FLASH READ comes late in the cycle, behind core 0's
@ load for it, and never before one:
@ - it starts 31 cycles after the sample (40 with four bytes waiting): 103-117 cycles after PHI2's fall. Core 0's
@   load, if this cycle's byte is from flash, started 30 cycles after the address at the latest (a read after a
@   read, 16K): 65 after the fall for the 6502's address (140 ns), 95 for an address 260 ns after it (ANTIC's at the
@   latest the simulation is run with). The SSI serves them in turn: core 1's waits for core 0's;
@ - it ends 152-168 after the fall (behind a load of core 0's for an address at 260 ns: 193 at the latest). The
@   next cycle's first load starts 183 after it at the earliest (the address 100 ns after its fall, a first read's
@   16 cycles to the load): 17 cycles to spare; behind that late load of core 0's the next one waits 10 at most;
@ - PHI2 has fallen meanwhile: D0-D7 are inputs 3 cycles after the read: 52-116 ns after the fall (behind core 0's
@   late load: 224 ns at the latest; a cartridge's EPROM holds the bus until its select is gone, 130-170 ns into
@   the next cycle, and its tDF more). The four bytes of the read before go to the buffer after it;
@ - the fall was not seen: core 1's time is set as in the free cycles' read that ran past the end (.L_late), the
@   next cycle gets its sample and D0-D7 and NO step: the polls take its fall, and the time is right again before
@   the next read (the cycle's length is known to a cycle only). So: four bytes every two cycles.
@ A piece's end and the view's copy run past the fall by up to 27 cycles: .L_rise sends them through .L_late too
.L\name\()_step:
	mov	r1, r11
	cmp	r1, #16
	blo	8f					@ 1, 3, 5, 7, 9
	lsls	r3, r1, #30
	beq	1f					@ a: nothing waits for the buffer
	ldr	r2, [sp, #P_ADJ]
	adds	r2, r2, r1
	adds	r2, #3
	lsls	r2, r2, #23
	beq	8f					@ a piece's end: its store and the row's word, no read with it
	lsrs	r2, r1, #13
	bne	8f					@ ... or the 8K's (its last 16 bytes)
1:	adds	r2, r1, #3
	lsrs	r2, r2, #2
	lsls	r2, r2, #2				@ the next four bytes' place: a, or behind the four that wait
	mov	r3, r12
	lsrs	r0, r3, #29				@ (flash: 0x13......; RAM: 0x20......)
	bne	3f
	ldr	r3, [r3, r2]				@ four bytes: flash (after core 0's load, if it has one)
	mov	r2, r8
	str	r2, [r4, #OE_CLR]			@ the cycle is over: D0-D7 inputs
	mov	r0, r10
	ldr	r2, [r0, #CVR]				@ the time, for .L_late3;
	str	r0, [r0, #CVR]				@ ... SysTick counts from here
	BC8_KEEP
	b	.L\name\()_late3
3:	ldr	r3, [r3, r2]				@ a piece in RAM (a view filled again has the buffer's own): no wait, the cycle goes on
	BC8_KEEP
	b	.L\name\()_rise
8:	b	.L\name\()_other
@ ---- from .L_rise, a step that ended 90 cycles or more after the fall as core 1 has it (r1 = SysTick; core 1
@ has the fall 8-13 cycles after it, later after a switch by data). Up to 22 cycles before the cycle's end on
@ core 1's clock (9 or more before PHI2's fall): the polls. Later the polls could take the fall late, and the next
@ cycle's sample with it (the view's copy in cycles on end: each later than the one before): wait until 6 before
@ the end on core 1's clock, where PHI2 has surely fallen (2-7 cycles ago, or more), then .L_late ----
.L\name\()_chk:
	ldr	r2, [sp, #P_END]
	adds	r2, #22
	cmp	r1, r2
	bls	1f
	b	.L\name\()_high
1:	subs	r2, #16
2:	mov	r1, r10
	ldr	r1, [r1, #CVR]
	cmp	r1, r2
	bhi	2b
@ ---- past the cycle's end, the fall not seen: D0-D7 inputs; core 1's time from now (r2: what it was); this
@ cycle's sample where .L_wait would have it (up to 4 cycles later), D0-D7 for it, and no step: its fall by the
@ polls ----
.L\name\()_late:
	mov	r2, r8
	str	r2, [r4, #OE_CLR]
	mov	r0, r10
	ldr	r2, [r0, #CVR]
	str	r0, [r0, #CVR]
	.endif
@ (both machines: after a step's flash read in the cart's own cycle, r2 = SysTick before it was set from now)
.L\name\()_late3:
	.if	\xl
	ldr	r3, [sp, #P_BB]			@ (in the wait for the sample below)
	.endif
	ldr	r1, [sp, #P_END]
	subs	r2, r1, r2				@ past the end by so many cycles, then
	ldr	r1, [sp, #P_CC_HI]
	adds	r2, r2, r1				@ ... the sample point that much sooner after "now"
	subs	r2, #4
1:	mov	r1, r10
	ldr	r1, [r1, #CVR]
	cmp	r1, r2
	bhi	1b
	ldr	r0, [r4, #GPIO_IN]
	BC8_OE
	.if	\xl
@ Bounty Bob: this sample to .L_sel, where alone its switches are seen (an access to $8FF6-$9FF9 here was lost
@ before v0.3.15, and the wrong 4K served from then on: the game's JSR $A001 (STA $8FF6), then LDA $9FF9 run from
@ RAM, a late step of the fill in a RAM cycle between; the XL/XE alone, found 2026-12-20). .L_sel takes no step
@ for it, as here. The other types: 2 cycles more here, after D0-D7, long before PHI2's rise: no pin later
	cmp	r3, #0
	bne	2f
	.endif
	b	.L\name\()_rise
	.if	\xl
2:	b	.L\name\()_sel
	.endif
@ ---- the steps that read no flash (r1 = the state) ----
.L\name\()_other:
	cmp	r1, #16
	blo	.L\name\()_code
@ the four bytes of the step before (r1 = their place + 1) to the buffer
	subs	r1, #1
	ldr	r3, [sp, #P_WORD]
	mov	r2, lr
	str	r3, [r2, r1]
	adds	r1, #4
	mov	r11, r1
	ldr	r0, [sp, #P_ADJ]
	adds	r0, r0, r1				@ (the place as the file counts it: without a header 16 less)
	lsls	r3, r0, #23
	beq	1f							@ a piece's end,
	lsrs	r3, r1, #13
	beq	.L\name\()_fh
	ldr	r3, =8208
	cmp	r1, r3
	bne	.L\name\()_fh						@ ... or the 8K's:
1:	subs	r0, #4					@ the piece is whole in the buffer: its word in the row to the buffer's place
	lsrs	r0, r0, #9
	lsls	r0, r0, #2
	ldr	r3, [sp, #P_ROW]
	adds	r2, #16						@ (a row's words have the 16 in them)
	str	r2, [r3, r0]
	ldr	r2, =8208
	cmp	r1, r2
	beq	1f
	ldr	r0, [sp, #P_ADJ]
	adds	r0, r0, r1
	lsrs	r0, r0, #9
	lsls	r0, r0, #2
	ldr	r2, [r3, r0]
	subs	r2, #16
	.if	\xl
	BC8_NOC
	.endif
	mov	r12, r2						@ the next piece
.L\name\()_fh:
	b	.L\name\()_rise
1:	movs	r1, #1					@ the 8K is done: the next step's
	mov	r11, r1
	b	.L\name\()_rise
.L\name\()_code:
	cmp	r1, #3
	beq	.L\name\()_fh						@ the buffer has all of the bank that isn't RAM
	cmp	r1, #1
	beq	.L\name\()_whole
	cmp	r1, #5
	beq	.L\name\()_copy
	cmp	r1, #9
	beq	.L\name\()_stay
@ 7: the row is copied: the shared pointer to it (core 0 finds it there at
@ its next first read). The fill, from the buffer's first 8K: with two
@ selects $A000-$BFFF's (the view's second row, ROW2 bytes on)
	ldr	r3, [sp, #P_LIVE]
	str	r3, [r5]
	movs	r1, #0
	str	r1, [sp, #P_HALF]
	ldr	r0, [sp, #P_BUF]
	subs	r0, #16
	mov	lr, r0
	ldr	r0, [sp, #P_ROWSZ]
	subs	r0, #ROW2				@ (0 with one row, ROW2 with two)
	adds	r3, r3, r0
@ an 8K's start, r3 = its row: its first piece; RAM (the row's word 17):
@ nothing to fill
.L\name\()_half:
	str	r3, [sp, #P_ROW]
	ldr	r2, [r3, #0]
	subs	r2, #16
	.if	\xl
	BC8_NOC
	.endif
	mov	r12, r2
	movs	r1, #16
	ldr	r2, [r3, #ROW_RAM]
	cmp	r2, #0
	beq	1f
	movs	r1, #1
1:	mov	r11, r1
	b	.L\name\()_rise
@ the 8K is done: all is; or with two selects $8000-$9FFF's 8K is next: the
@ row's first words, the buffer's second 8K
.L\name\()_whole:
	ldr	r0, [sp, #P_HALF]
	ldr	r3, [sp, #P_ROWSZ]
	lsrs	r3, r3, #7				@ (0: one row; 1: two)
	cmp	r0, r3
	bhs	1f
	adds	r0, #1
	str	r0, [sp, #P_HALF]
	movs	r0, #0x20
	lsls	r0, r0, #8
	add	lr, r0
	ldr	r3, [sp, #P_LIVE]
	b	.L\name\()_half
1:	movs	r1, #3
	mov	r11, r1
	b	.L\name\()_rise
@ 9: another view than the buffer's is in sight: one cycle more of its stay; the last: the buffer is its: the
@ fill from its start
.L\name\()_stay:
	ldr	r1, [sp, #P_STAY]
	subs	r1, #1
	str	r1, [sp, #P_STAY]
	bne	.L\name\()_fh
	ldr	r1, [r5]
	str	r1, [sp, #P_BANK]
	BC8_REFILL
	b	.L\name\()_rise
@ the bank's row, 4 words a step, to core 1's own (the shared pointer has
@ the table's until the copy is whole)
.L\name\()_copy:
	ldr	r1, [sp, #P_COPY]
	adds	r1, #4
	str	r1, [sp, #P_COPY]
	bne	1f
	movs	r0, #7					@ (these are the last)
	mov	r11, r0
1:	rsbs	r1, r1, #0
	lsls	r1, r1, #2
	ldr	r2, [r5]
	adds	r2, r2, r1
	ldr	r3, [sp, #P_LIVE]
	adds	r3, r3, r1
	.rept	2
	ldmia	r2!, {r0, r1}
	stmia	r3!, {r0, r1}
	.endr
	b	.L\name\()_rise
	.pool
	.align	2
\name\()_par:
	.space	P_SIZE
\name\()_end:
	.size	\name, . - \name
	.endm

	BC8_BANK	bc8_bank, 0
	BC8_BANK	bc8_bankx, 1

@ =========================================================================
@ core 1 beside THE FEED (the XEX loader's, a CAS's: bigcart.h; the RAM design's step 3, v0.3.14): the read-ahead.
@ Core 0's feed loop (feed_XEX_loader, its _ras, emulate_bank3) loads each byte the 6502 reads at $D5xx from the
@ page's place in flash through the CACHED window: a hit is 2 cycles, as from RAM; a miss some 57, too late. So
@ this core puts the page after the one in sight into the cache, a 4-byte word in each bus cycle that isn't
@ $x5xx (A8-A12 not $15: core 0 loads nothing from flash in it, a $D5xx access being CCTL's), at the sample
@ point (a 400/800: the scan's; an XL/XE: BC8_XL_SAMPLE): the line is in some 60 cycles on, long before core 0's
@ first load in the next cycle (the sample point and 8 after that cycle's fall: 85 cycles to spare on the user's
@ 800). 64 words a page (a miss fills only the word read, measured on the user's 800XL, v0.3.18: a line's other word was
@ core 0's miss, late, before v0.3.19). Core 0 writes each page the loader picks ($D501 written) into the inter-core FIFO; at
@ the start page 0 (the loader's first $D5xx read is milliseconds after ACTIVATE). Pages are halves of 512-byte
@ flash slots: two pages share cache lines' sets only if their addresses are equal modulo a way (8K), which no
@ page and the one after it are, so nothing fetched for the next page pushes the one in sight out. One for both
@ machines: an XL/XE's PHI2 is still low at the sample point, so the wait for pin S's fall first waits for it
@ high (a 400/800's RASTIME is high again by then). Position-independent, in flash: bigcart_park copies
@ xex_ahead_start..xex_ahead_end to the RAM bank at 0x20040000 and fills in its parameters (xex_ahead_t). r4 SIO,
@ r5 this core's SysTick, r6 the page to read ahead, r7 its next line's address, r3 its lines still to read
#define FIFO_ST		0x50
#define FIFO_RD		0x58
#define X_LIST		0		/* the sector list: the flash FS map's entries, 2 bytes a sector (bigcart.h) */
#define X_BASE		4		/* the window's address of the flash FS's slot 0 (the cached window; a CAS's copy in RAM) */
#define X_PAGES		8		/* the file's pages: none past them is read ahead */
#define X_SMP		12		/* SysTick's value at the sample point (it counts down from the fall) */
#define X_GO		16		/* 0: wait (core 1 is started when the file is made ready); ACTIVATE sets it */
#define X_SIZE		20
	.section	.text.xex_ahead, "ax", %progbits
	.align	2
	.global	xex_ahead_start, xex_ahead, xex_ahead_par, xex_ahead_end
xex_ahead_start:
	.thumb_func
	.type	xex_ahead, %function
xex_ahead:
	cpsid	i
	adr	r0, xex_ahead_par
	mov	sp, r0
1:	ldr	r0, [sp, #X_GO]
	cmp	r0, #0
	beq	1b
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	ldr	r5, =0xe000e010				@ this core's SysTick: no interrupt, the core's clock
	movs	r0, #0
	str	r0, [r5, #0]
	ldr	r0, =0x00ffffff
	str	r0, [r5, #4]
	str	r0, [r5, #CVR]
	movs	r0, #5
	str	r0, [r5, #0]
	movs	r6, #0					@ page 0 first
	b	.Lx_page
@ ---- the cycle: pin S high, its fall, the sample point ----
.Lx_high:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r0, r0, #10				@ C = pin S
	bcc	.Lx_high
.Lx_low:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r0, r0, #10
	bcs	.Lx_low
	str	r5, [r5, #CVR]				@ SysTick counts from the fall
	ldr	r2, [sp, #X_SMP]
1:	ldr	r1, [r5, #CVR]
	cmp	r1, r2
	bhi	1b						@ to the sample point
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #19
	lsrs	r1, r1, #27				@ A8-A12
	cmp	r1, #0x15
	beq	.Lx_fifo				@ $x5xx: core 0 may load from flash in this cycle
	cmp	r3, #0
	beq	.Lx_fifo				@ the page is in
	ldr	r1, [r7]				@ a word into the cache (every word: v0.3.18 on the user's 800XL, a miss fills the word read, not
	adds	r7, #4					@ its line: word 0 then a hit, word 1 a miss; one word a line left core 0 a late byte in 8)
	subs	r3, #1
@ ---- a page the loader picked (core 0's FIFO): the one after it is the next to read ahead ----
.Lx_fifo:
	ldr	r0, [r4, #FIFO_ST]
	lsrs	r0, r0, #1				@ C = VLD
	bcc	.Lx_high
	ldr	r6, [r4, #FIFO_RD]
	adds	r6, #1
.Lx_page:
	movs	r3, #0
	ldr	r0, [sp, #X_PAGES]
	cmp	r6, r0
	bhs	.Lx_fifo				@ none past the file (the loader's first page number, $FFFF, wraps to 0)
	lsrs	r0, r6, #1
	lsls	r0, r0, #1				@ the list's halfword of its file sector
	ldr	r1, [sp, #X_LIST]
	ldrh	r0, [r1, r0]
	lsls	r0, r0, #9
	ldr	r7, [sp, #X_BASE]
	adds	r7, r7, r0
	lsls	r0, r6, #31
	lsrs	r0, r0, #23				@ its half: (page & 1) << 8
	adds	r7, r7, r0
	movs	r3, #64					@ (64 words a page)
	b	.Lx_fifo
	.pool
	.align	2
xex_ahead_par:
	.space	X_SIZE
xex_ahead_end:
	.size	xex_ahead, . - xex_ahead
