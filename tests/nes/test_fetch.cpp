// What the picture and the time do to a board, through the real core (linked as test_rmw.cpp; made-up iNES files, no game's):
//  the latches of MMC2 and MMC4 (mappers 9, 10): 4K graphics banks 0-3, every tile of bank k colour k; tiles $FD and $FE in a row of
//  the name table and as sprites switch the banks after themselves, on their lines (their NESdev pages: the switching tile in
//  the old bank; the 34th tile of a line; MMC2's $0000 latch by a tile's top row alone);
//  the counters of RAMBO-1, H3001 and FME-7 (64, 65, 69): the NMI handler starts one, the IRQ handler turns the background white:
//  from the line the beam is on by then, by the chip's 113 2/3 cycles a line. RAMBO-1's scan line clock: as MMC3's
//  (test_irq.cpp), the latch ORed with 1, and the interrupt 4 of the 6502's cycles after MMC3's (its page: Klax writes $2006 by it, just past
//  dot 256's count of the rows; at once that write comes before it, and a line in eight is wrong);
//  sprite 0's hit on mapper 71 (Fire Hawk): the name table picked on a line of the picture is the one the sprite then meets; the frame's length
// Usage: test_fetch (exit 0: PASS)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "nes/nes.h"

typedef std::vector<uint8_t> code;
static uint8_t img[16 + 32768 + 131072];
static uint16_t list[NES_SECTORS], pic[240][256];
static int frames, latch, hit, hits[8];	// hits: a frame's line of sprite 0's hit, as the program saw it ($20)
static uint32_t at[8];						// the 6502's cycle at each frame's end
static uint8_t oam[256];
void nes_line(int y, const uint16_t *px) { memcpy(pic[y], px, 512); if (nes_ram[0x20] && !hits[frames]) hits[frames] = y; }
void nes_line2(int, const uint16_t *) {}
void nes_sound(int) {}
int nes_frame(uint8_t pad[2], int)
{
	pad[0] = pad[1] = 0;
	at[frames] = nes_now(), nes_ram[0x20] = 0;
	if (hit) {										// tile 0: its last row alone; tile 1: whole; $2000's page tile 0, $2400's tile 1
		memcpy(nes_oam, oam, 256), NS.od = 1, memset(nes_vram, 0, 32), nes_vram[7] = 0xFF, memset(nes_vram + 16, 0xFF, 8);
		memset(nes_vram + 0x2000, 0, 0x3C0), memset(nes_vram + 0x2400, 1, 0x3C0);
	}
	if (latch) {
		memcpy(nes_oam, oam, 256), NS.od = 1;
		for (int i = 0; i < 0x800; i++) nes_vram[0x2000 + i] = 0;
		uint8_t *nt = nes_vram + 0x2000 + 32 * 10;		// row 10 of $2000 (lines 80-87): $FD at 5, $FE at 12, $FD at 20
		nt[5] = 0xFD, nt[12] = 0xFE, nt[20] = 0xFD;
		nes_vram[0x2000 + 5] = 0xFD;								// row 0: $FD, in the 8 lines over the Atari's 224
		nt += 64, nt[5] = 0xFD, nt[12] = 0xFE, nt[20] = 0xFD, nt[0x401] = 0xFE;	// row 12: and $FE at 1 of $2400, the line's 34th
	}
	return ++frames == 8;
}

// a file of mapper m (71: graphics RAM), main at $E000, the NMI's handler at $E200, the IRQ's at $E300
static void run(int m, const code &main, const code &nmi, const code &irq)
{
	memset(img, 0xEA, 16 + 32768), memset(img, 0, 16);
	unsigned len = m == 71 ? 16 + 32768 : sizeof img;
	memcpy(img, "NES\x1A\x02\x10", 6), img[5] = m == 71 ? 0 : 16, img[6] = m << 4 | 1, img[7] = m & 0xF0;
	for (unsigned i = 0; i < 131072; i++)				// (1K bank 4k + n and 4K bank k: colour k & 3)
		img[16 + 32768 + i] = i >> 12 & (i & 8 ? 2 : 1) ? 0xFF : 0;
	uint8_t *e = img + 16 + 0x6000;
	memcpy(e, main.data(), main.size()), memcpy(e + 0x200, nmi.data(), nmi.size()), memcpy(e + 0x300, irq.data(), irq.size());
	memcpy(e + 0x1FFA, "\x00\xE2\x00\xE0\x00\xE3", 6);
	for (unsigned k = 0; k < (sizeof img + 511) / 512; k++) list[k] = k;
	frames = 0;
	if (nes_check(img, len) || nes_start(img, list, (uintptr_t)img))
		printf("FAIL test_fetch: mapper %d's made-up file refused\n", m), exit(1);
	nes_main();
}
static void st(code &c, unsigned a, unsigned v) { c.insert(c.end(), {0xA9, (uint8_t)v, 0x8D, (uint8_t)a, (uint8_t)(a >> 8)}); }	// LDA #v, STA a: 6 cycles

int main()
{
	static const uint8_t pal[4] = {0x0F, 0x00, 0x10, 0x30};			// colour k's
	int fails = 0;
	code setup = {0x78, 0xA2, 0xFF, 0x9A};							// SEI, LDX #$FF, TXS; the frame counter's IRQ, on at power-up, off; the palettes, the scroll 0
	st(setup, 0x4017, 0x40);
	for (int s = 0; s < 32; s += 16)
		for (int k = 0; k < 4; k++) st(setup, 0x2006, 0x3F), st(setup, 0x2006, s + k), st(setup, 0x2007, pal[k]);
	st(setup, 0x2006, 0), st(setup, 0x2006, 0), st(setup, 0x2005, 0), st(setup, 0x2005, 0);

	auto lum = [&](int y, int x) { for (int k = 0; k < 4; k++) if ((pic[y][x] & 15) == nes_grey[pal[k]]) return k; return -1; };
	for (int m = 9; m < 11; m++) {
		code c = setup;
		st(c, 0xB000, 1), st(c, 0xC000, 2), st(c, 0xD000, 1), st(c, 0xE000, 2);
		st(c, 0x2000, 0x10), st(c, 0x2001, 0x1E);					// the background's tiles at $1000, the sprites' at $0000, both shown
		c.insert(c.end(), {0x4C, (uint8_t)c.size(), (uint8_t)(0xE0 + (c.size() >> 8))});
		// sprites, x 8: tile 0; the triggers: $FD at 1 (over the Atari's lines, where Punch-Out has its own), $FE at 45 and 53, $FD at 50
		// (that order), again $FE at 100
		static const uint8_t sp[][4] = {{0, 0xFD, 0, 200}, {44, 0xFE, 0, 200}, {52, 0xFE, 0, 200}, {49, 0xFD, 0, 200}, {99, 0xFE, 0, 200}, {119, 0xFD, 0x80, 200}, {120, 0xFE, 0x80, 210},
			{39, 0, 0, 8}, {47, 0, 0, 8}, {55, 0, 0, 8}, {63, 0, 0, 8}, {94, 0, 0, 8}, {102, 0, 0, 8}, {116, 0, 0, 8}, {124, 0, 0, 8}};
		memset(oam, 0xFF, 256), memcpy(oam, sp, sizeof sp);
		latch = 1, run(m, c, {0x40}, {0x40}), latch = 0;
		// the background: colour 1 after $FD, 2 after $FE, each with the tile itself before
		auto bg = [&](const char *what, int y, int first) {
			int bad = -1;
			for (int t = 3; t < 32; t++)							// (tiles 1 and 2: the sprites are there)
				if (t < 25 || t > 27) { int w = t <= 5 ? first : t <= 12 ? 1 : t <= 20 ? 2 : 1; if (lum(y, 8 * t + 4) != w && bad < 0) bad = t; }
			if (bad >= 0) printf("FAIL test_fetch: mapper %d, %s, line %d: tile %d of the row is colour %d\n", m, what, y, bad, lum(y, 8 * bad + 4)), fails++;
		};
		auto flat = [&](int y, int w) { for (int t = 3; t < 25; t++) if (lum(y, 8 * t + 4) != w) { printf("FAIL test_fetch: mapper %d, line %d, tile %d not colour %d ($FD in row 0)\n", m, y, t, w), fails++; return; } };
		flat(8, 1), flat(79, 1);
		for (int y = 80; y < 88; y++) bg("$FD at 5, $FE at 12, $FD at 20", y, 1);
		bg("$FE the line's 34th: row 12's first line", 96, 1);
		for (int y = 97; y < 104; y++) bg("$FE the line's 34th", y, 2);
		// the sprites: x 8, by line. MMC2: $FD's top row on 50, $FE's on 53; MMC4: each on all its 8, $FD the later of the two
		for (int y = 40; y < 71; y++) {
			int w = y < 45 ? 1 : y < 50 ? 2 : m == 9 ? y < 53 ? 1 : 2 : y < 58 ? 1 : 2, k = lum(y, 12);
			if (k != w) printf("FAIL test_fetch: mapper %d, the sprites on line %d colour %d, not %d\n", m, y, k, w), fails++;
		}
		for (int y = 95; y < 111; y++)								// (100: $FE again; still 2)
			if (lum(y, 12) != 2) printf("FAIL test_fetch: mapper %d, the sprites on line %d colour %d\n", m, y, lum(y, 12)), fails++;
		// upside down, $FD's from 120, $FE's from 121: the top row is the last, 127 and 128 for MMC2
		for (int y = 117; y < 133; y++) {
			int w = m == 9 ? y == 127 ? 1 : 2 : y == 120 ? 1 : 2, k = lum(y, 12);
			if (k != w) printf("FAIL test_fetch: mapper %d, upside down, the sprites on line %d colour %d, not %d\n", m, y, k, w), fails++;
		}
	}

	// 71: the NMI's handler picks $2000's page, LDX #8, LDY #0, DEY, BNE, DEX, BNE (10,286 cycles: line 69, the picture's), picks $2400's, waits for
	// the hit, INC $20. Sprite 0, tile 1 on lines 100-107, meets tile 1 on its first line ($2000's tile 0 has the row of line 103 alone)
	{
		code c = setup, h;
		st(c, 0x2000, 0x80), st(c, 0x2001, 0x1E), c.insert(c.end(), {0x4C, (uint8_t)c.size(), (uint8_t)(0xE0 + (c.size() >> 8))});
		st(h, 0x9000, 0), h.insert(h.end(), {0xA2, 8, 0xA0, 0, 0x88, 0xD0, 0xFD, 0xCA, 0xD0, 0xFA}), st(h, 0x9000, 0x10);
		h.insert(h.end(), {0x2C, 0x02, 0x20, 0x50, 0xFB, 0xE6, 0x20, 0x40});
		memset(oam, 0xFF, 256), memcpy(oam, "\x63\x01\x00\x80", 4);
		hit = 1, run(71, c, h, {0x40}), hit = 0;
		for (int f = 3; f < 8; f++)									// (every other frame is drawn)
			if (hits[f] && hits[f] != 100) printf("FAIL test_fetch: mapper 71, sprite 0's hit on line %d, not 100\n", hits[f]), fails++;
		if (!hits[5] && !hits[6]) puts("FAIL test_fetch: mapper 71, no sprite 0 hit"), fails++;
		long n = at[7] - at[1];										// (6 frames of 262 lines of 341 / 3 cycles; an instruction's odd ones)
		if (labs(n - 178684) > 8) printf("FAIL test_fetch: mapper 71, 6 frames are %ld cycles, not 178,684\n", n), fails++;
	}

	auto white = [&]() { int y = 8; while (y < 232 && lum(y, 128) != 3) y++; return y; };
	int runs = 0;
	auto count = [&](const char *what, int m, int start, long n, const code &on, const code &irq, int to) {
		// the NMI's 7 cycles and the handler's up to the store that starts it (start), n more, the IRQ's 7 and its handler's up to the store that turns
		// it white (to); the vertical blank is line 241's start. Column 128 is the line's 17th tile, fetched up to dot 120: a store before it shows on that line
		double at = ((7 + start + n + 7 + to + 3) * 3 - 118) / 341.0;	// (3: the loop's JMP the NMI and the IRQ wait for, 0 to 3 cycles each)
		int line = 241 + (int)at + 1 - 262;
		if (at - (int)at < 0.05 || at - (int)at > 0.95 || line < 9 || line > 230) return;	// (an instruction from the edge: not looked at)
		code c = setup, h = {0x48}, i = {0x48};
		st(c, 0x2000, 0x80), st(c, 0x2001, 0x0A), c.insert(c.end(), {0x58, 0x4C, (uint8_t)(c.size() + 1), (uint8_t)(0xE0 + (c.size() >> 8))});
		h.insert(h.end(), on.begin(), on.end()), h.insert(h.end(), {0x68, 0x40}), i.insert(i.end(), irq.begin(), irq.end()), i.insert(i.end(), {0x68, 0x40});
		run(m, c, h, i), runs++;
		if (white() != line) printf("FAIL test_fetch: mapper %d, %s, %ld cycles: white from line %d, not %d\n", m, what, n, white(), line), fails++;
	};
	for (long n = 2300; n < 29000; n += 331) {
		code on, irq;												// FME-7: the graphics' bank 0 black, 12 white; $80 0: stop; then the count
		st(on, 0x8000, 0), st(on, 0xA000, 0), st(on, 0x8000, 14), st(on, 0xA000, n), st(on, 0x8000, 15), st(on, 0xA000, n >> 8);
		st(on, 0x8000, 13), st(on, 0xA000, 0x81);
		st(irq, 0x8000, 0), st(irq, 0xA000, 12), st(irq, 0x8000, 13), st(irq, 0xA000, 0);
		count("FME-7", 69, 3 + 48, n + 1, on, irq, 15);
		on.clear(), irq.clear();									// H3001
		st(on, 0xB000, 0), st(on, 0x9005, n >> 8), st(on, 0x9006, n), st(on, 0x9004, 0), st(on, 0x9003, 0x80);
		st(irq, 0xB000, 12), st(irq, 0x9003, 0);
		count("H3001", 65, 3 + 30, n, on, irq, 9);
	}
	for (int l = 1; l < 256; l++)
		for (int cyc = 0; cyc < 2; cyc++) {
			code on, irq;											// RAMBO-1
			st(on, 0x8000, 0), st(on, 0x8001, 0), st(on, 0xC000, l), st(on, 0xC001, cyc), st(on, 0xE000, 0), st(on, 0xE001, 0);
			st(irq, 0x8001, 12), st(irq, 0xE000, 0);
			if (cyc && l > 120) {									// (1,024 cycles at most, but it goes on, an IRQ every latch + 1 clocks: the $10th turns white)
				long n = 4 * ((l | 1) + 1), k = 1;
				while (n < 2700 + 20 * l) n += 4 * (l + 1), k++;
				on.insert(on.begin(), {0xA9, (uint8_t)k, 0x85, 0x10, 0xEA});	// LDA #k, STA $10, NOP
				count("RAMBO-1, by cycles", 64, 3 + 7 + 24, n, on, {0xC6, 0x10, 0xD0, 0x05, 0xA9, 0x0C, 0x8D, 0x01, 0x80, 0x8D, 0x00, 0xE0, 0x8D, 0x01, 0xE0}, 16);
			} else if (!cyc) {
				code c = setup, h = {0x48}, i = {0x48};
				st(c, 0x2000, 0x88), st(c, 0x2001, 0x0A), c.insert(c.end(), {0x58, 0x4C, (uint8_t)(c.size() + 1), (uint8_t)(0xE0 + (c.size() >> 8))});
				h.insert(h.end(), on.begin(), on.end()), h.insert(h.end(), {0x68, 0x40}), i.insert(i.end(), irq.begin(), irq.end()), i.insert(i.end(), {0x68, 0x40});
				run(64, c, h, i), runs++;
				int w = (l | 1) < 8 ? 8 : (l | 1) < 232 ? l | 1 : 232;
				if (white() != w) printf("FAIL test_fetch: RAMBO-1 by lines, latch %d: white from line %d, not %d\n", l, white(), w), fails++;
			}
		}
	// how much later RAMBO-1's comes: the NMI's handler sets the counter to 11 lines, CLI, runs through NOPs; the address the IRQ finds on the stack,
	// in 2 cycles' steps, once as it is and once a cycle later (LDA $10 in place of a NOP): the two together give the cycles
	{
		int d[2] = {0, 0};
		for (int k = 0; k < 4; k++) {
			int m = k & 1 ? 64 : 4;
			code c = setup, h;
			st(c, 0x0014, 0), st(c, 0x2000, 0x88), st(c, 0x2001, 0x0A), c.insert(c.end(), {0x4C, (uint8_t)c.size(), (uint8_t)(0xE0 + (c.size() >> 8))});
			st(h, 0xC000, 11), st(h, 0xC001, 0), st(h, 0xE000, 0), st(h, 0xE001, 0);
			if (k & 2) h.insert(h.end(), {0xA5, 0x10}); else h.push_back(0xEA);
			h.insert(h.end(), {0x58, 0x4C, 0x00, 0xC0});
			// $E000; the first one alone (later NMIs wait for the loop's JMP): LDA $14, BNE to itself, INC $14; PLA (the flags), PLA, STA $12, PLA, STA $13: the NMI's own stay: RTI to the loop
			code i = {0x8D, 0x00, 0xE0, 0xA5, 0x14, 0xD0, 0xFE, 0xE6, 0x14, 0x68, 0x68, 0x85, 0x12, 0x68, 0x85, 0x13, 0x40};
			run(m, c, h, i), d[k & 1] += nes_ram[0x12] | nes_ram[0x13] << 8;
		}
		if (d[1] - d[0] != 4 || d[0] < 0x18000) printf("FAIL test_fetch: RAMBO-1's interrupt by lines %d cycles after MMC3's, not 4 (%X %X)\n", d[1] - d[0], d[0], d[1]), fails++;
	}
	printf("test_fetch: %s (MMC2's and MMC4's latches by tile and sprite, mapper 71's sprite 0, %d counts to their line)\n", fails ? "FAIL" : "PASS", runs);
	return fails != 0;
}
