/* cpu52.h - the 6502 of a52.c, a7800/a78.c and nes/nes.c (which bring their own memory: CPU_MEM): all opcodes, the undocumented ones and decimal mode; cycles and the order of things as atari800's cpu.c does them, so that the
   two can be compared cycle for cycle. nz: Z is (nz & 255) == 0, N is nz & 0x180. PC is a pointer into the page it runs in. */
#define P_V 0x40
#define P_D 8
#define P_I 4
#ifndef DECIMAL
#define DECIMAL	(S.p & P_D)		/* (the NES's 6502 has the flag and no decimal mode: 0) */
#endif
static const u8 cyc[256] = {
 7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7, 6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
 6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7, 6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
 2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5, 2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
 2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7, 2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7};

static u32 io_rd(u32 a); static void io_wr(u32 a, u32 v);
#ifndef CPU_MEM		/* the 5200's memory. ZR, ZW: the zero page; EDGE: before an opcode's fetch; OLDW: the old value a read-modify-write puts back first; TAKEN: a branch, p at its byte */
#define BASE(a)	((a) < 0xC000 ? mem : bios - 0xF800)
#define JUMP(t)	do { u32 t_ = (t); b = BASE(t_); p = b + t_; } while (0)
#define ZR(a)	mem[a]
#define ZW(a, v)	mem[a] = (v)
#define EDGE
#define OLDW(ad, d)	if (ad >= 0xC000 && ad < 0xD000) { S.x = x - 1; io_wr(ad, d); x = S.x + 1; }
#define TAKEN	{ const u8 *q = p + 1; p = q + (s8)*p; x++; if (((p - b) ^ (q - b)) & ~255) x++, S.dly = 0; else S.dly = 1; if (x >= S.lim) goto out; } { u32 i_ = *p++; x += cyc[i_]; if (S.dly) S.dly = 0; goto *op[i_]; }
#define VEC(v)	(bios[(v) - 0xF800] | bios[(v) - 0xF7FF] << 8)
#define IRQCHK()	do { if (S.irq && !(S.p & P_I) && x < S.wl) { u32 q_ = PC(); PUSH(q_ >> 8); PUSH(q_ & 255); PUSH(FLAGS(0x20)); S.p |= P_I; JUMP(VEC(0xFFFE)); x += 7; } } while (0)

static inline __attribute__((always_inline)) u32 rd_(u32 a, int x) { if (a < 0xC000) {
	if ((a & 0xEFF0) == 0x4FF0 && S.banked) return io_rd(a);
	return mem[a]; } S.x = x; return io_rd(a); }
#define RD(a)	rd_(a, x)
#define WR(a, v)	do { u32 a_ = (a); if (a_ < 0x4000) mem[a_] = (v), S.dirty[a_ >> 10] = 1; else { S.x = x; io_wr(a_, (v)); x = S.x; } } while (0)
#endif
#define PC()	((u32)(p - b) & 0xFFFF)
#define PUSH(v)	(mem[0x100 + s] = (v), s = (s - 1) & 255)
#define PULL()	(s = (s + 1) & 255, mem[0x100 + s])
#define FLAGS(bb) ((((nz | nz >> 1) & 0x80) | ((nz & 255) ? 0 : 2) | c | (S.p & (P_V|P_D|P_I)) | (bb)))
#define SETF(f)	do { u32 f_ = (f); c = f_ & 1; nz = (f_ & 0x80) << 1 | (~f_ & 2); S.p = f_ & (P_V|P_D|P_I); } while (0)

#ifndef IRQLATE			/* (the NES's own: CLI and PLP let an interrupt in an instruction later; STA a,X reads before it writes) */
#define IRQLATE	IRQCHK
#define WRX		WR
#endif
/* run to the free cycle lim of the line; wl: the line's true limit, where that is later (one instruction at a time: a timer's interrupt is due) */
static void NOINL run(int lim, int wl)
{
	static const void *const op[256] = {
#define L(n) &&o##n,
#define R16(h) L(h##0) L(h##1) L(h##2) L(h##3) L(h##4) L(h##5) L(h##6) L(h##7) L(h##8) L(h##9) L(h##a) L(h##b) L(h##c) L(h##d) L(h##e) L(h##f)
		R16(0) R16(1) R16(2) R16(3) R16(4) R16(5) R16(6) R16(7) R16(8) R16(9) R16(a) R16(b) R16(c) R16(d) R16(e) R16(f) };
#ifndef CPU_MEM
	if (S.halt) {		/* WSYNC: held to cycle 106 of the line */
		if (wl < S.m->a106 + S.dlyw)
			return;
		S.x = S.m->a106 + (S.m == &ident ? 0 : S.dlyw), S.dlyw = 0, S.halt = 0;
	}
#endif
	int x = S.x; S.wl = wl; S.lim = lim < wl ? x + 1 : wl; if (x >= wl) return;
	const u8 *b, *p; u32 a = S.a, xr = S.xr, y = S.y, s = S.s, c = S.c, nz = S.nz, ad, d;
	JUMP(S.pc);
	IRQCHK();
#ifndef CPU_MEM
	S.dly = 0;
#endif
#define NEXT	do { if (x >= S.lim) goto out; EDGE u32 i_ = *p++; x += cyc[i_]; goto *op[i_]; } while (0)
	NEXT;
#ifdef CPU_MEM
edge:	JUMP(PC()); { u32 i_ = *p++; x += cyc[i_]; goto *op[i_]; }
#endif
#define ZP		ad = *p++
#define ZPX		ad = (*p++ + xr) & 255
#define ZPY		ad = (*p++ + y) & 255
#define ABS		ad = p[0] | p[1] << 8, p += 2
#define ABX		ad = (p[0] | p[1] << 8) + xr, p += 2
#define ABY		ad = (p[0] | p[1] << 8) + y, p += 2
#define IZX		d = (*p++ + xr) & 255, ad = mem[d] | mem[(d + 1) & 255] << 8
#define IZY		d = *p++, ad = (mem[d] | mem[(d + 1) & 255] << 8) + y
#define PX		if ((ad & 255) < xr) x++
#define PY		if ((ad & 255) < y) x++
#define M16		ad &= 0xFFFF
/* the readers: X(mode set-up, page-crossing cycle, how to read) */
#define ALU(o, f) \
 o##1: IZX; d = RD(ad); f; NEXT; o##5: ZP; d = ZR(ad); f; NEXT; o##9: d = *p++; f; NEXT; o##d: ABS; d = RD(ad); f; NEXT;
#define ALU2(o, f) \
 o##1: IZY; M16; PY; d = RD(ad); f; NEXT; o##5: ZPX; d = ZR(ad); f; NEXT; o##9: ABY; M16; PY; d = RD(ad); f; NEXT; o##d: ABX; M16; PX; d = RD(ad); f; NEXT;
#define CMPR(r)	do { nz = r - d; c = r >= d; nz &= 255; } while (0)
	ALU(o0, nz = a |= d) ALU2(o1, nz = a |= d) ALU(o2, nz = a &= d) ALU2(o3, nz = a &= d) ALU(o4, nz = a ^= d) ALU2(o5, nz = a ^= d)
	ALU(oa, nz = a = d) ALU2(ob, nz = a = d) ALU(oc, CMPR(a)) ALU2(od, CMPR(a))
 o61: IZX; d = RD(ad); goto adc; o65: ZP; d = ZR(ad); goto adc; o69: d = *p++; goto adc; o6d: ABS; d = RD(ad); goto adc;
 o71: IZY; M16; PY; d = RD(ad); goto adc; o75: ZPX; d = ZR(ad); goto adc; o79: ABY; M16; PY; d = RD(ad); goto adc; o7d: ABX; M16; PX; d = RD(ad); goto adc;
 oe1: IZX; d = RD(ad); goto sbc; oe5: ZP; d = ZR(ad); goto sbc; oeb: oe9: d = *p++; goto sbc; oed: ABS; d = RD(ad); goto sbc;
 of1: IZY; M16; PY; d = RD(ad); goto sbc; of5: ZPX; d = ZR(ad); goto sbc; of9: ABY; M16; PY; d = RD(ad); goto sbc; ofd: ABX; M16; PX; d = RD(ad); goto sbc;
 adc: if (!DECIMAL) { u32 t = a + d + c; S.p = (S.p & ~P_V) | ((~(a ^ d) & (a ^ t) & 0x80) >> 1); c = t >> 8; nz = a = t & 255; }
	else { u32 t = (a & 15) + (d & 15) + c, z; if (t >= 10) t = ((t + 6) & 15) + 16; t += (a & 0xF0) + (d & 0xF0); z = (a + d + c) & 255;
		S.p = (S.p & ~P_V) | ((~(a ^ d) & (d ^ t) & 0x80) >> 1); nz = (t & 0x80) << 1 | (z ? 1 : 0); if (t >= 0xA0) t += 0x60; c = t > 255; a = t & 255; }
	NEXT;
 sbc: { u32 t = a - d - 1 + c; S.p = (S.p & ~P_V) | (((a ^ d) & (a ^ t) & 0x80) >> 1); nz = t & 255;
	if (DECIMAL) { u32 q = (a & 15) - (d & 15) - 1 + c; if (q & 16) q = ((q - 6) & 15) - 16; q += (a & 0xF0) - (d & 0xF0); if (q & 0x100) q -= 0x60; a = q & 255; }
	else a = nz;
	c = t <= 0xFF; }
	NEXT;
 o85: ZP; ZW(ad, a); NEXT; o95: ZPX; ZW(ad, a); NEXT; o86: ZP; ZW(ad, xr); NEXT; o96: ZPY; ZW(ad, xr); NEXT; o84: ZP; ZW(ad, y); NEXT; o94: ZPX; ZW(ad, y); NEXT;
 o81: IZX; WR(ad, a); NEXT; o91: IZY; M16; WR(ad, a); NEXT; o8d: ABS; WR(ad, a); NEXT; o9d: ABX; M16; WRX(ad, a); NEXT; o99: ABY; M16; WR(ad, a); NEXT;
 o8e: ABS; WR(ad, xr); NEXT; o8c: ABS; WR(ad, y); NEXT;
 oa2: nz = xr = *p++; NEXT; oa6: ZP; nz = xr = ZR(ad); NEXT; ob6: ZPY; nz = xr = ZR(ad); NEXT; oae: ABS; nz = xr = RD(ad); NEXT; obe: ABY; M16; PY; nz = xr = RD(ad); NEXT;
 oa0: nz = y = *p++; NEXT; oa4: ZP; nz = y = ZR(ad); NEXT; ob4: ZPX; nz = y = ZR(ad); NEXT; oac: ABS; nz = y = RD(ad); NEXT; obc: ABX; M16; PX; nz = y = RD(ad); NEXT;
 oe0: d = *p++; CMPR(xr); NEXT; oe4: ZP; d = ZR(ad); CMPR(xr); NEXT; oec: ABS; d = RD(ad); CMPR(xr); NEXT;
 oc0: d = *p++; CMPR(y); NEXT; oc4: ZP; d = ZR(ad); CMPR(y); NEXT; occ: ABS; d = RD(ad); CMPR(y); NEXT;
 o24: ZP; d = ZR(ad); goto bit; o2c: ABS; d = RD(ad); bit: S.p = (S.p & ~P_V) | (d & P_V); nz = (d & 0x80) << 1 | (a & d); NEXT;
#define TR(o, e) o: nz = e; NEXT;
 TR(oaa, xr = a) TR(oa8, y = a) TR(o8a, a = xr) TR(o98, a = y) TR(oba, xr = s) TR(oe8, xr = (xr + 1) & 255) TR(oca, xr = (xr - 1) & 255) TR(oc8, y = (y + 1) & 255) TR(o88, y = (y - 1) & 255)
 o9a: s = xr; NEXT; o18: c = 0; NEXT; o38: c = 1; NEXT; od8: S.p &= ~P_D; NEXT; of8: S.p |= P_D; NEXT; ob8: S.p &= ~P_V; NEXT; o78: S.p |= P_I; NEXT;
 o58: S.p &= ~P_I; IRQLATE(); NEXT; o28: SETF(PULL()); IRQLATE(); NEXT; o08: PUSH(FLAGS(0x30)); NEXT; o48: PUSH(a); NEXT; o68: nz = a = PULL(); NEXT;
 o40: SETF(PULL()); ad = PULL(); ad |= PULL() << 8; JUMP(ad); IRQCHK(); NEXT; o60: ad = PULL(); ad |= PULL() << 8; ad = (ad + 1) & 0xFFFF; JUMP(ad); NEXT;
 o20: ad = p[0] | p[1] << 8; d = PC() + 1; PUSH(d >> 8 & 255); PUSH(d & 255); JUMP(ad); NEXT; o4c: ad = p[0] | p[1] << 8; JUMP(ad); NEXT;
 o6c: ABS; { u32 h = (ad & 0xFF00) | ((ad + 1) & 255); ad = RD(ad) | RD(h) << 8; } JUMP(ad); NEXT;
 o00: d = PC() + 1; PUSH(d >> 8 & 255); PUSH(d & 255); PUSH(FLAGS(0x30)); S.p |= P_I; JUMP(VEC(0xFFFE)); NEXT;
#define BR(o, t) o: if (t) goto taken; p++; NEXT;
 BR(o10, !(nz & 0x180)) BR(o30, nz & 0x180) BR(o50, !(S.p & P_V)) BR(o70, S.p & P_V) BR(o90, !c) BR(ob0, c) BR(od0, nz & 255) BR(of0, !(nz & 255))
 taken: TAKEN
/* read-modify-write: (OLDW) GTIA sees the old value a cycle before the new one */
#define MODI(o, md, w) o: md; d = RD(ad); OLDW(ad, d) w
#define RMW(z, zx, ab, ax, f, tail) z: ZP; d = ZR(ad); f; ZW(ad, d); tail; NEXT; zx: ZPX; d = ZR(ad); f; ZW(ad, d); tail; NEXT; \
 MODI(ab, ABS, f; WR(ad, d); tail; NEXT;) MODI(ax, ABX; M16, f; WR(ad, d); tail; NEXT;)
#define RMU(ix, iy, ay, f, tail) MODI(ix, IZX, f; WR(ad, d); tail; NEXT;) MODI(iy, IZY; M16, f; WR(ad, d); tail; NEXT;) MODI(ay, ABY; M16, f; WR(ad, d); tail; NEXT;)
#define ASL (c = d >> 7, d = d << 1 & 255)
#define LSR (c = d & 1, d >>= 1)
#define ROL { u32 q = d >> 7; d = (d << 1 | c) & 255; c = q; }
#define ROR { u32 q = d & 1; d = d >> 1 | c << 7; c = q; }
	RMW(o06, o16, o0e, o1e, ASL, nz = d) RMW(o46, o56, o4e, o5e, LSR, nz = d) RMW(o26, o36, o2e, o3e, ROL, nz = d) RMW(o66, o76, o6e, o7e, ROR, nz = d)
	RMW(oe6, of6, oee, ofe, d = (d + 1) & 255, nz = d) RMW(oc6, od6, oce, ode, d = (d - 1) & 255, nz = d)
 o0a: d = a; ASL; nz = a = d; NEXT; o4a: d = a; LSR; nz = a = d; NEXT; o2a: d = a; ROL; nz = a = d; NEXT; o6a: d = a; ROR; nz = a = d; NEXT;
	/* the undocumented ones */
	RMW(o07, o17, o0f, o1f, ASL, nz = a |= d) RMU(o03, o13, o1b, ASL, nz = a |= d) RMW(o27, o37, o2f, o3f, ROL, nz = a &= d) RMU(o23, o33, o3b, ROL, nz = a &= d)
	RMW(o47, o57, o4f, o5f, LSR, nz = a ^= d) RMU(o43, o53, o5b, LSR, nz = a ^= d) RMW(o67, o77, o6f, o7f, ROR, goto adc) RMU(o63, o73, o7b, ROR, goto adc)
	RMW(oc7, od7, ocf, odf, d = (d - 1) & 255, CMPR(a)) RMU(oc3, od3, odb, d = (d - 1) & 255, CMPR(a)) RMW(oe7, of7, oef, off, d = (d + 1) & 255, goto sbc) RMU(oe3, of3, ofb, d = (d + 1) & 255, goto sbc)
 oa7: ZP; nz = a = xr = ZR(ad); NEXT; ob7: ZPY; nz = a = xr = ZR(ad); NEXT; oaf: ABS; nz = a = xr = RD(ad); NEXT; obf: ABY; M16; PY; nz = a = xr = RD(ad); NEXT; oa3: IZX; nz = a = xr = RD(ad); NEXT; ob3: IZY; M16; PY; nz = a = xr = RD(ad); NEXT;
 o87: ZP; ZW(ad, a & xr); NEXT; o97: ZPY; ZW(ad, a & xr); NEXT; o8f: ABS; WR(ad, a & xr); NEXT; o83: IZX; WR(ad, a & xr); NEXT;
 o0b: o2b: nz = a &= *p++; c = nz >> 7; NEXT; o4b: d = a & *p++; c = d & 1; nz = a = d >> 1; NEXT; oab: nz = xr = a &= *p++; NEXT; ocb: xr &= a; d = *p++; c = xr >= d; nz = xr = (xr - d) & 255; NEXT;
 o8b: d = *p++; nz = a & xr & d; a &= xr & (d | 0xEF); NEXT;
 o6b: d = a & *p++; if (DECIMAL) { u32 t = d >> 1 | c << 7; nz = t; S.p = (S.p & ~P_V) | ((t ^ d) & 0x40); if ((d & 15) + (d & 1) > 5) t = (t & 0xF0) + ((t + 6) & 15); if (d + (d & 16) >= 0x60) t += 0x60, c = 1; else c = 0; a = t & 255; }
	else { nz = a = d >> 1 | c << 7; c = d >> 7; S.p = (S.p & ~P_V) | ((c ^ (a >> 5 & 1)) ? P_V : 0); } NEXT;
 o93: d = *p++; ad = mem[d] | mem[(d + 1) & 255] << 8; d = a & xr; goto shy; o9f: ABS; d = a & xr; goto shy; o9b: ABS; s = d = a & xr; goto shy; o9e: ABS; d = xr; goto shy;
 shy: d &= (ad >> 8) + 1; if ((ad & 255) + y > 255) ad = ((ad + y) & 255) | d << 8; else ad += y; WR(ad, d); NEXT;
 o9c: ABS; d = y & ((ad >> 8) + 1); if ((ad & 255) + xr > 255) ad = ((ad + xr) & 255) | d << 8; else ad += xr; WR(ad, d); NEXT;
 obb: ABY; M16; PY; nz = a = xr = s &= RD(ad); NEXT;
 o04: o44: o64: o14: o34: o54: o74: od4: of4: o80: o82: o89: oc2: oe2: p++; NEXT; o0c: p += 2; NEXT; o1c: o3c: o5c: o7c: odc: ofc: if (*p + xr > 255) x++; p += 2; NEXT;
 o1a: o3a: o5a: o7a: oda: ofa: oea: NEXT;
 o02: o12: o22: o32: o42: o52: o62: o72: o92: ob2: od2: of2: p--; x = S.lim; goto out;	/* the 6502 stops */
out:
	S.x = x, S.pc = PC(), S.a = a, S.xr = xr, S.y = y, S.s = s, S.c = c, S.nz = nz;
}
static void nmi(void)
{
#ifndef CPU_MEM
	if (S.dly) { S.dly = 0; go(S.wl + 1); }
#endif
	u32 q = S.pc, s = S.s, nz = S.nz, c = S.c; PUSH(q >> 8); PUSH(q & 255); PUSH(FLAGS(0x20)); S.s = s; S.p |= P_I; S.pc = VEC(0xFFFA); S.x += 7;
}
