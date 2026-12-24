// The 6502 core's read-modify-write on a mapper register (Task D4: K6502_Write's byOld, K6502_rw.h), run by the real core (K6502.cpp,
// InfoNES.cpp, nes_mapper0.cpp, nes_video.c, as run_nes_host.sh links them) on made-up iNES files: a few instructions,
// no game's. Each of the twelve (DEC, INC, ASL, LSR, ROL, ROR, SLO, RLA, SRE, RRA, DCP, ISC), absolute, on a program ROM
// byte whose old and new values differ in bit 0, neither with bit 7 (carry clear):
// - MMC1 (mapper 1, 32K, 32K of graphics ROM): Control loaded $10 (two 4K graphics banks), then the RMW as the first of
//   five writes loading CHR 0 (the rest bits 1-2 set): table 0's 4K bank says which value the port took. The hardware's
//   is the old (the first write; the second, on the next cycle, ignored: NESdev's MMC1 page). Then two bits in, INC on a
//   $FF byte (its old value, a reset; the new, $00, would be a third bit) and CHR 1 loaded 5. Shinsenden's case apart:
//   two bits in, RRA abs,X ($7F) with carry set on $02 (its bit 0 a third bit), new $81: the second write's bit 7, the
//   reset the page says is never ignored; CHR 1 then loaded 5 (without the reset the load ends two writes early: 3).
// - UxROM (mapper 2, 128K, graphics RAM): the latch keeps the second write, the new value: the 16K bank at $8000.
// Each bank's first byte is its mark ($40 + bank); the views read as the emulator reads them (NES_TILE, nes_prg).
// Usage: test_rmw (exit 0: PASS)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nes_video.h"

void *nes_alloc(unsigned n) { return calloc(1, n); }
void nes_line(int, const uint16_t *) {}
void nes_line2(int, const uint16_t *) {}
void nes_sound(int) {}
void nes_mark(int) {}
int nes_frame(uint8_t pad[2], int) { pad[0] = pad[1] = 0; return 1; }	// one frame: the program is in its loop long before

static uint8_t img[16 + 131072];
static uint16_t list[NES_SECTORS];

// the iNES file of mapper m (1: 2 x 16K + 4 x 8K; 2: 8 x 16K, RAM) with code at file offset at, CPU address cpu (an
// 8K slot's start: the reset vector's), the byte old at cpu + $1FF0 ($9FF0, $DFF0), $FF after it; run a frame
static void run(int m, const uint8_t *code, unsigned n, unsigned at, unsigned cpu, uint8_t old)
{
	unsigned p = m == 1 ? 2 : 8, c = m == 1 ? 4 : 0, len = 16 + 16384 * p + 8192 * c;
	memset(img, 0xEA, len);										// (NOPs)
	memcpy(img, "NES\x1A", 4), img[4] = p, img[5] = c, img[6] = m << 4, memset(img + 7, 0, 9);
	for (unsigned k = 0; k < p; k++) img[16 + 16384 * k] = 0x40 + k;
	for (unsigned k = 0; k < 2 * c; k++) img[16 + 16384 * p + 4096 * k] = 0x40 + k;
	memcpy(img + at, code, n);
	img[16 + 16384 * p - 4] = cpu, img[16 + 16384 * p - 3] = cpu >> 8;	// RESET
	img[at + 0x1FF0] = old, img[at + 0x1FF1] = 0xFF;
	for (unsigned k = 0; k < (len + 511) / 512; k++) list[k] = k;
	if (nes_check(img, len) || nes_start(img, list, (uintptr_t)img))
		puts("test_rmw: the made-up file refused"), exit(1);
	nes_main();
}

int main()
{
	static const uint8_t ops[12] = {0xCE, 0xEE, 0x0E, 0x4E, 0x2E, 0x6E, 0x0F, 0x2F, 0x4F, 0x6F, 0xCF, 0xEF};	// abs: DEC INC ASL
	static const uint8_t olds[12] = {1, 0, 1, 2, 1, 2, 1, 1, 2, 2, 1, 0};		// LSR ROL ROR SLO RLA SRE RRA DCP ISC
	static const uint8_t news[12] = {0, 1, 2, 1, 2, 1, 2, 2, 1, 1, 0, 1};
	uint8_t mmc1[] = {0x78, 0xA9, 0x10, 0x8D, 0x00, 0x80, 0x4A, 0x8D, 0x00, 0x80, 0x4A, 0x8D, 0x00, 0x80, 0x4A, 0x8D, 0x00,
		0x80, 0x4A, 0x8D, 0x00, 0x80,									// SEI, Control $10 (LSR between: carry clear)
		0, 0xF0, 0x9F,													// op $9FF0
		0xA9, 0x03, 0x8D, 0x00, 0xA0, 0x4A, 0x8D, 0x00, 0xA0, 0x4A, 0x8D, 0x00, 0xA0, 0x8D, 0x00, 0xA0,	// CHR 0 bits 1-4: 1 1 0 0
		0xA9, 0x01, 0x8D, 0x00, 0xC0, 0x8D, 0x00, 0xC0, 0xEE, 0xF1, 0x9F,	// two bits in, INC $9FF1 ($FF)
		0xA9, 0x05, 0x8D, 0x00, 0xC0, 0x4A, 0x8D, 0x00, 0xC0, 0x4A, 0x8D, 0x00, 0xC0, 0x4A, 0x8D, 0x00, 0xC0, 0x8D, 0x00,
		0xC0,															// CHR 1 5
		0x4C, 0, 0};													// JMP to itself
	uint8_t uxrom[] = {0x78, 0, 0xF0, 0xDF, 0x4C, 0x04, 0xC0};			// SEI, op $DFF0, JMP $C004
	int bad = 0;
	for (int i = 0; i < 12; i++) {
		mmc1[22] = ops[i], mmc1[sizeof mmc1 - 2] = (0x8000 + sizeof mmc1 - 3) & 0xFF, mmc1[sizeof mmc1 - 1] = (0x8000 + sizeof mmc1 - 3) >> 8;
		run(1, mmc1, sizeof mmc1, 16, 0x8000, olds[i]);
		int t0 = NES_TILE(0, 0)[0] - 0x40, t1 = NES_TILE(0, 12)[0] - 0x40;
		uxrom[1] = ops[i];
		run(2, uxrom, sizeof uxrom, 16 + 16384 * 7, 0xC000, olds[i]);
		int b = *(const uint8_t *)(nes_prg[4] + 0x8000) - 0x40;
		bad += t0 != (6 | (olds[i] & 1)) || t1 != 5 || b != news[i];
		if (t0 != (6 | (olds[i] & 1)) || t1 != 5 || b != news[i])
			printf("FAIL test_rmw: opcode $%02X: MMC1 CHR 0 %d (want %d), CHR 1 %d (want 5); UxROM bank %d (want %d)\n",
				ops[i], t0, 6 | (olds[i] & 1), t1, b, news[i]);
	}
	uint8_t rra[] = {0x78, 0xA9, 0x10, 0x8D, 0x00, 0x80, 0x4A, 0x8D, 0x00, 0x80, 0x4A, 0x8D, 0x00, 0x80, 0x4A, 0x8D, 0x00,
		0x80, 0x4A, 0x8D, 0x00, 0x80,									// SEI, Control $10
		0xA9, 0x01, 0x8D, 0x00, 0xC0, 0x8D, 0x00, 0xC0,					// two bits in
		0xA2, 0x02, 0x38, 0x7F, 0xEE, 0x9F,								// LDX #2, SEC, RRA $9FEE,X ($9FF0: $02, then $81)
		0xA9, 0x05, 0x8D, 0x00, 0xC0, 0x4A, 0x8D, 0x00, 0xC0, 0x4A, 0x8D, 0x00, 0xC0, 0x4A, 0x8D, 0x00, 0xC0, 0x8D, 0x00,
		0xC0,															// CHR 1 5
		0x4C, 0, 0};													// JMP to itself
	rra[sizeof rra - 2] = (0x8000 + sizeof rra - 3) & 0xFF, rra[sizeof rra - 1] = (0x8000 + sizeof rra - 3) >> 8;
	run(1, rra, sizeof rra, 16, 0x8000, 0x02);
	int r1 = NES_TILE(0, 12)[0] - 0x40;
	bad += r1 != 5;
	if (r1 != 5)
		printf("FAIL test_rmw: RRA $9FEE,X ($02, then $81): MMC1 CHR 1 %d (want 5: the second write's reset)\n", r1);
	printf("test_rmw: %s (12 read-modify-writes on MMC1 and UxROM, INC on a $FF byte, RRA's reset)\n", bad ? "FAIL" : "PASS");
	return bad != 0;
}
