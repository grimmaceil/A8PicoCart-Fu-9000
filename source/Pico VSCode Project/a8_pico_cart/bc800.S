/**
 * The cartridge engine, both machines: every cartridge image, 2K to 4 MB, of every type (bigcart.h's descriptions): two bare loops on
 * the Pico's two cores. Every byte the 6502 reads comes straight from the board's Boya BY25Q128 flash (the uncached XIP window) or, for
 * the bank that stays in sight, from a 16K buffer in RAM. bigcart.c makes the table, checks the image at the run's flash clock and
 * starts both loops; docs/400-800-PORT.md, "Carts over 128K".
 *
 * RAM code, entered once and never left (the cart's button resets the Pico). While the loops run nothing else does: interrupts off
 * on both cores, no call, no stack, no flash read but these (tests/ram_only.sh; the bus simulation watches every access).
 *
 * THE CLOCK (v0.3.30): 214.3 MHz, 4.667 ns a cycle, a bus cycle 119.7 of them; the flash at 107.1. (At 250/125 the flash lost reads
 * under load: docs/measurements/2026-12-24-margin.txt.)
 *
 * THE LOOKUP (the user's design). A view is what one state of the cartridge shows, 40 words: word 0 which 8Ks are the cart's, 2 and 3
 * where $A000's and $8000's RAM is (bank 3's; 0: a ROM), then a row for each 8K, the two in turn: a word for each 512-byte piece the
 * 8K lies in (a CAR's 16 bytes of header make 17 of them), = where the piece is (a file sector in flash, the block of $FF, a piece put
 * together in RAM, the buffer, the RAM itself) less the piece's offset in the 8K. The shared pointer names the view in sight: core 1
 * writes it, core 0 reads it. A read is
 *     byte = view[4 + 2 * ((A + hdr) >> 9) + S5][A]      (S5 high: $8000-$9FFF)
 * and INTERP0 does all of the index: the sample's A0-A12 and S5, and the header, go into its accumulator (added here: its own adder,
 * ACCUM0_ADD, has 24 bits, and S5 is bit 25), its result is the word's address. S5 stays in A as bit 25: the words of $8000's row are 0x02000000 less. So every type, 8K or 16K, ROM, buffer or
 * RAM, takes the same instructions.
 *
 * CORE 0: THE READ LOOP (bc_read; both machines). It looks for nothing: every bus cycle has ONE sample of the address, \at cycles after
 * the poll that sees pin S fall (where the address is in: bigcart.h, BC_AT_RAS, BC_AT_XL), the lookup, the load, the byte. Whether the
 * cycle is the cart's isn't asked: a load for nothing is thrown away, D0-D7's direction is core 1's. From the sample, X the flash's
 * byte (51-53: 50-52 measured with RX delay 1, the run has 2):
 *   ands 1, adds 1, str 1, ldr 1 (INTERP0), ldr 2 (the word), ldrb X, lsls 1, str 1, the sample's own 1:  9 + X = 62
 * and 0-2 for the poll. The cycle, from that poll: D0-D7 inputs 5 on (this core sees every fall; core 1 may be in a flash read); the
 * shared pointer \at - 3 on (core 1's store of a switch by data is 17 after the fall at the latest). After the byte: R/W: a write to
 * RAM in the view takes the 6502's byte at the fall; else the polls for pin S.
 *
 * CORE 1: THE BANK SIDE (bc8_bank; bc8_bankx, an XL/XE's: the same source with PHI2's low half in it), with its parameters behind it in
 * the 4K RAM bank at 0x20040000, where nothing of core 0's is (the shared pointer is in the one at 0x20041000). What a type is, is in
 * the views and in the switch table (256 words: the view that a value shows). Its clock is its SysTick, set to 0 at the fall (3-12
 * cycles after it). A cycle:
 * - THE SAMPLE, 2 cycles later on that clock than \at (bigcart.h, BC_AT1), with 0-4 more: 7 or more behind core 0's. A read of an 8K
 *   that counts: D0-D7 outputs 8 cycles on, long before core 0's byte (GPIO_OUT has the last one until then); inputs at the fall.
 * - A $D5xx access counts with pin S high, confirmed by a second sample (finding 4: CCTL comes late on a 400/800), until 8 cycles before
 *   the cycle's end. By address (A0-A7) or by count: the switch at once. By data: polls 4 cycles apart, three registers in turn; the
 *   sample two before the one with pin S low has the byte (finding 21); the pointer is stored 17 cycles after the fall at the latest,
 *   core 0 loads it 29 (XL/XE) or 34 after. Bounty Bob's banks switch at reads of the cartridge, seen at the sample (.L_sel).
 * - What else a switch needs, in the wait for the sample: the selects that count, RD4 and RD5 (word 0 of the view), the buffer's state.
 *   An 8K that is "off" has RD low and D0-D7 stay inputs there, whatever core 0 writes to GPIO_OUT. With bank 3 nothing goes off.
 * - THE BUFFER'S STEP, one a cycle, unless the cycle is a $D5xx access. Its flash read comes behind core 0's load, which is always the
 *   first in a cycle; it ends past the fall, so the next cycle gets its sample and D0-D7 but no step (.L_late3).
 * All of it must end 24 cycles before the cycle does, or core 1 gives the fall up and goes on from its clock (.L_chk, .L_late).
 *
 * AN XL/XE: pin S is PHI2, low for the cycle's first half (60 cycles), where a 400/800's RASTIME is low for 100-150 ns: low still at the
 * sample. So the sample's test for "not the cart's" leaves pin S out, and what ends in the first half waits for PHI2 high before the
 * polls for the fall (.L_rise). An XL/XE has no bank 3 and no $9FFC patch.
 *
 * THE BUFFER: 16K in RAM for the view in sight. Core 1 copies the view to one of its own and points the shared pointer there; then four
 * bytes every two bus cycles, a bank whole some 8300 of them (4.6 ms) after its stay, whatever the 6502 does. A piece that is whole in
 * the buffer: its word in that view becomes the buffer's place, and core 0's same lookup loads from RAM in 2 cycles, with no compare. A
 * switch: the shared pointer to the new view in the table; THE BUFFER STAYS with the view it has until the new one has been in sight
 * for 2048 bus cycles: then the fill starts again, for it. Back at the buffer's view before that (a bank away for a music call once a
 * frame, the cart off and on): core 1's own view again, the buffer's bytes at once (BC8_VIEW). An 8K that is RAM is left alone.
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
#define VIEW_FLAGS	0		/* a view's word 0 (bigcart.h, BC8_FLAGS): bit 0: S4 counts and RD4 is high, bit 1: S5 and RD5 */
#define VIEW_RAM	8		/* words 2 and 3: $A000's, $8000's 8K is RAM, there (0: no) */
#define VIEW_ROWS	16		/* words 4-37: the two rows' words in turn, $A000's first */
#define IN_ACCUM0	0x00	/* INTERP0, from r3 = SIO + 0x80 */
#define IN_BASE2	0x10
#define IN_FULL		0x28

@ =========================================================================
@ core 0: the read loop: void bc_read(uint32_t **shared, uint32_t hdr, uint32_t at) (hdr: the header + 1024: a view's rows are 4 words
@ in; at: 19 to 40)
@ r0 the sample, its A0-A12 and S5; r1 (lr) that mask; r2 the word's address, the byte; r3 (r12) INTERP0; r4 SIO; r5 hdr; r6 the view;
@ r7 the piece's word; r8 D0-D7; r9 the way into the nops, r11 from a write; sp the shared pointer's address
	.section	.ram_deferred.bc_read, "ax", %progbits
	.align	2
	.global	bc_read
	.thumb_func
	.type	bc_read, %function
bc_read:
	mov	sp, r0
	movs	r5, r1
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	movs	r3, #0x80
	adds	r3, r3, r4
	mov	r12, r3
	ldr	r1, =0x02001fff
	mov	lr, r1
	movs	r0, #0xff
	lsls	r0, r0, #13
	mov	r8, r0
	subs	r2, #12					@ the nops: at less the 12 cycles between the poll and the sample beside them
	lsls	r2, r2, #1
	adr	r0, .L_view
	subs	r0, r0, r2
	mov	r9, r0
	adds	r0, #14
	mov	r11, r0
@ ---- pin S high (an XL/XE's PHI2 may be low yet), then its fall: polls 3 cycles apart, as many as there are to it ----
.L_rise:
	ldr	r3, [r4, #GPIO_IN]
	lsls	r3, r3, #10				@ C = pin S
	bcc	.L_rise
.L_high:
	.rept	24
	ldr	r3, [r4, #GPIO_IN]
	lsls	r3, r3, #10
	bcc	.L_fell
	.endr
	b	.L_high
.L_fell:
	mov	r3, r8
	str	r3, [r4, #OE_CLR]			@ the cycle is over: D0-D7 inputs
	mov	r3, r12
	mov	pc, r9
	.rept	28
	nop
	.endr
	.align	2
.L_view:
	ldr	r6, [sp]				@ the view in sight
	str	r6, [r3, #IN_BASE2]
	ldr	r0, [r4, #GPIO_IN]			@ THE SAMPLE
	ands	r0, r1					@ A0-A12, S5
	adds	r2, r0, r5
	str	r2, [r3, #IN_ACCUM0]
	ldr	r2, [r3, #IN_FULL]			@ where the piece's word is
	ldr	r7, [r2]
	ldrb	r2, [r7, r0]			@ the byte (the core waits for the flash)
	lsls	r2, r2, #13
	str	r2, [r4, #GPIO_OUT]
	ldr	r2, [r4, #GPIO_IN]
	lsls	r3, r2, #9				@ C = R/W
	bcs	.L_rise
@ ---- a write: to RAM in the view, its select low: r2 = that 8K's place. The polls for the fall, 3 cycles apart, four registers in turn:
@ the sample three before the one with pin S low (9 cycles, 42 ns) has the 6502's byte and its address ----
	lsls	r3, r2, #7				@ C = S5, N = S4
	ldr	r2, [r6, #VIEW_RAM]
	bcc	1f
	ldr	r2, [r6, #VIEW_RAM + 4]
	bmi	2f
1:	cmp	r2, #0
	bne	3f
2:	b	.L_rise
3:	ldr	r0, [r4, #GPIO_IN]
	lsls	r3, r0, #10				@ C = pin S
	bcc	3b
	movs	r3, r0
	movs	r6, r0
	movs	r7, r0
4:	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcc	5f
	ldr	r3, [r4, #GPIO_IN]
	lsls	r1, r3, #10
	bcc	6f
	ldr	r6, [r4, #GPIO_IN]
	lsls	r1, r6, #10
	bcc	7f
	ldr	r7, [r4, #GPIO_IN]
	lsls	r1, r7, #10
	bcs	4b
	b	8f
5:	movs	r0, r3
	b	9f
6:	movs	r0, r6
	b	9f
7:	movs	r0, r7
8:	nop
	nop
9:	mov	r1, lr						@ 7 cycles from the poll, each way
	movs	r3, r0
	ands	r3, r1
	lsrs	r0, r0, #13				@ D0-D7
	strb	r0, [r2, r3]
	mov	r3, r12
	mov	pc, r11					@ (7 cycles later than from .L_fell: 7 nops fewer)
	.pool
	.size	bc_read, . - bc_read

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
#define P_COMP		12		/* (its own) the 8K being filled: a row's word less where its piece is, less 16: 16; $8000's: 16 - 0x02000000 */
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
#define P_STAY		56		/* the bus cycles another view than the buffer's must still stay before the buffer is its */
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
#define BC8_STAY	2048	/* (sf2's music call, a bank away once a frame: 492-787 bus cycles in all); every bus cycle counts but a $D5xx access (.L_sel) */
#define P_BBV		100		/* Bounty Bob: its 16 states' views, whole addresses as the switch table's (bigcart.h, bc8_view_at) */
#define P_SIZE		164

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
	movs	r3, #40					@ the view's words (4 a step)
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
4:	ldr	r3, [r1, #VIEW_FLAGS]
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
	BC8_FELL							@ (first: the next cycle's sample is timed from here)
	lsrs	r1, \s, #11
	ands	r1, r6					@ D7-D0, times 4
	add	r1, r9
	ldr	r1, [r1]
	str	r1, [r5]					@ THE SWITCH: 12-13 cycles after the sample that saw the fall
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
	mov	r3, r10
	ldr	r2, [sp, #P_CC_HI]
1:	ldr	r1, [r3, #CVR]				@ (5 cycles a turn)
	cmp	r1, r2
	bhi	1b
.L\name\()_smp:
	ldr	r0, [r4, #GPIO_IN]
	BC8_OE
@ ---- BC8_BUF: one step for the buffer, in a cycle that isn't the cart's ----
@ r0 = the scan's sample. S4, S5 and CCTL high (and not $x5xx: a bank write
@ whose CCTL is still to come): core 0's load is for nothing, but it is one, and first at the flash (v0.3.31 forgot it: this read, behind it,
@ ended past the cycle, and the next one, by a clock set late, ran into core 0's: a late byte). Four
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
	movs	r2, r1					@ past its end (the read had to wait): as after a step's read in the cart's own cycle
	BC8_FELL							@ (.L_late3): this cycle's sample and D0-D7, NO step; the polls take its fall
	b	.L\name\()_late3
8:	b	.L\name\()_other
	.if	\xl
@ ---- an XL/XE: pin S is PHI2, still low at the sample: its rise first, then the polls for its fall. By the time: until 80 cycles after
@ the fall as core 1 has it (the sample and 46: PHI2 rises 60 after its fall, and falls again 120 after it) a low PHI2 is this cycle's
@ first half; from then on PHI2 has risen, and a low one is the next fall, which the polls take ----
.L\name\()_rise:
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_CC_HI]
	subs	r2, #46
	cmp	r1, r2
	bls	2f
1:	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = PHI2
	bcc	1b
	b	.L\name\()_high
2:	b	.L\name\()_chk				@ (past the cycle's end? .L_late)
	.endif
@ ---- a select or CCTL low at the sample point (r0; a 400/800: a select): Bounty Bob: a read of $8FF6-$8FF9 picks $8000's 4K, of
@ $9FF6-$9FF9 $9000's: a switch like any other, to the view of the two (P_BBV) ----
.L\name\()_sel:
	ldr	r1, [sp, #P_BB]
	.if	\xl
	lsls	r2, r0, #11				@ C = CCTL
	bcs	3f
.L\name\()_cctl:							@ a $D5xx access: PHI2's rise, then its two samples at once. The time isn't asked: this is
	ldr	r0, [r4, #GPIO_IN]			@ the cycle just sampled (a write in the cycle after one that put RD4/RD5 on or off: its
	lsls	r2, r0, #10				@ sample is 72 cycles after the fall, and .L_rise and .L_high would take 48 more)
	bcc	.L\name\()_cctl
	b	.L\name\()_acc
3:	cmp	r1, #0
	bne	4f
	b	.L\name\()_step				@ (a cycle that is the cart's: the buffer's step)
4:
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
	lsls	r2, r2, #2				@ $9000's 4K
	movs	r0, #3
	ands	r3, r0
	b	2f
1:	movs	r0, #12
	ands	r3, r0
2:	orrs	r3, r2
	str	r3, [sp, #P_BBST]
	lsls	r3, r3, #2
	ldr	r1, [r1, r3]			@ the state's view: a whole address, as every type's switch has it
	str	r1, [r5]					@ THE SWITCH
	str	r1, [sp, #P_PEND]
	.if	\xl
	b	.L\name\()_rise
	.endif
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
.L\name\()_acc:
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
@ A 400/800, not Bounty Bob: THE FILL RUNS IN THE CART'S OWN CYCLES TOO, as an XL/XE's (.L_step there): four bytes every two bus cycles.
@ The stay's count runs here too; a piece's end, the 8K's last 16 bytes and the view's copy wait for a free cycle. THE READ starts 39
@ cycles before the cycle's end on core 1's clock, or as soon as the way here gets there, never before core 0's load (45 cycles after the
@ fall); the SSI serves them in turn. It ends after the fall: D0-D7 are let go 3 cycles later, before a 400/800 has the next cycle's
@ address, and before core 0's next load. The fall was not seen: core 1's time is set from the cycle's length (.L_late3), the next cycle
@ gets its sample and D0-D7 and NO step: the polls take its fall, the time is right again before the next read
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
	adds	r0, #39
2:	mov	r2, r10
	ldr	r2, [r2, #CVR]
	cmp	r2, r0
	bhi	2b					@ (39 cycles before the end on core 1's clock)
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
7:
	.if	\xl
@ An XL/XE: RD4 AND RD5 AT ONCE, if this view's 8Ks go on or off: 17 and 23 cycles after the pointer's store,
@ before the stay's logic, not after it (the bus simulation: 112-192 ns after PHI2's fall; before: 192-270). A real cartridge's
@ latch has them with the fall; the MMU makes S4/S5 of them and the address, and the next cycle's address comes
@ 100-140 ns after the fall (ANTIC's later): a read of the cartridge in the cycle right after an "on" write had its
@ select only with RD5, some 250 ns into the cycle (sf2's sample and raster interrupts switch the cart off and on
@ all the time, with ANTIC's fetches between). BC8_VIEW then finds the selects as they are and does nothing
	ldr	r3, [r1, #VIEW_FLAGS]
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
@ An XL/XE, not Bounty Bob: THE FILL RUNS IN THE CART'S OWN CYCLES TOO (a select low, CCTL high): a bank is whole in RAM some 8300 bus
@ cycles (4.6 ms) after its stay, whatever the 6502 does (sf2's text screens: 240 lines of display, 144 of them held by WSYNC in the
@ bank, the wait 1 cycle in 6 in RAM: some 1500 free cycles a frame). The steps that read no flash run as in a free cycle. THE FLASH READ
@ is asked for after core 0's load (40 cycles after the fall), and the SSI serves them in turn; it ends past the next fall and before core
@ 0's next load. D0-D7 are inputs 3 cycles after it, the four bytes of the read before go to the buffer then. The fall was not seen:
@ core 1's time is set as in .L_late, the next cycle gets its sample and D0-D7 and NO step: so four bytes every two cycles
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
@ ---- from .L_rise, a step that ended 80 cycles or more after the fall as core 1 has it (r1 = SysTick; core 1 has the fall 3-12 cycles
@ after it). Up to 24 cycles before the cycle's end on core 1's clock: the polls. Later the polls could take the fall late, and the next
@ cycle's sample with it (the view's copy in cycles on end: each later than the one before): wait until 5 before the end on core 1's
@ clock, where PHI2 has fallen, then .L_late ----
.L\name\()_chk:
	ldr	r2, [sp, #P_END]
	adds	r2, #24
	cmp	r1, r2
	bls	1f
	b	.L\name\()_high
1:	subs	r2, #19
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
	ldr	r3, [sp, #P_BB]			@ (in the wait for the sample below)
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
@ Bounty Bob: this sample to .L_sel, where alone its switches are seen (an access to $8FF6-$9FF9 here was lost
@ before v0.3.15, and the wrong 4K served from then on: the game's JSR $A001 (STA $8FF6), then LDA $9FF9 run from
@ RAM, a late step of the fill in a RAM cycle between; found 2026-12-20 on an XL/XE; a 400/800 comes here too since v0.3.32). .L_sel takes no step
@ for it, as here. The other types: 2 cycles more here, after D0-D7, long before PHI2's rise: no pin later
	cmp	r3, #0
	bne	2f
	b	.L\name\()_rise
2:	b	.L\name\()_sel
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
	lsls	r0, r0, #3
	ldr	r3, [sp, #P_COMP]
	adds	r2, r2, r3
	ldr	r3, [sp, #P_ROW]
	str	r2, [r3, r0]
	ldr	r2, =8208
	cmp	r1, r2
	beq	1f
	ldr	r0, [sp, #P_ADJ]
	adds	r0, r0, r1
	lsrs	r0, r0, #9
	lsls	r0, r0, #3
	ldr	r2, [r3, r0]
	ldr	r3, [sp, #P_COMP]
	subs	r2, r2, r3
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
@ 7: the view is copied: the shared pointer to it. The fill: $A000's 8K, then $8000's (for a type that shows nothing there: $FF from RAM)
	ldr	r3, [sp, #P_LIVE]
	str	r3, [r5]
	movs	r1, #0
	str	r1, [sp, #P_HALF]
	ldr	r0, [sp, #P_BUF]
	subs	r0, #16
	mov	lr, r0
	movs	r0, #16
@ an 8K's start (r3 the view, or 4 on; r0 its P_COMP): its first piece; RAM: nothing to fill
.L\name\()_half:
	str	r0, [sp, #P_COMP]
	ldr	r2, [r3, #VIEW_RAM]
	adds	r3, #VIEW_ROWS
	str	r3, [sp, #P_ROW]
	ldr	r1, [r3, #0]
	subs	r1, r1, r0
	mov	r12, r1
	movs	r1, #16
	cmp	r2, #0
	beq	1f
	movs	r1, #1
1:	mov	r11, r1
	b	.L\name\()_rise
@ the 8K is done: $8000's is next, the buffer's second; or all is
.L\name\()_whole:
	ldr	r0, [sp, #P_HALF]
	cmp	r0, #0
	bne	1f
	movs	r0, #1
	str	r0, [sp, #P_HALF]
	lsls	r0, r0, #13
	add	lr, r0
	ldr	r3, [sp, #P_LIVE]
	adds	r3, #4
	ldr	r0, =16 - 0x02000000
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
@ page's place in flash through the CACHED window: a hit is 2 cycles, as from RAM; a miss some 97 (the flash at the menu's 62.5 MHz: v0.3.31; 57 at 125 before), too late. So
@ this core puts the page after the one in sight into the cache, a 4-byte word in each bus cycle that isn't
@ $x5xx (A8-A12 not $15: core 0 loads nothing from flash in it, a $D5xx access being CCTL's), at the sample
@ point (a 400/800: the scan's; an XL/XE: BC8_XL_SAMPLE): the word is in some 100 cycles on, past the next fall (that cycle
@ reads none ahead: a word every other cycle, a page in 128, while the loader takes 3,584 for one), and some 40 before core 0's first
@ load in it (the sample point and 8 after its fall). 64 words a page (a miss fills only the word read, measured on the user's 800XL, v0.3.18: a line's other word was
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
