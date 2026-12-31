// The boards of the NES cartridge past mappers 0-4, 7 and 66, each written out from its NESdev wiki page
// (https://www.nesdev.org/wiki/INES_Mapper_NNN, or the page named), apart from nes_video.c's rows: what the CPU and the
// PPU see after each write. test_nes.c holds the engine's views to it under random writes, nes/test_boards.cpp the same
// boards run by the real core. C and C++.
// prg[s]: the 8K program bank at $8000 + $2000s; chr[n]: the 1K graphics bank at $0400n; nt: the name tables, by the old core's
// number (0 horizontal, 1 vertical mirroring, 2 one screen at CIRAM's second 1K, 3 at its first), -1 the header's, -2 pg's:
// the CIRAM 1K each of the four shows. ram: bit n, slot n's bank is one of the 8K of graphics RAM (a file without graphics
// ROM: all). A bank counts past the file's end round again: a board wires only the bits its size needs (the readers mask).
// A board's number m: the mapper's + 256 x its NES 2.0 submapper
#include <stdlib.h>
#include <string.h>

typedef struct {
	unsigned p, c, r[16], prg[4], chr[8], pg[4], ram;	// p, c: the file's 16K and 8K banks; r: registers
	int nt;
	unsigned fe[2];										// MMC2, MMC4: latch h ($0000's, $1000's) is $FE
	unsigned cnt, lat, count, ie, irq, cyc, kick, pre;	// 64, 65, 69: the counter, its latch, counting, IRQs on, the IRQ; 64: by the CPU's
														// cycles, $C001 written, the cycles since its clock
	const unsigned char *img;							// the file, for 144's bus conflict (the test's, after board_on: none at power-on)
} board_t;

static void b_p32(board_t *b, unsigned k) { for (int s = 0; s < 4; s++) b->prg[s] = 4 * k + s; }
static void b_p16(board_t *b, unsigned lo, unsigned hi) { for (int s = 0; s < 4; s++) b->prg[s] = 2 * (s < 2 ? lo : hi) + s % 2; }
static void b_c4(board_t *b, unsigned c0, unsigned c1) { for (int n = 0; n < 8; n++) b->chr[n] = 4 * (n < 4 ? c0 : c1) + n % 4; }
static void b_c8(board_t *b, unsigned k) { b_c4(b, 2 * k, 2 * k + 1); }
#define BIT(v, n)	((v) >> (n) & 1)

// MMC3 and its relatives (its page; the counter: test_nes.c's own model): r[0-7] the banks, r[8] $8000, r[9] $A001, r[10] the block
static void board_mmc3(board_t *b, int m, unsigned a, unsigned v)
{
	unsigned *r = b->r, last = 2 * b->p - 1;
	if (m == 206) {											// DxROM (Namco 108): $8000 (.... .RRR) and $8001 alone
		if (a >= 0xA000 || a < 0x8000) return;
		if (!(a & 1)) v &= 7;
	}
	if (a >= 0x6000 && a < 0x8000 && m == 47 && r[9] >> 6 == 2) r[10] = v & 1;	// the block, while $A001 lets the RAM be written
	if (a >= 0x8000 && a < 0xA000) { if (a & 1) r[r[8] & 7] = v; else r[8] = v; }
	if (a >= 0xA000 && a < 0xC000) { if (a & 1) r[9] = v; else if (m != 118) b->nt = v & 1 ? 0 : 1; }	// (TxSROM: "no effect")
	int s = BIT(r[8], 6) ? 2 : 0;
	if (m == 47) last = 15;
	b->prg[s] = r[6], b->prg[1] = r[7], b->prg[2 - s] = last - 1, b->prg[3] = last;
	for (int n = 0; n < 8; n++) {
		int k = BIT(r[8], 7) ? n ^ 4 : n;
		unsigned x = k < 4 ? (r[k / 2] & 0xFE) + k % 2 : r[k - 2];
		if (m == 118 && n < 4) b->pg[n] = BIT(x, 7), b->nt = -2;				// CHR A17 is CIRAM A10
		if (m == 119) b->ram = (b->ram & ~(1u << n)) | BIT(x, 6) << n, x &= 0x3F;	// bit 6: the RAM chip
		b->chr[n] = m == 47 ? (x & 127) + 128 * r[10] : x;
	}
	if (m == 47)											// each block 128K and 128K
		for (int i = 0; i < 4; i++) b->prg[i] = (b->prg[i] & 15) + 16 * r[10];
}

// MMC2, MMC4 (the pages MMC2, MMC4): r[0] the program's, r[1-4] the graphics' at $B000-$E000; the PPU's read of address a
static void board_lat(board_t *b, int m)
{
	unsigned *r = b->r, last = 2 * b->p - 1;
	if (m == 9) b->prg[0] = r[0], b->prg[1] = last - 2, b->prg[2] = last - 1, b->prg[3] = last;
	else b_p16(b, r[0], b->p - 1);
	b_c4(b, r[1 + b->fe[0]], r[3 + b->fe[1]]);
}
static void board_fetch(board_t *b, int m, unsigned a)
{
	if (m == 9 ? a == 0x0FD8 : a >= 0x0FD8 && a <= 0x0FDF) b->fe[0] = 0;
	if (m == 9 ? a == 0x0FE8 : a >= 0x0FE8 && a <= 0x0FEF) b->fe[0] = 1;
	if (a >= 0x1FD8 && a <= 0x1FDF) b->fe[1] = 0;
	if (a >= 0x1FE8 && a <= 0x1FEF) b->fe[1] = 1;
	board_lat(b, m);
}

// the counters. 64 (RAMBO-1): one clock; 65 and 69: a CPU cycle
static void board_clock(board_t *b)
{
	if (b->kick) b->cnt = b->lat ? b->lat | 1 : 0, b->kick = 0;
	else if (!b->cnt) b->cnt = b->lat;
	else b->cnt--;
	if (!b->cnt && b->ie) b->irq = 1;
}
static void board_cycle(board_t *b, int m)
{
	if (m == 64 && b->cyc && ++b->pre == 4) b->pre = 0, board_clock(b);
	if (m == 65 && b->count && b->cnt && !--b->cnt) b->irq = 1;							// (stops at 0)
	if (m == 69 && b->count) { b->cnt = (b->cnt - 1) & 0xFFFF; if (b->cnt == 0xFFFF && b->ie) b->irq = 1; }
}

// RAMBO-1 (the page RAMBO-1): r[0-9], r[15] the banks, r[10] $8000 (CPK. RRRR)
static void board_64(board_t *b, unsigned a, unsigned v)
{
	unsigned *r = b->r, s = r[10];
	switch (a & 0xE001) {
	case 0x8000: r[10] = s = v; break;
	case 0x8001: if ((s & 15) < 10 || (s & 15) == 15) r[s & 15] = v; break;
	case 0xA000: b->nt = v & 1 ? 0 : 1; break;
	case 0xC000: b->lat = v; break;
	case 0xC001: b->cyc = v & 1, b->kick = 1, b->cnt = b->pre = 0; break;
	case 0xE000: b->ie = b->irq = 0; break;
	case 0xE001: b->ie = 1; break;
	}
	b->prg[0] = BIT(s, 6) ? r[15] : r[6], b->prg[1] = r[7], b->prg[2] = BIT(s, 6) ? r[6] : r[15], b->prg[3] = 2 * b->p - 1;
	unsigned x = BIT(s, 7) ? 4 : 0, k = BIT(s, 5);
	b->chr[x] = k ? r[0] : r[0] & 0xFE, b->chr[x + 1] = k ? r[8] : r[0] | 1;
	b->chr[x + 2] = k ? r[1] : r[1] & 0xFE, b->chr[x + 3] = k ? r[9] : r[1] | 1;
	for (int n = 0; n < 4; n++) b->chr[(x ^ 4) + n] = r[2 + n];
}

// H3001 (INES_Mapper_065): r[0-7] the graphics, r[8] $8000, r[9] $A000, r[10] $9000
static void board_65(board_t *b, unsigned a, unsigned v)
{
	unsigned *r = b->r;
	a &= 0xF007;
	if (a >> 12 == 8) r[8] = v;
	if (a >> 12 == 0xA) r[9] = v;
	if (a >> 12 == 0xB) r[a & 7] = v;
	if (a == 0x9000) r[10] = v;
	if (a == 0x9001) b->nt = v >> 6 == 0 ? 1 : v >> 6 == 2 ? 0 : 3;
	if (a == 0x9003) b->count = v >> 7, b->irq = 0;
	if (a == 0x9004) b->cnt = b->lat, b->irq = 0;
	if (a == 0x9005) b->lat = (b->lat & 0xFF) | v << 8;
	if (a == 0x9006) b->lat = (b->lat & 0xFF00) | v;
	b->prg[0] = BIT(r[10], 7) ? 0x3E : r[8], b->prg[1] = r[9], b->prg[2] = BIT(r[10], 7) ? r[8] : 0x3E, b->prg[3] = 0x3F;
	for (int n = 0; n < 8; n++) b->chr[n] = r[n];
}

// FME-7 (Sunsoft_FME-7): r[0-7] the graphics, r[9-11] the program's, r[12] the command. $6000 (command 8) isn't modelled: its RAM
static void board_69(board_t *b, unsigned a, unsigned v)
{
	unsigned *r = b->r, k = r[12];
	if (a >= 0x8000 && a < 0xA000) r[12] = v & 15;
	if (a >= 0xA000 && a < 0xC000) {
		if (k < 8 || (k > 8 && k < 12)) r[k] = v;
		if (k == 12) b->nt = "\1\0\3\2"[v & 3];
		if (k == 13) b->ie = v & 1, b->count = v >> 7, b->irq = 0;
		if (k == 14) b->cnt = (b->cnt & 0xFF00) | v;
		if (k == 15) b->cnt = (b->cnt & 0xFF) | v << 8;
	}
	b->prg[0] = r[9], b->prg[1] = r[10], b->prg[2] = r[11], b->prg[3] = 2 * b->p - 1;
	for (int n = 0; n < 8; n++) b->chr[n] = r[n];
}

// a 6502 write of v to a ($4018-$FFFF), as mapper m's board takes it
static void board_write(board_t *b, int m, unsigned a, unsigned v)
{
	unsigned *r = b->r, last = b->p - 1;
	int rom = a >= 0x8000, ram = a >= 0x6000 && a < 0x8000, nina = (a & 0xE100) == 0x4100;	// (NINA-03/06: 010x xxx1 xxxx xxxx)
	switch (m) {
	case 144:																		// Death Race: Color Dreams, but the ROM's bit 0 wins
		if (rom && b->img) v = b->img[16 + 8192 * (b->prg[(a >> 13) - 4] % (2 * b->p)) + a % 8192] & (v | 1);	// each conflict
		// fall through
	case 11: if (rom) b_p32(b, v & 3), b_c8(b, v >> 4); break;						// Color Dreams: CCCC LLPP
	case 34:
		if (b->c <= 1) {															// BNROM: a 32K bank
			if (rom) b_p32(b, v);
		} else if (a >= 0x7FFD && a <= 0x7FFF) {									// NINA-001: $7FFD the program's 32K, $7FFE
			r[a - 0x7FFD] = v;														// and $7FFF the 4K at $0000 and $1000
			b_p32(b, r[0] & 1), b_c4(b, r[1] & 15, r[2] & 15);
		}
		break;
	case 38: if (a >= 0x7000 && a < 0x8000) b_p32(b, v & 3), b_c8(b, v >> 2 & 3); break;	// CCPP
	case 41:																		// Caltron: $6000-$67FF, the address ..MC CEPP;
		if (a >= 0x6000 && a < 0x6800) r[0] = a & 0x3F;								// $8000 on, the data ..cc, only while E is set
		else if (rom && r[0] & 4) r[1] = v & 3;
		b_p32(b, r[0] & 7), b_c8(b, (r[0] >> 3 & 3) * 4 + r[1]), b->nt = BIT(r[0], 5) ? 0 : 1;
		break;
	case 70: if (rom) b_p16(b, v >> 4, last), b_c8(b, v & 15); break;				// PPPP CCCC
	case 71:																		// BF9093: $C000 on the 16K bank; BF9097 (Fire Hawk)
		if (a >= 0xC000) b_p16(b, v & 15, last);									// $9000-$9FFF ...M: one screen
		if (a >= 0x9000 && a < 0xA000) b->nt = BIT(v, 4) ? 2 : 3;
		break;
	case 79: case 146: if (nina) b_p32(b, BIT(v, 3)), b_c8(b, v & 7); break;		// NINA-03/06: .... PCCC
	case 86: if (a >= 0x6000 && a < 0x7000) b_p32(b, v >> 4 & 3), b_c8(b, BIT(v, 6) * 4 + (v & 3)); break;	// .CPP ..CC
	case 87: if (ram) b_c8(b, BIT(v, 0) * 2 + BIT(v, 1)); break;					// ..LH
	case 89: if (rom) b_p16(b, v >> 4 & 7, last), b_c8(b, BIT(v, 7) * 8 + (v & 7)), b->nt = BIT(v, 3) ? 2 : 3; break;	// CPPP MCCC
	case 93: if (rom) b_p16(b, v >> 4 & 7, last); break;							// .PPP ...E
	case 94: if (rom) b_p16(b, v >> 2 & 7, last); break;							// ...P PP..
	case 101: if (ram) b_c8(b, v & 3); break;										// ..HL
	case 113: if (nina) b_p32(b, v >> 3 & 7), b_c8(b, BIT(v, 6) * 8 + (v & 7)), b->nt = BIT(v, 7); break;	// MCPP PCCC, M 1 vertical
	case 140: if (ram) b_p32(b, v >> 4 & 3), b_c8(b, v & 15); break;				// ..PP CCCC
	case 152: if (rom) b_p16(b, v >> 4 & 7, last), b_c8(b, v & 15), b->nt = BIT(v, 7) ? 2 : 3; break;		// MPPP CCCC
	case 180: if (rom) b_p16(b, 0, v & 7); break;									// .... .PPP: at $C000, the first 16K fixed at $8000
	case 184: if (ram) b_c4(b, v & 7, 4 + (v >> 4 & 3)); break;						// .1HH .LLL
	case 9: case 10:
		if (a >= 0xA000 && a < 0xF000) r[(a >> 12) - 10] = a < 0xB000 ? v & 15 : v & 31;
		if (a >= 0xF000) b->nt = v & 1 ? 0 : 1;
		board_lat(b, m);
		break;
	case 64: if (rom) board_64(b, a, v); break;
	case 65: if (rom) board_65(b, a, v); break;
	case 69: if (rom) board_69(b, a, v); break;
	case 47: case 118: case 119: case 206: board_mmc3(b, m, a, v); break;
	case 228:																		// Active Enterprises: 1.MH HPPP PPS. CCCC, the data ..cc
		if (!rom) break;
		b_p16(b, BIT(a, 5) ? a >> 6 & 0x7F : a >> 6 & 0x7E, BIT(a, 5) ? a >> 6 & 0x7F : (a >> 6 & 0x7E) + 1);
		b_c8(b, (a & 15) * 4 + (v & 3)), b->nt = BIT(a, 13) ? 0 : 1;
		break;
	case 232:																		// BF9096: $8000-$BFFF ...B B..., $C000 on .... ..PP
		if (a >= 0xC000) r[1] = v & 3; else if (rom) r[0] = v >> 3 & 3;
		b_p16(b, r[0] * 4 + r[1], r[0] * 4 + 3);
		break;
	case 232 + 256:																	// the Aladdin's: the block's two bits swapped
		if (a >= 0xC000) r[1] = v & 3; else if (rom) r[0] = BIT(v, 3) * 2 + BIT(v, 4);
		b_p16(b, r[0] * 4 + r[1], r[0] * 4 + 3);
		break;
	case 240: if (a >= 0x4020 && a < 0x6000) b_p32(b, v >> 4), b_c8(b, v & 15); break;	// PPPP CCCC
	}
}

// a random address to store to, the cartridge's $4020-$FFFF ($4018-$401F are the 2A03's own test registers: the engine's row for 240
// would take them too, nothing stores there), a register's most of them
static unsigned board_addr(int m)
{
	unsigned k = rand() % 4, a = k < 2 ? 0x8000 + (rand() & 0x7FFF) : k == 2 ? 0x6000 + (rand() & 0x1FFF) : 0x4020 + rand() % 0x1FE0;
	a |= k == 2 && rand() & 1 ? 0x1FFC : k == 3 ? rand() & 0x100 : 0;				// (NINA-001's three, NINA-03's A8)
	if (k < 2 && (m == 65 || m == 69)) return m == 65 ? a & 0xB007 : a & 0xBFFF;	// (H3001's, FME-7's)
	return k == 1 && (m == 206 || m == 47 || m == 118 || m == 119 || m == 64) ? a & 0x9FFF : a;	// (MMC3's banks)
}

// power-on: the registers 0 as emulators have them (the pages: unspecified, but 41's and 228's 0), the header's name tables
// but where a register sets them
static void board_on(board_t *b, int m, unsigned p, unsigned c)
{
	static const unsigned short at[] = {0x8000, 0x6000, 0x7FFF, 0x7000, 0x4100, 0xC000};	// (an address of each register, 0 to it)
	memset(b, 0, sizeof *b), b->p = p, b->c = c, b->nt = -1, b->ram = c ? 0 : 0xFF;
	b_c8(b, 0);
	for (unsigned i = 0; i < sizeof at / sizeof *at; i++)
		board_write(b, m, at[i], 0);
	if (m == 9 || m == 10 || (m >= 64 && m < 70))		// (the header's until the register is written; no counting)
		b->nt = -1, b->count = b->ie = b->irq = b->kick = 0;
	if (m == 65) b->r[9] = 1, board_65(b, 0x8000, 0);	// (its page: "$A000 = $01")
	if (m == 206) b->r[7] = 1, board_mmc3(b, m, 0x8000, 0);	// (the boards of 32K, submapper 1, have no banks: 0 1 2 3)
	if (m == 87 || m == 101 || m == 184)
		b_p32(b, 0);								// (no program register: 16K twice or 32K)
}
