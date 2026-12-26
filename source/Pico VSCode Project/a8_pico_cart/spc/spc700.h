/**
 * The Super Nintendo's sound processor, the SPC700: snes_spc 0.9.0's SPC_CPU.h (ec8ee2b), in C, for spc.c alone, which has the memory (rd, wr) and the
 * times. What is changed: UPSTREAM.md.
 *
 * Copyright (C) 2004-2007 Shay Green. This module is free software; you can redistribute it and/or modify it under the terms of the GNU Lesser General
 * Public License as published by the Free Software Foundation; either version 2.1 of the License, or (at your option) any later version. This module is
 * distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
 * PARTICULAR PURPOSE. See the GNU Lesser General Public License for more details: LICENSE.
 */

// A read or a write some clocks before the instruction's last one, which is time; the address is cut to 16 bits in there
#define RD(t, a)	rd(a, time + (t))
#define WR(t, a, d)	wr(a, d, time + (t))
#define W16(a)		(ram[a] | ram[(a) + 1] << 8)	// the program's own words and pointers, past the registers; to 2 bytes over the 64K's end
#define DP(a)		(dp + (uint8_t)(a))
#define PUSH(v)		(ram[0x100 + sp] = (v), sp = (uint8_t)(sp - 1))
#define PUSH16(v)	do { int v_ = (v); PUSH(v_ >> 8); PUSH(v_); } while (0)
#define POP()		(sp = (uint8_t)(sp + 1), ram[0x100 + sp])
#define BLIND		0x2000		// with the data of a write whose instruction didn't read the place first: such a one doesn't clear a timer's count

// The flags. psw holds V, B, H and I; nz: bit 7 or 11 is N, Z is the low byte 0; c: bit 8 is C; dp: the direct page
enum { V40 = 0x40, P20 = 0x20, B10 = 0x10, H08 = 0x08, I04 = 0x04, Z02 = 0x02, NEG = 0x880 };
#define GET_PSW()	((psw & (V40 | B10 | H08 | I04)) | (c >> 8 & 1) | (dp >> 3 & P20) | ((nz >> 4 | nz) & 0x80) | ((uint8_t)nz ? 0 : Z02))
#define SET_PSW(v)	(psw = (v), c = psw << 8, dp = psw << 3 & 0x100, nz = (psw << 4 & 0x800) | (~psw & Z02))

#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"		// (cases that share an end run on into it)
// Runs until the next instruction would end after the time 0; it is left for the next field
static FAST void spc700(void)
{
	uint8_t *const ram = RAM;
	int time = cpu.time, pc = cpu.pc, a = cpu.a, x = cpu.x, y = cpu.y, sp = cpu.sp, psw, c, nz, dp, t;
	SET_PSW(cpu.psw);
	for (;;) {
		unsigned op = ram[pc = (uint16_t)pc], data;
		if ((time += cycles[op]) > 0) {
			time -= cycles[op];
			break;
		}
		data = ram[++pc];		// the first operand; pc goes past it (NEXT) or stays
#define NEXT		{ pc++; continue; }
#define BRANCH(cond)	{ pc++; if (cond) pc += (int8_t)data; else time -= 2; continue; }
#define CBRANCH(cond)	{ if (cond) pc += (int8_t)ram[pc + 1]; else time -= 2; pc += 2; continue; }
		switch (op) {
		case 0xF0: BRANCH(!(uint8_t)nz)			// BEQ, BNE, BMI, BPL, BCS, BCC, BVS, BVC, BRA
		case 0xD0: BRANCH((uint8_t)nz)
		case 0x30: BRANCH(nz & NEG)
		case 0x10: BRANCH(!(nz & NEG))
		case 0xB0: BRANCH(c & 0x100)
		case 0x90: BRANCH(!(c & 0x100))
		case 0x70: BRANCH(psw & V40)
		case 0x50: BRANCH(!(psw & V40))
		case 0x2F: BRANCH(1)

// Addresses by the opcode's distance from the immediate one's; data is the operand's address at the end
#define MODES(op)	\
		case op - 0x02: data = x + dp, pc--; goto at_##op;					/* (X) */ \
		case op + 0x0F: data = W16(DP(data)) + y; goto at_##op;				/* (dp)+Y */ \
		case op - 0x01: data = W16(DP(data + x)); goto at_##op;				/* (dp+X) */ \
		case op + 0x0E: data += y; goto abs_##op;							/* abs+Y */ \
		case op + 0x0D: data += x;						/* abs+X */ \
		case op - 0x03: abs_##op: data += ram[++pc] << 8; goto at_##op;		/* abs */ \
		case op + 0x0C: data += x;						/* dp+X */
#define MODES_DP(op)	MODES(op) case op - 0x04: data = DP(data); at_##op:

		case 0xE4: a = nz = RD(0, DP(data)); NEXT								// MOV A,dp: most of all, a timer's count
		MODES(0xE8) data = DP(data); at_0xE8: data = RD(0, data);	// MOV A,
		case 0xE8: a = nz = data; NEXT
		case 0xBF: a = nz = RD(-1, x + dp), x = (uint8_t)(x + 1); continue;		// MOV A,(X)+
		case 0xF9: data += y;
		case 0xF8: x = nz = RD(0, DP(data)); NEXT								// MOV X,
		case 0xE9: data = RD(0, W16(pc)), pc++;
		case 0xCD: x = nz = data; NEXT
		case 0xFB: data += x;
		case 0xEB: y = nz = RD(0, DP(data)); NEXT								// MOV Y,
		case 0xEC: data = RD(0, W16(pc)), pc++;
		case 0x8D: y = nz = data; NEXT

		case 0xC4: WR(0, DP(data), a); NEXT										// MOV ,A
		MODES(0xC8) data = DP(data); at_0xC8: WR(0, data, a); NEXT
		case 0xAF: WR(0, x + dp, a + BLIND), x = (uint8_t)(x + 1); continue;
		case 0xCC: WR(0, W16(pc), y), pc += 2; continue;						// MOV ,Y
		case 0xDB: data += x;
		case 0xCB: WR(0, DP(data), y); NEXT
		case 0xC9: WR(0, W16(pc), x), pc += 2; continue;						// MOV ,X
		case 0xD9: data += y;
		case 0xD8: WR(0, DP(data), x); NEXT
		case 0xFA: data = RD(-2, DP(data)) + BLIND;			// MOV dp,dp
		case 0x8F: WR(0, DP(ram[pc + 1]), data), pc += 2; continue;				// MOV dp,#

		case 0x7D: a = nz = x; continue;										// between the registers
		case 0xDD: a = nz = y; continue;
		case 0x5D: x = nz = a; continue;
		case 0xFD: y = nz = a; continue;
		case 0x9D: x = nz = sp; continue;
		case 0xBD: sp = x; continue;

#define LOGIC(op, func)	\
		MODES_DP(op) data = RD(0, data); \
		case op: nz = a func##= data; NEXT \
		case op + 0x11: data = RD(-2, y + dp), t = x + dp; goto to_##op;		/* (X),(Y) */ \
		case op + 0x01: data = RD(-3, DP(data));				/* dp,dp */ \
		case op + 0x10: t = DP(ram[pc + 1]), pc += 2;							/* dp,# */ \
		to_##op: nz = data func RD(-1, t); WR(0, t, nz); continue;
		LOGIC(0x28, &)
		LOGIC(0x08, |)
		LOGIC(0x48, ^)

#define COMPARE(r, d)	{ nz = (r) - (d), c = ~nz, nz &= 0xFF; }
		MODES_DP(0x68) data = RD(0, data);					// CMP A,
		case 0x68: COMPARE(a, data) NEXT
		case 0x79: data = RD(-2, y + dp); COMPARE(RD(-1, x + dp), (int)data) continue;
		case 0x69: data = RD(-3, DP(data));
		case 0x78: pc++; COMPARE(RD(-1, DP(ram[pc])), (int)data) NEXT
		case 0x3E: data = RD(0, DP(data)); COMPARE(x, data) NEXT				// CMP X,
		case 0x1E: data = RD(0, W16(pc)), pc++;
		case 0xC8: COMPARE(x, data) NEXT
		case 0x7E: data = RD(0, DP(data)); COMPARE(y, data) NEXT				// CMP Y,
		case 0x5E: data = RD(0, W16(pc)), pc++;
		case 0xAD: COMPARE(y, data) NEXT

		case 0xB9: case 0x99: pc--, data = RD(-2, y + dp), t = x + dp; goto adc_at;	// ADC, SBC: (X),(Y); t is where the sum goes, -1 A
		case 0xA9: case 0x89: data = RD(-3, DP(data));		// dp,dp
		case 0xB8: case 0x98: t = DP(ram[++pc]);								// dp,#
		adc_at: nz = RD(-1, t); goto adc;
		case 0xA6: case 0x86: data = x + dp, pc--; goto adc_rd;
		case 0xB7: case 0x97: data = W16(DP(data)) + y; goto adc_rd;
		case 0xA7: case 0x87: data = W16(DP(data + x)); goto adc_rd;
		case 0xB6: case 0x96: data += y; goto adc_abs;
		case 0xB5: case 0x95: data += x;
		case 0xA5: case 0x85: adc_abs: data += ram[++pc] << 8; goto adc_rd;
		case 0xB4: case 0x94: data += x;
		case 0xA4: case 0x84: data = DP(data);
		adc_rd: data = RD(0, data);
		case 0xA8: case 0x88: t = -1, nz = a;
		adc: {
			if (op >= 0xA0)
				data ^= 0xFF;
			int f = data ^ nz;
			nz += data + (c >> 8 & 1), f ^= nz;
			psw = (psw & ~(V40 | H08)) | (f >> 1 & H08) | ((f + 0x80) >> 2 & V40), c = nz;
			if (t < 0)
				a = (uint8_t)nz;
			else
				WR(0, t, nz);
			NEXT
		}

		case 0xBC: nz = a + 1, a = (uint8_t)nz; continue;						// INC, DEC
		case 0x3D: nz = x + 1, x = (uint8_t)nz; continue;
		case 0xFC: nz = y + 1, y = (uint8_t)nz; continue;
		case 0x9C: nz = a - 1, a = (uint8_t)nz; continue;
		case 0x1D: nz = x - 1, x = (uint8_t)nz; continue;
		case 0xDC: nz = y - 1, y = (uint8_t)nz; continue;
		case 0x8C: case 0xAC: data = W16(pc), pc++; goto inc;
		case 0x9B: case 0xBB: data += x;
		case 0x8B: case 0xAB: data = DP(data);
		inc: nz = RD(-1, data) + (op >> 4 & 2) - 1; WR(0, data, nz); NEXT

		case 0x5C: c = 0;									// LSR A, ROR A
		case 0x7C: nz = (c >> 1 & 0x80) | a >> 1, c = a << 8, a = nz; continue;
		case 0x1C: c = 0;									// ASL A, ROL A
		case 0x3C: nz = a << 1 | (c >> 8 & 1), c = a << 1, a = (uint8_t)nz; continue;
		case 0x0C: c = 0;									// ASL, ROL
		case 0x2C: data = W16(pc), pc++; goto rol;
		case 0x1B: c = 0;
		case 0x3B: data += x; goto rol_dp;
		case 0x0B: c = 0;
		case 0x2B: rol_dp: data = DP(data);
		rol: nz = c >> 8 & 1, c = RD(-1, data) << 1, nz |= c; WR(0, data, nz); NEXT
		case 0x4C: c = 0;									// LSR, ROR
		case 0x6C: data = W16(pc), pc++; goto ror;
		case 0x5B: c = 0;
		case 0x7B: data += x; goto ror_dp;
		case 0x4B: c = 0;
		case 0x6B: ror_dp: data = DP(data);
		ror: t = RD(-1, data), nz = (c >> 1 & 0x80) | t >> 1, c = t << 8; WR(0, data, nz); NEXT
		case 0x9F: nz = a = a >> 4 | (uint8_t)(a << 4); continue;				// XCN

		case 0xBA: a = RD(-2, DP(data)), y = RD(0, DP(data + 1)), nz = (a & 0x7F) | a >> 1 | y; NEXT		// MOVW
		case 0xDA: WR(-1, DP(data), a), WR(0, DP(data + 1), y + BLIND); NEXT
		case 0x3A: case 0x1A:													// INCW, DECW
			t = RD(-3, DP(data)) + (op >> 4 & 2) - 1, nz = (t >> 1 | t) & 0x7F;
			WR(-2, DP(data), t);
			t = (uint8_t)((t >> 8) + RD(-1, DP(data + 1))), nz |= t;
			WR(0, DP(data + 1), t);
			NEXT
		case 0x7A: case 0x9A: {													// ADDW, SUBW
			int lo = RD(-2, DP(data)), hi = RD(0, DP(data + 1)), f;
			if (op == 0x9A)
				lo = (lo ^ 0xFF) + 1, hi ^= 0xFF;
			lo += a, c = y + hi + (lo >> 8), f = hi ^ y ^ c;
			psw = (psw & ~(V40 | H08)) | (f >> 1 & H08) | ((f + 0x80) >> 2 & V40);
			a = (uint8_t)lo, y = (uint8_t)c, nz = ((lo >> 1 | lo) & 0x7F) | y;
			NEXT
		}
		case 0x5A:																// CMPW
			t = a - RD(-1, DP(data)), nz = (t >> 1 | t) & 0x7F, t = y + (t >> 8) - RD(0, DP(data + 1));
			nz = (nz | t) & 0xFF, c = ~t;
			NEXT

		case 0xCF: t = y * a, a = (uint8_t)t, y = t >> 8, nz = ((t >> 1 | t) & 0x7F) | y; continue;			// MUL
		case 0x9E: {															// DIV: past 9 bits of result, what the chip makes of it
			unsigned ya = y << 8 | a;
			psw = (psw & ~(H08 | V40)) | (y >= x ? V40 : 0) | ((y & 15) >= (x & 15) ? H08 : 0);
			if (y < x * 2)
				a = udiv(ya, x), y = ya - a * x;
			else
				ya -= x << 9, t = udiv(ya, 256 - x), a = 255 - t, y = x + ya - t * (256 - x);
			nz = a = (uint8_t)a, y = (uint8_t)y;
			continue;
		}
		case 0xDF:																// DAA, DAS
			if (a > 0x99 || c & 0x100)
				a += 0x60, c = 0x100;
			if ((a & 15) > 9 || psw & H08)
				a += 6;
			nz = a, a = (uint8_t)a;
			continue;
		case 0xBE:
			if (a > 0x99 || !(c & 0x100))
				a -= 0x60, c = 0;
			if ((a & 15) > 9 || !(psw & H08))
				a -= 6;
			nz = a, a = (uint8_t)a;
			continue;

		case 0x03: case 0x23: case 0x43: case 0x63: case 0x83: case 0xA3: case 0xC3: case 0xE3:				// BBS, BBC
			CBRANCH(RD(-4, DP(data)) >> (op >> 5) & 1)
		case 0x13: case 0x33: case 0x53: case 0x73: case 0x93: case 0xB3: case 0xD3: case 0xF3:
			CBRANCH(!(RD(-4, DP(data)) >> (op >> 5) & 1))
		case 0xDE: data += x;								// CBNE
		case 0x2E: CBRANCH(RD(-4, DP(data)) != a)
		case 0x6E: t = RD(-4, DP(data)) - 1; WR(-3, DP(data), t + BLIND); CBRANCH(t)						// DBNZ
		case 0xFE: y = (uint8_t)(y - 1); BRANCH(y)

		case 0x1F: pc = (uint16_t)(W16(pc) + x);				// JMP, CALL, PCALL, TCALL, BRK, RET, RETI
		case 0x5F: pc = W16(pc); continue;
		case 0x3F: PUSH16(pc + 2); pc = W16(pc); continue;
		case 0x4F: PUSH16(pc + 1); pc = 0xFF00 | data; continue;
		case 0x01: case 0x11: case 0x21: case 0x31: case 0x41: case 0x51: case 0x61: case 0x71:
		case 0x81: case 0x91: case 0xA1: case 0xB1: case 0xC1: case 0xD1: case 0xE1: case 0xF1:
			PUSH16(pc); pc = W16(0xFFDE - (op >> 3)); continue;
		case 0x0F: PUSH16(pc); PUSH(GET_PSW()); psw = (psw | B10) & ~I04, pc = W16(0xFFDE); continue;
		case 0x7F: t = POP(); SET_PSW(t);
		case 0x6F: pc = POP(); pc |= POP() << 8; continue;

		case 0x8E: t = POP(); SET_PSW(t); continue;								// POP, PUSH
		case 0xAE: a = POP(); continue;
		case 0xCE: x = POP(); continue;
		case 0xEE: y = POP(); continue;
		case 0x0D: PUSH(GET_PSW()); continue;
		case 0x2D: PUSH(a); continue;
		case 0x4D: PUSH(x); continue;
		case 0x6D: PUSH(y); continue;

		case 0x02: case 0x22: case 0x42: case 0x62: case 0x82: case 0xA2: case 0xC2: case 0xE2:				// SET1, CLR1
		case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
			t = 1 << (op >> 5), data = DP(data);
			WR(0, data, (RD(-1, data) & ~t) | (op & 0x10 ? 0 : t));
			NEXT
		case 0x0E: case 0x4E:													// TSET1, TCLR1
			data = W16(pc), pc += 2, t = RD(-2, data), nz = (uint8_t)(a - t);
			WR(0, data, (t & ~a) | (op == 0x0E ? a : 0));
			continue;
#define BIT(t)		(data = W16(pc), pc += 2, RD(t, data & 0x1FFF) >> (data >> 13) << 8)						// a bit of the first 8K, where C is
		case 0x4A: c &= BIT(0); continue;										// AND1, OR1, EOR1, NOT1, MOV1
		case 0x6A: c &= ~BIT(0); continue;
		case 0x0A: c |= BIT(-1); continue;
		case 0x2A: c |= ~BIT(-1); continue;
		case 0x8A: c ^= BIT(-1); continue;
		case 0xAA: c = BIT(0); continue;
		case 0xEA: data = W16(pc), pc += 2, t = data & 0x1FFF; WR(0, t, RD(-1, t) ^ 1 << (data >> 13)); continue;
		case 0xCA: data = W16(pc), pc += 2, t = data & 0x1FFF, data >>= 13;
			WR(0, t, ((RD(-2, t) & ~(1 << data)) | (c >> 8 & 1) << data) + BLIND);
			continue;

		case 0x60: c = 0; continue;												// CLRC, SETC, NOTC, CLRV, CLRP, SETP, EI, DI, NOP
		case 0x80: c = 0x100; continue;
		case 0xED: c ^= 0x100; continue;
		case 0xE0: psw &= ~(V40 | H08); continue;
		case 0x20: dp = 0; continue;
		case 0x40: dp = 0x100; continue;
		case 0xA0: psw |= I04; continue;
		case 0xC0: psw &= ~I04; continue;
		case 0x00: continue;
		case 0xEF: case 0xFF: pc--, time = 0; goto out;							// SLEEP, STOP: for good; the DSP goes on
		}
	}
out:
	cpu.time = time, cpu.pc = pc, cpu.a = a, cpu.x = x, cpu.y = y, cpu.sp = sp, cpu.psw = GET_PSW();
}
