// MMC3's IRQ through the real core (Task D5; linked as test_rmw.cpp): made-up iNES files (mapper 4, 32K, 8K of graphics
// ROM; a few instructions, no game's), the background at $0000, the sprites at $1000. The NMI handler sets the latch N,
// reloads, $E000, $E001, and R0 to bank 0 (tile 0 black); the IRQ handler sets R0 to bank 2 (tile 0 white): the first
// white line of each picture is the line the switch shows from. By the page (D5-facts.md) the IRQ is at cycle 260 of line
// N - 1 (N 0: of the pre-render line), so a handler that writes at once shows from line N, one that first waits a line's
// time from N + 1. And the 6502's side (NESdev's CPU_interrupts): a level: a handler that leaves without $E000 is entered
// again at once; masked by I; CLI, PLP and RTI let a waiting one in within an instruction; $E000 takes a waiting one away.
// Zero page: $10 IRQs, $11 the NMI's flag, $12 the main loop's count, $13 that count as I was cleared, $14 the most
// the count had moved when the IRQ came
// Usage: test_irq (exit 0: PASS)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "nes_video.h"
#include "InfoNES.h"

void *nes_alloc(unsigned n) { return calloc(1, n); }
static int white, bad, frames, irqs, first[2];		// the running picture's first white line; the last two pictures'
void nes_line(int y, const uint16_t *px) { if ((px[128] & 15) == 15 && y < white) white = y; else if ((px[128] & 15) == 0 && y > white) bad++; }
void nes_line2(int, const uint16_t *) {}
void nes_sound(int) {}
void nes_mark(int) {}
int nes_frame(uint8_t pad[2], int drawn)
{
	pad[0] = pad[1] = 0;
	if (drawn)
		first[0] = first[1], first[1] = white, white = 999;
	if (frames == 4)
		irqs = RAM[0x10];
	return ++frames == 12;
}

typedef std::vector<uint8_t> code;
static uint8_t img[16 + 32768 + 8192];
static uint16_t list[NES_SECTORS];

// main at $E100 after the set-up at $E000, the NMI's tail at the end of its handler ($E200), the IRQ handler at $E300
static void run(int n, const code &main, const code &nmi, const code &irq)
{
	static const uint8_t setup[] = {0x78, 0xA2, 0xFF, 0x9A,				// SEI, LDX #$FF, TXS
		0xA9, 0x3F, 0x8D, 0x06, 0x20, 0xA9, 0x00, 0x8D, 0x06, 0x20, 0xA9, 0x0F, 0x8D, 0x07, 0x20, 0xA9, 0x30, 0x8D, 0x07, 0x20,	// $3F00 black, $3F01 white
		0xA9, 0x00, 0x8D, 0x06, 0x20, 0x8D, 0x06, 0x20, 0x8D, 0x05, 0x20, 0x8D, 0x05, 0x20,
		0xA9, 0x0A, 0x8D, 0x01, 0x20, 0xA9, 0x88, 0x8D, 0x00, 0x20, 0x4C, 0x00, 0xE1};	// the background on, NMI, sprites $1000
	const uint8_t head[] = {0x48, 0xA9, (uint8_t)n, 0x8D, 0x00, 0xC0, 0x8D, 0x01, 0xC0, 0x8D, 0x00, 0xE0, 0x8D, 0x01, 0xE0,	// PHA, the counter
		0xA9, 0x00, 0x8D, 0x00, 0x80, 0x8D, 0x01, 0x80, 0xE6, 0x11};	// R0 0; INC $11
	memset(img, 0xEA, 16 + 32768), memset(img + 16 + 32768, 0, 8192);
	memcpy(img, "NES\x1A\x02\x01\x40\0\0\0\0\0\0\0\0", 16);
	for (int i = 0; i < 2048; i += 16) memset(img + 16 + 32768 + 2048 + i, 0xFF, 8);	// 1K banks 2, 3: every tile colour 1
	uint8_t *e = img + 16 + 0x6000;
	memcpy(e, setup, sizeof setup), memcpy(e + 0x100, main.data(), main.size());
	memcpy(e + 0x200, head, sizeof head), memcpy(e + 0x200 + sizeof head, nmi.data(), nmi.size());
	memcpy(e + 0x300, irq.data(), irq.size());
	memcpy(e + 0x1FFA, "\x00\xE2\x00\xE0\x00\xE3", 6);
	for (unsigned k = 0; k < (sizeof img + 511) / 512; k++) list[k] = k;
	white = 999, bad = frames = 0;
	if (nes_check(img, sizeof img) || nes_start(img, list, (uintptr_t)img))
		puts("test_irq: the made-up file refused"), exit(1);
	nes_main();
	irqs = RAM[0x10] - irqs;		// between the fifth and the twelfth vertical blank: 7 frames'
}

int main()
{
	int fails = 0;
	auto want = [&](const char *what, int n, bool ok) {
		if (!ok) printf("FAIL test_irq: %s, latch %d: first white lines %d %d, black under white %d, IRQs %d, moved %d\n",
			what, n, first[0], first[1], bad, irqs, RAM[0x14]), fails++;
	};
	const code spin = {0x58, 0x4C, 0x01, 0xE1}, rti = {0x68, 0x40};				// CLI, JMP to itself; PLA, RTI
	const code sw = {0x48, 0xE6, 0x10, 0xA9, 0x02, 0x8D, 0x01, 0x80, 0x8D, 0x00, 0xE0, 0x68, 0x40};	// INC $10, R0 2, $E000
	for (int n = 0; n < 256; n++) {
		int w = n < 8 ? 8 : n < 232 ? n : 999;			// (NTSC's lines drawn: 8-231)
		run(n, spin, rti, sw);
		want("a write at once", n, first[0] == w && first[1] == w && !bad && irqs == (n < 241 ? 7 : 0));
	}
	code slow = {0x48, 0xA9, 0x18, 0x38, 0xE9, 0x01, 0xD0, 0xFC};				// LDA #24, SEC, SBC #1, BNE (~125 cycles)
	slow.insert(slow.end(), sw.begin() + 1, sw.end());
	for (int n = 20; n < 200; n += 30)
		run(n, spin, rti, slow), want("a write a line later", n, first[0] == n + 1 && first[1] == n + 1 && !bad);
	// not acknowledged: three times out without $E000 (33 cycles each: 7 + INC 5, PHA 3, LDA 3, AND 2, BNE 3, PLA 4, RTI 6), at
	// once in again, the fourth switches (its write ends 28 on) and acknowledges: 127 cycles, a line's 114 and 13: line 101
	// (entered a line later each time it would be 103)
	const code level = {0xE6, 0x10, 0x48, 0xA5, 0x10, 0x29, 0x03, 0xD0, 0x08, 0xA9, 0x02, 0x8D, 0x01, 0x80, 0x8D, 0x00, 0xE0, 0x68, 0x40};
	run(100, spin, rti, level), want("a level", 100, first[1] == 101 && !bad && irqs == 28);
	// I set by the main loop: waits for the NMI's flag, then ~67 lines (the IRQ, line 19, waits), then lets it in: INC $12
	// follows at once. The IRQ notes how far $12 got
	const code note = {0x48, 0xE6, 0x10, 0x38, 0xA5, 0x12, 0xE5, 0x13, 0xC5, 0x14, 0x90, 0x02, 0x85, 0x14, 0x8D, 0x00, 0xE0, 0x68, 0x40};
	const code wait = {0x78, 0xA5, 0x11, 0xF0, 0xFC, 0xA9, 0x00, 0x85, 0x11, 0xA0, 0x06, 0xA2, 0x00, 0xCA, 0xD0, 0xFD, 0x88, 0xD0, 0xFA,
		0xA5, 0x12, 0x85, 0x13};												// SEI, wait $11, the delay, $13 = $12
	code tail = {0xE6, 0x12, 0xE6, 0x12, 0xE6, 0x12, 0xE6, 0x12, 0xE6, 0x12, 0xE6, 0x12, 0xE6, 0x12, 0xE6, 0x12, 0x4C, 0x00, 0xE1};
	auto masked = [&](code open) { code c = wait; c.insert(c.end(), open.begin(), open.end()), c.insert(c.end(), tail.begin(), tail.end()); return c; };
	run(20, masked({0x58}), rti, note), want("CLI", 20, irqs == 7 && RAM[0x14] <= 1);
	run(20, masked({0x58}), rti, level), want("CLI, a level", 20, irqs == 28);
	run(20, masked({0xA9, 0x00, 0x48, 0x28}), rti, note), want("PLP", 20, irqs == 7 && RAM[0x14] <= 1);
	run(20, masked({0x8D, 0x00, 0xE0, 0x58}), rti, note), want("$E000 takes it away", 20, irqs == 0 && RAM[0x10] == 0);
	run(20, masked({}), rti, note), want("masked", 20, irqs == 0 && RAM[0x10] == 0);
	// RTI: the NMI handler itself outlasts the IRQ's line; the main loop counts, and has not moved when the IRQ comes
	const code count = {0x58, 0xE6, 0x12, 0x4C, 0x01, 0xE1};
	run(20, count, {0x8A, 0x48, 0x98, 0x48, 0xA0, 0x06, 0xA2, 0x00, 0xCA, 0xD0, 0xFD, 0x88, 0xD0, 0xFA, 0xA5, 0x12, 0x85, 0x13, 0x68, 0xA8, 0x68, 0xAA,
		0x68, 0x40}, note), want("RTI", 20, irqs == 7 && RAM[0x14] == 0);
	printf("test_irq: %s (latches 0-255 to their line, a line later, the level, I, CLI, PLP, RTI, $E000)\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
