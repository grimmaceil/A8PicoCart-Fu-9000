// The boards of the NES cartridge past mappers 0-4, 7 and 66, each written out from its NESdev wiki page
// (https://www.nesdev.org/wiki/INES_Mapper_NNN, or the page named), apart from nes_video.c's rows: what the CPU and the
// PPU see after each write. test_nes.c holds the engine's views to it under random writes, nes/test_boards.cpp the same
// boards run by the real core. C and C++.
// prg[s]: the 8K program bank at $8000 + $2000s; chr[n]: the 1K graphics bank at $0400n; nt: the name tables, InfoNES's
// number (0 horizontal, 1 vertical mirroring, 2 one screen at CIRAM's second 1K, 3 at its first), -1 the header's, -2 pg's:
// the CIRAM 1K each of the four shows. ram: bit n, slot n's bank is one of the 8K of graphics RAM (a file without graphics
// ROM: all). A bank counts past the file's end round again: a board wires only the bits its size needs (the readers mask)
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned p, c, r[12], prg[4], chr[8], pg[4], ram; int nt; } board_t;	// p, c: the file's 16K and 8K banks; r: registers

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

// a 6502 write of v to a ($4018-$FFFF), as mapper m's board takes it
static void board_write(board_t *b, int m, unsigned a, unsigned v)
{
	unsigned *r = b->r, last = b->p - 1;
	int rom = a >= 0x8000, ram = a >= 0x6000 && a < 0x8000, nina = (a & 0xE100) == 0x4100;	// (NINA-03/06: 010x xxx1 xxxx xxxx)
	switch (m) {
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
	case 240: if (a >= 0x4020 && a < 0x6000) b_p32(b, v >> 4), b_c8(b, v & 15); break;	// PPPP CCCC
	}
}

// a random address to store to, the cartridge's $4020-$FFFF ($4018-$401F are the 2A03's own test registers: the engine's row for 240
// would take them too, nothing stores there), a register's most of them
static unsigned board_addr(int m)
{
	unsigned k = rand() % 4, a = k < 2 ? 0x8000 + (rand() & 0x7FFF) : k == 2 ? 0x6000 + (rand() & 0x1FFF) : 0x4020 + rand() % 0x1FE0;
	a |= k == 2 && rand() & 1 ? 0x1FFC : k == 3 ? rand() & 0x100 : 0;				// (NINA-001's three, NINA-03's A8)
	return k == 1 && (m == 206 || m == 47 || m == 118 || m == 119) ? a & 0x9FFF : a;	// (MMC3's banks)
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
	if (m == 87 || m == 101 || m == 184)
		b_p32(b, 0);								// (no program register: 16K twice or 32K)
}
