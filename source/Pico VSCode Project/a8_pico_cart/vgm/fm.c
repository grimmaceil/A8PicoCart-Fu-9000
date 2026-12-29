/**
 * The YM2612's FM, for vgm.c, in its overlay: six channels of four operators at the chip's own rate (its clock / 144: 53,267 Hz), each channel by itself up
 * to the sample from which a write to it counts, an operator at a time over up to FM_RUN samples, so that a loop's few values stay in registers. Bit for
 * bit what MAME's fm.cpp makes a sample at a time (tests/music/run_ay.sh fm). A line gets the mean of its 3.4 samples, to the part of one. Not in it: the
 * envelopes' SSG-EG shapes, CSM (keys by timer A), the DAC's step at zero. Mono: a channel on one side only is half as loud, one on neither silent.
 */
#include <string.h>
#include "vgm.h"
#include "fmtab.h"
#define FAST	__attribute__((noinline))
#define LOUD	832			// attenuation from which on all is 0: the 13 octaves of fm_tab
enum { OFF, REL, SUS, DEC, ATT };

static void rate(fm_op *o, int s)			// into state s: how often its envelope moves, and by what
{
	int r = o->r[s] + o->ksr - 32;
	o->state = s, o->msk = 4095, o->sel = 0;		// (the count is never 0: never)
	if (r >= 2 && (s != ATT || r < 62))		// (a full attack that didn't begin with the key is stuck, as in the chip)
		o->sh = r < 44 ? 11 - (r >> 2) : 0, o->msk = (1 << o->sh) - 1, o->sel = (r < 48 ? r & 3 : r < 60 ? r - 44 : 16) * 8;
}
static FAST void eg(fm_op *o, uint32_t cnt)	// the envelope's step at count cnt
{
	int v = o->vol, i = fm_inc[o->sel + (cnt >> o->sh & 7)];
	if (o->state == ATT) {
		v += (~v * i) >> 4;
		if (v <= 0)
			v = 0, rate(o, o->sl ? DEC : SUS);
	} else {
		v += i;
		if (o->state == DEC) {
			if (v >= o->sl)
				rate(o, SUS);
		} else if (v > 1022)
			v = 1023, o->msk = 4095, o->state = o->state == REL ? OFF : SUS;		// (it stays there: no more steps)
	}
	o->vol = v;
}

// The operators over a run. The envelope: every third sample counts one, and it moves when the count has msk's bits all 0 (4,096 is 1 again), so as many
// samples as lie before that have one attenuation. A level is two reads: fm_tab's first 1,024 are the sine's places among the rest, by the phase, and the
// attenuation moves the place on
#define AT(p, i)	(*(int16_t *)((uint8_t *)(p) + (i)))
#ifdef __arm__
#define KEEP(p)	({ const uint8_t *t_; __asm("" : "=l"(t_) : "0"(p)); t_; })		// (a register for it through the loop: gcc reads it anew each time)
#else
#define KEEP(p)	((const uint8_t *)(p))
#endif
#define END		(2048 + LOUD * 16)
#define STEPS		/* the end of a stretch of m samples: the run's, or a step */ \
		if (d -= m) \
			break; \
		d = 3, cnt = (cnt | o->msk) + 1; \
		if (cnt == 4096) \
			cnt = 1; \
		if (!(cnt & o->msk)) \
			eg(o, cnt); \
		if (!n) \
			break;
static inline __attribute__((always_inline)) void op(const fm_t *f, fm_op *o, const int16_t *in, int16_t *out, const int mod, const int add)
{
	uint32_t ph = o->phase, inc = o->inc, cnt = f->cnt, am = (f->am & -o->am) + o->tl + f->mute, v, p;
	int n = f->n, d = f->t, m, i, x;
	for (;;) {
		d += 3 * (~cnt & o->msk), m = d < n ? d : n, n -= m, v = o->vol + am, out += m, in += m;
		if (v < LOUD) {
			const uint8_t *t = KEEP(fm_tab);
			v <<= 4, i = -m * 2;			// (one index, in bytes, up to 0: with it the loop's values fit the registers)
			do {
				p = ph;
				if (mod)
					p += (uint32_t)(AT(in, i) >> 1) << 22;
				p = AT(t, p >> 22 << 1) + v, ph += inc, x = 0;
				if (p < END)
					x = AT(t, p);
				if (add)
					x += AT(out, i);
				AT(out, i) = x;
			} while (i += 2);
		} else {
			ph += inc * m;
			if (!add)
				memset(out - m, 0, m * 2);
		}
		STEPS
	}
	o->phase = ph;
}
static FAST void op_mod(const fm_t *f, fm_op *o, const int16_t *in, int16_t *out) { op(f, o, in, out, 1, 0); }
static FAST void op_mod_add(const fm_t *f, fm_op *o, const int16_t *in, int16_t *out) { op(f, o, in, out, 1, 1); }
static FAST void op_own(const fm_t *f, fm_op *o, int16_t *out) { op(f, o, out, out, 0, 0); }
static FAST void op_own_add(const fm_t *f, fm_op *o, int16_t *out) { op(f, o, out, out, 0, 1); }
static FAST void op_first(const fm_t *f, fm_ch *c, int16_t *out)		// the first one, which its own last two levels modulate
{
	fm_op *o = c->o;
	uint32_t ph = o->phase, inc = o->inc, cnt = f->cnt, am = (f->am & -o->am) + o->tl + f->mute, v, p;
	int n = f->n, d = f->t, m, i, x = c->f1, y = c->f0, fb = c->fb;
	for (;;) {
		d += 3 * (~cnt & o->msk), m = d < n ? d : n, n -= m, v = (o->vol + am) << 4;
		const uint8_t *t = KEEP(fm_tab);
		out += m, i = -m * 2;
		do {
			p = ph + ((uint32_t)((x + y) >> fb) << 22), y = x, x = 0, ph += inc;
			p = AT(t, p >> 22 << 1) + v;
			if (p < END)
				x = AT(t, p);
			AT(out, i) = x;
		} while (i += 2);
		STEPS
	}
	o->phase = ph, c->f0 = y, c->f1 = x;
}

static void incs(const fm_t *f, fm_ch *c)	// the operators' steps, after a write or the LFO's: F-number and block, the LFO's part of it, detune, multiple; the key's scaling
{
	// the LFO's depths 1-5, a digit of 4 bits for each of a quarter wave's eight steps; 6 and 7 are 5's twice and four times. What it is for the F-number's top
	// bit, in quarters; half of it for the next, and so on, each cut to a whole
	static const uint32_t depth[6] = {0, 0x11110000, 0x22111000, 0x33221100, 0x43222100, 0x65443200};
	static const uint8_t own[4] = {1, 0, 2, 3};		// the third channel's four notes, by operator: registers $A9, $A8, $AA, $A2
	int s = c->lc >> 2, w = (depth[c->pms < 5 ? c->pms : 5] >> ((s & 8 ? ~s : s) & 7) * 4 & 15) << (c->pms > 5 ? c->pms - 3 : 2);
	for (int i = 0; i < 4; i++) {
		fm_op *o = c->o + i;
		int q = f->mode && c == f->c + 2 ? own[i] : 3, fn = c->fn[q], kc = c->kc[q], b = fn >> 11, v = 0, d = fm_detune[(o->dt & 3) * 32 + kc];
		for (int k = 0; w >> k; k++)
			if (fn >> (10 - k) & 1)
				v += w >> k;
		v = ((fn * 2 + (s & 16 ? -v : v)) & 0xFFF) << b >> 2;
		o->inc = ((v + (o->dt & 4 ? -d : d)) & 0x1FFFF) * (uint32_t)o->mul >> 1 << 12;
		if (o->ksr != kc >> o->ks)
			o->ksr = kc >> o->ks, rate(o, o->state);
	}
	c->dirty = 0;
}

static FAST void lines(fm_t *f, fm_ch *c, const int16_t *s, int n)		// a channel's levels into the lines: 256 a sample, a sample that lies in two lines split
{
	int left = c->left, sum = 0, part = c->part, x, line = c->at_line, whole = f->line - FM_S, pan = c->pan;
	int32_t *o = f->out + line;
	int8_t *w = mu.wave[c - f->c];
	const int16_t *e = s + n;
	do {
		x = *s++;
		if ((uint32_t)(x + 8192) >> 14)		// (14 bits, the chip's own)
			x = x < 0 ? -8192 : 8191;
		if (left > FM_S)
			sum += x, left -= FM_S;
		else {
			w[line >> 1] = x >> 6, line++;
			part += sum * 256, sum = x * (left >> 7), *o++ += (part + sum) * pan;
			part = x * 256 - sum, sum = 0, left += whole;
		}
	} while (s != e);
	c->left = left, c->part = part + sum * 256, c->at_line = line;
}
static FAST void run(fm_t *f, fm_ch *c, int to)		// channel c up to the field's sample `to`
{
	fm_op *o = c->o;					// in the registers' order: 1 3 2 4
	if (mu.skip)						// (unheard: the envelopes stand still, the notes go on)
		c->at = to;
	// B's levels and in 1 and 5 A's go through the chip's one-sample delay: they begin a place earlier, with the run's before; m: where they are
	int16_t *A = f->buf + 1, *C = A + FM_RUN + 1, *B = C + FM_RUN + 1, *m, *out;
	for (int n, i; (n = to - c->at) > 0; c->at += n) {
		if (n > FM_RUN)
			n = FM_RUN;
		if (f->lfo && (c->pms || (c->ams < 8 && (o[0].am | o[1].am | o[2].am | o[3].am))) && n > f->lfo - c->lt)
			n = f->lfo > c->lt ? f->lfo - c->lt : 1;		// (it was just made faster)
		if (c->dirty)
			incs(f, c);
		f->n = n, f->t = 3 - c->egt, f->cnt = c->cnt, f->am = ((c->lc < 64 ? ~c->lc : c->lc) & 63) << 1 >> c->ams, f->mute = c->mute;
		out = C;
		if (o[0].state | o[1].state | o[2].state | o[3].state) {		// (off: silent for long, so no level is left anywhere)
			A[-1] = B[-1] = c->mem, m = B;
			if (c->fb)
				op_first(f, c, A);
			else
				op_own(f, o, A), c->f0 = n > 1 ? A[n - 2] : c->f1, c->f1 = A[n - 1];
			switch (c->alg) {
			case 0: op_mod(f, o + 2, A, B), op_mod(f, o + 1, B - 1, C), op_mod(f, o + 3, C, out = A); break;
			case 1: op_own_add(f, o + 2, A), op_mod(f, o + 1, A - 1, C), op_mod(f, o + 3, C, out = B), m = A; break;
			case 2: op_own(f, o + 2, B), op_mod_add(f, o + 1, B - 1, A), op_mod(f, o + 3, A, C); break;
			case 3: op_mod(f, o + 2, A, B), op_own_add(f, o + 1, B - 1), op_mod(f, o + 3, B - 1, out = A); break;		// (B's last stays)
			case 4: op_own(f, o + 1, B), op_mod(f, o + 2, A, C), op_mod_add(f, o + 3, B, C), B[n - 1] = c->mem; break;
			case 5: op_mod(f, o + 2, A, C), op_mod_add(f, o + 1, A - 1, C), op_mod_add(f, o + 3, A, C), m = A; break;
			case 6: op_mod(f, o + 2, A, C), op_own_add(f, o + 1, C), op_own_add(f, o + 3, C), B[n - 1] = c->mem; break;
			case 7: op_own_add(f, o + 2, A), op_own_add(f, o + 1, A), op_own_add(f, o + 3, out = A), B[n - 1] = c->mem;
			}
			c->mem = m[n - 1];
		} else
			memset(C, 0, n * 2);
		lines(f, c, out, n);
		i = c->egt + n, c->cnt += i * 171 >> 9, c->egt = i - (i * 171 >> 9) * 3;		// (/ 3, to 511)
		if (c->cnt > 4095)
			c->cnt -= 4095;
		if (f->lfo)
			for (c->lt += n; c->lt >= f->lfo; ) {
				c->lt -= f->lfo, c->lc = (c->lc + 1) & 127;
				if (!(c->lc & 3) && c->pms)
					c->dirty = 1;
			}
	}
}

static void key(fm_op *o, int on)
{
	if (on && !o->key) {
		o->phase = 0;
		if (o->r[ATT] + o->ksr >= 94)
			o->vol = 0;
		rate(o, o->vol ? ATT : o->sl ? DEC : SUS);
	} else if (!on && o->key && o->state > REL)
		rate(o, REL);
	o->key = on;
}
void fm_w(fm_t *f, uint32_t t, int port, int r, int v)		// a register's write at t: from the first sample on that begins then
{
	static const uint8_t sh[4] = {8, 3, 1, 0}, step[8] = {108, 77, 71, 67, 62, 44, 8, 5};		// the LFO's depths for the levels; samples a step, 128 steps a turn
	int to = (t - f->first + FM_S - 1) >> 15, i = r == 0x28 ? v & 3 : r & 3, q = 3;
	fm_ch *c = f->c + i + (r == 0x28 ? v & 4 ? 3 : 0 : port * 3);
	if (port && (r < 0x30 || r >> 3 == 0xA8 >> 3))
		return;
	if (r < 0x30 && r != 0x28) {
		if (r == 0x22) {
			for (c = f->c; c < f->c + 6; c++) {
				run(f, c, to);
				if (!(v & 8))
					c->lc = c->lt = 0, c->dirty = 1;
			}
			f->lfo = v & 8 ? step[v & 7] : 0;
		} else if (r == 0x27)
			c = f->c + 2, run(f, c, to), f->mode = v >> 6, c->dirty = 1;
		else if (r == 0x2B)
			c = f->c + 5, run(f, c, to), f->dac = v >> 7, c->mute = f->dac || !c->pan ? 1023 : 0;
		return;
	}
	if (i == 3)
		return;
	if (r >> 3 == 0xA8 >> 3)				// the third channel's own notes
		c = f->c + 2, q = i;
	run(f, c, to);
	fm_op *o = c->o + (r >> 2 & 3);
	int s = v & 31 ? 32 + (v & 31) * 2 : 0;
	switch (r >> 4) {
	case 2:
		if (c->dirty)
			incs(f, c);
		o = c->o, key(o, v >> 4 & 1), key(o + 2, v >> 5 & 1), key(o + 1, v >> 6 & 1), key(o + 3, v >> 7 & 1);
		return;
	case 3: o->mul = v & 15 ? (v & 15) * 2 : 1, o->dt = v >> 4 & 7; break;
	case 4: o->tl = (v & 127) << 3; return;
	case 5: o->ks = 3 - (v >> 6), o->r[ATT] = s; break;
	case 6: o->am = v >> 7, o->r[DEC] = s; break;
	case 7: o->r[SUS] = s; break;
	case 8:
		o->sl = (v >> 4 == 15 ? 31 : v >> 4) << 5, o->r[REL] = 34 + (v & 15) * 4;
		if (o->state == DEC && o->vol >= o->sl)
			o->state = SUS;
		break;
	case 10:
		if (r & 4) {						// the high half waits for the low one
			f->high[r >> 3 & 1] = v & 63;
			return;
		}
		s = f->high[r >> 3 & 1] << 8 | v, c->fn[q] = s, i = s >> 7 & 15;
		c->kc[q] = s >> 11 << 2 | (i > 8 ? 3 : i > 6 ? i - 6 : 0);
		break;
	case 11:
		if (r & 4)
			c->ams = sh[v >> 4 & 3], c->pms = v & 7, c->pan = (v >> 7) + (v >> 6 & 1), c->mute = !c->pan || (c == f->c + 5 && f->dac) ? 1023 : 0;
		else {
			c->alg = v & 7, c->fb = v >> 3 & 7 ? 10 - (v >> 3 & 7) : 0;
			return;
		}
		break;
	default: return;
	}
	c->dirty = 1, rate(o, o->state);
}

void fm_end(fm_t *f, uint32_t e)			// the field ends at e: up to the sample that lies over it
{
	int k = (e - f->first + FM_S - 1) >> 15;
	for (int i = 0; i < 6; i++) {
		fm_ch *c = f->c + i;
		run(f, c, k), c->at = c->at_line = 0;
		mu.note[i] = c->o[3].state > REL && !c->mute ? mu_note((c->o[3].inc >> 14) * f->hz >> 8) : 0;		// the last operator's
	}
	f->first += k * FM_S - e;
}
void fm_song(fm_t *f, uint32_t clk)
{
	memset(f, 0, sizeof *f);
	f->line = (uint64_t)clk * (FM_S / 16) / (9 * mu.rate), f->hz = clk / (144 * 64);
	for (fm_ch *c = f->c; c < f->c + 6; c++) {
		c->left = f->line, c->ams = 8, c->pan = 2;
		for (fm_op *o = c->o; o < c->o + 4; o++)
			o->vol = 1023, o->ks = 3, o->mul = 1, o->r[REL] = 34, rate(o, OFF);
	}
}
