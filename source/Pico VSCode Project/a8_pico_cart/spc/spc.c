/**
 * Super Nintendo tunes (music.h's core spc): the console's sound part whole, as an .SPC file has it: 64K, the processor that runs the tune's own player
 * and the DSP with its eight voices. All that runs in a field is here and in the overlay .ov_spc. After snes_spc 0.9.0's SNES_SPC.cpp and
 * fast_dsp/SPC_DSP.cpp (ec8ee2b): its rules, its times; the order of work is ours (UPSTREAM.md).
 *
 * Copyright (C) 2004-2007 Shay Green. This module is free software; you can redistribute it and/or modify it under the terms of the GNU Lesser General
 * Public License as published by the Free Software Foundation; either version 2.1 of the License, or (at your option) any later version. This module is
 * distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
 * PARTICULAR PURPOSE. See the GNU Lesser General Public License for more details: LICENSE.
 *
 * The processor runs; where it reads or writes the DSP, and at a field's end, the DSP makes the samples up to there, a voice at a time,
 * 64 at a time, so its values stay in registers, then the echo. Between two looks at an envelope (envelope says when the next is due) a voice's loudness stands still.
 * Left and right are summed at the very end. What is turned round in one of them (a pair of volumes with two signs, "surround") would be gone from the sum:
 * it is turned back, as snes_spc's disable_surround does.
 * It uses core 0's hardware divider unsaved: nothing that interrupts core 0 may.
 */
#include <string.h>
#include "spc.h"
#include "spc_tab.h"

#define FAST	__attribute__((noinline))	// (a function of its own: its registers for itself, once in the RAM)
#define RAM		spc.ram
#define CLAMP(x)	do { if ((x) != (int16_t)(x)) (x) = (x) >> 31 ^ 0x7FFF; } while (0)

cpu_t cpu; dsp_t dsp; spc_t spc;

#ifdef __arm__
#define DIV(a, b)	SIO[0] = (a), SIO[1] = (b); __asm volatile("b 1f\n1: b 1f\n1: b 1f\n1: b 1f\n1:")	// (its 8 cycles)
#define SIO			((volatile uint32_t *)0xD0000060)
static inline uint32_t udiv(uint32_t a, uint32_t b) { DIV(a, b); return SIO[4]; }
static inline uint32_t umod(uint32_t a, uint32_t b) { DIV(a, b); return SIO[5]; }
#else
static inline uint32_t udiv(uint32_t a, uint32_t b) { return a / b; }
static inline uint32_t umod(uint32_t a, uint32_t b) { return a % b; }
#endif

// A sample's address in the directory: o 0 its start, 2 its loop's
static int entry(const uint8_t *r, int o)
{
	int a = (uint16_t)((dsp.reg[DIR] << 8) + r[4] * 4 + o);
	return RAM[a] | RAM[a + 1] << 8;
}
// Four more samples of the voice with the registers r; 1: a block without a loop comes next, the sample's end
static FAST int brr(V *v, uint8_t *r)
{
	static const uint8_t down[16] = {13, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 16, 16, 16}, up[16] = {0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 11, 11, 11};
	int a = v->brr, o = v->off, h = RAM[a], n = RAM[(uint16_t)(a + o)] << 8 | RAM[(uint16_t)(a + o + 1)], end = 0;
	if ((o += 2) > 8) {
		o = 1, v->brr = a + 9;
		if (h & 1)
			v->brr = entry(r, 2), dsp.reg[ENDX] |= 1 << ((r - dsp.reg) >> 4);
		end = (RAM[v->brr] & 3) == 1;
	}
	v->off = o;
	int32_t *p = v->at, *e = p + 4;
	int p1 = p[11], p2 = p[10], dn = down[h >> 4], sh = up[h >> 4], f = h & 12;
	for (; p < e; p++, n <<= 4) {
		int s = (int16_t)n >> dn << sh;
		p2 >>= 1;
		if (f >= 8) {
			s += p1 - p2;
			if (f == 8)
				s += (p2 >> 4) + (p1 * -3 >> 6);
			else
				s += (p1 * -13 >> 7) + (p2 * 3 >> 4);
		} else if (f)
			s += (p1 >> 1) + (-p1 >> 5);
		CLAMP(s);
		s = (int16_t)(s * 2);
		p[0] = p[12] = s, p2 = p1, p1 = s;
	}
	v->at = p == v->buf + 12 ? v->buf : p;
	return end;
}

// Samples from t of this run on until the counter of a rate fires. One counter runs through 30,720 samples, which all the periods divide; three groups
// of rates look at it from three places
static const uint16_t every[32] = {0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80, 64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1};
#define NEVER	0x7FFF
static int due(int rate, int t)
{
	static const uint16_t place[32] = {0, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040};
	return rate ? (int)umod(61440 + place[rate] - dsp.now - t, every[rate]) : NEVER;
}
// The envelope of the voice with the registers r at sample t of this run, that sample already played. Its next look at it, NEVER: none before a register
// changes; -1: the voice is over
static FAST int envelope(V *v, const uint8_t *r, int t)
{
	int e = v->env, mode = v->mode, adsr = r[5], data = r[6], rate;
	if (dsp.reg[FLG] & 0x80 || (RAM[v->brr] & 3) == 1)
		mode = RELEASE, e = 0;
	if (mode == RELEASE) {
		e -= 8, v->mode = mode, v->env = e < 0 ? 0 : e;
		return e <= 0 ? -1 : t + 1;
	}
	if (adsr & 0x80) {
		if (mode == ATTACK)
			rate = (adsr & 15) * 2 + 1, e += rate < 31 ? 0x20 : 0x400;
		else
			e--, e -= e >> 8, rate = mode == DECAY ? (adsr >> 3 & 14) + 16 : data & 31;
	} else {
		data = r[7], rate = data & 31;		// GAIN
		if (data < 0x80)
			e = data * 16, rate = 31;
		else if (data < 0xA0)
			e -= 0x20;
		else if (data < 0xC0)
			e--, e -= e >> 8;
		else
			e += data >= 0xE0 && v->was >= 0x600 ? 8 : 0x20;
	}
	if (mode == DECAY && e >> 8 == data >> 5)
		mode = SUSTAIN;
	v->was = e;
	if ((unsigned)e > 0x7FF) {
		e = e < 0 ? 0 : 0x7FF;
		if (mode == ATTACK)
			mode = DECAY;
	}
	int k = due(rate, t), same = mode == v->mode;		// (a mode changes whether the counter fires or not)
	v->mode = mode;
	if (!k) {
		if (same && e == v->env)
			return NEVER;
		v->env = e;
	}
	return k && same ? t + k : t + 1;
}

// Voice i for n samples (RUN at most), added to the mix and, where EON says, to what goes into the echo
static FAST void voice(int i, int n)
{
	enum { ECHO = 1, NOISE = 2, MOD = 4, LEAD = 8 };	// LEAD: the next voice's pitch follows this one's output
	V *v = dsp.v + i;
	uint8_t *r = dsp.reg + i * 16;
	int pm = dsp.reg[PMON] & 0xFE, fl = (dsp.reg[EON] >> i & 1) | (dsp.reg[NON] >> i & 1) << 1 | (pm >> i & 1) << 2 | (pm >> i & 2) << 2;
	int k = 0, next = 0, s = 0, pitch = (r[2] | r[3] << 8) & 0x3FFF, left = (int8_t)r[0], right = (int8_t)r[1];
	if (v->kon) {					// five silent samples: the start's address, 12 samples decoded; the envelope begins with the last
		do {
			if (--v->kon == 4)
				v->brr = entry(r, 0), v->off = 1, v->at = v->buf, v->env = v->was = v->pos = 0, brr(v, r), brr(v, r), brr(v, r);
			dsp.pm[k] = 0;
		} while (++k < n && v->kon);
		r[8] = r[9] = 0;
		if (v->kon)
			return;
		next = k - 1;
	}
	if ((left ^ right) < 0)
		left = left < 0 ? -left : left, right = right < 0 ? -right : right;
	int pos = v->pos, old;
	int32_t *out = dsp.mix + k * 4;
	if (!(v->env | v->mode))
		next = -1;
	while (next >= 0) {
		int m = next < n ? next + 1 : n, env = v->env;
		for (; k < m; k++, out += 4) {
			unsigned f = pos >> 3 & 0x1FE;
			const uint16_t *a = gauss + f, *b = gauss + 510 - f;
			const int32_t *in = v->at + (pos >> 12);
			s = (int16_t)((a[0] * in[0] >> 11) + (a[1] * in[1] >> 11) + (b[1] * in[2] >> 11)) + (b[0] * in[3] >> 11);		// (three wrap)
			CLAMP(s);
			s = s >> 1 << 1;
			old = pos, pos = (pos & 0x3FFF) + pitch;
			if (fl & (NOISE | MOD)) {
				if (fl & NOISE)
					s = dsp.noise[k];
				if (fl & MOD) {
					pos += (dsp.pm[k] >> 5) * pitch >> 10;
					if (pos > 0x7FFF)
						pos = 0x7FFF;
				}
			}
			s = s * env >> 12 << 1;
#define ADD(i, v)	x = out[i] + (s * v >> 7); CLAMP(x); out[i] = x;		// (held at 16 bits after each voice: a loud mix hangs on the order)
			int x;
			ADD(0, left)
			ADD(1, right)
			if (fl & (ECHO | LEAD)) {
				if (fl & ECHO) {
					ADD(2, left)
					ADD(3, right)
				}
				if (fl & LEAD)
					dsp.pm[k] = s;
			}
			if (old >= 0x4000 && brr(v, r))		// (one sample more, then envelope sees the end)
				next = k + 1, m = next < n ? k + 2 : n;
		}
		r[8] = env >> 4, r[9] = s >> 8;			// ENVX, OUTX
		if (next >= n)
			break;
		next = envelope(v, r, next);
	}
	if (next < 0) {					// over. Its sample runs on unheard: a tune's player may wait for its end (ENDX)
		r[8] = r[9] = 0;
		for (; k < n; k++) {
			dsp.pm[k] = 0, old = pos, pos = (pos & 0x3FFF) + pitch;
			if (old >= 0x4000)
				brr(v, r);
		}
	}
	v->pos = pos;
}

// The echo and the master volume: the mix of n samples to what comes out
static FAST void echo(int32_t *pcm, int n)
{
	const uint8_t *reg = dsp.reg;
	int32_t *in = dsp.mix;
	int ml = (int8_t)reg[MVOLL], mr = (int8_t)reg[MVOLR], el = (int8_t)reg[EVOLL], er = (int8_t)reg[EVOLR];
	if ((ml ^ mr) < 0)
		ml = ml < 0 ? -ml : ml, mr = mr < 0 ? -mr : mr;
	if ((el ^ er) < 0)
		el = el < 0 ? -el : el, er = er < 0 ? -er : er;
	for (; n--; in += 4) {
		int16_t *p = (int16_t *)(void *)(RAM + (uint16_t)((reg[ESA] << 8) + dsp.eo));
		if (!dsp.eo)
			dsp.elen = (reg[EDL] & 15) << 11;
		dsp.eo += 4;
		if (dsp.eo >= dsp.elen)
			dsp.eo = 0;
		int32_t *h = dsp.hist + (dsp.h = (dsp.h + 2) & 14);
		h[0] = h[16] = p[0] >> 1, h[1] = h[17] = p[1] >> 1;
		int l = 0, r = 0, c, x, y;
#define F(i)	c = (int8_t)reg[FIR + i * 16], l += h[i * 2 + 2] * c >> 6, r += h[i * 2 + 3] * c >> 6;
		F(0) F(1) F(2) F(3) F(4) F(5) F(6)
		l = (int16_t)l, r = (int16_t)r;			// (these seven wrap, only the last one's sum is held)
		F(7)
		CLAMP(l);
		CLAMP(r);
		l = l >> 1 << 1, r = r >> 1 << 1;
		if (!(reg[FLG] & 0x20)) {
			c = (int8_t)reg[EFB], x = in[2] + (l * c >> 7), y = in[3] + (r * c >> 7);
			CLAMP(x);
			CLAMP(y);
			p[0] = x & ~1, p[1] = y & ~1;
		}
		x = (in[0] * ml + l * el) >> 7, y = (in[1] * mr + r * er) >> 7;
		CLAMP(x);
		CLAMP(y);
		*pcm++ = reg[FLG] & 0x40 ? 0 : (x + y) >> 1;
	}
}

// The DSP's next n samples
static FAST void run(int n)
{
	uint8_t *reg = dsp.reg;
	if (mu.skip) {						// (unheard: which voices are on, and the time)
		for (int i = 0; i < 8; i++)
			if (reg[KOFF] >> i & 1)
				dsp.v[i].mode = RELEASE;
			else if (dsp.konw >> i & 1)
				dsp.v[i].kon = 5, dsp.v[i].mode = ATTACK;
		dsp.kon = dsp.konw = 0, dsp.have += n, dsp.now = (dsp.now + n) % 30720;
		return;
	}
	while (n) {
		int k = 1, i, j, kon = 0, d;
		uint32_t q;
		if (dsp.odd ^= 1) {				// KON and KOFF are looked at every other sample, KON holds for that one. If none is on its way: many at once
			dsp.konw &= ~dsp.kon, kon = dsp.kon = dsp.konw;
			for (i = 0; i < 8; i++)
				if (reg[KOFF] >> i & 1)
					dsp.v[i].mode = RELEASE;
			if (!kon)
				k = n < RUN ? n : RUN, dsp.odd = k & 1;
		}
		memset(dsp.mix, 0, k * 16);
		for (d = due(reg[FLG] & 31, 0), i = 0; i < k; i++) {
			if (!d--)
				dsp.lfsr = ((dsp.lfsr << 13 ^ dsp.lfsr << 14) & 0x4000) | dsp.lfsr >> 1, d = every[reg[FLG] & 31] - 1;
			dsp.noise[i] = dsp.lfsr * 2;
		}
		for (i = 0; i < 8; i++) {
			voice(i, k);
			// what it added, at the pictures' points: a loud voice (a quarter of all there is) fills the 8 bits
			for (q = dsp.wave, j = 0; q >> 16 < (unsigned)k && dsp.wi + j < MU_POINTS; q += spc.step * 2, j++) {
				const int32_t *m = dsp.mix + (q >> 16) * 4;
				d = i ? dsp.was[j] : 0, dsp.was[j] = m[0] + m[1], d = (dsp.was[j] - d) >> 7;
				mu.wave[i][dsp.wi + j] = d == (int8_t)d ? d : d >> 31 ^ 127;
			}
			if (kon >> i & 1)
				dsp.v[i].kon = 5, dsp.v[i].mode = ATTACK, reg[ENDX] &= ~(1 << i);
		}
		dsp.wave = q - (k << 16), dsp.wi += j;
		echo(dsp.pcm + dsp.have, k);
		dsp.have += k, dsp.now += k, n -= k;
		if (dsp.now >= 30720)
			dsp.now -= 30720;
	}
}

//////////////////////////////////////////////////////////////// the processor's side
static void upto(int time)		// the DSP up to a time
{
	if ((time -= cpu.dsp) >= 0)
		time = (time >> 5) + 1, cpu.dsp += time << 5, run(time);
}
static T *tick(T *t, int time)	// a timer up to a time
{
	if (time >= t->next) {
		int n = ((time - t->next) >> t->shift) + 1;
		t->next += n << t->shift;
		if (t->on) {
			int over = n - ((uint8_t)(t->per - t->div - 1) + 1), d = t->div + n;
			if (over >= 0)
				n = udiv(over, t->per), t->cnt = (t->cnt + 1 + n) & 15, d = over - n * t->per;
			t->div = d;
		}
	}
	return t;
}
static FAST int rd(int a, int time)
{
	a = (uint16_t)a;
	int r = a - 0xF0;
	if ((unsigned)r > 15)
		return RAM[a];
	if (r > 12) {
		T *t = tick(cpu.t + r - 13, time);
		r = t->cnt, t->cnt = 0;
		return r;
	}
	if (r != 3)
		return r == 2 ? cpu.reg[2] : cpu.in[r];
	r = cpu.reg[2] & 0x7F, upto(time - reg_time[r]);
	return dsp.reg[r];
}
static FAST void wr(int a, int d, int time)
{
	a = (uint16_t)a, RAM[a] = d;
	int r = a - 0xF0;
	if ((unsigned)r > 15)
		return;
	cpu.reg[r] = d;
	switch (r) {
	case 1:							// CONTROL
		if (d & 0x10)
			cpu.in[4] = cpu.in[5] = 0;
		if (d & 0x20)
			cpu.in[6] = cpu.in[7] = 0;
		for (r = 0; r < 3; r++) {
			T *t = tick(cpu.t + r, time);
			int on = d >> r & 1;
			if (on && !t->on)
				t->div = t->cnt = 0;
			t->on = on;
		}
		break;
	case 3:							// the DSP's data
		if ((r = cpu.reg[2]) > 127)
			break;
		upto(time - reg_time[r]);
		dsp.reg[r] = r == ENDX ? 0 : d;
		if (r == KON)
			dsp.konw = d;
		break;
	case 8: case 9:
		cpu.in[r] = d;
		break;
	case 10: case 11: case 12:
		tick(cpu.t + r - 10, time)->per = (uint8_t)(d - 1) + 1;
		break;
	case 13: case 14: case 15:
		if (d < 0x1000)
			tick(cpu.t + r - 13, time - 1)->cnt = 0;
	}
}
#include "spc700.h"

void spc_play(int32_t *out, int n)
{
	uint32_t pos = spc.pos, all = (pos + n * spc.step) >> 16, i;		// (pos under a sample)
	int c = all * 32, g = 256;
	dsp.wave = pos, dsp.wi = 0;
	cpu.time -= c, cpu.dsp -= c;
	for (i = 0; i < 3; i++)
		cpu.t[i].next -= c;
	spc700();
	for (i = 0; i < 3; i++)
		tick(cpu.t + i, cpu.time);
	upto(cpu.time - 29);				// (the latest any register is looked at)
	spc.out += n;
	if (spc.end && spc.out > spc.end) {	// the file's fade, a straight line down
		g -= udiv(spc.out - spc.end, spc.fall);
		if (g <= 0)
			g = 0, mu.end = 1;
	}
	for (; n--; pos += spc.step) {
		const int32_t *p = dsp.pcm + (pos >> 16);
		const int16_t *f = fir[pos >> 11 & 31];
#define G(i)	p[i] * f[i]
		*out++ = ((G(0) + G(1) + G(2) + G(3) + G(4) + G(5) + G(6) + G(7) + G(8) + G(9) + G(10) + G(11) + G(12) + G(13) + G(14) + G(15)) >> 15) * g >> 8;
	}
	spc.pos = pos & 0xFFFF, dsp.have -= all;
	memcpy(dsp.pcm, dsp.pcm + all, dsp.have * 4);		// (22 at most: they never overlap)
}
