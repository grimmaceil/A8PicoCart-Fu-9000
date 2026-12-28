// The NES's voices against the chip's (NESdev wiki: APU Pulse, APU Triangle, APU Noise), through the real core (linked as
// test_apu.cpp, the registers written at a frame's end): nes_sound's sample of a scan line (114 CPU cycles, as the Atari's
// line: the rate the cart plays them at) must be its voice's MEAN over that line, not a point of it, and the note's pitch
// NESdev's: a pulse CPU / (16 (t + 1)), the triangle CPU / (32 (t + 1)), the noise a shift every period of its table.
//  - the mean: both pulses in the four duties, A1 to C7 (55-2,093 Hz); the triangle, A0 to C6. Four frames from the
//    voice's start (its phase counter zeroed here, the one thing taken from inside the core) against the chip's voice
//    stepped 64 times a line, within one of those steps and a step of the voice's byte (255 at volume 15: nes_port.cpp's
//    weights), and against it stepped every CPU cycle (the chip's own clock: its exact mean), within a step of the byte.
//    Against the second alone, three frames: the noise's 16 periods in both modes (up to 28 shifts a line) and the
//    highest periods the core plays, the pulses' 8 to 40 (12.4 kHz down), the triangle's 2 to 30 (two waves a line)
//  - the pitch: four seconds of both pulses (50 %) and the triangle on each of those notes, the peak of the sound's
//    spectrum within 1 cent of NESdev's
// Usage: test_mean (exit 0: PASS)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "nes_video.h"
#include "InfoNES.h"
#include "InfoNES_pAPU.h"

extern DWORD ApuC1Index, ApuC2Index, ApuC3Index, ApuC4Index, ApuC4Sr;	// the voices' phase counters, the noise's register

enum { P1, P2, TRI, NOISE };
static const char *const name[4] = {"pulse 1", "pulse 2", "the triangle", "the noise"};
static const int full[4] = {15 * 153, 15 * 153, 15 * 170, 15 * 99};	// a voice at 15 in nes_sound's value: 17, 17, 17 and 16.5 a volume step x nes_port.cpp's 9, 9, 10, 6 (NESdev's APU Mixer, linear, x 20,000: 150, 150, 170, 99)
struct note { int v, d, t, frames; };	// the voice, its duty (the noise's mode), its period (the noise's: 0-15), the frames taken: 4 the mean, 3 the exact one alone, more the pitch
static std::vector<note> notes;
static std::vector<int> s;				// the samples since the voice's start
static unsigned at;						// the note playing
static int fails, left = -1;			// frames left of it (-1: not started)
static struct { int n, bad; double worst, lo = 9, hi = -9; } res[4];	// a voice's samples compared, those off, the worst (in steps of its byte); its pitches, cents

void *nes_alloc(unsigned n) { return calloc(1, n); }
void nes_line(int, const uint16_t *) {}
void nes_line2(int, const uint16_t *) {}
void nes_sound(int raw) { s.push_back(raw); }
static void reg(int a, int v) { if (a == 0x15) { InfoNES_pAPUWriteControl(0x4015, v); } else pAPUSoundRegs[a](0x4000 + a, v); }

// the chip's voice at CPU cycle c of its note, 0-15: a pulse's sequencer steps every 2 (t + 1) cycles through its duty's
// waveform, the triangle's every t + 1 through 15..0, 0..15; the noise's 15-bit register, 1 at the start, shifts right every
// period, bit 0 ^ bit 1 (mode 1: bit 6) in at bit 14, and the output is the volume unless bit 0 is set
struct chip { note n; unsigned sr = 1; long clocks = 0; };
static int level(chip &c, double cyc)
{
	static const char duty[4][9] = {"01000000", "01100000", "01111000", "10011111"};
	static const int period[16] = {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
	if (c.n.v < TRI)
		return (duty[c.n.d][(long)(cyc / (2 * (c.n.t + 1))) & 7] - '0') * 15;
	if (c.n.v == TRI) {
		int i = (long)(cyc / (c.n.t + 1)) & 31;
		return i < 16 ? 15 - i : i - 16;
	}
	for (long k = (long)(cyc / period[c.n.t]); c.clocks < k; c.clocks++)
		c.sr = c.sr >> 1 | ((c.sr ^ c.sr >> (c.n.d ? 6 : 1)) & 1) << 14;
	return c.sr & 1 ? 0 : 15;
}

// the samples against the chip's voice stepped st times a line (each step's middle), within tol of the voice's 255
static void mean(const note &n, int st, double tol)
{
	chip c{n};
	for (unsigned k = 0; k < s.size(); k++) {
		int sum = 0;
		for (int j = 0; j < st; j++)
			sum += level(c, (k + (j + .5) / st) * 114);
		double e = fabs(s[k] - sum * full[n.v] / (15. * st)) * 255 / full[n.v];
		res[n.v].n++, res[n.v].bad += e > tol;
		if (st == 114 && e > res[n.v].worst)
			res[n.v].worst = e;
	}
}

// the strength of the tone of f waves a line in w, the first samples under a Hann window, their mean taken off
static std::vector<double> w;
static void window(int n)
{
	double m = 0;
	for (int i = 0; i < n; i++)
		m += s[i];
	w.resize(n);
	for (int i = 0; i < n; i++)
		w[i] = (s[i] - m / n) * (.5 - .5 * cos(2 * M_PI * (i + .5) / n));
}
static double tone(double f)
{
	double re = 0, im = 0, cr = 1, ci = 0, sr = cos(2 * M_PI * f), si = sin(2 * M_PI * f);
	for (double x : w) {
		double t = cr * sr - ci * si;
		re += x * cr, im += x * ci, ci = cr * si + ci * sr, cr = t;
	}
	return re * re + im * im;
}

// the note's pitch against f0 (waves a line), in cents: the spectrum's peak within 150 cents of it, looked for on a
// grid of a quarter of the window's resolution, in a 64th of the samples first, then a 16th, a quarter, all; then closed in on
static double cents(double f0)
{
	double lo = f0 * pow(2, -.125), hi = f0 * pow(2, .125), f = f0, step;
	for (int n = s.size() / 64; n <= (int)s.size(); n *= 4, lo = f - step, hi = f + step) {
		double top = -1;
		window(n), step = .25 / n;
		for (double x = lo; x <= hi; x += step) {
			double p = tone(x);
			if (p > top)
				top = p, f = x;
		}
	}
	while (hi - lo > f0 * 1e-7) {
		double a = lo + (hi - lo) / 3, b = hi - (hi - lo) / 3;
		if (tone(a) < tone(b)) lo = a; else hi = b;
	}
	return 1200 * log2((lo + hi) / 2 / f0);
}

int nes_frame(uint8_t pad[2], int)
{
	pad[0] = pad[1] = 0;
	if (left > 0 && --left)
		return 0;
	if (!left) {											// the note is over
		const note &n = notes[at++];
		if (n.frames <= 4)
			n.frames < 4 ? (void)0 : mean(n, 64, 255 / 64. + 1), mean(n, 114, 1);
		else {
			double c = cents(114. / ((n.v == TRI ? 32 : 16) * (n.t + 1)));
			if (c < res[n.v].lo) res[n.v].lo = c;
			if (c > res[n.v].hi) res[n.v].hi = c;
		}
		left = -1;
	}
	if (at == notes.size())
		return 1;
	const note &n = notes[at];
	if (left == -1) {										// the next: written now, started from the next frame (the triangle's
		int r = n.v * 4;									// linear counter loads at the frame's tick)
		reg(0x15, 0), reg(0x15, 1 << n.v);					// the voice alone, its counter 0
		reg(r, n.v == TRI ? 0xFF : n.v == NOISE ? 0x3F : n.d << 6 | 0x3F), reg(r + 1, 0x08);	// held, at volume 15; no sweep
		reg(r + 2, n.v == NOISE ? n.d << 7 | n.t : n.t & 255), reg(r + 3, n.v == NOISE ? 0x08 : n.t >> 8 | 0x08);
		return left = -2, 0;
	}
	ApuC1Index = ApuC2Index = ApuC3Index = ApuC4Index = 0, ApuC4Sr = 1;
	left = n.frames;
	s.clear();
	return 0;
}

int main()
{
	static uint8_t img[16 + 16384 + 8192] = "NES\x1A\x01\x01";
	static uint16_t list[NES_SECTORS];
	memcpy(img + 16, "\x78\x4C\x01\xC0", 4);				// SEI, JMP to itself
	memcpy(img + 16 + 0x3FFA, "\x00\xC0\x00\xC0\x00\xC0", 6);
	for (unsigned k = 0; k < (sizeof img + 511) / 512; k++) list[k] = k;
	for (int k = 0; k < 64; k++) {							// A1 to C7, the pulses'; an octave lower, the triangle's (as many steps to a wave again)
		int t = (int)lround(1789773 / (16 * 55 * pow(2, k / 12.))) - 1;
		for (int v = P1; v <= TRI; v++) {
			for (int d = 0; d < (v == TRI ? 1 : 4); d++)
				notes.push_back({v, d, t, 4});
			notes.push_back({v, 2, t, 240});
		}
	}
	for (int k = 0; k < 32; k++)
		notes.push_back({NOISE, k >> 4, k & 15, 3});
	for (int t : {8, 9, 12, 25, 40, 2, 3, 5, 30})			// (the triangle plays from 2, a pulse from 8)
		for (int v = t < 8 ? TRI : P1; v <= TRI; v++)
			for (int d = 0; d < (v == TRI ? 1 : 4); d++)
				notes.push_back({v, d, t, 3});
	if (nes_check(img, sizeof img) || nes_start(img, list, (uintptr_t)img))
		return puts("test_mean: the made-up file refused"), 1;
	nes_main();
	for (int v = P1; v <= NOISE; v++) {
		if (res[v].bad)
			printf("FAIL test_mean: %s: %d of %d samples are not the line's mean (the worst %.1f of 255 off the chip's)\n", name[v], res[v].bad, res[v].n, res[v].worst), fails++;
		if (v < NOISE && (res[v].lo < -1 || res[v].hi > 1))
			printf("FAIL test_mean: %s: %+.1f to %+.1f cents off NESdev's pitch\n", name[v], res[v].lo, res[v].hi), fails++;
	}
	if (fails)
		return puts("test_mean: FAIL"), 1;
	printf("test_mean: PASS (a line's sample its voice's mean: both pulses in 4 duties and the triangle on 64 notes and at their highest periods, the noise's 32 settings, %d comparisons, at most %.2f of 255 off the chip's; the pitch within %.3f cents of NESdev's)\n",
		res[0].n + res[1].n + res[2].n + res[3].n, fmax(fmax(res[0].worst, res[1].worst), fmax(res[2].worst, res[3].worst)),
		fmax(fmax(-res[0].lo, res[0].hi), fmax(fmax(-res[1].lo, res[1].hi), fmax(-res[2].lo, res[2].hi))));
	return 0;
}
