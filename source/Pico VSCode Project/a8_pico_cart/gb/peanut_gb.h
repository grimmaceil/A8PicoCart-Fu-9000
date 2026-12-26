/**
 * MIT License
 *
 * Copyright (c) 2018-2023 Mahyar Koshkouei
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 *
 * Please note that at least two parts of source code within this project was
 * taken from the SameBoy project at https://github.com/LIJI32/SameBoy/ which at
 * the time of this writing is released under the MIT License. Occurrences of
 * this code is marked as being taken from SameBoy with a comment.
 * SameBoy, and code marked as being taken from SameBoy,
 * is Copyright (c) 2015-2019 Lior Halphon.
 *
 * Peanut-GB, https://github.com/deltabeard/Peanut-GB, commit d0bcca7, modified
 * 2026 for A8PicoCart: a Cortex-M0+ at 250 MHz, the game read in place from
 * flash, the picture for ANTIC's mode E. UPSTREAM.md lists what changed. Parts
 * follow more projects, MIT too (LICENSE has their notices):
 *   SameBoy, (c) 2015-2019 Lior Halphon, https://github.com/LIJI32/SameBoy: DAA,
 *     by way of Peanut-GB
 *   pico-gameboy, (c) 2023 Ilya Maslennikov, ef43fce,
 *     https://github.com/xrip/pico-gameboy: a line's first ten sprites, their
 *     priority over the background, the window's latch, the VBlank interrupt's delay
 *   CrankBoy, (c) 2024-2025 CrankBoy contributors, 2023-2024 Risolvi Productions,
 *     2023 Paul Sorensen, ca3a78e, https://github.com/CrankBoyHQ/crankboy-app:
 *     the line by table lookup, the covered sprite pixels, the batch
 */

#ifndef PEANUT_GB_H
#define PEANUT_GB_H

#include <stdbool.h>
#include <stdint.h>

/* Interrupts: IF's and IE's bits, their vectors $40 + 8 * the bit's number */
#define VBLANK_INTR		0x01
#define LCDC_INTR		0x02
#define TIMER_INTR		0x04
#define SERIAL_INTR		0x08
#define ANY_INTR		0x1F

/* Times in clocks of 4,194,304 Hz: 4 a machine cycle, 456 a line, 154 lines a frame */
#define SERIAL_CYCLES		4096		/* a byte at 8,192 bits a second */
#define RTC_CYCLES		4194304
#define LCD_LINE_CYCLES		456
#define LCD_VERT_LINES		154
#define LCD_HEIGHT		144
#define LCD_FRAME_CYCLES	(LCD_LINE_CYCLES * LCD_VERT_LINES)
#define LCD_MODE2_CYCLES	80		/* OAM scan */
#define LCD_MODE3_CYCLES	172		/* drawing, at its shortest (the console's sprites and window lengthen it) */
#define LCD_MODE0_CYCLES	(LCD_LINE_CYCLES - LCD_MODE2_CYCLES - LCD_MODE3_CYCLES)		/* HBlank */
/* pico-gameboy's: LY is 144 for a while before the interrupt, or a loop that waits for it with the interrupt on (RoboCop
   2's: 32 clocks a turn, before it switches the LCD off) never sees it. On the console it comes with STAT's for that line and
   goes first: so no other is taken while it is due (__gb_run) */
#define VBLANK_IRQ_DELAY	32

/* I/O registers, $FF00 + */
#define IO_JOYP	0x00
#define IO_SB	0x01
#define IO_SC	0x02
#define IO_DIV	0x04
#define IO_TIMA	0x05
#define IO_TMA	0x06
#define IO_TAC	0x07
#define IO_IF	0x0F
#define IO_NR10	0x10
#define IO_LCDC	0x40
#define IO_STAT	0x41
#define IO_SCY	0x42
#define IO_SCX	0x43
#define IO_LY	0x44
#define IO_LYC	0x45
#define IO_DMA	0x46
#define IO_BGP	0x47
#define IO_OBP0	0x48
#define IO_OBP1	0x49
#define IO_WY	0x4A
#define IO_WX	0x4B
#define HRAM	0x80
#define IO_IE	0xFF

#define SERIAL_SC_ON		0x81		/* a byte under way, by our clock: without a cable the only one that comes */
#define TAC_ENABLE		0x04
#define STAT_LYC_COINC		0x04
#define STAT_MODE		0x03
#define LCDC_ENABLE		0x80
#define LCDC_WINDOW_MAP		0x40
#define LCDC_WINDOW_ENABLE	0x20
#define LCDC_TILE_SELECT	0x10
#define LCDC_BG_MAP		0x08
#define LCDC_OBJ_SIZE		0x04
#define LCDC_OBJ_ENABLE		0x02
#define LCDC_BG_ENABLE		0x01
#define OBJ_PRIORITY		0x80
#define OBJ_FLIP_Y		0x40
#define OBJ_FLIP_X		0x20
#define OBJ_PALETTE		0x10

/* gb_s's mbc: 0 (no mapper), 1, 2, 3 and 5 are the MBC of that number, then these. mbc & 3 == 3: registers can be at $A000 */
enum { MMM01 = 4, WISDOM = 6, HUC1, M161, HUC3 = 11 };

/* r8's order: a CB opcode's register n (B C D E H L (HL) A) is r8[n ^ 1], m the place where (HL)'s byte is worked on */
struct cpu_registers_s
{
	union {
		uint8_t r8[8];
		struct { uint8_t c, b, e, d, l, h, a, m; };
		struct { uint16_t bc, de, hl; };
	};
	uint16_t sp;
};

/* 512 bytes of the address space, both less their address: byte a is read at r + a, written at w + a. w 0: a write does
   more than store, or nothing (ROM, cartridge RAM absent or switched off, MBC2's, the clock's registers, $FE00 on) */
struct piece { uintptr_t r, w; };

#ifdef GB_MACHINE
/* The music player's gbs/ (gbs.c) puts a machine of its own round the processor below: struct gb_s with what the opcodes use, __gb_read,
   __gb_write, gb_next, which gives the clocks to run until it is asked again, 0 or less to come back, and gb_page, which finds a piece whose
   r is 0 */
#include GB_MACHINE
#else

/* The first 31 bytes are in a Thumb byte load's reach, the first 124 in a word load's: so the registers come first, mem
   starts below 124 */
struct gb_s
{
	struct cpu_registers_s cpu_reg;

	bool ime, halt;
	bool quit;			/* cv_frame returned 1 */
	bool lcd_blank;			/* the LCD was just switched on: nothing shows until the next frame */
	bool stat_line;			/* a STAT interrupt's condition holds */
	bool vblank;			/* line 144 has begun, its interrupt is yet to come */
	bool wy_hit;			/* LY was WY with the window on, in this frame */
	uint8_t window_clear;		/* the window's own line */

	/* Time. The processor runs from event to event: ev is the next one's time, left what remains until then, so now is
	   ev - left at any instruction and nothing else is counted. What has a clock of its own keeps a time: DIV's when it
	   was 0, TIMA's when it will overflow. (32 bits turn over every 17 minutes: only differences are used) */
	int32_t left;
	uint32_t ev, lcd_ev, tima_ev, serial_ev, div0;
	uint32_t frame0;		/* the last frame's end (VBlank): the sound counts from there */
	uint32_t rtc0;			/* the cartridge clock's last second */

	/* The cartridge: which (above); its four registers as written (RAM enable, bank, RAM bank or high bank, mode; HuC1's
	   and HuC3's select is in the last, their first stays $0A: no RAM enable), MBC5's bank bit 8, MBC1's bank bits that are
	   wired ($1F, a multicart's $0F); what is mapped */
	uint8_t mbc, mbc_reg[4], mbc_hi, mbc1_low;
	uint8_t ram_banks;		/* 8K each: 0, 1, 4 */
	uint8_t ram_key;
	uint16_t rom_mask, rom_bank[2];
	/* seconds, minutes, hours, days, days' bit 8 | stop << 6 | carry << 7. HuC1 and HuC3 have in latched what is read of the
	   infrared, HuC3's answer, its access address, its command */
	uint8_t rtc_real[5], rtc_latched[5];

	/* the last: $0000 again after $FFFF. PC is cut to 16 bits only by jumps and between batches; the one at $0100 comes first */
	struct piece mem[129];

	const uint16_t *list;		/* the file's sectors and its flash (cvideo.h) */
	uintptr_t base;
	uint8_t *ram;
	uint32_t ones[128];		/* what $A000-$BFFF reads without RAM, or with it switched off: $FF */
	uint32_t rtc[128];		/* ... and with a register of the clock there: its latched value, all over */
	uint16_t spread[2][256];	/* a tile's byte, a bit in every second place; [1] mirrored */
	uint8_t vram[0x2000], wram[0x2000];
	uint8_t oam[0x100];		/* $FE00, the last 96 bytes $FF */
	uint8_t io[0x100];		/* $FF00: I/O, HRAM, IE. Right after oam: one piece of mem */
	uint8_t huc3[8];		/* the first of the 256 half bytes in HuC3's clock chip: the time's */
};

/* The glue's (gb_core.c). Line l of the screen: 160 pixels in 10 words, the leftmost in the top bits, 3 - shade */
static void lcd_draw_line(int l, const uint32_t *px);
static bool gb_frame(void);			/* a frame is over; true: quit */

/* ---------------------------------------------------------------- the cartridge */

/* ROM bank n into $0000 (half 0) or $4000 (1): 32 sectors through the file's list, ~350 cycles */
static void rom_map(struct gb_s *gb, int half, unsigned n)
{
	const uint16_t *l = gb->list + ((n & gb->rom_mask) << 5);

	gb->rom_bank[half] = n;
	for(unsigned p = half * 32, e = p + 32; p < e; p++)
		gb->mem[p].r = gb->base + *l++ * 512 - p * 512;
	gb->mem[128].r = gb->mem[0].r - 0x10000;
}

/* $A000-$BFFF by the MBC's registers: RAM bank n, or MBC3's clock register (8-12; HuC1's and HuC3's: mbc_write). Many
   games switch their RAM on and off around every access: that is the 16 pieces alone */
static void ram_map(struct gb_s *gb, unsigned n)
{
	uintptr_t page = (uintptr_t)gb->ones, flat = 0;

	if((gb->mbc_reg[0] & 0x0F) != 0x0A && gb->mbc)
		n = 0xFF;				/* off */
	if(n == gb->ram_key)
		return;
	gb->ram_key = n;
	if(n == 0xFF)
		;
	else if(gb->mbc == 2)				/* its 512 half bytes, over and over */
		page = (uintptr_t)gb->ram;
	else if((gb->mbc & 3) == 3 && n >= 8) {
		if(n < 13) {
			uint32_t v = gb->rtc_latched[n - 8] * 0x01010101u;
			page = (uintptr_t)gb->rtc;
			if(v != gb->rtc[0])
				for(int i = 0; i < 128; i++)
					gb->rtc[i] = v;
		}
	} else if(gb->ram_banks)
		flat = (uintptr_t)gb->ram + (n & (gb->ram_banks - 1)) * 0x2000 - 0xA000;
	for(unsigned p = 80; p < 96; p++)
		gb->mem[p].r = flat ? flat : page - p * 512, gb->mem[p].w = flat;
}

/* The seconds since the clock was last looked at: once a frame, and when the game takes or sets the time */
static void rtc_tick(struct gb_s *gb, uint32_t now)
{
	static const uint8_t bits[3] = {63, 63, 31}, full[3] = {60, 60, 24};
	uint8_t *r = gb->rtc_real;
	int i;

	if(r[4] & 0x40)
		gb->rtc0 = now;
	for(; now - gb->rtc0 >= RTC_CYCLES; gb->rtc0 += RTC_CYCLES) {
		/* (a value past its last, as a game can write, runs to the end of its bits and carries nothing) */
		for(i = 0; i < 3 && (r[i] = (r[i] + 1) & bits[i]) == full[i]; i++)
			r[i] = 0;
		if(i == 3 && !++r[3])
			r[4] = (r[4] | r[4] << 7) ^ 1;	/* day 512: the carry stays until written */
	}
}

/* A write below $8000 */
static void mbc_write(struct gb_s *gb, uint32_t a, uint8_t v, uint32_t now)
{
	uint8_t *r = gb->mbc_reg;
	unsigned n = a >> 13, bank, hi;

	switch(gb->mbc) {
	case 1:
		r[n] = v;
		/* A multicart (MBC1M: Pan Docs, mooneye) has bank bit 4 from $4000's register: its games are 256K. All five
		   bits still say whether the bank is 0 */
		bank = r[1] & 0x1F ? r[1] & gb->mbc1_low : 1, hi = r[2] & 3;
		bank |= hi * (gb->mbc1_low + 1);
		if(!(r[3] & 1))				/* mode 0: the two high bits are $4000's alone */
			hi = 0;
		if(hi * (gb->mbc1_low + 1) != gb->rom_bank[0])
			rom_map(gb, 0, hi * (gb->mbc1_low + 1));
		ram_map(gb, hi);
		break;
	case 2:
		if(n > 1)
			return;
		r[a >> 8 & 1] = v;
		ram_map(gb, 0);
		bank = r[1] & 0x0F ? r[1] & 0x0F : 1;
		break;
	case 3:
		if(n == 3 && v == 1 && !r[3]) {		/* 0, then 1: takes the time */
			rtc_tick(gb, now);
			for(int i = 0; i < 5; i++)
				gb->rtc_latched[i] = gb->rtc_real[i];
			gb->ram_key = 0xFE;
		}
		r[n] = v;
		ram_map(gb, r[2] & 0x0F);
		bank = r[1] & 0x7F ? r[1] & 0x7F : 1;
		break;
	case 5:
		if(a >> 12 == 3)
			gb->mbc_hi = v & 1;
		else
			r[n] = v;
		ram_map(gb, r[2] & 0x0F);
		bank = gb->mbc_hi << 8 | r[1];
		break;
	case MMM01: {				/* Pan Docs: an MBC1 in the part of the ROM that a menu gave it */
		/* What holds: once a game is mapped (bit 6 of $0000's) all that isn't an MBC1's; before it too, the RAM bank's
		   bits by $0000's bits 4-5, the ROM bank's but the lowest by $6000's 1-5, the mode by $4000's bit 6 */
		unsigned held = (r[0] & 0x40 ? 0x7E7C6070 >> n * 8 : 0)
			| (n == 1 ? r[3] >> 1 & 0x1E : n == 2 ? r[0] >> 4 & 3 : n ? r[2] >> 6 & 1 : 0);
		r[n] = (r[n] & held) | (v & ~held);
		if(!(r[0] & 0x40))
			return;				/* the last 32K (gb_open) and no RAM, whatever is written */
		/* $0000 has the bits that are held and 0 for the rest, $4000 all and never 0 in the rest. The ROM bank's bits 5-6
		   are $2000's, the RAM bank is $4000's; $6000's bit 6 has them change places. (The bits above, for more than 2 MB
		   and 32K of RAM, aren't looked at) */
		unsigned mask = r[3] >> 1 & 0x1E, mid = r[1] >> 5 & 3, two = r[2] & 3, base = r[3] & 1 ? two : two & r[0] >> 4;
		bool swap = r[3] & 0x40;
		hi = (swap ? base : mid) << 5 | (r[1] & mask);
		bank = (swap ? two : mid) << 5 | (r[1] & 0x1F) | !(r[1] & 0x1F & ~mask);
		if(hi != gb->rom_bank[0])
			rom_map(gb, 0, hi);
		ram_map(gb, swap ? mid : base);
		break;
	}
	case HUC1: case HUC3:			/* Pan Docs. $6000's does nothing; bank 0 can be at $4000 */
		if(n == 3)
			return;
		r[n ? n : 3] = v;
		n = r[3] & 0x0F, hi = r[2] & 3;
		/* $E: the infrared, dark. The rest is HuC1's RAM; HuC3's is $A, 0 read only (4: another key for ram_map), $C the
		   clock's answer, others $FF: that is $D's "ready" too */
		ram_map(gb, n == 0x0E ? 8 : gb->mbc == HUC1 || n == 0x0A ? hi : !n ? hi | 4 : n == 0x0C ? 9 : 15);
		if(gb->ram_key & 4)
			for(unsigned p = 80; p < 96; p++)
				gb->mem[p].w = 0;
		bank = r[1];
		break;
	case M161:				/* Pan Docs: 32K by the value, once until the power goes */
		if(r[0])
			return;
		r[0] = 1, a = v;		/* fall through */
	case WISDOM:				/* Pan Docs: 32K by the address, whatever the value */
		rom_map(gb, 0, a << 1);
		bank = a << 1 | 1;
		break;
	default:
		return;
	}
	if(bank != gb->rom_bank[1])
		rom_map(gb, 1, bank);
}

/* ---------------------------------------------------------------- the LCD, a line at a time */

/* 16 pixels of 2 bits through a palette register's value (4 of 2 bits): each colour bit alone, and both, turn the first
   entry into another. No table to make again when a game changes the palette every line */
static inline __attribute__((always_inline)) uint32_t shade(uint32_t px, uint32_t pal)
{
	uint32_t lo = px & 0x55555555, hi = px >> 1 & 0x55555555;

	return (pal & 3) * 0x55555555 ^ lo * ((pal ^ pal >> 2) & 3) ^ hi * ((pal ^ pal >> 4) & 3)
		^ (lo & hi) * ((pal ^ pal >> 2 ^ pal >> 4 ^ pal >> 6) & 3);
}

/* A row of tiles into line's words from pixel p on (16 is the screen's first), up to word end: row y of the map at
   vram + map, from its column col on. What is left of p stays */
static inline __attribute__((always_inline)) void tiles(struct gb_s *gb, uint32_t *line, unsigned p, unsigned end,
	unsigned map, unsigned y, unsigned col)
{
	const uint8_t *m = gb->vram + map + (y >> 3) * 32;
	/* numbers from $8000, or signed from $9000: the same with bit 7 turned, from $8800 */
	unsigned flip = gb->io[IO_LCDC] & LCDC_TILE_SELECT ? 0 : 0x80, sh = (p & 15) * 2;
	const uint8_t *t = gb->vram + flip * 16 + (y & 7) * 2;
	const uint16_t *s = gb->spread[0];
	uint32_t *d = line + (p >> 4), *e = line + end;
	uint32_t keep = *d & ~(0xFFFFFFFF >> sh);

	while(d < e) {
		uint32_t w = 0;
		for(int i = 0; i < 2; i++) {
			unsigned b = *(const uint16_t *)(t + (m[col] ^ flip) * 16);
			w = w << 16 | s[b & 0xFF] | s[b >> 8] << 1;
			col = (col + 1) & 31;
		}
		*d++ = keep | w >> sh;
		keep = w << 1 << (31 - sh);
	}
}

static void __gb_draw_line(struct gb_s *gb)
{
	const uint8_t *io = gb->io;
	unsigned lcdc = io[IO_LCDC], ly = io[IO_LY], win = 12 * 16;
	/* word 0: what lies up to 16 pixels left of the screen; 1-10 the screen; 11: right of it */
	uint32_t bg[12], px[12], done[12];

	/* The window: from the line where LY was WY on, for the rest of the frame, WX - 7 its left edge */
	if(lcdc & LCDC_WINDOW_ENABLE) {
		if(ly == io[IO_WY])
			gb->wy_hit = true;
		if(gb->wy_hit && io[IO_WX] <= 166)
			win = io[IO_WX] + 9;
	}
	if(lcdc & LCDC_BG_ENABLE) {
		unsigned y = (ly + io[IO_SCY]) & 0xFF;
		bg[0] = 0;
		tiles(gb, bg, 16 - (io[IO_SCX] & 7), win < 176 ? (win + 15) >> 4 : 11,
			lcdc & LCDC_BG_MAP ? 0x1C00 : 0x1800, y, io[IO_SCX] >> 3);
		if(win < 176)
			tiles(gb, bg, win, 11, lcdc & LCDC_WINDOW_MAP ? 0x1C00 : 0x1800, gb->window_clear++, 0);
	} else			/* no background and no window: colour 0 */
		for(int i = 1; i < 11; i++)
			bg[i] = 0;
	for(int i = 1; i < 11; i++)
		px[i] = shade(bg[i], ~io[IO_BGP]);

	if(lcdc & LCDC_OBJ_ENABLE) {
		/* The first ten on the line in OAM's order, wherever they are across; of those the leftmost has priority, then
		   OAM's order again: sorted by X << 8 | their place. Drawn from the front: a pixel taken is taken, even by one that
		   then hides behind the background */
		unsigned h = lcdc & LCDC_OBJ_SIZE ? 16 : 8, n = 0, spr[10];
		for(unsigned o = 0; o < 160 && n < 10; o += 4) {
			if((ly + 16 - gb->oam[o]) >= h)
				continue;
			unsigned k = gb->oam[o + 1] << 8 | o, i = n++;
			for(; i && spr[i - 1] > k; i--)
				spr[i] = spr[i - 1];
			spr[i] = k;
		}
		if(n)
			for(int i = 0; i < 12; i++)
				done[i] = 0;
		for(unsigned i = 0; i < n; i++) {
			unsigned x = spr[i] >> 8;
			if(x - 1 >= 167)
				continue;
			const uint8_t *o = gb->oam + (spr[i] & 0xFF);
			unsigned y = ly + 16 - o[0], sh = ((x + 8) & 15) * 2;
			if(o[3] & OBJ_FLIP_Y)
				y = h - 1 - y;
			unsigned b = *(const uint16_t *)(gb->vram + (o[2] & ~(h >> 4)) * 16 + y * 2);
			const uint16_t *s = gb->spread[o[3] & OBJ_FLIP_X ? 1 : 0];
			uint32_t c = (uint32_t)(s[b & 0xFF] | s[b >> 8] << 1) << 16, m = (c | c >> 1) & 0x55555555;
			m |= m << 1;			/* where it has a colour */
			c = shade(c, ~io[o[3] & OBJ_PALETTE ? IO_OBP1 : IO_OBP0]);
			for(unsigned w = (x + 8) >> 4, mw = m >> sh, cw = c >> sh;; w++, mw = m << 1 << (31 - sh), cw = c << 1 << (31 - sh)) {
				uint32_t v = mw & ~done[w];
				done[w] |= mw;
				if(o[3] & OBJ_PRIORITY) {	/* only over the background's colour 0 */
					uint32_t z = (bg[w] | bg[w] >> 1) & 0x55555555;
					v &= ~(z | z << 1);
				}
				px[w] ^= (px[w] ^ cw) & v;
				if(sh <= 16 || w > (x + 8) >> 4)
					break;
			}
		}
	}
	lcd_draw_line(ly, px + 1);
}

/* ---------------------------------------------------------------- what runs beside the processor */

/* STAT's mode and its LY = LYC bit; the interrupt, when an enabled condition starts to hold and none did */
static void stat_set(struct gb_s *gb, unsigned mode)
{
	uint8_t *io = gb->io;
	unsigned s = (io[IO_STAT] & 0xF8) | mode | (io[IO_LY] == io[IO_LYC] ? STAT_LYC_COINC : 0);
	bool line = s & ((8 << mode & 0x38) | (s & STAT_LYC_COINC) << 4);

	io[IO_STAT] = s;
	if(line && !gb->stat_line)
		io[IO_IF] |= LCDC_INTR;
	gb->stat_line = line;
}

/* TIMA counts when DIV's 16 bits pass a multiple of its period, 1 << tac_shift clocks. What is kept is when it will
   overflow: TIMA from that, and that from TIMA */
static const uint8_t tac_shift[4] = {10, 4, 6, 8};

static uint8_t tima_get(struct gb_s *gb, uint32_t now)
{
	unsigned tac = gb->io[IO_TAC], sh = tac_shift[tac & 3];

	return tac & TAC_ENABLE ? -((gb->tima_ev - now + (1 << sh) - 1) >> sh) : gb->io[IO_TIMA];
}

static void tima_set(struct gb_s *gb, uint32_t now, uint8_t v)
{
	unsigned sh = tac_shift[gb->io[IO_TAC] & 3];

	gb->io[IO_TIMA] = v;
	gb->tima_ev = now - ((now - gb->div0) & ((1 << sh) - 1)) + ((256 - v) << sh);
}

/* The LCD's event, due at lcd_ev: a line's next mode; or a frame's end while it is off */
static void lcd_event(struct gb_s *gb)
{
	uint8_t *io = gb->io;
	uint32_t t = gb->lcd_ev, next = LCD_LINE_CYCLES;
	unsigned mode = io[IO_STAT] & STAT_MODE;
	bool frame = false;

	if(!(io[IO_LCDC] & LCDC_ENABLE))
		frame = true, next = LCD_FRAME_CYCLES;
	else if(mode == 2) {
		if(!gb->lcd_blank)
			__gb_draw_line(gb);
		stat_set(gb, 3);
		next = LCD_MODE3_CYCLES;
	} else if(mode == 3) {
		stat_set(gb, 0);
		next = LCD_MODE0_CYCLES;
	} else if(gb->vblank) {
		gb->vblank = false;
		io[IO_IF] |= VBLANK_INTR;
		next = LCD_LINE_CYCLES - VBLANK_IRQ_DELAY;
	} else {
		if(++io[IO_LY] == LCD_VERT_LINES)
			io[IO_LY] = gb->window_clear = gb->wy_hit = 0;
		if(io[IO_LY] < LCD_HEIGHT) {
			stat_set(gb, 2);
			next = LCD_MODE2_CYCLES;
		} else {
			stat_set(gb, 1);
			if(io[IO_LY] == LCD_HEIGHT) {
				gb->vblank = frame = true;
				gb->lcd_blank = false;
				next = VBLANK_IRQ_DELAY;
			}
		}
	}
	gb->lcd_ev = t + next;
	if(frame) {
		gb->quit = gb_frame();
		gb->frame0 = t;
		rtc_tick(gb, t);
	}
}

/* All that is due by now */
static void events(struct gb_s *gb, uint32_t now)
{
	uint8_t *io = gb->io;

	while((int32_t)(now - gb->lcd_ev) >= 0 && !gb->quit)
		lcd_event(gb);
	while(io[IO_TAC] & TAC_ENABLE && (int32_t)(now - gb->tima_ev) >= 0) {
		io[IO_IF] |= TIMER_INTR;
		gb->tima_ev += (256 - io[IO_TMA]) << tac_shift[io[IO_TAC] & 3];
	}
	if((io[IO_SC] & SERIAL_SC_ON) == SERIAL_SC_ON && (int32_t)(now - gb->serial_ev) >= 0) {
		io[IO_SB] = 0xFF;			/* nobody there: ones */
		io[IO_SC] &= ~0x80;
		io[IO_IF] |= SERIAL_INTR;
	}
}

/* The batch ends with this instruction: what it did can change the next event, or raise an interrupt */
static void batch_end(struct gb_s *gb)
{
	gb->ev -= gb->left, gb->left = 0;
}

/* ---------------------------------------------------------------- the accesses that aren't plain memory */

/* $FF00-$FFFF. An instruction's access is in its last machine cycle, left already counts the whole instruction: 4 clocks
   before that is the time it sees */
static uint8_t __gb_read(struct gb_s *gb, uint32_t a)
{
	uint8_t *io = gb->io, r = a;
	uint32_t now = gb->ev - gb->left - 4;
	unsigned v;

	if(r >= HRAM)
		return io[r];
	if(gb->left <= -4)
		events(gb, now), batch_end(gb);
	switch(r) {
	case IO_JOYP:					/* 0 is down; a row is read where its bit is 0 */
		v = io[r];
		if(!(v & 0x10))
			v &= ~(cv.pad >> 4);
		if(!(v & 0x20))
			v &= ~(cv.pad & 0x0F);
		return v;
	case IO_DIV:
		return (now - gb->div0) >> 8;
	case IO_TIMA:
		return tima_get(gb, now);
	}
	return r >= IO_NR10 && r < IO_LCDC ? audio_read(now - gb->frame0, r) : io[r];
}

static void __gb_write(struct gb_s *gb, uint32_t a, uint8_t v)
{
	uint8_t *io = gb->io, r = a, t;
	uint32_t now = gb->ev - gb->left - 4;

	if(a >= 0xFF80) {
		io[r] = v;
		if(r == IO_IE)
			batch_end(gb);
		return;
	}
	if(a < 0x8000) {
		mbc_write(gb, a, v, now);
		return;
	}
	if(a < 0xC000) {
		if(gb->mbc == 2 && gb->ram_key != 0xFF)
			gb->ram[a & 511] = v | 0xF0;
		else if(gb->mbc == 3 && gb->ram_key - 8u < 5) {
			static const uint8_t bits[5] = {0x3F, 0x3F, 0x1F, 0xFF, 0xC1};
			rtc_tick(gb, now);
			gb->rtc_real[gb->ram_key - 8] = v & bits[gb->ram_key - 8];
			if(gb->ram_key == 8)
				gb->rtc0 = now;
		} else if(gb->mbc == HUC3) {		/* Pan Docs: $B takes a command, $D with bit 0 clear has it done */
			uint8_t *l = gb->rtc_latched, x = l[3] & 0x0F, got = 1;
			if((gb->mbc_reg[3] & 0x0F) == 0x0B)
				l[3] = v, l[1] = 0x80 | (v & 0x70) | (l[1] & 0x0F);
			else if((gb->mbc_reg[3] & 0x0F) == 0x0D && !(v & 1)) {
				/* The clock stands still: the time is what the game wrote to $00-$06, so 6's 0 and 1, that take and set it, have
				   nothing to do. The rest of its memory (the alarm, the tone) isn't kept and reads 0. 6's 2 must say 1, "ready",
				   or no game starts */
				switch(l[3] >> 4 & 7) {
				case 1: got = l[2] < 8 ? gb->huc3[l[2]] : 0, l[2]++; break;
				case 3: if(l[2] < 8) gb->huc3[l[2]] = x; l[2]++; break;
				case 4: l[2] = (l[2] & 0xF0) | x; break;
				case 5: l[2] = (l[2] & 0x0F) | x << 4; break;
				}
				l[1] = (l[1] & 0xF0) | got;
			}
		}
		return;
	}
	if(a < 0xFF00) {
		if(r < 160)
			gb->oam[r] = v;
		return;
	}
	if(gb->left <= -4)
		events(gb, now), batch_end(gb);
	if(r >= IO_NR10 && r < IO_LCDC) {
		audio_write(now - gb->frame0, r, v);
		return;
	}
	switch(r) {
	case IO_JOYP:
		io[r] = v | 0xCF;
		return;
	case IO_SB: case IO_TMA: case IO_SCY: case IO_SCX: case IO_BGP: case IO_OBP0: case IO_OBP1: case IO_WY: case IO_WX:
		io[r] = v;
		return;
	case IO_SC:
		io[r] = v | 0x7E;
		gb->serial_ev = now + SERIAL_CYCLES;
		break;
	case IO_DIV:
		t = tima_get(gb, now);
		gb->div0 = now;
		tima_set(gb, now, t);
		break;
	case IO_TIMA:
		tima_set(gb, now, v);
		break;
	case IO_TAC:
		t = tima_get(gb, now);
		io[r] = v | 0xF8;
		tima_set(gb, now, t);
		break;
	case IO_IF:
		io[r] = v | 0xE0;
		break;
	case IO_LCDC:
		t = io[r] ^ v;
		io[r] = v;
		if(!(t & LCDC_ENABLE))
			return;
		/* on or off: LY 0, mode 0. Off, the frames go on in time; on, it starts with a line without its modes */
		io[IO_LY] = gb->window_clear = gb->wy_hit = gb->vblank = 0;
		/* LYC isn't looked at while it is off: STAT's bit and the interrupt's condition stay as they were. On, it is at once, and
		   it alone, as no HBlank has begun: so by mode 3, which has no interrupt */
		if(v & LCDC_ENABLE)
			stat_set(gb, 3);
		io[IO_STAT] &= ~STAT_MODE;
		gb->lcd_blank = true;
		gb->lcd_ev = v & LCDC_ENABLE ? now + LCD_LINE_CYCLES : gb->frame0 + LCD_FRAME_CYCLES;
		break;
	case IO_STAT:
		io[r] = (v & 0x78) | (io[r] & 0x87);
		goto stat;
	case IO_LYC:
		io[r] = v;
stat:		if(io[IO_LCDC] & LCDC_ENABLE)
			stat_set(gb, io[IO_STAT] & STAT_MODE);
		break;
	case IO_DMA: {					/* 160 bytes of one piece, at once */
		const uint32_t *s = (const uint32_t *)(gb->mem[v >> 1].r + (v << 8));
		io[r] = v;
		for(int i = 0; i < 40; i++)
			((uint32_t *)gb->oam)[i] = s[i];
		return;
	}
	default:
		return;
	}
	batch_end(gb);
}

#endif
/* ---------------------------------------------------------------- the processor */

/* The flags in one word, the last result and what made it, not worked out until asked for (a game asks for Z or C now and
   then, for N and H almost never):
     bits 0-7    the result: Z when it is 0
     bit 8       C
     bits 16-23  the operands, exclusive or: H is bit 4 of that and the result
     bit 24      N */
#define FN		(1u << 24)
#define FC		(1u << 8)
#define Z		(!(uint8_t)fl)
#define CY		(fl >> 8 & 1)
#define SAME(x)		((x) | (x) << 16)		/* H 0 */

static uint8_t flags_get(uint32_t fl)
{
	return Z << 7 | (fl >> 24 & 1) << 6 | ((fl >> 16 ^ fl) & 0x10) << 1 | CY << 4;
}

static uint32_t flags_set(uint32_t f)
{
	return (f & 0x80 ? 0 : 1) | (f & 0x10) << 4 | (f & 0x20) << 15 | (f & 0x40) << 18;
}

#define R		gb->cpu_reg
#define T(n)		left -= (n);
#ifdef GB_MACHINE
#define MEM(a)		({ uint32_t m_ = (a); uintptr_t r_ = gb->mem[m_ >> 9].r; \
				if(__builtin_expect(!r_, 0)) { SLOW(r_ = gb_page(gb, m_)) } *(const uint8_t *)(r_ + m_); })
#else
#define MEM(a)		(*(const uint8_t *)(gb->mem[(a) >> 9].r + (a)))
#endif
#define IMM8()		({ uint32_t a_ = pc++; MEM(a_); })
#define IMM16()		({ uint32_t l_ = IMM8(); l_ | IMM8() << 8; })
#define SLOW(x)		gb->left = left; x; left = gb->left;
#define RD(a)		({ uint32_t a_ = (a), v_; \
				if(__builtin_expect(a_ >> 8 == 0xFF, 0)) { SLOW(v_ = __gb_read(gb, a_)) } else v_ = MEM(a_); v_; })
#define WR(a, v)	do { uint32_t a_ = (a), v_ = (v); uintptr_t w_ = gb->mem[a_ >> 9].w; \
				if(w_) *(uint8_t *)(w_ + a_) = v_; else { SLOW(__gb_write(gb, a_, v_)) } } while(0)
#define PUSH(v)		do { uint32_t p_ = (v), s_ = R.sp = R.sp - 2; WR(s_ + 1, p_ >> 8); WR(s_, p_); } while(0)
#define POP()		({ uint32_t s_ = R.sp; R.sp = s_ + 2; MEM(s_) | MEM(s_ + 1) << 8; })

#define ADD(v, cy)	{ uint32_t v_ = (v), t_ = R.a + v_ + (cy); fl = t_ | (R.a ^ v_) << 16; R.a = t_; }
#define SUB(v, cy)	{ uint32_t v_ = (v), t_ = R.a - v_ - (cy); fl = (t_ & 0x1FF) | (R.a ^ v_) << 16 | FN; R.a = t_; }
#define ADDA(v)		ADD(v, 0)
#define ADCA(v)		ADD(v, CY)
#define SUBA(v)		SUB(v, 0)
#define SBCA(v)		SUB(v, CY)
#define ANDA(v)		{ uint32_t t_ = R.a & (v); fl = t_ | (t_ ^ 0x10) << 16; R.a = t_; }
#define XORA(v)		{ uint32_t t_ = R.a ^ (v); fl = SAME(t_); R.a = t_; }
#define ORA(v)		{ uint32_t t_ = R.a | (v); fl = SAME(t_); R.a = t_; }
#define CPA(v)		{ uint32_t v_ = (v), t_ = R.a - v_; fl = (t_ & 0x1FF) | (R.a ^ v_) << 16 | FN; }
#define INC(r)		{ uint32_t v_ = (r), t_ = (v_ + 1) & 0xFF; fl = (fl & FC) | t_ | (v_ ^ 1) << 16; r = t_; }
#define DEC(r)		{ uint32_t v_ = (r), t_ = (v_ - 1) & 0xFF; fl = (fl & FC) | t_ | (v_ ^ 1) << 16 | FN; r = t_; }
#define ADDHL(v)	{ uint32_t v_ = (v), t_ = R.hl + v_; \
				fl = (SAME(fl & 0xFF) ^ ((R.hl ^ v_ ^ t_) & 0x1000) << 8) | (t_ & 0x10000) >> 8; R.hl = t_; }
#define ADDSP()		({ uint32_t v_ = IMM8(), s_ = R.sp, t_ = (s_ & 0xFF) + v_; \
				fl = 1 | (t_ & FC) | ((s_ ^ v_ ^ t_) & 0x10) << 16; s_ + (int8_t)v_; })
#define JR(c)		{ if(c) { uint32_t v_ = IMM8(); pc = (uint16_t)(pc + (int8_t)v_); T(4) } else pc++; }
#define JP(c)		{ if(c) { pc = IMM16(); T(4) } else pc += 2; }
#define CALL(c)		{ if(c) { uint32_t v_ = IMM16(); PUSH(pc); pc = v_; T(12) } else pc += 2; }
#define RET(c)		{ if(c) { pc = POP(); T(12) } }

/* An opcode's row: its operand B C D E H L (HL) A */
#define ROW_LD(op, r) \
	case op:     T(4) r = R.b; break; \
	case op + 1: T(4) r = R.c; break; \
	case op + 2: T(4) r = R.d; break; \
	case op + 3: T(4) r = R.e; break; \
	case op + 4: T(4) r = R.h; break; \
	case op + 5: T(4) r = R.l; break; \
	case op + 6: T(8) r = RD(R.hl); break; \
	case op + 7: T(4) r = R.a; break;
#define ROW(op, DO) \
	case op:     T(4) DO(R.b) break; \
	case op + 1: T(4) DO(R.c) break; \
	case op + 2: T(4) DO(R.d) break; \
	case op + 3: T(4) DO(R.e) break; \
	case op + 4: T(4) DO(R.h) break; \
	case op + 5: T(4) DO(R.l) break; \
	case op + 6: T(8) DO(RD(R.hl)) break; \
	case op + 7: T(4) DO(R.a) break;

/* The machine until cv_frame says quit. PC, the flags and the clocks left stay in registers */
static void __gb_run(struct gb_s *gb)
{
#ifdef GB_MACHINE
	uint32_t pc = gb->pc, fl = gb->fl;
	int32_t left = 0;

	for(;;) {
		gb->left = left, left = gb_next(gb);
		if(left <= 0) {
			gb->pc = pc, gb->fl = fl;
			return;
		}
#else
	uint32_t pc = 0x0100, fl = flags_set(0xB0);
	int32_t left = 0;

	for(;;) {
		uint8_t *io = gb->io;
		uint32_t now = gb->ev - left, ev, i;

		events(gb, now);
		if(gb->quit)
			return;
		i = io[IO_IF] & io[IO_IE] & ANY_INTR;
		if(__builtin_expect(i, 0) && !(gb->vblank && io[IO_IE] & VBLANK_INTR)) {		/* (VBLANK_IRQ_DELAY) */
			gb->halt = false;
			if(gb->ime) {
				uint32_t v = 0x40;
				gb->ime = false;
				io[IO_IF] ^= i & -i;		/* the lowest bit's */
				for(; !(i & 1); i >>= 1)
					v += 8;
				PUSH(pc);
				pc = v, now += 20;
			}
		}
		ev = gb->lcd_ev;
		if(io[IO_TAC] & TAC_ENABLE && (int32_t)(gb->tima_ev - ev) < 0)
			ev = gb->tima_ev;
		if((io[IO_SC] & SERIAL_SC_ON) == SERIAL_SC_ON && (int32_t)(gb->serial_ev - ev) < 0)
			ev = gb->serial_ev;
		gb->ev = ev, left = ev - now;
		if(gb->halt) {					/* on to the event */
			left = 0;
			continue;
		}
#endif

		do switch((uint8_t)IMM8()) {
		case 0x00: T(4) break;
		case 0x01: T(12) R.bc = IMM16(); break;
		case 0x02: T(8) WR(R.bc, R.a); break;
		case 0x03: T(8) R.bc++; break;
		case 0x04: T(4) INC(R.b) break;
		case 0x05: T(4) DEC(R.b) break;
		case 0x06: T(8) R.b = IMM8(); break;
		case 0x07: T(4) R.a = R.a << 1 | R.a >> 7; fl = 1 | (R.a & 1) << 8; break;		/* RLCA */
		case 0x08: { T(20) uint32_t a = IMM16(); WR(a, R.sp); WR((uint16_t)(a + 1), R.sp >> 8); break; }
		case 0x09: T(8) ADDHL(R.bc) break;
		case 0x0A: T(8) R.a = RD(R.bc); break;
		case 0x0B: T(8) R.bc--; break;
		case 0x0C: T(4) INC(R.c) break;
		case 0x0D: T(4) DEC(R.c) break;
		case 0x0E: T(8) R.c = IMM8(); break;
		case 0x0F: T(4) fl = 1 | (R.a & 1) << 8; R.a = R.a >> 1 | R.a << 7; break;		/* RRCA */
		case 0x10: T(4) break;					/* STOP: as a NOP */
		case 0x11: T(12) R.de = IMM16(); break;
		case 0x12: T(8) WR(R.de, R.a); break;
		case 0x13: T(8) R.de++; break;
		case 0x14: T(4) INC(R.d) break;
		case 0x15: T(4) DEC(R.d) break;
		case 0x16: T(8) R.d = IMM8(); break;
		case 0x17: { T(4) uint32_t t = R.a << 1 | CY; fl = 1 | (t & FC); R.a = t; break; }	/* RLA */
		case 0x18: T(8) JR(1) break;
		case 0x19: T(8) ADDHL(R.de) break;
		case 0x1A: T(8) R.a = RD(R.de); break;
		case 0x1B: T(8) R.de--; break;
		case 0x1C: T(4) INC(R.e) break;
		case 0x1D: T(4) DEC(R.e) break;
		case 0x1E: T(8) R.e = IMM8(); break;
		case 0x1F: { T(4) uint32_t t = R.a | (fl & FC); fl = 1 | (t & 1) << 8; R.a = t >> 1; break; }	/* RRA */
		case 0x20: T(8) JR(!Z) break;
		case 0x21: T(12) R.hl = IMM16(); break;
		case 0x22: T(8) WR(R.hl, R.a); R.hl++; break;
		case 0x23: T(8) R.hl++; break;
		case 0x24: T(4) INC(R.h) break;
		case 0x25: T(4) DEC(R.h) break;
		case 0x26: T(8) R.h = IMM8(); break;
		case 0x27: {						/* DAA: from SameBoy */
			T(4)
			uint32_t f = flags_get(fl), a = R.a;
			if(f & 0x40) {
				if(f & 0x20)
					a = (a - 0x06) & 0xFF;
				if(f & 0x10)
					a -= 0x60;
			} else {
				if(f & 0x20 || (a & 0x0F) > 9)
					a += 0x06;
				if(f & 0x10 || a > 0x9F)
					a += 0x60;
			}
			R.a = a;
			fl = SAME((uint32_t)R.a) | ((a & 0x100) | (fl & (FC | FN)));
			break;
		}
		case 0x28: T(8) JR(Z) break;
		case 0x29: T(8) ADDHL(R.hl) break;
		case 0x2A: T(8) R.a = RD(R.hl); R.hl++; break;
		case 0x2B: T(8) R.hl--; break;
		case 0x2C: T(4) INC(R.l) break;
		case 0x2D: T(4) DEC(R.l) break;
		case 0x2E: T(8) R.l = IMM8(); break;
		case 0x2F: T(4) R.a = ~R.a; fl = (fl & 0x1FF) | ((fl & 0xFF) ^ 0x10) << 16 | FN; break;		/* CPL */
		case 0x30: T(8) JR(!CY) break;
		case 0x31: T(12) R.sp = IMM16(); break;
		case 0x32: T(8) WR(R.hl, R.a); R.hl--; break;
		case 0x33: T(8) R.sp++; break;
		case 0x34: T(8) R.m = RD(R.hl); INC(R.m) T(4) WR(R.hl, R.m); break;
		case 0x35: T(8) R.m = RD(R.hl); DEC(R.m) T(4) WR(R.hl, R.m); break;
		case 0x36: T(12) WR(R.hl, IMM8()); break;
		case 0x37: T(4) fl = SAME(fl & 0xFF) | FC; break;	/* SCF */
		case 0x38: T(8) JR(CY) break;
		case 0x39: T(8) ADDHL(R.sp) break;
		case 0x3A: T(8) R.a = RD(R.hl); R.hl--; break;
		case 0x3B: T(8) R.sp--; break;
		case 0x3C: T(4) INC(R.a) break;
		case 0x3D: T(4) DEC(R.a) break;
		case 0x3E: T(8) R.a = IMM8(); break;
		case 0x3F: T(4) fl = SAME(fl & 0xFF) | (~fl & FC); break;	/* CCF */
		ROW_LD(0x40, R.b)
		ROW_LD(0x48, R.c)
		ROW_LD(0x50, R.d)
		ROW_LD(0x58, R.e)
		ROW_LD(0x60, R.h)
		ROW_LD(0x68, R.l)
		case 0x70: T(8) WR(R.hl, R.b); break;
		case 0x71: T(8) WR(R.hl, R.c); break;
		case 0x72: T(8) WR(R.hl, R.d); break;
		case 0x73: T(8) WR(R.hl, R.e); break;
		case 0x74: T(8) WR(R.hl, R.h); break;
		case 0x75: T(8) WR(R.hl, R.l); break;
		case 0x76: T(4) gb->halt = true; gb->ev -= left; left = 0; break;
		case 0x77: T(8) WR(R.hl, R.a); break;
		ROW_LD(0x78, R.a)
		ROW(0x80, ADDA)
		ROW(0x88, ADCA)
		ROW(0x90, SUBA)
		ROW(0x98, SBCA)
		ROW(0xA0, ANDA)
		ROW(0xA8, XORA)
		ROW(0xB0, ORA)
		ROW(0xB8, CPA)
		case 0xC0: T(8) RET(!Z) break;
		case 0xC1: T(12) R.bc = POP(); break;
		case 0xC2: T(12) JP(!Z) break;
		case 0xC3: T(12) JP(1) break;
		case 0xC4: T(12) CALL(!Z) break;
		case 0xC5: T(16) PUSH(R.bc); break;
		case 0xC6: T(8) ADDA(IMM8()) break;
		case 0xC8: T(8) RET(Z) break;
		case 0xC9: T(16) pc = POP(); break;
		case 0xCA: T(12) JP(Z) break;
		case 0xCB: {
			uint32_t op = IMM8(), v, b = op >> 3 & 7;
			uint8_t *r = &R.r8[(op & 7) ^ 1];
			T(8)
			if((op & 7) == 6) {
				T(4)
				R.m = RD(R.hl);
			}
			v = *r;
			switch(op >> 6) {
			case 0:
				switch(b) {				/* the new C into bit 8 */
				case 0: v = v << 1 | v >> 7; fl = (v & 1) << 8; break;		/* RLC */
				case 1: v |= v << 8; v = (v >> 1 & 0xFF) | (v & 1) << 8; fl = v & FC; break;	/* RRC */
				case 2: v = v << 1 | CY; fl = v & FC; break;			/* RL */
				case 3: v |= fl & FC; fl = (v & 1) << 8; v >>= 1; break;	/* RR */
				case 4: v <<= 1; fl = v & FC; break;				/* SLA */
				case 5: fl = (v & 1) << 8; v = v >> 1 | (v & 0x80); break;	/* SRA */
				case 6: v = v << 4 | v >> 4; fl = 0; break;			/* SWAP */
				case 7: fl = (v & 1) << 8; v >>= 1; break;			/* SRL */
				}
				v &= 0xFF;
				fl |= SAME(v);
				break;
			case 1:						/* BIT: H 1 */
				fl = (fl & FC) | (v >> b & 1) | 0x10 << 16;
				continue;
			case 2: v &= ~(1 << b); break;			/* RES */
			case 3: v |= 1 << b; break;			/* SET */
			}
			*r = v;
			if((op & 7) == 6) {
				T(4)
				WR(R.hl, v);
			}
			break;
		}
		case 0xCC: T(12) CALL(Z) break;
		case 0xCD: T(12) CALL(1) break;
		case 0xCE: T(8) ADCA(IMM8()) break;
		case 0xD0: T(8) RET(!CY) break;
		case 0xD1: T(12) R.de = POP(); break;
		case 0xD2: T(12) JP(!CY) break;
		case 0xD4: T(12) CALL(!CY) break;
		case 0xD5: T(16) PUSH(R.de); break;
		case 0xD6: T(8) SUBA(IMM8()) break;
		case 0xD8: T(8) RET(CY) break;
		case 0xD9: T(16) pc = POP(); gb->ime = true; gb->ev -= left; left = 0; break;	/* RETI */
		case 0xDA: T(12) JP(CY) break;
		case 0xDC: T(12) CALL(CY) break;
		case 0xDE: T(8) SBCA(IMM8()) break;
		case 0xE0: T(12) WR(0xFF00 | IMM8(), R.a); break;
		case 0xE1: T(12) R.hl = POP(); break;
		case 0xE2: T(8) WR(0xFF00 | R.c, R.a); break;
		case 0xE5: T(16) PUSH(R.hl); break;
		case 0xE6: T(8) ANDA(IMM8()) break;
		case 0xE8: T(16) R.sp = ADDSP(); break;
		case 0xE9: T(4) pc = R.hl; break;
		case 0xEA: T(16) WR(IMM16(), R.a); break;
		case 0xEE: T(8) XORA(IMM8()) break;
		case 0xF0: T(12) R.a = RD(0xFF00 | IMM8()); break;
		case 0xF1: { T(12) uint32_t v = POP(); R.a = v >> 8; fl = flags_set(v); break; }
		case 0xF2: T(8) R.a = RD(0xFF00 | R.c); break;
		case 0xF3: T(4) gb->ime = false; break;
		case 0xF5: T(16) PUSH(R.a << 8 | flags_get(fl)); break;
		case 0xF6: T(8) ORA(IMM8()) break;
		case 0xF8: T(12) R.hl = ADDSP(); break;
		case 0xF9: T(8) R.sp = R.hl; break;
		case 0xFA: T(16) R.a = RD(IMM16()); break;
		case 0xFB:						/* EI: one more instruction, then the batch ends */
			T(4)
			if(!gb->ime)
				gb->ime = true, gb->ev += 1 - left, left = 1;
			break;
		case 0xFE: T(8) CPA(IMM8()) break;
		case 0xC7: case 0xCF: case 0xD7: case 0xDF: case 0xE7: case 0xEF: case 0xF7: case 0xFF:		/* RST */
			T(16) { uint32_t v = MEM(pc - 1) & 0x38; PUSH(pc); pc = v; } break;
		case 0xD3: case 0xDB: case 0xDD: case 0xE3: case 0xE4: case 0xEB: case 0xEC: case 0xED: case 0xF4: case 0xFC: case 0xFD:
			T(4) pc--; gb->ime = false; break;	/* no such opcode: the processor locks up, the rest runs on */
		} while(left > 0);
		pc = (uint16_t)pc;
	}
}

#endif
