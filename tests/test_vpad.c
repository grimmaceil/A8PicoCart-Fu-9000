// Host tests for vpad.c, the virtual pad (Task E3): the record (the ten registers the 6502 writes raw, vpad.h's
// RAW_*) to both ports' pads (vpad_scan), a core's map (vpad_core), the session's keys. The buttons (the user,
// 2026-12-20): A = the trigger; B = SHIFT for port 1, the START console key for port 2, or a Joy2B+'s button 2 on
// either; NES Select = SELECT and NES Start = OPTION, both ports'; P pauses, ESC ends the session. No pad button is
// an ordinary key, so every button can be held with every other. Joy2B+ (E3-facts.md, part 1: its wiring, its own
// test program): a button up charges its pot line at once (about 1), down never (228); 228 is also a line with
// nothing on it, so 228 is a button down only on a line that read below 228 before (the seen bits, a session's)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vpad.h"

static int failures, cases;
#define CHECK(c) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// v0.0.20's nes_pads (bit 0 A, 1 B, 2 Select, 3 Start, 4-7 Up, Down, Left, Right; every Atari input 0 = down): the
// rule b keeps with no Joy2B+ (the pots 228)
static void old_pads(const uint8_t *in, uint8_t pad[2])
{
	unsigned c = ~in[3] & 7, s = (c & 6) << 1;
	pad[0] = (~in[0] & 0x0F) << 4 | s | (~in[4] & 8) >> 2 | (~in[1] & 1);
	pad[1] = (~in[0] & 0xF0) | s | (c & 1) << 1 | (~in[2] & 1);
}
static const uint8_t idle[RAW_REGS] = {0xFF, 1, 1, 7, 0xFF, 0xFF, 228, 228, 228, 228};	// ns_open's
static uint8_t in[RAW_REGS];
static vpad_t p[2];
static void set(int i, uint8_t v) { memcpy(in, idle, RAW_REGS); in[i] = v; memset(p, 0, sizeof p); vpad_scan(in, p); }
static void pots(uint8_t a, uint8_t b, uint8_t c, uint8_t d)	// a scan with these pots, the state carried (a session's)
{
	memcpy(in, idle, RAW_REGS);
	in[RAW_POT0] = a, in[RAW_POT0 + 1] = b, in[RAW_POT0 + 2] = c, in[RAW_POT0 + 3] = d;
	vpad_scan(in, p);
}

static void pad_cases(void)
{
	set(0, 0xFF); CHECK(p[0].b == 0 && p[1].b == 0 && p[0].x == 0 && p[1].x == 0);
	CHECK(p[0].pot[0] == 228 && p[0].pot[1] == 228 && p[1].pot[0] == 228 && p[1].pot[1] == 228);
	// stick 1: PORTA bits 0-3 up, down, left, right; stick 2: bits 4-7
	set(RAW_PORTA, 0xFE); CHECK(p[0].b == 0x10 && p[1].b == 0);
	set(RAW_PORTA, 0xFD); CHECK(p[0].b == 0x20);
	set(RAW_PORTA, 0xFB); CHECK(p[0].b == 0x40);
	set(RAW_PORTA, 0xF7); CHECK(p[0].b == 0x80);
	set(RAW_PORTA, 0xEF); CHECK(p[1].b == 0x10 && p[0].b == 0);
	set(RAW_PORTA, 0xDF); CHECK(p[1].b == 0x20);
	set(RAW_PORTA, 0xBF); CHECK(p[1].b == 0x40);
	set(RAW_PORTA, 0x7F); CHECK(p[1].b == 0x80 && p[0].b == 0);
	set(RAW_TRIG0, 0); CHECK(p[0].b == 0x01 && p[1].b == 0);		// the triggers: A
	set(RAW_TRIG1, 0); CHECK(p[1].b == 0x01 && p[0].b == 0);
	set(RAW_SKSTAT, 0xF7); CHECK(p[0].b == 0x02 && p[1].b == 0);	// SHIFT (SKSTAT bit 3 low): port 1's B
	set(RAW_CONSOL, 6); CHECK(p[1].b == 0x02 && p[0].b == 0);		// START (CONSOL bit 0 low): port 2's B
	set(RAW_CONSOL, 5); CHECK(p[0].b == 0x04 && p[1].b == 0x04);	// SELECT (bit 1): NES Select, both
	set(RAW_CONSOL, 3); CHECK(p[0].b == 0x08 && p[1].b == 0x08);	// OPTION (bit 2): NES Start, both
	memcpy(in, idle, RAW_REGS); in[RAW_CONSOL] = 0; in[RAW_SKSTAT] = 0xF7; in[RAW_TRIG0] = in[RAW_TRIG1] = 0;
	memset(p, 0, sizeof p); vpad_scan(in, p);
	CHECK(p[0].b == 0x0F && p[1].b == 0x0F);						// everything held at once reads
	set(RAW_PORTA, 0); CHECK(p[0].b == 0xF0 && p[1].b == 0xF0);
	// the upper bits of TRIG and CONSOL are not looked at
	set(RAW_TRIG0, 0xFE); CHECK(p[0].b == 0x01);
	set(RAW_CONSOL, 0xFE); CHECK(p[1].b == 0x02 && p[0].b == 0);
	// v0.0.20's rule bit for bit on 100,000 random records with the pots idle: x 0, the pots raw
	int bad = 0;
	srand(1);
	for (int n = 0; n < 100000; n++) {
		uint8_t o[2];
		memcpy(in, idle, RAW_REGS);
		for (int i = 0; i < RAW_POT0; i++)
			in[i] = (uint8_t)rand();
		memset(p, 0, sizeof p);
		vpad_scan(in, p);
		old_pads(in, o);
		bad += p[0].b != o[0] || p[1].b != o[1] || p[0].x || p[1].x || p[0].pot[0] != 228 || p[1].pot[1] != 228;
	}
	CHECK(bad == 0);
}

// P ($0A) and ESC ($1C): SKSTAT bit 2 low and the code, bits 6-7 (SHIFT, CONTROL) ignored; never a pad bit
static void key_cases(void)
{
	memcpy(in, idle, RAW_REGS); in[RAW_SKSTAT] = 0xFB; in[RAW_KBCODE] = 0x0A; memset(p, 0, sizeof p); vpad_scan(in, p);
	CHECK(nes_pause_key(in) == 1 && nes_quit_key(in) == 0 && p[0].b == 0 && p[1].b == 0);
	in[RAW_KBCODE] = 0x4A; CHECK(nes_pause_key(in) == 1);			// with SHIFT
	in[RAW_KBCODE] = 0x8A; CHECK(nes_pause_key(in) == 1);			// with CONTROL
	in[RAW_KBCODE] = 0x1C; vpad_scan(in, p); CHECK(nes_quit_key(in) == 1 && nes_pause_key(in) == 0 && p[0].b == 0 && p[1].b == 0);
	in[RAW_KBCODE] = 0xDC; CHECK(nes_quit_key(in) == 1);
	in[RAW_SKSTAT] = 0xFF; in[RAW_KBCODE] = 0x0A; CHECK(nes_pause_key(in) == 0);	// the code of a key let go
	in[RAW_KBCODE] = 0x1C; CHECK(nes_quit_key(in) == 0);
	in[RAW_SKSTAT] = 0xFB; in[RAW_KBCODE] = 0x17; vpad_scan(in, p);
	CHECK(nes_pause_key(in) == 0 && nes_quit_key(in) == 0 && p[0].b == 0 && p[1].b == 0);
	in[RAW_POT0] = in[RAW_POT0 + 1] = 0; in[RAW_KBCODE] = 0x1C;	// (the pots are no key)
	CHECK(nes_quit_key(in) == 1);
}

// Joy2B+ on the pot lines, one vpad_t pair carried across scans as a session carries ns_pad (ns_open zeroes it)
static void joy_cases(void)
{
	int ok = 1;
	memset(p, 0, sizeof p);
	for (int n = 0; n < 100; n++) {									// a plain stick (nothing on the lines): never B,
		pots(228, 228, 228, 228);									// never seen
		ok &= p[0].b == 0 && p[1].b == 0 && p[0].x == 0 && p[1].x == 0;
	}
	CHECK(ok);
	memset(p, 0, sizeof p);
	pots(1, 228, 228, 228); CHECK(p[0].x == 0x40 && p[0].b == 0 && p[1].x == 0 && p[1].b == 0);	// button 2 up: seen
	pots(228, 228, 228, 228); CHECK(p[0].x == 0x41 && p[0].b == 0x02 && p[1].x == 0 && p[1].b == 0);	// down: B
	CHECK(p[0].pot[0] == 228 && p[0].pot[1] == 228);
	pots(1, 228, 228, 228); CHECK(p[0].x == 0x40 && p[0].b == 0);	// up again
	memcpy(in, idle, RAW_REGS); in[RAW_PORTA] = 0xFE; in[RAW_TRIG0] = 0; in[RAW_POT0] = 228; vpad_scan(in, p);
	CHECK(p[0].x == 0x41 && p[0].b == 0x13);						// B with A and a direction
	memset(p, 0, sizeof p);
	pots(228, 1, 228, 228); CHECK(p[0].x == 0x80 && p[0].b == 0);	// button 3 (pin 5, POT1): x bit 1 only, never in b
	pots(228, 228, 228, 228); CHECK(p[0].x == 0x82 && p[0].b == 0);
	memset(p, 0, sizeof p);
	pots(228, 228, 1, 1); CHECK(p[1].x == 0xC0 && p[0].x == 0);	// port 2: POT2, POT3
	pots(228, 228, 228, 1); CHECK(p[1].x == 0xC1 && p[1].b == 0x02 && p[0].x == 0 && p[0].b == 0);
	pots(228, 228, 1, 228); CHECK(p[1].x == 0xC2 && p[1].b == 0);
	CHECK(p[1].pot[0] == 1 && p[1].pot[1] == 228);
	memset(p, 0, sizeof p);
	pots(100, 228, 228, 228); CHECK(p[0].x == 0x40 && p[0].b == 0);	// a paddle's 100: seen, not down
	memset(p, 0, sizeof p);
	pots(228, 228, 228, 228); CHECK(p[0].x == 0 && p[0].b == 0);	// a new session (ns_open): 228 not down
}

// vpad_core: bit i of a core's pad is vpad bit m[i] (b 0-7, x 8-15); the NES's map b as it is
static void core_cases(void)
{
	static const uint8_t m[8] = {8, 9, 0, 1, 2, 3, 4, 5};
	int bad = 0;
	for (int n = 0; n < 65536; n++) {
		vpad_t v = {(uint8_t)n, (uint8_t)(n >> 8), {0, 0}};
		bad += vpad_core(&v, vpad_nes) != v.b || vpad_core(&v, m) != (uint8_t)((v.x & 3) | v.b << 2);
	}
	CHECK(bad == 0);
}

int main(void)
{
	pad_cases();
	key_cases();
	joy_cases();
	core_cases();
	printf("test_vpad: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
