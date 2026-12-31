/* apu.c - the NES's five voices (nes.h), from NESdev's pages APU Pulse, Triangle, Noise, DMC, Envelope, Sweep, Length Counter, Frame Counter and Mixer.
   Each voice steps its own timer and adds up level x cycles over the line, so the line's one sample is its mean. They are brought up to date when a register is written or
   read and at the line's end. The three wave voices and the noise get the 114 cycles of the Atari's line, which plays the sample, so their pitch is right; the frame counter and
   the sample channel run on the 6502's own cycles (113 2/3 a line): programs time by them. */
#include "nes.h"
#include <string.h>
#define A	AP
apu_t AP;
static const u8 lens[32] = {10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14, 12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static const u8 duty[4] = {0x02, 0x06, 0x1E, 0xF9};		/* bit i: step i's level */
static const u16 noise[16] = {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
static const u16 rates[16] = {428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54};
static const u16 gap[2][4] = {{7456, 7458, 7458, 7458}, {7456, 7458, 14910, 7458}};		/* the frame counter: from step i to the next; $4017's bit 7 */

/* ---- the voices, k cycles on ---- */
#pragma GCC push_options
#pragma GCC optimize("O2")
static void NOINL pulse(pulse_t *p, int k)
{
	if (p->t < 8) return;			/* (silent) */
	u32 m = duty[p->r0 >> 6] >> p->pos, sum = 0; int c = p->c;
	if (k >= c) {
		int i = p->pos, w = 2 * (p->t + 1);
		do { if (m & 1) sum += c; k -= c; c = w; i = (i + 1) & 7; m = duty[p->r0 >> 6] >> i; } while (k >= c);
		p->pos = i;
	}
	if (m & 1) sum += k;
	p->c = c - k; A.sp += sum * p->v;
}
/* 15 down to 0, 0 up to 15; it stands still, on its step, when a counter has ended. Under period 2 it is too fast to hear: its mean */
static void NOINL triangle(int k)
{
	u32 i = A.tr.pos, sum = 0; int c = A.tr.c;
#define TRI(i)	(((i) ^ (((i) >> 4) - 1)) & 15)
	if (A.tr.len && A.tr.lin) {
		if (A.tr.t < 2) { A.st += 15 * k; return; }
		while (k >= c) sum += TRI(i) * c, k -= c, c = A.tr.t + 1, i = (i + 1) & 31;
		A.tr.c = c - k; A.tr.pos = i;
	}
	A.st += 2 * (sum + TRI(i) * k);
}
static void NOINL hiss(int k)
{
	u32 r = A.no.sr, sum = 0; int c = A.no.c, w = noise[A.no.re & 15], t = A.no.re & 0x80 ? 6 : 1;
	if (!A.no.v) return;			/* (silent: its register waits) */
	while (k >= c) { if (!(r & 1)) sum += c; k -= c; c = w; r = r >> 1 | ((r ^ r >> t) & 1) << 14; }
	if (!(r & 1)) sum += k;
	A.no.c = c - k; A.no.sr = r; A.sn += sum * A.no.v;
}
static void NOINL get(void)			/* the sample channel's next byte, 4 cycles of the 6502's; the last one asks for the interrupt or begins again */
{
	A.dm.buf = nes_fb(A.dm.ad); A.dm.full = 1; A.dm.ad = A.dm.ad == 0xFFFF ? 0x8000 : A.dm.ad + 1; NS.stall += 4;
	if (--A.dm.left) return;
	if (A.dm.r10 & 0x40) A.dm.ad = 0xC000 + A.dm.r12 * 64, A.dm.left = A.dm.r13 * 16 + 1;
	else if (A.dm.r10 & 0x80) NS.irq |= 2;
}
static void NOINL samples(int k)
{
	int c = A.dm.c; u32 l = A.dm.lvl, sum = 0;
	while (k >= c) {
		sum += l * c; k -= c; c = A.dm.rate;
		if (!A.dm.sil) { if (A.dm.sh & 1) { if (l < 126) l += 2; } else if (l > 1) l -= 2; }
		A.dm.sh >>= 1;
		if (!--A.dm.bits) { A.dm.bits = 8; A.dm.sil = !A.dm.full; if (A.dm.full) { A.dm.sh = A.dm.buf; A.dm.full = 0; if (A.dm.left) get(); } }
	}
	A.dm.c = c - k; A.dm.lvl = l; A.sd += sum + l * k;
}
#pragma GCC pop_options

/* ---- the counters ---- */
static int target(int i) { pulse_t *p = &A.p[i]; int d = p->t >> (p->r1 & 7); return p->r1 & 8 ? p->t - d - !i : p->t + d; }		/* where the sweep goes; pulse 1's one lower */
static void gain(int i)				/* what a pulse gives: nothing at its note's end, under period 8, or with the sweep past the end, on or not */
{
	pulse_t *p = &A.p[i]; p->v = p->len && p->t > 7 && target(i) < 0x800 ? p->r0 & 0x10 ? p->r0 & 15 : p->dec : 0;
}
static void hush(void) { A.no.v = A.no.len ? A.no.r0 & 0x10 ? A.no.r0 & 15 : A.no.dec : 0; }
#define ENV(e)	do { if ((e).start) (e).start = 0, (e).dec = 15, (e).div = (e).r0 & 15; else if ((e).div) (e).div--; else { (e).div = (e).r0 & 15; if ((e).dec) (e).dec--; else if ((e).r0 & 0x20) (e).dec = 15; } } while (0)
static void NOINL quarter(int half)	/* a step of the frame counter: the envelopes, the triangle's counter; every second one the lengths and sweeps too */
{
	for (int i = 0; i < 2; i++) {
		pulse_t *p = &A.p[i]; ENV(*p);
		if (half) {
			if (p->len && !(p->r0 & 0x20)) p->len--;
			int g = target(i);
			if (!p->swd && p->r1 & 0x80 && p->r1 & 7 && p->t > 7 && g < 0x800) p->t = g < 0 ? 0 : g;
			if (!p->swd || p->swr) p->swd = p->r1 >> 4 & 7, p->swr = 0; else p->swd--;
		}
		gain(i);
	}
	ENV(A.no);
	if (A.tr.rel) A.tr.lin = A.tr.r8 & 127; else if (A.tr.lin) A.tr.lin--;
	if (!(A.tr.r8 & 0x80)) A.tr.rel = 0;
	if (half) { if (A.tr.len && !(A.tr.r8 & 0x80)) A.tr.len--; if (A.no.len && !(A.no.r0 & 0x20)) A.no.len--; }
	hush();
}

/* ---- from nes.c ---- */
static void waves(int k) { pulse(&A.p[0], k); pulse(&A.p[1], k); triangle(k); hiss(k); }
void NOINL apu_run(void)
{
	int to = NS.x < NS.n ? NS.x : NS.n;		/* (an instruction over the line's end: what is left of it is the next line's) */
	while (A.at < to) {
		int k = to - A.at; if (k > A.seq) k = A.seq;
		waves(k); samples(k); A.at += k; A.seq -= k;
		if (!A.seq) { int i = A.i; quarter(i & 1); if (i == 3 && !(A.r17 & 0xC0)) NS.irq |= 1; A.seq = gap[A.r17 >> 7][i]; A.i = (i + 1) & 3; }
	}
}
/* the mixer: NESdev's linear form (a step of a pulse 0.00752, the triangle 0.00851, the noise 0.00494, the samples 0.00335) x about 20,000: 153, 170, 99, 67; over the 114 cycles */
void NOINL apu_line(void)
{
	apu_run(); int k = 114 - A.at; if (k) waves(k), A.sd += A.dm.lvl * k;
	int s = 153 * A.sp + 85 * A.st + 99 * A.sn + 67 * A.sd; A.sp = A.st = A.sn = A.sd = 0; A.at = 0;
	nes_sound((s * 575 >> 16) - (A.off >> 8)); A.off -= A.off >> 8;		/* (the zero leaks back, 16 ms: under hearing) */
}
int apu_due(void)
{
	int e = NEVER;
	if (!(A.r17 & 0xC0)) { e = A.seq; for (int i = A.i; i < 3; i++) e += gap[0][i]; }
	if ((A.dm.r10 & 0xC0) == 0x80 && A.dm.left) { int d = A.dm.c + (A.dm.bits - 1 + 8 * (A.dm.left - 1)) * A.dm.rate; if (d < e) e = d; }		/* its last byte's fetch (one is always waiting) */
	return e - (NS.x - A.at);				/* (from the 6502's cycle, which may be past the line's end) */
}
u32 apu_rd(void)
{
	apu_run(); u32 q = NS.irq; NS.irq = q & ~1;
	return (A.p[0].len > 0) | (A.p[1].len > 0) << 1 | (A.tr.len > 0) << 2 | (A.no.len > 0) << 3 | (A.dm.left > 0) << 4 | (q & 1) << 6 | (q & 2) << 6;
}
void NOINL apu_wr(u32 r, u32 v)
{
	apu_run();
	if (r < 8) {
		pulse_t *p = &A.p[r >> 2];
		switch (r & 3) {
		case 0: p->r0 = v; break;
		case 1: p->r1 = v; p->swr = 1; break;
		case 2: p->t = (p->t & 0x700) | v; break;
		case 3: p->t = (p->t & 255) | (v & 7) << 8; p->pos = 0; p->start = 1; if (p->on) p->len = lens[v >> 3]; }
		gain(r >> 2); return;
	}
	switch (r) {
	case 8: A.tr.r8 = v; break;
	case 10: A.tr.t = (A.tr.t & 0x700) | v; break;
	case 11: A.tr.t = (A.tr.t & 255) | (v & 7) << 8; A.tr.rel = 1; if (A.tr.on) A.tr.len = lens[v >> 3]; break;
	case 12: A.no.r0 = v; hush(); break;
	case 14: A.no.re = v; break;
	case 15: A.no.start = 1; if (A.no.on) A.no.len = lens[v >> 3]; hush(); break;
	case 16: A.dm.r10 = v; A.dm.rate = rates[v & 15]; if (!(v & 0x80)) NS.irq &= ~2; break;
	/* The samples' level by hand. A stream of writes is a sample the program plays (Punch-Out, Battletoads: every 117, 185 cycles). One that stands alone sets where the next
	   sample starts, and its step is no sound but a click: Klax's, 122 to 0 before every hit, is past the Atari's 60 levels and took the voices beside it along. It moves the
	   zero instead, the line's part before it too, so that the line's mean makes no step either */
	case 17: { u32 now = NS.t0 + NS.x; int d = (v &= 127) - A.dm.lvl; if (now - A.dm.wt > 2000) A.sd += d * A.at, A.off += d * (67 << 8); A.dm.wt = now; A.dm.lvl = v; break; }
	case 18: A.dm.r12 = v; break;
	case 19: A.dm.r13 = v; break;
	case 21: {
		for (int i = 0; i < 2; i++) { if (!(A.p[i].on = v >> i & 1)) A.p[i].len = 0; gain(i); }
		if (!(A.tr.on = v >> 2 & 1)) A.tr.len = 0;
		if (!(A.no.on = v >> 3 & 1)) A.no.len = 0;
		hush(); NS.irq &= ~2;
		if (!(v & 16)) A.dm.left = 0; else if (!A.dm.left) { A.dm.ad = 0xC000 + A.dm.r12 * 64, A.dm.left = A.dm.r13 * 16 + 1; if (!A.dm.full) get(); }
		break; }
	case 23: A.r17 = v; if (v & 0x40) NS.irq &= ~1;
		A.i = 0; A.seq = 7460; if (v & 0x80) quarter(1);		/* (its reset takes 3 or 4 cycles) */
	}
}
void NES_START(apu_init)(void)
{
	memset(&A, 0, sizeof A); A.seq = 7457; A.no.sr = 1; A.no.c = 4; A.dm.rate = A.dm.c = rates[0]; A.dm.bits = 8; A.dm.sil = 1; A.p[0].c = A.p[1].c = A.tr.c = 2;
}
