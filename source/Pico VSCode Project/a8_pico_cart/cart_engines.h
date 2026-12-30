/**
 * Emulation loops that are framed by cartridge pin S (PHI2): the menu, the XEX
 * loader's feed, the disks, the video player, the reset sled, the text reader.
 * (The cartridges themselves are bc800.S's, on both machines: upstream's loop
 * for each type is gone, from v0.2.19.)
 *
 * Not a normal header: atari_cart.c includes this file twice.
 *   1st pass, ENGINE(name) = name:      XL/XE timing. The bus macros expand to
 *     exactly the original firmware's loops, so the machine code is unchanged.
 *   2nd pass, ENGINE(name) = name_ras:  stock 400/800 timing, where pin S is
 *     RASTIME rather than PHI2 (see bus_timing.h and the macros in atari_cart.c).
 * CALL_ENGINE() in atari_cart.c picks the version for the detected machine.
 *
 * Write cycle code here only through WAIT_PHI2_HIGH, WAIT_PHI2_LOW and
 * CAPTURE_WRITE, never by polling PHI2_GPIO_MASK directly.
 */

int __not_in_flash_func(ENGINE(emulate_boot_rom))(int atrMode) {
	if (atrMode) RD5_LOW; else RD5_HIGH;
	RD4_LOW;
    cart_d5xx[0x00] = 0x11;	// signal that we are here
    uint32_t pins, last;
    uint16_t addr;
    uint8_t data;
    BUS_CYCLE_VARS
    while (1)
    {
        // wait for phi2 high
		WAIT_PHI2_HIGH(pins);

        if (!(pins & CCTL_GPIO_MASK))
        {   // CCTL low
            if (pins & RW_GPIO_MASK)
            {   // atari is reading
                SET_DATA_MODE_OUT;
                addr = pins & ADDR_GPIO_MASK;
                gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(cart_d5xx[addr&0xFF])) << 13);
                // wait for phi2 low
                WAIT_PHI2_LOW();
                SET_DATA_MODE_IN;
            }
            else
            {   // atari is writing
                addr = pins & 0xFF;
                // read data bus on falling edge of phi2
                CAPTURE_WRITE(pins, last);
                data = (last & DATA_GPIO_MASK) >> 13;
                cart_d5xx[addr] = data;
                if (addr == 0xDF)	// write to $D5DF
                    break;
            }
        }
        else if (!(pins & S5_GPIO_MASK))
        {   // normal cartridge read
            SET_DATA_MODE_OUT;
            addr = pins & ADDR_GPIO_MASK;
            gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(boot_rom[addr])) << 13);
            // wait for phi2 low
            WAIT_PHI2_LOW();
            SET_DATA_MODE_IN;
        }
    }
    return data;
}

// The XEX loader's feed, both machines: page n at $D500-$D5FF after n is written to $D500
// (low) and $D501 (high): xex_base + (xex_list[n >> 1] << 9) + ((n & 1) << 8) (bigcart.h, "the feed": in
// flash through the cached window, every read a hit). The page also to core 1 at $D501 (the
// inter-core FIFO, one store): its read-ahead (bc800.S, xex_ahead). Entered from bc_xex_enter (bigcart.c)
void __ram_deferred_func(ENGINE(feed_XEX_loader))() {
	RD4_LOW;
	RD5_LOW;

    uint32_t pins, last;
    uint16_t addr;
    uint8_t data;
	
	const uint16_t *const list = xex_list;
	const uint8_t *const base = xex_base;
	uint32_t bank = 0;
	const uint8_t *ramPtr = base + (list[0] << 9);
	BUS_CYCLE_VARS
	while (1)
	{
        // wait for phi2 high
		WAIT_PHI2_HIGH(pins);

        if (!(pins & CCTL_GPIO_MASK))
        {   // CCTL low
            if (pins & RW_GPIO_MASK)
            {   // atari is reading
                SET_DATA_MODE_OUT;
                addr = pins & ADDR_GPIO_MASK;
                gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(ramPtr[addr&0xFF])) << 13);
            }
			else
            {   // atari is writing
                addr = pins & 0xFF;
                // read data bus on falling edge of phi2
                CAPTURE_WRITE(pins, last);
				data = (last & DATA_GPIO_MASK) >> 13;
				if (addr == 0)
					bank = (bank&0xFF00) | data;
				else if (addr == 1) {
					bank = (bank&0x00FF) | (data << 8);
					sio_hw->fifo_wr = bank;
				}
				ramPtr = base + (list[bank >> 1] << 9) + ((bank & 1) << 8);
			}
		}
        // wait for phi2 low
        WAIT_PHI2_LOW();
        SET_DATA_MODE_IN;
	}
}

/*
 * 400/800 ATR mode, core 1 (see "400/800 ATR mode" in atari_cart.c): the
 * boot ROM at $A000 while AW_SHOW says so (RD5 high), and the CCTL window
 * atr_win with its registers, without ever stopping, while core 0 reads and
 * writes the ATR. Work for a cycle that's not on the bus's critical path
 * (the data port's next byte) is done after PHI2 falls.
 * On a 400/800 S5 is decoded whether or not RD5 is high, so with the ROM
 * hidden S5 cycles belong to the RAM at $A000-$BFFF and are left alone.
 */
void __ram_deferred_func(ENGINE(emulate_atr400))() {
	RD4_LOW;
	RD5_HIGH;
	bool show = true;
	const uint8_t *rom = boot_rom;	// at $A000 while shown: this ROM, or the 400/800's BASIC
	uint32_t idx = 0;
	uint32_t pins, last;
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
					else if (addr == AW_SHOW) {	// 1: this ROM, 2: BASIC, 0: neither
						show = (data & 3) != 0;
						rom = (data & 2) && atr_basic_rom ? atr_basic_rom : boot_rom;
						if (show) RD5_HIGH; else RD5_LOW;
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
		else if (!(pins & S5_GPIO_MASK) && show)
		{	// boot ROM (or BASIC) read
			SET_DATA_MODE_OUT;
			addr = pins & ADDR_GPIO_MASK;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(rom[addr])) << 13);
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
	}
}

/*
 * The video player, core 1 (video.h; "Video player" in atari_cart.c): the
 * field's window at $A000-$BFFF, and in $D5xx the current scan line's
 * 8-byte record (the 6502 runs from its RAM and reads it as data). Nothing
 * changes on a read (the 6502 repeats reads while RDY is low). The 6502's
 * WSYNC write ($D40A: A0-A12 $140A, R/W low, no select; the player makes no
 * other write with those 13 bits) moves to the next record, never past the
 * field's last (lp += VID_STRIDE: the old VID_REG_CLOCK's work, in a cycle
 * not the cart's; the 6502 is halted until cycle 105 after it, then three
 * stores from RAM before its next $D5xx read; ANTIC reads the window in
 * between on a display line). The 6502 makes its writes to the cart from
 * RAM, so its next three bus cycles aren't the cart's, and core 1's work
 * for a write can't make it late for the 6502's next read of it (on a
 * 400/800 it samples each cycle a fixed delay after RASTIME falls):
 * VID_REG_IMG serves the image's page (the data's bit 0) at $D5xx, for the
 * player's loader. VID_REG_FIELD goes to the next field core 0 has ready
 * (its window and records picked by core 0: nothing to work out here), or
 * the same field again if it has none (counted), and stamps the field it
 * starts with the 1 MHz timer (one load of TIMERAWL, one store into the
 * field: core 0 works the machine's line rate out of the stamps,
 * vid_stream_clock). A slip of the records (a WSYNC missed or seen twice)
 * lasts to the field's end: VID_REG_FIELD starts the next at its record 0.
 * VID_REG_START says which machine it is (its ANTIC's lines, its GTIA's
 * hues: VID_M_*): core 0 builds the fields of the right length (f->lines)
 * once it has seen it, and the start is ignored until the first one is
 * ready (the image's page 0 stays: its +7 says WAIT, the 6502 tries again).
 * A write core 1 has no use for (nplayer's and cplayer's inputs, VID_REG_IN +
 * vpad.h's RAW_*; the hand-back's) goes to core 0 as the cycle's pins, one
 * store into the inter-core FIFO: vid_in_irq there (atari_cart.c) keeps them.
 * Compiled at -O1, as emulate_atr400_b3 (bank3_engines.h): with v0.4's trace
 * gone, -O3 threads the loop into copies and keeps the window's pointer on the
 * stack (a 400/800's byte 76 cycles after the fall at worst by critical_path,
 * v0.4's 57); -O1's are 49, and an XL/XE's 20 (22).
 */
// (no-jump-tables: the compiler's would be in flash, and the pause's Save prefs writes the flash beside this loop: tests/ram_only.sh)
void __attribute__((optimize("O1", "no-jump-tables"))) __ram_deferred_func(ENGINE(emulate_video))() {
	RD4_LOW;
	RD5_HIGH;
	uint32_t pins, last;
	uint16_t addr;
	uint32_t seq = vid_seq;
	vid_field_t *f = &vid_ring[seq % VID_RING];
	const uint8_t *win = f->win;
	const uint8_t *lp = vid_img;		// until VID_REG_START: the image's page 0 (WAIT at +7, 'A8PC' at $D5FC)
	const uint8_t *lp_last = lp;		// the field's last record
	BUS_CYCLE_VARS
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		if (!(pins & CCTL_GPIO_MASK))
		{	// CCTL low
			if (pins & RW_GPIO_MASK)
			{	// atari is reading: the line's record (or a page of the image)
				SET_DATA_MODE_OUT;
				addr = pins & (VID_BLOCK - 1);
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(lp[addr])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{	// atari is writing
				addr = pins & 0xFF;
				CAPTURE_WRITE(pins, last);
				if (addr == VID_REG_FIELD) {
					if (seq + 1 < vid_ready) {
						vid_seq = ++seq;
						f = f->next;
						win = f->win;
					}
					else
						vid_underruns++;
					f->t = timer_hw->timerawl;	// when this field starts, us
					__sev();					// (after the stamp: a session's core 0 waits for it, session.h)
					lp = f->code;
					lp_last = lp + f->lines * VID_STRIDE;
				}
				else if (addr == VID_REG_IMG)
					lp = lp_last = vid_img + (last >> 5 & VID_BLOCK);	// the data's bit 0 (GPIO 13): the page
				else if (addr == VID_REG_START) {
					// the data is the machine (VID_M_*), bit 7 set: seen. Core 0 makes fields of
					// its ANTIC's length once it has seen it; the start itself waits for the
					// first (the sign-in page's WAIT: the 6502 tries again a field later)
					vid_mstd = 0x80 | (last & DATA_GPIO_MASK) >> 13;
					if (seq < vid_ready) {
						win = f->win;
						lp = f->code;
						lp_last = lp + f->lines * VID_STRIDE;
					}
					else
						__sev();
				}
				else if (addr == VID_REG_STOP) {
					vid_stop_req = 1;
					__sev();
				}
				else if (addr == VID_REG_QUIT) {
					vid_quit_req = 1;
					__sev();
					break;
				}
				else
					sio_hw->fifo_wr = last;		// the inputs: core 0's
			}
		}
		else if (!(pins & S5_GPIO_MASK))
		{	// the window
			SET_DATA_MODE_OUT;
			addr = pins & ADDR_GPIO_MASK;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(win[addr])) << 13);
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
		else {
			if ((pins & (ADDR_GPIO_MASK | RW_GPIO_MASK)) == 0x140A && lp != lp_last)
				lp += VID_STRIDE;	// the 6502's WSYNC write: the next record
			WAIT_PHI2_LOW();		// (once a cycle: an XL/XE's loop would find PHI2 still high, and the same write again)
		}
	}
}

/*
 * The reset sled (reset_sled.h): after the cart's reset button on a 400/800,
 * instead of the boot ROM, until the 6502 writes $D5DF (the sled's code does,
 * from the Atari's RAM, and then cold starts: the caller has the next bus
 * cycles to start emulate_boot_rom). The sled at $A000-$BFFF (RD5 high), its
 * first page at $D500-$D5FF. Shaped like emulate_boot_rom.
 */
void __ram_deferred_func(ENGINE(emulate_reset_sled))() {
	RD4_LOW;
	RD5_HIGH;
	const uint8_t *sled = reset_sled;
	uint32_t pins, last;
	uint16_t addr;
	BUS_CYCLE_VARS
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		if (!(pins & CCTL_GPIO_MASK))
		{	// CCTL low
			if (pins & RW_GPIO_MASK)
			{	// atari is reading
				SET_DATA_MODE_OUT;
				addr = pins & 0xFF;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(sled[addr])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else
			{	// atari is writing
				addr = pins & 0xFF;
				CAPTURE_WRITE(pins, last);
				(void)last;
				if (addr == 0xDF)	// write to $D5DF: the menu from here
					break;
			}
		}
		else if (!(pins & S5_GPIO_MASK))
		{	// sled read
			SET_DATA_MODE_OUT;
			addr = pins & ADDR_GPIO_MASK;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(sled[addr])) << 13);
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
	}
}

/*
 * The text reader, core 1 ("The text reader" in atari_cart.c): the menu's
 * loop, emulate_boot_rom, for as long as a text file is open, while core 0
 * works on the page. The menu's ROM at $A000-$BFFF with the page in it
 * (boot_rom: RD_PAGE_OFFSET), cart_d5xx at $D5xx, the 6502's writes kept
 * there, and a write to $D5DF ends it (any menu command: the reader's own
 * READER_CLOSE, or what the menu sends after RESET); the command is left in
 * rd_cmd for core 0. Two things more:
 * - A read of the page's last byte is ANTIC's last screen fetch of the
 *   frame (the 6502 never reads the page): counted in rd_frames, and core 0
 *   woken, which then has the vertical blank to change the page. Done while
 *   the cycle runs, after the data is on the bus and before the wait for
 *   the cycle's end, so nothing is added after a cycle, where a 400/800
 *   has the least time (it samples the next cycle a fixed delay after pin S
 *   falls).
 * - A write to RD_REG_MOVE ($D5E0) is a move: the byte, signed, is added
 *   to rd_moves (lines down). The 6502 makes this write from RAM
 *   (A8PicoCart.asm, ReaderMoveCode), so the bus cycles after it aren't the
 *   cart's, as the video player's writes.
 */
void __ram_deferred_func(ENGINE(emulate_reader))() {
	RD4_LOW;
	RD5_HIGH;
	cart_d5xx[0x00] = 0x11;	// signal that we are here (the menu's command is answered)
	uint32_t pins, last;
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
				if (addr == RD_REG_MOVE) {
					rd_moves += (int8_t)data;
					__sev();			// wake core 0
				}
				else {
					cart_d5xx[addr] = data;
					if (addr == 0xDF)	// write to $D5DF: a menu command
						break;
				}
			}
		}
		else if (!(pins & S5_GPIO_MASK))
		{	// the menu's ROM, and the page in it
			SET_DATA_MODE_OUT;
			addr = pins & ADDR_GPIO_MASK;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(boot_rom[addr])) << 13);
			if (addr == RD_PAGE_LAST) {	// the frame's last screen fetch
				rd_frames++;
				__sev();
			}
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
	}
	rd_cmd = data;
	__dmb();
	rd_closed = 1;
	__sev();
}

/*
 * A 5200 game, core 1 (a5200/a5200.h): $A000-$BFFF by a table of 32 page pointers, $8000-$9FFF straight from the field's window. The 6502's program
 * is the field's stream, pieces of a page at $BE00 and $BF00 in turn: a read of the first byte of one (its fetch: the page runs from now on) puts the
 * piece after it into the other. A read of $BFF6 (the operand of the fixed end's JMP $BE00, in line 0 after its WSYNC) takes the next field and
 * sets both pages itself: with core 0 late it is the same field again, whole. All of it after the byte is out: the rest of that cycle.
 * $D5xx: read, the page with the menu's 'A8PC'; written, $D5E0-$D5EE a byte each for core 0 (the inputs, A5_GO), $D5EF the cartridge off the bus
 * until the next write there (the player fills the RAM under the window), $D5DF the end. The 6502 runs from the cartridge, so its next cycle after a write is one of ours.
 * The window is the field's first member: one register for both. -O1, as emulate_video
 */
void __attribute__((optimize("O1"))) A52_RAM ENGINE(emulate_a52)() {
	fld_t *f = a52_f;
	uint8_t **pg = f->pg;
	uint32_t pins, last, a;
	BUS_CYCLE_VARS
on:	RD4_HIGH;
	RD5_HIGH;
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		if (!(pins & S5_GPIO_MASK))
		{
			SET_DATA_MODE_OUT;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(pg[pins << 19 >> 27][(uint8_t)pins])) << 13);
			a = pins & ADDR_GPIO_MASK;
			if (a == 0x1E00)
				pg[31] = pg[30] + 256;
			else if (a == 0x1F00)
				pg[30] = pg[31] + 256;
			else if (a == 0x1FF6) {
				a52_f = f = f->next;
				pg = f->pg;
				pg[30] = f->str;
				pg[31] = f->str + 256;
				__sev();
			}
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
		else if (!(pins & S4_GPIO_MASK))
		{
			SET_DATA_MODE_OUT;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(f->win[pins & ADDR_GPIO_MASK])) << 13);
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
		}
		else if (!(pins & CCTL_GPIO_MASK))
		{
			if (pins & RW_GPIO_MASK) {
				SET_DATA_MODE_OUT;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(f->code[256 + (uint8_t)pins])) << 13);
				WAIT_PHI2_LOW();
				SET_DATA_MODE_IN;
			}
			else {
				a = (uint8_t)pins;
				CAPTURE_WRITE(pins, last);
				a52_raw[a & 15] = last >> 13;
				if (a == 0xEF || a == 0xDF)
					break;
			}
		}
		else
			WAIT_PHI2_LOW();
	}
	if (a == 0xEF) {	/* off the bus until the next write here (the player fills the RAM): a 400/800's S4 and S5 come all the same, for
				   its RAM, and nothing may answer them */
		gpio_put_masked(RD_GPIO_MASK, 0);
		do {
			WAIT_PHI2_HIGH(pins);
			WAIT_PHI2_LOW();
		} while (pins & CCTL_GPIO_MASK);
		goto on;
	}
	vid_quit_req = 1;
	__sev();
}
