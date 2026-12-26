/**
 * gbs.c's machine round the processor of gb/peanut_gb.h, which includes this for the Game Boy's own (GB_MACHINE): what a tune's program sees. No
 * LCD, no interrupts: a program of 9 bytes calls the tune's init, then its play after each HALT, and HALT, the tune's own too, waits for the next
 * play call's time. The registers read as Game_Music_Emu has them, but what a program waits for (LY, STAT, DIV) moves.
 *   $0000-$01FF  the same 512 bytes as $FE00: 00-3F the RSTs, JP load + n each, HALT behind it; 40 the program
 *   $0200-$7FFF  the ROM, by pieces of 512 bytes, each read from the file when it is first touched, into the pool: a tune's player and what it
 *                plays are 10K or so, in however many banks. (In place in the flash they can't stay: the file's sectors never line up with the
 *                pieces, the header is 112 bytes and the load address free. Whole banks don't do: a player that is called 256 times a second
 *                goes through three, and one is 1.9 ms to read)
 *   $8000-$9FFF  no video RAM: reads the RAM behind it, writes go nowhere; $A000-$DFFF RAM, $E000-$FDFF its echo
 */
struct gb_s {
	struct cpu_registers_s cpu_reg;
	bool ime, halt;				// (ime: the processor's, nothing here asks for it)
	uint8_t bank, next, loads;	// at $4000; the pool's piece that goes next, the oldest; pieces read in this field
	int32_t left;				// the time is ev - left, clocks of 4,194,304 Hz
	uint32_t ev, start, end;	// (32 bits turn over every 17 minutes: only differences are used) the field's first clock, the next one's
	uint32_t due, period;		// the next play call's, from one to the next
	uint32_t pc, fl;			// between two fields
	struct piece mem[129];		// (r 0: not known yet, gb_page)
	uint16_t rom[GBS_POOL];		// which of the ROM's pieces it is
	uint8_t where[130 * 32];	// where in the pool a piece of the ROM is, + 1; 0: not there (2 MB, music.h's most, loaded at $7FFF: 130 banks)
	uint8_t io[768];			// $0000-$01FF: 0 but for gbs_song's jumps, as other players have it (a driver with an empty pattern reads there); from 256 on $FE00-$FFFF
};

// The piece at a, below $8000: from the pool, or read into it, its bytes at the file's own distance from a word's start: 128 words, 0.06 ms
static __attribute__((noinline)) uintptr_t gb_page(struct gb_s *gb, uint32_t a)
{
	int k = (a >> 9) + (a < 0x4000 ? 0 : gb->bank * 32 - 32), at = k * 512 - gbs.load + 112, from, to, i = gb->where[k] - 1;
	uint8_t *d = gbs.mem + (-gbs.load & 3);
	if (i < 0) {
		i = gb->next, gb->next = i + 1 < GBS_POOL ? i + 1 : 0;
		int old = gb->rom[i];
		if (gb->where[old] == i + 1) {
			gb->where[old] = 0;
			if (old < 32 || old >> 5 == gb->bank)
				gb->mem[old < 32 ? old : 32 + (old & 31)].r = 0;
		}
		gb->rom[i] = k, gb->where[k] = i + 1;
		from = at > 112 ? 0 : at < 112 - 512 ? 512 : 112 - at, to = (int)mu.size - at;		// (outside the file: 0)
		to = to > 512 ? 512 : to < from ? from : to;
		memset(d + i * 512, 0, 512), mu_read(d + i * 512 + from, at + from, to - from);
		if (++gb->loads > 40)		// 2.5 ms: the processor stands still till the next field
			gb->ev = gb->end, gb->left = 0;
	}
	return gb->mem[a >> 9].r = (uintptr_t)d + i * 512 - (a & ~511);
}
static void rom_map(struct gb_s *gb, unsigned n)
{
	n &= gbs.mask, n += !n;
	if (n <= gbs.last && n != gb->bank) {
		gb->bank = n;
		for (int p = 32; p < 64; p++)
			gb->mem[p].r = 0;
	}
}
static void play_rate(struct gb_s *gb)
{
	static const uint8_t shift[4] = {10, 4, 6, 8};
	const uint8_t *io = gb->io + 512;
	gb->period = gbs.tac & TAC_ENABLE ? (uint32_t)(256 - io[IO_TMA]) << shift[io[IO_TAC] & 3] >> (gbs.tac >> 7) : LCD_FRAME_CYCLES;
}

// (an access is in its instruction's last machine cycle, which left has counted already)
static uint8_t __gb_read(struct gb_s *gb, uint32_t a)		// $FF00-$FFFF
{
	uint32_t now = gb->ev - gb->left - 4;
	uint8_t r = a;
	if (r >= IO_NR10 && r < IO_LCDC)
		return audio_read(now - gb->start, r);
	return r == IO_DIV ? now >> 8 : r == IO_LY ? now / LCD_LINE_CYCLES % LCD_VERT_LINES : r == IO_STAT ? now >> 7 & 3 : gb->io[256 + (a & 511)];
}
static void __gb_write(struct gb_s *gb, uint32_t a, uint8_t v)		// what has no w
{
	uint8_t *p = gb->io + 256 + (a & 511), r = a;
	if (a < 0x8000) {
		if (a >> 13 == 1 && (a < 0x3000 || v))		// (MBC5 has bank bit 8 at $3000, and a game writes its 0)
			rom_map(gb, v);
	} else if (a < 0xFF00)
		;
	else if (r >= HRAM)
		*p = v;
	else if (r >= IO_NR10 && r < IO_LCDC)
		audio_write(gb->ev - gb->left - 4 - gb->start, r, v);
	else {
		*p = r == IO_TMA || r == IO_TAC ? v : r ? 0xFF : 0;
		play_rate(gb);
	}
}

static int32_t gb_next(struct gb_s *gb)		// peanut_gb.h's: a batch is over, or HALT ended it
{
	uint32_t now = gb->ev - gb->left;
	if (gb->halt) {
		if ((int32_t)(gb->due - gb->end) >= 0)
			now = gb->end;
		else {
			if ((int32_t)(gb->due - now) > 0)
				now = gb->due;
			gb->halt = false, gb->due += gb->period;
		}
	}
	int32_t left = gb->end - now;
	gb->ev = left > 0 ? gb->end : now;
	return left;
}
