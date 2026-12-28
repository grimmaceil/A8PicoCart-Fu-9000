// The NES's sound against its documented behaviour (NESdev wiki: APU Pulse, APU Triangle, APU Length Counter), through
// the real core (linked as test_irq.cpp; a made-up file that only loops): the registers written at the end of a frame,
// nes_sound's samples (one a scan line: the voice's mean over it, test_mean.cpp) taken. The four duties, high for 1, 2, 4
// and 6 of 8 steps; the triangle's sixteen levels, evenly spaced and equally long; how long a note plays for each of the
// 32 length codes.
// Usage: test_apu (exit 0: PASS)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "nes_video.h"
#include "InfoNES.h"
#include "InfoNES_pAPU.h"

// a note's length by its code, in half frames
static const int len[32] = {10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14,
	12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static std::vector<int> s;			// the samples since the last case
static int fails, left, test = -1;	// the case running, frames left of it

void *nes_alloc(unsigned n) { return calloc(1, n); }
void nes_line(int, const uint16_t *) {}
void nes_line2(int, const uint16_t *) {}
void nes_sound(int raw) { s.push_back(raw); }
static void reg(int a, int v) { if (a == 0x15) { InfoNES_pAPUWriteControl(0x4015, v); } else pAPUSoundRegs[a](0x4000 + a, v); }

static void judge()
{
	if (test == 4)
		s.erase(s.begin(), s.begin() + 262);				// its linear counter loads at the next frame's tick
	int n = s.size(), hi = 0, last = 0, at[16] = {}, odd = 0;
	for (int i = 0; i < n; i++) {
		hi += s[i];
		if (s[i]) last = i + 1;
		// 17 x 10 (nes_port.cpp's weight) a step, a line 170 parts; a line that holds parts of two steps lies between them: to each its part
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
		int f = (last + 131) / 262, w = len[test - 5] / 2;
		if (f != w)
			printf("FAIL test_apu: length code %d plays %d frames, not %d\n", test - 5, f, w), fails++;
	}
}

int nes_frame(uint8_t pad[2], int)
{
	pad[0] = pad[1] = 0;
	if (left--)
		return 0;
	if (test >= 0)
		judge();
	if (++test == 37)
		return 1;
	reg(0x15, 0), reg(0x15, 5);								// pulse 1 and the triangle on, their counters 0
	if (test == 4)
		reg(0, 0x30), reg(8, 0xFF), reg(10, 0x00), reg(11, 0x02);	// the pulse's volume 0; the triangle held, period 512
	else
		reg(8, 0), reg(0, test < 4 ? test << 6 | 0x3F : 0x9F),	// a duty held at volume 15; or 50 %, its length running
		reg(1, 0x08), reg(2, 0x00), reg(3, test < 4 ? 0x01 : (test - 5) << 3 | 1);	// period 256: 437 Hz
	left = test < 5 ? 20 : len[test - 5] / 2 + 3;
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
	if (nes_check(img, sizeof img) || nes_start(img, list, (uintptr_t)img))
		return puts("test_apu: the made-up file refused"), 1;
	nes_main();
	puts(fails ? "test_apu: FAIL" : "test_apu: PASS (4 duties, the triangle, 32 lengths)");
	return fails != 0;
}
