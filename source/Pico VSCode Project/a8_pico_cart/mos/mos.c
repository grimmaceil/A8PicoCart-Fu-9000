/**
 * SID, SAP and NSF (music.h's core mos): one 6502 with the C64's, the Atari's or the NES's sound round it, all of it, constants too, in the
 * overlay .ov_mos, as a field runs all of it over a flash cache the pictures have emptied. mos_open.c reads the files' headers.
 * Time is the tune's own machine's: mos.cpq of its cycles pass in a quarter of a scan line, whatever the Atari is, so a tune keeps its tempo and
 * its pitch on both. Play calls, timers and interrupts are events at a cycle; the 6502 stops at the next one, not at each.
 * The sound: four steps a line, each the wave's mean over the step (an edge's place inside it by one divide, only where there is an edge), then one
 * filter of 32 taps, a line of it an output. A point a line instead folds every overtone over 7.85 kHz back into what is heard, 15 to 30 dB louder.
 * It uses core 0's hardware divider unsaved: nothing that interrupts core 0 may.
 */
#include <string.h>
#include "mos.h"
#include "mos_tab.h"

#define FAST	__attribute__((noinline))	// (a function of its own: its registers for itself, once in the RAM)
#define TAPS	32

mos_t mos;
static struct { int cycle, pc, a, x, y, s, nz, c, vdi, next; uint8_t *mem; } cpu;	// next: the next event's cycle
static uint8_t *pg[16], *wpg[16];	// a 4K page's memory less its address, to read and to write; 0: the machine's io_rd, io_wr
static int lim, trap;				// the cycle the 6502 has been run to; the JAM opcode a finished call comes back to
static uint8_t irq, idlei, wait;	// an interrupt is asked for; the flags a finished call keeps (an RSID's init ends in CLI); init() runs
static uint32_t frac;				// the cycles' fraction, 0.16
static int q[TAPS + 8];				// the last steps

#ifdef __arm__
#define DIV(a, b)	SIO[0] = (a), SIO[1] = (b); __asm volatile("b 1f\n1: b 1f\n1: b 1f\n1: b 1f\n1:")	// (its 8 cycles)
#define SIO			((volatile uint32_t *)0xD0000060)
static inline uint32_t udiv(uint32_t a, uint32_t b) { DIV(a, b); return SIO[4]; }
static inline uint32_t umod(uint32_t a, uint32_t b) { DIV(a, b); return SIO[5]; }
#else
static inline uint32_t udiv(uint32_t a, uint32_t b) { return a / b; }
static inline uint32_t umod(uint32_t a, uint32_t b) { return a % b; }
#endif

static int io_rd(int a);
static void io_wr(int a, int v), event(void);
static FAST int peek(int a) { a &= 0xFFFF; const uint8_t *p = pg[a >> 12]; return p ? p[a] : io_rd(a); }		// (a PC runs on past $FFFF)
static FAST void poke(int a, int v) { a &= 0xFFFF; uint8_t *p = wpg[a >> 12]; if (p) p[a] = v; else io_wr(a, v); }
// INC and its kind write the old value first: that acknowledges $D019
static int peekrmw(int a) { int v = peek(a); if (!wpg[a >> 12 & 15]) io_wr(a & 0xFFFF, v); return v; }
#define RAM			cpu.mem
#define PEEK(a)		peek(a)
#define POKE(a, v)	poke(a, v)
#define PEEKRMW(a)	peekrmw(a)
#define FETCH()		peek(cpu.pc++)
#define CHECK_IRQ()	do { if (irq && !(cpu.vdi & 4)) cpu.cycle += 7, c_ExecuteIrq(0x20); } while (0)
#define EVENT()		event()
#define TRAP()		do { cpu.pc--, cpu.vdi &= idlei; if (irq && !(cpu.vdi & 4)) CHECK_IRQ(); else if (cpu.cycle < cpu.next) cpu.cycle = cpu.next; } while (0)
#include "mos6502.h"

static void call(int a) { cpu.pc = a, c_Push((trap - 1) >> 8), c_Push(trap - 1); }
// a call from an init, run to its end: a second of the machine's at most (0.23 s here), then 0: it goes on in mos_play, and the play calls wait for it
static bool init(int a, int x, int y, int pc)
{
	int n = 50;
	cpu.a = a, cpu.x = x, cpu.y = y, cpu.s = 255, call(pc), wait = 1;
	for (lim = cpu.cycle; n-- && cpu.pc != trap; )
		c_DoFrame(lim += mos.frame);
	wait = 0;
	return cpu.pc == trap;
}
static uint32_t rnd;
static uint32_t noise(void) { return rnd ^= rnd << 13, rnd ^= rnd >> 17, rnd ^= rnd << 5; }		// POKEY's 17-bit counter, seen now and then

//////////////////////////////////////////////////////////////// SID, and the C64 round it
typedef struct {
	uint32_t ph, step, pw, lfsr;	// the phase and its way a quarter line, the pulse's width, 32 bits a turn
	int rem;						// cycles to the envelope's next step
	uint16_t per, stop, wv, nz;		// ... from one to the next; the level it rests at (256: it rises); the wave and the noise as they are, 12 bits
	uint8_t ctl, ad, sr, env, exp, st;	// st: 0 release, 1 decay, 2 attack
	int8_t amp;						// mu.wave's
} V;
typedef struct { int end; uint16_t latch, cnt; uint8_t cr; } T;		// end: the underflow's cycle while it runs, cnt where it stands else
static struct {
	int bp, lp, vdc, vt, cpl;		// the filter's two; $D418's slow part; the next raster interrupt's cycle; cycles a line
	uint8_t reg[32], icr[2], msk[2], d011, d012, d019, d01a,
		nmil, cia, due;				// the NMI line is down; a PSID's play call is CIA 1's timer A; that one ran out
	V v[3];
	T t[4];							// CIA 1 A, B, CIA 2 A, B
} sid;
static const uint16_t rates[16] = {9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251};	// cycles an envelope step

static void rate(V *v)			// a counter past the new period runs on to 32,768: the ADSR bug, which tunes live with
{
	int p = rates[v->st == 2 ? v->ad >> 4 : v->st ? v->ad & 15 : v->sr & 15];
	v->stop = v->st == 2 ? 256 : v->st ? (v->sr >> 4) * 17 : 0;
	v->rem += p - v->per, v->per = p;
	if (v->rem <= 0)
		v->rem += 32768;
}
static void sid_wr(int r, int d)
{
	sid.reg[r] = d;
	if (r > 20)
		return;
	int i = udiv(r, 7);
	V *v = sid.v + i;
	const uint8_t *b = sid.reg + i * 7;
	switch (r - i * 7) {
	case 0: case 1: v->step = (b[0] | b[1] << 8) * (mos.cpq >> 8); break;
	case 2: case 3: v->pw = (uint32_t)(b[2] | b[3] << 8) << 20; break;
	case 4:
		if ((d ^ v->ctl) & 1)
			v->st = d & 1 ? 2 : 0;
		if (d & 8)
			v->ph = 0, v->lfsr = 0x7FFFFF;
		v->ctl = d;
		rate(v);
		break;
	case 5: v->ad = d, rate(v); break;
	case 6: v->sr = d, rate(v); break;
	}
}
static uint32_t over(uint32_t p0, uint32_t p1, uint32_t pw)		// how much of a step from p0 to p1 lies at pw or above it (a turn's end inside it)
{
	return (p0 >= pw ? -p0 : -pw) + (p1 >= pw ? p1 - pw : 0);
}
static FAST int wave(V *v, uint32_t p0, uint32_t len, uint32_t ring)	// the wave's mean from p0 to p0 + len, 0-4,095
{
	uint32_t p1 = p0 + len, m = p0 + (len >> 1), k = v->ctl >> 4;
	switch (k) {
	case 0: return v->wv;		// it floats
	case 1: m ^= ring; return (m << 1 ^ (uint32_t)((int)m >> 31)) >> 20;
	case 2: return p1 < p0 ? (int)(((p0 >> 1) + (len >> 2)) >> 19) - (int)udiv(p1, (len >> 12) + 1) : (int)(m >> 20);
	case 4:
		if (v->ctl & 8)
			return 4095;
		if (p1 >= p0) {
			if (p0 >= v->pw)
				return 4095;
			if (p1 < v->pw)
				return 0;
			return udiv(p1 - v->pw, (len >> 12) + 1);
		}
		return udiv(over(p0, p1, v->pw), (len >> 12) + 1);
	case 3: case 5: case 6: case 7:
		if (k & 4 && m < v->pw && !(v->ctl & 8))
			return 0;
		if (k == 5)
			m ^= ring;
		else if (!(mos.flags & M8580))
			m &= 0x7FFFFFFF;
		return mos_waves[k == 3 ? 0 : k - 4][m >> 22] << 4;
	case 8: return v->nz;
	}
	return 0;
}
static FAST void env(V *v)		// its steps due
{
	int e = v->env;
	for (; v->rem <= 0; v->rem += v->per)
		if (v->st == 2) {
			v->exp = 0, e = (e + 1) & 255;
			if (e == 255)
				v->st = 1, v->per = rates[v->ad & 15], v->stop = (v->sr >> 4) * 17;
		} else if (++v->exp >= (e > 93 || !e ? 1 : e > 54 ? 2 : e > 26 ? 4 : e > 14 ? 8 : e > 6 ? 16 : 30)) {	// (the fall's bend)
			v->exp = 0;
			if (e && e != v->stop)
				e--;
		}
	v->env = e;
}
static FAST int sid_step(int cyc)
{
	uint32_t p0[3];
	int flt = 0, nf = 0, i, rise = 0, w, x, y;
	V *v;
	for (i = 0, v = sid.v; i < 3; i++, v++) {
		p0[i] = v->ph;
		if (!(v->ctl & 8)) {
			uint32_t p = v->ph += v->step;
			if (~p0[i] & p & 0x80000000)
				rise |= 1 << i;
			if ((p + 0x8000000) >> 28 != (p0[i] + 0x8000000) >> 28) {	// bit 19 of 24 rose: the noise moves on
				uint32_t l = v->lfsr = (v->lfsr << 1 | ((v->lfsr >> 22 ^ v->lfsr >> 17) & 1)) & 0x7FFFFF;
				v->nz = ((l >> 13 & 128) | (l >> 12 & 64) | (l >> 9 & 32) | (l >> 7 & 16) | (l >> 6 & 8) | (l >> 3 & 4) | (l >> 1 & 2) | (l & 1)) << 4;
			}
		}
		if ((v->rem -= cyc) <= 0) {
			if (v->env != v->stop)
				env(v);
			else				// (it rests: only the counter goes on)
				do
					v->rem += v->per;
				while (v->rem <= 0);
		}
	}
	int d17 = sid.reg[0x17], d18 = sid.reg[0x18], new = mos.flags & M8580;
	for (i = 0, v = sid.v; i < 3; i++, v++) {
		int j = i ? i - 1 : 2;		// the voice that syncs it and rings it
		V *s = sid.v + j;
		uint32_t ring = v->ctl & 4 ? s->ph & 0x80000000 : 0, len = v->ctl & 8 ? 0 : v->step;
		if (v->ctl & 2 && rise >> j & 1) {		// hard sync inside the step: the two parts by their lengths
			uint32_t f = udiv(s->ph & 0x7FFFFFFF, (s->step >> 12) + 1), b = (len >> 12) * f;
			w = (wave(v, p0[i], len - b, ring) * (int)(4096 - f) + wave(v, 0, b, ring) * (int)f) >> 12;
			v->ph = b;
		} else
			w = wave(v, p0[i], len, ring);
		v->wv = w;
		w = ((w - 2048) * (new ? v->env : env6581[v->env])) >> 5;
		v->amp = w >> 7;
		if (d17 >> i & 1)
			flt += w;
		else if (i < 2 || !(d18 & 128))
			nf += w;
	}
	x = sid.reg[0x16] << 3 | (sid.reg[0x15] & 7);
	if (!new)
		x += (flt * 210) >> 16, x = x < 0 ? 0 : x;	// the 6581's own signal bends its cutoff (cRSID)
	y = (mos.fa + x * mos.fb) >> 8;
	if (y < 720 && !new)
		y = 720;					// 0.16 of pi fc / fs: the 6581 never goes below 220 Hz
	if (y > 35400)
		y = 35400;					// 10.8 kHz: above it the loop rings by itself (f (f / 2 + 1 / Q) < 2), and nothing is heard there
	y = (2 * y - (((y * y >> 16) * y >> 16) * 21846 >> 16)) >> 4;		// 2 sin
	w = (new ? res8580 : res6581)[d17 >> 4];
	int hp = flt + ((sid.bp * w) >> 12) + sid.lp, o = 0;
	sid.bp -= (hp * y) >> 12;
	sid.lp += (sid.bp * y) >> 12;
	if (d18 & 64)
		o -= hp;
	if (d18 & 32)
		o -= sid.bp;
	if (d18 & 16)
		o += sid.lp;
	w = (d18 & 15) << 12;
	nf += w - sid.vdc;			// $D418's samples: the quick part is sound, the slow part the volume (cRSID)
	sid.vdc += (w - sid.vdc) >> 10;
	return ((nf + o) * (sid.vdc >> 8)) >> 9;
}

// All of it RAM but where $01 says otherwise: the KERNAL's place is what c64_rd answers there. Writes to page 0 go by c64_wr, for $01
static void bank(void)
{
	int b = RAM[1];
	pg[10] = pg[11] = (b & 3) == 3 ? 0 : RAM;
	pg[13] = wpg[13] = b & 3 ? 0 : RAM;
	pg[14] = pg[15] = b & 2 ? 0 : RAM;
}
static void raster(void)		// the next cycle at which the line is $D012's
{
	sid.vt = cpu.cycle - umod(cpu.cycle, mos.frame) + (sid.d012 | (sid.d011 & 128) << 1) * sid.cpl;
	if (sid.vt <= cpu.cycle)
		sid.vt += mos.frame;
}
static void nextc(void)
{
	int e = sid.vt;
	for (int i = 0; i < 4; i++)
		if (sid.t[i].cr & 1 && !(sid.t[i].cr & 64 && i & 1) && sid.t[i].end < e)
			e = sid.t[i].end;
	cpu.next = e;
	irq = mos.flags & RSID && ((sid.icr[0] & sid.msk[0]) || (sid.d019 & sid.d01a & 1));
}
// $01 for a call of a PSID's, as its format wants it: the ROMs out from where the code is
static int psid_bank(int a) { return a >= 0xE000 ? 0x35 : a >= 0xD000 ? 0x34 : a >= 0xA000 ? 0x36 : 0x37; }
static void psid_play(void)
{
	if (cpu.pc != trap || wait)	// a call that ran over its time, or init: this one is left out
		return;
	cpu.s = 255;
	if (mos.play)
		RAM[1] = psid_bank(mos.play), bank(), call(mos.play);
	else
		c_ExecuteIrq(0x20);				// (its init has put a handler in)
}
static int under(T *t)			// a timer's underflows by now
{
	int f = 0;
	while (t->cr & 1 && cpu.cycle >= t->end) {
		f++, t->end += t->latch + 1;
		if (t->cr & 8)
			t->cr &= ~1, t->cnt = t->latch;
	}
	return f;
}
static void timers(int k)		// a CIA's two up to now: before an event, and before the program reads or sets them
{
	T *b = sid.t + 2 * k + 1;
	int f = under(b - 1), g = 0;
	if ((b->cr & 0x41) == 0x41) {		// B counts A's underflows
		for (int i = f; i--; )
			if (!b->cnt--) {
				b->cnt = b->latch, g = 1;
				if (b->cr & 8)
					b->cr &= ~1;
			}
	} else
		g = under(b);
	sid.icr[k] |= (f ? 1 : 0) | (g ? 2 : 0);
	if (f && !k)
		sid.due = 1;
}
static void ev_c64(void)
{
	bool psid = !(mos.flags & RSID), now = 0;
	if (cpu.cycle >= sid.vt)
		sid.d019 |= 1, sid.vt += mos.frame, now = !sid.cia;
	timers(0), timers(1);
	now |= sid.cia & sid.due, sid.due = 0;
	if (psid && now)
		psid_play();
	nextc();
	if (!sid.nmil && sid.icr[1] & sid.msk[1] && !psid) {
		sid.nmil = 1, cpu.cycle += 7;
		c_PushPc(), c_PushFlags(0x20), cpu.vdi |= 4, cpu.pc = peek(0xFFFA) | peek(0xFFFB) << 8;
	} else
		CHECK_IRQ();
}
static int c64_rd(int a)
{
	// what a tune uses of the KERNAL, RTS elsewhere (cRSID's list): the way of the IRQ to $0314 and back, of the NMI to $0318
	static const uint8_t ea7e[9] = {0xAD, 0x0D, 0xDC, 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40}, fe43[5] = {0x78, 0x6C, 0x18, 0x03, 0x40},
		ff48[19] = {0x48, 0x8A, 0x48, 0x98, 0x48, 0xBA, 0xBD, 4, 1, 0x29, 0x10, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA, 0x6C, 0x14, 3}, vec[6] = {0x43, 0xFE, 0xE2, 0xFC, 0x48, 0xFF};
	if (a >> 12 != 13) {
		if (a >= 0xFFFA)
			return vec[a - 0xFFFA];
		if ((unsigned)(a - 0xFF48) < 19)
			return ff48[a - 0xFF48];
		if ((unsigned)(a - 0xFE43) < 5)
			return fe43[a - 0xFE43];
		if ((unsigned)(a - 0xEA7E) < 9)
			return ea7e[a - 0xEA7E];
		return a >= 0xEA31 && a < 0xEA7E ? 0xEA : 0x60;
	}
	int r = a & 31, now, k;
	bool psid = !(mos.flags & RSID);
	switch (a >> 8 & 15) {
	case 0: case 1: case 2: case 3:
		r = a & 63;
		now = udiv(umod(cpu.cycle, mos.frame), sid.cpl);
		return r == 0x12 ? now & 255 : r == 0x11 ? (sid.d011 & 127) | (now >> 1 & 128) :
			r == 0x19 ? (psid ? 0x81 : sid.d019 | 0x70 | (irq ? 128 : 0)) : r == 0x1A ? sid.d01a | 0xF0 : 0xFF;
	case 4: case 5: case 6: case 7:
		return r == 0x1B ? sid.v[2].wv >> 4 : r == 0x1C ? sid.v[2].env : sid.reg[r];
	case 12: case 13:
		k = a >> 8 & 1, r = a & 15;
		if (r == 13) {
			now = sid.icr[k] | (sid.icr[k] & sid.msk[k] ? 128 : 0);
			sid.icr[k] = 0;
			if (k)
				sid.nmil = 0;
			nextc();
			return psid && !k ? 0x81 : now;		// (an underflow inside this instruction still comes, as its edge does)
		}
		timers(k);
		if (r >= 4 && r < 8) {
			T *t = sid.t + 2 * k + (r >> 1) - 2;
			now = t->cr & 1 && !(t->cr & 64 && r > 5) ? t->end - cpu.cycle : t->cnt;
			return (r & 1 ? now >> 8 : now) & 255;
		}
		return r > 13 ? sid.t[2 * k + r - 14].cr & ~16 : r > 1 ? 0 : 0xFF;
	}
	return 0xFF;
}
static void c64_wr(int a, int d)
{
	if (a < 0x1000) {
		if (a)					// ($00 is trap: its JAM stays)
			RAM[a] = d;
		if (a == 1)
			bank();
		return;
	}
	int r = a & 15, k;
	T *t;
	switch (a >> 8 & 15) {
	case 0: case 1: case 2: case 3:
		r = a & 63;
		if (r == 0x11) sid.d011 = d;
		else if (r == 0x12) sid.d012 = d;
		else if (r == 0x19) sid.d019 &= ~d;
		else if (r == 0x1A) sid.d01a = d;
		else return;
		if (r < 0x13 && mos.flags & RSID)
			raster();
		break;
	case 4: case 5: case 6: case 7:
		if (a < 0xD420 || !(mos.flags & MORE))		// (one SID: its mirrors; more: the others' writes go nowhere)
			sid_wr(a & 31, d);
		return;
	case 12: case 13:
		k = a >> 8 & 1, t = sid.t + 2 * k, timers(k);
		if (r >= 4 && r < 8) {
			t += (r >> 1) - 2;
			t->latch = r & 1 ? (t->latch & 255) | d << 8 : (t->latch & 0xFF00) | d;
			if (r & 1 && !(t->cr & 1))
				t->cnt = t->latch;
			return;
		}
		if (r == 13) {
			sid.msk[k] = d & 128 ? sid.msk[k] | (d & 31) : sid.msk[k] & ~d;
			break;
		}
		if (r < 14)
			return;
		t += r - 14;
		if (t->cr & 1 && !(t->cr & 64 && r > 14))
			t->cnt = t->end - cpu.cycle;
		if (d & 16)
			t->cnt = t->latch;
		t->end = cpu.cycle + t->cnt + 1, t->cr = d;
		break;
	default: return;
	}
	nextc();
}
static void song_c64(int k)
{
	int i, n = mos.end - mos.data, end = mos.load + n, kernal = mos.flags & NTSC ? 17045 : 16421;	// (the KERNAL's timer: 60 a second)
	static const uint8_t vars[4][3] = {{0x03, 0x14, 0x31}, {0x03, 0x15, 0xEA}, {0x03, 0x18, 0x47}, {0x03, 0x19, 0xFE}};
	for (i = 0; i < 4; i++)
		RAM[vars[i][0] << 8 | vars[i][1]] = vars[i][2];
	RAM[0x2A6] = !(mos.flags & NTSC), RAM[0xCB] = 0x40;		// PAL; no key
	mu_read(RAM + mos.load, mos.data, end > 65536 ? 65536 - mos.load : n);
	trap = 0, RAM[0] = 2, RAM[1] = 0x37;
	wpg[0] = 0;
	if (!(mos.flags & RSID))
		RAM[1] = mos.init >= 0xA000 ? psid_bank(mos.init) : end > 0xE000 ? 0x35 : end > 0xA000 ? 0x36 : 0x37;
	bank();
	sid.cpl = mos.flags & NTSC ? 65 : 63;
	for (i = 0; i < 4; i++)
		sid.t[i].latch = sid.t[i].cnt = 0xFFFF;
	sid.t[0].latch = kernal, sid.t[0].cnt = 0, sid.t[0].cr = 1, sid.t[0].end = kernal;
	sid.msk[0] = 1, sid.d011 = 0x1B, sid.d012 = 0x37;
	for (i = 0; i < 3; i++)
		sid.v[i].lfsr = 0x7FFFFF, sid.v[i].per = sid.v[i].rem = 9;
	sid.vdc = 15 << 12, sid.reg[24] = 15;
	raster(), nextc();
	if (mos.flags & RSID)
		idlei = ~4, cpu.vdi = 4, cpu.a = k, cpu.s = 255, call(mos.init), lim = cpu.cycle;
	else {
		init(k, 0, 0, mos.init);
		k = k > 31 ? 31 : k;			// the header's speed bits, song 0's the lowest; past the 32nd song the last
		sid.cia = mos_b(0x15 - (k >> 3)) >> (k & 7) & 1;
	}
}

//////////////////////////////////////////////////////////////// POKEY, every tick at its cycle, and the Atari round it (both ASAP's rules)
#define NEVER	0x800000
#define POLYS	(31 * 15 * 131071)		// a turn of the 5-, 4- and 17-bit counters together
// a channel: a tick's cycles, the next one's cycle, its interrupt's; the step it makes next; k: ticks taken at once
typedef struct { int per, tick, timer, delta; uint8_t audf, audc, out, mute, k; } CH;
typedef struct {
	CH c[4];
	int div, rel[2];				// cycles a slow tick (28, 114), a 16-bit pair's first after a reload
	int in, sum, poly;				// the channels' sum, bent; the polynomial counters' place at cycle 0
	uint8_t audctl, skctl, irqst, init, dead;	// dead, by channel: another one hears its ticks, volume 0 or not
} POK;
static struct {
	int c0, lvl, scan, play;			// dq[0]'s cycle; the level; the next line's cycle, the next play call's
	uint32_t c0f, file;					// c0's part of a quarter line, 0.24; SAP R: the next nine registers' place
	uint32_t qpc;						// mos.qpc; 0 while init runs, which is not heard
	uint8_t consol, late;				// late: init has not come back
	int dq[32];							// the level's steps by quarter line, 8 fraction bits: 8 to play, the rest an instruction's or a WSYNC's
	POK p[2];
} ata;
// a call that keeps the registers
static const uint8_t keep[15] = {0x08, 0x48, 0x8A, 0x48, 0x98, 0x48, 0x20, 0, 0, 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40};
#define KEEP	0xD3E0
#define DONE	0xD3FE					// (trap)

static void step(int cyc, int d)		// the level moves by d at a cycle: its part of that quarter line now, the rest in the next
{
	uint32_t i = (uint32_t)(cyc - ata.c0) * ata.qpc + ata.c0f, f = i >> 16 & 255;
	i >>= 24;
	ata.dq[i] += d * (int)(256 - f), ata.dq[i + 1] += d * (int)f;
}
static void delta(POK *p, int cyc, int d, int muted)
{
	p->in += d;
	if (muted & 2)
		return;
	int n = sums[p->in];
	if (n != p->sum)
		step(cyc, n - p->sum), p->sum = n;
}
static FAST void tick(POK *p, CH *c, int cyc, int n)
{
	int a = c->audc;
	if (c->k > 1 && !(a & 16) && (a & 0xD0) != 0x40 && !(p->dead >> n & 1) && !p->init) {	// ticks quicker than a quarter line: k (odd) at once
		// (not the 4-bit counter gated by the 5-bit one: that is a buzz one hears)
		c->tick += c->per * c->k;
		if (!(a & 32)) {			// noise: how many of the k are high, so far a level between 0 and the volume
			static const uint8_t ones[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
			int m = noise() & ((1 << c->k) - 1), v = a & 15, l = a & 64 ? v >> 1 : (int)udiv((ones[m & 15] + ones[m >> 4]) * v + (c->k >> 1), c->k);
			delta(p, cyc, l - (c->delta > 0 ? c->delta : 0), c->mute);
			c->delta = l ? l : -v;
			return;
		}
		c->out ^= 1;				// a square wave: at an odd fraction of its rate, still above 32 kHz, the mean is the same
	} else if (c->tick += c->per, (a & 0xB0) == 0xA0)
		c->out ^= 1;
	else if (a & 16 || p->init)
		return;
	else {
		uint32_t poly = cyc + p->poly - n;
		if (a < 128 && !(0x65BD44E0 >> umod(poly, 31) & 1))		// the 5-bit counter
			return;
		if (a & 32)
			c->out ^= 1;
		else {
			int o;
			if (a & 64)
				o = 0x5370 >> umod(poly, 15);					// the 4-bit
			else if (p->audctl & 128)
				poly = umod(poly, 511), o = poly9[poly >> 3] >> (poly & 7);
			else
				o = noise();
			if (c->out == (o & 1))
				return;
			c->out = o & 1;
		}
	}
	delta(p, cyc, c->delta = -c->delta, c->mute);
}
static void down(POK *p, CH *c, int cyc)	// the high-pass: another channel's tick puts this one's level down
{
	if (c->delta > 0 && !c->mute)
		delta(p, cyc, c->delta = -c->delta, c->mute);
}
static FAST void gen(POK *p, int end)		// all ticks before end, in their order
{
	CH *c = p->c;
	for (int i = 0; i < 4; i++)		// a channel at volume 0 that steers no other: its ticks at once
		if (c[i].tick < end && !(c[i].audc & 15) && !(p->dead >> i & 1))
			c[i].tick += c[i].per * (udiv(end - 1 - c[i].tick, c[i].per) + 1);
	for (;;) {
		int t = end;
		for (int i = 0; i < 4; i++)
			if (c[i].tick < t)
				t = c[i].tick;
		if (t == end)
			return;
		if (t == c[2].tick) {
			if (p->audctl & 4) down(p, c, t);
			tick(p, c + 2, t, 2);
		}
		if (t == c[3].tick) {
			if (p->audctl & 8) c[2].tick = t + p->rel[1];
			if (p->audctl & 2) down(p, c + 1, t);
			tick(p, c + 3, t, 3);
		}
		if (t == c[0].tick) {
			if ((p->skctl & 0x88) == 8) c[1].tick = t + c[1].per;
			tick(p, c, t, 0);
		}
		if (t == c[1].tick) {
			if (p->audctl & 16) c[0].tick = t + p->rel[0];
			else if (p->skctl & 8) c[0].tick = t + c[0].per;
			tick(p, c + 1, t, 1);
		}
	}
}
static void periods(POK *p, int i)		// of channels i and i + 1
{
	CH *c = p->c + i;
	int j = p->audctl >> (i ? 3 : 4) & 1, f = p->audctl >> (i ? 5 : 6) & 1;		// joined, at 1.79 MHz
	int d = p->div, lo = c->audf, w = lo + (c[1].audf << 8);
	c->per = j ? (f ? 256 : d << 8) : f ? lo + 4 : d * (lo + 1);
	c[1].per = j ? (f ? w + 7 : d * (w + 1)) : d * (c[1].audf + 1);
	p->rel[i >> 1] = j ? (f ? lo + 4 : d * (lo + 1)) : c->per;
	c->k = udiv(28, c->per) | 1, c[1].k = udiv(28, c[1].per) | 1;
}
static void mute(CH *c, int on, int m, int cyc)
{
	if (on)
		c->mute |= m, c->tick = NEVER;
	else if (c->mute &= ~m, !c->mute && c->tick == NEVER)
		c->tick = cyc;
}
static void steer(POK *p)
{
	int a = p->audctl;
	p->dead = (a & 4 ? 4 : 0) | (a & 2 ? 8 : 0) | (a & 16 && p->c[0].audc & 15 ? 2 : 0) | (a & 8 && p->c[2].audc & 15 ? 8 : 0) | (p->skctl & 8 ? 3 : 0);
}
static void initmute(POK *p, int t)		// SKCTL's reset: only the channels at 1.79 MHz go on
{
	int i = p->init, a = p->audctl;
	mute(p->c, i && !(a & 0x40), 1, t), mute(p->c + 1, i && (a & 0x50) != 0x50, 1, t);
	mute(p->c + 2, i && !(a & 0x20), 1, t), mute(p->c + 3, i && (a & 0x28) != 0x28, 1, t);
	steer(p);
}
static void pokey(POK *p, int r, int d)
{
	int t = cpu.cycle;
	CH *c = p->c + (r >> 1 & 3);
	if (r < 10 || r == 15)
		gen(p, t);
	switch (r) {
	case 0: case 2: case 4: case 6: c->audf = d, periods(p, r >> 1 & 2); break;
	case 1: case 3: case 5: case 7:
		c->audc = d, steer(p);
		r = d & 15;
		if (d & 16)
			delta(p, t, c->delta > 0 ? r - c->delta : r, c->mute), c->delta = r;
		else if (c->delta > 0)
			delta(p, t, r - c->delta, c->mute), c->delta = r;
		else
			c->delta = -r;
		break;
	case 8: p->audctl = d, p->div = d & 1 ? 114 : 28, periods(p, 0), periods(p, 2), initmute(p, t); break;
	case 9:							// STIMER
		for (r = 0; r < 4; r++) {
			c = p->c + r;
			if (c->tick != NEVER)
				c->tick = t + (r & 1 ? c->per : p->rel[r >> 1]);
			if (c->out)
				c->out = 0, delta(p, t, c->delta = -c->delta, c->mute);
		}
		break;
	case 14:						// IRQEN: timers 1, 2 and 4
		p->irqst |= ~d;
		for (r = 3; ; r >>= 1) {
			c = p->c + r;
			if (d & p->irqst & (r + 1)) {
				if (c->timer == NEVER) {
					int k = c->tick;
					while (k < t)
						k += c->per;
					c->timer = k;
					if (cpu.next > k)
						cpu.next = k;
				}
			} else
				c->timer = NEVER;
			if (!r)
				break;
		}
		irq = ata.p[0].irqst != 255;
		break;
	case 15:
		p->skctl = d;
		if (p->init && d & 3)
			p->poly = POLYS - 1 - t;		// (the counters start)
		p->init = !(d & 3);
		initmute(p, t), mute(p->c + 2, d & 16, 4, t), mute(p->c + 3, d & 16, 4, t);
	}
}
static void ev_atari(void)
{
	int t = cpu.cycle;
	if (t >= ata.scan) {
		if (t - ata.scan < 50)
			t = cpu.cycle += 9;			// the refresh
		ata.scan += 114;
		if (t >= ata.play) {
			ata.play += mos.every;
			switch (mos.type) {
			case 'B': case 'C':			// (a call that runs over its time is dropped for the next, as in ASAP)
				if (ata.late && cpu.pc != trap)
					break;
				ata.late = 0, call(mos.play), cpu.s = 0xFD;
				break;
			case 'D':
				if (mos.play)
					c_PushPc(), cpu.pc = KEEP;
				break;
			case 'S':					// (SoftSynth's own count, in its places)
				if (!--RAM[0x45])
					RAM[0xB07B]++;
				break;
			case 'R':					// AUDF1 to AUDCTL as they were written down, a call's nine
				for (int i = 0; i < 9 && ata.file < mos.end; i++)
					pokey(ata.p, i, *mu_at(ata.file++));
				mu.end |= ata.file >= mos.end;
			}
		}
	}
	cpu.next = ata.scan;
	for (int k = 0; k <= (mos.flags & STEREO ? 1 : 0); k++)
		for (int i = 3; ; i >>= 1) {
			CH *c = ata.p[k].c + i;
			if (t >= c->timer)
				ata.p[k].irqst &= ~(i + 1), c->timer = NEVER;
			else if (c->timer < cpu.next)
				cpu.next = c->timer;
			if (!i)
				break;
		}
	irq = ata.p[0].irqst != 255;
	CHECK_IRQ();
}
static POK *chip(int a) { return ata.p + (mos.flags & STEREO && a & 16 ? 1 : 0); }
static int atari_rd(int a)
{
	POK *p = chip(a);
	int t;
	switch (a & 0xFF0F) {
	case 0xD004: return a == 0xD014 ? (mos.flags & NTSC ? 15 : 1) : RAM[a];
	case 0xD00F: return a == 0xD01F ? ~ata.consol & 15 : RAM[a];
	case 0xD20A:						// RANDOM
		if (p->init)
			return 255;
		if (!(p->audctl & 128))
			return noise() & 255;
		t = umod(cpu.cycle + p->poly, 511);
		return (poly9[t >> 3] | poly9[(t >> 3) + 1] << 8) >> (t & 7) & 255;
	case 0xD20C: case 0xD20F: return 255;
	case 0xD20E: return p->irqst;
	case 0xD40B: return udiv(umod(cpu.cycle, mos.frame), 228);		// VCOUNT
	case 0xD40F: return umod(cpu.cycle, mos.frame) < 28291 ? 0x1F : 0x5F;		// NMIST
	}
	return RAM[a];
}
static void atari_wr(int a, int d)
{
	if (a >> 8 == 0xD2)
		pokey(chip(a), a & 15, d);
	else if ((a & 0xFF0F) == 0xD40A) {		// WSYNC
		int x = umod(cpu.cycle, 114);
		cpu.cycle += (x <= 106 ? 106 : 220) - x;
	} else {
		if (a >> 8 == mos.covox)
			step(cpu.cycle, (d - RAM[a]) * 2);
		if ((a & 0xFF1F) == 0xD01F) {
			if ((ata.consol ^ d) & 8)		// the console's speaker
				step(cpu.cycle, d & 8 ? -128 : 128);
			ata.consol = d;
		}
		RAM[a] = d;
	}
}
static void song_atari(int k)
{
	uint32_t p = mos.data;
	pg[13] = wpg[13] = 0;
	if (mos.mod)
		mod6_load();
	while (!mos.mod && mos.type != 'R' && p + 4 < mos.end) {		// the blocks: first and last address, the bytes
		int a = mos_w(p), n = mos_w(p + 2) - a + 1;
		if (a == 0xFFFF) {
			p += 2;
			continue;
		}
		p += 4, n = n < 0 ? 0 : n > (int)(mos.end - p) ? (int)(mos.end - p) : n;
		mu_read(RAM + a, p, n), p += n;
	}
	trap = DONE, RAM[DONE] = 2, idlei = 255, ata.consol = 8, ata.file = mos.data;
	memcpy(RAM + KEEP, keep, 15), RAM[KEEP + 7] = mos.play, RAM[KEEP + 8] = mos.play >> 8;
	for (int i = 0; i < 2; i++) {
		POK *q = ata.p + i;
		q->div = 28, q->irqst = 255, q->skctl = 3, q->poly = POLYS;
		for (int j = 0; j < 4; j++)
			q->c[j].timer = NEVER;
		periods(q, 0), periods(q, 2), initmute(q, 0);
	}
	ata.play = NEVER;
	if (mos.type == 'C')
		ata.late = !(init(0x70, mos.music & 255, mos.music >> 8, mos.play - 3) && init(0, k, 0, mos.play - 3));
	else if (mos.type == 'B')
		ata.late = !init(k, 0, 0, mos.init);
	else
		cpu.pc = mos.type == 'R' ? DONE : mos.init, cpu.a = k, cpu.s = 255;
	for (int i = 0; i < 2; i++)
		gen(ata.p + i, cpu.cycle);
	memset(ata.dq, 0, sizeof ata.dq);
	ata.qpc = mos.qpc, ata.c0 = lim = ata.play = cpu.cycle, cpu.next = 0;
}

//////////////////////////////////////////////////////////////// the 2A03 (NESdev's numbers), and the NES round it
typedef struct { uint32_t ph, step; int8_t amp; uint8_t r[4], len, env, div, start, sdiv, srel; uint16_t t; } N;
static struct {
	int left, tick, play, noise;		// cycles to the DMC's next bit, to the frame counter's next step; the next play call's cycle; the noise's clock
	uint16_t addr, n, a0, n0, per, nper, lfsr, was;		// the DMC's sample; its period, the noise's; the noise's mean over the last step it moved in
	uint8_t bits, sh, lvl, loop;		// the DMC's
	uint8_t en, fr, five, lin, linr;	// $4015; the frame counter's step, its five-step way; the triangle's own count, its reload
	uint8_t hand, tag[16];				// slot's
	N ch[4];							// pulse 1, pulse 2, triangle, noise
} nes;
static const uint8_t lens[32] = {10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14, 12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static const uint16_t noises[2][16] = {	// NTSC, PAL
		{4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068},
		{4, 8, 14, 30, 60, 88, 118, 148, 188, 236, 354, 472, 708, 944, 1890, 3778}},
	dmcs[2][16] = {
		{428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54},
		{398, 354, 316, 298, 276, 236, 210, 198, 176, 148, 132, 118, 98, 78, 66, 50}};

// Window w of $8000-$FFFF shows the file's 4K bank b: from one of the thirteen 4K places of the 64K that the machine leaves free, read there when
// first used, over the bank longest there of those no window shows
static void slot(int w, int b)
{
	int s, i, o = b * 4096 - (mos.load & 0xFFF), n = mos.end - mos.data - o, k = o < 0 ? -o : 0;
	for (s = 1; s < 16; s++)
		if (nes.tag[s] == b + 1)
			goto got;
again:
	nes.hand = nes.hand == 15 ? 1 : nes.hand == 5 ? 8 : nes.hand + 1;		// (0: the RAM; 6, 7: $6000's)
	for (i = 8; i < 16; i++)
		if (i != w + 8 && pg[i] == RAM + (nes.hand - i) * 4096)
			goto again;
	s = nes.hand, nes.tag[s] = b + 1;
	n = n > 4096 ? 4096 : n;
	memset(RAM + s * 4096, 0, 4096);
	if (n > k)
		mu_read(RAM + s * 4096 + k, mos.data + o + k, n - k);
got:
	pg[w + 8] = RAM + (s - w - 8) * 4096;
}
static void nstep(N *c) { c->t &= 2047, c->step = c->t < 8 ? 0 : udiv(mos.apuk, c->t + 1) << 4; }
static void quarter(int half)		// the frame counter's step: envelopes and the triangle's count; every second one lengths and sweeps too
{
	for (N *c = nes.ch; c < nes.ch + 4; c++) {
		bool tri = c == nes.ch + 2;
		if (tri) {
			if (nes.linr)
				nes.lin = c->r[0] & 127;
			else if (nes.lin)
				nes.lin--;
			if (!(c->r[0] & 128))
				nes.linr = 0;
		} else if (c->start)
			c->start = 0, c->env = 15, c->div = c->r[0] & 15;
		else if (c->div)
			c->div--;
		else {
			c->div = c->r[0] & 15;
			if (c->env)
				c->env--;
			else if (c->r[0] & 32)
				c->env = 15;
		}
		if (!half)
			continue;
		if (c->len && !(c->r[0] & (tri ? 128 : 32)))
			c->len--;
		if (c < nes.ch + 2) {
			int s = c->r[1] & 7, d = c->t >> s, n = c->r[1] & 8 ? c->t - d - (c == nes.ch) : c->t + d;
			if (!c->sdiv && c->r[1] & 128 && s && c->t >= 8 && n < 2048)
				c->t = n < 0 ? 0 : n, nstep(c);
			if (!c->sdiv || c->srel)
				c->sdiv = c->r[1] >> 4 & 7, c->srel = 0;
			else
				c->sdiv--;
		}
	}
}
static void apu_wr(int a, int d)
{
	if (a >= 0x5FF8 && a < 0x6000) {
		slot(a - 0x5FF8, d);
		return;
	}
	int r = a - 0x4000, pal = !(mos.flags & NTSC);
	if ((unsigned)r > 23)
		return;
	if (r < 16) {
		N *c = nes.ch + (r >> 2);
		c->r[r & 3] = d;
		switch (r & 3) {
		case 1: c->srel = 1; break;
		case 2:
			if (r == 14)
				nes.nper = noises[pal][d & 15];
			else
				c->t = (c->t & 0x700) | d, nstep(c);
			break;
		case 3:
			if (nes.en >> (r >> 2) & 1)
				c->len = lens[d >> 3];
			if (r == 15)
				c->start = 1;
			else {
				c->t = (c->t & 255) | (d & 7) << 8, nstep(c);
				if (r == 11)
					nes.linr = 1;
				else
					c->start = 1, c->ph = 0;
			}
		}
		return;
	}
	switch (r) {
	case 16: nes.per = dmcs[pal][d & 15], nes.loop = d & 64; break;
	case 17: nes.lvl = d & 127; break;
	case 18: nes.a0 = 0xC000 | d << 6; break;
	case 19: nes.n0 = d << 4 | 1; break;
	case 21:
		nes.en = d;
		for (int i = 0; i < 4; i++)
			if (!(d >> i & 1))
				nes.ch[i].len = 0;
		if (!(d & 16))
			nes.n = 0;
		else if (!nes.n)
			nes.addr = nes.a0, nes.n = nes.n0;
		break;
	case 23:
		nes.five = d & 128, nes.fr = 0, nes.tick = pal ? 8313 : 7457;
		if (nes.five)
			quarter(1);
	}
}
static int area(uint32_t p0, uint32_t len, uint32_t pw)		// how much of a step lies above pw, 0-4,096
{
	uint32_t p1 = p0 + len;
	if (p1 < p0)
		return udiv(over(p0, p1, pw), (len >> 12) + 1);
	return p0 >= pw ? 4096 : p1 < pw ? 0 : udiv(p1 - pw, (len >> 12) + 1);
}
static FAST int apu_step(int cyc)
{
	static const uint32_t duty[4] = {0xE0000000, 0xC0000000, 0x80000000, 0x40000000};
	int p = 0, t, n, i;
	if ((nes.tick -= cyc) <= 0) {
		nes.tick += mos.flags & NTSC ? 7457 : 8313;
		if (nes.five) {
			if (nes.fr != 3)
				quarter(nes.fr == 1 || nes.fr == 4);
			nes.fr = nes.fr == 4 ? 0 : nes.fr + 1;
		} else
			quarter(nes.fr & 1), nes.fr = (nes.fr + 1) & 3;
	}
	N *c = nes.ch;
	for (i = 0; i < 2; i++, c++) {
		uint32_t p0 = c->ph;
		c->ph += c->step;
		int s = c->r[1] & 7;		// (silent where the sweep would go over the top)
		s = c->len && c->step && (c->r[1] & 8 || c->t + (c->t >> s) < 2048) ?
			area(p0, c->step, duty[c->r[0] >> 6]) * (c->r[0] & 16 ? c->r[0] & 15 : c->env) : 0;
		p += s, c->amp = s >> 9;
	}
	i = c->len && nes.lin;			// the triangle: it stops where it is
	if (i && c->t > 1)
		c->ph += c->step >> 1;
	t = c->ph >> 27, t = (t < 16 ? 15 - t : t - 16) * 3, c->amp = i ? t * 2 : 0;
	c++;
	nes.noise -= cyc;
	for (n = i = 0; nes.noise <= 0; nes.noise += nes.nper, i++)
		nes.lfsr = nes.lfsr >> 1 | ((nes.lfsr ^ nes.lfsr >> (c->r[2] & 128 ? 6 : 1)) & 1) << 14, n += ~nes.lfsr & 1;
	if (i)
		nes.was = i == 1 ? n << 5 : (int)udiv(n << 5, i);		// the mean of its clocks, 0-32
	n = c->len ? nes.was * (c->r[0] & 16 ? c->r[0] & 15 : c->env) >> 4 : 0;
	t += n, c->amp = n << 2;
	if ((nes.left -= cyc) <= 0) {	// the DMC (its fastest bits are nearly two steps apart)
		nes.left += nes.per;
		if (!nes.sh && nes.n) {
			nes.sh = 8, nes.bits = peek(nes.addr), nes.addr = (nes.addr + 1) | 0x8000;
			if (!--nes.n && nes.loop)
				nes.addr = nes.a0, nes.n = nes.n0;
		}
		if (nes.sh) {
			if (nes.bits & 1) {
				if (nes.lvl < 126)
					nes.lvl += 2;
			} else if (nes.lvl > 1)
				nes.lvl -= 2;
			nes.bits >>= 1, nes.sh--;
		}
	}
	return apu_p[p >> 9] + apu_t[t + nes.lvl];
}
static void ev_nes(void)
{
	if (cpu.cycle >= nes.play) {
		nes.play += mos.every;
		if (cpu.pc == trap)
			cpu.s = 255, call(mos.play);
	}
	cpu.next = nes.play;
}
static int apu_rd(int a)
{
	int f = nes.n ? 16 : 0;
	if (a == 0x5000)
		return 2;						// (trap)
	for (int i = 0; i < 4; i++)
		f |= nes.ch[i].len ? 1 << i : 0;
	return a == 0x4015 ? f : a >> 8;
}
static void song_nes(int k)
{
	int i, pal = !(mos.flags & NTSC);
	trap = 0x5000, idlei = 255;
	memset(pg, 0, sizeof pg), memset(wpg, 0, sizeof wpg);
	pg[0] = wpg[0] = pg[6] = wpg[6] = pg[7] = wpg[7] = RAM;
	nes.hand = 5;
	for (i = 0; i < 8; i++) {			// (no banks: the file from its load address on)
		int b = mos.flags & BANKED ? mos.bank[i] : i + 8 - (mos.load >> 12);
		if (b >= 0)
			slot(i, b);
	}
	nes.lfsr = 1, nes.noise = nes.nper = 4, nes.per = nes.left = 428;
	for (i = 0; i < 20; i++)
		apu_wr(0x4000 + i, 0);
	apu_wr(0x4015, 15), apu_wr(0x4017, 0x40);
	nes.play = cpu.next = NEVER;
	init(k, pal, 0, mos.init);
	nes.play = cpu.next = lim = cpu.cycle;
}

//////////////////////////////////////////////////////////////// the three together
static FAST int io_rd(int a) { return mos.mach == C64 ? c64_rd(a) : mos.mach == ATARI ? atari_rd(a) : apu_rd(a); }
static FAST void io_wr(int a, int v)
{
	if (mos.mach == C64)
		c64_wr(a, v);
	else if (mos.mach == ATARI)
		atari_wr(a, v);
	else
		apu_wr(a, v);
}
static FAST void event(void)
{
	if (mos.mach == C64)
		ev_c64();
	else if (mos.mach == ATARI)
		ev_atari();
	else
		ev_nes();
}

void mos_song(int k)		// tune k from its start: the program anew, as the last start has run in it
{
	memset(&cpu, 0, sizeof cpu), memset(&sid, 0, sizeof sid), memset(&ata, 0, sizeof ata), memset(&nes, 0, sizeof nes), memset(q, 0, sizeof q);
	mos_rate();
	RAM = mos.mem, frac = 0, irq = 0, rnd = 1, mu.len = mos.len[k];
	memset(RAM, 0, 65536);
	for (int i = 0; i < 16; i++)
		pg[i] = wpg[i] = RAM;
	if (mos.mach == C64)
		song_c64(k);
	else if (mos.mach == ATARI)
		song_atari(k);
	else
		song_nes(k);
}

static FAST int down4(const int *p)	// the 32 newest steps to an output
{
	int s = 0;
#define F(i) s += (p[i] + p[31 - i]) * fir[i];
	F(0) F(1) F(2) F(3) F(4) F(5) F(6) F(7) F(8) F(9) F(10) F(11) F(12) F(13) F(14) F(15)
	return s >> 15;
}
void mos_play(int32_t *out, int n)
{
	int stereo = mos.flags & STEREO ? 1 : 0, i, l;
	for (int at = 0; at < n / 2; at++) {	// two lines: a point of mu.wave
		if (mos.mach == ATARI) {
			frac = (frac & 0xFFFF) + mos.cpq * 8, lim += frac >> 16;
			c_DoFrame(lim);
			for (i = 0; i <= stereo; i++)
				gen(ata.p + i, lim);
			for (i = 0; i < 8; i++)
				ata.lvl += ata.dq[i], q[TAPS + i] = ata.lvl >> (4 + stereo);
			memmove(ata.dq, ata.dq + 8, 24 * 4), memset(ata.dq + 24, 0, 8 * 4);
			ata.c0 = lim, ata.c0f = (frac & 0xFFFF) * mos.qpc >> 16;
		} else
			for (i = 0; i < 8; i++) {
				frac = (frac & 0xFFFF) + mos.cpq;
				int d = frac >> 16;
				c_DoFrame(lim += d);
				q[TAPS + i] = mu.skip ? 0 : mos.mach == C64 ? sid_step(d) : apu_step(d);
			}
		for (i = 4; i <= 8; i += 4)		// the three chips about as loud as each other
			l = down4(q + i), *out++ = mos.mach == C64 ? l * 3 >> 2 : l * 2;
		memmove(q, q + 8, TAPS * 4);
		if (mos.mach == C64)
			for (i = 0; i < 3; i++)
				mu.wave[i][at] = sid.v[i].amp;
		else if (mos.mach == NES) {
			for (i = 0; i < 4; i++)
				mu.wave[i][at] = nes.ch[i].amp;
			mu.wave[4][at] = nes.lvl - 64;
		} else
			for (i = 0; i < 4 << stereo; i++)
				l = ata.p[i >> 2].c[i & 3].delta, mu.wave[i][at] = l > 0 ? l * 8 : 0;
	}
	if (mos.mach == C64)
		for (i = 0; i < 3; i++)
			mu.note[i] = sid.v[i].ctl & 0x70 && sid.v[i].env ? mu_note((sid.v[i].step >> 12) * mu.rate >> 14) : 0;		// (step x 4 rate / 2^32 Hz)
	else if (mos.mach == NES)
		for (i = 0; i < 3; i++)
			mu.note[i] = nes.ch[i].len && nes.ch[i].step ? mu_note(udiv(i == 2 ? 894886 : 1789773, nes.ch[i].t + 1)) : 0;
	else
		for (i = 0; i < 4 << stereo; i++) {
			CH *c = ata.p[i >> 2].c + (i & 3);
			// (8 x 1773447; to 7.9 kHz)
			mu.note[i] = c->audc & 15 && (c->audc & 0xB0) == 0xA0 && c->per > 112 ? mu_note(udiv(14187576, c->per)) : 0;
		}
	for (; lim >= mos.frame; lim -= mos.frame) {	// all cycles back by whole fields of the tune's machine
		int f = mos.frame;
		cpu.cycle -= f, cpu.next -= f, sid.vt -= f, ata.c0 -= f, ata.scan -= f, ata.play -= f, nes.play -= f;
		for (i = 0; i < 4; i++)
			sid.t[i].end -= f;
		for (POK *p = ata.p; p < ata.p + 2; p++) {
			p->poly += f;
			if (p->poly >= 2 * POLYS)
				p->poly -= POLYS;
			for (i = 0; i < 4; i++) {
				if (p->c[i].tick != NEVER)
					p->c[i].tick -= f;
				if (p->c[i].timer != NEVER)
					p->c[i].timer -= f;
			}
		}
	}
}
