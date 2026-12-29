/**
 * The Game Boy core on the cart (cvideo.h's gb_open, gb_main): the game's header, the memory, the picture's rows, a
 * frame's end. The machine itself is peanut_gb.h: Peanut-GB, (c) 2018-2023 Mahyar Koshkouei, MIT,
 * https://github.com/deltabeard/Peanut-GB d0bcca7, modified, with parts after pico-gameboy (https://github.com/xrip/pico-gameboy) and
 * CrankBoy (https://github.com/CrankBoyHQ/crankboy-app); its sound is gb_apu.c. UPSTREAM.md: what came from where; LICENSE: every
 * notice. Design: docs/superpowers/specs/2026-12-23-gb-2600-design.md
 *
 * This file and gb_apu.c run wholly from RAM, their constants with them (.ov_gb, memmap_custom.ld): the flash's cache is
 * the game's. So no library call in a frame: no memset, no division
 */
#pragma GCC optimize ("no-tree-loop-distribute-patterns")		// no loop made a memset or memcpy: those are in flash
#include <stddef.h>
#include "cvideo.h"
#include "gb_apu.h"
#include "peanut_gb.h"

// A brightness k: white is luminance 2k + 6 and the greys come down with it, black stays. Its own dark and light grey, then seven pairs
// more that a made-up line may have; its own again where there aren't as many under its white (design section 4)
#define SETTINGS	5
static const uint8_t pairs[SETTINGS][8] = {
	{0x24, 0x24, 0x24, 0x24, 0x24, 0x24, 0x24, 0x24}, {0x26, 0x46, 0x24, 0x26, 0x26, 0x26, 0x26, 0x26},
	{0x26, 0x68, 0x46, 0x28, 0x48, 0x24, 0x26, 0x26}, {0x48, 0x6A, 0x8A, 0x4A, 0x68, 0x26, 0x46, 0x24},		// the start (the user, on a TV: the brightest is too bright)
	{0x4A, 0x6C, 0x6A, 0x4C, 0xAC, 0x48, 0x68, 0x24}};

static struct {
	struct gb_s gb;
	struct apu apu;
	// The made-up lines, two pixels at a time: by A's two codes << 4 | B's two, for each of the setting's eight pairs of greys
	uint32_t cost[256][4];		// what is wrong with the two, squares x 5: pair 0 in word 0's high half, 1 in its low half, 2 ...
	uint8_t mix[8][256];		// their codes: bits 3-0 on an even made-up line, 7-4 on an odd one
	uint32_t col[8];			// the pairs as cv.col has them
	uint8_t set;				// the brightness
	uint16_t battery;			// gb_battery's
	uint8_t lines;				// of the screen, drawn in this frame
} *m;
_Static_assert(sizeof *m <= CV_HEAP, "the core's state in the heap");		// (on the PC, with its longer pointers, too: the harnesses)

// The tables for m->set, 0.45 ms. A made-up pixel should be x, the mean of A's and B's luminance. It is the nearest of its line's
// four, at the distance's square; or the two around x by turns, at (middle - x)^2 + 0.6 (gap / 2)^2: that is less exactly where x is
// within a tenth of the gap of their middle. A = B counts four times: what stands still keeps its grey. (All luminances are even, so
// x is whole; the dearest pixel is 320, a line of them fits 16 bits)
static void greys(void)
{
	const uint8_t *g = pairs[m->set], top = 2 * m->set + 6;
	const uint8_t own[4] = {0, g[0] >> 4, g[0] & 15, top};

	for (int p = 0; p < 8; p++) {
		const uint8_t has[4] = {0, g[p] >> 4, g[p] & 15, top};
		uint16_t cost[16];
		uint8_t two[16];			// a pixel's code where x + the line's number is even, << 4 where it is odd; by A << 2 | B
		for (int i = 0; i < 16; i++) {
			int x = (own[i >> 2] + own[i & 3]) >> 1, lo = 3;
			while (has[lo] > x)
				lo--;
			int hi = lo + (has[lo] < x), half = (has[hi] - has[lo]) >> 1, off = has[lo] + half - x, far = off < 0 ? -off : off;
			if (5 * far < half)
				cost[i] = 5 * off * off + 3 * half * half;
			else {
				cost[i] = 5 * (half - far) * (half - far);
				if (off < 0)
					lo = hi;
				else
					hi = lo;
			}
			two[i] = lo | hi << 4;
			if (i >> 2 == (i & 3))
				cost[i] *= 4;
		}
		for (int i = 0; i < 256; i++) {
			int l = (i >> 4 & 12) | (i >> 2 & 3), r = (i >> 2 & 12) | (i & 3);		// the left pixel's A and B, the right one's
			m->cost[i][p >> 1] = m->cost[i][p >> 1] << 16 | (cost[l] + cost[r]);
			m->mix[p][i] = two[l] << 2 | two[r] >> 4 | (two[r] & 15) << 4;
		}
		m->col[p] = top << 24 | has[2] << 16 | has[1] << 8;
	}
}

// Line l to its row; after an odd one, B, the made-up line between it and A, in the greys that suit it best. A word is 16 pixels, as
// ANTIC reads them the leftmost in the first byte's top bits: so every four bits are two pixels, the left one at an even x
static void lcd_draw_line(int l, const uint32_t *px)
{
	int y = cv.y0 + (cv.ny == LCD_HEIGHT ? l : (3 * l + 1) / 2);
	uint32_t *d = (uint32_t *)cv_row(y);

	m->lines = l + 1;
	cv.col[y] = m->col[0];
	for (int i = 0; i < 10; i++)
		d[i] = __builtin_bswap32(px[i]);
	if (!(l & 1) || cv.ny == LCD_HEIGHT)
		return;

	const uint32_t *a = (const uint32_t *)cv_row(y - 2), (*cost)[4] = m->cost, even = 0xF0F0F0F0;
	uint32_t ab[20], c0 = 0, c1 = 0, c2 = 0, c3 = 0;
	for (int i = 0; i < 20; a++, d++) {		// A's and B's bits as the tables want them: of a word every other two pixels, then the rest
		ab[i++] = (*a & even) | (*d >> 4 & ~even);
		ab[i++] = (*a << 4 & even) | (*d & ~even);
	}
	const uint8_t *q = (const uint8_t *)ab;
	do {									// 23 cycles a turn, 80 turns
		const uint32_t *c = cost[*q++];
		c0 += c[0], c1 += c[1], c2 += c[2], c3 += c[3];
	} while (q != (const uint8_t *)(ab + 20));
	uint32_t sum[4] = {c0, c1, c2, c3}, best = -1;
	int p = 0;
	for (int i = 0; i < 8; i++) {			// (the first of equals: a line with A = B all along keeps the setting's own)
		uint32_t c = i & 1 ? sum[i >> 1] & 0xFFFF : sum[i >> 1] >> 16;
		if (c < best)
			best = c, p = i;
	}
	const uint8_t *t = m->mix[p];
	cv.col[y - 1] = m->col[p];
	d = (uint32_t *)cv_row(y - 1);
	for (int i = 0; i < 20; i += 2) {
		uint32_t v = ab[i], w = ab[i + 1];
		v = t[v & 0xFF] | t[v >> 8 & 0xFF] << 8 | t[v >> 16 & 0xFF] << 16 | (uint32_t)t[v >> 24] << 24;
		w = t[w & 0xFF] | t[w >> 8 & 0xFF] << 8 | t[w >> 16 & 0xFF] << 16 | (uint32_t)t[w >> 24] << 24;
		*d++ = l & 2 ? (v & even) | (w >> 4 & ~even) : (v << 4 & even) | (w & ~even);
	}
}

static const uint32_t white[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

static void size(void) { cv.y0 = set.gb_size ? 48 : 12, cv.ny = set.gb_size ? LCD_HEIGHT : 216; }
static bool gb_frame(void)
{
	while (m->lines < LCD_HEIGHT)			// the LCD is off, or went off: white, or the rows would show a picture three frames old
		lcd_draw_line(m->lines, white);
	m->lines = 0;
	audio_frame();
	bool quit = cv_frame();
	set.gb_size ^= cv.key == 0x17;				// Z: 1:1 in the middle and back
	unsigned l = set.gb_light + (cv.key == 0x0F) - (cv.key == 0x0E);		// = brighter, - darker
	if (l < SETTINGS)
		set.gb_light = l;
	if (m->set != set.gb_light)
		m->set = set.gb_light, greys();
	size();
	audio_begin();
	return quit;
}

// A multicart's game has the logo again, where the first one has it
static bool logo(const uint8_t *h, const uint8_t *g)
{
	for (int i = 0x104; i < 0x134; i++)
		if (h[i] != g[i])
			return false;
	return true;
}

const char *gb_open(void *heap, uint8_t *ram, const uint16_t *list, uintptr_t base, uint32_t size)
{
	// $0147, the cartridge's type: gb_s's mbc | 16 when it has RAM; 0xFF: none of these
	static const uint8_t type[0x1F] = {0, 1, 17, 17, 0xFF, 2, 2, 0xFF, 16, 16, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 3, 19, 3, 19, 19,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 5, 21, 21, 5, 21, 21};
	const uint8_t *h = (const uint8_t *)(base + list[0] * 512), *g;
	uint8_t sum = 0;

	if (size < 32768)
		return "GB: file too short";
	// An MMM01 starts in its last 32K, and that header counts: known by the logo there and its type, or MBC3's $11 (hhugboy, SameBoy)
	g = (const uint8_t *)(base + list[((size >> 15) - 1) * 64] * 512);
	bool mmm = size > 32768 && ((g[0x147] >= 0x0B && g[0x147] <= 0x0D) || g[0x147] == 0x11) && logo(h, g);
	if (mmm)
		h = g;
	for (int i = 0x134; i < 0x14D; i++)
		sum -= h[i] + 1;
	if (sum != h[0x14D])
		return "GB: bad header checksum";
	if (h[0x143] == 0xC0)
		return "GB: for Game Boy Color only";
	// No mapper and over 32K: Wisdom Tree's where $0148 says 32K (both sources) and the title is empty (mGBA) or theirs (Pan Docs;
	// "WISD"), else an MBC3 (SameBoy). M161: MBC3's $10 and "TETRIS S" (hhugboy)
	const uint32_t *n = (const uint32_t *)(h + 0x134);
	uint8_t c = h[0x147], t = mmm ? MMM01 | (c >> 1 == 6) << 4 : c == 0xFF ? HUC1 | 16 : c == 0xFE ? HUC3 | 16 :
		c == 0xC0 && h[0x14A] == 0xD1 ? WISDOM : !c && size > 32768 ? !h[0x148] && (!*n || *n == 0x44534957) ? WISDOM : 3 :
		c == 0x10 && n[0] == 0x52544554 && n[1] == 0x53205349 ? M161 : c < sizeof type ? type[c] : 0xFF;
	if (t == 0xFF)
		return "GB: cartridge not supported";
	// The file's own size counts (session.c: 2 MB at most). A header may say less, or nothing (over 8)
	if (size & (size - 1) || (h[0x148] < 9 && size >> 15 < 1u << h[0x148]))
		return "GB: size not as in its header";
	uint8_t banks = !(t & 16) || !h[0x149] ? 0 : h[0x149] < 3 ? 1 : 4;
	if (banks && h[0x149] > 3)
		return "GB: over 32K of cartridge RAM";

	m = heap;
	for (unsigned i = 0; i < sizeof *m; i++)
		((uint8_t *)m)[i] = 0;
	for (int i = 0; i < 32768; i++)
		ram[i] = 0xFF;

	struct gb_s *gb = &m->gb;
	gb->list = list, gb->base = base, gb->ram = ram;
	for (int i = 0; i < 128; i++)
		gb->ones[i] = 0xFFFFFFFF;
	gb->mbc = t & 15, gb->ram_banks = banks, gb->rom_mask = (size >> 14) - 1;
	// a battery: $03 $06 $09 $0D $0F $10 $13 $1B $1E, HuC3, HuC1; an MBC2's RAM is in its chip, 512 half bytes a byte each
	if (c > 0xFD || (c < 32 && 0x4809A248u >> c & 1))
		m->battery = gb->mbc == 2 ? 512 : banks * 8192;
	// 1 MB with the logo again in bank $10: an MBC1 is a multicart then (SameBoy)
	gb->mbc1_low = size == 1 << 20 && logo(h, (const uint8_t *)(base + list[0x10 * 32] * 512)) ? 0x0F : 0x1F;
	for (int i = 0; i < 256; i++)
		for (int b = 0; b < 8; b++)
			if (i >> b & 1)
				gb->spread[0][i] |= 1 << 2 * b, gb->spread[1][i] |= 1 << (14 - 2 * b);
	for (unsigned p = 64; p < 128; p++)		// video RAM; RAM and its echo, which ends at $FE00
		gb->mem[p].r = gb->mem[p].w = p < 80 ? (uintptr_t)gb->vram - 0x8000 : (uintptr_t)gb->wram - (p < 112 ? 0xC000 : 0xE000);
	gb->mem[127] = (struct piece){(uintptr_t)gb->oam - 0xFE00, 0};
	rom_map(gb, 0, -2 * mmm), rom_map(gb, 1, 1 - 2 * mmm);
	gb->mbc_reg[1] = 1, gb->ram_key = 0xFE;		// (0 is 1 but on MBC5, HuC1 and HuC3)
	if (gb->mbc == HUC1 || gb->mbc == HUC3)
		gb->mbc_reg[0] = 0x0A, gb->rtc_latched[0] = 0xC0;
	ram_map(gb, 0);

	// what the boot ROM leaves: the registers of a DMG
	gb->cpu_reg.a = 0x01, gb->cpu_reg.bc = 0x0013, gb->cpu_reg.de = 0x00D8, gb->cpu_reg.hl = 0x014D, gb->cpu_reg.sp = 0xFFFE;
	for (int i = 160; i < 256; i++)
		gb->oam[i] = 0xFF;
	for (int i = 0; i < 0x80; i++)
		gb->io[i] = 0xFF;			// (a register that isn't there reads so)
	static const uint8_t io[][2] = {{IO_JOYP, 0xCF}, {IO_SB, 0}, {IO_SC, 0x7E}, {IO_TIMA, 0}, {IO_TMA, 0}, {IO_TAC, 0xF8}, {IO_IF, 0xE1},
		{IO_LCDC, 0x91}, {IO_STAT, 0x85}, {IO_SCY, 0}, {IO_SCX, 0}, {IO_LY, 0}, {IO_LYC, 0}, {IO_BGP, 0xFC}, {IO_WY, 0}, {IO_WX, 0}};
	for (unsigned i = 0; i < sizeof io / 2; i++)
		gb->io[io[i][0]] = io[i][1];
	gb->div0 = -0xABCC, gb->lcd_ev = LCD_LINE_CYCLES;
	audio_init(&m->apu);
	m->set = set.gb_light, greys();
	return NULL;
}

uint32_t gb_battery(void) { return m->battery; }

void gb_main(void)
{
	size();
	lcd_draw_line(0, white);			// (LY is 0 already when the boot ROM is done: the first frame starts with line 1)
	audio_begin();
	__gb_run(&m->gb);
}
