/**
 * Bank 3 RAM (bank3.h): the bus loops. 400/800 only: atari_cart.c includes
 * this file once, in its 400/800 pass (pin S is RASTIME), after
 * cart_engines.h, so the bus macros are that pass's. There are no XL/XE
 * versions: on an XL/XE the MMU sends S4/S5 only for a cartridge, and
 * nothing here is ever called.
 */

/*
 * The menu while its RAM probe runs (CART_CMD_RAM_PROBE; A8PicoCart.asm,
 * do_ram_probe): emulate_boot_rom, and a log of the cycles in bank 3 that
 * go by, which the cart never drives: each S4 cycle below BANK3_LOG_BELOW,
 * as the bus was one poll before pin S fell (the address, R/W, and D0-D7:
 * the 6502's byte in a write; in a read, whatever was on the bus, a RAM
 * card's byte or nothing). After the fall only the log's store: the next
 * cycle is the 6502's next opcode, from the menu's ROM. Returns the
 * command written to $D5DF, as emulate_boot_rom does.
 */

int __ram_deferred_func(ram_probe_loop)(void) {
	RD5_HIGH;
	RD4_LOW;
	cart_d5xx[0x00] = 0x11;	// signal that we are here
	uint32_t pins, last, n = 0, n5 = 0;
	uint16_t addr;
	uint8_t data;
	bool watch = true;	// false while the menu has RD4 held high (BANK3_REG_RD4)
	BUS_CYCLE_VARS
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		if (!(pins & CCTL_GPIO_MASK))
		{	// CCTL low
			if (pins & RW_GPIO_MASK)
			{	// atari is reading
				SET_DATA_MODE_OUT;
				addr = pins & ADDR_GPIO_MASK;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(cart_d5xx[addr&0xFF])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{	// atari is writing
				addr = pins & 0xFF;
				CAPTURE_WRITE(pins, last);
				data = (last & DATA_GPIO_MASK) >> 13;
				cart_d5xx[addr] = data;
				if (addr == 0xDF)	// write to $D5DF
					break;
				if (addr == BANK3_REG_RD4) {
					// the probe's pass with RD4 high: the machine must switch
					// its RAM at $8000-$9FFF off for it. D0-D7 stay inputs
					watch = !(data & 1);
					if (watch) RD4_LOW; else RD4_HIGH;
				}
			}
		}
		else if (!(pins & S5_GPIO_MASK))
		{
			if (pins & RW_GPIO_MASK)
			{	// normal cartridge read
				SET_DATA_MODE_OUT;
				addr = pins & ADDR_GPIO_MASK;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(boot_rom[addr])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{	// a write to the ROM's addresses: the probe's, for the cart to
				// see what it would latch there (RD5 is high). Not driven (the
				// menu's own loop drives any S5 cycle: this one doesn't)
				CAPTURE_WRITE(pins, last);
				if (n5 < BANK3_LOG_SIZE)
					bank3_log[BANK3_LOG_SIZE + n5] = last;
				n5++;
			}
		}
		else if (!(pins & S4_GPIO_MASK) && !watch && (pins & ADDR_GPIO_MASK) < BANK3_LOG_BELOW)
		{	// bank 3 with RD4 high, read or write: a cartridge's cycle, only
			// watched: the bus one poll before pin S fell, where the bank 3
			// loops latch a write. (With RD4 low the cart sees nothing of
			// these cycles on an 800: not logged)
			CAPTURE_WRITE(pins, last);
			if (n < BANK3_LOG_SIZE)
				bank3_log[n] = last;
			n++;
		}
	}
	RD4_LOW;
	bank3_log_n = n;
	bank3_log5_n = n5;
	return data;
}

/*
 * The menu while it tests bank 3's RAM, after key K and before the switch
 * goes on (CART_CMD_BANK3; A8PicoCart.asm, bank3_pressed): emulate_boot_rom,
 * and the cart is the RAM at $8000-$9FFF, RD4 high, read and written as the
 * bank 3 loops do it (a read driven from the sample to the pin S fall, a
 * write latched one poll before the fall, never driven). Only with the
 * verdict "free". RD4 is low again when it returns, with the command
 * written to $D5DF, as emulate_boot_rom does; or with BANK3_SELFTEST_GONE
 * after BANK3_SELFTEST_CYCLES bus cycles without one (the menu crashed, or
 * RESET came in the middle of the test): the cart then stops being the RAM
 * and the menu loop goes on (a late K command finds the test not done).
 */
#define BANK3_SELFTEST_CYCLES	65536	// ~37ms; the test takes ~1000 (~0.6ms)
#define BANK3_SELFTEST_GONE		(-1)
int __ram_deferred_func(bank3_selftest_loop)(void) {
	RD5_HIGH;
	RD4_HIGH;
	cart_d5xx[0x00] = 0x11;	// signal that we are here
	uint8_t *const ram = bank3_mem;
	uint32_t pins, last;
	uint16_t addr;
	uint8_t data;
	uint32_t cycles = 0;
	BUS_CYCLE_VARS
	while (1)
	{
		if (++cycles > BANK3_SELFTEST_CYCLES) {
			RD4_LOW;
			return BANK3_SELFTEST_GONE;
		}
		WAIT_PHI2_HIGH(pins);

		if (!(pins & CCTL_GPIO_MASK))
		{	// CCTL low
			if (pins & RW_GPIO_MASK)
			{	// atari is reading
				SET_DATA_MODE_OUT;
				addr = pins & ADDR_GPIO_MASK;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(cart_d5xx[addr&0xFF])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{	// atari is writing
				addr = pins & 0xFF;
				CAPTURE_WRITE(pins, last);
				data = (last & DATA_GPIO_MASK) >> 13;
				cart_d5xx[addr] = data;
				if (addr == 0xDF)	// write to $D5DF
					break;
			}
		}
		else if (!(pins & S5_GPIO_MASK))
		{	// normal cartridge read
			SET_DATA_MODE_OUT;
			addr = pins & ADDR_GPIO_MASK;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(boot_rom[addr])) << 13);
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
		else if (!(pins & S4_GPIO_MASK))
		{	// the RAM's lower half
			addr = pins & ADDR_GPIO_MASK;
			if (pins & RW_GPIO_MASK)
			{
				SET_DATA_MODE_OUT;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)ram[addr]) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{
				CAPTURE_WRITE(pins, last);
				ram[addr] = (last & DATA_GPIO_MASK) >> 13;
			}
		}
	}
	RD4_LOW;
	return data;
}

/*
 * Bank 3 served: the cart is the RAM at $8000-$BFFF (bank3_mem, 16K) of a
 * 32K machine, beside what the launch needs of it otherwise. Two loops:
 * ATR mode has its own (the cycle after the trap's AW_GO write is the
 * cart's again, so that path has no time for another mode's tests); the
 * rest share one (the Pico's RAM has no room for one each).
 *
 * The rules of both:
 * - RD4 and RD5 are HIGH from before the first cycle and for as long as
 *   the loop runs (it never returns): when the ROM at $A000 is hidden the
 *   cart is the RAM there, not nothing. RD4/RD5 high is when a 400/800
 *   deselects its own RAM in that half (the 800: Z102), so no RAM card can
 *   answer a cycle the cart drives; and on the 800 it is the only way the
 *   data buffer passes the cart's byte to the 6502 (the design note's
 *   safety argument).
 * - D0-D7 are driven only in a cycle that is a read (R/W high at the
 *   sample) with S4, S5 or CCTL low, from the sample to the pin S fall, as
 *   the other loops' reads are. A write is never driven: the RAM's byte is
 *   latched as the $D5xx writes are (CAPTURE_WRITE: the poll before pin S
 *   falls), at the address sampled with the selects; a write to a ROM
 *   changes nothing.
 * - After the fall a RAM cycle does one byte store (a write) or nothing (a
 *   read): the next cycle's sample is ras_sample_delay away, and every
 *   cycle in $8000-$BFFF is the cart's now.
 *
 * BANK3_CYCLE: the cycle sampled in pins has S4 or S5 low. An S4 cycle is
 * the RAM's lower half (ram); an S5 cycle is hi's: the RAM's upper half
 * (hi_ram), or an 8K ROM shown at $A000-$BFFF. The read is kept as short
 * as the ROM loops' (one pointer chosen, one byte fetched): the 6502 needs
 * the byte as early as it needs theirs.
 */
#define BANK3_CYCLE(hi, hi_ram) do { 	const uint8_t *_b = (pins & S5_GPIO_MASK) ? ram : (hi); 	if (pins & RW_GPIO_MASK) { 		SET_DATA_MODE_OUT; 		gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)_b[pins & ADDR_GPIO_MASK]) << 13); 		WAIT_PHI2_LOW(); 		SET_DATA_MODE_IN; 	} 	else if ((pins & S5_GPIO_MASK) || (hi_ram)) { 		uint8_t *_at = (uint8_t *)_b + (pins & ADDR_GPIO_MASK); 		CAPTURE_WRITE(pins, last); 		*_at = (last & DATA_GPIO_MASK) >> 13; 	} } while (0)

/*
 * ATR mode and the RAM, core 1: emulate_atr400 (the trap's window, its
 * registers, the data port), with the RAM at $8000-$9FFF, and at
 * $A000-$BFFF the boot ROM (or BASIC) while AW_SHOW says so, the RAM
 * otherwise. RD5 stays high when the ROM is hidden.
 *
 * Compiled at -O1, not the build's -O3 (the only loop that is). At -O3
 * this loop, which has more to keep than the registers hold, came out
 * with pin S's fall read from SysTick 5-7 instructions after it was seen,
 * the trap's pointers on the stack, and the AW_GO write's work (the
 * pointers, dmb, atr_go_seq, sev) running past the next cycle's sample
 * point: the trap's opcode fetch right after `sta AW_GO`, once per SIO
 * command, had its byte on the bus ~70ns before PHI2 fell at the user's
 * 800's sample point (the bus simulation, td=148 delay=53), the 6502's
 * limit there, and disks with many SIO commands crashed (Alice in
 * Wonderland on load; the memory test booted 58 sectors and survived).
 * At -O1 the fall is read at once after each wait, and in the simulation
 * the trap's reads are on the bus 85ns or more before PHI2 falls for
 * sample delays up to 60 (that one at 93ns), the RAM's reads after
 * another cycle 30-40ns earlier than at -O3, reads back to back within a
 * Pico cycle of where they were. The write latch (one poll before pin S
 * falls) is up to two Pico cycles nearer the fall for the RAM's writes.
 */
void __attribute__((optimize("O1"))) __ram_deferred_func(emulate_atr400_b3)(void) {
	RD4_HIGH;
	RD5_HIGH;
	uint8_t *const ram = bank3_mem;
	// at $A000-$BFFF: this ROM (or the 400/800's BASIC) while shown, else
	// the RAM's upper half
	const uint8_t *hi = boot_rom;
	bool hi_ram = false;
	uint32_t idx = 0;
	uint32_t pins, last;
	uint16_t addr;
	uint8_t data;
	BUS_CYCLE_VARS
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		// (the RAM first: most cycles are its, and its reads are the ones
		// with the least time)
		if ((pins & S4_S5_GPIO_MASK) != S4_S5_GPIO_MASK)
			BANK3_CYCLE(hi, hi_ram);
		else if (!(pins & CCTL_GPIO_MASK))
		{	// CCTL low
			if (pins & RW_GPIO_MASK)
			{	// atari is reading
				SET_DATA_MODE_OUT;
				addr = pins & 0xFF;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(atr_win[addr])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
				if (addr == AW_DATA)
					idx++;
			}
			else
			{	// atari is writing
				addr = pins & 0xFF;
				CAPTURE_WRITE(pins, last);
				data = (last & DATA_GPIO_MASK) >> 13;
				if (addr >= AW_REGS) {
					if (addr == AW_DATA)
						atr_buf[idx++ & (ATR_BUF_SIZE - 1)] = data;
					else if (addr == AW_GO) {
						atr_win[AW_GO] = 0;	// busy
						idx = 0;
						atr_go_arg = data;	// a new command, or its data is in
						__dmb();
						atr_go_seq++;
						__sev();			// wake core 0
					}
					else if (addr == AW_SHOW) {	// 1: this ROM, 2: BASIC, 0: the RAM
						hi_ram = (data & 3) == 0;
						hi = hi_ram ? ram + 0x2000 : (data & 2) && atr_basic_rom ? atr_basic_rom : boot_rom;
					}
					else if (addr == AW_REWIND)
						idx = 0;
					else if (addr < AW_SIG)
						atr_win[addr] = data;
				}
			}
			// the data port's byte for the next read
			atr_win[AW_DATA] = atr_buf[idx & (ATR_BUF_SIZE - 1)];
		}
	}
}

/*
 * The RAM, and (mode):
 *   BANK3_ONLY  nothing else: X=Boot where the cart would have gone off
 *               (the printer switched off, no BASIC to show). $D5xx isn't
 *               the cart's
 *   BANK3_XEX   the XEX loader's feed in $D5xx (feed_XEX_loader). The
 *               loader sets RAMTOP to $C0 and opens E: again right after
 *               ACTIVATE (upstream's code): the screen is in this RAM. It
 *               writes the feed's registers from RAM at $0700, so the cycle
 *               after such a write isn't the cart's
 * Under a cartridge (the image at cart_ram's start), as on a 48K 800: the
 * cartridge's ROM where it is switched in, the RAM where it isn't, and
 * the RAM keeps what it holds across the switches. RD5 stays high when the
 * cartridge switches itself off: the cart is then the RAM there.
 *   BANK3_CART_8K   an 8K cartridge (also the 2K and 4K ones, which
 *                   load_file lays out as 8K): its ROM at $A000-$BFFF,
 *                   the RAM at $8000-$9FFF
 *   BANK3_WILLIAMS  Williams 32K/64K (emulate_williams): any access to
 *                   $D50x picks the 8K bank at $A000 (bits 0-2) or, with
 *                   bit 3, switches the cartridge off: the RAM's upper
 *                   half there
 */
void __ram_deferred_func(emulate_bank3)(int mode) {
	RD4_HIGH;
	RD5_HIGH;
	uint8_t *const ram = bank3_mem;
	// CCTL cycles are the cart's only with a feed or bank registers: else
	// no pins match
	const uint32_t cctl = mode == BANK3_XEX ? 0 : ~0u;
	// ... and Williams' bank register has its own test, after the feed's:
	// nothing is driven for it, and the feed's reads have no time for it
	const uint32_t wcctl = mode == BANK3_WILLIAMS ? 0 : ~0u;
	// at $A000-$BFFF: the RAM's upper half, or the cartridge's ROM
	const uint8_t *hi = mode >= BANK3_CART_8K ? &cart_ram[0] : ram + 0x2000;
	bool hi_ram = mode < BANK3_CART_8K;
	uint32_t bank = 0;
	const uint8_t *page = &cart_ram[0];	// the file's page in $D5xx
	uint32_t pins, last;
	uint32_t addr;
	BUS_CYCLE_VARS
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		if ((pins & S4_S5_GPIO_MASK) != S4_S5_GPIO_MASK)
			BANK3_CYCLE(hi, hi_ram);
		else if ((pins & CCTL_GPIO_MASK) == cctl)
		{	// CCTL low: the feed
			addr = pins & 0xFF;
			if (pins & RW_GPIO_MASK)
			{	// atari is reading
				SET_DATA_MODE_OUT;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)page[addr]) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{	// atari is writing
				CAPTURE_WRITE(pins, last);
				uint32_t data = (last & DATA_GPIO_MASK) >> 13;
				if (addr == 0)
					bank = (bank&0xFF00) | data;
				else if (addr == 1)
					bank = (bank&0x00FF) | ((data<<8) & 0xFF00);
				page = &cart_ram[0] + 256 * (bank & 0x01FF);
			}
		}
		else if ((pins & CCTL_GPIO_MASK) == wcctl)
		{	// CCTL low: Williams' bank register (read or write: nothing is driven)
			addr = pins & 0xFF;
			if ((addr & 0xF0) == 0) {
				hi_ram = (addr & 0x08) != 0;
				hi = hi_ram ? ram + 0x2000 : &cart_ram[0] + 8192 * (addr & 0x07);
			}
		}
	}
}
