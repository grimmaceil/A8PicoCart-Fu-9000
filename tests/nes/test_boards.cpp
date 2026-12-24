// The boards of nes/boards.h through the real core (linked as test_rmw.cpp): a made-up iNES file of each (its banks numbered,
// a few instructions in each 8K, no game's), whose program stores a byte where this file says ($10 a store to do, $11-$12
// its address, $13 the byte), then reads the first byte of each 8K at $8000-$FFFF ($20-$23) and of each 1K below $2000
// through $2007 ($28-$2F), and writes the byte to each 1K's $10 through $2007: the 6502's stores reach the board's latch wherever it is ($4100, $6000, $8000: Map0_Init's
// hooks), the banks and the name tables (PPUBANK) are the model's, a store to $6000-$7FFF is in the RAM there too, one through $2007
// in the graphics RAM of the slots that show it and in no ROM. A store a frame, random ones as test_nes.c's
// Usage: test_boards (exit 0: PASS)
#include <stdio.h>
#include <stdlib.h>
#include "boards.h"
#include "nes_video.h"
#include "InfoNES.h"

void *nes_alloc(unsigned n) { return calloc(1, n); }
void nes_line(int, const uint16_t *) {}
void nes_line2(int, const uint16_t *) {}
void nes_sound(int) {}
void nes_mark(int) {}

static uint8_t img[NES_FILE_MAX];
static uint16_t list[NES_SECTORS];
static board_t b;
static int M, N, frames, bad;
static unsigned a, v;

int nes_frame(uint8_t pad[2], int)
{
	static const uint8_t nt[4][4] = {{8, 8, 9, 9}, {8, 9, 8, 9}, {9, 9, 9, 9}, {8, 8, 8, 8}};	// InfoNES's numbers' 1K pages
	pad[0] = pad[1] = 0;
	if (!frames)
		for (int n = 0; n < 8; n++)
			PPURAM[1024 * n] = n | (b.c ? 0x80 : 0);	// (graphics RAM: numbered here; beside ROM from $80)
	else if (frames > 1) {								// the store before: done, and what it did
		int e = RAM[0x10] != 0;
		for (int s = 0; s < 4; s++)
			e |= RAM[0x20 + s] != (b.prg[s] & (2 * b.p - 1));
		for (int n = 0; n < 8; n++) {
			unsigned ram = BIT(b.ram, n), k = b.chr[n] & (ram ? 7 : 8 * b.c - 1);
			e |= RAM[0x28 + n] != (ram ? PPURAM[1024 * k] & 0x80 | k : k);
			e |= ram ? PPURAM[1024 * k + 16] != v : img[16 + 16384 * b.p + 1024 * k + 16] != 0xEA;
		}
		for (int n = 0; n < 4; n++)
			e |= PPUBANK[8 + n] != PPURAM + 1024 * (b.nt == -2 ? 8 + b.pg[n] : nt[b.nt < 0 ? 1 : b.nt][n]);
		e |= a >= 0x6000 && a < 0x8000 && SRAM[a & 0x1FFF] != v;
		if (e && !bad++)
			printf("FAIL test_boards: mapper %d, store %d, $%02X to $%04X: program %d %d %d %d, graphics %d %d %d %d %d %d %d %d\n", M, frames - 1, v, a,
				RAM[0x20], RAM[0x21], RAM[0x22], RAM[0x23], RAM[0x28], RAM[0x29], RAM[0x2A], RAM[0x2B], RAM[0x2C], RAM[0x2D], RAM[0x2E], RAM[0x2F]);
	}
	a = board_addr(M), v = rand() & 0xFF;
	RAM[0x11] = a, RAM[0x12] = a >> 8, RAM[0x13] = v, RAM[0x10] = 1;
	board_write(&b, M, a, v);
	return ++frames == N;
}

int main()
{
	static const uint8_t code[] = {0x78, 0xA2, 0xFF, 0x9A,				// $FF00 SEI, LDX #$FF, TXS
		0xA5, 0x10, 0xF0, 0xFC, 0xA0, 0x00, 0xA5, 0x13, 0x91, 0x11,		// $FF04 LDA $10, BEQ $FF04; LDY #0, LDA $13, STA ($11),Y
		0xAD, 0x00, 0x80, 0x85, 0x20, 0xAD, 0x00, 0xA0, 0x85, 0x21, 0xAD, 0x00, 0xC0, 0x85, 0x22, 0xAD, 0x00, 0xE0, 0x85, 0x23,
		0xA2, 0x00, 0x8A, 0x0A, 0x0A, 0x8D, 0x06, 0x20, 0x8C, 0x06, 0x20,	// LDX #0; TXA, ASL, ASL, STA $2006, STY $2006
		0xAD, 0x07, 0x20, 0xAD, 0x07, 0x20, 0x95, 0x28, 0xE8, 0xE0, 0x08, 0xD0, 0xEA,	// LDA $2007 twice, STA $28,X; INX, CPX #8, BNE TXA
		0xCA, 0x8A, 0x0A, 0x0A, 0x8D, 0x06, 0x20, 0xA9, 0x10, 0x8D, 0x06, 0x20,	// DEX; TXA, ASL, ASL, STA $2006, LDA #$10, STA $2006
		0xA5, 0x13, 0x8D, 0x07, 0x20, 0x8A, 0xD0, 0xEC,					// LDA $13, STA $2007; TXA, BNE DEX
		0x84, 0x10, 0x4C, 0x04, 0xFF};									// STY $10, JMP $FF04
	static const uint16_t bc[][3] = {{11, 8, 16}, {34, 8, 0}, {34, 4, 8}, {38, 8, 4}, {41, 16, 16}, {70, 16, 16}, {71, 16, 0}, {79, 4, 8},
		{86, 8, 8}, {87, 2, 4}, {89, 8, 16}, {93, 8, 0}, {94, 8, 0}, {101, 2, 4}, {113, 16, 16}, {140, 8, 16}, {146, 4, 8}, {152, 8, 16},
		{180, 8, 0}, {184, 2, 4}, {206, 8, 8}, {228, 16, 16}, {232, 16, 0}, {240, 32, 16}, {118, 8, 16}, {119, 8, 8}, {47, 16, 32},
		{9, 8, 16}, {10, 8, 16}, {64, 8, 16}, {65, 8, 16}, {69, 8, 16}, {144, 4, 8}, {232 + 256, 16, 0}};
	int fails = 0;
	for (auto &t : bc) {
		unsigned p = t[1], c = t[2], len = 16 + 16384 * p + 8192 * c;
		M = t[0], N = 402, frames = bad = 0;
		memset(img, 0xEA, len), memset(img, 0, 16);
		memcpy(img, "NES\x1A", 4), img[4] = p, img[5] = c, img[6] = M << 4 | 1, img[7] = (M & 0xF0) | (M >> 8 ? 8 : 0), img[8] = M >> 8 << 4;
		for (unsigned k = 0; k < 2 * p; k++) {
			uint8_t *e = img + 16 + 8192 * k;
			e[0] = k, memcpy(e + 0x1F00, code, sizeof code), memcpy(e + 0x1FFA, "\x00\xFF\x00\xFF\x00\xFF", 6);
		}
		for (unsigned k = 0; k < 8 * c; k++) img[16 + 16384 * p + 1024 * k] = k;
		for (unsigned k = 0; k < (len + 511) / 512; k++) list[k] = k;
		board_on(&b, M, p, c), b.img = img, srand(M);
		if (nes_check(img, len) || nes_start(img, list, (uintptr_t)img))
			printf("FAIL test_boards: mapper %d's made-up file refused\n", M), fails++;
		else
			nes_main(), fails += !!bad;
	}
	printf("test_boards: %s (%d boards, 400 stores each through the 6502)\n", fails ? "FAIL" : "PASS", (int)(sizeof bc / sizeof *bc));
	return fails != 0;
}
