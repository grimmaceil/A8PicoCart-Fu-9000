/**
 * The Game Boy's sound for POKEY: four channels of 0-15, added, to a level 0-60 a scan line in cv.snd[0], 262 a frame, 30 the rest.
 *
 * From minigb_apu, (c) 2017 Alex Baines, (c) 2019 Mahyar Koshkouei, based on MiniGBS, https://github.com/baines/MiniGBS,
 * in the version of pico-gameboy, (c) 2023 Ilya Maslennikov, https://github.com/xrip/pico-gameboy ef43fce
 * (ext/minigb_apu). MIT: LICENSE. Modified 2026 for A8PicoCart. pico-gameboy's and kept: a register takes effect at its
 * own time (audio_sync before each write), a level is a channel's mean over its scan line (no loud aliases), pitches
 * past hearing are their mean, a volume written while a channel plays. Ours: mono, times in the console's clocks, lengths,
 * envelopes and the sweep stepped by the 512 Hz sequencer, as the console has it, not a counter each every sample.
 */
#pragma GCC optimize ("no-tree-loop-distribute-patterns")		// no loop made a memset or memcpy: those are in flash
#include <stddef.h>
#include "cvideo.h"
#include "gb_apu.h"

static struct apu *apu;

#define REG(r)		apu->reg[(r) - 0x10]
#define NR52		REG(0x26)
#define DAC(i)		(i == 2 ? REG(0x1A) & 0x80 : REG(0x12 + i * 5) & 0xF8)

// n levels of a channel, a its volume * gain: a sample's clocks high, times a. duty: its 8 steps, a bit each
static void square(struct apu_chan *c, uint8_t *out, int n, uint32_t duty)
{
	uint32_t a = c->vol * c->gain, high = duty >> c->pos & 1;
	int32_t step = APU_T((2048 - c->freq) * 4, 0), left = c->left;

	if (step < APU_SAMPLE / 4) {		// over 7.7 kHz, half our rate: only its mean is left (Gauntlet II plays samples so)
		a = a * ((duty & 1) + (duty >> 1 & 1) + (duty >> 2 & 1) + (duty >> 3 & 1) + (duty >> 4 & 1) + (duty >> 5 & 1)
			+ (duty >> 6 & 1) + (duty >> 7 & 1)) / (1920 / APU_FULL);
		while (n--)
			*out++ += a;
		return;
	}
	for (; n; n--, out++) {
		int32_t t = APU_SAMPLE, up = 0;
		while (left <= t) {
			if (high)
				up += left;
			t -= left, left = step;
			c->pos = (c->pos + 1) & 7, high = duty >> c->pos & 1;
		}
		left -= t;
		if (high)
			up += t;
		*out += a * up * AMP >> 16;
	}
	c->left = left;
}

static uint32_t nibble(uint32_t pos)
{
	uint8_t b = REG(0x30 + (pos >> 1));
	return pos & 1 ? b & 15 : b >> 4;
}

static void wave(struct apu_chan *c, uint8_t *out, int n)
{
	static const uint8_t shift[4] = {4, 0, 1, 2};
	uint32_t sh = shift[c->vol], v = nibble(c->pos) >> sh, sum = 0;
	int32_t step = APU_T((2048 - c->freq) * 2, 0), left = c->left;

	if (step < APU_SAMPLE / 16) {		// 32 steps: over 7.8 kHz
		for (int i = 0; i < 32; i++)
			sum += nibble(i) >> sh;
		sum = sum * c->gain / (7680 / APU_FULL);
		while (n--)
			*out++ += sum;
		return;
	}
	for (; n; n--, out++) {
		int32_t t = APU_SAMPLE;
		sum = 0;
		while (left <= t) {
			sum += v * left;
			t -= left, left = step;
			c->pos = (c->pos + 1) & 31, v = nibble(c->pos) >> sh;
		}
		left -= t;
		sum += v * t;
		*out += sum * c->gain * AMP >> 16;
	}
	c->left = left;
}

static void noise(struct apu_chan *c, uint8_t *out, int n)
{
	uint32_t a = c->vol * c->gain, l = apu->lfsr, nr43 = c->freq;
	int32_t step = APU_T(nr43 & 7 ? (nr43 & 7) * 16 : 8, nr43 >> 4), left = c->left;

	for (; n; n--, out++) {
		int32_t t = APU_SAMPLE, up = 0;
		while (left <= t) {
			if (!(l & 1))
				up += left;
			t -= left, left = step;
			uint32_t b = (l ^ l >> 1) & 1;
			l = l >> 1 | b << 14;
			if (nr43 & 8)
				l = (l & ~0x40) | b << 6;
		}
		left -= t;
		if (!(l & 1))
			up += t;
		*out += a * up * AMP >> 16;
	}
	apu->lfsr = l, c->left = left;
}

// the sweep's next frequency: past 11 bits the channel stops
static uint32_t sweep_next(void)
{
	uint32_t f = apu->sweep_freq, d = f >> (REG(0x10) & 7);

	f = REG(0x10) & 8 ? f - d : f + d;
	if (f > 2047)
		apu->ch[0].on = 0;
	return f;
}

// the sequencer: lengths every second step, the sweep every fourth, the envelopes every eighth
static void sequence(void)
{
	uint32_t s = apu->seq++ & 7;

	if (!(s & 1))
		for (int i = 0; i < 4; i++) {
			struct apu_chan *c = &apu->ch[i];
			if (REG(0x14 + i * 5) & 0x40 && c->len && !--c->len)
				c->on = 0;
		}
	if ((s & 3) == 2 && apu->sweep_on && !--apu->sweep) {
		uint32_t rate = REG(0x10) >> 4 & 7;
		apu->sweep = rate ? rate : 8;
		if (rate) {
			uint32_t f = sweep_next();
			if (f <= 2047 && REG(0x10) & 7) {
				apu->sweep_freq = apu->ch[0].freq = f;
				sweep_next();
			}
		}
	}
	if (s == 7)
		for (int i = 0; i < 4; i++) {
			struct apu_chan *c = &apu->ch[i];
			uint32_t e = REG(0x12 + i * 5);
			if (i == 2 || !(e & 7) || --c->env)
				continue;
			c->env = e & 7;
			if (e & 8 ? c->vol < 15 : c->vol)
				c->vol += e & 8 ? 1 : -1;
		}
}

// levels up to clock t of the frame, with the registers as they are
static void audio_sync(uint32_t t)
{
	static const uint8_t duty[4] = {0x80, 0x81, 0xE1, 0x7E};
	int todo = APU_AT(t);

	todo = (todo > APU_LINES ? APU_LINES : todo) - apu->k;
	while (todo > 0) {
		int n = APU_N(apu->seq_left) + 1;		// up to the sequencer's step
		struct apu_chan *c = apu->ch;
		uint8_t *out = &APU_OUT[apu->k];
		if (n > todo)
			n = todo;
		for (int i = 0; i < 2; i++)
			if (c[i].on && c[i].vol && c[i].gain)
				square(&c[i], out + APU_APART * i, n, duty[REG(0x11 + i * 5) >> 6]);
		if (c[2].on && c[2].vol && c[2].gain)
			wave(&c[2], out + APU_APART * 2, n);
		if (c[3].on && c[3].vol && c[3].gain && c[3].freq < 0xE0)		// (shifts of 14 and 15: no clock)
			noise(&c[3], out + APU_APART * 3, n);
		apu->k += n, todo -= n;
		int32_t left = apu->seq_left - n * APU_SAMPLE;
		if (left <= 0) {
			sequence();
			left += APU_T(8192, 0);
		}
		apu->seq_left = left;
	}
}

static void trigger(int i)
{
	struct apu_chan *c = &apu->ch[i];
	uint32_t e = REG(0x12 + i * 5);

	c->on = DAC(i) != 0;
	if (!c->len)
		c->len = i == 2 ? 256 : 64;
	c->left = i == 2 ? APU_T((2048 - c->freq) * 2, 0) : i == 3 ? 0 : APU_T((2048 - c->freq) * 4, 0);
	if (i == 2)
		c->pos = 0;
	else
		c->vol = e >> 4, c->env = e & 7;
	if (i == 3)
		apu->lfsr = 0x7FFF;
	if (i == 0) {
		uint32_t s = REG(0x10), rate = s >> 4 & 7;
		apu->sweep_freq = c->freq;
		apu->sweep = rate ? rate : 8;
		apu->sweep_on = (s & 0x77) != 0;
		if (s & 7)
			sweep_next();
	}
}

uint8_t audio_read(uint32_t t, uint8_t r)
{
	// the bits that read as 1: written only, or none
	static const uint8_t ones[0x30] = {
		0x80, 0x3F, 0x00, 0xFF, 0xBF, 0xFF, 0x3F, 0x00, 0xFF, 0xBF, 0x7F, 0xFF, 0x9F, 0xFF, 0xBF, 0xFF,
		0xFF, 0x00, 0x00, 0xBF, 0x00, 0x00, 0x70, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	};
	uint8_t v = REG(r) | ones[r - 0x10];

	if (r == 0x26) {		// what plays: a length may have run out since
		audio_sync(t);
		for (int i = 0; i < 4; i++)
			v |= apu->ch[i].on << i;
	}
	return v;
}

void audio_write(uint32_t t, uint8_t r, uint8_t v)
{
	int i = (r - 0x10) * 205 >> 10;		// / 5: 0-3 a channel's five registers, over it NR50-52 and the wave's samples
	struct apu_chan *c = &apu->ch[i & 3];

	audio_sync(t);
	if (r == 0x26) {
		if (!(v & 0x80)) {		// off: every register but the wave's 0, all silent
			for (int j = 0x10; j < 0x26; j++)
				REG(j) = 0;
			for (int j = 0; j < 4; j++)
				apu->ch[j].on = apu->ch[j].gain = apu->ch[j].freq = 0;
		} else if (!NR52)
			apu->seq = 0;
		NR52 = v & 0x80;
		return;
	}
	if (r < 0x30 && !NR52)
		return;
	REG(r) = v;
	switch (r) {
	case 0x11: case 0x16: case 0x20:
		c->len = 64 - (v & 63);
		break;
	case 0x1B:
		c->len = 256 - v;
		break;
	case 0x12: case 0x17: case 0x21:
		// written while it plays (minigb_apu's "zombie mode": Prehistorik Man and others make sounds of it)
		if (c->on) {
			if (!c->env)
				c->vol += v & 8 ? 1 : 2;
			else
				c->vol = 16 - c->vol;
			c->vol &= 15, c->env = v & 7;
		}
		// fall through
	case 0x1A:
		if (!DAC(i))
			c->on = 0;
		break;
	case 0x1C:
		c->vol = v >> 5 & 3;
		break;
	case 0x13: case 0x18: case 0x1D:
		c->freq = (c->freq & 0x700) | v;
		break;
	case 0x22:
		c->freq = v;
		break;
	case 0x14: case 0x19: case 0x1E:
		c->freq = (c->freq & 0xFF) | (v & 7) << 8;
		// fall through
	case 0x23:
		if (v & 0x80)
			trigger(i);
		break;
	case 0x24: case 0x25: {
		uint32_t vol = REG(0x24), pan = REG(0x25);
		for (int j = 0; j < 4; j++)
			apu->ch[j].gain = (pan >> j & 1) * ((vol & 7) + 1) + (pan >> (j + 4) & 1) * ((vol >> 4 & 7) + 1);
		break;
	}
	}
}

#ifdef APU_GAME
_Static_assert(offsetof(cv_t, snd) % 4 == 0 && APU_LINES < VID_LINES - 2, "APU_OUT cleared by words");

void audio_begin(void)
{
	for (int i = 0; i < (APU_LINES + 3) / 4; i++)
		((uint32_t *)APU_OUT)[i] = 0;
	apu->k = 0;
}

void audio_frame(void)
{
	int32_t m = apu->mean;

	audio_sync(APU_LINES * APU_SAMPLE + APU_SAMPLE / 2);
	// Quarters to samples (cv.smp), less their running mean, as nes_level: a high-pass at 39 Hz where the console's capacitor has one near 30, so a quiet
	// note plays round the middle, not in the levels 0 and 1, which POKEY's table has both silent. Half as loud again (3/8 for a quarter): the
	// user's 31 games that sound are 4.3 levels rms, and 0.13 % of their lines are capped (Galaga & Galaxian, the loudest, 1.6 %)
	for (int i = 0; i < APU_LINES; i++) {
		int d = APU_OUT[i] - (m >> 6);
		m += d;
		cv.smp[i] = d * 48;		// (in place: sample i is over quarters before i)
	}
	apu->mean = m, cv.k = APU_LINES;
}
#endif

void audio_init(struct apu *mem)
{
	// as the boot ROM leaves them, from NR10 on
	static const uint8_t boot[0x17] = {0x80, 0xBF, 0xF3, 0xFF, 0x3F, 0xFF, 0x3F, 0x00, 0xFF, 0x3F, 0x7F, 0xFF, 0x9F, 0xFF, 0x3F,
		0xFF, 0xFF, 0x00, 0x00, 0x3F, 0x77, 0xF3, 0xF1};
	static const uint8_t wave_ram[16] = {0xAC, 0xDD, 0xDA, 0x48, 0x36, 0x02, 0xCF, 0x16, 0x2C, 0x04, 0xE5, 0x2C, 0xAC, 0xDD, 0xDA, 0x48};

	apu = mem;
	for (unsigned i = 0; i < sizeof *mem; i++)
		((uint8_t *)mem)[i] = 0;
	NR52 = 0x80, apu->seq_left = APU_T(8192, 0);
	for (int i = 0; i < 0x17; i++)
		audio_write(0, 0x10 + i, boot[i]);
	for (int i = 0; i < 16; i++)
		REG(0x30 + i) = wave_ram[i];
}
