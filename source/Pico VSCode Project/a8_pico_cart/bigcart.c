/**
 * The cartridges served from flash: the Pico side. bigcart.h has the types'
 * descriptions, the rules and the design's place; docs/400-800-PORT.md,
 * "Carts over 128K".
 *
 * A 400/800 (bc8_*; bc800.S has the engine): EVERY cartridge image, of any
 * size and type. bigcart_load notes where each sector of the file is in
 * flash, makes the type's views and switch table of that (bigcart.h,
 * bc8_build), and checks every byte with the flash at clk_sys/2 (125 MHz,
 * ABOVE the Boya chip's rated 108/120 MHz: the user's choice, only while a
 * cartridge runs or is checked) against the file as FatFs reads it at the
 * normal setup. bigcart_run (at ACTIVATE_CART) sets the flash to that clock
 * for good and starts the read loop on core 0 and the bank side on core 1.
 * Nothing of the image is loaded into RAM.
 *
 * An XL/XE (the seven types over 128K; the others are load_file's and
 * upstream's loops there): the table with one entry per 512-byte sector of
 * the file, the hot sectors copied to cart_ram, the same check, and the
 * engines below.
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
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/scb.h"
#include "hardware/structs/sio.h"
#include "hardware/structs/ssi.h"
#include "hardware/structs/psm.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/timer.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/iobank0.h"
#include "hardware/regs/m0plus.h"
#include "hardware/regs/addressmap.h"
#include "ff.h"
#include "flash_fs.h"
#include "fatfs_disk.h"
#include "bigcart.h"

#if !FF_FS_TINY
#error "bigcart_load reads each sector from the volume's window (FF_FS_TINY)"
#endif

extern unsigned char cart_ram[128 * 1024];
extern char errorBuf[40];
extern bool ras_mode;									// atari_cart.c: a 400/800 (pin S is RASTIME)
extern uint32_t ras_sample_delay, measured_s_period;	// ... its sample point and its bus cycle, in core cycles (250 MHz)
extern unsigned char cart_d5xx[256];					// the menu's $D5xx window

_Static_assert(BIGCART_RAM == 128 * 1024, "cart_ram's size");

#define BC_RAM(name)	__attribute__((noinline, section(".ram_deferred." #name))) name
#define BC_SYNC_AT		0x100	// words of the firmware's own image (its vector table), read back after the fast reads

// bc_env_t (bigcart.h: what the RAM code needs to get back to the normal
// setup) lives in cart_ram, in the 508 bytes between the table's end and the
// first hot sector (RAM is short: nothing of a big cart is in .bss but
// bc_type and the XL/XE engines' counters)
#define BC_ENV_SIZE	((sizeof(bc_env_t) + 3u) & ~3u)
_Static_assert(BIGCART_TAB_BYTES + BC_ENV_SIZE <= BIGCART_HOT_AT && BIGCART_MAX_SECTORS * 4u + BC_ENV_SIZE <= BIGCART_HOT_AT_2M,
	"bc_env_t fits between the table and the hot sectors");

static const bigcart_type_t *bc_type;	// the cart bigcart_load checked last, or NULL
static uint8_t bc_hdr;					// ... its file's header (a 400/800)
static bool bc_b3;						// ... made with bank 3's RAM

// the XL/XE engines' counters: in RAM that start-up leaves alone, for the menu
// after the cart's button (atari_cart.c shows them with the bus timing scan's map)
bigcart_stats_t __uninitialized_ram(bigcart_stats);

// ---------------------------------------------------------------------------
// RAM code

// The flash clock divider and RX sample delay; the SSI's mode stays as
// boot2 left it (memory-mapped reads go on working). The SSI must be idle
// and disabled for the change, and nothing may read flash meanwhile.
void BC_RAM(bc_ssi)(uint32_t div, uint32_t dly)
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
void BC_RAM(bc_leave)(bc_env_t *e)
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

// The 400/800's preflight: the file's bytes from q to end in order, each from
// its sector's place in flash (sec: what the views' words are made of), with
// the flash at the engines' setup
static void BC_RAM(bc8_preflight)(bc_env_t *e, const uint32_t *sec, uint32_t q, uint32_t end, bigcart_sum_t *sum)
{
	uint32_t s1 = 0, s2 = 0;
	uint32_t irq = save_and_disable_interrupts();
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	for (; q != end; q++) {
		s1 += *(const volatile uint8_t *)(uintptr_t)(sec[q / BIGCART_SECTOR] + q % BIGCART_SECTOR);
		s2 += s1;
	}
	bc_leave(e);
	restore_interrupts(irq);
	sum->s1 = s1;
	sum->s2 = s2;
}

// ---------------------------------------------------------------------------
// flash code, at the normal setup

void bc_env_init(bc_env_t *e)
{
	e->resync = 0;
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

// Makes cart_ram ready for the cartridge in fil (an open file of type t,
// with hdr bytes of header: 16 for a CAR, 0 without): on an XL/XE (the types
// over 128K) the table, the hot sectors, and the preflight. True if it can be
// launched; else errorBuf says why. cart_ram is overwritten either way (the
// menu reads its directory again after an error).
// On a 400/800, every type: where the file's sectors are, the views and the
// switch table made of them (bigcart.h; b3: with bank 3's RAM, ram, where the
// cartridge shows nothing), the preflight of every byte at the engines' flash
// setup, and the menu's line before the start. Nothing of the image is kept
// in RAM but the pieces bc8_build puts together
bool bigcart_load(FIL *fil, const bigcart_type_t *t, uint32_t hdr, bool b3, uint8_t *ram)
{
	uint32_t *tab = (uint32_t *)(void *)&cart_ram[ras_mode ? BC8_SEC_AT : 0];
	bc_env_t *env = (bc_env_t *)(void *)&cart_ram[ras_mode ? BC8_ENV_AT : bigcart_hot_at(t) - BC_ENV_SIZE];
	uint32_t total = t->size + hdr, n = bigcart_sectors(t, hdr);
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
		uint32_t from = s ? 0 : hdr;
		uint32_t len = total - s * BIGCART_SECTOR < BIGCART_SECTOR ? total - s * BIGCART_SECTOR : BIGCART_SECTOR;
		bigcart_sum_add(&want, win + from, len - from);
		uint32_t where = XIP_NOCACHE_NOALLOC_BASE + at;
		if (ras_mode) {
			tab[s] = where;
			continue;
		}
		int32_t slot = bigcart_hot_slot(t, BIGCART_CAR_HEADER, bigcart_hot_room(t), s);
		if (slot >= 0) {
			where = (uint32_t)(uintptr_t)&cart_ram[bigcart_hot_at(t) + (uint32_t)slot * BIGCART_SECTOR];
			memcpy((void *)(uintptr_t)where, win, BIGCART_SECTOR);
		}
		tab[s] = bigcart_tab_entry(where, s);
	}
	if (ras_mode) {
		bc8_build_t b = { .t = t, .hdr = hdr, .b3 = b3, .patch = true, .ram = (uint32_t)(uintptr_t)ram, .sec = tab,
			.tab = (uint32_t *)(void *)&cart_ram[BC8_TAB_AT], .tab_at = (uint32_t)(uintptr_t)&cart_ram[BC8_TAB_AT],
			.lut = (uint32_t *)(void *)&cart_ram[BC8_LUT_AT], .fill = (uint32_t)(uintptr_t)&cart_ram[BC8_FILL_AT],
			.piece = (uint32_t)(uintptr_t)&cart_ram[BC8_PIECE_AT], .piece_end = (uint32_t)(uintptr_t)&cart_ram[BC8_SEC_AT] };
		if (bc_views(t) * bc8_view_words(t, b3) * 4 > BC8_TAB_BYTES || !bc8_build(&b)) {
			strcpy(errorBuf, BIGCART_MSG_NO_ENGINE);
			return false;
		}
		if (b3)
			memset(ram, 0, 16384);
		bc8_preload(&b, (uint32_t *)(void *)&cart_ram[BC8_BUF_BYTES], (uint32_t)(uintptr_t)cart_ram);
	}

	bc_env_init(env);
	// several passes, each from the normal setup to the fast one and back
	for (int pass = 0; pass < BIGCART_PREFLIGHT_PASSES; pass++) {
		if (ras_mode)
			bc8_preflight(env, tab, hdr, total, &got);
		else
			bc_preflight(env, tab, BIGCART_CAR_HEADER, t->size, &got);
		if (got.s1 != want.s1 || got.s2 != want.s2) {
			strcpy(errorBuf, BIGCART_MSG_CHECK);
			return false;
		}
	}
	if (ras_mode)
		memcpy(&cart_d5xx[BC8_LINE_AT], BC8_MSG_RUN, sizeof BC8_MSG_RUN);
	bc_type = t;
	bc_hdr = (uint8_t)hdr;
	bc_b3 = b3;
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

void bc_run_s5(const uint32_t *tab, uint32_t base);
void bc_run_s4s5(const uint32_t *tab, uint32_t base);
void bc_run_16k(const uint32_t *tab, uint32_t base, uint32_t bank_mask, uint32_t by_addr);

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

// ---------------------------------------------------------------------------
// The 400/800: bc800.S has the engines: the read loop on core 0 (bc_read8:
// one row a view, $A000-$BFFF; bc_read16: two) and
// the bank side on core 1 (bc8_bank), which bc8_run copies, with its
// parameters, to the 4K RAM bank at 0x20040000. The shared pointer, the one
// word between them (the view in sight: core 1 writes it, core 0 reads it),
// is in the 4K bank above, at 0x20041000. Core 0's code, the views and the
// buffer are in the main RAM's banks: neither core's code is where the
// other's data is, and core 0 has the bus's priority besides.
#define BC8_BANK_AT		0x20040000u
#define BC8_SHARED_AT	0x20041000u

typedef struct {				// bc8_bank's parameters (bc800.S: P_*)
	const uint32_t *lut;		// the switch table
	uint32_t **shared;
	uint32_t mask;				// by address: bit 31; by data: 0x3fc
	uint32_t row_size;			// a view: 128 bytes or 256
	uint32_t sel;				// the selects that count at the start: S4's and S5's bits in GPIO_IN
	uint32_t cc_hi, cc_lo;		// a $D5xx access counts while cc_lo < core 1's SysTick <= cc_hi
	uint32_t end;				// core 1's SysTick at the cycle's end
	uint8_t *buf;				// the buffer
	uint32_t *live;				// core 1's own view
	uint32_t half;				// (its own: the 8K being filled,
	uint32_t *row;				// ... that 8K's row,
	int32_t copy;				// ... the view's words still to copy,
	uint32_t word;				// ... four bytes on their way to the buffer)
	uint32_t smp;				// cycles from the fall to the scan's sample point
	const uint32_t *bank;		// the view the buffer is for
	int32_t adj;				// the file's header less 16
	uint32_t amask;				// by data: the $D5xx addresses that count: amask, aval << 8
	uint32_t cntn, cnt;			// by count: the count's top + 1, the count
	const uint32_t *bb;			// Bounty Bob: its views
	uint32_t bbst;				// ... the one in sight
	const uint32_t *pend;		// (its own: a view switched to in this cycle)
	volatile uint32_t go;		// 0: core 1 waits at its start; ACTIVATE sets it
} bc8_bank_t;
_Static_assert(offsetof(bc8_bank_t, shared) == 4 && offsetof(bc8_bank_t, mask) == 8 && offsetof(bc8_bank_t, row_size) == 12 &&
	offsetof(bc8_bank_t, sel) == 16 && offsetof(bc8_bank_t, cc_hi) == 20 && offsetof(bc8_bank_t, cc_lo) == 24 &&
	offsetof(bc8_bank_t, end) == 28 && offsetof(bc8_bank_t, buf) == 32 && offsetof(bc8_bank_t, live) == 36 && offsetof(bc8_bank_t, half) == 40 &&
	offsetof(bc8_bank_t, row) == 44 && offsetof(bc8_bank_t, copy) == 48 && offsetof(bc8_bank_t, word) == 52 && offsetof(bc8_bank_t, smp) == 56 &&
	offsetof(bc8_bank_t, bank) == 60 && offsetof(bc8_bank_t, adj) == 64 && offsetof(bc8_bank_t, amask) == 68 && offsetof(bc8_bank_t, cntn) == 72 &&
	offsetof(bc8_bank_t, cnt) == 76 && offsetof(bc8_bank_t, bb) == 80 && offsetof(bc8_bank_t, bbst) == 84 && offsetof(bc8_bank_t, pend) == 88 && offsetof(bc8_bank_t, go) == 92 && sizeof(bc8_bank_t) == 96,
	"bc800.S has bc8_bank_t's offsets in its code");
_Static_assert(BC8_ENV_AT + BC_ENV_SIZE <= BC8_FILL_AT && BC8_END <= 104u * 1024u, "the 400/800's views and work area fit cart_ram below bank 3's RAM");
_Static_assert(BC8_ROW_RAM * 4 == 68 && BC8_ROW_FLAGS * 4 == 72 && BC8_ROW_WORDS * 4 == 128, "bc800.S has a row's size and its words 17 and 18 in its code");

void bc_read8(uint32_t **shared, uint32_t hdr) __attribute__((noreturn));
void bc_read16(uint32_t **shared, uint32_t hdr) __attribute__((noreturn));
extern const uint8_t bc8_bank_start[], bc8_bank_par[], bc8_bank_end[];

// One word of the boot ROM's start sequence for core 1: sent, and its echo
// awaited (no wfe: nothing may interrupt here)
static inline __attribute__((always_inline)) bool bc8_word(uint32_t w)
{
	while (!(sio_hw->fifo_st & SIO_FIFO_ST_RDY_BITS)) ;
	sio_hw->fifo_wr = w;
	__asm volatile ("sev");
	while (!(sio_hw->fifo_st & SIO_FIFO_ST_VLD_BITS)) ;
	return sio_hw->fifo_rd == w;
}

// ACTIVATE on a 400/800: the flash to its fast divider, core 1 let go (it
// waits at bc8_bank's start: bigcart_park), core 0 into the read loop (loop:
// 0: one row a view, 1: two). RAM code from here on, on both cores
static void BC_RAM(bc8_enter)(uint32_t loop, uint32_t **shared, uint32_t hdr, volatile uint32_t *go)
{
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	*go = 1;
	if (loop)
		bc_read16(shared, hdr);
	bc_read8(shared, hdr);
}

// Core 1 started into bc8_bank, where it waits for ACTIVATE: its code and
// parameters in their RAM bank, the shared pointer at core 1's own view
// (the power-on view, in the buffer: bc8_preload). Done when the cartridge
// is ready (atari_cart.c: the last thing of OPEN_ITEM, after Remember's
// flash write: core 0's stack is deep in that, down into this bank), not at
// ACTIVATE: a 400/800's OS sizes its RAM first thing in its cold start and
// is at $8000 some 320 bus cycles (0.18 ms) after the menu's jump there:
// with bank 3 under a cartridge that shows only $A000-$BFFF the RAM must
// answer by then, or the OS counts 32K, finds bank 3's 0 at $9FFC and takes
// it for a right slot cartridge (v0.2.16 and v0.2.17 on the 800: TheCart's
// 8K-window images with bank 3 on didn't start until RESET). Resetting
// core 1 and the boot ROM's start sequence take longer than that.
// bigcart_forget stops it again. Core 1 gets what the SDK's
// multicore_launch_core1_raw sends: a vector table, a stack and the entry
static bool bc_parked;
void bigcart_park(void)
{
	const bigcart_type_t *t = bc_type;
	if (!t || !ras_mode || bc_parked)
		return;
	uint32_t vw = bc8_view_words(t, bc_b3);
	uint32_t *tab = (uint32_t *)(void *)&cart_ram[BC8_TAB_AT], *view = tab + bc_view(t, bc_start(t)) * vw;
	uint32_t **shared = (uint32_t **)BC8_SHARED_AT;
	bc8_bank_t *par = (bc8_bank_t *)(BC8_BANK_AT + (uint32_t)(bc8_bank_par - bc8_bank_start));
	uint32_t rvr = 0x00FFFFFFu;		// core 1's SysTick: it counts down from here after the fall

	multicore_reset_core1();
	uint32_t irq = save_and_disable_interrupts();
	*shared = (uint32_t *)(void *)&cart_ram[BC8_BUF_BYTES];
	memcpy((void *)BC8_BANK_AT, bc8_bank_start, (size_t)(bc8_bank_end - bc8_bank_start));
	*par = (bc8_bank_t){ .lut = (const uint32_t *)(void *)&cart_ram[BC8_LUT_AT], .shared = shared, .row_size = vw * 4, .sel = view[BC8_ROW_FLAGS] << 24,
		.mask = t->trig == BC_T_DATA ? 0x3fcu : 0x80000000u,
		// $D5xx: from the scan's sample point to BIGCART_RAS_END before the cycle's end
		.cc_hi = rvr + 1 - ras_sample_delay, .cc_lo = rvr + 1 - (measured_s_period - BIGCART_RAS_END),
		.end = rvr + 1 - measured_s_period, .buf = cart_ram, .live = (uint32_t *)(void *)&cart_ram[BC8_BUF_BYTES],
		.smp = ras_sample_delay, .bank = view, .adj = (int32_t)bc_hdr - 16, .amask = t->amask | (uint32_t)t->aval << 8,
		.cntn = t->trig == BC_T_COUNT ? t->map_mask + 1u : 0, .bb = t->trig == BC_T_S4 ? tab : NULL,
	};
	uint32_t vtor = scb_hw->vtor;
	while (1) {
		while (sio_hw->fifo_st & SIO_FIFO_ST_VLD_BITS) (void)sio_hw->fifo_rd;
		__asm volatile ("sev");
		if (!bc8_word(0)) continue;
		while (sio_hw->fifo_st & SIO_FIFO_ST_VLD_BITS) (void)sio_hw->fifo_rd;
		__asm volatile ("sev");
		if (bc8_word(0) && bc8_word(1) && bc8_word(vtor) && bc8_word(BC8_BANK_AT + 0x1000u) && bc8_word(BC8_BANK_AT | 1u))
			break;
	}
	restore_interrupts(irq);
	bc_parked = true;
}

// A 400/800, at ACTIVATE: nothing but the two loops may run or touch the
// flash from here to the cart's button: every interrupt source off besides
// PRIMASK, the timer's alarms and the watchdog too. Core 0
// first at every RAM bank; RD4/RD5 held by their pads' output override, so
// that the read loop can write a byte to GPIO_OUT alone (D0-D7's direction
// is core 1's: outputs while the cart is selected). Core 1 waits in its
// code already (bigcart_park)
static void bc8_run(const bigcart_type_t *t)
{
	uint32_t vw = bc8_view_words(t, bc_b3);
	const uint32_t *view = (const uint32_t *)(void *)&cart_ram[BC8_TAB_AT] + bc_view(t, bc_start(t)) * vw;
	bc8_bank_t *par = (bc8_bank_t *)(BC8_BANK_AT + (uint32_t)(bc8_bank_par - bc8_bank_start));

	*(io_rw_32 *)(PPB_BASE + M0PLUS_NVIC_ICER_OFFSET) = ~0u;
	timer_hw->inte = 0;
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC0_BITS;
	while (!bus_ctrl_hw->priority_ack) ;
	// RD4 and RD5 as bigcart_run has put them: 3 = driven high, 2 = low
	hw_write_masked(&iobank0_hw->io[26].ctrl, (2u | (view[BC8_ROW_FLAGS] & 1)) << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB, IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
	hw_write_masked(&iobank0_hw->io[27].ctrl, (2u | (view[BC8_ROW_FLAGS] >> 1)) << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB, IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
	bc8_enter(bc8_two(t, bc_b3), (uint32_t **)BC8_SHARED_AT, bc_hdr, &par->go);
}

// Is there an engine for this type in the build? (An XL/XE: the types over 128K; a 400/800: all)
bool bigcart_engine(const bigcart_type_t *t)
{
	return ras_mode || t->family != BIGCART_NONE;
}

// cart_ram is being used for something else (a directory, another file):
// the table bigcart_load made is gone, nothing is ready to start (and the
// menu has no line to show before a start)
// Core 1 waits for a start that may not come: back to the boot ROM's wait, for whoever starts it next
void bigcart_unpark(void)
{
	if (bc_parked) {
		multicore_reset_core1();
		bc_parked = false;
	}
}

void bigcart_forget(void)
{
	bigcart_unpark();
	bc_type = NULL;
	cart_d5xx[BC8_LINE_AT] = 0;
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
	if (ras_mode)
		bigcart_park();		// (if nothing has yet: after a command between OPEN_ITEM and this)
	else
		multicore_reset_core1();
	save_and_disable_interrupts();
	bigcart_stats = (bigcart_stats_t){ .magic = ras_mode ? 0 : BIGCART_STATS_MAGIC, .car_type = t->car_type };	// (the 400/800's loops count nothing)
	gpio_set_dir_in_masked(0x001FE000u);			// D0-D7
	if (ras_mode) {
		uint32_t f = bc8_flags(t, bc_b3, bc_view(t, bc_start(t)));
		gpio_put(26, f & 1);						// RD4 and RD5: what the cartridge shows at power-on
		gpio_put(27, f >> 1);
		bc8_run(t);
	}
	gpio_put(26, t->family != BIGCART_S5);			// RD4: the 16K carts' $8000-$9FFF
	gpio_put(27, 1);								// RD5
	bc_enter(t->family, (const uint32_t *)(void *)cart_ram, bigcart_base(t, BIGCART_CAR_HEADER, t->start_bank), t->bank_mask);
}
