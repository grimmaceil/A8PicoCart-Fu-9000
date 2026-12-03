/**
 * Carts over 128K on the 400/800: the engines, two bare loops on the purple
 * Pico clone's two cores. Every byte the 6502 reads comes straight from the
 * board's Boya BY25Q128 flash (the uncached XIP window), found through one
 * table in cart order. bigcart.c makes the table, checks the image through
 * it at the run's flash clock (clk_sys 266.4 MHz, the flash at 133.2 MHz) and starts
 * both loops; docs/400-800-PORT.md, "Carts over 128K".
 *
 * The read loop is the one loop for $8000-$BFFF, 8K at a time by what the
 * bank's row says: a ROM in flash, a ROM in RAM (BC8_BUF's buffer), or RAM
 * (bank 3: read and written; no cart over 128K has it in this build).
 *
 * RAM code, entered once and never left (the cart's button resets the Pico).
 * While the loops run nothing else does: interrupts off on both cores, no
 * call, no stack, no flash code, and no flash read but the bytes the 6502
 * asks for (tests/ram_only.sh; the bus simulation watches every access).
 * They serve bytes and take bank writes: they count, time and log nothing.
 *
 * THE LOOKUP (the user's design). The table has a row for each 8K of the
 * image, in cart order: a word for each 512-byte piece of the file the 8K
 * lies in, = where the piece is in flash, less the piece's offset in the
 * 8K. A bank's row is table + bank * 128 (16K banks: * 256: the row of
 * $8000-$9FFF, then the row of $A000-$BFFF). One word, the shared pointer,
 * names the row of the bank in sight. Core 1 alone writes it, at a $D5xx
 * bank write and never else; core 0 reads it. A read is
 *     a = A0-A12 + 16; piece = row[a >> 9]; byte = piece[a]
 * (16: the CAR file's header puts the 8K's byte 0 at offset 16 of its first
 * piece, so an 8K touches 17 pieces and that one add can't be saved; a row
 * is 32 words, 17 of them used, so that a bank's row is one shift.)
 *
 * CORE 0: THE READ LOOP (bc_read8: 8K banks at $A000-$BFFF, S5; bc_read16:
 * 16K banks at $8000-$BFFF, S4 and S5). It writes one register, GPIO_OUT
 * (and a written byte to RAM that a row names): D0-D7's direction is core
 * 1's. Cycles of clk_sys, 3.75 ns; X: the flash
 * load, 48-49 on the user's board (phase 0: 20 flash clocks and the SSI's
 * own 8-9).
 *
 * The first read after the cart wasn't selected (the poll that sees S4/S5
 * low has sample 1):
 *   the poll            ldr lsls bcc(taken)                  5   16K, S4: ldr lsls bcc bpl(taken) 6
 *   the lookup          lsls lsrs adds lsrs lsls             5   16K, S5: adds 6 (its row)
 *   the bank's row      ldr [sp]                             2   the shared pointer
 *   row[a >> 9]         ldr                                  2
 *   sample 2            ldr                                  2
 *   the same, selects too  eors tst bne                      3
 *   the byte            ldrb                                 X
 *   on D0-D7            lsls str                             3
 * from that poll's sample: 8K 20 + X, 16K 21 + X (the poll adds 0-4, 16K 0-5).
 * Only this read loads the shared pointer: a bank write is a cycle that
 * isn't the cart's, so the read after it is always a first read.
 *
 * A read after a read (the old byte stays on D0-D7 until the new one's store):
 *   the poll            ldr eors tst bne(taken)              6   5 a poll while nothing moves
 *   let the lines cross nop                                  1
 *   sample 1            ldr                                  2   A0-A12
 *   the lookup          lsls lsrs adds lsrs lsls ldr         7   row[a >> 9]
 *   sample 2            ldr                                  2
 *   A0-A12 the same?    eors lsls bne                        3
 *   the cart's? 8K:     lsls bcs                             2   S5 of sample 2
 *     16K: $8000: lsls bpl(taken) 3;  $A000: lsls bpl bcs adds 4 (its row)
 *   the byte            ldrb                                 X
 *   on D0-D7            lsls str                             3
 * from the sample of the poll that saw the address move: 8K 24 + X, 16K
 * $8000-$9FFF 25 + X, $A000-$BFFF 26 + X (the poll adds 0-5).
 *
 * What is between the address and the load, and why it stays:
 * - the nop: sample 1 comes 7 cycles (26 ns) after the poll, so that the
 *   lines that move after the first have crossed;
 * - sample 2 and its compare: the 800's lines don't cross together, and a
 *   flash load started on a half-changed address costs the whole cycle. A
 *   sample 2 with another address is the next try's sample 1: 13-16 cycles;
 * - the selects come from sample 2, the later one: S4/S5 are the 74LS42's
 *   outputs, 15-30 ns behind the address. (The engines before this took
 *   them from sample 1 and started again when they moved after it: a read
 *   of $8000-$9FFF after one of $A000-$BFFF, or the other way, then came
 *   64 ns later.) The cart has no A13: the branch that tells $8000 from
 *   $A000 also tells that the cycle isn't the cart's, and that it must know.
 * After the byte: sample 3 (the address left the cart during the load: to
 * the polls for a select), R/W (2 cycles, after the store: nothing a read
 * waits for), then polls 5 cycles apart for the next address, for ever.
 *
 * RAM AND ROM FROM RAM: THE SAME READ. An 8K's row can name RAM: all its 17
 * words = the RAM's address - 16. Nothing in the read tells them apart: the
 * same instructions, and the load takes 2 cycles instead of X: first read
 * 22 (16K 23), after a read 26-28. That is emulate_atr400_b3's read (the
 * loop proven on the user's 800 with bank 3's RAM and BASIC's ROM from
 * RAM: one pointer chosen, one byte fetched), started when the select
 * comes instead of at the scan's sample point: 4-10 cycles from its
 * sample to the byte there, and here the byte is on D0-D7 no later.
 *
 * A WRITE (R/W low in the read's sample; D0-D7 stay inputs: core 1). The
 * row's word 17 says whether its 8K is RAM. A ROM: nothing. RAM: as
 * emulate_atr400_b3 latches it (finding 21):
 *   the row's word 17      ldr cmp beq                       4   16K: movs lsls bpl adds ldr cmp beq 8-9
 *   the byte's place       adds mov b                        4
 *   the address stays      ldr eors tst bne                  5   a poll, twice (as the hold's)
 *   the polls' first samples  ldr movs                       3
 *   polls until pin S falls   movs movs ldr lsls bcs         7   a poll (26 ns; the loop it copies: 28-32)
 *   the sample two polls before the one with pin S low: its address still
 *   the read's?            mov movs eors tst bne             5
 *   its D0-D7 to the RAM   lsrs strb                         3
 * 9 cycles from the poll that saw the fall to the store's end. Then eleven
 * polls 5 cycles apart: to the scan's sample point, where the next cycle's
 * address is on the bus. A line moved: a read like any other, 1 cycle more
 * than after a read (27 + the load at most). None moved: the same place is
 * written again (INC's second write), and the polls for pin S take it.
 *
 * CORE 1: THE BANK SIDE (bc8_bank, with its parameters behind it, copied to
 * the 4K RAM bank at 0x20040000 where nothing of core 0's is; the shared
 * pointer is in the 4K bank at 0x20041000). It watches pin S, the selects
 * and CCTL:
 * - D0-D7 are outputs while the cart is selected in a read (R/W high), and
 *   inputs else: set at every poll while pin S is low (15 cycles apart:
 *   the address moves then), at its rise and at the scan's sample point.
 *   For a select that comes while pin S is low they are on 10-25 cycles
 *   after it, for a later one at the scan's sample point: before core 0's
 *   byte from flash in both cases (a byte from RAM is in GPIO_OUT by then
 *   and shows when they go on); and off as soon after the select goes.
 * - A $D5xx access counts from the scan's sample point to 8 cycles before
 *   the cycle's end (its own SysTick, cleared at the fall), pin S high,
 *   confirmed by a second sample (finding 4: CCTL comes late on a 400/800).
 * - By address (Atarimax, MegaMax): A0-A6 the bank, A7 the cart off: the
 *   row to the shared pointer at once, in the middle of the cycle.
 * - By data (MegaCart): the sample one poll before the last with pin S
 *   high has the byte (finding 21). From the pin S fall to the pointer's
 *   store: 0-7 cycles to the poll that sees it, 9 to the store: 60 ns at
 *   most. Core 0 loads the pointer 10 cycles after the poll that sees S4/S5
 *   low again; the 6502 keeps its address 30 ns and more after PHI2 (pin S
 *   falls ~10 ns after it) and the 74LS42 comes after that: that load is
 *   at 70 ns at the very earliest, 110-160 ns on the user's 800.
 * - The cart off: RD4/RD5 low, and no select counts: D0-D7 stay inputs,
 *   whatever core 0 writes to GPIO_OUT; on again at the next bank write.
 * It reads GPIO and RAM, never flash (BC8_BUF apart).
 *
 * BC8_BUF (the build "buf16"): one buffer in RAM for the bank in sight, 8K
 * or 16K. Core 1 fills it in cycles that are not the cart's: it decides at
 * the scan's sample point (where every loop of this firmware takes a
 * cycle's selects), with S4, S5 and CCTL high, so core 0 has no byte to
 * load in that cycle. One such cycle reads four bytes of flash, the next
 * stores them. From the pin S fall: core 1 has it 13 cycles later at most,
 * the sample 66 after that, the read starts 19 on and takes X: it ends at
 * the next fall (148) at the latest, and core 0's next load can't start
 * before the next cycle's select and 17 cycles more (29 cycles after that
 * fall on any 6502 bus, 58 on the user's 800). No flag passes between the
 * cores, so core 0 gives no cycle to it: its loop is the same in both
 * builds. After the read core 1 asks the time: within the cycle, it polls
 * pin S as ever (16 cycles after the fall at the latest; pin S is low for
 * 26 and more); past its end (the read had to wait: core 0 loading for an
 * address that then left the cart), the fall has been, and it waits what
 * is left to the scan's sample point of the cycle it is in. The steps that
 * read no flash end before the fall. It first copies the bank's row to a
 * row of its own and points the shared pointer there; when a piece is
 * whole in the buffer, its word in that row becomes the buffer's address:
 * core 0's same lookup then loads the byte from RAM in 2 cycles instead of
 * X, with no compare. A bank write: the shared pointer to the new bank's
 * row in the table, and the fill starts again (the same bank written
 * again: back to core 1's row). An 8K that is RAM (its row's word 17) is
 * left alone.
 *
 * GPIO_IN: A0-A12 0-12, D0-D7 13-20, CCTL 21, pin S 22, R/W 23, S4 24, S5 25.
 */

	.syntax	unified
	.cpu	cortex-m0plus
	.thumb

#ifndef BC8_BUF
#define BC8_BUF		0
#endif

#define GPIO_IN		0x04
#define GPIO_OUT	0x10
#define OE_SET		0x24
#define OE_CLR		0x28
#define ROW_RAM		68		/* a row's word 17 (bigcart.h, BC8_ROW_RAM): not 0: its 8K is RAM, and written */

@ =========================================================================
@ core 0: the read loop
@ r4 SIO, r6 the bank's row, r7 what the polls compare (A0-A12, R/W, S4,
@ S5), sp the shared pointer's address

@ r1 = A0-A12 of sample \s + 16: the byte's offset from its 8K's first piece
	.macro	BC8_ADDR s
	lsls	r1, \s, #19
	lsrs	r1, r1, #19
	adds	r1, #16					@ (the CAR file's header)
	.endm

@ r2 = where the row has r1's piece
	.macro	BC8_PIECE
	lsrs	r2, r1, #9
	lsls	r2, r2, #2
	.endm

@ the byte in \b to D0-D7, and on to the hold, the read's sample 2 (\s) in r3
	.macro	BC8_OUT name, b, s
	lsls	\b, \b, #13
	str	\b, [r4, #GPIO_OUT]
	.ifc	\s, r0
	movs	r3, r0
	.endif
	b	.L\name\()_post
	.endm

@ A read after a read. \s1: sample 1, \s2: the register for sample 2; \fail:
@ where a sample 2 with another address goes, as sample 1 in \s2. \two 0: 8K
@ banks; 1: 16K, the half from sample 2 ($8000-$9FFF: S4, the row's first
@ 32 words; $A000-$BFFF: S5, the next 32)
	.macro	BC8_NEXT name, two, s1, s2, fail
	BC8_ADDR	\s1
	BC8_PIECE
	.if	!\two
	ldr	r2, [r6, r2]			@ row[a >> 9]
	.endif
	ldr	\s2, [r4, #GPIO_IN]		@ sample 2
	eors	\s1, \s2
	lsls	\s1, \s1, #19			@ A0-A12 the same in both?
	bne	\fail
	lsls	\s1, \s2, #7			@ C = S5, N = S4
	.if	\two
	bpl	4f						@ $8000-$9FFF
	bcs	9f						@ neither: not the cart's
	adds	r2, #128				@ $A000-$BFFF's row
	ldr	r2, [r6, r2]
	ldrb	\s1, [r2, r1]			@ the byte (the core waits for the flash)
	BC8_OUT	\name, \s1, \s2
4:	ldr	r2, [r6, r2]
	.else
	bcs	9f						@ not the cart's
	.endif
	ldrb	\s1, [r2, r1]			@ the byte
	BC8_OUT	\name, \s1, \s2
9:	b	.L\name\()_idle
	.endm

@ The first read after the cart wasn't selected: r0 = the poll's sample with
@ this select low (sample 1); \half: 128 for $A000-$BFFF's row of a 16K
@ bank. Sample 2 must have the same address and selects (a select can be
@ low for a moment: not a read); else it is sample 1 of a read like any other
	.macro	BC8_FIRST name, half
	BC8_ADDR	r0
	BC8_PIECE
	.if	\half
	adds	r2, #\half
	.endif
	ldr	r6, [sp]				@ the bank's row: the shared pointer
	ldr	r2, [r6, r2]			@ row[a >> 9]
	ldr	r3, [r4, #GPIO_IN]		@ sample 2
	eors	r0, r3
	tst	r0, r7
	bne	8f
	ldrb	r0, [r2, r1]			@ the byte
	BC8_OUT	\name, r0, r3
8:	b	.L\name\()_t1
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
	ldr	r6, [sp]
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	ldr	r7, =0x03801fff				@ A0-A12, R/W, S4, S5
@ ---- not selected: polls for a select, 4 cycles apart (two selects: 5) ----
.L\name\()_idle:
	.rept	8
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #7				@ C = S5, N = S4
	bcc	.L\name\()_s5i
	.if	\two
	bpl	.L\name\()_s4i
	.endif
	.endr
	b	.L\name\()_idle
	.if	\two
.L\name\()_s4i:
	BC8_FIRST	\name, 0
.L\name\()_s5i:
	BC8_FIRST	\name, 128
	.else
.L\name\()_s5i:
	BC8_FIRST	\name, 0
	.endif
@ ---- the byte is out ----
@ r3 = the read's sample 2, r1 and r2 its lookup. Sample 3: the address or
@ the select gone during the load: not this cycle's byte. R/W low: a write
.L\name\()_post:
	ldr	r0, [r4, #GPIO_IN]
	eors	r0, r3
	tst	r0, r7
	bne	.L\name\()_idle
	lsls	r0, r3, #9				@ C = R/W
	bcc	.L\name\()_wr
@ the hold: polls 5 cycles apart, until the address or a select moves
.L\name\()_hold:
	.rept	14
	ldr	r1, [r4, #GPIO_IN]
	eors	r1, r3
	tst	r1, r7
	bne	.L\name\()_s1x
	.endr
	b	.L\name\()_hold
@ ---- a read after a read ----
.L\name\()_s1x:
	nop								@ (the lines cross)
.L\name\()_s1w:
	ldr	r0, [r4, #GPIO_IN]			@ sample 1
.L\name\()_t0:
	BC8_NEXT	\name, \two, r0, r3, .L\name\()_t1
.L\name\()_t1:							@ sample 1 again: in r3; then in r0
	BC8_NEXT	\name, \two, r3, r0, .L\name\()_t0
@ ---- a write ----
@ r3 = the sample (R/W low), r1 and r2 its lookup. A ROM's 8K: nothing, the
@ hold. The RAM's: r2 + r1 is the byte's place. Polls 5 cycles apart, as in
@ the hold: another address, or a read: a read like any other (through 7:,
@ a cycle more than from the hold). Two of them; then polls 7 cycles apart
@ until pin S falls (it has been high for 100 ns and more by then): the
@ sample two polls before the one that sees it low has the 6502's byte
@ (finding 21; emulate_atr400_b3's CAPTURE_WRITE), stored if its address is
@ still the read's. Then eleven polls, to where the scan samples a cycle's
@ address: if no line has moved the 6502 writes the same place again (INC's
@ two writes), and the polls for pin S take that byte too
.L\name\()_wr:
	.if	\two
	movs	r0, #ROW_RAM
	lsls	r5, r3, #7				@ N = S4
	bpl	1f						@ $8000-$9FFF: the first row
	adds	r0, #128
1:	ldr	r0, [r6, r0]
	.else
	ldr	r0, [r6, #ROW_RAM]
	.endif
	cmp	r0, #0
	beq	.L\name\()_hold
	adds	r2, r2, r1
	mov	r8, r6
	b	.L\name\()_ww2
.L\name\()_ww:
	.rept	9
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
3:	movs	r5, r1
	movs	r1, r0
	ldr	r0, [r4, #GPIO_IN]
	lsls	r6, r0, #10				@ C = pin S
	bcs	3b
	mov	r6, r8
	movs	r1, r5
	eors	r1, r3
	tst	r1, r7
	bne	.L\name\()_ww
	lsrs	r5, r5, #13				@ D0-D7
	strb	r5, [r2]
	b	.L\name\()_ww
7:	b	.L\name\()_s1w
	.pool
	.size	\name, . - \name
	.endm

	BC8_READ	bc_read8, 0
	BC8_READ	bc_read16, 1

@ =========================================================================
@ core 1: the bank side. Position-independent: bigcart.c copies
@ bc8_bank_start..bc8_bank_end to the RAM bank at 0x20040000, fills in the
@ parameters at its end (bc8_bank_par) and starts core 1 at its start.
@ r4 SIO, r5 the shared pointer's address, r6 the bank number's bits, r7
@ the selects that count (S5, with 16K banks S4 too; 0: the cart is off),
@ r8 D0-D7's mask, r9 the table, r10 this core's SysTick, sp the parameters
@ (bigcart.c's bc8_bank_t). BC8_BUF: r11 the fill's state: a, 16 to 8204:
@ the next four bytes' place, as the read loop counts it; a + 1: they are
@ read, and go to the buffer in the next step; 1: this 8K is done; 3: all
@ is; 5: the bank's row is being copied; 7: it is copied. r12 the piece a is
@ in (the row's word: the flash), lr the 8K's place in the buffer, less 16
#define CVR			8		/* SYST_CVR, from r10 */
#define P_TABLE		0
#define P_SHARED	4
#define P_MASK		8
#define P_BANK		12		/* THE BANK'S NUMBER: its one place. Only a bank write changes it */
#define P_SHIFT		16		/* 7: a bank's row is 128 bytes (8K banks); 8: 256 */
#define P_BY_ADDR	20		/* the bank from a $D5xx access's address; 0: from the byte written */
#define P_SEL		24		/* the selects: S5's bit, with 16K banks S4's too (RD4 then goes with RD5) */
#define P_CC_HI		28		/* a $D5xx access counts while P_CC_LO < CVR <= P_CC_HI */
#define P_CC_LO		32
#if BC8_BUF
#define P_END		36		/* SysTick's value at the cycle's end */
#define P_BUF		40		/* the buffer */
#define P_LIVE		44		/* core 1's own row: 64 words */
#define P_HALF		48		/* the 8K being filled: 0, with 16K banks then 1 */
#define P_ROW		52		/* ... its row, in core 1's own */
#define P_COPY		56		/* words of the bank's row still to copy, negative */
#define P_WORD		60		/* four bytes read, on their way to the buffer */
#define P_SMP		64		/* cycles from the fall, as core 1 has it, to the scan's sample point */
#define P_SIZE		68
#else
#define P_SIZE		36
#endif

@ D0-D7's direction, from the sample r0: outputs while a select that counts
@ is low and R/W high (r1, r2)
	.macro	BC8_OE
	mvns	r1, r0
	mov	r2, r8
	tst	r1, r7
	beq	1f
	lsls	r1, r0, #9				@ C = R/W
	bcc	1f
	str	r2, [r4, #OE_SET]
	b	2f
1:	str	r2, [r4, #OE_CLR]
2:
	.endm

@ SysTick counts from the fall (r1)
	.macro	BC8_FELL
	mov	r1, r10
	str	r1, [r1, #CVR]
	.endm

@ RD5, with 16K banks RD4 too, driven \rd (3 high, 2 low): the pads' output
@ override in IO_BANK0's GPIO27_CTRL and GPIO26_CTRL (r0, r2, r3)
	.macro	BC8_RD rd
	ldr	r2, =0x400140d4
	movs	r0, #\rd
	lsls	r0, r0, #8
	adds	r0, #5					@ (the pin's function: SIO)
	str	r0, [r2, #8]
	ldr	r3, [sp, #P_SEL]
	lsls	r3, r3, #8				@ C = S4 counts
	bcc	1f
	str	r0, [r2, #0]
1:
	.endm

@ BC8_BUF: the fill starts again: the bank's row to copy first (r2, r3)
	.macro	BC8_REFILL
#if BC8_BUF
	ldr	r2, [sp, #P_SHIFT]
	movs	r3, #1
	lsls	r3, r2
	lsrs	r3, r3, #2				@ the row's words: 32 or 64
	rsbs	r3, r3, #0
	str	r3, [sp, #P_COPY]
	movs	r3, #5
	mov	r11, r3
#endif
	.endm

@ After a bank write (the shared pointer has the row already), r1 = the
@ bank: its number to its one place; BC8_BUF: another bank than before: the
@ fill from its start; the cart on, if it was off. Then to \done
	.macro	BC8_ON done
	ldr	r2, [sp, #P_BANK]
	str	r1, [sp, #P_BANK]			@ the bank's number
#if BC8_BUF
	cmp	r1, r2
	bne	3f
	mov	r2, r11						@ the same bank again: back to core 1's row, if that is copied
	cmp	r2, #5
	beq	5f
	cmp	r2, #7
	beq	5f
	ldr	r2, [sp, #P_LIVE]
	str	r2, [r5]
	b	5f
3:	BC8_REFILL
5:
#endif
	cmp	r7, #0
	beq	4f
	b	\done
4:	ldr	r7, [sp, #P_SEL]
	BC8_RD	3
	b	\done
	.endm

@ ... the cart off, if it was on: no select counts, D0-D7 inputs
	.macro	BC8_OFF done
	cmp	r7, #0
	bne	4f
	b	\done
4:	movs	r7, #0
	mov	r2, r8
	str	r2, [r4, #OE_CLR]
	BC8_RD	2
	b	\done
	.endm

	.section	.ram_deferred.bc8_bank, "ax", %progbits
	.align	2
	.global	bc8_bank_start, bc8_bank, bc8_bank_par, bc8_bank_end
bc8_bank_start:
	.thumb_func
	.type	bc8_bank, %function
bc8_bank:
	cpsid	i
	adr	r0, bc8_bank_par
	mov	sp, r0
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	ldr	r5, [sp, #P_SHARED]
	ldr	r6, [sp, #P_MASK]
	ldr	r7, [sp, #P_SEL]			@ the cart is on
	movs	r0, #0xff
	lsls	r0, r0, #13
	mov	r8, r0						@ D0-D7
	ldr	r0, [sp, #P_TABLE]
	mov	r9, r0
	BC8_REFILL
	ldr	r1, =0xe000e010				@ this core's SysTick: no interrupt, the core's clock
	mov	r10, r1
	movs	r0, #0
	str	r0, [r1, #0]
	ldr	r0, =0x00ffffff
	str	r0, [r1, #4]
	str	r0, [r1, #CVR]
	movs	r0, #5
	str	r0, [r1, #0]
@ ---- the cycle: the fall, pin S low, its rise, the sample point, the fall ----
@ at the start, and after a bank write by data (pin S is low, or high again)
.Lb_rise:
	ldr	r0, [r4, #GPIO_IN]
	BC8_OE
	lsls	r1, r0, #10				@ C = pin S
	bcc	.Lb_rise
	b	.Lb_wait
.Lb_fell:
	BC8_FELL
@ pin S low: the address moves, the selects with it: D0-D7's direction at
@ every poll, and once more with the sample that has pin S high
.Lb_low:
	ldr	r0, [r4, #GPIO_IN]
	BC8_OE
	lsls	r1, r0, #10
	bcc	.Lb_low
@ to the scan's sample point, where the selects are surely in: D0-D7's
@ direction for the rest of the cycle
.Lb_wait:
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_CC_HI]
	cmp	r1, r2
	bhi	.Lb_wait
.Lb_smp:
	ldr	r0, [r4, #GPIO_IN]
	BC8_OE
#if BC8_BUF
@ ---- BC8_BUF: one step for the buffer, in a cycle that isn't the cart's ----
@ r0 = the scan's sample. S4, S5 and CCTL high (and not $x5xx: a bank write
@ whose CCTL is still to come): core 0 loads nothing in this cycle. Four
@ bytes from flash, at a (r1): 12 cycles to the read, 12 from its end to the
@ polls for pin S
	lsrs	r1, r0, #21				@ CCTL, pin S, R/W, S4, S5
	movs	r2, #0x1b
	bics	r2, r1
	bne	.Lb_high
	lsls	r1, r0, #19
	lsrs	r1, r1, #27
	cmp	r1, #0x15
	beq	.Lb_high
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
	bhi	.Lb_high
	subs	r2, r2, r1				@ past its end (the read had to wait), by so many cycles: the fall has been.
	BC8_FELL							@ Its time: now; and what is left to the scan's sample point of this cycle
	ldr	r1, [sp, #P_SMP]
	subs	r1, r1, r2
	ble	2f
1:	subs	r1, #3					@ (3 cycles a turn)
	bhi	1b
2:	b	.Lb_smp
8:	b	.Lb_other
#endif
@ pin S high: its fall, or CCTL low
.Lb_high:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = pin S, N = CCTL
	bcc	.Lb_fell
	bmi	.Lb_high
@ ---- a $D5xx access: CCTL low, pin S high. In the window? ----
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #P_CC_HI]
	cmp	r1, r2
	bhi	.Lb_high
	ldr	r2, [sp, #P_CC_LO]
	cmp	r1, r2
	bls	.Lb_high
	ldr	r0, [r4, #GPIO_IN]			@ two samples: CCTL, pin S, R/W and A0-A7 the same
	ldr	r1, [r4, #GPIO_IN]
	lsls	r2, r0, #10				@ C = pin S, N = CCTL
	bcc	.Lb_high
	bmi	.Lb_high
	eors	r1, r0
	ldr	r2, =0x00e000ff
	tst	r1, r2
	bne	.Lb_high
	ldr	r1, [sp, #P_BY_ADDR]
	cmp	r1, #0
	beq	.Lb_data
@ by address: A0-A6 the bank, A7 the cart off
	uxtb	r1, r0
	cmp	r1, #0x80
	bhs	.Lb_offa
	ands	r1, r6
	ldr	r2, [sp, #P_SHIFT]
	movs	r3, r1
	lsls	r3, r2
	add	r3, r9
	str	r3, [r5]					@ THE BANK WRITE: the bank's row to the shared pointer
	BC8_ON	.Lb_rest
.Lb_offa:
	BC8_OFF	.Lb_rest
@ the rest of this cycle, to the fall
.Lb_rest:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcs	.Lb_rest
	b	.Lb_fell
	.pool
@ by data: a write; the sample one poll before the last with pin S high has
@ the byte. D0-D6 the bank (16K banks: 256 bytes a row), D7 the cart off
.Lb_data:
	lsls	r1, r0, #9				@ C = R/W
	bcs	.Lb_rest					@ a read of a MegaCart's $D5xx: nothing
	movs	r2, r0
1:	movs	r3, r2
	movs	r2, r0
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcs	1b
	lsls	r1, r3, #12
	lsrs	r1, r1, #25				@ D6-D0
	ands	r1, r6
	lsls	r2, r1, #8
	add	r2, r9
	str	r2, [r5]					@ THE BANK WRITE: 9 cycles after the sample that saw the fall
	mov	r2, r10
	str	r2, [r2, #CVR]				@ SysTick counts from the fall
	lsls	r3, r3, #12				@ C = D7
	bcs	.Lb_offd
	BC8_ON	.Lb_rise
.Lb_offd:
	BC8_OFF	.Lb_rise
	.pool
#if BC8_BUF
@ ---- the steps that read no flash (r1 = the state) ----
.Lb_other:
	cmp	r1, #16
	blo	.Lb_code
@ the four bytes of the step before (r1 = their place + 1) to the buffer
	subs	r1, #1
	ldr	r3, [sp, #P_WORD]
	mov	r2, lr
	str	r3, [r2, r1]
	adds	r1, #4
	mov	r11, r1
	lsls	r3, r1, #23
	beq	1f							@ a piece's end,
	lsrs	r3, r1, #13
	beq	.Lb_fh
	ldr	r3, =8208
	cmp	r1, r3
	bne	.Lb_fh						@ ... or the 8K's:
1:	subs	r0, r1, #4				@ the piece is whole in the buffer: its word in the row to the buffer's place
	lsrs	r0, r0, #9
	lsls	r0, r0, #2
	ldr	r3, [sp, #P_ROW]
	str	r2, [r3, r0]
	ldr	r2, =8208
	cmp	r1, r2
	beq	1f
	lsrs	r0, r1, #9
	lsls	r0, r0, #2
	ldr	r2, [r3, r0]
	mov	r12, r2						@ the next piece
.Lb_fh:
	b	.Lb_high
1:	movs	r1, #1					@ the 8K is done: the next step's
	mov	r11, r1
	b	.Lb_high
.Lb_code:
	cmp	r1, #3
	beq	.Lb_fh						@ the buffer has all of the bank that isn't RAM
	cmp	r1, #1
	beq	.Lb_whole
	cmp	r1, #5
	beq	.Lb_copy
@ 7: the row is copied: the shared pointer to it (core 0 finds it there at
@ its next first read). The fill, from the buffer's first 8K: with two
@ selects $A000-$BFFF's (the row's words 32-63)
	ldr	r3, [sp, #P_LIVE]
	str	r3, [r5]
	movs	r1, #0
	str	r1, [sp, #P_HALF]
	ldr	r0, [sp, #P_BUF]
	subs	r0, #16
	mov	lr, r0
	ldr	r0, [sp, #P_SEL]
	lsls	r0, r0, #7
	lsrs	r0, r0, #31
	lsls	r0, r0, #7
	adds	r3, r3, r0
@ an 8K's start, r3 = its row: its first piece; RAM (the row's word 17):
@ nothing to fill
.Lb_half:
	str	r3, [sp, #P_ROW]
	ldr	r2, [r3, #0]
	mov	r12, r2
	movs	r1, #16
	ldr	r2, [r3, #ROW_RAM]
	cmp	r2, #0
	beq	1f
	movs	r1, #1
1:	mov	r11, r1
	b	.Lb_high
@ the 8K is done: all is; or with two selects $8000-$9FFF's 8K is next: the
@ row's first words, the buffer's second 8K
.Lb_whole:
	ldr	r0, [sp, #P_HALF]
	ldr	r3, [sp, #P_SEL]
	lsls	r3, r3, #7
	lsrs	r3, r3, #31				@ (0: one select; 1: two)
	cmp	r0, r3
	bhs	1f
	adds	r0, #1
	str	r0, [sp, #P_HALF]
	movs	r0, #0x20
	lsls	r0, r0, #8
	add	lr, r0
	ldr	r3, [sp, #P_LIVE]
	b	.Lb_half
1:	movs	r1, #3
	mov	r11, r1
	b	.Lb_high
@ the bank's row, 4 words a step, to core 1's own (the shared pointer has
@ the table's until the copy is whole)
.Lb_copy:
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
	b	.Lb_high
	.pool
#endif
	.align	2
bc8_bank_par:
	.space	P_SIZE
bc8_bank_end:
	.size	bc8_bank, . - bc8_bank
