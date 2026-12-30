/**
 * The Atari 2600 of a .A26 session: the 6507 (a 6502 with 13 address lines and no interrupts), the DPC, how a file's board
 * is told, and cvideo.h's vcs_open and vcs_main. The TIA, the RIOT and the boards: vcs.h, whose head says what this follows:
 *     Pi2600, Copyright (C) 2026 Ivan Vettori, https://github.com/ivanvddr/Pi2600 (74ed86f), GNU General Public License v3.0;
 *     modified 2026 for A8PicoCart (vcs.h, UPSTREAM.md)
 *     Stella, Copyright (c) 1995-2024 Bradford W. Mott, Stephen Anthony and the Stella Team, https://github.com/stella-emu/stella
 *     (release 7.0), GNU General Public License v2 or later: the boards' byte patterns, what the DPC does. Most of the patterns came to it
 *     from MESS, by its own note: the MESS team's, now part of MAME, https://github.com/mamedev/mame
 * This program is free software under the GNU General Public License v3.0 (LICENSE, beside this file), without any warranty.
 *
 * All of this file, code and constants, runs from RAM (memmap_custom.ld's .ov_vcs); the state is in cvideo.h's heap.
 */
#include "vcs.h"

static vcs_t *vcs;

// ---- the DPC (Pitfall II: David Crane's chip, US patent 4,644,495)
// A read of $1000-$103F: function o >> 3 of data fetcher o & 7. A fetcher counts down through 2K of data, its flag set at its
// top and cleared at its bottom; the last three can count at the chip's own 20 kHz instead: the voices, mixed as function 0 of 4-7
NOINL uint32_t vcs_t::dpc(uint32_t o)
{
	static const uint8_t amp[8] = {0, 4, 5, 9, 6, 10, 11, 15};
	uint32_t i = o & 7, c = dcnt[i] & 255, r = 0;
	drnd = drnd << 1 | (~(drnd >> 7 ^ drnd >> 5 ^ drnd >> 4 ^ drnd >> 3) & 1);
	for (; t0 + T - dclk >= 60; dclk += 60)			// the voices' clocks since the last read: 60 CPU cycles each
		for (int k = 5; k < 8; k++)
			if (dmus[k])
				dcnt[k] = (dcnt[k] & 0x700) | (dcnt[k] & 255 ? (dcnt[k] & 255) - 1 : dtop[k]);
	for (int k = 5; k < 8; k++)
		if (dmus[k])
			dflag[k] = (dcnt[k] & 255) > dbot[k];
	if (c == dtop[i])
		dflag[i] = 1;
	else if (c == dbot[i])
		dflag[i] = 0;
	uint32_t d = rom(8192 + 2047 - dcnt[i]);
	switch (o >> 3) {
	case 0:
		r = i < 4 ? drnd : amp[(dmus[5] && dflag[5]) | (dmus[6] && dflag[6]) << 1 | (dmus[7] && dflag[7]) << 2];
		break;
	case 1: case 2: r = d; break;
	case 3: r = d << 4 | d >> 4; break;
	case 4: r = rev4[d & 15] << 4 | rev4[d >> 4]; break;
	case 5: r = d >> 1 | d << 7; break;
	case 6: r = d << 1 | d >> 7; break;
	default: r = 255;
	}
	if (o >= 16 && !dflag[i])
		r = 0;
	if (!dmus[i])
		dcnt[i] = (dcnt[i] - 1) & 0x7FF;
	return r & 255;
}

// ---- the 6507
// Every bus access is one: rd, write and fetch count its cycle, a T++ here stands for the 6502's dummy ones. Those it makes at an
// address with a meaning (an indexed access across a page, a store's) are read. The flags: C, I, D, V in f; N and Z from the last
// result, nz: N its bit 7 or 15, Z when nothing of $40FF is set (so 8000: N, and 4000: not Z)
enum { FC = 1, FZ = 2, FI = 4, FD = 8, FB = 16, FU = 32, FV = 64, FN = 128 };

// decimal ADC as the NMOS chip has it: Z from the binary sum, N and V before the high digit is mended. A | f << 8 | nz << 16
static NOINL uint32_t add_dec(uint32_t a, uint32_t v, uint32_t c)
{
	uint32_t lo = (a & 15) + (v & 15) + c;
	if (lo >= 10)
		lo = ((lo + 6) & 15) + 16;
	uint32_t r = (a & 0xF0) + (v & 0xF0) + lo;
	uint32_t q = (~(a ^ v) & (a ^ r) & 0x80 ? FV << 8 : 0) | (r & 0x80 ? 0x80000000 : 0) | ((a + v + c) & 255 ? 0x40000000 : 0);
	if (r >= 0xA0)
		r += 0x60;
	return q | (r >= 0x100 ? FC << 8 : 0) | (r & 255);
}
static NOINL uint32_t sub_dec(uint32_t a, uint32_t v, uint32_t c)		// (its flags are the binary difference's)
{
	int lo = (a & 15) - (v & 15) + c - 1;
	if (lo < 0)
		lo = ((lo - 6) & 15) - 16;
	int r = (a & 0xF0) - (v & 0xF0) + lo;
	return (r < 0 ? r - 0x60 : r) & 255;
}

// addresses: two bytes of the program or of page zero, and with an index r added: w a store's, which always reads first at the
// address before its high byte is mended, as any access across a page does
NOINL uint32_t vcs_t::abs16(uint32_t a)
{
	const uint8_t *q = v[a << 20 >> 29];
	if (q && (a & 0x1000) && (a & 511) != 511) {
		T += 2, q += a & 511;
		bus = q[1];
		return q[0] | q[1] << 8;
	}
	uint32_t l = read(a);
	return l | (bus = read(a + 1)) << 8;
}
NOINL uint32_t vcs_t::zp16(uint32_t z)
{
	if (z >= 0x80 && z < 0xFF) {
		T += 2;
		bus = ram[z - 127];
		return ram[z - 128] | bus << 8;
	}
	bus = z;
	uint32_t l = bus = read(z);
	return l | (bus = read((z + 1) & 255)) << 8;
}
NOINL uint32_t vcs_t::absi(uint32_t a, uint32_t r, uint32_t w)
{
	uint32_t b = abs16(a), e = (b + r) & 0xFFFF;
	if (w || ((b ^ e) & 0xFF00))
		bus = read((b & 0xFF00) | (e & 255));
	return e;
}
NOINL uint32_t vcs_t::indy(uint32_t z, uint32_t r, uint32_t w)
{
	uint32_t b = zp16(z), e = (b + r) & 0xFFFF;
	if (w || ((b ^ e) & 0xFF00))
		bus = read((b & 0xFF00) | (e & 255));
	return e;
}

// operands: an immediate byte inline, the rarer opcodes' by a call; then ea, the address
#define IMM()		fetch(PC++)
#define IMMS()		read(PC++)
#define ZP()		(ea = bus = IMM())
#define ZPX(r)		(ea = bus = IMM(), T++, ea += (r), ea > 255 ? ea &= 255, bus = ram[(ea - (r)) & 127] : 0)	// (read before r is added)
#define ABS()		(ea = abs16(PC), PC += 2)
#define ABSI(r, w)	(ea = absi(PC, r, w), PC += 2)
#define INDX()		(ea = IMMS(), T++, ea = zp16((ea + X) & 255))
#define INDY(w)		(ea = IMM(), ea = indy(ea, Y, w))
#define R			read(ea)
#define W(d)		write(ea, d)
#define W1(d)		((ea & 0x10BF) == WSYNC ? (void)T++ : write(ea, d))	// a read-modify-write's first (WSYNC stops no write: once, after both)
#define PUSH(d)		(write(0x100 | sp, d), sp--)
#define PULL()		(sp++, read(0x100 | sp))
// what an opcode does with its byte v
#define NZ(e)		(nz = (e))
#define IS_N		(nz & 0x8080)
#define IS_Z		(!(nz & 0x40FF))
#define GETP()		((f & ~(FN | FZ)) | (IS_N ? FN : 0) | (IS_Z ? FZ : 0) | FU)
#define SETP(q)		(f = (q) & (FC | FI | FD | FV), nz = ((q) & FN ? 0x8000 : 0) | ((q) & FZ ? 0 : 0x4000))
#define CMP(r)		(f = (f & ~FC) | (r >= v), nz = (r - v) & 255)
#define ASL(v)		(f = (f & ~FC) | v >> 7, nz = v = v << 1 & 255)
#define LSR(v)		(f = (f & ~FC) | (v & 1), nz = v = v >> 1)
#define ROL(v)		(c = f & FC, f = (f & ~FC) | v >> 7, nz = v = (v << 1 | c) & 255)
#define ROR(v)		(c = f & FC, f = (f & ~FC) | (v & 1), nz = v = v >> 1 | c << 7)
#define ADD(v)		(c = A + (v) + (f & FC), f = (f & ~(FC | FV)) | c >> 8 | (~(A ^ (v)) & (A ^ c) & 0x80) >> 1, nz = A = c & 255)
#define ADC()		do { if (f & FD) c = add_dec(A, v, f & FC), A = c & 255, f = (f & ~(FC | FV)) | (c >> 8 & 255), nz = c >> 16; else ADD(v); } while (0)
#define SBC()		do { uint32_t d = f & FD ? sub_dec(A, v, f & FC) : 256, u = v ^ 255; ADD(u); if (d < 256) A = d; } while (0)
#define BR(e)		do { v = (int8_t)IMM(); if (e) v += PC, T += (v ^ PC) & 0xFF00 ? 2 : 1, PC = v & 0xFFFF; } while (0)
// the opcodes in their columns: one operation, all its addressings
#define ALU(o, OP)	case o + 0x09: v = IMM(); OP; break; \
	case o + 0x05: ZP(); v = R; OP; break;		case o + 0x15: ZPX(X); v = R; OP; break; \
	case o + 0x0D: ABS(); v = R; OP; break;		case o + 0x1D: ABSI(X, 0); v = R; OP; break;	case o + 0x19: ABSI(Y, 0); v = R; OP; break; \
	case o + 0x01: INDX(); v = R; OP; break;	case o + 0x11: INDY(0); v = R; OP; break;
#define RMW(o, OP)	case o + 0x06: ZP(); goto m##o;		case o + 0x16: ZPX(X); goto m##o;	case o + 0x0E: ABS(); goto m##o; \
	case o + 0x1E: ABSI(X, 1); m##o: v = R; W1(v); OP; W(v); break;
#define RMA(o, OP)	case o + 0x07: ZP(); goto n##o;		case o + 0x17: ZPX(X); goto n##o;	case o + 0x0F: ABS(); goto n##o; \
	case o + 0x1F: ABSI(X, 1); goto n##o;		case o + 0x1B: ABSI(Y, 1); goto n##o;		case o + 0x03: INDX(); goto n##o; \
	case o + 0x13: INDY(1); n##o: v = R; W1(v); OP; W(v); break;		// (undocumented: a read-modify-write and the ALU's in one)

// a frame: opcodes until the line in which VSYNC fell has ended
void vcs_t::run()
{
	uint32_t PC = pc, A = a, X = x, Y = y, f, nz, ea, v, c;
	SETP(p);
	frame = 0;
	do {
		switch (IMM()) {
		ALU(0x00, NZ(A |= v)) ALU(0x20, NZ(A &= v)) ALU(0x40, NZ(A ^= v)) ALU(0x60, ADC()) ALU(0xA0, NZ(A = v)) ALU(0xC0, CMP(A)) ALU(0xE0, SBC())
		RMW(0x00, ASL(v)) RMW(0x20, ROL(v)) RMW(0x40, LSR(v)) RMW(0x60, ROR(v)) RMW(0xC0, NZ(v = (v - 1) & 255)) RMW(0xE0, NZ(v = (v + 1) & 255))
		case 0x0A: T++; ASL(A); break;
		case 0x2A: T++; ROL(A); break;
		case 0x4A: T++; LSR(A); break;
		case 0x6A: T++; ROR(A); break;
		// STA, STX, STY
		case 0x85: ZP(); W(A); break;
		case 0x95: ZPX(X); W(A); break;
		case 0x8D: ABS(); W(A); break;
		case 0x9D: ABSI(X, 1); W(A); break;
		case 0x99: ABSI(Y, 1); W(A); break;
		case 0x81: INDX(); W(A); break;
		case 0x91: INDY(1); W(A); break;
		case 0x86: ZP(); W(X); break;
		case 0x96: ZPX(Y); W(X); break;
		case 0x8E: ABS(); W(X); break;
		case 0x84: ZP(); W(Y); break;
		case 0x94: ZPX(X); W(Y); break;
		case 0x8C: ABS(); W(Y); break;
		// LDX, LDY, CPX, CPY, BIT
		case 0xA2: NZ(X = IMM()); break;
		case 0xA6: ZP(); NZ(X = R); break;
		case 0xB6: ZPX(Y); NZ(X = R); break;
		case 0xAE: ABS(); NZ(X = R); break;
		case 0xBE: ABSI(Y, 0); NZ(X = R); break;
		case 0xA0: NZ(Y = IMM()); break;
		case 0xA4: ZP(); NZ(Y = R); break;
		case 0xB4: ZPX(X); NZ(Y = R); break;
		case 0xAC: ABS(); NZ(Y = R); break;
		case 0xBC: ABSI(X, 0); NZ(Y = R); break;
		case 0xE0: v = IMM(); CMP(X); break;
		case 0xE4: ZP(); v = R; CMP(X); break;
		case 0xEC: ABS(); v = R; CMP(X); break;
		case 0xC0: v = IMM(); CMP(Y); break;
		case 0xC4: ZP(); v = R; CMP(Y); break;
		case 0xCC: ABS(); v = R; CMP(Y); break;
		case 0x24: ZP(); goto bit;
		case 0x2C: ABS();
		bit: v = R; f = (f & ~FV) | (v & FV), nz = (v & 0x80) << 8 | (A & v ? 0x4000 : 0); break;
		// branches: one more taken, another to another page
		case 0x10: BR(!IS_N); break;
		case 0x30: BR(IS_N); break;
		case 0x50: BR(!(f & FV)); break;
		case 0x70: BR(f & FV); break;
		case 0x90: BR(!(f & FC)); break;
		case 0xB0: BR(f & FC); break;
		case 0xD0: BR(!IS_Z); break;
		case 0xF0: BR(IS_Z); break;
		// two cycles each
		case 0x18: T++; f &= ~FC; break;
		case 0x38: T++; f |= FC; break;
		case 0x58: T++; f &= ~FI; break;
		case 0x78: T++; f |= FI; break;
		case 0xB8: T++; f &= ~FV; break;
		case 0xD8: T++; f &= ~FD; break;
		case 0xF8: T++; f |= FD; break;
		case 0x88: T++; NZ(Y = (Y - 1) & 255); break;
		case 0xC8: T++; NZ(Y = (Y + 1) & 255); break;
		case 0xCA: T++; NZ(X = (X - 1) & 255); break;
		case 0xE8: T++; NZ(X = (X + 1) & 255); break;
		case 0xA8: T++; NZ(Y = A); break;
		case 0xAA: T++; NZ(X = A); break;
		case 0x98: T++; NZ(A = Y); break;
		case 0x8A: T++; NZ(A = X); break;
		case 0xBA: T++; NZ(X = sp); break;
		case 0x9A: T++; sp = X; break;
		case 0xEA: case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA: T++; break;
		// the stack and the jumps
		case 0x48: T++; PUSH(A); break;
		case 0x08: T++; PUSH(GETP() | FB); break;
		case 0x68: bus = read(PC), bus = read(0x100 | sp); NZ(A = PULL()); break;		// (the bits a TIA read leaves: these)
		case 0x28: T += 2; v = PULL(); SETP(v); break;
		case 0x20: ea = IMM(); T++; PUSH(PC >> 8); PUSH(PC & 255); PC = ea | read(PC) << 8; break;
		case 0x60: T += 3; PC = PULL(); PC |= PULL() << 8; PC = (PC + 1) & 0xFFFF; break;
		case 0x40: T += 2; v = PULL(); SETP(v); PC = PULL(); PC |= PULL() << 8; break;
		case 0x00: IMMS(); PUSH(PC >> 8); PUSH(PC & 255); PUSH(GETP() | FB); f |= FI; PC = read(0xFFFE); PC |= read(0xFFFF) << 8; break;
		case 0x4C: ABS(); PC = ea; break;
		case 0x6C: ABS(); PC = R; PC |= (bus = read((ea & 0xFF00) | ((ea + 1) & 255))) << 8; break;
		// the undocumented ones: SLO, RLA, SRE, RRA, DCP, ISC; NOPs that read; LAX, SAX; the immediates ANC, ALR, ARR, XAA, SBX;
		// LAS; SHY, SHX, AHX, TAS (they store with the address's high byte + 1)
		RMA(0x00, ASL(v); NZ(A |= v)) RMA(0x20, ROL(v); NZ(A &= v)) RMA(0x40, LSR(v); NZ(A ^= v)) RMA(0x60, ROR(v); ADC())
		RMA(0xC0, v = (v - 1) & 255; CMP(A)) RMA(0xE0, v = (v + 1) & 255; SBC())
		case 0xEB: v = IMMS(); SBC(); break;
		case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2: IMMS(); break;
		case 0x04: case 0x44: case 0x64: ZP(); R; break;
		case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4: ZPX(X); R; break;
		case 0x0C: ABS(); R; break;
		case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC: ABSI(X, 0); R; break;
		case 0xA7: ZP(); goto lax;
		case 0xB7: ZPX(Y); goto lax;
		case 0xAF: ABS(); goto lax;
		case 0xBF: ABSI(Y, 0); goto lax;
		case 0xA3: INDX(); goto lax;
		case 0xB3: INDY(0);
		lax: NZ(A = X = R); break;
		case 0xAB: NZ(A = X = (A | 0xEE) & IMMS()); break;
		case 0x87: ZP(); goto sax;
		case 0x97: ZPX(Y); goto sax;
		case 0x8F: ABS(); goto sax;
		case 0x83: INDX();
		sax: W(A & X); break;
		case 0x0B: case 0x2B: NZ(A &= IMMS()); f = (f & ~FC) | A >> 7; break;
		case 0x4B: A &= IMMS(); LSR(A); break;
		case 0x6B: A &= IMMS(); ROR(A); f = (f & ~(FC | FV)) | (A >> 6 & 1) | ((A >> 6 ^ A >> 5) & 1) << 6; break;
		case 0x8B: NZ(A = (A | 0xEE) & X & IMMS()); break;
		case 0xCB: v = IMMS(), X &= A; CMP(X); X = nz; break;
		case 0xBB: ABSI(Y, 0); NZ(A = X = sp = R & sp); break;
		case 0x9C: ABSI(X, 1); W(Y & ((ea >> 8) + 1)); break;
		case 0x9E: ABSI(Y, 1); W(X & ((ea >> 8) + 1)); break;
		case 0x9F: ABSI(Y, 1); W(A & X & ((ea >> 8) + 1)); break;
		case 0x93: INDY(1); W(A & X & ((ea >> 8) + 1)); break;
		case 0x9B: ABSI(Y, 1); sp = A & X; W(sp & ((ea >> 8) + 1)); break;
		default: PC--; if (T < 76) T = 76;		// it stops for good; the lines, the frames and ESC go on
		}
		if (T >= 76)
			eol();
	} while (!frame);
	pc = PC, a = A, x = X, y = Y, p = GETP();
}

// ---- the file's board
// Where the size leaves a choice, an instruction tells that only games of that board have (3F and 0840: two of them)
static const struct { uint8_t kind, n, b[5]; } sigs[] = {
	{K_E0, 3, {0x8D, 0xE0, 0x1F}}, {K_E0, 3, {0x8D, 0xE0, 0x5F}}, {K_E0, 3, {0x8D, 0xE9, 0xFF}}, {K_E0, 3, {0x0C, 0xE0, 0x1F}},
	{K_E0, 3, {0xAD, 0xE0, 0x1F}}, {K_E0, 3, {0xAD, 0xE9, 0xFF}}, {K_E0, 3, {0xAD, 0xED, 0xFF}}, {K_E0, 3, {0xAD, 0xF3, 0xBF}},
	{K_E7, 3, {0xAD, 0xE2, 0xFF}}, {K_E7, 3, {0xAD, 0xE5, 0xFF}}, {K_E7, 3, {0xAD, 0xE5, 0x1F}}, {K_E7, 3, {0xAD, 0xE7, 0x1F}},
	{K_E7, 3, {0x0C, 0xE7, 0x1F}}, {K_E7, 3, {0x8D, 0xE7, 0xFF}}, {K_E7, 3, {0x8D, 0xE7, 0x1F}},
	{K_FE, 5, {0x20, 0x00, 0xD0, 0xC6, 0xC5}}, {K_FE, 5, {0x20, 0xC3, 0xF8, 0xA5, 0x82}},		// Decathlon, Robot Tank
	{K_FE, 5, {0xD0, 0xFB, 0x20, 0x73, 0xFE}}, {K_FE, 5, {0x20, 0x00, 0xF0, 0x84, 0xD6}},		// Space Shuttle, Thwocker
	{K_FE, 5, {0xD0, 0xFB, 0x20, 0x68, 0xFE}}, {K_F8, 3, {0x8D, 0xF9, 0xFF}},		// the first in SECAM; Robot Tank again, on another board
	{K_EF, 3, {0x0C, 0xE0, 0xFF}}, {K_EF, 3, {0xAD, 0xE0, 0xFF}}, {K_EF, 3, {0x0C, 0xE0, 0x1F}}, {K_EF, 3, {0xAD, 0xE0, 0x1F}},
	{K_JANE, 4, {0xAD, 0xF1, 0xFF, 0x60}}, {K_FC, 5, {0x8D, 0xF8, 0x1F, 0x4A, 0x4A}}, {K_FC, 5, {0x8C, 0xF9, 0xFF, 0xAD, 0xFC}},	// Tarzan; 3-D Havoc
	{K_UA, 3, {0x8D, 0x40, 0x02}}, {K_UA, 3, {0xAD, 0x40, 0x02}}, {K_UA, 3, {0xBD, 0x1F, 0x02}},
	{K_UA, 3, {0x2C, 0xC0, 0x02}}, {K_UA, 3, {0x8D, 0xC0, 0x02}}, {K_0FA0, 3, {0x8D, 0xA0, 0x0F}},
	{K_CV, 3, {0x9D, 0xFF, 0xF3}}, {K_CV, 3, {0x99, 0x00, 0xF4}},
	{K_3F, 2, {0x85, 0x3F}}, {K_0840, 3, {0xAD, 0x00, 0x08}}, {K_0840, 3, {0xAD, 0x40, 0x08}} };
static bool has(int kind)
{
	int n = kind == K_3F || kind == K_0840 ? 2 : 1;
	for (auto &s : sigs)
		if (s.kind == kind)
			for (uint32_t o = 0, i; o + s.n <= vcs->size; o++) {
				for (i = 0; i < s.n && vcs->rom(o + i) == s.b[i]; i++);
				if (i == s.n && !--n)
					return true;
			}
	return false;
}
static int board()		// -1: none has that size
{
	static const uint8_t order[] = {K_E0, K_UA, K_0FA0, K_F8, K_FE, K_E7, K_FC, K_3F, K_0840};	// 8K: any of them; 16K: JANE, then from E7 on; more: from FC
	uint32_t n = vcs->size, i = n == 8192 ? 0 : n == 16384 ? 5 : 6;
	int k = n == 8192 ? K_F8 : n == 16384 ? K_F6 : n == 32768 ? K_F4 : n != 65536 ? -1 : has(K_EF) ? K_EF : K_F0;
	if (n == 2048 || n == 4096)
		return has(K_CV) ? K_CV : n == 2048 ? K_2K : K_4K;
	if (n == 12288)
		return K_FA;
	if (n - 10240 <= 256)			// 8K, the DPC's 2K, and sometimes its random numbers
		return K_DPC;
	if (k >= 0) {					// the extra RAM hides each bank's first 256 bytes: the dump has the same 128 twice there (Stella's test)
		uint32_t o = 128;
		while (o < n && vcs->rom(o) == vcs->rom(o - 128))
			o += (o & 127) == 127 ? 4096 - 127 : 1;
		if (o >= n) {
			vcs->sc = 128;
			return k;
		}
	}
	if (n == 16384 && has(K_JANE))
		return K_JANE;
	for (; i < (n == 8192 ? 9 : 8); i++)
		if (n % 2048 == 0 && n <= 524288 && has(order[i]))
			return order[i];
	return k;
}

const char *vcs_open(void *heap, uint8_t *ram, const uint16_t *list, uintptr_t base, uint32_t size)
{
	static_assert(sizeof(vcs_t) <= CV_HEAP && offsetof(vcs_t, kind) == 0, "the 2600's state in the core's heap, the board first (bus_sim.mjs, nestest)");
	vcs_t *s = vcs = (vcs_t *)heap;
	memset(s, 0, sizeof *s);
	s->list = list, s->base = base, s->size = size;
	s->card.m = ram, s->card.out = 0xFF, s->card.pin = 12;
	int k = board();
	if (k < 0)
		return "Not a 2600 cartridge's size";
	s->kind = k;
	// Does the program look for a second button? Then it tests INPT1, $09 or $39, and the fire button, INPT4, $0C or $3C (two's bits 0, 1): BIT, AND, LDY,
	// LDA, LDX, then BPL, BMI, BNE, AND #, ROL, ROR, STY, STA, STX (as Stella tells a Genesis pad's games). Without fire it is a paddle game: a paddle at
	// its far stop is 228, as an empty line is, and Astroblast takes a line that charges for a paddle (its LDA INPT4, AND INPT5 isn't in the list; nor is
	// LDA INPT4,X, in a 4 in 1 with two paddle games). On CBS's board it is Omega Race, for the Booster Grip: its lines are open, and a button charges one
	uint32_t w = 0, two = 0;
	for (uint32_t i = 0; i < size && two < 3; i++) {
		w = w << 8 | s->rom(i);
		uint32_t o = w >> 16 & 255, n = w >> 8 & 255, t = w & 255;
		if ((o - 0x24 < 2 || o - 0xA4 < 3) && ((t & 0xDF) == 0x10 || t == 0xD0 || t == 0x29 || (t & 0xBF) == 0x2A || t - 0x8C < 3))
			two |= (n == 9 || n == 0x39) | (n == 12 || n == 0x3C) << 1;
	}
	s->own = two < 3 ? 15 : k == K_FA ? 16 : 0;
	int b = spots[k].b;
	s->bank = b && s->rom(b * 4096 + 0xFFD) & 16 ? b : 0;	// (Racer's last bank has no start address in the window: its first has)
	s->e0[0] = 4, s->e0[1] = 5, s->e0[2] = 6;
	s->lat[0] = s->lat[1] = 0x80;
	s->tsh = 10, s->tval = 255;
	s->dirty = P0 | P1 | M0 | M1 | BL | PF;
	s->drnd = 1;
	memset(s->now, 255, sizeof s->now), memset(s->hm, 8, sizeof s->hm);
	for (auto &c : s->ch)
		c.p4 = 15, c.p5 = 31, c.p9 = 511;
	s->remap();
	s->sp = 0xFD, s->p = FI;
	s->pc = s->read(0xFFFC);
	s->pc |= s->read(0xFFFD) << 8;
	s->T = 0;
	return NULL;
}

void vcs_main(void)
{
	// the GTIA's hue for a TIA's: a PAL game on an NTSC GTIA; an NTSC game on a PAL one; PAL on PAL (NTSC on NTSC is the same byte)
	static const uint8_t hues[3][16] = {{0, 0, 15, 13, 2, 11, 4, 11, 5, 10, 6, 9, 7, 8, 0, 0},
		{0, 14, 15, 3, 3, 4, 5, 6, 7, 8, 9, 9, 10, 10, 11, 13}, {0, 0, 13, 10, 15, 9, 3, 9, 4, 9, 5, 8, 6, 7, 0, 0}};
	vcs_t *s = vcs;
	cv.sw = 0x3F;				// both difficulties B, colour
	do {
		uint32_t m = cv.mach ? cv.mach : VID_M_NTSC_GTIA, pal = m & VID_M_PAL_ANTIC;
		cv.y0 = pal ? 0 : 8, cv.ny = pal ? 239 : 224;
		s->first = !s->pal ? 23 : pal ? 40 : 46;		// where most games' pictures fit (the design's section 5)
		s->hue = !(m & VID_M_NTSC_GTIA) ? hues[1 + s->pal] : s->pal ? hues[0] : NULL;
		cv.sw ^= cv.key == 0x00 ? 0x40 : cv.key == 0x28 ? 0x80 : cv.key == 0x12 ? 8 : 0;	// L, R: difficulty; C: colour, black and white
		for (int i = 0; i < 2; i++)
			s->lat[i] &= cv.raw[RAW_TRIG0 + i] << 7;
		// INPT0-3 are POT1, 0, 3, 2: each port's pins 5 and 9, the same on both machines. A Joy2B+'s lines rest charged and its button grounds one: 2
		// pin 9, 3 pin 5; SHIFT grounds port 1's pin 9, SPACE port 2's. A plain stick's never charge: they count as charged if the program looks
		// for that button, until a count says that something is there
		uint32_t down = vpad_b(cv.raw);
		down = (down & 1) << 1 | (down & 2) << 2;
		if (cv.key == 0x3E)							// S, the ports changed over: what their lines were seen to have goes with them
			s->own = (s->own & 16) | (s->own & 3) << 2 | (s->own >> 2 & 3);
		for (uint32_t i = 0; i < 4; i++) {
			uint32_t p = cv.raw[RAW_POT0 + (i ^ 1)];
			s->own |= (p < VPAD_POT_OPEN) << i;
			p = down >> i & 1 ? VPAD_POT_OPEN : s->own >> i & 1 ? p : 0;
			s->pot[i] = s->own & 16 ? (p < VPAD_POT_OPEN) * VPAD_POT_OPEN : p;
		}
		if (s->t0 + s->T - s->mt > 99999)				// the last HMOVE's age, in clocks, would leave an int after ten minutes
			s->mt += 65536;							// (a multiple of 4 cycles: the stars go by its pulses' phase)
		s->run();
		if ((cv.k >= 287) == s->pal || s->frame > 1)	// eight frames in a row of the other standard's length
			s->npal = 0;
		else if (++s->npal == 8)
			s->pal ^= 1, s->npal = 0;
	} while (!cv_frame());
}
