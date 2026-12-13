/**
 * The cartridges served from flash: the Pico side. bigcart.h has the types'
 * descriptions, the rules and the design's place; docs/400-800-PORT.md,
 * "Carts over 128K".
 *
 * EVERY cartridge image, of any size and type, on a 400/800 and on an XL/XE
 * (bc8_*; bc800.S has the engine). bigcart_load notes where each sector of
 * the file is in flash, makes the type's views and switch table of that
 * (bigcart.h, bc8_build), puts the power-on view in the buffer (bc8_preload)
 * and checks every byte (four times; an image over 2 MB once) with the flash at clk_sys/2 (125 MHz, ABOVE the Boya
 * chip's rated 108/120 MHz: the user's choice, only while a cartridge runs
 * or is checked) against the file as FatFs reads it at the normal setup.
 * bigcart_park starts core 1 into the bank side, where it waits;
 * bigcart_run (at ACTIVATE_CART) sets the flash to that clock for good, lets
 * core 1 go and enters the read loop on core 0. Nothing of the image is
 * loaded into RAM but the 16K buffer's view. What differs between the
 * machines is the bank side's bus timing (its parameters, and the wait for
 * PHI2's rise in bc8_bankx) and two things only a 400/800 has: bank 3's RAM
 * and the $9FFC patch (not for an image at $8000 only, BC_LLO: a right slot
 * cartridge, which the OS finds by that 0).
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
#include "hardware/structs/xip_ctrl.h"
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
#include "bus_timing.h"
#include "bigcart.h"

#if !FF_FS_TINY
#error "bigcart_load reads each sector from the volume's window (FF_FS_TINY)"
#endif

extern unsigned char cart_ram[128 * 1024];
extern char errorBuf[40];
extern bool ras_mode;									// atari_cart.c: a 400/800 (pin S is RASTIME)
extern uint32_t ras_sample_delay, measured_s_period;	// ... its sample point and its bus cycle, in core cycles (250 MHz)
extern unsigned char cart_d5xx[256];					// the menu's $D5xx window

#define BC_RAM(name)	__attribute__((noinline, section(".ram_deferred." #name))) name
#define BC_SYNC_AT		0x100	// words of the firmware's own image (its vector table), read back after the fast reads
// AN XL/XE: THE READ LOOP'S BYTES COME THROUGH THE XIP CACHE (2026-12-12): the views' words for pieces in flash are in the cached
// window (XIP_BASE, 0x10......). Measured on the user's board at 250 MHz with the flash at 125 (USB T): a byte the
// cache has: 2 cycles, as from RAM; one it hasn't: 56-57, 2-3 more than through the uncached window (52-55), and
// its line of 8 bytes is in the cache from then on (16K in all, 2 ways). So what the 6502 and ANTIC read again
// and again (a display list, a screen's rows and character sets every frame, a loop's code) comes at RAM's speed
// from any bank, before the 16K buffer has it and when it never gets it. The bank side's reads for the buffer and
// the preflight go around the cache (the uncached window that allocates nothing: these three bits more): they
// must not push the read loop's lines out, and the preflight must read the chip. The cache is on from reset
// (XIP_CTRL's EN; nothing here turns it off or uses its RAM) and emptied at the engine's start (bc8_enter).
// A 400/800 KEEPS THE UNCACHED WINDOW: a byte the cache hasn't comes 2-3 cycles (8-12 ns) later through it, and
// at the user's 800's bus timing a read after a read from flash has 5 ns to spare in the bus simulation (the
// byte 75 ns before the cycle's end; BIGRAND30 fails there with the cached window). Its bank side has no BC8_NOC
#define BC_NOCACHE		(XIP_NOCACHE_NOALLOC_BASE - XIP_BASE)
_Static_assert(BC_NOCACHE == 0x03000000u, "bc800.S has these bits in its code (BC8_NOC)");

// bc_env_t (bigcart.h: what the RAM code needs to get back to the normal
// setup) lives in cart_ram, at BC8_ENV_AT (RAM is short: nothing of a
// cartridge is in .bss but bc_type and its three bytes)
#define BC_ENV_SIZE	((sizeof(bc_env_t) + 3u) & ~3u)

static const bigcart_type_t *bc_type;	// the cart bigcart_load checked last, or NULL
static uint8_t bc_hdr;					// ... its file's header
static bool bc_b3;						// ... made with bank 3's RAM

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

// The preflight: the file's bytes from q to end in order, each from
// its sector's place in flash (sec: what the views' words are made of), with
// the flash at the engines' setup
static void BC_RAM(bc8_preflight)(bc_env_t *e, const uint32_t *sec, uint32_t q, uint32_t end, bigcart_sum_t *sum)
{
	uint32_t s1 = 0, s2 = 0;
	uint32_t irq = save_and_disable_interrupts();
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	for (; q != end; q++) {
		s1 += *(const volatile uint8_t *)(uintptr_t)((sec[q / BIGCART_SECTOR] | BC_NOCACHE) + q % BIGCART_SECTOR);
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
// with hdr bytes of header: 16 for a CAR, 0 without). True if it can be
// launched; else errorBuf says why. cart_ram is overwritten either way (the
// menu reads its directory again after an error).
// Where the file's sectors are, the views and the switch table made of them
// (bigcart.h; b3: a 400/800, with bank 3's RAM, ram, where the cartridge
// shows nothing; $9FFC patched on a 400/800 only: the XL/XE's OS has no
// right slot), the power-on view in the buffer, the preflight of every byte
// at the engine's flash setup, and the menu's line before the start. Nothing
// of the image is kept in RAM but that view and the pieces bc8_build puts
// together
bool bigcart_load(FIL *fil, const bigcart_type_t *t, uint32_t hdr, bool b3, uint8_t *ram)
{
	uint32_t *sec = (uint32_t *)(void *)&cart_ram[BC8_SEC_AT];
	bc_env_t *env = (bc_env_t *)(void *)&cart_ram[BC8_ENV_AT];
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
		uint32_t from = s ? 0 : hdr;
		uint32_t len = total - s * BIGCART_SECTOR < BIGCART_SECTOR ? total - s * BIGCART_SECTOR : BIGCART_SECTOR;
		bigcart_sum_add(&want, fil->obj.fs->win + from, len - from);
		sec[s] = (ras_mode ? XIP_NOCACHE_NOALLOC_BASE : XIP_BASE) + at;	// an XL/XE: the CACHED window (BC_NOCACHE, above): the views' words are made of these
	}
	bc8_build_t b = { .t = t, .hdr = hdr, .b3 = b3, .patch = ras_mode, .ram = (uint32_t)(uintptr_t)ram, .sec = sec,
		.tab = (uint32_t *)(void *)&cart_ram[BC8_TAB_AT], .tab_at = (uint32_t)(uintptr_t)&cart_ram[BC8_TAB_AT],
		.lut = (uint32_t *)(void *)&cart_ram[BC8_LUT_AT], .fill = (uint32_t)(uintptr_t)&cart_ram[BC8_FILL_AT],
		.piece = (uint32_t)(uintptr_t)&cart_ram[BC8_PIECE_AT], .piece_end = (uint32_t)(uintptr_t)&cart_ram[BC8_SEC_AT] };
	if (bc_views(t) * bc8_view_words(t, b3) * 4 > BC8_TAB_BYTES || !bc8_build(&b)) {
		strcpy(errorBuf, BIGCART_MSG_NO_ENGINE);
		return false;
	}
	bc8_preload(&b, (uint32_t *)(void *)&cart_ram[BC8_BUF_BYTES], (uint32_t)(uintptr_t)cart_ram);

	bc_env_init(env);
	// several passes (bigcart.h: one over 2 MB), each from the normal setup to the fast one and back
	bool ok = true;
	for (int pass = t->size > 2048u * 1024u ? BIGCART_PREFLIGHT_PASSES_BIG : BIGCART_PREFLIGHT_PASSES; ok && pass; pass--) {
		bc8_preflight(env, sec, hdr, total, &got);
		ok = got.s1 == want.s1 && got.s2 == want.s2;
	}
	// bank 3's RAM is cleared here, not before the check: the sector list (sec) of any file over about 1.6 MB
	// (3,200 sectors from BC8_SEC_AT reach 104K: MegaCart 2 MB and MegaMax too) lies over it until the last pass
	// has read it. Cleared after a failed check too. (bank3_prepare clears it again after the load, before the
	// start: atari_cart.c)
	if (b3)
		memset(ram, 0, 16384);
	if (!ok) {
		strcpy(errorBuf, BIGCART_MSG_CHECK);
		return false;
	}
	memcpy(&cart_d5xx[BC8_LINE_AT], BC8_MSG_RUN, sizeof BC8_MSG_RUN);
	bc_type = t;
	bc_hdr = (uint8_t)hdr;
	bc_b3 = b3;
	return true;
}

// ---------------------------------------------------------------------------
// bc800.S has the engine: RAM code, entered once and never left (the cart's
// button resets the Pico): the read loop on core 0 (bc_read8: one row a view,
// $A000-$BFFF; bc_read16: two) and the bank side on core 1 (bc8_bank for a
// 400/800, bc8_bankx for an XL/XE: the same code but for the wait for PHI2's
// rise), which bigcart_park copies from flash, with its parameters, to the
// 4K RAM bank at 0x20040000. The shared pointer, the one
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
	uint32_t save, stay;		// (its own: the fill's state aside and the count while another view than the buffer's is in sight)
} bc8_bank_t;
_Static_assert(offsetof(bc8_bank_t, shared) == 4 && offsetof(bc8_bank_t, mask) == 8 && offsetof(bc8_bank_t, row_size) == 12 &&
	offsetof(bc8_bank_t, sel) == 16 && offsetof(bc8_bank_t, cc_hi) == 20 && offsetof(bc8_bank_t, cc_lo) == 24 &&
	offsetof(bc8_bank_t, end) == 28 && offsetof(bc8_bank_t, buf) == 32 && offsetof(bc8_bank_t, live) == 36 && offsetof(bc8_bank_t, half) == 40 &&
	offsetof(bc8_bank_t, row) == 44 && offsetof(bc8_bank_t, copy) == 48 && offsetof(bc8_bank_t, word) == 52 && offsetof(bc8_bank_t, smp) == 56 &&
	offsetof(bc8_bank_t, bank) == 60 && offsetof(bc8_bank_t, adj) == 64 && offsetof(bc8_bank_t, amask) == 68 && offsetof(bc8_bank_t, cntn) == 72 &&
	offsetof(bc8_bank_t, cnt) == 76 && offsetof(bc8_bank_t, bb) == 80 && offsetof(bc8_bank_t, bbst) == 84 && offsetof(bc8_bank_t, pend) == 88 && offsetof(bc8_bank_t, go) == 92 && offsetof(bc8_bank_t, save) == 96 && offsetof(bc8_bank_t, stay) == 100 && sizeof(bc8_bank_t) == 104,
	"bc800.S has bc8_bank_t's offsets in its code");
_Static_assert(BIGCART_CAR_HEADER == 16 && BIGCART_SECTOR == 512, "the engine has these in its code");
_Static_assert(BC8_ENV_AT + BC_ENV_SIZE <= BC8_FILL_AT && BC8_SEC_AT <= 104u * 1024u, "the views, the work area and the pieces fit cart_ram below bank 3's RAM");
// The sector list, from BC8_SEC_AT to BC8_END, goes over bank 3's RAM (104K-120K) and into cart_ram's last 8K while
// a file over about 1.6 MB is loaded. Nothing else keeps data there across a cartridge's load: bank 3's RAM is
// cleared by whoever uses it next (bigcart_load after its check; bank3_prepare after every load: a cartridge,
// an XEX, a disk, "no cart"; CART_CMD_BANK3's self-test); the last 8K is the reset sled's (made after the cart's button, served before the menu: gone by
// the first command) and ATR mode's BASIC image (load_basic_rom reads it at every disk or "no cart" launch);
// the ATX tables (ATX_*), the text reader's index and the video player's stream are made in cart_ram when their
// file is opened, after bigcart_forget; Remember's buffers (atr_buf) aren't in cart_ram
_Static_assert(BC8_END <= sizeof cart_ram, "the file's sector list fits cart_ram");
_Static_assert(BC8_ROW_RAM * 4 == 68 && BC8_ROW_FLAGS * 4 == 72 && BC8_ROW_WORDS * 4 == 128, "bc800.S has a row's size and its words 17 and 18 in its code");

void bc_read8(uint32_t **shared, uint32_t hdr) __attribute__((noreturn));
void bc_read16(uint32_t **shared, uint32_t hdr) __attribute__((noreturn));
extern const uint8_t bc8_bank_start[], bc8_bank_par[], bc8_bank_end[], bc8_bankx_start[], bc8_bankx_par[], bc8_bankx_end[];
// core 1's parameters, where its code has them in its RAM bank
static inline bc8_bank_t *bc8_par(void) { return (bc8_bank_t *)(BC8_BANK_AT + (uint32_t)(ras_mode ? bc8_bank_par - bc8_bank_start : bc8_bankx_par - bc8_bankx_start)); }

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

// ACTIVATE: the flash to its fast divider, core 1 let go (it
// waits at bc8_bank's start: bigcart_park), core 0 into the read loop (loop:
// 0: one row a view, 1: two). RAM code from here on, on both cores
static void BC_RAM(bc8_enter)(uint32_t loop, uint32_t **shared, uint32_t hdr, volatile uint32_t *go)
{
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	xip_ctrl_hw->flush = 1;				// the cache empty: nothing read at another clock, or of another file's time, is in it
	(void)xip_ctrl_hw->flush;			// (a read waits until it is)
	*go = 1;
	if (loop)
		bc_read16(shared, hdr);
	bc_read8(shared, hdr);
}

// Core 1 started into the bank side, where it waits for ACTIVATE: its code
// (from flash: this machine's) and parameters in their RAM bank, the shared
// pointer at core 1's own view (the power-on view, in the buffer:
// bc8_preload). Done when the cartridge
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
// multicore_launch_core1_raw sends: a vector table, a stack and the entry.
// THE BUS TIMING is in the parameters: the sample point (a 400/800: the
// scan's; an XL/XE: BC8_XL_SAMPLE, bigcart.h) and the cycle as measured at
// the start (an XL/XE without a measurement: BC8_XL_PERIOD)
static bool bc_parked;
void bigcart_park(void)
{
	const bigcart_type_t *t = bc_type;
	if (!t || bc_parked)
		return;
	uint32_t vw = bc8_view_words(t, bc_b3);
	uint32_t *tab = (uint32_t *)(void *)&cart_ram[BC8_TAB_AT], *view = tab + bc_view(t, bc_start(t)) * vw;
	uint32_t **shared = (uint32_t **)BC8_SHARED_AT;
	bc8_bank_t *par = bc8_par();
	uint32_t rvr = 0x00FFFFFFu;		// core 1's SysTick: it counts down from here after the fall
	uint32_t smp = ras_mode ? ras_sample_delay : BC8_XL_SAMPLE;
	uint32_t per = ras_mode || measured_s_period - BUS_PERIOD_MIN_CYCLES <= BUS_PERIOD_MAX_CYCLES - BUS_PERIOD_MIN_CYCLES ? measured_s_period : BC8_XL_PERIOD;

	// An image at $8000 only (BC_LLO) over bank 3's RAM: $FF at the RAM's $BFFC (docs/DEVELOPMENT.md,
	// "Compatibility patches"). The 400/800's OS (rev B, $F1AC: LDX RAMSIZ / CPX #$B0 / BCS / LDX $BFFC / BNE /
	// JSR ($BFFE)) looks for a left cartridge whenever RAM ends below $B000, as it does under a cartridge at
	// $8000, and has no RAM test there: the cleared RAM's 0 would be a left cartridge with its init at $0000.
	// (A real 48K 800's RAM there has whatever it powered up with, hardly ever 0.) Here, not in bigcart_load:
	// bank3_prepare clears the RAM after every load, and this is called after it (the view's second row is
	// the RAM's $A000-$BFFF: its word 17 the address). The program may write the byte: it is RAM
	if (bc_b3 && t->layout == BC_LLO)
		*(uint8_t *)(uintptr_t)(view[BC8_ROW_WORDS + BC8_ROW_RAM] + 0x1FFC) = 0xFF;
	multicore_reset_core1();
	uint32_t irq = save_and_disable_interrupts();
	*shared = (uint32_t *)(void *)&cart_ram[BC8_BUF_BYTES];
	if (ras_mode)
		memcpy((void *)BC8_BANK_AT, bc8_bank_start, (size_t)(bc8_bank_end - bc8_bank_start));
	else
		memcpy((void *)BC8_BANK_AT, bc8_bankx_start, (size_t)(bc8_bankx_end - bc8_bankx_start));
	*par = (bc8_bank_t){ .lut = (const uint32_t *)(void *)&cart_ram[BC8_LUT_AT], .shared = shared, .row_size = vw * 4, .sel = view[BC8_ROW_FLAGS] << 24,
		.mask = t->trig == BC_T_DATA ? 0x3fcu : 0x80000000u,
		// $D5xx: from the scan's sample point to BIGCART_RAS_END before the cycle's end
		.cc_hi = rvr + 1 - smp, .cc_lo = rvr + 1 - (per - BIGCART_RAS_END),
		.end = rvr + 1 - per, .buf = cart_ram, .live = (uint32_t *)(void *)&cart_ram[BC8_BUF_BYTES],
		.smp = smp, .bank = view, .adj = (int32_t)bc_hdr - 16, .amask = t->amask | (uint32_t)t->aval << 8,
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

// At ACTIVATE: nothing but the two loops may run or touch the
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

	*(io_rw_32 *)(PPB_BASE + M0PLUS_NVIC_ICER_OFFSET) = ~0u;
	timer_hw->inte = 0;
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC0_BITS;
	while (!bus_ctrl_hw->priority_ack) ;
	// RD4 and RD5 as bigcart_run has put them: 3 = driven high, 2 = low
	hw_write_masked(&iobank0_hw->io[26].ctrl, (2u | (view[BC8_ROW_FLAGS] & 1)) << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB, IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
	hw_write_masked(&iobank0_hw->io[27].ctrl, (2u | (view[BC8_ROW_FLAGS] >> 1)) << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB, IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
	bc8_enter(bc8_two(t, bc_b3), (uint32_t **)BC8_SHARED_AT, bc_hdr, &bc8_par()->go);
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
// (but at once, if nothing is ready). Core 1 waits in its code (bigcart_park:
// here only if nothing has yet: after a command between OPEN_ITEM and this);
// nothing may run beside the engine. Interrupts off for good.
void bigcart_run(void)
{
	const bigcart_type_t *t = bc_type;
	if (!t)
		return;
	bigcart_park();
	save_and_disable_interrupts();
	gpio_set_dir_in_masked(0x001FE000u);			// D0-D7
	uint32_t f = bc8_flags(t, bc_b3, bc_view(t, bc_start(t)));
	gpio_put(26, f & 1);							// RD4 and RD5: what the cartridge shows at power-on
	gpio_put(27, f >> 1);
	bc8_run(t);
}
