/**
 * Flash read measurement (USB serial 'M', the long soak 'S'): big carts,
 * phase 0. No cart engine: numbers to decide whether a cartridge over 128K
 * can be served byte by byte from flash, and how. docs/400-800-PORT.md,
 * "Carts over 128K", says how to run it and how to read the report.
 *
 * What it measures, on the cart on USB (never on the Atari):
 *   1. whether direct SSI reads with 8-bit data frames work on this board:
 *      a 32-bit address and mode word written to DR0, one byte back (14
 *      flash clocks where a memory-mapped XIP read takes 20);
 *   2. the time of one read, least and most, over FM_N scattered addresses,
 *      each read checked against reference data, for uncached XIP 32-bit and
 *      8-bit and direct SSI 8-bit and 32-bit: at the USB clock, and at clk_sys
 *      200 to 280 MHz with the flash clock divider 4 and 2 and RX sample
 *      delays 0-4;
 *   3. the engine-shaped path, from a sampled GPIO value (the address) through
 *      a page table lookup and the flash read to the GPIO write (the data);
 *   4. a stress read: the same path, millions of reads per setting, with the
 *      eight data GPIOs in output mode and switching, first from the SIO
 *      (each byte read, and its complement for the next read: written just
 *      after a d8 read starts, during its address phase, and just before an
 *      x8 read, which stalls the core), then all eight together from the PWM
 *      at clk_sys/23 (8.7-12.2 MHz), the only pass that switches them while
 *      the flash's data comes in. Only if A0-A12, D0-D7 and pin S follow the
 *      Pico's pull-ups and pull-downs, that is, with nothing plugged into the
 *      cart's edge; if any bus pin moves (an Atari that is on) nothing runs
 *      at all, and if pin S moves before a stretch of the stress read (an
 *      Atari switched on since) the run stops there;
 *   5. a summary: which setups are clean and with what margin, and the
 *      operating point for phase 1 by the decision table in the docs.
 *
 * The code that reads flash at a trial setting runs from RAM with interrupts
 * off and goes back to the normal SSI setup before it returns; it then reads
 * a few reference words the normal way, and if those are wrong (the flash
 * chip left its continuous read mode: it took a garbled mode byte) it sets
 * the flash up again through the boot ROM and boot2, as the SDK does after a
 * flash write. If that doesn't help it reboots the Pico through the
 * watchdog; so does a hang (a core that doesn't run at 280 MHz). '?'
 * then says where the run stopped, and the next run leaves that clock and
 * those above it out (or, after a reboot in the direct SSI reads at the USB
 * clock, the direct SSI reads).
 *
 * The RAM code is in .ram_deferred, which crt0 doesn't copy (it would slow
 * the 400/800's power-on): the test copies it itself. cart_ram, free on USB,
 * holds the reference, the page table and the boot2 copy.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/clocks.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hardware/structs/ssi.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/psm.h"
#include "hardware/regs/addressmap.h"
#include "tusb.h"
#include "flash_test.h"
#include "flash_verdict.h"

#define FM_N			4096				// scattered addresses (reference words)
#define FM_FS_BASE		(1024 * 1024)		// HW_FLASH_STORAGE_BASE (flash_fs.c)
#define FM_FLASH_SIZE	(16 * 1024 * 1024)
#define FM_POLL_MAX		1000				// polls of the SSI's status before a direct read is given up
#define FM_SYNC_WORDS	16					// reference words read back after each trial setting
#define FM_STRESS_PASSES 4					// passes over the reference per stretch with interrupts off (~10ms)
#define FM_PWM_WRAP		22					// the PWM's period: 23 clk_sys cycles (92ns at 250MHz)
#define FM_PIN_S_GPIO	22					// pin S (ATARI_PHI2_PIN)
#define FM_PIN_S_US		50					// how long pin S is watched before a stretch of the stress read
#define FM_WATCHDOG_MS	8000

#define FM_ADDR_GPIO_MASK	0x00001FFFu		// as atari_cart.c
#define FM_DATA_GPIO_MASK	0x001FE000u
#define FM_BUS_GPIO_MASK	0x03FFFFFFu		// A0-A12, D0-D7, CCTL, pin S, R/W, S4, S5
#define FM_ATARI_GPIO_MASK	0x005FFFFFu		// A0-A12, D0-D7, pin S: an Atari, on or off, holds them all
#define FM_SYSTICK_MASK		0x00FFFFFFu

static const char *const fm_name[FM_METHODS] = { "x32", "x8", "d8", "d32" };

#define FM_MAGIC		0xB16C0000u			// watchdog scratch 0 while a run is on (atari_cart.c's is 0xA8D1Axxx)
#define FM_SKIP			0xB16D0000u			// scratch 2 after a run that a reboot ended: | the clock it was at, MHz
#define FM_SKIP_CLK		0x00007FFFu			// ... the clock (the next run leaves it and those above it out)
#define FM_SKIP_DIRECT	0x00008000u			// ... a reboot in the direct SSI reads at the USB clock: the next run leaves them out
#define FM_MAGIC_MASK	0xFFFF0000u
enum { FM_AT_START = 1, FM_AT_CLOCK, FM_AT_SWEEP, FM_AT_PATH, FM_AT_STRESS, FM_AT_END, FM_AT_DIRECT, FM_DIED_SYNC = 0x80 };

typedef struct { uint32_t addr, word; } fm_ref_t;	// a flash offset (a multiple of 4) and the word there

typedef struct {
	uint32_t c0, c1, div0, dly0;	// the normal setup: CTRLR0 (32-bit frames), CTRLR1 (data frames per read - 1), clock divider, RX sample delay
	const fm_ref_t *ref;
	const uint16_t *page;			// the engine's page table: a flash offset / 512 for each 512 bytes of the image
	uint32_t fbase;					// ... offsets from here (the file system's base in an engine; 0 here)
	uint32_t *boot2;				// boot2 in RAM
	void (*connect)(void), (*exit_xip)(void), (*flush)(void);	// boot ROM
} fm_env_t;

typedef struct {
	uint32_t errs, timeouts, min, max, resync, moved;
	uint32_t bad_addr, bad_got, bad_want;	// the first wrong read
} fm_res_t;

extern unsigned char cart_ram[128 * 1024];
extern uint8_t __ram_deferred_start__[], __ram_deferred_end__[], __ram_deferred_source__[];
extern char __flash_binary_end;

#define FM_RAM(name)	__attribute__((noinline, section(".ram_deferred." #name))) name

// ---------------------------------------------------------------------------
// RAM code: nothing here may call or read flash but through the read under
// test (tests/ram_only.sh checks the disassembly)

static void FM_RAM(fm_die)(uint32_t why)
{
	watchdog_hw->scratch[0] |= why;		// (fm_at put FM_MAGIC and the stage there)
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
	watchdog_hw->scratch[4] = 0;	// a normal boot, not the SDK's reboot to a PC
	psm_hw->wdsel = PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS);
	watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;
	while (1) ;
}

// The SSI must be idle and disabled for a change; nothing may read flash then
static void FM_RAM(fm_set)(uint32_t ctrlr0, uint32_t ctrlr1, uint32_t div, uint32_t dly)
{
	for (uint32_t n = 100000; n && (ssi_hw->sr & SSI_SR_BUSY_BITS); n--) ;
	ssi_hw->ssienr = 0;				// (empties the FIFOs too)
	ssi_hw->ctrlr0 = ctrlr0;
	ssi_hw->ctrlr1 = ctrlr1;
	ssi_hw->baudr = div;
	ssi_hw->rx_sample_dly = dly;
	ssi_hw->ssienr = 1;
}

// Back to the normal setup, and a look whether flash still reads: if not, set
// it up again as the SDK does after a flash write; if that fails three times
// there's no flash code to return to
static void FM_RAM(fm_leave)(const fm_env_t *e, fm_res_t *r)
{
	for (uint32_t try = 0; ; try++) {
		uint32_t bad = 0;
		fm_set(e->c0, e->c1, e->div0, e->dly0);
		for (uint32_t i = 0; i < FM_SYNC_WORDS; i++)
			if (*(const volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + e->ref[i].addr) != e->ref[i].word)
				bad++;
		if (!bad) return;
		if (try == 3) fm_die(FM_DIED_SYNC);
		r->resync++;
		e->connect();
		e->exit_xip();
		e->flush();
		((void (*)(void))((uintptr_t)e->boot2 + 1))();
	}
}

// A trial setting: direct reads take one data frame per address (CTRLR1 0),
// of 8 bits for d8; memory-mapped reads keep the normal frames
static inline __attribute__((always_inline)) void fm_trial(const fm_env_t *e, uint32_t method, uint32_t div, uint32_t dly)
{
	fm_set(method == FM_D8 ? (e->c0 & ~SSI_CTRLR0_DFS_32_BITS) | (7u << SSI_CTRLR0_DFS_32_LSB) : e->c0,
		method == FM_D8 || method == FM_D32 ? 0 : e->c1, div, dly);
}

// One read of each reference word (the byte lanes in turn for the 8-bit
// methods), timed with SysTick from before the read to after it
static inline __attribute__((always_inline)) void fm_lat_body(const fm_env_t *e, const uint32_t method, uint32_t div, uint32_t dly, fm_res_t *r)
{
	const fm_ref_t *ref = e->ref;
	uint32_t errs = 0, timeouts = 0, min = ~0u, max = 0, bad_addr = 0, bad_got = 0, bad_want = 0;
	uint32_t irq = save_and_disable_interrupts();
	fm_trial(e, method, div, dly);
	for (uint32_t i = 0; i < FM_N; i++) {
		uint32_t a = ref[i].addr, want = ref[i].word, v, t0, t1;
		if (method == FM_X8 || method == FM_D8) {
			a += i & 3;
			want = (want >> ((i & 3) * 8)) & 0xff;
		}
		if (method == FM_D32) want = __builtin_bswap32(want);	// the first byte arrives in the top bits
		t0 = systick_hw->cvr;
		if (method == FM_X32)
			v = *(const volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + a);
		else if (method == FM_X8)
			v = *(const volatile uint8_t *)(XIP_NOCACHE_NOALLOC_BASE + a);
		else {
			uint32_t k = FM_POLL_MAX;
			ssi_hw->dr0 = (a << 8) | 0xA0;	// 24 address bits and the continuous read mode bits
			while (!(ssi_hw->sr & SSI_SR_RFNE_BITS) && --k) ;
			v = ssi_hw->dr0;
			if (!k) { timeouts++; break; }
		}
		t1 = systick_hw->cvr;
		uint32_t d = (t0 - t1) & FM_SYSTICK_MASK;	// SysTick counts down
		if (d < min) min = d;
		if (d > max) max = d;
		if (v != want) {
			if (!errs) { bad_addr = a; bad_got = v; bad_want = want; }
			errs++;
		}
	}
	fm_leave(e, r);
	restore_interrupts(irq);
	if (!r->errs) { r->bad_addr = bad_addr; r->bad_got = bad_got; r->bad_want = bad_want; }
	r->errs += errs; r->timeouts += timeouts; r->min = min; r->max = max;
}

static void FM_RAM(fm_lat_x32)(const fm_env_t *e, uint32_t div, uint32_t dly, fm_res_t *r) { fm_lat_body(e, FM_X32, div, dly, r); }
static void FM_RAM(fm_lat_x8)(const fm_env_t *e, uint32_t div, uint32_t dly, fm_res_t *r) { fm_lat_body(e, FM_X8, div, dly, r); }
static void FM_RAM(fm_lat_d8)(const fm_env_t *e, uint32_t div, uint32_t dly, fm_res_t *r) { fm_lat_body(e, FM_D8, div, dly, r); }
static void FM_RAM(fm_lat_d32)(const fm_env_t *e, uint32_t div, uint32_t dly, fm_res_t *r) { fm_lat_body(e, FM_D32, div, dly, r); }

// The engine-shaped path, as an engine would have it per bus cycle: sample
// the GPIOs, take A0-A12 from them, add the bank's base, look the page up in
// the page table, read the byte, write it to the data GPIOs. In assembly, so
// that what is timed is these instructions and no others (the compiler put
// loads of its own between them). Timed with SysTick from just before the
// GPIO sample to just after the GPIO write; besides the two SysTick reads,
// one instruction is the measurement's (mov r12, r3).
//   r0 = the bank's base in the image, r1 = the page table,
//   r2 = what page entries count from (d8: a flash offset; x8: an address
//        in the uncached XIP window), r3 = out[2]: the time, the GPIOs.
// Returns the byte; fm_step_d8 returns ~0 if the SSI gave none in
// FM_POLL_MAX polls (7 cycles each: an engine that waits a fixed time
// instead has the byte up to 6 cycles sooner than the most seen here).
#define FM_STEP_HEAD \
	"	.syntax	unified\n" \
	"	push	{r4, r5, r6, r7, lr}\n" \
	"	mov	r4, r8\n" \
	"	push	{r3, r4}\n"				/* out, r8 */ \
	"	movs	r4, #0xd0\n" \
	"	lsls	r4, r4, #24\n"			/* SIO */ \
	"	movs	r5, #0x18\n" \
	"	lsls	r5, r5, #24\n"			/* XIP SSI */ \
	"	ldr	r6, 9f\n"					/* SysTick */ \
	"	movs	r7, #0xff\n" \
	"	lsls	r7, r7, #13\n" \
	"	mov	r8, r7\n"					/* the data pins */ \
	"	ldr	r7, [r6, #8]\n"				/* the time before */ \
	"	ldr	r3, [r4, #4]\n"				/* GPIO_IN: the address sample */ \
	"	mov	r12, r3\n" \
	"	lsls	r3, r3, #19\n" \
	"	lsrs	r3, r3, #19\n"			/* A0-A12 */ \
	"	adds	r0, r0, r3\n"			/* the offset in the image */ \
	"	lsrs	r3, r0, #9\n" \
	"	lsls	r3, r3, #1\n" \
	"	ldrh	r3, [r1, r3]\n"			/* its page: a flash offset / 512 */ \
	"	lsls	r3, r3, #9\n" \
	"	adds	r2, r2, r3\n" \
	"	lsls	r0, r0, #23\n" \
	"	lsrs	r0, r0, #23\n" \
	"	adds	r2, r2, r0\n"			/* the byte's place in flash */
#define FM_STEP_TAIL \
	"	lsls	r2, r3, #13\n" \
	"	ldr	r1, [r4, #0x10]\n"			/* GPIO_OUT */ \
	"	eors	r2, r1\n" \
	"	mov	r1, r8\n" \
	"	ands	r2, r1\n" \
	"	str	r2, [r4, #0x1c]\n"			/* GPIO_OUT_XOR: the data write (gpio_put_masked) */ \
	"	ldr	r1, [r6, #8]\n"				/* the time after */ \
	"	subs	r7, r7, r1\n" \
	"	pop	{r1, r2}\n" \
	"	mov	r8, r2\n" \
	"	str	r7, [r1, #0]\n" \
	"	mov	r2, r12\n" \
	"	str	r2, [r1, #4]\n"
#define FM_STEP_END \
	"	pop	{r4, r5, r6, r7, pc}\n" \
	"	.align	2\n" \
	"9:	.word	0xe000e010\n" \
	"	.syntax	divided\n"

static uint32_t __attribute__((naked, noinline, section(".ram_deferred.fm_step_d8"))) fm_step_d8(uint32_t base, const uint16_t *page, uint32_t from, uint32_t *out)
{
	__asm__(
	FM_STEP_HEAD
	"	lsls	r2, r2, #8\n"
	"	adds	r2, #0xa0\n"			/* 24 address bits and the continuous read mode bits */
	"	str	r2, [r5, #0x60]\n"			/* DR0: the read starts */
	"	movs	r0, #250\n"
	"	lsls	r0, r0, #2\n"			/* FM_POLL_MAX */
	"1:	ldr	r3, [r5, #0x28]\n"			/* SR */
	"	lsrs	r3, r3, #4\n"			/* RFNE */
	"	bcs	2f\n"
	"	subs	r0, #1\n"
	"	bne	1b\n"
	"2:	ldr	r3, [r5, #0x60]\n"			/* the byte */
	FM_STEP_TAIL
	"	cmp	r0, #0\n"
	"	bne	3f\n"
	"	mvns	r3, r0\n"				/* no answer */
	"3:	movs	r0, r3\n"
	FM_STEP_END
	);
}

static uint32_t __attribute__((naked, noinline, section(".ram_deferred.fm_step_x8"))) fm_step_x8(uint32_t base, const uint16_t *page, uint32_t from, uint32_t *out)
{
	__asm__(
	FM_STEP_HEAD
	"	ldrb	r3, [r2]\n"				/* the read: the core waits for it */
	FM_STEP_TAIL
	"	movs	r0, r3\n"
	FM_STEP_END
	);
}

_Static_assert(FM_POLL_MAX == 250 << 2, "fm_step_d8 has FM_POLL_MAX in its code");

// The path for each reference byte, the byte lanes in turn. The address pins
// read 0 on USB (pulled down), so the bank's base picks the byte: each
// "bank" here starts where one reference word lies. The data pins stay
// inputs: the write goes to the output latches only.
static inline __attribute__((always_inline)) void fm_time_body(const fm_env_t *e, const uint32_t method, uint32_t div, uint32_t dly, fm_res_t *r)
{
	const fm_ref_t *ref = e->ref;
	uint32_t errs = 0, timeouts = 0, moved = 0, min = ~0u, max = 0, bad_addr = 0, bad_got = 0, bad_want = 0;
	uint32_t irq = save_and_disable_interrupts();
	fm_trial(e, method, div, dly);
	for (uint32_t i = 0; i < FM_N; i++) {
		uint32_t lane = i & 3, out[2], v;
		uint32_t base = (i << 9) + (ref[i].addr & 511) + lane;	// the bank's base in the image
		uint32_t want = (ref[i].word >> (lane * 8)) & 0xff;
		if (method == FM_D8)
			v = fm_step_d8(base, e->page, e->fbase, out);
		else
			v = fm_step_x8(base, e->page, XIP_NOCACHE_NOALLOC_BASE + e->fbase, out);
		if (v == ~0u) { timeouts++; break; }
		uint32_t d = out[0] & FM_SYSTICK_MASK;	// SysTick counts down
		if (d < min) min = d;
		if (d > max) max = d;
		if (out[1] & FM_ADDR_GPIO_MASK)
			moved++;			// an address pin read high: another byte was read, not an error
		else if (v != want) {
			if (!errs) { bad_addr = ref[i].addr + lane; bad_got = v; bad_want = want; }
			errs++;
		}
	}
	gpio_clr_mask(FM_DATA_GPIO_MASK);
	fm_leave(e, r);
	restore_interrupts(irq);
	if (!r->errs) { r->bad_addr = bad_addr; r->bad_got = bad_got; r->bad_want = bad_want; }
	r->errs += errs; r->timeouts += timeouts; r->moved += moved; r->min = min; r->max = max;
}

static void FM_RAM(fm_path_d8)(const fm_env_t *e, uint32_t div, uint32_t dly, fm_res_t *r) { fm_time_body(e, FM_D8, div, dly, r); }
static void FM_RAM(fm_path_x8)(const fm_env_t *e, uint32_t div, uint32_t dly, fm_res_t *r) { fm_time_body(e, FM_X8, div, dly, r); }

// The stress read: the same path in C, not timed, FM_STRESS_PASSES times
// FM_N reads with the data pins driven: the byte read, and its complement
// while the next read runs (the SIO's writes do nothing while the PWM has
// the pins).
static inline __attribute__((always_inline)) void fm_stress_body(const fm_env_t *e, const uint32_t method,
	uint32_t div, uint32_t dly, uint32_t lane0, fm_res_t *r)
{
	const fm_ref_t *ref = e->ref;
	const uint16_t *page = e->page;
	uint32_t fbase = e->fbase;
	uint32_t errs = 0, timeouts = 0, moved = 0, bad_addr = 0, bad_got = 0, bad_want = 0, last = 0;
	uint32_t irq = save_and_disable_interrupts();
	fm_trial(e, method, div, dly);
	gpio_set_dir_out_masked(FM_DATA_GPIO_MASK);
	for (uint32_t p = 0; p < FM_STRESS_PASSES && !timeouts; p++) {
		uint32_t lane = (lane0 + p) & 3;
		for (uint32_t i = 0; i < FM_N; i++) {
			uint32_t base = (i << 9) + (ref[i].addr & 511) + lane;	// the bank's base in the image
			uint32_t want = (ref[i].word >> (lane * 8)) & 0xff, v;
			uint32_t pins = gpio_get_all();
			uint32_t off = base + (pins & FM_ADDR_GPIO_MASK);
			uint32_t a = fbase + ((uint32_t)page[off >> 9] << 9) + (off & 511);
			if (method == FM_D8) {
				uint32_t k = FM_POLL_MAX;
				ssi_hw->dr0 = (a << 8) | 0xA0;
				gpio_put_masked(FM_DATA_GPIO_MASK, ~last << 13);
				while (!(ssi_hw->sr & SSI_SR_RFNE_BITS) && --k) ;
				v = ssi_hw->dr0;
				if (!k) { timeouts++; break; }
			}
			else {
				gpio_put_masked(FM_DATA_GPIO_MASK, ~last << 13);
				v = *(const volatile uint8_t *)(XIP_NOCACHE_NOALLOC_BASE + a);
			}
			gpio_put_masked(FM_DATA_GPIO_MASK, v << 13);
			last = v;
			if (pins & FM_ADDR_GPIO_MASK)
				moved++;			// an address pin read high: another byte was read, not an error
			else if (v != want) {
				if (!errs) { bad_addr = a; bad_got = v; bad_want = want; }
				errs++;
			}
		}
	}
	gpio_set_dir_in_masked(FM_DATA_GPIO_MASK);
	gpio_clr_mask(FM_DATA_GPIO_MASK);
	fm_leave(e, r);
	restore_interrupts(irq);
	if (!r->errs) { r->bad_addr = bad_addr; r->bad_got = bad_got; r->bad_want = bad_want; }
	r->errs += errs; r->timeouts += timeouts; r->moved += moved;
}

static void FM_RAM(fm_stress_d8)(const fm_env_t *e, uint32_t div, uint32_t dly, uint32_t lane, fm_res_t *r) { fm_stress_body(e, FM_D8, div, dly, lane, r); }
static void FM_RAM(fm_stress_x8)(const fm_env_t *e, uint32_t div, uint32_t dly, uint32_t lane, fm_res_t *r) { fm_stress_body(e, FM_X8, div, dly, lane, r); }

// what two SysTick reads in a row cost: in every time above
static uint32_t FM_RAM(fm_timer_cost)(void)
{
	uint32_t t0 = systick_hw->cvr, t1 = systick_hw->cvr;
	return (t0 - t1) & FM_SYSTICK_MASK;
}

// ---------------------------------------------------------------------------
// the rest runs from flash, at the normal SSI setup

static fm_env_t fm_env;
static void (*fm_print)(const char *line);
static bool fm_stop;				// a key came, or pin S moves: end the run
static const char *fm_stop_why;		// ... which: "by a key", ...
static char fm_line[320];

static fm_table_t fm_tab;			// what was clean, for the summary (flash_verdict.h)

static void fm_out(void) { fm_print(fm_line); }

static void fm_at(uint32_t stage, uint32_t mhz, uint32_t div, uint32_t dly, uint32_t method)
{
	watchdog_hw->scratch[0] = FM_MAGIC | stage;
	watchdog_hw->scratch[1] = mhz << 16 | div << 12 | dly << 8 | method;
}

// between the stretches with interrupts off. A key ends the run; CR and LF
// don't (a terminal may send them after the M, on its own)
static void fm_service(void)
{
	tud_task();
	watchdog_update();
	while (tud_cdc_available()) {
		char c[16];
		uint32_t n = tud_cdc_read(c, sizeof c);
		if (!n) break;
		for (uint32_t i = 0; i < n; i++)
			if (c[i] != '\r' && c[i] != '\n' && !fm_stop) { fm_stop = true; fm_stop_why = "by a key"; }
	}
}

// Before each stretch of the stress read, which drives D0-D7: does pin S
// move (an Atari switched on since the bus was checked at the start)? Then
// the run stops, and D0-D7 are not driven again.
static bool fm_atari_came(void)
{
	uint32_t seen = 0;
	for (absolute_time_t end = make_timeout_time_us(FM_PIN_S_US); !time_reached(end) && seen != 3; )
		seen |= 1u << gpio_get(FM_PIN_S_GPIO);
	if (seen != 3) return false;
	fm_stop = true;
	fm_stop_why = "because pin S moves (an Atari switched on?): D0-D7 are inputs again";
	return true;
}

static uint32_t fm_ns(uint32_t cycles, uint32_t khz)
{
	return (uint32_t)(((uint64_t)cycles * 1000000u + khz / 2) / khz);
}

static uint32_t fm_rnd_state;
static uint32_t fm_rnd(void)
{
	uint32_t x = fm_rnd_state;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return fm_rnd_state = x;
}

static uint32_t fm_word(uint32_t addr)
{
	return *(const volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + addr);
}

// The reference: FM_N words at scattered addresses, even entries in the
// firmware's own image (always there, dense data), odd ones anywhere in the
// file system's area (the high address bits), each looked for up to 16 times
// for a word that isn't blank. Read at the setup the test was started in.
// Returns the blank words (all 00 or all FF: a bit error towards that value
// doesn't show there).
static uint32_t fm_build_ref(fm_ref_t *ref, uint16_t *page)
{
	uint32_t fw = ((uint32_t)(uintptr_t)&__flash_binary_end - XIP_BASE) & ~3u, blank = 0;
	fm_rnd_state = 0xA8C0FFEEu;
	for (uint32_t i = 0; i < FM_N; i++) {
		uint32_t addr = 0, w = 0;
		for (int tries = 0; tries < 16; tries++) {
			addr = (i & 1) ? FM_FS_BASE + fm_rnd() % (FM_FLASH_SIZE - FM_FS_BASE) : fm_rnd() % fw;
			addr &= ~3u;
			w = fm_word(addr);
			if (w != 0 && w != 0xFFFFFFFFu) break;
		}
		if (w == 0 || w == 0xFFFFFFFFu) blank++;
		ref[i].addr = addr;
		ref[i].word = w;
		page[i] = (uint16_t)(addr >> 9);
		if (!(i & 255)) fm_service();
	}
	// the words fm_leave reads back must tell flash from garbage
	for (uint32_t i = 0, j = FM_SYNC_WORDS; i < FM_SYNC_WORDS; i++)
		if (ref[i].word == 0 || ref[i].word == 0xFFFFFFFFu) {
			while (j < FM_N && (ref[j].word == 0 || ref[j].word == 0xFFFFFFFFu)) j++;
			if (j == FM_N) break;
			fm_ref_t t = ref[i]; ref[i] = ref[j]; ref[j] = t;
			page[i] = (uint16_t)(ref[i].addr >> 9); page[j] = (uint16_t)(ref[j].addr >> 9);
		}
	return blank;
}

static uint32_t fm_check_ref(const fm_ref_t *ref)
{
	uint32_t diff = 0;
	for (uint32_t i = 0; i < FM_N; i++) {
		if (fm_word(ref[i].addr) != ref[i].word) diff++;
		if (!(i & 255)) fm_service();
	}
	return diff;
}

// the bus pins for 3ms with the Pico's pull-ups (up) or pull-downs: the pins
// seen high and the pins seen low
static void fm_bus_watch(bool up, uint32_t *high, uint32_t *low)
{
	uint32_t h = 0, l = 0;
	for (uint p = 0; p < 26; p++) gpio_set_pulls(p, up, !up);
	sleep_ms(2);
	for (absolute_time_t end = make_timeout_time_ms(3); !time_reached(end); ) {
		uint32_t v = gpio_get_all();
		h |= v;
		l |= ~v;
	}
	*high = h & FM_BUS_GPIO_MASK;
	*low = l & FM_BUS_GPIO_MASK;
}

// Is anything on the cartridge's bus pins?
//   2: pins move (in *pins): an Atari that is switched on (pin S never
//      stops). Nothing may run.
//   1: some of A0-A12, D0-D7 and pin S don't follow the pulls (all that
//      don't, in *pins): something is plugged in, such as an Atari that is
//      off. The stress read must not drive D0-D7.
//   0: they all follow. *pins: other bus pins (CCTL, R/W, S4, S5) that
//      don't, for the report: parts on the Pico's board, not an Atari, which
//      would hold A0-A12 and D0-D7 too.
static int fm_bus_check(uint32_t *pins)
{
	uint32_t uh, ul, dh, dl;
	gpio_init_mask(FM_BUS_GPIO_MASK);		// SIO, inputs, output latches 0
	fm_bus_watch(true, &uh, &ul);
	fm_bus_watch(false, &dh, &dl);			// (the pull-downs last: as after reset)
	uint32_t moved = (uh & ul) | (dh & dl);
	if (moved) { *pins = moved; return 2; }
	*pins = ul | dh;						// low with a pull-up, high with a pull-down
	return (*pins & FM_ATARI_GPIO_MASK) ? 1 : 0;
}

// the eight data pins to the PWM, all switching together every FM_PWM_WRAP+1
// clk_sys cycles, or back to the SIO as inputs
static void fm_pwm(bool on)
{
	uint32_t slices = 0;
	for (uint p = 13; p <= 20; p++) slices |= 1u << pwm_gpio_to_slice_num(p);
	if (on) {
		for (uint s = 0; s < NUM_PWM_SLICES; s++)
			if (slices & (1u << s)) {
				pwm_set_clkdiv_int_frac(s, 1, 0);
				pwm_set_wrap(s, FM_PWM_WRAP);
				pwm_set_both_levels(s, (FM_PWM_WRAP + 1) / 2, (FM_PWM_WRAP + 1) / 2);
				pwm_set_counter(s, 0);
			}
		for (uint p = 13; p <= 20; p++) gpio_set_function(p, GPIO_FUNC_PWM);
		pwm_set_mask_enabled(slices);
	}
	else {
		pwm_set_mask_enabled(0);
		gpio_init_mask(FM_DATA_GPIO_MASK);
	}
}

static void fm_lat(uint32_t method, uint32_t div, uint32_t dly, fm_res_t *r)
{
	memset(r, 0, sizeof *r);
	switch (method) {
	case FM_X32: fm_lat_x32(&fm_env, div, dly, r); break;
	case FM_X8: fm_lat_x8(&fm_env, div, dly, r); break;
	case FM_D8: fm_lat_d8(&fm_env, div, dly, r); break;
	default: fm_lat_d32(&fm_env, div, dly, r); break;
	}
}

static bool fm_clean(const fm_res_t *r) { return !r->errs && !r->timeouts && !r->resync; }

// more text for fm_line at n; returns the new length (the line is cut if full)
static int fm_addf(int n, const char *fmt, ...)
{
	va_list ap;
	if (n < 0 || (size_t)n >= sizeof fm_line - 1) return n;
	va_start(ap, fmt);
	int k = vsnprintf(fm_line + n, sizeof fm_line - (size_t)n, fmt, ap);
	va_end(ap);
	if (k < 0) return n;
	return (size_t)(n + k) >= sizeof fm_line ? (int)sizeof fm_line - 1 : n + k;
}

static int fm_first_bad(int n, uint32_t method, const fm_res_t *r)
{
	int digits = method == FM_X32 || method == FM_D32 ? 8 : 2;
	return fm_addf(n, "; first at flash +0x%06lx: got %0*lx, want %0*lx", (unsigned long)r->bad_addr,
		digits, (unsigned long)r->bad_got, digits, (unsigned long)r->bad_want);
}

// one line of the sweep: the four methods at one clock, divider and delay.
// Returns a bit per clean method.
static uint32_t fm_sweep_line(uint32_t khz, uint32_t div, uint32_t dly, uint32_t works, const char *note)
{
	uint32_t ok = 0, resync = 0;
	int n = snprintf(fm_line, sizeof fm_line, "%3lu/%lu %3lu.%luMHz d%lu", (unsigned long)(khz / 1000), (unsigned long)div,
		(unsigned long)(khz / div / 1000), (unsigned long)(khz / div % 1000 / 100), (unsigned long)dly);
	for (uint32_t m = 0; m < FM_METHODS; m++) {
		fm_res_t r;
		if (!(works & (1u << m))) {
			n = fm_addf(n, " | %s -", fm_name[m]);
			continue;
		}
		fm_at(FM_AT_SWEEP, khz / 1000, div, dly, m);
		fm_lat(m, div, dly, &r);
		resync += r.resync;
		if (fm_clean(&r)) ok |= 1u << m;
		if (r.timeouts)
			n = fm_addf(n, " | %s NO ANSWER", fm_name[m]);
		else
			n = fm_addf(n, " | %s %lu err %lu-%luc %lu-%luns", fm_name[m], (unsigned long)r.errs,
				(unsigned long)r.min, (unsigned long)r.max, (unsigned long)fm_ns(r.min, khz), (unsigned long)fm_ns(r.max, khz));
		fm_service();
	}
	fm_addf(n, "%s%s\r\n", resync ? " | FLASH SET UP AGAIN" : "", note);
	fm_out();
	return ok;
}

static void fm_path_line(uint32_t ci, uint32_t khz, uint32_t div, uint32_t dly, uint32_t m)
{
	fm_res_t r;
	memset(&r, 0, sizeof r);
	fm_at(FM_AT_PATH, khz / 1000, div, dly, m);
	if (m == FM_D8) fm_path_d8(&fm_env, div, dly, &r); else fm_path_x8(&fm_env, div, dly, &r);
	uint32_t ns = fm_ns(r.max, khz);
	int n = snprintf(fm_line, sizeof fm_line, "path %3lu/%lu d%lu %-2s: ", (unsigned long)(khz / 1000), (unsigned long)div,
		(unsigned long)dly, fm_name[m]);
	if (r.timeouts)
		n = fm_addf(n, "NO ANSWER");
	else {
		n = fm_addf(n, "%lu err, %lu-%luc = %lu-%luns from the address sample to the data write",
			(unsigned long)r.errs, (unsigned long)r.min, (unsigned long)r.max, (unsigned long)fm_ns(r.min, khz), (unsigned long)ns);
		if (ns < FM_DEADLINE_NS - FM_PAD_NS)
			n = fm_addf(n, "; address sample by %luns", (unsigned long)(FM_DEADLINE_NS - FM_PAD_NS - ns));
		else
			n = fm_addf(n, "; over the cycle's %uns", FM_DEADLINE_NS - FM_PAD_NS);
	}
	if (r.moved) n = fm_addf(n, "; %lu reads with an address pin high, not checked", (unsigned long)r.moved);
	if (r.resync) n = fm_addf(n, "; FLASH SET UP AGAIN");
	fm_addf(n, "\r\n");
	fm_out();
	if (div == 2) {
		if (fm_clean(&r)) fm_tab.path_ok[ci][dly] |= 1u << m;
		fm_tab.path_max[ci][dly][m == FM_X8] = r.max > 0xffff ? 0xffff : (uint16_t)r.max;
	}
	fm_service();
}

static void fm_stress_line(uint32_t ci, uint32_t khz, uint32_t dly, uint32_t m, uint32_t reads)
{
	uint32_t chunks = (reads + FM_N * FM_STRESS_PASSES - 1) / (FM_N * FM_STRESS_PASSES);
	bool clean = true;
	int n = snprintf(fm_line, sizeof fm_line, "stress %3lu/2 d%lu %-2s:", (unsigned long)(khz / 1000), (unsigned long)dly, fm_name[m]);
	for (int pwm = 0; pwm < 2 && !fm_stop; pwm++) {
		fm_res_t r;
		uint32_t done = 0;
		memset(&r, 0, sizeof r);
		fm_at(FM_AT_STRESS, khz / 1000, 2, dly, m | (pwm ? 0x10 : 0));
		if (fm_atari_came()) break;
		if (pwm) fm_pwm(true);
		for (uint32_t c = 0; c < chunks && !fm_stop && !r.timeouts; c++) {
			if (c && fm_atari_came()) break;
			if (m == FM_D8) fm_stress_d8(&fm_env, 2, dly, c, &r); else fm_stress_x8(&fm_env, 2, dly, c, &r);
			done += FM_N * FM_STRESS_PASSES;
			fm_service();
		}
		if (pwm) fm_pwm(false);
		if (!fm_clean(&r) || fm_stop) clean = false;
		n = fm_addf(n, " %s %lu reads %lu err", pwm ? "pwm" : "sio", (unsigned long)done, (unsigned long)r.errs);
		if (r.timeouts) n = fm_addf(n, " NO ANSWER");
		if (r.moved) n = fm_addf(n, " (%lu more with an address pin high, not checked)", (unsigned long)r.moved);
		if (r.resync) n = fm_addf(n, " FLASH SET UP AGAIN");
		if (r.errs) n = fm_first_bad(n, FM_X8, &r);
		n = fm_addf(n, pwm ? "" : ";");
	}
	if (fm_stop) clean = false;
	fm_addf(n, "%s%s%s\r\n", fm_stop ? " (stopped " : "", fm_stop ? fm_stop_why : "", fm_stop ? ")" : "");
	fm_out();
	if (clean) fm_tab.stress_ok[ci][dly] |= 1u << m;
}

// the clean RX delays at clock ci for method m, as " d1-2" or " d0,2-4"
static int fm_add_delays(int n, const fm_table_t *t, uint32_t ci, uint32_t m)
{
	const char *sep = " d";
	for (int dly = 0; dly <= FM_MAX_DLY; dly++) {
		if (!fm_clean_at(t, ci, m, dly)) continue;
		int last = dly;
		while (last < FM_MAX_DLY && fm_clean_at(t, ci, m, last + 1)) last++;
		n = last > dly ? fm_addf(n, "%s%d-%d", sep, dly, last) : fm_addf(n, "%s%d", sep, dly);
		sep = ",";
		dly = last;
	}
	return n;
}

// The summary: per method, the clocks clean at divider 2 (the clean RX
// delays; the one fm_pick_delay chooses, the latest address sample point
// there and the clean clock steps above it at that delay); then the
// operating point for phase 1, by the decision table (flash_verdict.h,
// docs/400-800-PORT.md)
static void fm_summary(void)
{
	const fm_table_t *t = &fm_tab;
	for (uint32_t m = FM_X8; m <= FM_D8; m++) {
		int n = snprintf(fm_line, sizeof fm_line, "SUMMARY %s (%s), divider 2, clean%s:", fm_name[m],
			m == FM_D8 ? "direct SSI, 8-bit frames" : "uncached XIP, 8-bit", t->stress ? "" : " (NO STRESS READ)");
		bool any = false;
		for (uint32_t ci = 0; ci < FM_CLKS; ci++) {
			int dly = fm_pick_delay(t, ci, m);
			if (dly < 0) continue;
			n = fm_addf(n, "%s %u MHz", any ? " |" : "", fm_clk[ci]);
			n = fm_add_delays(n, t, ci, m);
			n = fm_addf(n, ": d%d by %luns +%lu", dly, (unsigned long)fm_sample_ns(t, ci, m, dly),
				(unsigned long)fm_steps_above(t, ci, m, dly));
			any = true;
		}
		fm_addf(n, "%s\r\n", any ? "" : " none");
		fm_out();
	}
	fm_verdict_t v = fm_decide(t);
	if (v.method < 0)
		snprintf(fm_line, sizeof fm_line, "SUMMARY phase 1: STOP: no clock of 200-250 MHz is clean at divider 2 with the next two clean at the same RX delay"
			" and an address sample point of %uns or later%s\r\n", FM_SAMPLE_MIN_NS, t->stress ? "" : " (WITHOUT THE STRESS READ)");
	else {
		uint32_t fmhz = fm_clk[v.ci] / 2;
		int n = snprintf(fm_line, sizeof fm_line, "SUMMARY phase 1: engine %c (%s) at clk_sys %u MHz, divider 2 (flash %lu MHz, %s the chip's %u MHz),"
			" RX delay %d: address sample by %luns; clean %lu clock steps above",
			v.method == FM_D8 ? 'A' : 'B', v.method == FM_D8 ? "direct SSI, 8-bit frames" : "uncached XIP", fm_clk[v.ci], (unsigned long)fmhz,
			fmhz <= FM_RATED_MHZ ? "within" : "OVER", FM_RATED_MHZ, v.dly, (unsigned long)v.sample_ns, (unsigned long)v.steps);
		if (v.rank == 3) n = fm_addf(n, " (MARGINAL: under %uns, the 800's address-settle measurement decides)", FM_SAMPLE_GOOD_NS);
		fm_addf(n, "%s\r\n", t->stress ? "" : " (WITHOUT THE STRESS READ: not a result)");
	}
	fm_out();
}

// A run that a reboot ended (the watchdog: a hang, or fm_die) at one of the
// trial clocks: the next run leaves that clock and those above it out
// (FM_SKIP in scratch 2, until a run gets to its end), so that it can get to
// its summary. At the USB clock, in the direct SSI reads ((1), or the "as
// started" line's d8 or d32), it leaves the direct SSI reads out. Returns
// what the next run leaves out (scratch 2), or 0.
static uint32_t fm_note_reboot(void)
{
	uint32_t at = watchdog_hw->scratch[0], what = watchdog_hw->scratch[1], mhz = what >> 16, st = at & 0x7f;
	if ((at & FM_MAGIC_MASK) != FM_MAGIC) return 0;
	watchdog_hw->scratch[0] = 0;
	uint32_t sk = (watchdog_hw->scratch[2] & FM_MAGIC_MASK) == FM_SKIP ? watchdog_hw->scratch[2] : FM_SKIP;
	for (uint32_t ci = 0; ci < FM_CLKS; ci++)
		if (fm_clk[ci] == mhz) {
			if (!(sk & FM_SKIP_CLK) || (sk & FM_SKIP_CLK) > mhz) sk = (sk & ~FM_SKIP_CLK) | mhz;
			return watchdog_hw->scratch[2] = sk;
		}
	if (st == FM_AT_DIRECT || (st == FM_AT_SWEEP && ((what & 3) == FM_D8 || (what & 3) == FM_D32)))
		return watchdog_hw->scratch[2] = sk | FM_SKIP_DIRECT;
	return 0;
}

// '?': where the last run stopped, if a reboot ended it. Once.
bool flash_measure_last(char *s, size_t n)
{
	uint32_t at = watchdog_hw->scratch[0], what = watchdog_hw->scratch[1];
	if ((at & FM_MAGIC_MASK) != FM_MAGIC) return false;
	static const char *const stage[] = { "?", "the start", "a clock change", "the sweep", "the path", "the stress read", "the end",
		"the direct SSI reads (1)" };
	uint32_t skip = fm_note_reboot(), st = at & 0x7f;
	bool reads = (st >= FM_AT_SWEEP && st <= FM_AT_STRESS) || st == FM_AT_DIRECT;
	int k = snprintf(s, n, "the last flash measurement ('M') was ended by a reboot: %s, in %s at clk_sys %lu MHz, divider %lu, RX delay %lu%s%s%s",
		(at & FM_DIED_SYNC) ? "flash no longer read at the normal setup" : "the Pico hung (watchdog)",
		stage[st < sizeof stage / sizeof stage[0] ? st : 0],
		(unsigned long)(what >> 16), (unsigned long)(what >> 12 & 15), (unsigned long)(what >> 8 & 15),
		reads ? ", " : "", reads ? fm_name[what & 3] : "", reads && (what & 0x10) ? " (pwm)" : "");
	if (k > 0 && (size_t)k < n && (skip & FM_SKIP_CLK))
		k += snprintf(s + k, n - (size_t)k, "; the next M leaves out %lu MHz and up", (unsigned long)(skip & FM_SKIP_CLK));
	if (k > 0 && (size_t)k < n && (skip & FM_SKIP_DIRECT))
		k += snprintf(s + k, n - (size_t)k, "; the next M leaves out the direct SSI reads");
	if (k > 0 && (size_t)k < n)
		snprintf(s + k, n - (size_t)k, "\r\n");
	return true;
}

void flash_measure(void (*print)(const char *line), uint32_t stress_reads)
{
	uint64_t t_start = time_us_64();
	uint32_t khz0 = clock_get_hz(clk_sys) / 1000, pins = 0, works = 0, blank, diff;
	uint32_t c0 = ssi_hw->ctrlr0, c1 = ssi_hw->ctrlr1, spi0 = ssi_hw->spi_ctrlr0, div0 = ssi_hw->baudr, dly0 = ssi_hw->rx_sample_dly;
	uintptr_t work = ((uintptr_t)cart_ram + 3) & ~(uintptr_t)3;
	fm_ref_t *ref = (fm_ref_t *)work;
	uint16_t *page = (uint16_t *)(work + FM_N * sizeof(fm_ref_t));
	uint32_t *boot2 = (uint32_t *)(work + FM_N * sizeof(fm_ref_t) + FM_N * sizeof(uint16_t));
	fm_res_t r;

	fm_print = print;
	fm_stop = false;
	fm_stop_why = "";
	memset(&fm_tab, 0, sizeof fm_tab);
	fm_note_reboot();
	uint32_t sk = (watchdog_hw->scratch[2] & FM_MAGIC_MASK) == FM_SKIP ? watchdog_hw->scratch[2] : 0;
	uint32_t skip = sk & FM_SKIP_CLK;

	snprintf(fm_line, sizeof fm_line, "A8PicoCart big carts, phase 0: flash read measurement, %lu stress reads each way per setting."
		" clk_sys %lu MHz; SSI CTRLR0 %08lx, CTRLR1 %lu, SPI_CTRLR0 %08lx, clock divider %lu, RX sample delay %lu\r\n",
		(unsigned long)stress_reads, (unsigned long)(khz0 / 1000), (unsigned long)c0, (unsigned long)c1, (unsigned long)spi0,
		(unsigned long)div0, (unsigned long)dly0);
	fm_out();

	// never with an Atari on the bus: nothing (not even the flash's id) before this
	int bus = fm_bus_check(&pins);
	if (bus == 2) {
		snprintf(fm_line, sizeof fm_line, "bus: pins %07lx move: an Atari that is switched on? NOT RUN: switch it off, take the cart out"
			" and run this with the cart on USB alone.\r\n", (unsigned long)pins);
		fm_out();
		return;
	}
	if (bus)
		snprintf(fm_line, sizeof fm_line, "bus: pins %07lx don't follow the Pico's pull-ups and pull-downs: something is plugged in (an Atari that is off?)."
			" The stress read (4) is LEFT OUT: run this with the cart on USB alone.\r\n", (unsigned long)pins);
	else if (pins)
		snprintf(fm_line, sizeof fm_line, "bus: A0-A12, D0-D7 and pin S follow the Pico's pulls (nothing plugged in): the stress read drives D0-D7."
			" Pins %07lx don't (CCTL, R/W, S4, S5: parts on the Pico's board?)\r\n", (unsigned long)pins);
	else
		snprintf(fm_line, sizeof fm_line, "bus: nothing plugged in (all 26 pins follow the Pico's pulls): the stress read drives D0-D7\r\n");
	fm_out();

	// the RAM code (crt0 doesn't copy .ram_deferred), boot2 and the boot ROM's
	// routines, for setting the flash up again
	memcpy(__ram_deferred_start__, __ram_deferred_source__, __ram_deferred_end__ - __ram_deferred_start__);
	memcpy(boot2, (const void *)XIP_BASE, 256);
	fm_env.c0 = c0; fm_env.c1 = c1; fm_env.div0 = div0; fm_env.dly0 = dly0;
	fm_env.ref = ref; fm_env.page = page; fm_env.fbase = 0; fm_env.boot2 = boot2;
	fm_env.connect = (void (*)(void))rom_func_lookup(ROM_FUNC_CONNECT_INTERNAL_FLASH);
	fm_env.exit_xip = (void (*)(void))rom_func_lookup(ROM_FUNC_FLASH_EXIT_XIP);
	fm_env.flush = (void (*)(void))rom_func_lookup(ROM_FUNC_FLASH_FLUSH_CACHE);

	fm_at(FM_AT_START, khz0 / 1000, div0, dly0, 0);
	watchdog_enable(FM_WATCHDOG_MS, true);
	systick_hw->csr = 0;
	systick_hw->rvr = FM_SYSTICK_MASK;
	systick_hw->cvr = 0;
	systick_hw->csr = 0x5;	// ENABLE | CLKSOURCE=processor

	blank = fm_build_ref(ref, page);
	diff = fm_check_ref(ref);
	snprintf(fm_line, sizeof fm_line, "reference: flash JEDEC id %06lx; %u words at scattered addresses (half in the firmware's image, half in the file system's area),"
		" %lu of them blank (00 or FF); a second read differs in %lu%s\r\n",
		(unsigned long)flash_jedec_id(), FM_N, (unsigned long)blank, (unsigned long)diff,
		diff ? " (UNRELIABLE REFERENCE: results below mean nothing)" : "");
	fm_out();
	snprintf(fm_line, sizeof fm_line, "times are clk_sys cycles (c) and ns, least-most over %u reads, each with %lu cycles of the timer's own;"
		" x32/x8: uncached XIP, 32-bit and 8-bit; d8/d32: direct SSI, 8-bit and 32-bit frames; lines are clk_sys/divider, flash clock, RX delay\r\n",
		FM_N, (unsigned long)fm_timer_cost());
	fm_out();

	// (1) direct SSI reads, at the setup the test started in (the slowest)
	works = 1u << FM_X32 | 1u << FM_X8;
	if (sk & FM_SKIP_DIRECT) {
		snprintf(fm_line, sizeof fm_line, "(1) direct SSI reads: LEFT OUT, the last run ended in a reboot in them"
			" (a run to its end tries them again)\r\n");
		fm_out();
	}
	for (uint32_t m = FM_D8; m <= FM_D32 && !(sk & FM_SKIP_DIRECT); m++) {
		fm_at(FM_AT_DIRECT, khz0 / 1000, div0, dly0, m);
		fm_lat(m, div0, dly0, &r);
		int n = snprintf(fm_line, sizeof fm_line, "(1) direct SSI read, %s frames, at %lu MHz/%lu, RX delay %lu: ", m == FM_D8 ? "8-bit" : "32-bit",
			(unsigned long)(khz0 / 1000), (unsigned long)div0, (unsigned long)dly0);
		if (r.timeouts)
			n = fm_addf(n, "NO ANSWER from the SSI: DOESN'T WORK");
		else if (r.errs) {
			n = fm_addf(n, "%lu of %u wrong: DOESN'T WORK", (unsigned long)r.errs, FM_N);
			n = fm_first_bad(n, m, &r);
		}
		else {
			n = fm_addf(n, "%u of %u right: WORKS", FM_N, FM_N);
			works |= 1u << m;
		}
		fm_addf(n, "%s\r\n", r.resync ? " (FLASH SET UP AGAIN after it)" : "");
		fm_out();
		fm_service();
	}

	// (2) the sweep, (3) the path and (4) the stress read, clock by clock
	snprintf(fm_line, sizeof fm_line, "(2) read times and errors; (3) path; (4) stress, %lu reads or more each way per setting%s\r\n",
		(unsigned long)stress_reads, bus ? " (LEFT OUT)" : "");
	fm_out();
	fm_sweep_line(khz0, div0, dly0, works, "  <- as started (USB)");
	for (uint32_t ci = 0; ci < FM_CLKS && !fm_stop; ci++) {
		uint32_t khz = fm_clk[ci] * 1000u;
		if (skip && fm_clk[ci] >= skip) {
			snprintf(fm_line, sizeof fm_line, "clk_sys %u MHz: LEFT OUT, the last run ended in a reboot at %lu MHz (a run to its end tries every clock again)\r\n",
				fm_clk[ci], (unsigned long)skip);
			fm_out();
			continue;
		}
		fm_at(FM_AT_CLOCK, fm_clk[ci], div0, dly0, 0);
		if (!set_sys_clock_khz(khz, false)) {
			snprintf(fm_line, sizeof fm_line, "clk_sys %u MHz: the PLL can't make it, left out\r\n", fm_clk[ci]);
			fm_out();
			continue;
		}
		fm_service();
		for (uint32_t d = 0; d < 2 && !fm_stop; d++)
			for (uint32_t dly = 0; dly <= FM_MAX_DLY && !fm_stop; dly++)
				fm_tab.scan_ok[ci][d][dly] = (uint8_t)fm_sweep_line(khz, d ? 2 : 4, dly, works,
					(!d && dly == dly0 && fm_clk[ci] == 250) ? "  <- the cart's setup on the Atari" : "");
		for (uint32_t m = FM_D8; m >= FM_X8 && !fm_stop; m--) {
			if (dly0 <= FM_MAX_DLY && (fm_tab.scan_ok[ci][0][dly0] & (1u << m))) fm_path_line(ci, khz, 4, dly0, m);
			for (uint32_t dly = 0; dly <= FM_MAX_DLY && !fm_stop; dly++)
				if (fm_tab.scan_ok[ci][1][dly] & (1u << m)) fm_path_line(ci, khz, 2, dly, m);
		}
		if (!bus && stress_reads)
			for (uint32_t m = FM_D8; m >= FM_X8 && !fm_stop; m--)
				for (uint32_t dly = 0; dly <= FM_MAX_DLY && !fm_stop; dly++)
					if (fm_tab.scan_ok[ci][1][dly] & fm_tab.path_ok[ci][dly] & (1u << m)) fm_stress_line(ci, khz, dly, m, stress_reads);
	}

	// back to where it started
	fm_at(FM_AT_END, khz0 / 1000, div0, dly0, 0);
	set_sys_clock_khz(khz0, true);
	gpio_init_mask(FM_BUS_GPIO_MASK);
	systick_hw->csr = 0;
	diff = fm_check_ref(ref);
	bool same = ssi_hw->ctrlr0 == c0 && ssi_hw->ctrlr1 == c1 && ssi_hw->spi_ctrlr0 == spi0 && ssi_hw->baudr == div0 && ssi_hw->rx_sample_dly == dly0;
	snprintf(fm_line, sizeof fm_line, "restored: clk_sys %lu MHz, SSI CTRLR0 %08lx, CTRLR1 %lu, SPI_CTRLR0 %08lx, clock divider %lu, RX sample delay %lu (%s);"
		" the reference reads %s\r\n",
		(unsigned long)(clock_get_hz(clk_sys) / 1000000), (unsigned long)ssi_hw->ctrlr0, (unsigned long)ssi_hw->ctrlr1, (unsigned long)ssi_hw->spi_ctrlr0,
		(unsigned long)ssi_hw->baudr, (unsigned long)ssi_hw->rx_sample_dly, same ? "as before" : "NOT AS BEFORE",
		diff ? "DIFFERENTLY NOW (was the drive written during the run? run it again)" : "as at the start");
	fm_out();
	if (fm_stop) {
		snprintf(fm_line, sizeof fm_line, "SUMMARY: none, the run was stopped %s\r\n", fm_stop_why);
		fm_out();
	}
	else {
		fm_tab.stress = !bus && stress_reads;
		fm_summary();
	}
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);	// (SDK 1.5.1 has no watchdog_disable)
	watchdog_hw->scratch[0] = 0;
	if (!fm_stop)
		watchdog_hw->scratch[2] = 0;	// a run to its end: the next run tries everything (a stopped one keeps what it left out)
	while (tud_cdc_available()) {	// what came after the key that stopped it
		char c[16];
		if (!tud_cdc_read(c, sizeof c)) break;
	}
	snprintf(fm_line, sizeof fm_line, "flash measurement done in %lu s\r\n", (unsigned long)((time_us_64() - t_start) / 1000000));
	fm_out();
}
