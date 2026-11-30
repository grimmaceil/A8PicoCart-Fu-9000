/**
 * Carts over 128K, phase 1 (XL/XE): the Pico side. bigcart.h has the rules
 * and the design's place; docs/400-800-PORT.md, "Carts over 128K".
 *
 * bigcart_load (flash code, the normal SSI setup): the table with one entry
 * per 512-byte sector of the file, the hot sectors copied to cart_ram, and
 * the preflight: every byte of the image read from RAM code with the flash
 * at clk_sys/2 (125 MHz, ABOVE the Boya chip's rated 108/120 MHz: the
 * user's choice, only while a big cart runs or is checked), as the engine
 * will read it, and its sums compared with the file's as FatFs reads it at
 * the normal setup.
 *
 * The functions named bc_* run with the SSI off its normal setup: RAM only,
 * no call or literal into flash (tests/ram_only.sh checks the build).
 */

#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/sync.h"
#include "hardware/structs/ssi.h"
#include "hardware/regs/addressmap.h"
#include "ff.h"
#include "flash_fs.h"
#include "bigcart.h"

#if FF_FS_TINY
#error "bigcart_load reads each sector from the file object's own buffer"
#endif

extern unsigned char cart_ram[128 * 1024];
extern char errorBuf[40];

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
static bc_env_t bc_env;

static const bigcart_type_t *bc_type;	// the cart bigcart_load checked last, or NULL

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
		// the file object's buffer, and fil->sect is its place in the volume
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
		uint32_t from = s ? 0 : BIGCART_CAR_HEADER;
		uint32_t len = total - s * BIGCART_SECTOR < BIGCART_SECTOR ? total - s * BIGCART_SECTOR : BIGCART_SECTOR;
		bigcart_sum_add(&want, fil->buf + from, len - from);
		uint32_t where = XIP_NOCACHE_NOALLOC_BASE + at;
		int32_t slot = bigcart_hot_slot(t, BIGCART_CAR_HEADER, BIGCART_HOT_SECTORS, s);
		if (slot >= 0) {
			where = (uint32_t)(uintptr_t)&cart_ram[BIGCART_HOT_AT + (uint32_t)slot * BIGCART_SECTOR];
			memcpy((void *)(uintptr_t)where, fil->buf, BIGCART_SECTOR);
		}
		tab[s] = bigcart_tab_entry(where, s);
	}

	bc_env_init(&bc_env);
	bc_preflight(&bc_env, tab, BIGCART_CAR_HEADER, t->size, &got);
	if (got.s1 != want.s1 || got.s2 != want.s2) {
		strcpy(errorBuf, BIGCART_MSG_CHECK);
		return false;
	}
	bc_type = t;
	return true;
}
