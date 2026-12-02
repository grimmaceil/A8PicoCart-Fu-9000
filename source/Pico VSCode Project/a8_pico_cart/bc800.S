/**
 * Carts over 128K on the 400/800: the engines. bigcart.c makes the table
 * and the hot sectors, checks the image at the fast flash clock and enters
 * here; biglog.h has the log; docs/400-800-PORT.md, "Carts over 128K".
 *
 * RAM code, entered once and never left (the cart's button resets the Pico).
 * While it runs nothing else does: core 1 held in reset, interrupts off, no
 * call, no flash code, no flash read but the bytes the 6502 asks for
 * (tests/ram_only.sh; the bus simulation watches every access).
 *
 * The 800's cycle: pin S (RASTIME) falls with PHI2, the address changes
 * some 60-110 ns later, S4/S5 follow through the 74LS42, and the byte must
 * be on the cart's side of the 74LS243 ~90 ns before the next fall. A flash
 * byte takes ~50 cycles of 4 ns in the SSI alone (phase 0, measured again at
 * every launch: the log), so the rest has to be short:
 *
 *   sample 1   7 cycles after the poll that saw the address change, or the
 *              idle poll that sees S4/S5 low
 *   A0-A12 + the select's base = q; tab[q >> 9]              (10 cycles)
 *   sample 2   12 cycles after sample 1: differs: it is the next try's
 *              sample 1 (the address wasn't settled); costs 16 cycles
 *   the byte   tab[q >> 9] + q: a hot sector in RAM (2 cycles) or the
 *              uncached XIP window (~50)
 *   the drive  one store: D0-D7 stay driven from read to read, as a ROM's
 *              outputs do while its select is low, so the new byte takes
 *              the old one's place (RD4/RD5 are held by the pads' output
 *              override, GPIO_OUT has the byte alone). After the cart
 *              wasn't selected: D0-D7 to outputs, 2 cycles more
 * A hot byte: 20 cycles (80 ns) after sample 1; a flash byte: ~68 (272 ns).
 * R/W isn't looked at: S4/S5 low is a read to a ROM (as every loop here).
 *
 * After the drive, and only then:
 *   sample 3   differs: the byte isn't this cycle's (stale): D0-D7 let go
 *              8 cycles after it came, counted if the cart isn't selected
 *   the time   SysTick (cleared where the fall is seen, so it counts from
 *              it) is read 8 cycles after the byte
 *   the log    the read goes into the ring and its class's table
 *   the hold   to the fall (SysTick cleared), then until the address or a
 *              select changes: 14 polls 5 cycles apart; no change by then
 *              (the 6502 reads the address again): to the fall once more,
 *              so that every fall is seen and the times are right
 * A byte in the last BIGLOG_TAIL cycles before the fall ("the tail") can't
 * be logged before it: the hold looks for the fall at once (17 cycles after
 * the byte) and the byte's place in the table is counted after the fall;
 * it isn't in the ring. If the fall is past already at that first look,
 * SysTick is set to what it would read had the fall been seen in time.
 * Nothing is counted, stored or timed between sample 1 and the drive; a
 * read's class (the read after a read, the first after the cart wasn't
 * selected, one retry, more) is which copy of the code ran.
 *
 * $D5xx: taken from a sample between the scan's sample point and 8 cycles
 * before the cycle's end (SysTick), pin S high, confirmed by a second
 * sample. By address (Atarimax, MegaMax): the bank at once. By data
 * (MegaCart): the sample one poll before the last with pin S high has the
 * byte (finding 21); the bank is set 16 cycles after the fall is seen.
 *
 * Registers: r4 SIO, r5 D0-D7's mask, r6 the table, r7 what samples are
 * compared in (A0-A12, R/W, S4, S5), r8 the file offset of the 8K at S4
 * (16K engine), r9 at S5, r10 SysTick, r11 the tables (class 0's; the
 * ring's end), r12 a tail byte's time while its fall is waited for, lr 8192
 * (16K engine), sp the log's variables (biglog_t's v).
 * GPIO_IN: A0-A12 0-12, D0-D7 13-20, CCTL 21, pin S 22, R/W 23, S4 24, S5 25.
 */

	.syntax	unified
	.cpu	cortex-m0plus
	.thumb

#define GPIO_IN		0x04
#define GPIO_OUT	0x10
#define OE_SET		0x24
#define OE_CLR		0x28
#define RVR			4		/* SYST_RVR, from r10 */
#define CVR			8		/* SYST_CVR */
/* biglog_t's v, from sp (bigcart.c asserts them) */
#define V_RING		0
#define V_STALE		4
#define V_SWITCHES	8
#define V_CC_HI		12
#define V_CC_LO		16
#define V_MASK		20
#define V_BY_ADDR	24
#define V_PADJ		28
#define V_RVR		32
/* biglog_t, from its start */
#define L_HIST		256
#define L_V			800

@ r2 = the table row of class \cls (biglog_t's hist: 128 bytes a class)
	.macro	BC8_ROW cls
	mov	r2, r11
	.rept	\cls
	adds	r2, #128
	.endr
	.endm

@ A read. \s1: sample 1, the cart selected (r0 or r3; the other is \s2).
@ \base: the file offset of the 8K at this select. \fail: where a sample 2
@ that differs goes, as sample 1 in \s2. \cls: the read's class (0: D0-D7
@ are driven already). Leaves to \post (r0 = SysTick 8 cycles after the
@ byte, r1 = q << 2 | class, r2 = the class's row, r3 = sample 2), or for a
@ byte in the tail to \tail (r12 = SysTick's low byte << 24, r2, r3)
	.macro	BC8_READ base, s1, s2, fail, stale, cls, post, tail
	lsls	r1, \s1, #19
	lsrs	r1, r1, #19				@ A0-A12
	add	r1, \base					@ q: the byte's offset in the file
	lsrs	r2, r1, #9
	lsls	r2, r2, #2
	ldr	r2, [r6, r2]				@ tab[q >> 9]
	ldr	\s2, [r4, #GPIO_IN]			@ sample 2
	eors	\s1, \s2
	tst	\s1, r7
	bne	\fail
	ldrb	\s1, [r2, r1]			@ the byte: RAM, or flash (the core waits)
	lsls	\s1, \s1, #13
	str	\s1, [r4, #GPIO_OUT]		@ on the bus, if D0-D7 are driven
	.if	\cls
	str	r5, [r4, #OE_SET]			@ ... and now, if they weren't
	.endif
	@ ---- the byte is out ----
	ldr	r2, [r4, #GPIO_IN]			@ sample 3
	eors	r2, \s2
	tst	r2, r7
	bne	\stale						@ (let go 8 cycles after it came)
	mov	\s1, r10
	ldr	\s1, [\s1, #CVR]			@ SysTick, 8 cycles after the byte
	lsls	r2, \s1, #24			@ N: not the tail
	bpl	5f
	.ifc	\s1, r3
	movs	r2, r0					@ (to post's registers)
	movs	r0, r3
	movs	r3, r2
	.endif
	lsls	r1, r1, #2
	.if	\cls
	adds	r1, #\cls
	.endif
	BC8_ROW	\cls
	b	\post
5:	mov	r12, r2						@ the tail: the fall first
	BC8_ROW	\cls
	.ifc	\s1, r3
	movs	r3, r0
	.endif
	b	\tail
	.endm

@ the log's counter at \off of v += 1 (r1)
	.macro	BC8_COUNT off
	ldr	r1, [sp, #\off]
	adds	r1, #1
	str	r1, [sp, #\off]
	.endm

@ a tail byte's place in its table, counted (r12, r2: BC8_READ's; r0)
	.macro	BC8_TBIN
	mov	r0, r12
	lsrs	r0, r0, #26
	lsls	r0, r0, #1
	adds	r2, r2, r0
	ldrh	r0, [r2]
	subs	r0, #1
	bcc	1f
	strh	r0, [r2]
1:
	.endm

@ RD4 (16K engine) and RD5 high (\lvl 3) or low (2): the pads' output
@ override in IO_BANK0's GPIO26_CTRL and GPIO27_CTRL (r1, r2)
	.macro	BC8_RD lvl, two
	ldr	r1, =0x400140d4
	movs	r2, #\lvl
	lsls	r2, r2, #8
	adds	r2, #5					@ (the pin's function: SIO)
	.if	\two
	str	r2, [r1, #0]
	.endif
	str	r2, [r1, #8]
	.endm

@ Not selected, pin S high, CCTL low. Before the window or past it: to
@ \back. Else two samples, r0 the access: pin S high, CCTL low, and CCTL,
@ pin S, R/W and A0-A7 the same in both, or to \back. SysTick counts down
@ from the fall: the window is V_CC_LO < CVR <= V_CC_HI
	.macro	BC8_CC back
	mov	r1, r10
	ldr	r1, [r1, #CVR]
	ldr	r2, [sp, #V_CC_HI]
	cmp	r1, r2
	bhi	\back
	ldr	r2, [sp, #V_CC_LO]
	cmp	r1, r2
	bls	\back
	ldr	r0, [r4, #GPIO_IN]
	ldr	r1, [r4, #GPIO_IN]
	lsls	r2, r0, #10				@ C = pin S, N = CCTL
	bcc	\back
	bmi	\back
	eors	r1, r0
	ldr	r2, =0x00e000ff
	tst	r1, r2
	bne	\back
	.endm

@ r3 = the bank's number among other bits: the selects' bases
	.macro	BC8_BANK two
	ldr	r1, [sp, #V_MASK]
	ands	r3, r1
	.if	\two
	lsls	r3, r3, #14
	adds	r3, #16					@ the CAR header
	mov	r8, r3
	add	r3, lr
	.else
	lsls	r3, r3, #13
	adds	r3, #16
	.endif
	mov	r9, r3
	.endm

@ The write whose byte sets a MegaCart's bank (r0: the access, pin S high):
@ counted while its byte isn't there yet; the sample one poll before the last
@ with pin S high has it. Then r3 = D6-D0, or to \off with D7 set; SysTick
@ is cleared at the fall
	.macro	BC8_WRITE off
	BC8_COUNT	V_SWITCHES
	movs	r2, r0
1:	movs	r3, r2
	movs	r2, r0
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcs	1b
	mov	r0, r10
	str	r0, [r0, #CVR]
	lsls	r3, r3, #12				@ C = D7
	bcs	\off
	lsrs	r3, r3, #25
	.endm

@ An engine. \two 1: 16K banks at $8000-$BFFF, S4 and S5 (MegaCart 256K to
@ 2 MB by data, MegaMax 2 MB by address); 0: 8K banks at $A000-$BFFF, S5
@ alone, by address (Atarimax 1 MB).
@ void \name(const uint32_t *tab, uint32_t base, biglog_t *log)
	.macro	BC8_ENGINE name, two
	.section	.ram_deferred.\name, "ax", %progbits
	.align	2
	.global	\name
	.thumb_func
	.type	\name, %function
\name:
	mov	r6, r0
	movs	r4, #0xd0
	lsls	r4, r4, #24				@ SIO
	movs	r5, #0xff
	lsls	r5, r5, #13				@ D0-D7
	ldr	r7, =0x03801fff				@ A0-A12, R/W, S4, S5
	ldr	r0, =0xe000e010
	mov	r10, r0						@ SysTick
	.if	\two
	mov	r8, r1
	movs	r0, #1
	lsls	r0, r0, #13
	mov	lr, r0						@ 8192
	adds	r1, r1, r0
	.endif
	mov	r9, r1
	movs	r0, #L_HIST / 4
	lsls	r0, r0, #2
	adds	r0, r0, r2
	mov	r11, r0						@ the tables (and the ring's end)
	movs	r0, #L_V / 4
	lsls	r0, r0, #2
	adds	r0, r0, r2
	mov	sp, r0						@ the log's variables
	b	.L\name\()_sfell

@ ---- $D5xx: nothing here is on a read's way ----
@ by address (r0: the access)
.L\name\()_cctl:
	uxtb	r3, r0					@ A0-A7
	cmp	r3, #0x80
	bhs	.L\name\()_offa
	BC8_BANK	\two				@ the bank: the next read has it
	BC8_RD	3, \two
	BC8_COUNT	V_SWITCHES
.L\name\()_rest:
	ldr	r0, [r4, #GPIO_IN]			@ the rest of this cycle
	lsls	r1, r0, #10
	bcs	.L\name\()_rest
	b	.L\name\()_sfell
.L\name\()_offa:
	BC8_RD	2, \two					@ the cart off: RD4/RD5 low
	BC8_COUNT	V_SWITCHES
1:	ldr	r0, [r4, #GPIO_IN]			@ the rest of this cycle
	lsls	r1, r0, #10
	bcs	1b
@ the cart is off: only $D5xx
.L\name\()_offf:
	mov	r0, r10
	str	r0, [r0, #CVR]
.L\name\()_offl:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcc	.L\name\()_offl
.L\name\()_offh:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcc	.L\name\()_offf
	bmi	.L\name\()_offh
	BC8_CC	.L\name\()_offh
	.if	\two
	ldr	r1, [sp, #V_BY_ADDR]
	cmp	r1, #0
	beq	1f
	b	.L\name\()_cctl
1:	lsls	r1, r0, #9				@ C = R/W
	bcs	.L\name\()_offh				@ a read of a MegaCart's $D5xx: nothing
	BC8_WRITE	.L\name\()_offl		@ (D7 set: off as it was)
	BC8_BANK	1
	BC8_RD	3, 1
	b	.L\name\()_idle
	.else
	b	.L\name\()_cctl
	.endif
	.pool
	.if	\two
.L\name\()_offd:
	BC8_RD	2, 1
	b	.L\name\()_offl
	.endif
@ in the window? (from the slow poll: not selected, pin S high, CCTL low)
.L\name\()_cc:
	BC8_CC	.L\name\()_slow
	.if	\two
	ldr	r1, [sp, #V_BY_ADDR]
	cmp	r1, #0
	beq	1f
	b	.L\name\()_cctl
1:	lsls	r1, r0, #9				@ C = R/W
	bcs	.L\name\()_slow
	BC8_WRITE	.L\name\()_offd
	BC8_BANK	1					@ 16 cycles after the fall was seen
	b	.L\name\()_idle
	.else
	b	.L\name\()_cctl
	.endif

@ ---- not selected ----
@ past the time a select comes in: the selects still, pin S's fall, $D5xx
.L\name\()_slow:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #7				@ C = S5, N = S4
	bcc	.L\name\()_s5i
	.if	\two
	bpl	.L\name\()_s4i
	.endif
	lsls	r1, r0, #10				@ C = pin S, N = CCTL
	bcc	.L\name\()_sfell
	bmi	.L\name\()_slow
	b	.L\name\()_cc
.L\name\()_sfell:
	mov	r0, r10
	str	r0, [r0, #CVR]				@ SysTick counts from the fall
	b	.L\name\()_idle
@ a stale byte, let go already. The cart selected now: a read like any.
@ Else counted, and on with the poll that sees the fall (this can be late
@ in the cycle, and the ten polls below don't look at pin S)
.L\name\()_stale:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #7
	bcc	.L\name\()_s5i
	.if	\two
	bpl	.L\name\()_s4i
	.endif
.L\name\()_stcnt:
	BC8_COUNT	V_STALE
	b	.L\name\()_slow
.L\name\()_rel:
	str	r5, [r4, #OE_CLR]			@ D0-D7 let go
@ ten polls for a select, 4 or 5 cycles apart: from the fall to past the
@ scan's sample point
.L\name\()_idle:
	.rept	10
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #7				@ C = S5, N = S4
	bcc	.L\name\()_s5i
	.if	\two
	bpl	.L\name\()_s4i
	.endif
	.endr
	b	.L\name\()_slow
	.if	\two
.L\name\()_s4i:
	BC8_READ	r8, r0, r3, 6f, 8f, 1, .L\name\()_post, .L\name\()_pht
	.endif
.L\name\()_s5i:
	BC8_READ	r9, r0, r3, 6f, 8f, 1, .L\name\()_post, .L\name\()_pht
6:	b	.L\name\()_chkb			@ (too far for the branch itself: a retry from idle costs 18 cycles, not 16)
8:	str	r5, [r4, #OE_CLR]
	b	.L\name\()_stale
	.pool

@ ---- the byte is out, in the tail ----
@ r12 = SysTick's low byte << 24 as it was 8 cycles after the byte, r2 = the
@ class's row, r3 = the read's sample 2. The fall first: pin S and the
@ address, 8 cycles a poll; the table after it
.L\name\()_pht:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = pin S
	bcc	.L\name\()_late			@ low at the first look: the fall is past
1:	eors	r0, r3
	tst	r0, r7
	bne	.L\name\()_tchg
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10
	bcs	1b
	mov	r0, r10
	str	r0, [r0, #CVR]				@ SysTick counts from the fall
.L\name\()_tbin:
	BC8_TBIN
	b	.L\name\()_phb
@ The fall came before the engine could look for it. SysTick is set to what
@ it would read had the fall been seen in time, one bus cycle after the last
@ one: for the one reload its reload value is what it reads now, less the 9
@ cycles from this read to that reload, plus the cycle's length (V_PADJ)
.L\name\()_late:
	mov	r0, r10
	ldr	r0, [r0, #CVR]
	ldr	r1, [sp, #V_PADJ]
	adds	r1, r1, r0
	mov	r0, r10
	str	r1, [r0, #RVR]
	str	r0, [r0, #CVR]
	ldr	r1, [sp, #V_RVR]
	str	r1, [r0, #RVR]
	b	.L\name\()_tbin
@ the address moved and no fall was seen. The cart selected: the byte came
@ after the fall and the next address (counted; that read is next). Not
@ selected: the byte was stale: let go, and counted as that
.L\name\()_tchg:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #7				@ C = S5, N = S4
	bcc	2f
	.if	\two
	bpl	2f
	.endif
	str	r5, [r4, #OE_CLR]
	b	.L\name\()_stcnt
2:	BC8_TBIN
	b	.L\name\()_s1

@ ---- the byte is out, with time before the fall ----
@ r0 = SysTick 8 cycles after it, r1 = q << 2 | class, r2 = the class's
@ row, r3 = the read's sample 2
.L\name\()_wrap:
	subs	r0, #255
	subs	r0, #1
	b	.L\name\()_put
.L\name\()_post:
	lsls	r0, r0, #24
	adds	r1, r1, r0				@ the ring's word
	lsrs	r0, r0, #26
	lsls	r0, r0, #1
	adds	r2, r2, r0				@ the table's bin
	ldr	r0, [sp, #V_RING]
	stmia	r0!, {r1}
	cmp	r0, r11
	beq	.L\name\()_wrap
.L\name\()_put:
	str	r0, [sp, #V_RING]
	ldrh	r0, [r2]				@ (counts down from $FFFF, stops at 0)
	subs	r0, #1
	bcc	.L\name\()_pha
	strh	r0, [r2]
@ the hold, to the fall: the address watched as well (8 cycles a poll)
.L\name\()_pha:
	ldr	r0, [r4, #GPIO_IN]
	lsls	r1, r0, #10				@ C = pin S
	bcc	.L\name\()_fell
	eors	r0, r3
	tst	r0, r7
	beq	.L\name\()_pha
	b	.L\name\()_s1
.L\name\()_fell:
	mov	r0, r10
	str	r0, [r0, #CVR]				@ SysTick counts from the fall
@ ... and after it, until the address or a select changes: fourteen polls 5
@ cycles apart, to past where a new address comes. None by then: the 6502
@ reads this address again (the second cycle of its one-byte instructions
@ and the next opcode's fetch), the byte stays, and the hold goes back to
@ waiting for the fall, so that the read after it is timed from its own
.L\name\()_phb:
	.rept	14
	ldr	r1, [r4, #GPIO_IN]
	eors	r1, r3
	tst	r1, r7
	bne	.L\name\()_s1x
	.endr
	b	.L\name\()_pha
@ ---- a read after a read ----
@ The address lines don't cross together: sample 1 is taken 7 cycles after
@ the poll that saw the first of them move (as the XL/XE engines have it),
@ not 5. That is 8 ns, where a sample 2 that differs costs 64
.L\name\()_s1x:
	nop
.L\name\()_s1:
	ldr	r0, [r4, #GPIO_IN]			@ sample 1
	lsls	r1, r0, #7				@ C = S5, N = S4
	.if	\two
	bcc	.L\name\()_s5a
	bmi	7f
	BC8_READ	r8, r0, r3, .L\name\()_chkb, 8f, 0, .L\name\()_post, .L\name\()_pht
	.else
	bcs	7f
	.endif
.L\name\()_s5a:
	BC8_READ	r9, r0, r3, .L\name\()_chkb, 8f, 0, .L\name\()_post, .L\name\()_pht
7:	b	.L\name\()_rel
8:	str	r5, [r4, #OE_CLR]
	b	.L\name\()_stale
@ sample 1 again: in r3 (once), in r0 (more often)
.L\name\()_chkb:
	lsls	r1, r3, #7
	.if	\two
	bcc	.L\name\()_s5b
	bmi	7f
	BC8_READ	r8, r3, r0, .L\name\()_chkc, 8f, 2, .L\name\()_post, .L\name\()_pht
	.else
	bcs	7f
	.endif
.L\name\()_s5b:
	BC8_READ	r9, r3, r0, .L\name\()_chkc, 8f, 2, .L\name\()_post, .L\name\()_pht
7:	b	.L\name\()_rel
8:	str	r5, [r4, #OE_CLR]
	b	.L\name\()_stale
.L\name\()_again:
	movs	r0, r3
.L\name\()_chkc:
	lsls	r1, r0, #7
	.if	\two
	bcc	.L\name\()_s5c
	bmi	7f
	BC8_READ	r8, r0, r3, .L\name\()_again, 8f, 3, .L\name\()_post, .L\name\()_pht
	.else
	bcs	7f
	.endif
.L\name\()_s5c:
	BC8_READ	r9, r0, r3, .L\name\()_again, 8f, 3, .L\name\()_post, .L\name\()_pht
7:	b	.L\name\()_rel
8:	str	r5, [r4, #OE_CLR]
	b	.L\name\()_stale
	.pool
	.size	\name, . - \name
	.endm

	BC8_ENGINE	bc_run_s5_ras, 0
	BC8_ENGINE	bc_run_16k_ras, 1

@ The time of one byte's load from the uncached XIP window, for the log:
@ SysTick before and after (the second read's 2 cycles taken off), \n bytes
@ from \p on, the least and the most. Called with the flash at the engine's
@ setup. uint32_t bc_xtime(const volatile uint8_t *p, uint32_t n): least | most << 8
	.section	.ram_deferred.bc_xtime, "ax", %progbits
	.align	2
	.global	bc_xtime
	.thumb_func
	.type	bc_xtime, %function
bc_xtime:
	push	{r4, r5, r6, lr}
	ldr	r4, =0xe000e018
	movs	r5, #255				@ the least
	movs	r6, #0					@ the most
1:	ldr	r2, [r4]
	ldrb	r3, [r0]
	ldr	r3, [r4]
	subs	r2, r2, r3				@ (SysTick counts down)
	subs	r2, #2
	uxtb	r2, r2
	cmp	r2, r5
	bhs	2f
	movs	r5, r2
2:	cmp	r2, r6
	bls	3f
	movs	r6, r2
3:	adds	r0, #1
	subs	r1, #1
	bne	1b
	lsls	r0, r6, #8
	orrs	r0, r5
	pop	{r4, r5, r6, pc}
	.pool
	.size	bc_xtime, . - bc_xtime
