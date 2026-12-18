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

// The cartridges' loops: the XL/XE's only. A 400/800 serves every cartridge
// with one engine (bc800.S, through bigcart.h's descriptions)
void __ram_deferred_func(ENGINE(feed_XEX_loader))() {
	RD4_LOW;
	RD5_LOW;

    uint32_t pins, last;
    uint16_t addr;
    uint8_t data;
	
	uint32_t bank = 0;
	unsigned char *ramPtr = &cart_ram[0];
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
				else if (addr == 1)
					bank = (bank&0x00FF) | ((data<<8) & 0xFF00);
				ramPtr = &cart_ram[0] + 256 * (bank & 0x01FF);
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
 * field's window at $A000-$BFFF, and in $D5xx the current scan line's code
 * block. Nothing changes on a read (the 6502 repeats reads while RDY is
 * low). The 6502 makes its writes from RAM, so its next three bus cycles
 * aren't the cart's, and core 1's work for a write can't make it late for
 * the 6502's next read of it (on a 400/800 it samples each cycle a fixed
 * delay after RASTIME falls; ANTIC reads the window 1 and 3 cycles after a
 * VID_REG_CLOCK on a display line): VID_REG_CLOCK moves to the next line's block,
 * VID_REG_FIELD to the next field core 0 has ready (its window and blocks
 * picked by core 0: nothing to work out here), or the same field again if
 * it has none (counted), and stamps the field it starts with the 1 MHz
 * timer (one load of TIMERAWL, one store into the field: core 0 works the
 * machine's line rate out of the stamps, vid_stream_clock). A clock never
 * moves past the field's last block (a spurious one would run the 6502 into
 * what follows it); the 6502 mends a slip itself (vplayer.asm: a VCOUNT
 * check, then VID_REG_START).
 * VID_REG_START says which machine it is (its ANTIC's lines, its GTIA's
 * hues: VID_M_*): core 0 builds the fields of the right length (f->lines)
 * once it has seen it, and the start is ignored until the first one is
 * ready.
 */
void __ram_deferred_func(ENGINE(emulate_video))() {
	RD4_LOW;
	RD5_HIGH;
	uint32_t pins, last;
	uint16_t addr;
	uint32_t seq = vid_seq;
	vid_field_t *f = &vid_ring[seq % VID_RING];
	const uint8_t *win = f->win;
	const uint8_t *lp = vid_sig;		// until VID_REG_START: JMP resync; 'A8PC' at $D5FC
	const uint8_t *lp_last = lp;		// the field's last block
	BUS_CYCLE_VARS
	while (1)
	{
		WAIT_PHI2_HIGH(pins);

		if (!(pins & CCTL_GPIO_MASK))
		{	// CCTL low
			if (pins & RW_GPIO_MASK)
			{	// atari is reading: the line's block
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
				(void)last;
				if (addr == VID_REG_CLOCK) {
					if (lp != lp_last)
						lp += VID_STRIDE;
				}
				else if (addr == VID_REG_FIELD) {
					if (seq + 1 < vid_ready) {
						vid_seq = ++seq;
						f = f->next;
						win = f->win;
						__sev();
					}
					else
						vid_underruns++;
					f->t = timer_hw->timerawl;	// when this field starts, us
					lp = f->code;
					lp_last = lp + (f->lines - 1) * VID_STRIDE;
				}
				else if (addr == VID_REG_START) {
					// the data is the machine (VID_M_*), bit 7 set: seen. Core 0 makes fields of
					// its ANTIC's length once it has seen it; the start itself waits for the
					// first (the sign-in block's JMP resync tries again a field later)
					vid_mstd = 0x80 | (last & DATA_GPIO_MASK) >> 13;
					if (seq < vid_ready) {
						win = f->win;
						lp = f->code;
						lp_last = lp + (f->lines - 1) * VID_STRIDE;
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
