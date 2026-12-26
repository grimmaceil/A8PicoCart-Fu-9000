/**
 * The Master System's Z80 (sms.h: z80_run, z80_int), in the shape of A8Pico-CPM's engine/z80.c. The register pairs, the flags' names,
 * the rotations, DAA and the block opcodes follow it:
 *     Copyright (c) 2026 Juergen Leber, https://github.com/JuergenLeber/A8Pico-CPM 5b93664, MIT License (LICENSE, beside this file)
 * Modified 2026 for A8PicoCart, under the same licence, for speed on a Cortex-M0+: 1.1 ms a frame, less than half the original's. What differs:
 *   - a jump table of 256 labels, not groups decoded by fields. A common opcode ends in its own fetch and jump: a NOP is 12 instructions
 *   - the PC, the clocks left, A, F and the map stay in registers for a whole run
 *   - the flags by tables of the result and of the carries
 *   - memory read in place through 512-byte pieces, since a game's sectors lie scattered in the flash: one load more than flat memory.
 *     A write and the ports are calls: rarer, and the mappers are there
 *   - the clocks count down to the line's end, and nothing asks for an interrupt between two opcodes: EI and OUT, which can let one in, end the
 *     run themselves
 *   - R is a quarter of the clocks run, not a count of opcodes; what is written to it is lost (games take a random number from it)
 *   - no MEMPTR: the undocumented bits 3 and 5 of F aren't the chip's after BIT n,(HL), nor after CP, which has them from the result here
 * Right by zexdoc, all 67 groups (tests/sms/run_zex.sh)
 */
#include "sms.h"
#ifndef Z80_IM
#define Z80_IM(y)			// (what ../ay/z80run.c, which has this file once more, wants to know)
#endif

enum { CF = 1, NF = 2, PF = 4, XF = 8, HF = 16, YF = 32, ZF = 64, SF = 128 };		// F. PF is the overflow too; X, Y: the result's bits 3, 5

// Flags by a result i: S Z Y X; with the parity; all but C of INC and DEC. HVC by the carries i = a ^ v ^ (a + v), nine bits: H is the one into
// bit 4, C into bit 8, V where those into bits 7 and 8 differ. ADC's, SUB's and the 16-bit ones' (their high bytes) are the same
#define SZ(i)		(((i) & (SF | YF | XF)) | ((i) ? 0 : ZF))
#define SZP(i)		(SZ(i) | (0x9669 >> (((i) ^ (i) >> 4) & 15) & 1) << 2)
#define HVC(i)		(((i) & HF) | (i) >> 8 | (((i) ^ (i) >> 1) >> 7 & 1) << 2)
#define INC(i)		(SZ(i) | ((i) & 15 ? 0 : HF) | ((i) == 0x80 ? PF : 0))
#define DEC(i)		(SZ(i) | NF | (((i) & 15) == 15 ? HF : 0) | ((i) == 0x7F ? PF : 0))
#define T4(F, i)	F((i)), F((i + 1)), F((i + 2)), F((i + 3))
#define T16(F, i)	T4(F, i), T4(F, i + 4), T4(F, i + 8), T4(F, i + 12)
#define T64(F, i)	T16(F, i), T16(F, i + 16), T16(F, i + 32), T16(F, i + 48)
#define T256(F, i)	T64(F, i), T64(F, i + 64), T64(F, i + 128), T64(F, i + 192)
static const uint8_t sz[256] = {T256(SZ, 0)}, szp[256] = {T256(SZP, 0)}, hvc[512] = {T256(HVC, 0), T256(HVC, 256)}, inc[256] = {T256(INC, 0)}, dec[256] = {T256(DEC, 0)};

void z80_int(sms_t *s, uint32_t pc)
{
	s->iff &= pc == 0x66 ? 2 : 0;		// (HALT's bit too.) The NMI keeps IFF2 for its RETN
	sms_wr(s, (uint16_t)(s->sp - 1), s->pc >> 8), sms_wr(s, s->sp -= 2, (uint8_t)s->pc);
	s->pc = pc;
}

#define RD(a)		({ uint32_t a_ = (a); (uint32_t)map[a_ >> 9][a_]; })
#define FETCH()		RD(pc++)
#define IMM16		({ uint32_t l_ = FETCH(); l_ | FETCH() << 8; })
// An opcode's end: it took n clocks, on to the next. NEXTR, a rarer one's, goes to one copy of that: no slower a frame, and smaller
#define GO			do { op = FETCH(); goto *tab[op]; } while (0)
#define NEXT(n)		do { if ((t -= (n)) <= 0) goto out; GO; } while (0)
#define NEXTR(n)	do { t -= (n); goto next; } while (0)
// The run ends once `n` clocks more are used: the rest is put aside
#define STOP(n)		(z->rest += t - (n), t = (n))
#define B_			z->r[1]
#define C_			z->r[0]
#define D_			z->r[3]
#define E_			z->r[2]
#define H_			z->r[5]
#define L_			z->r[4]
#define HLP			({ uint32_t h_ = z->hl; RD(h_); })
#define ADDC(v, c)	do { uint32_t v_ = (v), r_ = a + v_ + (c); f = hvc[a ^ v_ ^ r_] | sz[(uint8_t)r_]; a = (uint8_t)r_; } while (0)
#define SUBC(v, c, W)	do { uint32_t v_ = (v), r_ = a - v_ - (c); f = hvc[(a ^ v_ ^ r_) & 0x1FF] | sz[(uint8_t)r_] | NF; W; } while (0)
#define ADD(v)		ADDC(v, 0)
#define ADC(v)		ADDC(v, (f & CF))
#define SUB(v)		SUBC(v, 0, a = (uint8_t)r_)
#define SBC(v)		SUBC(v, (f & CF), a = (uint8_t)r_)
#define CP(v)		SUBC(v, 0, )
#define AND(v)		do { a &= (v); f = szp[a] | HF; } while (0)
#define XOR(v)		do { a ^= (v); f = szp[a]; } while (0)
#define OR(v)		do { a |= (v); f = szp[a]; } while (0)
#define ADDHL(d, v)	do { uint32_t h_ = (d), v_ = (v), r_ = h_ + v_; \
		f = (f & (SF | ZF | PF)) | ((h_ ^ v_ ^ r_) >> 8 & HF) | r_ >> 16 | (r_ >> 8 & (YF | XF)); (d) = r_; } while (0)
#define PUSH(v)		do { uint32_t v_ = (v), s_ = z->sp; sms_wr(z, (uint16_t)(s_ - 1), v_ >> 8); \
		s_ = (uint16_t)(s_ - 2); z->sp = s_; sms_wr(z, s_, (uint8_t)v_); } while (0)
#define POP			({ uint32_t s_ = z->sp, v_ = RD(s_); s_ = (uint16_t)(s_ + 1); v_ |= RD(s_) << 8; z->sp = s_ + 1; v_; })
#define JR			(pc = (uint16_t)(pc + 1 + (int8_t)RD(pc)))
#define JRC(c)		do { if (c) { JR; NEXT(12); } pc++; NEXT(7); } while (0)
#define JPC(c)		do { if (c) { uint32_t n_ = RD(pc) | RD(pc + 1) << 8; pc = n_; } else pc += 2; NEXT(10); } while (0)
#define CALLC(c)	do { if (c) goto call; pc += 2; NEXT(10); } while (0)
#define RETC(c)		do { if (c) { pc = POP; NEXT(11); } NEXT(5); } while (0)

static uint32_t rot(uint32_t y, uint32_t v, uint32_t c)		// RLC RRC RL RR SLA SRA SLL SRL: the result | the flags << 8
{
	uint32_t o = y & 1 ? v & 1 : v >> 7;
	switch (y) {
	case 0: v = v << 1 | o; break;
	case 1: v = v >> 1 | o << 7; break;
	case 2: v = v << 1 | c; break;
	case 3: v = v >> 1 | c << 7; break;
	case 4: v = v << 1; break;
	case 5: v = v >> 1 | (v & 0x80); break;
	case 6: v = v << 1 | 1; break;
	default: v = v >> 1;
	}
	v &= 0xFF;
	return v | (szp[v] | o) << 8;
}

// t the clocks left, op the opcode. The clocks are the whole opcode's, whatever is inside: the line is the unit of time, and only a status
// read asks where in it (sms_in's third argument)
int z80_run(sms_t *const z, int t)
{
	// oXX: opcode $XX; lDS: LD D,S; aNS: ADD ADC SUB SBC AND XOR OR CP by N, with S; both by the opcode's numbers, B C D E H L (HL) A
#define N8(p)	&&p##0, &&p##1, &&p##2, &&p##3, &&p##4, &&p##5, &&p##6, &&p##7
#define N16(p)	N8(p), &&p##8, &&p##9, &&p##A, &&p##B, &&p##C, &&p##D, &&p##E, &&p##F
	static const void *const tab[256] = {
		N16(o0), N16(o1), N16(o2), N16(o3), N8(l0), N8(l1), N8(l2), N8(l3), N8(l4), N8(l5), N8(l6), N8(l7),
		N8(a0), N8(a1), N8(a2), N8(a3), N8(a4), N8(a5), N8(a6), N8(a7), N16(oC), N16(oD), N16(oE), N16(oF),
	};
	const uint8_t *const *const map = z->map;
	uint32_t pc = z->pc, a = z->a, f = z->f, op;		// (pc may stand past $FFFF until a jump or the run's end: map[128])

	z->rr += t;
	if (z->iff & 4) { t = -(-t & 3); goto out; }		// halted: HALT's NOPs
	GO;

	o00: NEXT(4);
	o01: z->bc = IMM16; NEXT(10);
	o11: z->de = IMM16; NEXT(10);
	o21: z->hl = IMM16; NEXT(10);
	o31: z->sp = IMM16; NEXT(10);
	o02: sms_wr(z, z->bc, a); NEXT(7);
	o12: sms_wr(z, z->de, a); NEXT(7);
	o32: { uint32_t n = IMM16; sms_wr(z, n, a); NEXT(13); }
	o0A: a = RD(z->bc); NEXT(7);
	o1A: a = RD(z->de); NEXT(7);
	o3A: { uint32_t n = IMM16; a = RD(n); NEXT(13); }
	o22: { uint32_t n = IMM16; sms_wr(z, n, L_); sms_wr(z, (uint16_t)(n + 1), H_); NEXT(16); }
	o2A: { uint32_t n = IMM16; L_ = RD(n); H_ = RD((uint16_t)(n + 1)); NEXT(16); }
	o03: z->bc++; NEXT(6);
	o13: z->de++; NEXT(6);
	o23: z->hl++; NEXT(6);
	o33: z->sp++; NEXT(6);
	o0B: z->bc--; NEXT(6);
	o1B: z->de--; NEXT(6);
	o2B: z->hl--; NEXT(6);
	o3B: z->sp--; NEXT(6);
	o09: ADDHL(z->hl, z->bc); NEXT(11);
	o19: ADDHL(z->hl, z->de); NEXT(11);
	o29: ADDHL(z->hl, z->hl); NEXT(11);
	o39: ADDHL(z->hl, z->sp); NEXT(11);
#define INCDEC(i, d, R)	i: { uint32_t v_ = (uint8_t)(R + 1); R = v_; f = (f & CF) | inc[v_]; NEXT(4); } \
		d: { uint32_t v_ = (uint8_t)(R - 1); R = v_; f = (f & CF) | dec[v_]; NEXT(4); }
	INCDEC(o04, o05, B_) INCDEC(o0C, o0D, C_) INCDEC(o14, o15, D_) INCDEC(o1C, o1D, E_) INCDEC(o24, o25, H_) INCDEC(o2C, o2D, L_) INCDEC(o3C, o3D, a)
	o34: { uint32_t h = z->hl, v = (uint8_t)(RD(h) + 1); f = (f & CF) | inc[v]; sms_wr(z, h, v); NEXT(11); }
	o35: { uint32_t h = z->hl, v = (uint8_t)(RD(h) - 1); f = (f & CF) | dec[v]; sms_wr(z, h, v); NEXT(11); }
	o06: B_ = FETCH(); NEXT(7);
	o0E: C_ = FETCH(); NEXT(7);
	o16: D_ = FETCH(); NEXT(7);
	o1E: E_ = FETCH(); NEXT(7);
	o26: H_ = FETCH(); NEXT(7);
	o2E: L_ = FETCH(); NEXT(7);
	o36: { uint32_t v = FETCH(); sms_wr(z, z->hl, v); NEXT(10); }
	o3E: a = FETCH(); NEXT(7);
	o07: { uint32_t c = a >> 7; a = (uint8_t)(a << 1 | c); f = (f & (SF | ZF | PF)) | (a & (YF | XF)) | c; NEXT(4); }				// RLCA
	o0F: { uint32_t c = a & 1; a = a >> 1 | c << 7; f = (f & (SF | ZF | PF)) | (a & (YF | XF)) | c; NEXT(4); }						// RRCA
	o17: { uint32_t c = a >> 7; a = (uint8_t)(a << 1 | (f & CF)); f = (f & (SF | ZF | PF)) | (a & (YF | XF)) | c; NEXT(4); }		// RLA
	o1F: { uint32_t c = a & 1; a = a >> 1 | (f & CF) << 7; f = (f & (SF | ZF | PF)) | (a & (YF | XF)) | c; NEXT(4); }				// RRA
	o08: { uint32_t v = z->a2; z->a2 = a; a = v; v = z->f2; z->f2 = f; f = v; NEXT(4); }
	o10: { uint32_t v = (uint8_t)(B_ - 1); B_ = v; if (v) { JR; NEXT(13); } pc++; NEXT(8); }
	o18: JR; NEXT(12);
	o20: JRC(!(f & ZF));
	o28: JRC(f & ZF);
	o30: JRC(!(f & CF));
	o38: JRC(f & CF);
	o27: {			// DAA
		uint32_t v = 0, c = f & CF;
		if (f & HF || (a & 15) > 9) v = 6;
		if (c || a > 0x99) v |= 0x60, c = 1;
		v = (uint8_t)(f & NF ? a - v : a + v), f = szp[v] | (f & NF) | c | ((a ^ v) & HF), a = v;
		NEXT(4);
	}
	o2F: a ^= 0xFF; f = (f & (SF | ZF | PF | CF)) | HF | NF | (a & (YF | XF)); NEXT(4);
	o37: f = (f & (SF | ZF | PF)) | CF | (a & (YF | XF)); NEXT(4);
	o3F: f = (f & (SF | ZF | PF)) | (f & CF ? HF : CF) | (a & (YF | XF)); NEXT(4);

#define LDR(l, D)	l##0: D = B_; NEXT(4); l##1: D = C_; NEXT(4); l##2: D = D_; NEXT(4); l##3: D = E_; NEXT(4); \
		l##4: D = H_; NEXT(4); l##5: D = L_; NEXT(4); l##6: D = HLP; NEXT(7); l##7: D = a; NEXT(4);
	LDR(l0, B_) LDR(l1, C_) LDR(l2, D_) LDR(l3, E_) LDR(l4, H_) LDR(l5, L_) LDR(l7, a)
#define LDM(l, S)	l: sms_wr(z, z->hl, S); NEXT(7);
	LDM(l60, B_) LDM(l61, C_) LDM(l62, D_) LDM(l63, E_) LDM(l64, H_) LDM(l65, L_) LDM(l67, a)
	l66: z->iff |= 4; if (t > 4) t = 4 - (-t & 3); NEXTR(4);		// HALT: NOPs of 4 clocks to the line's end, until z80_int wakes it
#define ALU(l, F)	l##0: F(B_); NEXT(4); l##1: F(C_); NEXT(4); l##2: F(D_); NEXT(4); l##3: F(E_); NEXT(4); \
		l##4: F(H_); NEXT(4); l##5: F(L_); NEXT(4); l##6: F(HLP); NEXT(7); l##7: F(a); NEXT(4);
	ALU(a0, ADD) ALU(a1, ADC) ALU(a2, SUB) ALU(a3, SBC) ALU(a4, AND) ALU(a5, XOR) ALU(a6, OR) ALU(a7, CP)
	oC6: ADD(FETCH()); NEXT(7);
	oCE: ADC(FETCH()); NEXT(7);
	oD6: SUB(FETCH()); NEXT(7);
	oDE: SBC(FETCH()); NEXT(7);
	oE6: AND(FETCH()); NEXT(7);
	oEE: XOR(FETCH()); NEXT(7);
	oF6: OR(FETCH()); NEXT(7);
	oFE: CP(FETCH()); NEXT(7);

	oC0: RETC(!(f & ZF));
	oC8: RETC(f & ZF);
	oD0: RETC(!(f & CF));
	oD8: RETC(f & CF);
	oE0: RETC(!(f & PF));
	oE8: RETC(f & PF);
	oF0: RETC(!(f & SF));
	oF8: RETC(f & SF);
	oC9: pc = POP; NEXT(10);
	oC2: JPC(!(f & ZF));
	oCA: JPC(f & ZF);
	oD2: JPC(!(f & CF));
	oDA: JPC(f & CF);
	oE2: JPC(!(f & PF));
	oEA: JPC(f & PF);
	oF2: JPC(!(f & SF));
	oFA: JPC(f & SF);
	oC3: JPC(1);
	oC4: CALLC(!(f & ZF));
	oCC: CALLC(f & ZF);
	oD4: CALLC(!(f & CF));
	oDC: CALLC(f & CF);
	oE4: CALLC(!(f & PF));
	oEC: CALLC(f & PF);
	oF4: CALLC(!(f & SF));
	oFC: CALLC(f & SF);
	oCD: call: { uint32_t n = IMM16; PUSH(pc); pc = n; NEXT(17); }
	oC7: oCF: oD7: oDF: oE7: oEF: oF7: oFF: { uint32_t n = op & 0x38; PUSH(pc); pc = n; NEXT(11); }		// RST
	oC1: z->bc = POP; NEXT(10);
	oD1: z->de = POP; NEXT(10);
	oE1: z->hl = POP; NEXT(10);
	oF1: { uint32_t v = POP; f = (uint8_t)v, a = v >> 8; NEXT(10); }
	oC5: PUSH(z->bc); NEXT(11);
	oD5: PUSH(z->de); NEXT(11);
	oE5: PUSH(z->hl); NEXT(11);
	oF5: PUSH(a << 8 | f); NEXT(11);
	oE9: pc = z->hl; NEXT(4);
	oF9: z->sp = z->hl; NEXT(6);
	oEB: { uint32_t v = z->de; z->de = z->hl; z->hl = v; NEXT(4); }
	oD9: { uint32_t v = z->bc; z->bc = z->bc2, z->bc2 = v; v = z->de; z->de = z->de2, z->de2 = v; v = z->hl; z->hl = z->hl2, z->hl2 = v; NEXT(4); }
	oE3: { uint32_t s = z->sp, h = (uint16_t)(s + 1), v = RD(s) | RD(h) << 8; sms_wr(z, s, L_); sms_wr(z, h, H_); z->hl = v; NEXT(19); }
	oD3: { uint32_t p = FETCH(); if (sms_out(z, p, a)) STOP(11); NEXT(11); }
	oDB: { uint32_t p = FETCH(); a = sms_in(z, p, t + z->rest - 11); NEXT(11); }
	oF3: z->iff = 0; NEXT(4);
	oFB: z->iff = 3; if (sms_irq(z) || t < 5) STOP(5); NEXT(4);		// EI: one opcode more (that fifth clock), over the line's end too, then an interrupt

	oCB: {
		op = FETCH();
		uint32_t i = (op & 7) ^ 1, y = op >> 3 & 7, v, n = 8;
		if (i == 7) v = HLP, n = op >> 6 == 1 ? 12 : 15;
		else if (i == 6) v = a;
		else v = z->r[i];
		switch (op >> 6) {
		case 0: v = rot(y, v, f & CF); f = v >> 8, v = (uint8_t)v; break;
		case 1: f = (f & CF) | HF | (v & (YF | XF)) | (v >> y & 1 ? v & 1 << y & SF : ZF | PF); NEXT(n);
		case 2: v &= ~(1 << y); break;
		default: v |= 1 << y;
		}
		if (i == 7) sms_wr(z, z->hl, v);
		else if (i == 6) a = v;
		else z->r[i] = v;
		NEXT(n);
	}

	oDD: oFD: {		// IX, IY in place of HL, H, L, and (IX+d) of (HL). What has none of them is the plain opcode, 4 clocks later
		uint16_t *x = &z->x[op >> 5 & 1];
		uint8_t *xb = (uint8_t *)x;		// L's place, H's
		op = FETCH();
		uint32_t q = op >> 6, lo = op & 7, hi = op >> 3 & 7, v, n = 8;
#define XD	({ uint32_t x_ = *x; (uint16_t)(x_ + (int8_t)FETCH()); })
		if (op == 0xCB) {				// the opcode behind the d; all but BIT leave their result in a register too
			uint32_t e = XD;
			v = RD(e), op = FETCH(), hi = op >> 3 & 7, lo = op & 7;
			switch (op >> 6) {
			case 0: v = rot(hi, v, f & CF); f = v >> 8, v = (uint8_t)v; break;
			case 1: f = (f & CF) | HF | (e >> 8 & (YF | XF)) | (v >> hi & 1 ? v & 1 << hi & SF : ZF | PF); NEXTR(20);
			case 2: v &= ~(1 << hi); break;
			default: v |= 1 << hi;
			}
			sms_wr(z, e, v);
			if (lo == 7) a = v; else if (lo != 6) z->r[lo ^ 1] = v;
			NEXTR(23);
		}
		if (q == 1 && op != 0x76) {		// LD: with (IX+d) the other one is the real H or L
			if (lo == 6) { v = RD(XD); if (hi == 7) a = v; else z->r[hi ^ 1] = v; NEXTR(19); }
			if (hi == 6) { uint32_t e = XD; sms_wr(z, e, lo == 7 ? a : z->r[lo ^ 1]); NEXTR(19); }
			v = lo == 7 ? a : lo >> 1 == 2 ? xb[lo ^ 5] : z->r[lo ^ 1];
			if (hi == 7) a = v; else if (hi >> 1 == 2) xb[hi ^ 5] = v; else z->r[hi ^ 1] = v;
			NEXTR(8);
		}
		if (q == 2) {
			if (lo == 6) v = RD(XD), n = 19;
			else v = lo == 7 ? a : lo >> 1 == 2 ? xb[lo ^ 5] : z->r[lo ^ 1];
			switch (hi) {
			case 0: ADD(v); break;
			case 1: ADC(v); break;
			case 2: SUB(v); break;
			case 3: SBC(v); break;
			case 4: AND(v); break;
			case 5: XOR(v); break;
			case 6: OR(v); break;
			default: CP(v);
			}
			NEXTR(n);
		}
		switch (op) {
		case 0x21: *x = IMM16; NEXTR(14);
		case 0x22: { uint32_t e = IMM16; sms_wr(z, e, xb[0]); sms_wr(z, (uint16_t)(e + 1), xb[1]); NEXTR(20); }
		case 0x2A: { uint32_t e = IMM16; *x = RD(e) | RD((uint16_t)(e + 1)) << 8; NEXTR(20); }
		case 0x23: ++*x; NEXTR(10);
		case 0x2B: --*x; NEXTR(10);
		case 0x09: ADDHL(*x, z->bc); NEXTR(15);
		case 0x19: ADDHL(*x, z->de); NEXTR(15);
		case 0x29: ADDHL(*x, *x); NEXTR(15);
		case 0x39: ADDHL(*x, z->sp); NEXTR(15);
		case 0x24: case 0x2C: xb += op < 0x28; f = (f & CF) | inc[++*xb]; NEXTR(8);
		case 0x25: case 0x2D: xb += op < 0x28; f = (f & CF) | dec[--*xb]; NEXTR(8);
		case 0x26: xb[1] = FETCH(); NEXTR(11);
		case 0x2E: xb[0] = FETCH(); NEXTR(11);
		case 0x34: { uint32_t e = XD; v = (uint8_t)(RD(e) + 1); f = (f & CF) | inc[v]; sms_wr(z, e, v); NEXTR(23); }
		case 0x35: { uint32_t e = XD; v = (uint8_t)(RD(e) - 1); f = (f & CF) | dec[v]; sms_wr(z, e, v); NEXTR(23); }
		case 0x36: { uint32_t e = XD; v = FETCH(); sms_wr(z, e, v); NEXTR(19); }
		case 0xE1: *x = POP; NEXTR(14);
		case 0xE5: PUSH(*x); NEXTR(15);
		case 0xE3: { uint32_t s = z->sp, h = (uint16_t)(s + 1); v = RD(s) | RD(h) << 8; sms_wr(z, s, xb[0]); sms_wr(z, h, xb[1]); *x = v; NEXTR(23); }
		case 0xE9: pc = *x; NEXTR(8);
		case 0xF9: z->sp = *x; NEXTR(10);
		}
		t -= 4;
		goto *tab[op];
	}

	oED: {
		op = FETCH();
		uint32_t y = op >> 3 & 7, v, r;
		if ((op & 0xE4) == 0xA0) {		// the block opcodes; a repeated one stays inside as long as the line lasts, then stands at itself again
#define AGAIN(c)	if (!(op & 0x10) || !(c)) NEXTR(16); if ((t -= 21) <= 0) { pc -= 2; goto out; }
			int d = op & 8 ? -1 : 1;
			uint32_t h, b;
			switch (op & 3) {
			case 0: for (;;) {			// LDI LDD LDIR LDDR
				uint32_t e = z->de;
				h = z->hl, v = RD(h); sms_wr(z, e, v);
				z->hl = h + d, z->de = e + d, z->bc = b = (uint16_t)(z->bc - 1);
				v += a;
				f = (f & (SF | ZF | CF)) | (v & XF) | (v << 4 & YF) | (b ? PF : 0);
				AGAIN(b)
			}
			case 1: for (;;) {			// CPI CPD CPIR CPDR
				h = z->hl, v = RD(h), r = (uint8_t)(a - v);
				z->hl = h + d, z->bc = b = (uint16_t)(z->bc - 1);
				f = (f & CF) | NF | (sz[r] & (SF | ZF)) | ((a ^ v ^ r) & HF) | (b ? PF : 0);
				v = r - (f >> 4 & 1); f |= (v & XF) | (v << 4 & YF);
				AGAIN(b && r)
			}
			default: for (;;) {			// OUTI OUTD OTIR OTDR (B counted before the OUT), INI IND INIR INDR
				b = (uint8_t)(B_ - 1), h = z->hl;
				if (op & 1) { v = RD(h); B_ = b; sms_out(z, C_, v); r = v + (uint8_t)(h + d); }
				else { v = sms_in(z, C_, t + z->rest - 16); B_ = b; sms_wr(z, h, v); r = v + (uint8_t)(C_ + d); }
				z->hl = h + d;
				f = sz[b] | (v >> 6 & NF) | (r > 255 ? HF | CF : 0) | (szp[(r & 7) ^ b] & PF);
				AGAIN(b)
			}
			}
		}
		if (op >> 6 != 1) NEXTR(8);
		uint16_t *p = &z->w[y >> 1];
		switch (op & 7) {
		case 0: v = sms_in(z, C_, t + z->rest - 12); if (y == 7) a = v; else if (y != 6) z->r[y ^ 1] = v; f = (f & CF) | szp[v]; NEXTR(12);
		case 1: if (sms_out(z, C_, y == 7 ? a : y == 6 ? 0 : z->r[y ^ 1])) STOP(12); NEXTR(12);
		case 2: {						// SBC HL, ADC HL
			uint32_t h = z->hl; v = *p;
			if (y & 1) r = h + v + (f & CF), f = 0; else r = h - v - (f & CF), f = NF;
			z->hl = r;
			f |= hvc[(h ^ v ^ r) >> 8 & 0x1FF] | (r >> 8 & (SF | YF | XF)) | ((uint16_t)r ? 0 : ZF);
			NEXTR(15);
		}
		case 3: v = IMM16; if (y & 1) *p = RD(v) | RD((uint16_t)(v + 1)) << 8; else sms_wr(z, v, (uint8_t)*p), sms_wr(z, (uint16_t)(v + 1), *p >> 8); NEXTR(20);
		case 4: v = a; a = 0; SUB(v); NEXTR(8);
		case 5: z->iff |= z->iff >> 1; pc = POP; NEXTR(14);		// RETN, RETI: IFF1 = IFF2
		case 6: Z80_IM(y); NEXTR(8);	// IM: always 1 here
		}
		switch (y) {
		case 0: z->i = a; NEXTR(9);
		case 1: NEXTR(9);				// LD R,A
		case 2: case 3:
			a = y == 2 ? z->i : (z->rr - t - z->rest) >> 2 & 0x7F;
			f = (f & CF) | sz[a] | (z->iff & 2) << 1;			// (IFF2 in PF's place)
			NEXTR(9);
		case 4: v = RD(z->hl); sms_wr(z, z->hl, (uint8_t)(a << 4 | v >> 4)); a = (a & 0xF0) | (v & 15); f = (f & CF) | szp[a]; NEXTR(18);	// RRD
		case 5: v = RD(z->hl); sms_wr(z, z->hl, (uint8_t)(v << 4 | (a & 15))); a = (a & 0xF0) | v >> 4; f = (f & CF) | szp[a]; NEXTR(18);	// RLD
		}
		NEXTR(8);
	}
next: if (t > 0) GO;
out:		// the one way out, and in this order: else GCC 12 keeps the PC, A and F on the stack (a tenth slower), or grows by 0.5K. Small edits
		// anywhere can tip it: after one, look at the size (24,148 bytes with the tables) and the time
	z->pc = pc, z->a = a, z->f = f;
	t += z->rest, z->rest = 0, z->rr -= t;
	return t;
}
