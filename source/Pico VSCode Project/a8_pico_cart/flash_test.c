/**
 * Flash read test (USB serial 'F'), for the 400/800 hangs.
 *
 * On the Atari the cart runs clk_sys at 250MHz (a cartridge and every read check: 214.3, the
 * flash at 107.1: bigcart.c's bc_clk; the test's second half), and the flash clock is
 * clk_sys/4 = 62.5MHz: the clock the SDK runs at 125MHz with
 * PICO_FLASH_SPI_CLKDIV 2, which is when its boot2 says the 1-cycle RX sample
 * delay matters. Before 2026-11-28 this fork's boot2 left that delay out.
 * The menu's first command (FatFs from flash) and ATR sector reads both read
 * flash at that clock, so a marginal sample point there would explain hangs
 * and corrupted loads.
 *
 * The test reads FT_SIZE bytes of the flash file system area through the
 * uncached XIP alias, so every 32-bit read is its own flash transaction, and
 * hashes each 4KB block:
 *   - twice at the USB-mode 125MHz (flash 31.25MHz) with boot2's delay: the
 *     reference, which must agree with itself;
 *   - FT_PASSES times for each RX sample delay 0-3, in two halves: at the
 *     menu's clock and divider (250MHz / 4), and at the cartridges' own, the
 *     PLL and the SSI as bigcart.c's bc8_preflight has them for a cartridge's
 *     check: the VCO / BIGCART_CLK_DIV1 = 214.3MHz (bc_clk), the flash at
 *     / BIGCART_FLASH_DIV = 107.1 (the Boya is rated 108: at 125 both carts
 *     lose reads under a hard load); BIGCART_RX_DELAY is their delay. The
 *     core's voltage is left as it is: on USB the reset's 1.10V (1.15 after
 *     T), in an Atari 1.15.
 * It reports the blocks that differ from the reference. The test code runs
 * from RAM with interrupts off while it reads, so a bad sample point can't
 * corrupt instruction fetches; between chunks it goes back to the normal
 * setup (bigcart.c's bc_leave: if the flash no longer reads there, it is set
 * up again through the boot ROM, and the line says so) and lets USB run.
 *
 * The flash byte test (USB serial 'T') is below it.
 */

#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/structs/ssi.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/regs/addressmap.h"
#include "tusb.h"
#include <string.h>
#include "atari_cart.h"
#include "bigcart.h"
#include "flash_test.h"

#define FT_BASE			(1024 * 1024)		// HW_FLASH_STORAGE_BASE (flash_fs.c)
#define FT_SIZE			(4 * 1024 * 1024)
#define FT_BLOCK		4096
#define FT_BLOCKS		(FT_SIZE / FT_BLOCK)
#define FT_CHUNK		64					// blocks per stretch with interrupts off (~25ms)
#define FT_PASSES		3
#define FT_MAX_DLY		3

// the reference hashes (4K) and bc_leave's work area: at cart_ram's start,
// which nothing else uses on USB (arena.h's USB row: these, and fb_want at
// 16K-32K), to keep the firmware's RAM for the cart engines
extern unsigned char cart_ram[];	// atari_cart.c (arena.h's ARENA_SIZE: 32K at least, asserted there)
#define ref		((uint32_t *)(((uintptr_t)cart_ram + 3) & ~(uintptr_t)3))
#define env		((bc_env_t *)(void *)(ref + FT_BLOCKS))
// RAM code: hash_blocks, ft_dr, ft_bytes are USB's set (memmap_custom.ld, loaded before tud_init: main.c), bc_ssi
// and bc_leave resident

uint32_t flash_rx_sample_dly(void)
{
	return ssi_hw->rx_sample_dly;
}

uint32_t flash_jedec_id(void)
{
	uint8_t tx[4] = { 0x9f, 0, 0, 0 }, rx[4] = { 0 };
	uint32_t irq = save_and_disable_interrupts();	// no flash access meanwhile
	flash_do_cmd(tx, rx, sizeof tx);
	restore_interrupts(irq);
	return (uint32_t)rx[1] << 16 | (uint32_t)rx[2] << 8 | rx[3];
}

// FNV-1a over the 32-bit words of n blocks from block first, read uncached
// with the flash clock at clk_sys / div and RX sample delay dly; then the
// normal setup again. (__no_inline: __not_in_flash_func alone let the
// compiler inline this into one_pass(), in flash, which then hung fetching
// code with the SSI off)
static void __no_inline_not_in_flash_func(hash_blocks)(uint32_t first, uint32_t n, uint32_t div, uint32_t dly, uint32_t *out)
{
	const volatile uint32_t *p = (const volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + FT_BASE + first * FT_BLOCK);
	uint32_t irq = save_and_disable_interrupts();
	bc_ssi(div, dly);
	for (uint32_t b = 0; b < n; b++) {
		uint32_t h = 2166136261u;
		for (uint32_t i = 0; i < FT_BLOCK / 4; i++)
			h = (h ^ *p++) * 16777619u;
		out[b] = h;
	}
	bc_leave(env);
	restore_interrupts(irq);
}

// One pass over the area; returns the blocks that differ from ref (or, with
// fill, stores the hashes in ref and returns how many changed)
static uint32_t one_pass(uint32_t div, uint32_t dly, bool fill, int32_t *first_bad)
{
	uint32_t bad = 0, h[FT_CHUNK];
	for (uint32_t b = 0; b < FT_BLOCKS; b += FT_CHUNK) {
		hash_blocks(b, FT_CHUNK, div, dly, h);
		for (uint32_t k = 0; k < FT_CHUNK; k++) {
			if (h[k] != ref[b + k]) {
				if (!bad && first_bad) *first_bad = b + k;
				bad++;
			}
			if (fill) ref[b + k] = h[k];
		}
		tud_task();
	}
	return bad;
}

void flash_read_test(void (*print)(const char *line))
{
	char line[200];
	uint32_t khz = clock_get_hz(clk_sys) / 1000, div0 = ssi_hw->baudr, dly0 = flash_rx_sample_dly();
	bc_env_init(env);
	snprintf(line, sizeof line, "flash read test: %uMB of the file system area (from %uMB), %uKB blocks, uncached;"
		" flash JEDEC id %06lx, SSI clock divider %lu, RX sample delay %lu\r\n",
		FT_SIZE >> 20, FT_BASE >> 20, FT_BLOCK >> 10, (unsigned long)flash_jedec_id(),
		(unsigned long)ssi_hw->baudr, (unsigned long)dly0);
	print(line);

	// reference: the USB-mode clock and boot2's delay, twice
	one_pass(div0, dly0, true, NULL);
	uint32_t diff = one_pass(div0, dly0, true, NULL);
	snprintf(line, sizeof line, "reference at %lu MHz (flash %lu.%02lu MHz), delay %lu: second pass differs in %lu of %u blocks%s\r\n",
		(unsigned long)(khz / 1000), (unsigned long)(khz / ssi_hw->baudr / 1000), (unsigned long)(khz / ssi_hw->baudr % 1000 / 10),
		(unsigned long)dly0, (unsigned long)diff, FT_BLOCKS, diff ? " (UNRELIABLE REFERENCE)" : "");
	print(line);

	// the menu's clock and divider, then the cartridges' own: the PLL's post divider BIGCART_CLK_DIV1, which bigcart.c's bc_clk writes for a
	// cartridge's check and run (there in RAM code, the PLL kept locked; here by the SDK, as atari_cart_clock sets the menu's: flash reads at
	// its normal setup meanwhile, and clock_get_hz follows). If the cart stops answering in those lines the flash didn't come back: unplug it
	for (uint32_t div = div0; div >= BIGCART_FLASH_DIV; div -= 2) {
		set_sys_clock_pll(CART_CLK_VCO_MHZ * MHZ, div == div0 ? CART_CLK_DIV1 : BIGCART_CLK_DIV1, CART_CLK_DIV2);
		uint32_t fast = clock_get_hz(clk_sys) / 1000;
	for (uint32_t dly = 0; dly <= FT_MAX_DLY; dly++) {
		uint32_t total = 0, worst = 0, again = env->resync;
		int32_t first = -1;
		for (int pass = 0; pass < FT_PASSES; pass++) {
			int32_t f = -1;
			uint32_t bad = one_pass(div, dly, false, &f);
			total += bad;
			if (bad > worst) worst = bad;
			if (first < 0) first = f;
		}
		int n = snprintf(line, sizeof line, "%lu.%lu MHz / %lu (flash %lu.%02lu MHz), delay %lu%s: ",
			(unsigned long)((fast + 50) / 1000), (unsigned long)((fast + 50) % 1000 / 100), (unsigned long)div,	// (214,285 kHz: 214.3)
			(unsigned long)(fast / div / 1000), (unsigned long)(fast / div % 1000 / 10), (unsigned long)dly,
			div == div0 ? (dly == dly0 ? " (the menu's)" : "") : dly == BIGCART_RX_DELAY ? " (the cartridges')" : "");
		if (first >= 0)
			n += snprintf(line + n, sizeof line - n, "%lu bad blocks in %d passes (worst pass %lu of %u), first at flash +0x%lx",
				(unsigned long)total, FT_PASSES, (unsigned long)worst, FT_BLOCKS, (unsigned long)(FT_BASE + first * FT_BLOCK));
		else
			n += snprintf(line + n, sizeof line - n, "no bad blocks in %d passes", FT_PASSES);
		if (env->resync != again)
			n += snprintf(line + n, sizeof line - n, "; FLASH SET UP AGAIN %lu times", (unsigned long)(env->resync - again));
		snprintf(line + n, sizeof line - n, "\r\n");
		print(line);
	}}
	set_sys_clock_khz(khz, true);
	print("flash read test done\r\n");
}

// ---------------------------------------------------------------------------
// The flash byte test (USB serial 'T'): can one byte come from flash faster
// than a big cart's read does today? At the menu's clock (250 MHz) and the
// cartridges' divider (BIGCART_FLASH_DIV: the flash at 125 MHz, which no
// cartridge has; theirs is F's second half), RX sample delays 1 and 2, each read checked
// against a reference and timed with SysTick (cycles of clk_sys, from before
// the read to after it, SysTick's own read in it):
//   a  today's read: ldrb through the uncached XIP window, the SSI's frames
//      32 bits (20 flash clocks: address 6, mode 2, dummy 4, data 8);
//   b  the same ldrb with the SSI's frames 8 bits (CTRLR0's DFS_32 = 7):
//      does the XIP then clock 2 data clocks, and which byte comes back;
//   c  a direct read with 8-bit frames (14 flash clocks): the address and
//      mode word to DR0, the byte from DR0: with SR polled for it, and with
//      a fixed wait of nops between the two (ft_dr), 0 to 63: the shortest
//      wait from which every byte is right, and the time with it;
//   d  ldrb through the CACHED XIP window (v0.2.28), the cache flushed
//      before each round: misses (a line of 8 bytes from flash);
//   e  the same, each place read just before the timed read: hits. (The
//      engine reads through the uncached window; ANTIC reads the same
//      display list, rows and glyphs every frame, which would hit.)
//   (d and e come before b, which can hang.) 2026-12-03 on the user's
//   board (docs/measurements/2026-12-03-flash-T-250.txt): a 52-55 cycles,
//   b 41-43 but most bytes wrong, c 43-44 with every byte right.
// FB_N places in the file system's first 4 MB, their words read at the USB
// setup first; one round is FB_N reads with interrupts off (~2 ms), then the
// normal setup again and USB; FB_ROUNDS rounds a line. RAM code (USB's set,
// by its .ram_deferred.<name>), no flash read but the ones under test.
#define FT_RAM(name)	__attribute__((noinline, optimize("Os"), section(".ram_deferred." #name))) name	// (Os: RAM is short)
#define FB_N		4096
#define FB_ROUNDS	256
#define FB_WAITS	64
#define fb_want		((uint32_t *)(void *)&cart_ram[16384])	// the places' words (16K)
enum { FB_XIP, FB_POLL, FB_WAIT, FB_CMISS, FB_CHIT };	// (FB_CMISS, FB_CHIT: through the XIP cache, 32-bit frames)
typedef struct { uint32_t errs, min, max, lane[4], first; } fb_res_t;

static inline __attribute__((always_inline)) uint32_t fb_place(uint32_t *x)
{
	*x = *x * 1664525u + 1013904223u;
	return FT_BASE + ((*x >> 8) & (FT_SIZE - 1));
}

// DR0 = word, then wait nops, then DR0 read: the byte, if it was there by
// then. *cycles: SysTick from before the write to after the read
uint32_t ft_dr(uint32_t word, uint32_t wait, uint32_t *cycles);
__asm__(
"	.section	.ram_deferred.ft_dr, \"ax\", %progbits\n"
"	.syntax	unified\n"
"	.thumb\n"
"	.align	2\n"
"	.thumb_func\n"
"ft_dr:\n"
"	push	{r4, r5, lr}\n"
"	ldr	r3, =0x18000000\n"			// the SSI
"	ldr	r4, =0xe000e010\n"			// SysTick
"	lsls	r1, r1, #1\n"
"	adr	r5, 1f\n"
"	subs	r5, r5, r1\n"
"	adds	r5, #1\n"
"	ldr	r1, [r4, #8]\n"
"	str	r0, [r3, #0x60]\n"			// DR0: the read starts
"	bx	r5\n"
"	.align	2\n"
"	.rept	64\n"
"	nop\n"
"	.endr\n"
"1:	ldr	r0, [r3, #0x60]\n"			// DR0
"	ldr	r3, [r4, #8]\n"
"	subs	r1, r1, r3\n"
"	str	r1, [r2]\n"
"	pop	{r4, r5, pc}\n"
"	.ltorg\n"
"	.syntax	divided\n"
"	.text\n"
);

// One round: FB_N reads by one method with the SSI's CTRLR0 c0 and RX delay
// dly; then the normal setup again
static void FT_RAM(ft_bytes)(bc_env_t *e, uint32_t method, uint32_t c0, uint32_t dly, uint32_t wait, fb_res_t *r)
{
	uint32_t x = 1, errs = 0, min = r->min, max = r->max, n0 = ssi_hw->ctrlr0, n1 = ssi_hw->ctrlr1;
	uint32_t irq = save_and_disable_interrupts();
	for (uint32_t n = 100000; n && (ssi_hw->sr & SSI_SR_BUSY_BITS); n--) ;
	ssi_hw->ssienr = 0;
	ssi_hw->ctrlr0 = c0;
	ssi_hw->ctrlr1 = 0;			// (a direct read: one frame)
	bc_ssi(BIGCART_FLASH_DIV, dly);
	if (method == FB_CMISS) {	// the cache empty: FB_N places over 4 MB, each a line of its own: misses
		xip_ctrl_hw->flush = 1;
		(void)xip_ctrl_hw->flush;	// (the read waits for the flush)
	}
	for (uint32_t i = 0; i < FB_N; i++) {
		uint32_t a = fb_place(&x), v, d, k = 1000;
		if (method == FB_XIP || method >= FB_CMISS) {
			const volatile uint8_t *pb = (const volatile uint8_t *)(uintptr_t)((method == FB_XIP ? XIP_NOCACHE_NOALLOC_BASE : XIP_BASE) + a);
			if (method == FB_CHIT)
				(void)*pb;			// the line in the cache: the timed read is a hit
			uint32_t t0 = systick_hw->cvr;
			v = *pb;
			d = t0 - systick_hw->cvr;
		} else if (method == FB_POLL) {
			uint32_t t0 = systick_hw->cvr;
			ssi_hw->dr0 = (a << 8) | 0xA0;	// 24 address bits and the continuous read mode bits
			while (!(ssi_hw->sr & SSI_SR_RFNE_BITS) && --k) ;
			v = ssi_hw->dr0;
			d = t0 - systick_hw->cvr;
		} else {
			v = ft_dr((a << 8) | 0xA0, wait, &d);
			while ((ssi_hw->sr & SSI_SR_BUSY_BITS) && --k) ;	// a byte that came after the read: gone before the next
			while ((ssi_hw->sr & SSI_SR_RFNE_BITS) && --k) (void)ssi_hw->dr0;
		}
		d &= 0x00FFFFFFu;
		if (d < min) min = d;
		if (d > max) max = d;
		v &= 0xff;
		if (v != ((fb_want[i] >> (a & 3) * 8) & 0xff)) {
			if (!errs && !r->errs) r->first = i << 16 | ((fb_want[i] >> (a & 3) * 8) & 0xff) << 8 | v;
			errs++;
			for (uint32_t l = 0; l < 4; l++)
				if (v == ((fb_want[i] >> l * 8) & 0xff)) r->lane[l]++;
		}
	}
	for (uint32_t n = 100000; n && (ssi_hw->sr & SSI_SR_BUSY_BITS); n--) ;
	ssi_hw->ssienr = 0;
	ssi_hw->ctrlr0 = n0;
	ssi_hw->ctrlr1 = n1;
	bc_leave(e);
	restore_interrupts(irq);
	r->errs += errs; r->min = min; r->max = max;
}

// rounds of one setting; a line for it
static uint32_t fb_line(void (*print)(const char *line), const char *what, uint32_t method, uint32_t c0, uint32_t dly, uint32_t wait, uint32_t rounds)
{
	char line[200];
	fb_res_t r = { .min = ~0u };
	uint32_t again = env->resync, done = 0;
	while (done < rounds && (!r.errs || done < 1)) {	// (a setting that reads wrong: one round)
		ft_bytes(env, method, c0, dly, wait, &r);
		done++;
		tud_task();
	}
	int n = snprintf(line, sizeof line, "%s, delay %lu: %lu-%lu cycles; %lu wrong of %lu", what, (unsigned long)dly,
		(unsigned long)r.min, (unsigned long)r.max, (unsigned long)r.errs, (unsigned long)(done * FB_N));
	if (r.errs)
		n += snprintf(line + n, sizeof line - n, " (first: place %lu got %02lx want %02lx; wrong ones that are byte 0/1/2/3 of their word: %lu/%lu/%lu/%lu)",
			(unsigned long)(r.first >> 16), (unsigned long)(r.first & 0xff), (unsigned long)(r.first >> 8 & 0xff),
			(unsigned long)r.lane[0], (unsigned long)r.lane[1], (unsigned long)r.lane[2], (unsigned long)r.lane[3]);
	if (env->resync != again)
		n += snprintf(line + n, sizeof line - n, "; FLASH SET UP AGAIN %lu times", (unsigned long)(env->resync - again));
	snprintf(line + n, sizeof line - n, "\r\n");
	print(line);
	return r.errs;
}

void flash_byte_test(void (*print)(const char *line))
{
	char line[200];
	uint32_t khz = clock_get_hz(clk_sys) / 1000, c0 = ssi_hw->ctrlr0, c8 = (c0 & ~SSI_CTRLR0_DFS_32_BITS) | (7u << SSI_CTRLR0_DFS_32_LSB);
	uint32_t x = 1, blank = 0, csr = systick_hw->csr, rvr = systick_hw->rvr;
	bc_env_init(env);
	for (uint32_t i = 0; i < FB_N; i++) {	// the reference, at the USB setup
		uint32_t w = *(const volatile uint32_t *)(uintptr_t)(XIP_NOCACHE_NOALLOC_BASE + (fb_place(&x) & ~3u));
		fb_want[i] = w;
		if (w == 0 || w == ~0u) blank++;
	}
	atari_cart_clock();
	uint32_t fast = clock_get_hz(clk_sys) / 1000;
	systick_hw->csr = 0;
	systick_hw->rvr = 0x00FFFFFFu;
	systick_hw->cvr = 0;
	systick_hw->csr = 5;	// the core's clock, no interrupt
	uint32_t t0 = systick_hw->cvr, own = (t0 - systick_hw->cvr) & 0x00FFFFFFu;
	snprintf(line, sizeof line, "flash byte test: %u places in the file system's first %uMB (%lu blank words), %u rounds a line; clk_sys %lu.%lu MHz / %u"
		" (flash %lu.%02lu MHz); SSI CTRLR0 %08lx, SPI_CTRLR0 %08lx; times in clk_sys cycles, SysTick's own %lu in each\r\n",
		FB_N, FT_SIZE >> 20, (unsigned long)blank, FB_ROUNDS, (unsigned long)(fast / 1000), (unsigned long)(fast % 1000 / 100), BIGCART_FLASH_DIV,
		(unsigned long)(fast / BIGCART_FLASH_DIV / 1000), (unsigned long)(fast / BIGCART_FLASH_DIV % 1000 / 10),
		(unsigned long)c0, (unsigned long)ssi_hw->spi_ctrlr0, (unsigned long)own);
	print(line);
	for (uint32_t dly = 1; dly <= 2; dly++) {
		fb_line(print, "a XIP ldrb, 32-bit frames (today's)", FB_XIP, c0, dly, 0, FB_ROUNDS);
		fb_line(print, "d XIP cached ldrb, a miss (the cache flushed)", FB_CMISS, c0, dly, 0, FB_ROUNDS);
		fb_line(print, "e XIP cached ldrb, a hit (the place read just before)", FB_CHIT, c0, dly, 0, FB_ROUNDS);
		print("b next: if the cart stops answering here, the XIP waits for ever with 8-bit frames: unplug it\r\n");
		fb_line(print, "b XIP ldrb, 8-bit frames", FB_XIP, c8, dly, 0, FB_ROUNDS);
		fb_line(print, "c direct, 8-bit frames, SR polled", FB_POLL, c8, dly, 0, FB_ROUNDS);
		// the shortest wait from which a round is right, and two more to be sure of it
		uint32_t w = 0, clean = 0;
		for (; w < FB_WAITS && clean < 3; w++) {
			fb_res_t r = { .min = ~0u };
			ft_bytes(env, FB_WAIT, c8, dly, w, &r);
			clean = r.errs ? 0 : clean + 1;
			tud_task();
		}
		if (clean < 3)
			snprintf(line, sizeof line, "c direct, 8-bit frames, a fixed wait, delay %lu: no wait up to %u nops reads every byte right\r\n", (unsigned long)dly, FB_WAITS - 1);
		else
			snprintf(line, sizeof line, "c direct, 8-bit frames, a fixed wait, delay %lu: right from %lu nops between DR0's write and its read; next line: with %lu\r\n",
				(unsigned long)dly, (unsigned long)(w - 3), (unsigned long)(w - 2));
		print(line);
		if (clean == 3)
			fb_line(print, "c direct, 8-bit frames, a fixed wait", FB_WAIT, c8, dly, w - 2, FB_ROUNDS);
	}
	systick_hw->csr = 0;
	systick_hw->rvr = rvr;
	systick_hw->csr = csr;
	set_sys_clock_khz(khz, true);
	snprintf(line, sizeof line, "restored: SSI CTRLR0 %08lx (%s), divider %lu, RX delay %lu; flash set up again %lu times in all\r\nflash byte test done\r\n",
		(unsigned long)ssi_hw->ctrlr0, ssi_hw->ctrlr0 == c0 ? "as before" : "NOT AS BEFORE", (unsigned long)ssi_hw->baudr, (unsigned long)ssi_hw->rx_sample_dly,
		(unsigned long)env->resync);
	print(line);
}
