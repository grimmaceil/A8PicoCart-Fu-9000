/**
 * The core ay's Z80 (ay.h), for .AY and .KSS: sms_z80.c compiled a second time, with these ports and a flat 64K. In .ov_ay. The machines: a Spectrum
 * (AY by $FFFD and $BFFD, the beeper $FE bit 4), an Amstrad CPC once a tune writes to its ports (the PIO, $F4 and $F6), an MSX (AY by $A0 and $A1, banks by
 * $FE or at $9000 and $B000, the SCC at $9800). A tune's init and play are called by a few opcodes at $0000 that wait with HALT for the interrupt
 */
#include <string.h>
#include "ay.h"

#define __SMS_H__								// sms_z80.c's own header stays out: what it has of the Z80
typedef struct {
	union { uint16_t w[4]; uint8_t r[6]; struct { uint16_t bc, de, hl, sp; }; };
	uint16_t x[2], bc2, de2, hl2, pc;
	uint8_t a, f, a2, f2, i, iff, im, win;		// im: 3 is IM 2; win: a write to $8000-$BFFF may be more than that
	int32_t rest;
	uint32_t rr;
	const uint8_t *map[180];					// (past $FFFF too: the longest run, 80,000 clocks, can get 24,000 bytes on before its end wraps the PC)
} sms_t;
static sms_t z;
static int now, base, end, due;					// the Z80's clocks of this field: run; where this piece of it ends, the field; the next interrupt
static uint8_t latch, half, seen, rom, in[2];	// the chip's register; the CPC's byte; 1 a Spectrum's port was written, 2 a CPC's; the MSX's banks that are in, a bit each, and which
static const int t;								// (z80_int's sms_wr below: z80_run has its own)
static inline int at(int left) { left = base - left; return left < end ? left : end; }		// an opcode's time, as so many clocks were left before it

//////////////////////////////////////////////////////////////// Konami's SCC: five waves of 32 signed bytes, each stepped by its own period
static struct { int8_t w[5][32]; uint8_t vol[5], pos[5], on; uint16_t per[5]; int due[5]; } scc;
static __attribute__((noinline)) void scc_to(int t)
{
	for (int v = 0; v < 5; v++) {
		int d = scc.due[v], p = scc.per[v] + 1;
		if (scc.on >> v & 1 && p > 8)			// (else it stands still)
			for (; d < t; d += p)
				scc.pos[v] = (scc.pos[v] + 1) & 31, ay_level(d, 3 + v, scc.w[v][scc.pos[v]] * scc.vol[v] >> 4);
		else if (d < t)
			d = t;
		scc.due[v] = d;
	}
}
static void scc_wr(int t, uint32_t a, uint32_t v)		// $00-$7F the waves (the fourth is the fifth's too), $80 the periods, $8A the volumes, $8F on
{
	int i, p;
	scc_to(t);
	if (a < 0x80) {
		scc.w[a >> 5][a & 31] = v;
		if (a >= 0x60)
			scc.w[4][a & 31] = v;
	} else if (a < 0x8A)
		i = (a - 0x80) >> 1, p = scc.per[i], p = a & 1 ? (p & 255) | (v & 15) << 8 : (p & 0xF00) | v, scc.due[i] += scc.due[i] - t > p ? p - scc.per[i] : 0, scc.per[i] = p;
	else if (a < 0x8F)
		scc.vol[a - 0x8A] = v & 15;
	else
		for (scc.on = v, i = 0; i < 5; i++)
			if (!(v >> i & 1))
				ay_level(t, 3 + i, 0);
}

//////////////////////////////////////////////////////////////// memory and ports
static void bank(int slot, uint32_t v)			// the MSX's bank v into $8000 (16K or 8K) or $A000: copied, as a file's bytes lie anywhere in the flash. No such bank: its RAM
{
	uint32_t n = af.bank8 ? 8192 : 16384, k = v - af.bank0, bits = af.bank8 ? 1 << slot : 3, from = af.data + k * n;
	if (k >= af.banks || from >= mu.size)
		rom &= ~bits;
	else if (!(rom & bits) || in[slot] != v)
		rom |= bits, in[slot] = v, mu_read(af.mem + 0x8000 + slot * 0x2000, from, n < mu.size - from ? n : mu.size - from);
}
static __attribute__((noinline)) int window(uint32_t a, uint32_t v, int left)		// a write there. 1: not to memory
{
	uint32_t slot = a >> 13 & 1;
	if (af.bank8 && (a & 0xDFFF) == 0x9000)
		bank(slot, v);
	else if (((a & 0xDFFF) ^ 0x9800) < 0x90)
		scc_wr(at(left), a & 0xFF, v);
	return rom >> slot & 1;
}
static __attribute__((noinline)) void wr(sms_t *s, uint32_t a, uint32_t v, int left)
{
	if (s->win && a >> 14 == 2 && window(a, v, left + s->rest))
		return;
	((uint8_t *)s->map[0])[a] = v;
}
static __attribute__((noinline)) void out(uint32_t p, uint32_t v, int left)
{
	uint32_t lo = p & 255, hi = p >> 8, t = at(left - 11);
	if (af.msx) {
		if (lo == 0xA0)
			latch = v & 15;
		else if (lo == 0xA1)
			ay_port(t, latch, v);
		else if (lo == 0xFE && !af.bank8 && z.win)
			bank(0, v);
	} else if (seen != 2 && lo == 0xFD && hi >> 7) {
		seen = 1;
		if (hi & 0x40)
			latch = v & 15;
		else
			ay_port(t, latch, v);
	} else if (seen != 2 && lo == 0xFE)
		ay_level(t, 3, v & 16 ? 88 : 0);		// (0.65 of a chip's voice at its loudest: Game_Music_Emu's)
	else if (seen != 1 && hi == 0xF4)
		half = v, seen = 2;
	else if (seen != 1 && hi == 0xF6) {			// (the PIO's top bits: 11 the register's number is there, 10 its byte)
		seen = 2;
		if (v >> 6 == 3)
			latch = half & 15;
		else if (v >> 6 == 2)
			ay_port(t, latch, half);
	}
}
static uint32_t inp(uint32_t p) { return (af.msx ? (p & 255) == 0xA2 : (p & 0xC0FF) == 0xC0FD) && latch < 14 ? ay_reg(latch) : 0xFF; }

// The Z80, its ports' high bytes too: OUT (n),A has A there, OUT (C) B
#define PORT_p		(a << 8 | p)
#define PORT_C_		z->bc
#define sms_wr(z, a, v)		wr(z, a, v, t)
#define sms_out(z, port, v)	({ out(PORT_##port, v, t + z->rest); 0; })
#define sms_in(z, port, l)	((void)(l), inp(PORT_##port))
#define sms_irq(z)			0
#define Z80_IM(y)			(z->im = (y) & 3)
#define z80_run				zx_run
#define z80_int				zx_int
int zx_run(sms_t *z, int t);
#include "../sms/sms_z80.c"

void z80_song(int k)
{
	static const uint8_t wait[] = {0xF3, 0xCD, 0, 0, 0xED, 0x56, 0xFB, 0x76, 0xCD, 0, 0, 0x18, 0xF7};		// DI, CALL init; IM 1, EI, HALT, CALL play, JR to the IM 1
	static const uint8_t own[] = {0xED, 0x5E, 0xFB, 0x76, 0x18, 0xFA};		// ... no play: IM 2, EI, HALT, JR: init has set an interrupt of its own
	uint8_t *m = af.mem;
	int i;
	ay_load(k);
	memset(&z, 0, sizeof z), memset(&scc, 0, sizeof scc), now = latch = seen = rom = 0;
	for (i = 0; i < 180; i++)
		z.map[i] = i < 128 ? m : m - 0x10000;
	z.a = af.regs >> 8, z.f = af.regs, z.w[0] = z.w[1] = z.w[2] = z.x[0] = z.x[1] = af.msx ? 0 : af.regs, z.sp = af.sp, z.i = 3;
	z.a2 = z.a, z.f2 = z.f, z.bc2 = z.de2 = z.hl2 = z.bc, z.win = af.msx && !af.ram;
	m += z.pc = af.msx ? 0x40 : 0;				// (the MSX has its BIOS's calls below)
	memcpy(m, wait, sizeof wait), m[2] = af.init, m[3] = af.init >> 8, m[9] = af.play, m[10] = af.play >> 8;
	if (!af.play)
		memcpy(m + 4, own, sizeof own);
	af.mem[0x38] = 0xFB, af.mem[0x39] = 0xC9;	// EI, RET
	af.clk = af.msx ? 1789772 : af.cpc ? 1000000 : 1773400;
	due = af.per = af.msx ? af.per : af.cpc ? 80000 : 70908;		// (the Spectrum 128's frame)
}
void z80_field(int e)
{
	end = e << T_TICK;
	while (now < end) {
		base = due < end ? due : end;
		if (base > now)
			now = base - zx_run(&z, base - now);
		if (now >= due) {
			due += af.per;
			if (z.iff & 1) {					// (off: this one is lost)
				uint32_t v = z.i << 8 | 255, two = z.im == 3;
				zx_int(&z, two ? af.mem[v] | af.mem[(v + 1) & 0xFFFF] << 8 : 0x38), now += two ? 19 : 13;
			}
		}
	}
	if (z.win) {
		scc_to(end);
		for (int v = 0; v < 5; v++)
			scc.due[v] -= end, mu.note[3 + v] = scc.on >> v & 1 && scc.vol[v] && scc.per[v] > 8 ? mu_note(af.clk / (scc.per[v] + 1)) : 0;
	}
	now -= end, due -= end;
	if (seen == 2)
		af.cpc = 1;
}
