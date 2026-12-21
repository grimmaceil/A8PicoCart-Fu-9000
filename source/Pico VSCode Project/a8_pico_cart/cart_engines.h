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

// The XEX loader's feed (and a CAS's: CasBoot), both machines: page n at $D500-$D5FF after n is written to $D500
// (low) and $D501 (high): xex_base + (xex_list[n >> 1] << 9) + ((n & 1) << 8) (bigcart.h, "the feed": an XEX's in
// flash through the cached window, every read a hit; a CAS's in RAM). The page also to core 1 at $D501 (the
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
 * The trace (A8_LOG, atari_cart.h's vtrace_t): a traced access jumps to the
 * loop's end with its pins in k once the cycle's work is done (PHI2's low
 * half: no byte on the bus comes later for it), where VT pushes k into the
 * inter-core FIFO (one store; core 0 keeps the ring: atari_cart.c, vt_irq).
 * One place, and the window's pins go there alone (VT_HIDE): the loop's
 * paths to the bus are as short as before (inlined at each place, the
 * trace took registers they used and grew them). VT_NOTE: the header's seq
 * and mstd. Then every cycle into the raw ring (RAW, ~11 cycles: its slot
 * from this core's interpolator, no register): a cycle not the cart's (no
 * select at the sample) is held to PHI2's fall (CAPTURE_WRITE: the bus as
 * it was just before; a 400/800's one poll earlier, inside the write hold
 * time), where before the loop went back to the next cycle's wait at once.
 */
void __ram_deferred_func(ENGINE(emulate_video))() {
	RD4_LOW;
	RD5_HIGH;
	uint32_t pins, last, k;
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
				k = pins;
				if (__builtin_expect(addr == 7, 0))	// the marker, every second line ($D507, the field in A8-A12: a field one entry)
					VT((seq & 31) << 8 | 7 | VT_DATA | RW_GPIO_MASK);
				goto read;
			}
			else
			{	// atari is writing
				addr = pins & 0xFF;
				CAPTURE_WRITE(pins, last);
				k = last;
				if (addr == VID_REG_FIELD) {
					if (seq + 1 < vid_ready) {
						vid_seq = ++seq;
						f = f->next;
						win = f->win;
						__sev();
					}
					else
						vid_underruns++;
					VT_NOTE(seq, seq);
					f->t = timer_hw->timerawl;	// when this field starts, us
					lp = f->code;
					lp_last = lp + f->lines * VID_STRIDE;
					goto raw;	// (not traced: the next record's entry has the field, so a field played is one)
				}
				else if (addr == VID_REG_IMG)
					lp = lp_last = vid_img + (last >> 5 & VID_BLOCK);	// the data's bit 0 (GPIO 13): the page
				else if (addr == VID_REG_START) {
					// the data is the machine (VID_M_*), bit 7 set: seen. Core 0 makes fields of
					// its ANTIC's length once it has seen it; the start itself waits for the
					// first (the sign-in page's WAIT: the 6502 tries again a field later)
					vid_mstd = 0x80 | (last & DATA_GPIO_MASK) >> 13;
					VT_NOTE(mstd, 0x80 | (last & DATA_GPIO_MASK) >> 13);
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
				goto trace;		// every write but a field's, after its work
			}
		}
		else if (!(pins & S5_GPIO_MASK))
		{	// the window
			SET_DATA_MODE_OUT;
			addr = pins & ADDR_GPIO_MASK;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)(win[addr])) << 13);
			WAIT_PHI2_LOW();
			SET_DATA_MODE_IN;
			k = pins;
			goto window;
		}
		else if ((pins & (ADDR_GPIO_MASK | RW_GPIO_MASK)) == 0x140A && lp != lp_last)
			lp += VID_STRIDE;	// the 6502's WSYNC write: the next record
		if (!A8_LOG)
			continue;
		// not the cart's (the raw ring's): an XL/XE's pins to PHI2's fall, D0-D7 as they were just before; a
		// 400/800's (pass 2, ENGINE_NO_CARTS) as sampled, no D0-D7 (bit 31 says so): its CAPTURE_WRITE here
		// made its paths to the bus 6 cycles longer (GCC's registers), the XL/XE's none
#ifdef ENGINE_NO_CARTS
		k = pins | 1u << 31;
#else
		CAPTURE_WRITE(pins, k);
#endif
		goto raw;
window:	// the window's cycle, its pins in k alone (VT_HIDE: no other copy kept through the cycle), for the
		// trace: a write, or a read of the cart's header ($BFF0-$BFFF: the OS's, an XL's checksum, the
		// player's own at its start); not the player's code (its loops: thousands), nor ANTIC's
		VT_HIDE(k);
		if (__builtin_expect(k & RW_GPIO_MASK && (k & ADDR_GPIO_MASK) < (0xBFF0 & ADDR_GPIO_MASK), 1))
			goto read;
		k = (k & ~DATA_GPIO_MASK) | VT_DATA;
trace:
		VT(k);
		goto raw;
read:	// the cart drove the byte: it, in D0-D7's place
		k = (k & ~DATA_GPIO_MASK) | VT_DATA;
raw:	// every cycle (the raw ring: the dump shows the last 2,047, the mark took the oldest's slot)
		RAW(k);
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
