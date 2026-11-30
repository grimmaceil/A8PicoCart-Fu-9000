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
uint32_t bank3_log[BANK3_LOG_SIZE];
uint32_t bank3_log_n;	// S4 cycles seen (all of them: the log keeps the first BANK3_LOG_SIZE)

int __ram_deferred_func(ram_probe_loop)(void) {
	RD5_HIGH;
	RD4_LOW;
	cart_d5xx[0x00] = 0x11;	// signal that we are here
	uint32_t pins, last, n = 0;
	uint16_t addr;
	uint8_t data;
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
		else if (!(pins & S4_GPIO_MASK) && (pins & ADDR_GPIO_MASK) < BANK3_LOG_BELOW)
		{	// bank 3, read or write: only watched
			CAPTURE_WRITE(pins, last);
			if (n < BANK3_LOG_SIZE)
				bank3_log[n] = last;
			n++;
		}
	}
	bank3_log_n = n;
	return data;
}
