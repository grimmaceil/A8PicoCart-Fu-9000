// The NES's sound against its documented behaviour (NESdev wiki: APU Pulse, APU Triangle, APU Length Counter), through
// the real core (linked as test_irq.cpp; a made-up file that only loops): the registers written at the end of a frame,
// nes_sound's samples (one a scan line: the voice's mean over it, test_mean.cpp) taken. The four duties, high for 1, 2, 4
// and 6 of 8 steps; the triangle's sixteen levels, evenly spaced and equally long; how long a note plays for each of the
// 32 length codes. The triangle halted: its sequencer stops and the output stays on the step it stopped at (APU: "It will
// continue to output its last value rather than 0"; CPU power up state: phase 0 after reset, output 15), so the pulse's
// cases stand on that step; a bass line ended by the linear counter and one by the length counter make no step a line
// that the chip's sequencer doesn't (one, at these periods), at a note's end or the next one's start (the phase kept), each
// note as long as its counter says; and periods 0 and 1, the sequencer running at 55.9 and 28 kHz, are the wave's mean,
// 7.5 (APU Triangle: "ultrasonic frequencies are averaged into constant output at roughly half amplitude").
// $4011, the sample channel's level written by the program, at every place in the line: a write that stands alone moves the zero and makes no step of its own (Klax:
// 122 to 0 before every hit, more than the Atari's 60 levels: the voices beside it were cut off with it), what follows it does; a stream of them, a sample
// played by hand (Punch-Out, Battletoads), is heard in full.
// Usage: test_apu (exit 0: PASS)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <vector>
#include "nes/nes.h"

// a note's length by its code, in half frames
static const int len[32] = {10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14,
	12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static std::vector<int> s;			// the samples since the last case
static int fails, left, test = -1;	// the case running, frames left of it
static void play(int n, int wait, int v, int x) { nes_ram[0x11] = wait, nes_ram[0x12] = v, nes_ram[0x13] = x, nes_ram[0x10] = n; }	// the program: n writes of $4011, 5 x wait + 30 cycles apart, v and v ^ x by turns

void nes_line(int, const uint16_t *) {}
void nes_line2(int, const uint16_t *) {}
void nes_sound(int raw) { s.push_back(raw); }
static void reg(int a, int v) { apu_wr(a, v); }

static void judge()
{
	if (test == 4 || test > 38)
		s.erase(s.begin(), s.begin() + 262);				// its linear counter loads at the next quarter frame
	int n = s.size(), hi = 0, last = 0, at[16] = {}, odd = 0, bad = 0;
	if (test > 40) {										// the triangle rests at 15: 2,550
		int step = 0, lo = *std::min_element(s.begin() + 1310, s.end()), top = *std::max_element(s.begin() + 1310, s.end());
		for (int i = 1; i < n; i++) step = std::max(step, abs(s[i] - s[i - 1]));
		if (test == 41 ? step > 40 : top - lo < 40 * 67 - 60 || top - lo > 40 * 67 + 60)		// (the offset leaks away by 1/256 a line: 33 at most)
			printf("FAIL test_apu: $4011 written %s: %s %d\n", test == 41 ? "alone" : "as a stream of 0 and 40", test == 41 ? "a step of" : "not 2,680 from top to bottom but", test == 41 ? step : top - lo), fails++;
		return;
	}
	if (test > 38) {										// period 0, 1: every line 7.5 steps of 170
		for (int v : s) bad += v != 1275;
		if (bad)
			printf("FAIL test_apu: the triangle at period %d: %d of %d samples aren't the wave's mean, 1275 (the first %d)\n", test - 39, bad, n, s[0]), fails++;
		return;
	}
	if (test > 36) {										// a bass line: a frame of the rest before, then 8 notes of 12 frames
		for (int i = 1; i < n; i++)
			bad += abs(s[i] - s[i - 1]) > 170;				// (a step every 254 CPU cycles or more: one in two lines at most)
		for (int k = 0; k < 8; k++) {						// a note: its rest on a step; from its write to the 25th quarter frame after it (the first loads 24), or the 10th half frame: the frame counter
														// runs by itself, a quarter 65.6 lines, a half 131.2, so the first comes 0 to 1 of them on
			const int *p = &s[262 + k * 3144], rest = p[3143];
			for (int i = last = 0; i < 3144; i++)
				if (p[i] != rest) last = i + 1;
			odd += rest % 170 || (test == 37 ? last < 1572 || last > 1642 : last < 1179 || last > 1314);
		}
		if (bad || odd)
			printf("FAIL test_apu: the triangle's bass line ended by the %s counter: %d lines step by more than the sequencer's one, %d notes of 8 not their length or not resting on a step\n", test == 37 ? "linear" : "length", bad, odd), fails++;
		return;
	}
	int base = *std::min_element(s.begin(), s.end());		// the halted triangle's step under the pulse (test 4, the triangle itself: 0)
	if (base % 170 || (test < 4 && base != 2550))
		printf("FAIL test_apu: case %d: the halted triangle gives %d, not a step's 170 x 0-15%s\n", test, base, test < 4 ? " (after reset: 15)" : ""), fails++;
	for (int i = 0; i < n; i++) {
		hi += s[i] -= base;
		if (s[i]) last = i + 1;
		// 17 x 10 (nes/apu.c's weight) a step, a line 170 parts; a line that holds parts of two steps lies between them: to each its part
		int v = s[i] / 170, part = s[i] % 170;
		if (s[i] > 2550 || (part && i && i < n - 1 && (s[i - 1] % 170 || abs(s[i + 1] - s[i - 1]) != 170 || (s[i] - s[i - 1]) * (s[i + 1] - s[i]) <= 0))) odd++;
		else at[v] += 170 - part, at[v + (part > 0)] += part;
	}
	if (test < 4) {
		static const int eighths[4] = {1, 2, 4, 6};
		double got = 8.0 * hi / (2295. * n);				// (255 x 9 a line that is high throughout)
		if (got < eighths[test] - .1 || got > eighths[test] + .1)
			printf("FAIL test_apu: duty %d is high %.2f of 8 steps, not %d\n", test, got, eighths[test]), fails++;
	} else if (test == 4) {
		int lo = n * 170, top = 0;
		for (int v : at) lo = v < lo ? v : lo, top = v > top ? v : top;
		if (odd || lo < n / 16 * 153 || top > n / 16 * 187)
			printf("FAIL test_apu: the triangle: %d of %d samples off its 16 levels, a level %d to %d samples\n", odd, n, lo / 170, top / 170), fails++;
	} else {
		int w = len[test - 5];								// (half frames, the first 0 to 1 of them after the write; the wave's last low half is up to 18 lines)
		if (last < (w - 1) * 131.2 - 20 || last > w * 131.2 + 2)
			printf("FAIL test_apu: length code %d plays %.2f half frames, not %d\n", test - 5, last / 131.2, w), fails++;
	}
}

int nes_frame(uint8_t pad[2], int)
{
	pad[0] = pad[1] = 0;
	if (test > 36 && test < 39 && left && left % 12 == 0) {	// the bass line's next note, A2 to A3: $4008 = $18, 6 frames by the linear counter (its
		static const int t[8] = {507, 451, 402, 379, 338, 301, 268, 253};	// length 127); $7F and length code 0, 5 by the length counter
		reg(8, test == 37 ? 0x18 : 0x7F), reg(10, t[8 - left / 12] & 255), reg(11, t[8 - left / 12] >> 8 | (test == 37 ? 0x08 : 0x00));
	}
	if (test == 41 && left && left % 4 == 0)				// 0 to 127 and back, at another place in the line each time
		play(1, 1 + left / 4 * 3, left / 4 & 1 ? 0 : 127, 0);
	if (test == 42 && left == 14)							// (the case before has leaked away by then)
		play(200, 20, 0, 40);
	if (left--)
		return 0;
	if (test >= 0)
		judge();
	if (++test == 43)
		return 1;
	reg(0x15, 0), reg(0x15, 5);								// pulse 1 and the triangle on, their counters 0
	if (test > 40)
		reg(0, 0x30), reg(8, 0);
	else if (test == 4 || test > 38)
		reg(0, 0x30), reg(8, 0xFF), reg(10, test == 4 ? 0x00 : test - 39), reg(11, test == 4 ? 0x02 : 0x00);	// the pulse's volume 0; the triangle held, period 512; 0, 1
	else if (test > 36)
		reg(0, 0x30);
	else
		reg(8, 0), reg(0, test < 4 ? test << 6 | 0x3F : 0x9F),	// a duty held at volume 15; or 50 %, its length running
		reg(1, 0x08), reg(2, 0x00), reg(3, test < 4 ? 0x01 : (test - 5) << 3 | 1);	// period 256: 437 Hz
	left = test == 41 ? 100 : test < 5 || test > 38 ? 20 : test > 36 ? 96 : len[test - 5] / 2 + 3;
	s.clear();
	return 0;
}

int main()
{
	static uint8_t img[16 + 16384 + 8192] = "NES\x1A\x01\x01";
	static uint16_t list[NES_SECTORS];
	// SEI; L: LDA $10, BEQ L; LDX $11; W: DEX, BNE W; LDA $12, STA $4011, EOR $13, STA $12; DEC $10; JMP L (play)
	memcpy(img + 16, "\x78\xA5\x10\xF0\xFC\xA6\x11\xCA\xD0\xFD\xA5\x12\x8D\x11\x40\x45\x13\x85\x12\xC6\x10\x4C\x01\xC0", 24);
	memcpy(img + 16 + 0x3FFA, "\x00\xC0\x00\xC0\x00\xC0", 6);
	for (unsigned k = 0; k < (sizeof img + 511) / 512; k++) list[k] = k;
	if (nes_check(img, sizeof img) || nes_start(img, list, (uintptr_t)img))
		return puts("test_apu: the made-up file refused"), 1;
	nes_main();
	puts(fails ? "test_apu: FAIL" : "test_apu: PASS (4 duties, the triangle, 32 lengths, the halted triangle's step, periods 0 and 1, $4011 alone and as a stream)");
	return fails != 0;
}
