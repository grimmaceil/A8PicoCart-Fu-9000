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

static struct {
	struct gb_s gb;
	struct apu apu;
} *m;
_Static_assert(sizeof *m <= CV_HEAP || sizeof(void *) == 8, "the core's state in the heap");

// Two lines of the screen to three rows: A, a mix, B. The mix is each pair's mean; between two shades next to each other
// there is none, so it rounds up on every other pixel, down on the rest, the other way round on the next mix: the
// two terms at the end. A word is 16 pixels, as ANTIC reads them the leftmost in the first byte's top bits
static void lcd_draw_line(int l, const uint32_t *px)
{
	int y = cv.y0 + (3 * l + 1) / 2;
	uint32_t *d = (uint32_t *)cv_row(y);

	cv.col[y] = cv.col[y + 1] = 0x0E0A0400;
	for (int i = 0; i < 10; i++)
		d[i] = __builtin_bswap32(px[i]);
	if (l & 1) {
		const uint32_t *a = (const uint32_t *)cv_row(y - 2);
		uint32_t *mix = (uint32_t *)cv_row(y - 1), up = l & 2 ? 0x44444444 : 0x11111111;
		for (int i = 0; i < 10; i++) {
			uint32_t x = a[i] ^ d[i];
			mix[i] = (a[i] & d[i]) + (x >> 1 & 0x55555555) + (x & up);
		}
	}
}

static bool gb_frame(void)
{
	audio_frame();
	bool quit = cv_frame();
	audio_begin();
	return quit;
}

const char *gb_open(void *heap, uint8_t *ram, const uint16_t *list, uintptr_t base, uint32_t size)
{
	// $0147, the cartridge's type: MBC | 8 when it has RAM; 0xFF: none of these
	static const uint8_t type[0x1F] = {0, 1, 9, 9, 0xFF, 2, 2, 0xFF, 8, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 3, 11, 3, 11, 11,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 5, 13, 13, 5, 13, 13};
	const uint8_t *h = (const uint8_t *)(base + list[0] * 512);
	uint8_t sum = 0;

	if (size < 32768)
		return "GB: file too short";
	for (int i = 0x134; i < 0x14D; i++)
		sum -= h[i] + 1;
	if (sum != h[0x14D])
		return "GB: bad header checksum";
	if (h[0x143] == 0xC0)
		return "GB: for Game Boy Color only";
	if (h[0x147] >= sizeof type || type[h[0x147]] == 0xFF)
		return "GB: cartridge not supported";
	if (h[0x148] > 6)
		return "GB: over 2 MB";
	if (size != 32768u << h[0x148])
		return "GB: size not as its header says";
	uint8_t t = type[h[0x147]], banks = !(t & 8) || !h[0x149] ? 0 : h[0x149] < 3 ? 1 : 4;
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
	gb->mbc = t & 7, gb->ram_banks = banks, gb->rom_mask = (2 << h[0x148]) - 1;
	for (int i = 0; i < 256; i++)
		for (int b = 0; b < 8; b++)
			if (i >> b & 1)
				gb->spread[0][i] |= 1 << 2 * b, gb->spread[1][i] |= 1 << (14 - 2 * b);
	for (unsigned p = 64; p < 128; p++)		// video RAM; RAM and its echo, which ends at $FE00
		gb->mem[p].r = gb->mem[p].w = p < 80 ? (uintptr_t)gb->vram - 0x8000 : (uintptr_t)gb->wram - (p < 112 ? 0xC000 : 0xE000);
	gb->mem[127] = (struct piece){(uintptr_t)gb->oam - 0xFE00, 0};
	rom_map(gb, 0, 0), rom_map(gb, 1, 1);
	gb->mbc_reg[1] = gb->mbc == 5, gb->ram_key = 0xFE;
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
	return NULL;
}

void gb_main(void)
{
	cv.y0 = 12, cv.ny = 216;
	audio_begin();
	__gb_run(&m->gb);
}
