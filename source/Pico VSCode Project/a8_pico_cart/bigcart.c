/**
 * Carts over 128K, phase 1: the Pico side. bigcart.h has the rules
 * and the design's place; docs/400-800-PORT.md, "Carts over 128K".
 *
 * bigcart_load (flash code, the normal SSI setup): the table with one entry
 * per 512-byte sector of the file, the hot sectors copied to cart_ram, and
 * the preflight: every byte of the image read from RAM code with the flash
 * at clk_sys/2 (125 MHz, ABOVE the Boya chip's rated 108/120 MHz: the
 * user's choice, only while a big cart runs or is checked), as the engine
 * will read it, and its sums compared with the file's as FatFs reads it at
 * the normal setup. bigcart_run (at ACTIVATE_CART) sets the flash to that
 * clock for good and enters the engine.
 *
 * The functions named bc_* run with the SSI off its normal setup: RAM only,
 * no call or literal into flash (tests/ram_only.sh checks the build).
 */

#include <stddef.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include "hardware/structs/ssi.h"
#include "hardware/regs/addressmap.h"
#include "ff.h"
#include "flash_fs.h"
#include "bigcart.h"

#if !FF_FS_TINY
#error "bigcart_load reads each sector from the volume's window (FF_FS_TINY)"
#endif

extern unsigned char cart_ram[128 * 1024];
extern char errorBuf[40];
extern bool ras_mode;									// atari_cart.c: a 400/800 (pin S is RASTIME)
extern uint32_t ras_sample_delay, measured_s_period;	// ... its sample point and its bus cycle, in core cycles

_Static_assert(BIGCART_RAM == 128 * 1024, "cart_ram's size");

#define BC_RAM(name)	__attribute__((noinline, section(".ram_deferred." #name))) name
#define BC_SYNC_WORDS	16
#define BC_SYNC_AT		0x100	// words of the firmware's own image (its vector table), read back after the fast reads

// what the RAM code needs to get back to the normal setup
typedef struct {
	uint32_t div0, dly0;			// the normal flash clock divider and RX sample delay
	const volatile uint32_t *sync;	// BC_SYNC_WORDS words in the uncached XIP window ...
	uint32_t ref[BC_SYNC_WORDS];	// ... as they read at the normal setup
	uint32_t boot2[64];				// boot2, to run from RAM
	void (*connect)(void), (*exit_xip)(void), (*flush)(void);	// boot ROM
	uint32_t resync;				// times the flash had to be set up again
} bc_env_t;
// It lives in cart_ram, in the 508 bytes between the table's end and the
// first hot sector (RAM is short: nothing of a big cart is in .bss but
// bc_type and the counters)
#define BC_ENV_SIZE	((sizeof(bc_env_t) + 3u) & ~3u)
_Static_assert(BIGCART_TAB_BYTES + BC_ENV_SIZE <= BIGCART_HOT_AT && BIGCART_MAX_SECTORS * 4u + BC_ENV_SIZE <= BIGCART_HOT_AT_2M,
	"bc_env_t fits between the table and the hot sectors");

static const bigcart_type_t *bc_type;	// the cart bigcart_load checked last, or NULL

// the engine's counters: in RAM that start-up leaves alone, for the menu
// after the cart's button (atari_cart.c shows them with the bus timing scan's map)
bigcart_stats_t __uninitialized_ram(bigcart_stats);

// ---------------------------------------------------------------------------
// RAM code

// The flash clock divider and RX sample delay; the SSI's mode stays as
// boot2 left it (memory-mapped reads go on working). The SSI must be idle
// and disabled for the change, and nothing may read flash meanwhile.
static void BC_RAM(bc_ssi)(uint32_t div, uint32_t dly)
{
	for (uint32_t n = 100000; n && (ssi_hw->sr & SSI_SR_BUSY_BITS); n--) ;
	ssi_hw->ssienr = 0;
	ssi_hw->baudr = div;
	ssi_hw->rx_sample_dly = dly;
	ssi_hw->ssienr = 1;
}

// Back to the normal setup, and a look whether flash still reads: if not
// (the chip took a garbled mode byte and left its continuous read mode), set
// it up again as the SDK does after a flash write. If that doesn't help
// there is no flash code to go back to: wait for the command watchdog
// (cmd_watch), which reboots the Pico and tells the menu.
static void BC_RAM(bc_leave)(bc_env_t *e)
{
	for (uint32_t try = 0; ; try++) {
		uint32_t bad = 0;
		bc_ssi(e->div0, e->dly0);
		for (uint32_t i = 0; i < BC_SYNC_WORDS; i++)
			if (e->sync[i] != e->ref[i])
				bad++;
		if (!bad) return;
		if (try == 3) while (1) ;
		e->resync++;
		e->connect();
		e->exit_xip();
		e->flush();
		((void (*)(void))((uintptr_t)e->boot2 + 1))();
	}
}

// The preflight's read: n bytes of the file from offset q, each through the
// table as the engine reads it (tab[q >> 9] + q: a hot sector in RAM or the
// uncached XIP window), with the flash at the engine's setup
static void BC_RAM(bc_preflight)(bc_env_t *e, const uint32_t *tab, uint32_t q, uint32_t n, bigcart_sum_t *sum)
{
	uint32_t s1 = 0, s2 = 0;
	uint32_t irq = save_and_disable_interrupts();
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	for (uint32_t end = q + n; q != end; q++) {
		s1 += *(const volatile uint8_t *)(uintptr_t)(tab[q / BIGCART_SECTOR] + q);
		s2 += s1;
	}
	bc_leave(e);
	restore_interrupts(irq);
	sum->s1 = s1;
	sum->s2 = s2;
}

// ---------------------------------------------------------------------------
// flash code, at the normal setup

static void bc_env_init(bc_env_t *e)
{
	e->div0 = ssi_hw->baudr;
	e->dly0 = ssi_hw->rx_sample_dly;
	e->sync = (const volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + BC_SYNC_AT);
	for (int i = 0; i < BC_SYNC_WORDS; i++)
		e->ref[i] = e->sync[i];
	memcpy(e->boot2, (const void *)XIP_BASE, sizeof e->boot2);
	e->connect = (void (*)(void))rom_func_lookup(ROM_FUNC_CONNECT_INTERNAL_FLASH);
	e->exit_xip = (void (*)(void))rom_func_lookup(ROM_FUNC_FLASH_EXIT_XIP);
	e->flush = (void (*)(void))rom_func_lookup(ROM_FUNC_FLASH_FLUSH_CACHE);
}

// Makes cart_ram ready for the big cart in fil (an open CAR file of type
// t): the table, the hot sectors, and the preflight. True if it can be
// launched; else errorBuf says why. cart_ram is overwritten either way (the
// menu reads its directory again after an error).
bool bigcart_load(FIL *fil, const bigcart_type_t *t)
{
	uint32_t *tab = (uint32_t *)(void *)cart_ram;
	uint32_t total = t->size + BIGCART_CAR_HEADER, n = bigcart_sectors(t, BIGCART_CAR_HEADER);
	bigcart_sum_t want = { 0, 0 }, got;

	bc_type = NULL;
	if (f_size(fil) != total) {
		strcpy(errorBuf, "CAR file is wrong size");
		return false;
	}
	for (uint32_t s = 0; s < n; s++) {
		// one byte read at the sector's start: the whole sector is then in
		// the volume's window (FF_FS_TINY: a file has no buffer of its own),
		// and fil->sect is its place in the volume
		UINT br;
		uint8_t b;
		if (f_lseek(fil, s * BIGCART_SECTOR) != FR_OK || f_read(fil, &b, 1, &br) != FR_OK || br != 1) {
			strcpy(errorBuf, "Can't read file");
			return false;
		}
		uint32_t at = flash_fs_sector_offset(fil->sect);
		if (!at) {
			strcpy(errorBuf, BIGCART_MSG_LAYOUT);
			return false;
		}
		const uint8_t *win = fil->obj.fs->win;
		uint32_t from = s ? 0 : BIGCART_CAR_HEADER;
		uint32_t len = total - s * BIGCART_SECTOR < BIGCART_SECTOR ? total - s * BIGCART_SECTOR : BIGCART_SECTOR;
		bigcart_sum_add(&want, win + from, len - from);
		uint32_t where = XIP_NOCACHE_NOALLOC_BASE + at;
		int32_t slot = bigcart_hot_slot(t, BIGCART_CAR_HEADER, bigcart_hot_room(t), s);
		if (slot >= 0) {
			where = (uint32_t)(uintptr_t)&cart_ram[bigcart_hot_at(t) + (uint32_t)slot * BIGCART_SECTOR];
			memcpy((void *)(uintptr_t)where, win, BIGCART_SECTOR);
		}
		tab[s] = bigcart_tab_entry(where, s);
	}

	bc_env_t *env = (bc_env_t *)(void *)&cart_ram[bigcart_hot_at(t) - BC_ENV_SIZE];
	bc_env_init(env);
	// several passes, each from the normal setup to the fast one and back
	for (int pass = 0; pass < BIGCART_PREFLIGHT_PASSES; pass++) {
		bc_preflight(env, tab, BIGCART_CAR_HEADER, t->size, &got);
		if (got.s1 != want.s1 || got.s2 != want.s2) {
			strcpy(errorBuf, BIGCART_MSG_CHECK);
			return false;
		}
	}
	bc_type = t;
	return true;
}

// ---------------------------------------------------------------------------
// The engines: RAM code, entered once and never left (the cart's button
// resets the Pico). Hand-written Thumb, so that what runs between the bus
// samples is these instructions and no others.
//
// A read (the design note, "The engine"):
//   sample 1  the poll that sees the cart selected (S5, or S4, low) with
//             R/W high, whatever PHI2 does: A0-A12
//             q = base + A0-A12; tab[q >> 9]
//   sample 2  just before the load: A0-A12, R/W, S4 or S5 changed: the
//             address wasn't settled; it becomes sample 1 (retry)
//             the byte: tab[q >> 9] + q, from a hot sector in RAM or from
//             the uncached XIP window (the core waits ~53 cycles)
//   sample 3  changed: the byte is stale and is dropped (stale)
//             the byte to GPIO_OUT, D0-D7 to outputs
//             PHI2 was high at sample 2 and is low at sample 3: it fell
//             while the byte was read, the 6502 has taken something else
//             (missed; the byte is still driven, the address holds)
//   hold      until the address or a select changes. A byte that went out
//             with PHI2 high (at sample 3) and finds it low at the first
//             poll after (5 cycles on) is counted late; at the second or
//             third poll (9 cycles each: 36 and 72 ns later), tight
// A $D5xx access is taken only from a sample with PHI2 high and CCTL low,
// confirmed by a second one.
//
// Registers: r4 SIO, r5 D0-D7's mask, r6 the table, r7 what a read's
// samples are compared in (A0-A12, R/W, S4, S5), r8 the bank's base (r9: the
// MegaCart's second 8K), r10 RD4/RD5 as they are (GPIO_OUT's other bits
// while a byte is driven), lr the sample a retry took up (for "retried").
// The counters are in RAM (bigcart_stats), each counted where it happens
// (BC_STAT), so a crash loses none: after the byte is driven (missed, late,
// tight, retried), or where the read is lost (stale); nothing is counted
// between sample 1 and the drive of a read that goes through, nor on the
// way back from a sample 2 that differed.
// GPIO_IN's bits: A0-A12 0-12, D0-D7 13-20, CCTL 21, PHI2 22, R/W 23, S4 24,
// S5 25; RD4 26 and RD5 27 are outputs.
_Static_assert(BIGCART_CAR_HEADER == 16 && BIGCART_SECTOR == 512, "the engines have these in their code");
_Static_assert(offsetof(bigcart_stats_t, stale) == 8 && offsetof(bigcart_stats_t, retry) == 12 && offsetof(bigcart_stats_t, late) == 16 &&
	offsetof(bigcart_stats_t, tight) == 20 && offsetof(bigcart_stats_t, switches) == 24 && offsetof(bigcart_stats_t, missed) == 28,
	"the engines have bigcart_stats' offsets in their code");

__asm__(
"	.syntax	unified\n"
"	.cpu	cortex-m0plus\n"
"	.thumb\n"

// \reg__asm__(
"	.syntax	unified\n"
"	.cpu	cortex-m0plus\n"
"	.thumb\n"

// bigcart_stats' counter at \\off += 1, stopping at its top (r1, r2)
"	.macro	BC_STAT off\n"
"	ldr	r1, =bigcart_stats\n"
"	ldr	r2, [r1, #\\off]\n"
"	adds	r2, #1\n"
"	beq	1f\n"
"	str	r2, [r1, #\\off]\n"
"1:\n"
"	.endm\n"

// A poll while a byte is driven, r0 = that read's sample 3. PHI2 was high
// then and is low now: to \\hit (the byte came too close to PHI2's fall).
// The address or a select changed: to 3 (the read is over).
"	.macro	BC_POLL hit\n"
"	ldr	r1, [r4, #4]\n"
"	movs	r2, r0\n"
"	bics	r2, r1\n"
"	lsls	r2, r2, #9\n"				// N = PHI2 high at sample 3 and low now
"	bmi	\\hit\n"
"	eors	r1, r0\n"
"	tst	r1, r7\n"
"	bne	3f\n"
"	.endm\n"

// A read: r0 = sample 1 (the cart selected, R/W high), \\base = the file
// offset of the 8K at this select. Leaves to \\top (a new poll) or, with a
// newer sample in r0, to \\chk.
"	.macro	BC_READ base, top, chk\n"
"	lsls	r1, r0, #19\n"
"	lsrs	r1, r1, #19\n"				// A0-A12
"	add	r1, \\base\n"					// q: the byte's offset in the file
"	lsrs	r2, r1, #9\n"
"	lsls	r2, r2, #2\n"
"	ldr	r2, [r6, r2]\n"					// tab[q >> 9]
"	ldr	r3, [r4, #4]\n"					// sample 2
"	eors	r0, r3\n"
"	tst	r0, r7\n"
"	bne	8f\n"
"	ldrb	r2, [r2, r1]\n"				// the byte: RAM, or flash (the core waits)
"	ldr	r0, [r4, #4]\n"					// sample 3
"	eors	r3, r0\n"
"	tst	r3, r7\n"
"	bne	9f\n"
"	lsls	r2, r2, #13\n"
"	add	r2, r10\n"
"	str	r2, [r4, #0x10]\n"				// GPIO_OUT: the byte, RD4/RD5 as they are
"	str	r5, [r4, #0x24]\n"				// GPIO_OE_SET: D0-D7 driven
"	bics	r3, r0\n"					// (r3: what changed from sample 2 to 3)
"	lsls	r3, r3, #9\n"				// N = PHI2 high at sample 2 and low at sample 3
"	bmi	2f\n"
"	BC_POLL	5f\n"						// PHI2 low already: late
"	BC_POLL	6f\n"						// ... 9 or 18 cycles on: tight
"	BC_POLL	6f\n"
"10:	mov	r1, lr\n"						// was this read started again? (lr: the sample its retry took up)
"	eors	r1, r0\n"
"	tst	r1, r7\n"
"	beq	11f\n"
"7:	ldr	r1, [r4, #4]\n"					// hold
"	eors	r1, r0\n"
"	tst	r1, r7\n"
"	beq	7b\n"
"3:	str	r5, [r4, #0x28]\n"				// GPIO_OE_CLR: D0-D7 inputs
"	ldr	r0, [r4, #4]\n"					// the next read's sample 1, if the cart is selected again (sample 2 tells whether it had settled)
"	b	\\chk\n"
"2:	BC_STAT	28\n"						// missed: PHI2 fell during the read
"	b	10b\n"
"5:	BC_STAT	16\n"						// late
"	b	10b\n"
"6:	BC_STAT	20\n"						// tight
"	b	10b\n"
"11:	BC_STAT	12\n"						// retried: a read that went through after its first sample was turned away
"	movs	r1, #0\n"
"	mov	lr, r1\n"
"	b	7b\n"
// not settled before the load: sample 2 is looked at as a new sample 1.
// Nothing is counted here (on a real 800XL S5 is low for a moment at many
// address changes, and after every read: tens of thousands a second, and a
// count here cost the read that follows 32 ns); lr keeps the sample, and a
// read that then goes through with that address is counted after its drive
"8:	mov	lr, r3\n"
"	movs	r0, r3\n"
"	b	\\chk\n"
"9:	BC_STAT	8\n"						// stale: dropped
"	b	\\top\n"
"	.endm\n"

// what every engine starts with
"	.macro	BC_START\n"
"	mov	r6, r0\n"
"	mov	r8, r1\n"
"	movs	r4, #0xd0\n"
"	lsls	r4, r4, #24\n"				// SIO
"	movs	r5, #0xff\n"
"	lsls	r5, r5, #13\n"				// D0-D7
"	ldr	r7, =0x03801fff\n"				// A0-A12, R/W, S4, S5
"	movs	r0, #0\n"
"	mov	lr, r0\n"						// no retried sample yet (no read's sample is 0: R/W is high)
"	.endm\n"

// ---- Atarimax 1 MB (CAR 42, 75): 8K banks at $A000-$BFFF (S5), any
// access to $D5xx sets the bank from A0-A6, or with A7 set takes the cart
// off (RD5 low). void bc_run_s5(const uint32_t *tab, uint32_t base)
"	.section	.ram_deferred.bc_run_s5, \"ax\", %progbits\n"
"	.align	2\n"
"	.global	bc_run_s5\n"
"	.thumb_func\n"
"	.type	bc_run_s5, %function\n"
"bc_run_s5:\n"
"	BC_START\n"
"	movs	r0, #1\n"
"	lsls	r0, r0, #27\n"
"	mov	r10, r0\n"						// RD5 is high
"	b	.La_top\n"
// not selected, PHI2 high: an access to $D5xx?
".La_cc:\n"
"	bmi	.La_top\n"						// CCTL high
"	ldr	r1, [r4, #4]\n"					// a second sample: CCTL, PHI2 and A0-A7 the same
"	eors	r1, r0\n"
"	ldr	r2, =0x006000ff\n"
"	tst	r1, r2\n"
"	bne	.La_top\n"
"	b	.La_cctl\n"
".La_idle:\n"
"	lsls	r1, r0, #10\n"				// C = PHI2, N = CCTL
"	bcs	.La_cc\n"
".La_top:\n"
"	ldr	r0, [r4, #4]\n"					// GPIO_IN
".La_chk:\n"
"	lsls	r1, r0, #7\n"				// C = S5, bit 30 = R/W
"	bcs	.La_idle\n"
"	lsls	r1, r1, #2\n"				// C = R/W
"	bcc	.La_top\n"						// a write to the cart's addresses: nothing
"	BC_READ	r8, .La_top, .La_chk\n"
".La_cctl:\n"							// r0: the access, PHI2 still high
"	BC_STAT	24\n"						// one more $D5xx access
"	uxtb	r1, r0\n"					// A0-A7
"	cmp	r1, #0x80\n"
"	bhs	.La_off\n"
"	lsls	r1, r1, #13\n"				// the bank's 8K
"	adds	r1, #16\n"					// the CAR header
"	mov	r8, r1\n"
"	movs	r1, #1\n"
"	lsls	r1, r1, #27\n"
"	str	r1, [r4, #0x14]\n"				// GPIO_OUT_SET: RD5 high
"	mov	r10, r1\n"
"1:	ldr	r0, [r4, #4]\n"					// the rest of this cycle
"	lsls	r1, r0, #10\n"
"	bcs	1b\n"
"	b	.La_chk\n"
".La_off:\n"
"	movs	r1, #1\n"
"	lsls	r1, r1, #27\n"
"	str	r1, [r4, #0x18]\n"				// GPIO_OUT_CLR: RD5 low
"2:	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcs	2b\n"
// the cart is off: S5 is not looked at (a 400/800 pulls it low for any
// access to $A000-$BFFF), only $D5xx
".La_off_top:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.La_off_top\n"
"	bmi	.La_off_top\n"
"	ldr	r1, [r4, #4]\n"
"	eors	r1, r0\n"
"	ldr	r2, =0x006000ff\n"
"	tst	r1, r2\n"
"	bne	.La_off_top\n"
"	b	.La_cctl\n"
"	.pool\n"
"	.size	bc_run_s5, . - bc_run_s5\n"
"	.text\n"
"	.syntax	divided\n"
);

// ---- MegaCart 256K (CAR 30): 16K banks at $8000-$BFFF (S4: the first 8K,
// S5: the second), a byte written to $D5xx sets the bank from D0-D3, or with
// D7 set takes the cart off (RD4 and RD5 low). The byte is the last sample
// before PHI2 falls, as the XL/XE loops' CAPTURE_WRITE takes it. A read of
// $D5xx does nothing. void bc_run_s4s5(const uint32_t *tab, uint32_t base)
__asm__(
"	.syntax	unified\n"
"	.cpu	cortex-m0plus\n"
"	.thumb\n"
"	.section	.ram_deferred.bc_run_s4s5, \"ax\", %progbits\n"
"	.align	2\n"
"	.global	bc_run_s4s5\n"
"	.thumb_func\n"
"	.type	bc_run_s4s5, %function\n"
"bc_run_s4s5:\n"
"	BC_START\n"
"	movs	r2, #1\n"
"	lsls	r2, r2, #13\n"
"	adds	r1, r1, r2\n"
"	mov	r9, r1\n"						// the second 8K's base
"	movs	r0, #3\n"
"	lsls	r0, r0, #26\n"
"	mov	r10, r0\n"						// RD4 and RD5 are high
"	b	.Lm_top\n"
// not selected, PHI2 high: a write to $D5xx?
".Lm_cc:\n"
"	bmi	.Lm_top\n"						// CCTL high
"	lsls	r1, r0, #9\n"				// C = R/W
"	bcs	.Lm_top\n"						// a read of $D5xx: nothing
"	ldr	r1, [r4, #4]\n"					// a second sample: CCTL, PHI2 and R/W the same
"	eors	r1, r0\n"
"	ldr	r2, =0x00e00000\n"
"	tst	r1, r2\n"
"	bne	.Lm_top\n"
"	b	.Lm_cctl\n"
".Lm_idle:\n"
"	lsls	r1, r0, #10\n"				// C = PHI2, N = CCTL
"	bcs	.Lm_cc\n"
".Lm_top:\n"
"	ldr	r0, [r4, #4]\n"					// GPIO_IN
".Lm_chk:\n"
"	lsls	r1, r0, #7\n"				// C = S5, N = S4, bit 30 = R/W
"	bcc	.Lm_s5\n"
"	bmi	.Lm_idle\n"
"	lsls	r1, r1, #2\n"				// S4 low: C = R/W
"	bcc	.Lm_top\n"						// a write to the cart's addresses: nothing
"	BC_READ	r8, .Lm_top, .Lm_chk\n"
".Lm_s5:\n"
"	lsls	r1, r1, #2\n"
"	bcs	1f\n"
"	b	.Lm_top\n"
"1:\n"
"	BC_READ	r9, .Lm_top, .Lm_chk\n"
".Lm_cctl:\n"							// r0: the write, PHI2 still high
"	BC_STAT	24\n"						// one more $D5xx access
"1:	movs	r3, r0\n"					// the last sample before PHI2 falls has the byte
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcs	1b\n"
"	lsls	r1, r3, #11\n"
"	lsrs	r1, r1, #24\n"				// D0-D7
"	cmp	r1, #0x80\n"
"	bhs	.Lm_off\n"
"	lsls	r1, r1, #28\n"
"	lsrs	r1, r1, #14\n"				// D0-D3: the bank's 16K
"	adds	r1, #16\n"					// the CAR header
"	mov	r8, r1\n"
"	movs	r2, #1\n"
"	lsls	r2, r2, #13\n"
"	adds	r1, r1, r2\n"
"	mov	r9, r1\n"
"	movs	r1, #3\n"
"	lsls	r1, r1, #26\n"
"	str	r1, [r4, #0x14]\n"				// GPIO_OUT_SET: RD4 and RD5 high
"	mov	r10, r1\n"
"	b	.Lm_top\n"
".Lm_off:\n"
"	movs	r1, #3\n"
"	lsls	r1, r1, #26\n"
"	str	r1, [r4, #0x18]\n"				// GPIO_OUT_CLR: RD4 and RD5 low
// the cart is off: only writes to $D5xx are looked at
".Lm_off_top:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.Lm_off_top\n"
"	bmi	.Lm_off_top\n"
"	lsls	r1, r0, #9\n"
"	bcs	.Lm_off_top\n"
"	ldr	r1, [r4, #4]\n"
"	eors	r1, r0\n"
"	ldr	r2, =0x00e00000\n"
"	tst	r1, r2\n"
"	bne	.Lm_off_top\n"
"	b	.Lm_cctl\n"
"	.pool\n"
"	.size	bc_run_s4s5, . - bc_run_s4s5\n"
"	.text\n"
"	.syntax	divided\n"
);

// ---- MegaCart 512K, 1 MB and 2 MB (CAR 31, 32, 64) and MegaMax 2 MB (61):
// 16K banks at $8000-$BFFF as the MegaCart 256K's, the bank's bits from the
// type (r11). by_addr 0 (MegaCart): a byte written to $D5xx, D7 for off.
// by_addr 1 (MegaMax): any access to $D5xx, by its address, A7 for off, as
// the Atarimax. The MegaCart 256K keeps its own engine above, untouched.
// void bc_run_16k(const uint32_t *tab, uint32_t base, uint32_t bank_mask, uint32_t by_addr)
__asm__(
"	.syntax	unified\n"
"	.cpu	cortex-m0plus\n"
"	.thumb\n"
"	.section	.ram_deferred.bc_run_16k, \"ax\", %progbits\n"
"	.align	2\n"
"	.global	bc_run_16k\n"
"	.thumb_func\n"
"	.type	bc_run_16k, %function\n"
"bc_run_16k:\n"
"	BC_START\n"
"	mov	r11, r2\n"						// the bank number's bits
"	mov	r12, r3\n"						// by address?
"	movs	r2, #1\n"
"	lsls	r2, r2, #13\n"
"	adds	r1, r1, r2\n"
"	mov	r9, r1\n"						// the second 8K's base
"	movs	r0, #3\n"
"	lsls	r0, r0, #26\n"
"	mov	r10, r0\n"						// RD4 and RD5 are high
"	b	.Lg_top\n"
// not selected, PHI2 high: an access to $D5xx that counts?
".Lg_cc:\n"
"	bmi	.Lg_top\n"						// CCTL high
"	mov	r1, r12\n"
"	cmp	r1, #0\n"
"	bne	1f\n"							// by address: reads count too
"	lsls	r1, r0, #9\n"				// C = R/W
"	bcs	.Lg_top\n"						// a read of $D5xx: nothing
"1:	ldr	r1, [r4, #4]\n"					// a second sample: CCTL, PHI2, R/W and A0-A7 the same
"	eors	r1, r0\n"
"	ldr	r2, =0x00e000ff\n"
"	tst	r1, r2\n"
"	bne	.Lg_top\n"
"	b	.Lg_cctl\n"
".Lg_idle:\n"
"	lsls	r1, r0, #10\n"				// C = PHI2, N = CCTL
"	bcs	.Lg_cc\n"
".Lg_top:\n"
"	ldr	r0, [r4, #4]\n"					// GPIO_IN
".Lg_chk:\n"
"	lsls	r1, r0, #7\n"				// C = S5, N = S4, bit 30 = R/W
"	bcc	.Lg_s5\n"
"	bmi	.Lg_idle\n"
"	lsls	r1, r1, #2\n"				// S4 low: C = R/W
"	bcc	.Lg_top\n"
"	BC_READ	r8, .Lg_top, .Lg_chk\n"
".Lg_s5:\n"
"	lsls	r1, r1, #2\n"
"	bcs	1f\n"
"	b	.Lg_top\n"
"1:\n"
"	BC_READ	r9, .Lg_top, .Lg_chk\n"
".Lg_cctl:\n"							// r0: the access, PHI2 still high
"	BC_STAT	24\n"						// one more $D5xx access
"	mov	r1, r12\n"
"	cmp	r1, #0\n"
"	beq	2f\n"
"	uxtb	r3, r0\n"					// by address: A0-A7
"	b	4f\n"
"2:	movs	r3, r0\n"					// by data: the last sample before PHI2 falls has the byte
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcs	2b\n"
"	lsls	r3, r3, #11\n"
"	lsrs	r3, r3, #24\n"				// D0-D7
"4:	cmp	r3, #0x80\n"
"	bhs	.Lg_off\n"
"	mov	r1, r11\n"
"	ands	r3, r1\n"					// the bank
"	lsls	r3, r3, #14\n"				// its 16K
"	adds	r3, #16\n"					// the CAR header
"	mov	r8, r3\n"
"	movs	r2, #1\n"
"	lsls	r2, r2, #13\n"
"	adds	r3, r3, r2\n"
"	mov	r9, r3\n"
"	movs	r1, #3\n"
"	lsls	r1, r1, #26\n"
"	str	r1, [r4, #0x14]\n"				// GPIO_OUT_SET: RD4 and RD5 high
"	mov	r10, r1\n"
"6:	ldr	r0, [r4, #4]\n"					// the rest of this cycle (by address; by data PHI2 is low already)
"	lsls	r1, r0, #10\n"
"	bcs	6b\n"
"	b	.Lg_chk\n"
".Lg_off:\n"
"	movs	r1, #3\n"
"	lsls	r1, r1, #26\n"
"	str	r1, [r4, #0x18]\n"				// GPIO_OUT_CLR: RD4 and RD5 low
"7:	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcs	7b\n"
// the cart is off: only $D5xx is looked at
".Lg_off_top:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.Lg_off_top\n"
"	bmi	.Lg_off_top\n"
"	mov	r1, r12\n"
"	cmp	r1, #0\n"
"	bne	5f\n"
"	lsls	r1, r0, #9\n"
"	bcs	.Lg_off_top\n"
"5:	ldr	r1, [r4, #4]\n"
"	eors	r1, r0\n"
"	ldr	r2, =0x00e000ff\n"
"	tst	r1, r2\n"
"	bne	.Lg_off_top\n"
"	b	.Lg_cctl\n"
"	.pool\n"
"	.size	bc_run_16k, . - bc_run_16k\n"
"	.text\n"
"	.syntax	divided\n"
);

// ---------------------------------------------------------------------------
// The 400/800: the same read (BC_READ's samples, load and drive, instruction
// for instruction up to the drive), under the RAS framing. Pin S (bit 22) is
// RASTIME there: it falls with PHI2, is low ~37 cycles, high for the rest
// (findings 1, 8), so "PHI2 high" says nothing about the address. What PHI2
// did for the XL/XE engines comes from the pin S fall:
//   the fall   seen where the engine polls (idle with pin S high, while a
//              byte is driven, in the polls after the drive): SysTick then
//              is r11 (BC_FALL). A fall the engine doesn't see (a read
//              started in a cycle's last cycles, a write to the cart's
//              addresses, an address read twice) costs only the next
//              cycle's $D5xx window: its time is then past the window's end
//   a read     starts as on the XL/XE when S5 (S4) is low with R/W high: the
//              74LS42 pulls them low for any access to the range (finding
//              2), so the cart being switched on is the engine's own state
//              (the off loops look at $D5xx only). The byte is held through
//              the fall until the address or a select changes, as on the
//              XL/XE (the 6502 reads an address twice in a row, and right
//              after the fall the old address is still there: a read
//              started on it would cost the next one its time)
//   $D5xx      taken from a sample at least `delay` cycles after the fall
//              (the bus timing scan's sample point, ras_sample_delay) and
//              before `end` (the cycle's last cycles: an address is valid
//              to its cycle's end, and CCTL comes late, finding 4), pin S
//              high, confirmed by a second sample
//   a write's  byte: the sample one poll before the last with pin S high
//              (the RAS loops' CAPTURE_WRITE; finding 21)
//   missed, late, tight: as on the XL/XE, pin S for PHI2: both fall
//              together (RASTIME a gate later, and the 800's data buffer
//              costs the byte ~20 ns more: finding 5)
// Registers as the XL/XE engines', but r11 SysTick at the fall, r12 the
// sample a retry took up (lr is bc_ras_stat's). On the stack: delay, end
// (and for the 16K engine the bank's bits and "by address"). MegaCart 256K
// runs on the 16K engine here.
__asm__(
"	.syntax	unified\n"
"	.cpu	cortex-m0plus\n"
"	.thumb\n"

// r11 = SysTick now: pin S has just been seen low after high (r1)
"	.macro	BC_FALL\n"
"	ldr	r1, =0xe000e018\n"				// SYST_CVR
"	ldr	r1, [r1]\n"
"	mov	r11, r1\n"
"	.endm\n"

// bigcart_stats' counter at r3 += 1, stopping at its top (r1, r2): a call,
// where there is time for one
"	.section	.ram_deferred.bc_ras_stat, \"ax\", %progbits\n"
"	.align	2\n"
"	.thumb_func\n"
"	.type	bc_ras_stat, %function\n"
"bc_ras_stat:\n"
"	ldr	r1, =bigcart_stats\n"
"	ldr	r2, [r1, r3]\n"
"	adds	r2, #1\n"
"	beq	1f\n"
"	str	r2, [r1, r3]\n"
"1:	bx	lr\n"
"	.pool\n"
"	.size	bc_ras_stat, . - bc_ras_stat\n"

// Not selected, pin S high, CCTL low. Too soon after the fall, or past the
// window: to \\back. Else two samples, r0 the access: pin S high, CCTL low,
// and CCTL, pin S, R/W and A0-A7 the same in both, or to \\back
"	.macro	BC_CC back\n"
"	ldr	r1, =0xe000e018\n"
"	ldr	r1, [r1]\n"
"	mov	r2, r11\n"
"	subs	r2, r2, r1\n"				// (SysTick counts down)
"	lsls	r2, r2, #8\n"
"	lsrs	r2, r2, #8\n"				// cycles since the fall
"	ldr	r1, [sp, #0]\n"
"	cmp	r2, r1\n"
"	blo	\\back\n"
"	ldr	r1, [sp, #4]\n"
"	cmp	r2, r1\n"
"	bhs	\\back\n"
"	ldr	r0, [r4, #4]\n"
"	ldr	r1, [r4, #4]\n"
"	lsls	r2, r0, #10\n"				// C = pin S, N = CCTL
"	bcc	\\back\n"
"	bmi	\\back\n"
"	eors	r1, r0\n"
"	ldr	r2, =0x00e000ff\n"
"	tst	r1, r2\n"
"	bne	\\back\n"
"	.endm\n"

// A read, as BC_READ to the drive. Then the byte is held: with pin S in
// the compare (r3) until it has fallen, r0 following it; after the fall
// until the address or a select changes, as the XL/XE's hold
"	.macro	BC_RREAD base, top, chk\n"
"	lsls	r1, r0, #19\n"
"	lsrs	r1, r1, #19\n"				// A0-A12
"	add	r1, \\base\n"					// q: the byte's offset in the file
"	lsrs	r2, r1, #9\n"
"	lsls	r2, r2, #2\n"
"	ldr	r2, [r6, r2]\n"					// tab[q >> 9]
"	ldr	r3, [r4, #4]\n"					// sample 2
"	eors	r0, r3\n"
"	tst	r0, r7\n"
"	bne	8f\n"
"	ldrb	r2, [r2, r1]\n"				// the byte: RAM, or flash (the core waits)
"	ldr	r0, [r4, #4]\n"					// sample 3
"	eors	r3, r0\n"
"	tst	r3, r7\n"
"	bne	9f\n"
"	lsls	r2, r2, #13\n"
"	add	r2, r10\n"
"	str	r2, [r4, #0x10]\n"				// GPIO_OUT: the byte, RD4/RD5 as they are
"	str	r5, [r4, #0x24]\n"				// GPIO_OE_SET: D0-D7 driven
"	bics	r3, r0\n"
"	lsls	r3, r3, #9\n"				// N = pin S high at sample 2 and low at sample 3
"	bmi	2f\n"
"	BC_POLL	5f\n"						// pin S low already: late
"	BC_POLL	6f\n"						// ... 9 or 18 cycles on: tight
"	BC_POLL	6f\n"
"10:	mov	r1, r12\n"						// was this read started again?
"	eors	r1, r0\n"
"	tst	r1, r7\n"
"	beq	11f\n"
"12:	movs	r3, #1\n"
"	lsls	r3, r3, #22\n"				// pin S
"15:	orrs	r3, r7\n"
"7:	ldr	r1, [r4, #4]\n"					// hold, the fall not yet seen
"	eors	r1, r0\n"
"	tst	r1, r3\n"
"	beq	7b\n"
"	tst	r1, r7\n"
"	bne	3f\n"
"	bics	r3, r7\n"					// pin S changed: r0 follows
"	eors	r0, r3\n"
"	tst	r0, r3\n"
"	bne	15b\n"							// it rose (the byte came while it was low)
"	BC_FALL\n"
"13:	ldr	r1, [r4, #4]\n"					// hold, after the fall
"	eors	r1, r0\n"
"	tst	r1, r7\n"
"	beq	13b\n"
"3:	str	r5, [r4, #0x28]\n"				// GPIO_OE_CLR: D0-D7 inputs
"	ldr	r0, [r4, #4]\n"					// the next read's sample 1, if the cart is selected again
"	b	\\chk\n"
// pin S fell during the read or with the byte just out: counted, and to the
// hold after the fall at once: the next address is on its way, and what is
// done here is time its read hasn't (a retried read that ends here is
// counted retried at the next read of its address that doesn't)
"2:	movs	r3, #28\n"					// missed (the fall's time: up to the read late)
"	b	14f\n"
"5:	movs	r3, #16\n"					// late
"	b	14f\n"
"6:	movs	r3, #20\n"					// tight
"14:	ldr	r1, =bigcart_stats\n"
"	ldr	r2, [r1, r3]\n"
"	adds	r2, #1\n"
"	beq	16f\n"
"	str	r2, [r1, r3]\n"
"16:	BC_FALL\n"
"	b	13b\n"
"11:	movs	r3, #12\n"					// retried
"	bl	bc_ras_stat\n"
"	movs	r1, #0\n"
"	mov	r12, r1\n"
"	b	12b\n"
"8:	mov	r12, r3\n"						// not settled before the load: sample 2 as a new sample 1
"	movs	r0, r3\n"
"	b	\\chk\n"
"9:	movs	r3, #8\n"					// stale: dropped
"	bl	bc_ras_stat\n"
"	b	\\top\n"
"	.endm\n"

// ---- Atarimax 1 MB (CAR 42, 75) on a 400/800
// void bc_run_s5_ras(const uint32_t *tab, uint32_t base, uint32_t delay, uint32_t end)
"	.section	.ram_deferred.bc_run_s5_ras, \"ax\", %progbits\n"
"	.align	2\n"
"	.global	bc_run_s5_ras\n"
"	.thumb_func\n"
"	.type	bc_run_s5_ras, %function\n"
"bc_run_s5_ras:\n"
"	push	{r2, r3}\n"					// [sp] delay, [sp, #4] end
"	BC_START\n"
"	mov	r12, r0\n"						// no retried sample yet
"	movs	r0, #1\n"
"	lsls	r0, r0, #27\n"
"	mov	r10, r0\n"						// RD5 is high
".Lb_fall:\n"
"	BC_FALL\n"
"	b	.Lb_top\n"
// not selected, pin S high at the sample before
".Lb_high:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #7\n"				// C = S5
"	bcc	.Lb_rd\n"
"	lsls	r1, r0, #10\n"				// C = pin S, N = CCTL
"	bcc	.Lb_fall\n"
"	bmi	.Lb_high\n"
"	b	.Lb_cc\n"
".Lb_idleh:\n"
"	bmi	.Lb_high\n"
"	b	.Lb_cc\n"
".Lb_idle:\n"
"	lsls	r1, r0, #10\n"
"	bcs	.Lb_idleh\n"					// pin S low: on
// any sample
".Lb_top:\n"
"	ldr	r0, [r4, #4]\n"					// GPIO_IN
".Lb_chk:\n"
"	lsls	r1, r0, #7\n"				// C = S5, bit 30 = R/W
"	bcs	.Lb_idle\n"
".Lb_rd:\n"
"	lsls	r1, r1, #2\n"				// C = R/W
"	bcc	.Lb_top\n"						// a write to the cart's addresses: nothing
"	BC_RREAD	r8, .Lb_top, .Lb_chk\n"
".Lb_ccn:\n"
"	b	.Lb_high\n"
".Lb_cc:\n"
"	BC_CC	.Lb_ccn\n"
".Lb_cctl:\n"							// r0: the access
"	movs	r3, #24\n"
"	bl	bc_ras_stat\n"					// one more $D5xx access
"	uxtb	r1, r0\n"					// A0-A7
"	cmp	r1, #0x80\n"
"	bhs	.Lb_off\n"
"	lsls	r1, r1, #13\n"				// the bank's 8K
"	adds	r1, #16\n"					// the CAR header
"	mov	r8, r1\n"
"	movs	r1, #1\n"
"	lsls	r1, r1, #27\n"
"	str	r1, [r4, #0x14]\n"				// GPIO_OUT_SET: RD5 high
"	mov	r10, r1\n"
".Lb_rest:\n"
"	ldr	r0, [r4, #4]\n"					// the rest of this cycle
"	lsls	r1, r0, #10\n"
"	bcs	.Lb_rest\n"
"	b	.Lb_fall\n"
".Lb_off:\n"
"	movs	r1, #1\n"
"	lsls	r1, r1, #27\n"
"	str	r1, [r4, #0x18]\n"				// GPIO_OUT_CLR: RD5 low
".Lb_offw:\n"
"	ldr	r0, [r4, #4]\n"					// the rest of this cycle
"	lsls	r1, r0, #10\n"
"	bcs	.Lb_offw\n"
// the cart is off: only $D5xx
".Lb_offf:\n"
"	BC_FALL\n"
".Lb_offl:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.Lb_offl\n"
".Lb_offh:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.Lb_offf\n"
"	bmi	.Lb_offh\n"
"	BC_CC	.Lb_offh\n"
"	b	.Lb_cctl\n"
"	.pool\n"
"	.size	bc_run_s5_ras, . - bc_run_s5_ras\n"

// ---- MegaCart 256K to 2 MB (CAR 30, 31, 32, 64) and MegaMax 2 MB (61) on a 400/800
// void bc_run_16k_ras(const uint32_t *tab, uint32_t base, uint32_t delay, uint32_t end, uint32_t bank_mask, uint32_t by_addr)
"	.section	.ram_deferred.bc_run_16k_ras, \"ax\", %progbits\n"
"	.align	2\n"
"	.global	bc_run_16k_ras\n"
"	.thumb_func\n"
"	.type	bc_run_16k_ras, %function\n"
"bc_run_16k_ras:\n"
"	push	{r2, r3}\n"					// [sp] delay, [sp, #4] end, [sp, #8] the bank's bits, [sp, #12] by address?
"	BC_START\n"
"	mov	r12, r0\n"						// no retried sample yet
"	movs	r2, #1\n"
"	lsls	r2, r2, #13\n"
"	adds	r1, r1, r2\n"
"	mov	r9, r1\n"						// the second 8K's base
"	movs	r0, #3\n"
"	lsls	r0, r0, #26\n"
"	mov	r10, r0\n"						// RD4 and RD5 are high
".Lh_fall:\n"
"	BC_FALL\n"
"	b	.Lh_top\n"
// $D5xx as BC_CC, and for the MegaCart a read: nothing, to \\back. r0 the access
"	.macro	BC_CCD back\n"
"	BC_CC	\\back\n"
"	ldr	r1, [sp, #12]\n"
"	cmp	r1, #0\n"
"	bne	.Lh_cctl\n"
"	lsls	r1, r0, #9\n"				// C = R/W
"	bcs	\\back\n"
"	b	.Lh_cctl\n"
"	.endm\n"
// not selected, pin S high at the sample before
".Lh_high:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #7\n"				// C = S5, N = S4
"	bcc	.Lh_s5\n"
"	bpl	.Lh_s4\n"
"	lsls	r1, r0, #10\n"				// C = pin S, N = CCTL
"	bcc	.Lh_fall\n"
"	bmi	.Lh_high\n"
"	b	.Lh_cc\n"
".Lh_idleh:\n"
"	bmi	.Lh_high\n"
"	b	.Lh_cc\n"
".Lh_idle:\n"
"	lsls	r1, r0, #10\n"
"	bcs	.Lh_idleh\n"					// pin S low: on
// any sample
".Lh_top:\n"
"	ldr	r0, [r4, #4]\n"					// GPIO_IN
".Lh_chk:\n"
"	lsls	r1, r0, #7\n"				// C = S5, N = S4, bit 30 = R/W
"	bcc	.Lh_s5\n"
"	bmi	.Lh_idle\n"
".Lh_s4:\n"
"	lsls	r1, r1, #2\n"				// C = R/W
"	bcc	.Lh_top\n"
"	BC_RREAD	r8, .Lh_top, .Lh_chk\n"
".Lh_s5:\n"
"	lsls	r1, r1, #2\n"
"	bcs	1f\n"
"	b	.Lh_top\n"
"1:\n"
"	BC_RREAD	r9, .Lh_top, .Lh_chk\n"
".Lh_ccn:\n"
"	b	.Lh_high\n"
".Lh_cc:\n"
"	BC_CCD	.Lh_ccn\n"
// r3: the byte or A0-A7 that sets the bank, or with bit 7 takes the cart off (to \\off)
"	.macro	BC_SET16 off\n"
"	cmp	r3, #0x80\n"
"	bhs	\\off\n"
"	ldr	r1, [sp, #8]\n"
"	ands	r3, r1\n"					// the bank
"	lsls	r3, r3, #14\n"				// its 16K
"	adds	r3, #16\n"					// the CAR header
"	mov	r8, r3\n"
"	movs	r2, #1\n"
"	lsls	r2, r2, #13\n"
"	adds	r3, r3, r2\n"
"	mov	r9, r3\n"
"	mov	r1, r10\n"
"	str	r1, [r4, #0x14]\n"				// GPIO_OUT_SET: RD4 and RD5 high
"	.endm\n"
".Lh_cctl:\n"							// r0: the access, pin S still high
"	movs	r3, #24\n"
"	bl	bc_ras_stat\n"					// one more $D5xx access
"	ldr	r1, [sp, #12]\n"
"	cmp	r1, #0\n"
"	beq	.Lh_data\n"
"	uxtb	r3, r0\n"					// by address: A0-A7
"	BC_SET16	.Lh_offa\n"
".Lh_rest:\n"
"	ldr	r0, [r4, #4]\n"					// the rest of this cycle
"	lsls	r1, r0, #10\n"
"	bcs	.Lh_rest\n"
"	b	.Lh_fall\n"
".Lh_data:\n"
"	movs	r2, r0\n"					// by data: the byte is in the sample one poll before the last with pin S high
".Lh_wr:\n"
"	movs	r3, r2\n"
"	movs	r2, r0\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcs	.Lh_wr\n"
"	BC_FALL\n"
"	lsls	r3, r3, #11\n"
"	lsrs	r3, r3, #24\n"				// D0-D7
"	BC_SET16	.Lh_offd\n"
"	b	.Lh_top\n"
".Lh_offd:\n"
"	mov	r1, r10\n"
"	str	r1, [r4, #0x18]\n"				// GPIO_OUT_CLR: RD4 and RD5 low
"	b	.Lh_offl\n"
".Lh_offa:\n"
"	mov	r1, r10\n"
"	str	r1, [r4, #0x18]\n"
".Lh_offw:\n"
"	ldr	r0, [r4, #4]\n"					// the rest of this cycle
"	lsls	r1, r0, #10\n"
"	bcs	.Lh_offw\n"
// the cart is off: only $D5xx
".Lh_offf:\n"
"	BC_FALL\n"
".Lh_offl:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.Lh_offl\n"
".Lh_offh:\n"
"	ldr	r0, [r4, #4]\n"
"	lsls	r1, r0, #10\n"
"	bcc	.Lh_offf\n"
"	bmi	.Lh_offh\n"
"	BC_CCD	.Lh_offh\n"
"	.pool\n"
"	.size	bc_run_16k_ras, . - bc_run_16k_ras\n"
"	.text\n"
"	.syntax	divided\n"
);

void bc_run_s5(const uint32_t *tab, uint32_t base);
void bc_run_s4s5(const uint32_t *tab, uint32_t base);
void bc_run_16k(const uint32_t *tab, uint32_t base, uint32_t bank_mask, uint32_t by_addr);
void bc_run_s5_ras(const uint32_t *tab, uint32_t base, uint32_t delay, uint32_t end);
void bc_run_16k_ras(const uint32_t *tab, uint32_t base, uint32_t delay, uint32_t end, uint32_t bank_mask, uint32_t by_addr);

// The flash to its fast divider, then the engine. RAM code from here on.
static void BC_RAM(bc_enter)(uint32_t family, const uint32_t *tab, uint32_t base, uint32_t bank_mask)
{
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	if (family == BIGCART_S5)
		bc_run_s5(tab, base);
	else if (family == BIGCART_S4S5)
		bc_run_s4s5(tab, base);
	else
		bc_run_16k(tab, base, bank_mask, family == BIGCART_16K_ADDR);
	while (1) ;
}

// ... on a 400/800: the scan's sample point and the $D5xx window's end with it
static void BC_RAM(bc_enter_ras)(uint32_t family, const uint32_t *tab, uint32_t base, uint32_t bank_mask)
{
	uint32_t delay = ras_sample_delay, end = measured_s_period - BIGCART_RAS_END;
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	if (family == BIGCART_S5)
		bc_run_s5_ras(tab, base, delay, end);
	else
		bc_run_16k_ras(tab, base, delay, end, bank_mask, family == BIGCART_16K_ADDR);
	while (1) ;
}

// ---------------------------------------------------------------------------
// flash code again

// Is there an engine for this type in the build?
bool bigcart_engine(const bigcart_type_t *t)
{
	return t->family == BIGCART_S5 || t->family == BIGCART_S4S5 || t->family == BIGCART_16K_DATA || t->family == BIGCART_16K_ADDR;
}

// cart_ram is being used for something else (a directory, another file):
// the table bigcart_load made is gone, nothing is ready to start
void bigcart_forget(void)
{
	bc_type = NULL;
}

// Starts the cart bigcart_load made ready, at ACTIVATE_CART; never returns
// (but at once, if nothing is ready). Core 1 is reset first: nothing should
// have it running here (the ATR mode never comes back, the video player
// resets it when it ends), and nothing may run beside the engine.
// Interrupts off for good.
void bigcart_run(void)
{
	const bigcart_type_t *t = bc_type;
	if (!t || !bigcart_engine(t))
		return;
	multicore_reset_core1();
	save_and_disable_interrupts();
	bigcart_stats = (bigcart_stats_t){ .magic = BIGCART_STATS_MAGIC, .car_type = t->car_type };
	gpio_set_dir_in_masked(0x001FE000u);			// D0-D7
	gpio_put(26, t->family != BIGCART_S5);			// RD4: the 16K carts' $8000-$9FFF
	gpio_put(27, 1);								// RD5
	if (ras_mode)
		bc_enter_ras(t->family, (const uint32_t *)(void *)cart_ram, bigcart_base(t, BIGCART_CAR_HEADER, t->start_bank), t->bank_mask);
	bc_enter(t->family, (const uint32_t *)(void *)cart_ram, bigcart_base(t, BIGCART_CAR_HEADER, t->start_bank), t->bank_mask);
}
