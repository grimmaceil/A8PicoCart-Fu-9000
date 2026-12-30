// Host tests for vpad.c, the virtual pad (Tasks E3, E4): the record (the ten registers the 6502 writes raw, vpad.h's
// RAW_*) to both ports' pads (vpad_scan), a core's map (vpad_core), the session's keys (SKSTAT taken with the KBCODE
// written after it: vid_in_irq's vpad_in, Task R); the encoders (E4):
// vpad_in, each port's decoder against a model of the device (the CX22 trak-ball's rising edges signed by the
// direction its 4013 latched there; the CX20's Gray code, every change), the counts over a speed into the d-pad
// (vpad_scan), the setting keys (vpad_set: J, T, D, 1-8, CONTROL port 2's). The buttons (the user,
// 2026-12-25): A = the trigger; B = SHIFT for port 1, SPACE for port 2, or a Joy2B+'s button 2 on either; NES Select
// = SELECT and NES Start = START, both ports'; P pauses, ESC ends the session. SPACE is the one ordinary key (POKEY
// has one at a time), and SHIFT has a bit of its own, so every button can be held with every other. Joy2B+ (E3-facts.md, part 1: its wiring, its own
// test program): a button up charges its pot line at once (about 1), down never (228); 228 is also a line with
// nothing on it, so 228 is a button down only on a line that read below 228 before (the seen bits, a session's)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vpad.h"

static int failures, cases;
#define CHECK(c) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// v0.0.20's nes_pads, START the NES's Start (v0.3.24), SPACE port 2's B (2026-12-25) (bit 0 A, 1 B, 2 Select, 3 Start, 4-7 Up, Down, Left, Right; every Atari input 0 = down): the
// rule b keeps with no Joy2B+ (the pots 228)
static void old_pads(const uint8_t *in, uint8_t pad[2])
{
	unsigned s = (in[3] & 2 ? 0 : 4) + (in[3] & 1 ? 0 : 8);
	pad[0] = (~in[0] & 0x0F) << 4 | s | (~in[4] & 8) >> 2 | (~in[1] & 1);
	pad[1] = (~in[0] & 0xF0) | s | (!(in[4] & 4) && (in[5] & 0x3F) == 0x21 ? 2 : 0) | (~in[2] & 1);
}
static const uint8_t idle[RAW_REGS] = {0xFF, 1, 1, 7, 0xFF, 0xFF, 228, 228, 228, 228};	// ns_open's
static uint8_t in[RAW_REGS];
static vpad_t p[2];
static const int16_t n0[4];		// no count (a stick's: E3's cases)
static void set(int i, uint8_t v) { memcpy(in, idle, RAW_REGS); in[i] = v; memset(p, 0, sizeof p); vpad_scan(in, n0, p); }
static void pots(uint8_t a, uint8_t b, uint8_t c, uint8_t d)	// a scan with these pots, the state carried (a session's)
{
	memcpy(in, idle, RAW_REGS);
	in[RAW_POT0] = a, in[RAW_POT0 + 1] = b, in[RAW_POT0 + 2] = c, in[RAW_POT0 + 3] = d;
	vpad_scan(in, n0, p);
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
	set(RAW_CONSOL, 6); CHECK(p[0].b == 0x08 && p[1].b == 0x08);	// START (CONSOL bit 0 low): NES Start, both
	set(RAW_CONSOL, 5); CHECK(p[0].b == 0x04 && p[1].b == 0x04);	// SELECT (bit 1): NES Select, both
	set(RAW_CONSOL, 3); CHECK(p[0].b == 0 && p[1].b == 0);			// OPTION (bit 2): none
	memcpy(in, idle, RAW_REGS); in[RAW_KBCODE] = 0x21;				// SPACE let go (SKSTAT bit 2 high): POKEY keeps its code
	memset(p, 0, sizeof p); vpad_scan(in, n0, p); CHECK(p[0].b == 0 && p[1].b == 0);
	in[RAW_SKSTAT] = 0xFB; vpad_scan(in, n0, p); CHECK(p[1].b == 0x02 && p[0].b == 0);	// down: port 2's B
	in[RAW_KBCODE] = 0x61; vpad_scan(in, n0, p); CHECK(p[1].b == 0x02 && p[0].b == 0);	// pressed with SHIFT, SHIFT let go since
	in[RAW_SKSTAT] = 0xF3; vpad_scan(in, n0, p); CHECK(p[1].b == 0x02 && p[0].b == 0x02);	// both held, SHIFT first ...
	in[RAW_KBCODE] = 0x21; vpad_scan(in, n0, p); CHECK(p[1].b == 0x02 && p[0].b == 0x02);	// ... or SPACE first
	in[RAW_SKSTAT] = 0xF7; vpad_scan(in, n0, p); CHECK(p[1].b == 0 && p[0].b == 0x02);	// SPACE let go, SHIFT still held
	memcpy(in, idle, RAW_REGS); in[RAW_CONSOL] = 0; in[RAW_SKSTAT] = 0xF3; in[RAW_KBCODE] = 0x61; in[RAW_TRIG0] = in[RAW_TRIG1] = 0;
	memset(p, 0, sizeof p); vpad_scan(in, n0, p);
	CHECK(p[0].b == 0x0F && p[1].b == 0x0F);						// everything held at once reads
	set(RAW_PORTA, 0); CHECK(p[0].b == 0xF0 && p[1].b == 0xF0);
	// the upper bits of TRIG and CONSOL are not looked at
	set(RAW_TRIG0, 0xFE); CHECK(p[0].b == 0x01);
	set(RAW_CONSOL, 0xFE); CHECK(p[0].b == 0x08 && p[1].b == 0x08);
	// v0.0.20's rule bit for bit on 100,000 random records with the pots idle: x 0, the pots raw
	int bad = 0;
	srand(1);
	for (int n = 0; n < 100000; n++) {
		uint8_t o[2];
		memcpy(in, idle, RAW_REGS);
		for (int i = 0; i < RAW_POT0; i++)
			in[i] = (uint8_t)rand();
		memset(p, 0, sizeof p);
		vpad_scan(in, n0, p);
		old_pads(in, o);
		bad += p[0].b != o[0] || p[1].b != o[1] || p[0].x || p[1].x || p[0].pot[0] != 228 || p[1].pot[1] != 228;
	}
	CHECK(bad == 0);
}

// P ($0A) and ESC ($1C): SKSTAT bit 2 low and the code, bits 6-7 (SHIFT, CONTROL) ignored; never a pad bit
static void key_cases(void)
{
	memcpy(in, idle, RAW_REGS); in[RAW_SKSTAT] = 0xFB; in[RAW_KBCODE] = 0x0A; memset(p, 0, sizeof p); vpad_scan(in, n0, p);
	CHECK(nes_pause_key(in) == 1 && nes_quit_key(in) == 0 && p[0].b == 0 && p[1].b == 0);
	in[RAW_KBCODE] = 0x4A; CHECK(nes_pause_key(in) == 1);			// with SHIFT
	in[RAW_KBCODE] = 0x8A; CHECK(nes_pause_key(in) == 1);			// with CONTROL
	in[RAW_KBCODE] = 0x1C; vpad_scan(in, n0, p); CHECK(nes_quit_key(in) == 1 && nes_pause_key(in) == 0 && p[0].b == 0 && p[1].b == 0);
	in[RAW_KBCODE] = 0xDC; CHECK(nes_quit_key(in) == 1);
	in[RAW_SKSTAT] = 0xFF; in[RAW_KBCODE] = 0x0A; CHECK(nes_pause_key(in) == 0);	// the code of a key let go
	in[RAW_KBCODE] = 0x1C; CHECK(nes_quit_key(in) == 0);
	in[RAW_SKSTAT] = 0xFB; in[RAW_KBCODE] = 0x17; vpad_scan(in, n0, p);
	CHECK(nes_pause_key(in) == 0 && nes_quit_key(in) == 0 && p[0].b == 0 && p[1].b == 0);
	in[RAW_POT0] = in[RAW_POT0 + 1] = 0; in[RAW_KBCODE] = 0x1C;	// (the pots are no key)
	CHECK(nes_quit_key(in) == 1);
}

// vpad_in (vid_in_irq's) pairs SKSTAT with the KBCODE written a line after it: raw, as a snapshot between the two writes
// takes it, has the pair before, never a key newly down with the key before's code (an ESC's $1C left in POKEY, then
// P: a false quit, the branch review); the other registers at once
static void pair_cases(void)
{
	memset((void *)&vpad_irq, 0, sizeof vpad_irq);
	memcpy((void *)vpad_irq.raw, idle, RAW_REGS), vpad_irq.sk = 0xFF;
	vpad_in(RAW_SKSTAT, 0xFB), vpad_in(RAW_KBCODE, 0x1C);		// ESC down
	CHECK(nes_quit_key((const uint8_t *)vpad_irq.raw) == 1);
	vpad_in(RAW_SKSTAT, 0xFF), vpad_in(RAW_KBCODE, 0x1C);		// up (POKEY keeps its code)
	vpad_in(RAW_SKSTAT, 0xFB);									// P down: its SKSTAT ...
	CHECK(nes_quit_key((const uint8_t *)vpad_irq.raw) == 0 && nes_pause_key((const uint8_t *)vpad_irq.raw) == 0);
	vpad_in(RAW_TRIG0, 0);										// (another register: at once)
	CHECK(vpad_irq.raw[RAW_TRIG0] == 0 && vpad_irq.raw[RAW_SKSTAT] == 0xFF);
	vpad_in(RAW_KBCODE, 0x0A);									// ... and a line on its KBCODE: both
	CHECK(nes_pause_key((const uint8_t *)vpad_irq.raw) == 1 && nes_quit_key((const uint8_t *)vpad_irq.raw) == 0);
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
	memcpy(in, idle, RAW_REGS); in[RAW_PORTA] = 0xFE; in[RAW_TRIG0] = 0; in[RAW_POT0] = 228; vpad_scan(in, n0, p);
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

// vpad_core: bit i of a core's pad is vpad bit m[i] (b 0-7, x 8-15); the NES's map b as it is; the Game Boy's (gb_cases below)
static void core_cases(void)
{
	static const uint8_t m[8] = {8, 9, 0, 1, 2, 3, 4, 5};
	int bad = 0;
	for (int n = 0; n < 65536; n++) {
		vpad_t v = {.b = (uint8_t)n, .x = (uint8_t)(n >> 8)};
		bad += vpad_core(&v, vpad_nes) != v.b || vpad_core(&v, m) != (uint8_t)((v.x & 3) | v.b << 2);
	}
	CHECK(bad == 0);
}

// the Game Boy's map: port 1's pad in the joypad register's order (cv.pad, cvideo.h: A B Select Start, Right Left Up Down from bit
// 0), from the record: fire A, SHIFT or a Joy2B+'s button 2 B, SELECT, START; never OPTION, button 3 or port 2's
static void gb_cases(void)
{
	static const struct { uint8_t r, v, gb; } c[] = {{RAW_TRIG0, 0, 0x01}, {RAW_SKSTAT, 0xF7, 0x02}, {RAW_CONSOL, 5, 0x04}, {RAW_CONSOL, 6, 0x08},
		{RAW_PORTA, 0xF7, 0x10}, {RAW_PORTA, 0xFB, 0x20}, {RAW_PORTA, 0xFE, 0x40}, {RAW_PORTA, 0xFD, 0x80}, {RAW_PORTA, 0xF6, 0x50},
		{RAW_PORTA, 0x0F, 0}, {RAW_TRIG1, 0, 0}, {RAW_CONSOL, 3, 0}, {RAW_PORTA, 0xFF, 0}};
	for (unsigned i = 0; i < sizeof c / sizeof *c; i++) {
		set(c[i].r, c[i].v);
		CHECK(vpad_core(&p[0], vpad_gb) == c[i].gb);
	}
	memset(p, 0, sizeof p);
	pots(1, 1, 1, 1); CHECK(vpad_core(&p[0], vpad_gb) == 0);			// a Joy2B+ in each port: up
	pots(228, 1, 1, 1); CHECK(vpad_core(&p[0], vpad_gb) == 0x02);	// port 1's button 2
	pots(1, 228, 228, 228); CHECK(vpad_core(&p[0], vpad_gb) == 0);	// its button 3; port 2's
}

// vpad_in (vid_in_irq's, inline): the decoders through the record's PORTA, every pair of samples (o, b) both ports, against
// each device's model of an axis (two lines: bit 0 the first, bit 1 the second). The trak-ball: the second line the
// motion, its rising edge a count, signed by the first (the direction its 4013 latched at that edge: 1 right or down
// +1, 0 -1); a falling edge, or no edge, none. The CX20 (x only: y's lines read 11): its position by the Gray code
// clockwise 00 10 11 01, a step either way +1 (clockwise) or -1, two steps (no direction) or none 0. A stick: never
static int tb(unsigned o, unsigned n) { return !(o & 2) && n & 2 ? (n & 1 ? 1 : -1) : 0; }
static int cx20(unsigned o, unsigned n) { static const uint8_t g[4] = {0, 3, 1, 2}; int d = (g[n] - g[o]) & 3; return d == 1 ? 1 : d == 3 ? -1 : 0; }
static void dev(uint32_t d0, uint32_t d1, int16_t a, int16_t b, int16_t c, int16_t d, uint8_t r)
{
	memset((void *)&vpad_irq, 0, sizeof vpad_irq);
	vpad_irq.dec[0] = d0, vpad_irq.dec[1] = d1, vpad_irq.raw[0] = r;
	vpad_irq.n[0] = a, vpad_irq.n[1] = b, vpad_irq.n[2] = c, vpad_irq.n[3] = d;
}
static uint32_t TB, CX;		// vpad.c's decoder words, as vpad_set puts them (T, D): what is tested is vpad.c's own
static void enc_cases(void)
{
	vpad_t q[2] = {0};
	vpad_set(0x2D, q), TB = vpad_irq.dec[0], vpad_set(0x3A, q), CX = vpad_irq.dec[0];
	int bad[6] = {0};
	for (unsigned o = 0; o < 256; o++)
		for (unsigned b = 0; b < 256; b++) {
			int t[4], c[4], k = o != b;		// (an unchanged sample: nothing, whatever the word)
			for (int a = 0; a < 4; a++) {	// axis a: x port 1, x port 2, y port 1, y port 2 (lines 0-1, 4-5, 2-3, 6-7)
				unsigned sh = (a & 1) * 4 + (a >> 1) * 2, oa = o >> sh & 3, na = b >> sh & 3;
				t[a] = k * tb(oa, na), c[a] = k * (a < 2 ? cx20(oa, na) : 0);
			}
			dev(TB, TB, 0, 0, 0, 0, (uint8_t)o); vpad_in(0, b);
			for (int a = 0; a < 4; a++)
				bad[0] += vpad_irq.n[a] != t[a];
			dev(CX, CX, 0, 0, 0, 0, (uint8_t)o); vpad_in(0, b);
			if ((o & 0xCC) == 0xCC && (b & 0xCC) == 0xCC)		// (a CX20's y lines: 11 always)
				for (int a = 0; a < 4; a++)
					bad[1] += vpad_irq.n[a] != c[a];
			dev(0, 0, 0, 0, 0, 0, (uint8_t)o); vpad_in(0, b);
			bad[2] += vpad_irq.n[0] | vpad_irq.n[1] | vpad_irq.n[2] | vpad_irq.n[3];	// a stick
			dev(TB, CX, 0, 0, 0, 0, (uint8_t)o); vpad_in(0, b);	// the ports apart: port 1 a trak-ball, port 2 a CX20
			bad[3] += vpad_irq.n[0] != t[0] || vpad_irq.n[2] != t[2] || ((o & 0xC0) == 0xC0 && (b & 0xC0) == 0xC0 && vpad_irq.n[1] != c[1]);
			dev(TB, TB, 0, 0, 0, 0, (uint8_t)o); vpad_in(3, b);	// another register: no count
			bad[4] += vpad_irq.n[0] | vpad_irq.n[1] | vpad_irq.n[2] | vpad_irq.n[3] || vpad_irq.raw[3] != b || vpad_irq.raw[0] != o;
		}
	CHECK(bad[0] == 0); CHECK(bad[1] == 0); CHECK(bad[2] == 0); CHECK(bad[3] == 0); CHECK(bad[4] == 0);
	// a trak-ball's x, port 1, as a wave: rolled right 10 slots (+10), the falling edges none; reversed with the motion
	// line high: its fall counts nothing (the old direction latched), the next rise -1 (the new); net as the ball
	dev(TB, 0, 0, 0, 0, 0, 0xF0);
	for (int i = 0; i < 10; i++) { vpad_in(0, 0xF1); vpad_in(0, 0xF3); }		// (direction 1 right, motion up and down)
	CHECK(vpad_irq.n[0] == 10 && !vpad_irq.n[1] && !vpad_irq.n[2] && !vpad_irq.n[3]);	// rising +1 right
	vpad_in(0, 0xF1); CHECK(vpad_irq.n[0] == 10);				// falling edges none
	vpad_in(0, 0xF3); vpad_in(0, 0xF1); vpad_in(0, 0xF2); CHECK(vpad_irq.n[0] == 10);	// high, down (old: none), up left: 11 - 1
	for (int i = 0; i < 4; i++) { vpad_in(0, 0xF0); vpad_in(0, 0xF2); }
	CHECK(vpad_irq.n[0] == 6);									// rising -1 left
	dev(TB, TB, 0, 0, 0, 0, 0xF3);								// y port 1 (lines 2-3: 1 down)
	for (int i = 0; i < 5; i++) { vpad_in(0, 0xF3 | 0x08 | 0x04); vpad_in(0, 0xF3 | 0x04); }
	CHECK(vpad_irq.n[2] == 5);									// rising +1 down
	dev(TB, TB, 0, 0, 0, 0, 0x0F);
	for (int i = 0; i < 3; i++) { vpad_in(0, 0x1F); vpad_in(0, 0x3F); }
	CHECK(vpad_irq.n[1] == 3 && !vpad_irq.n[0] && !vpad_irq.n[3]);	// port 2's x: the high nibble
	// a CX20, port 1: a clockwise turn (16 changes) +16, back 0; a two-step change none; y never
	static const uint8_t g[4] = {0, 2, 3, 1};
	dev(CX, 0, 0, 0, 0, 0, 0xFC);
	for (int i = 1; i <= 16; i++) vpad_in(0, 0xFC | g[i & 3]);
	CHECK(vpad_irq.n[0] == 16 && !vpad_irq.n[2]);
	for (int i = 15; i >= 0; i--) vpad_in(0, 0xFC | g[i & 3]);
	CHECK(vpad_irq.n[0] == 0);
	vpad_in(0, 0xFC | 3); CHECK(vpad_irq.n[0] == 0);			// 00 -> 11
	// the counts run free and wrap (int16): a scan takes the difference
	dev(TB, 0, 32767, 0, 0, 0, 0xF1); vpad_in(0, 0xF3); CHECK(vpad_irq.n[0] == -32768);
}

// vpad_scan with counts: dx, dy the counts since the last scan (all taken into c) over 2^sp toward 0, clamped to
// +/-127; an encoder's d-pad their signs (Right, Left, Down, Up), a stick's PORTA's lines and dx = dy = 0
static void scan_cases(void)
{
	int16_t n[4] = {37, 0, -5, 0};
	memcpy(in, idle, RAW_REGS); in[RAW_PORTA] = 0xF0;		// (port 1's lines all low: an encoder's, never its d-pad)
	memset(p, 0, sizeof p); p[0].dev = 1;
	vpad_scan(in, n, p); CHECK(p[0].dx == 37 && p[0].dy == -5 && (p[0].b & 0xF0) == 0x90 && p[0].c[0] == 37 && p[0].c[1] == -5);	// Right, Up
	CHECK(p[1].dx == 0 && p[1].dy == 0 && p[1].b == 0);		// port 2 a stick: its lines up
	vpad_scan(in, n, p); CHECK(p[0].dx == 0 && p[0].dy == 0 && (p[0].b & 0xF0) == 0);	// none since
	p[0].sp = 3; n[0] = 37 + 20; n[2] = -5 - 9;			// 20 / 8 -> 2, -9 / 8 -> -1 (toward 0), the rests dropped
	vpad_scan(in, n, p); CHECK(p[0].dx == 2 && p[0].dy == -1 && p[0].c[0] == 57 && p[0].c[1] == -14 && (p[0].b & 0xF0) == 0x90);
	n[0] += 7; n[2] -= 7;								// under a step: no press
	vpad_scan(in, n, p); CHECK(p[0].dx == 0 && p[0].dy == 0 && (p[0].b & 0xF0) == 0 && p[0].c[0] == 64 && p[0].c[1] == -21);
	p[0].sp = 0; n[0] += 300; n[2] += 3;
	vpad_scan(in, n, p); CHECK(p[0].dx == 127 && p[0].dy == 3 && (p[0].b & 0xF0) == 0xA0);	// the clamp; Right, Down
	n[0] -= 200; n[2] -= 128;
	vpad_scan(in, n, p); CHECK(p[0].dx == -127 && p[0].dy == -127 && (p[0].b & 0xF0) == 0x50);	// Left, Up
	n[0] = -32768; p[0].c[0] = 32767;						// across the wrap: +1
	vpad_scan(in, n, p); CHECK(p[0].dx == 1 && p[0].c[0] == -32768);
	p[0].dev = 0; in[RAW_PORTA] = 0xF6;					// a stick (its decoder counts nothing): its lines (Up,
	vpad_scan(in, n, p); CHECK((p[0].b & 0xF0) == 0x90 && p[0].dx == 0 && p[0].dy == 0);	// Right), dx = dy = 0
	memset(p, 0, sizeof p); p[1].dev = 2;					// port 2 an encoder: n[1] its x, n[3] its y
	int16_t m[4] = {0, -3, 0, 2};
	vpad_scan(in, m, p); CHECK(p[1].dx == -3 && p[1].dy == 2 && (p[1].b & 0xF0) == 0x60 && p[0].dx == 0 && p[0].dy == 0);	// Left, Down
}

// vpad_set: J, T, D a port's device (its decoder word too), 1-8 its speed (7 .. 0), CONTROL (bit 7) port 2's, SHIFT
// (bit 6) not looked at; P, ESC and no key ($FF) nothing
static void set_cases(void)
{
	memset(p, 0, sizeof p); memset((void *)&vpad_irq, 0, sizeof vpad_irq);
	vpad_set(0x2D, p); CHECK(p[0].dev == 1 && vpad_irq.dec[0] == TB && p[1].dev == 0 && vpad_irq.dec[1] == 0);	// T
	vpad_set(0x80 | 0x3A, p); CHECK(p[1].dev == 2 && vpad_irq.dec[1] == CX && p[0].dev == 1);	// CONTROL D
	vpad_set(0x01, p); CHECK(p[0].dev == 0 && vpad_irq.dec[0] == 0);						// J
	vpad_set(0x40 | 0x3A, p); CHECK(p[0].dev == 2 && vpad_irq.dec[0] == CX);				// SHIFT D: D
	static const uint8_t dig[8] = {0x1F, 0x1E, 0x1A, 0x18, 0x1D, 0x1B, 0x33, 0x35};		// 1-8
	int bad = 0;
	for (int i = 0; i < 8; i++) {
		uint8_t s1 = p[1].sp;
		vpad_set(dig[i], p), bad += p[0].sp != 7 - i || p[1].sp != s1;
		vpad_set(0x80 | dig[i], p), bad += p[1].sp != 7 - i;
		vpad_set(0xC0 | dig[7 - i], p), bad += p[1].sp != i;		// CONTROL SHIFT
	}
	CHECK(bad == 0);
	vpad_set(0x1E, p); vpad_set(0x80 | 0x1A, p);											// 2: sp 6; port 2 3: 5
	vpad_set(0x0A, p); vpad_set(0x1C, p); vpad_set(0xFF, p); vpad_set(0x8A, p); vpad_set(0x17, p);	// P, ESC, none, Z
	CHECK(p[0].dev == 2 && p[0].sp == 6 && p[1].dev == 2 && p[1].sp == 5 && vpad_irq.dec[0] == CX && vpad_irq.dec[1] == CX);
	bad = 0;
	for (int k = 0; k < 256; k++) {		// every other code: nothing
		static const uint8_t keys[11] = {0x01, 0x2D, 0x3A, 0x1F, 0x1E, 0x1A, 0x18, 0x1D, 0x1B, 0x33, 0x35};
		int any = (k & 0x3F) == 0x3E;		// (S: swap_cases)
		for (int i = 0; i < 11; i++) any |= (k & 0x3F) == keys[i];
		vpad_t q[2] = {p[0], p[1]};
		vpad_set((uint8_t)k, q);
		bad += !any && memcmp(q, p, sizeof q);
	}
	CHECK(bad == 0);
}

// S ($3E, any of SHIFT and CONTROL with it): the ports changed over, as if the two plugs were: the stick, the trigger, the Joy2B+
// (its lines' seen bits too) and the encoder with its device and speed go to the other pad; the keys stay (SHIFT pad 1's B, SPACE
// pad 2's); again: back. The record is changed over (vpad_ports) before a scan, the counts by sw
static void swapped(uint8_t r[RAW_REGS], const int16_t n[4]) { if (p[0].sw) vpad_ports(r); vpad_scan(r, n, p); }
static void swap_cases(void)
{
	static const uint8_t rec[RAW_REGS] = {0x7E, 0, 1, 7, 0xFF, 0xFF, 1, 2, 228, 4};	// port 1: up, fire, a Joy2B+, up; port 2: right, a plain stick's pin 9
	memset(p, 0, sizeof p); memset((void *)&vpad_irq, 0, sizeof vpad_irq);
	memcpy(in, rec, RAW_REGS); swapped(in, n0); CHECK(p[0].b == 0x11 && p[1].b == 0x80 && p[0].x == 0xC0 && p[1].x == 0x80);
	vpad_set(0x3E, p);
	memcpy(in, rec, RAW_REGS); swapped(in, n0); CHECK(p[1].b == 0x11 && p[0].b == 0x80 && p[1].x == 0xC0 && p[0].x == 0x80);
	CHECK(in[0] == 0xE7 && in[1] == 1 && in[2] == 0 && in[3] == 7 && in[6] == 228 && in[7] == 4 && in[8] == 1 && in[9] == 2);	// the 2600's
	memcpy(in, rec, RAW_REGS); in[RAW_POT0] = 228; swapped(in, n0); CHECK(p[1].b == 0x13 && p[0].b == 0x80);	// port 1's button 2: pad 2's B
	memcpy(in, idle, RAW_REGS); in[RAW_POT0] = in[RAW_POT0 + 1] = in[RAW_POT0 + 3] = 1;
	in[RAW_SKSTAT] = 0xF7; swapped(in, n0); CHECK(p[0].b == 0x02 && p[1].b == 0);						// SHIFT: still pad 1's
	in[RAW_SKSTAT] = 0xFB, in[RAW_KBCODE] = 0x21; swapped(in, n0); CHECK(p[1].b == 0x02 && p[0].b == 0);	// SPACE: pad 2's
	vpad_set(0x2D, p); vpad_set(0x1E, p); vpad_set(0x80 | 0x3A, p);		// T, 2: port 1's still, so pad 2; CONTROL D: port 2's, pad 1
	CHECK(p[1].dev == 1 && p[1].sp == 6 && p[0].dev == 2 && p[0].sp == 0 && vpad_irq.dec[0] == TB && vpad_irq.dec[1] == CX);
	const int16_t n[4] = {128, -3, -64, 0};								// port 1's x, port 2's x, port 1's y, port 2's
	memcpy(in, idle, RAW_REGS); swapped(in, n); CHECK(p[1].dx == 2 && p[1].dy == -1 && p[0].dx == -3 && p[0].dy == 0);
	vpad_set(0xFE, p);
	memcpy(in, idle, RAW_REGS); swapped(in, n); CHECK(p[0].dev == 1 && p[1].dev == 2 && !p[0].dx && !p[0].dy && !p[1].dx);	// no count twice
	vpad_set(0xFF, p); CHECK(p[0].sw == 0 && p[1].sw == 0);				// no key ($FF: A's low bits, not S's)
}

// A trak-ball in a menu's session (VPAD_MENU: the music player's), its lines once a field: it shows itself. In a game's they go through as they are (the user's CX22
// plays Centipede that way on the 5200, 2026-12-26). The ball: an axis's motion line a square wave, its direction's latched as that
// rises (1 right, down). From its first roll left or up the pad has the roll's way and no other, held while it rolls, let go within seven fields after. A stick, whatever it
// does, stays one; so does a port with paddles (their buttons are the left and right lines, both down at times); a stick plugged in after a ball is one after an up or a left
static uint8_t ball(double pos[2], double vx, double vy)		// a field of it at vx, vy counts: port 1's lines, port 2's up
{
	static uint8_t l = 0xFF;
	for (int s = 0; s < 262; s++)
		for (int a = 0; a < 2; a++) {
			double v = a ? vy : vx;
			int hi = (long)((pos[a] += v / 262) * 2 + 1e6) & 1, b = 2 * a;
			if (hi && !(l >> (b + 1) & 1)) l = (l & ~(1 << b)) | (v > 0) << b;
			l = (l & ~(2 << b)) | hi << (b + 1);
		}
	return l;
}
static uint8_t look(uint8_t porta) { memcpy(in + 1, idle + 1, RAW_REGS - 1), in[RAW_PORTA] = porta, vpad_scan(in, n0, p); return p[0].b >> 4; }
static void ball_cases(void)
{
	static const struct { int8_t x, y; uint8_t b; } way[] = {{-1, 0, 4}, {1, 0, 8}, {0, -1, 1}, {0, 1, 2}, {-1, -1, 5}, {1, 1, 10}};
	// (a hand's: 0.75 to 1.25 of each. One held to the count beats with the fields)
	static const double speed[] = {0.4, 0.9, 1.7, 3.3, 7.1, 14.3, 31.7};		// counts a field
	double pos[2] = {0.3, 0.2};
	int bad = 0;
	memset(p, 0, sizeof p), vpad_irq.dec[0] = 0;
	for (int t = 0; t < 2000; t++) { uint8_t l = ball(pos, t / 100 % 5 - 2.3, t / 70 % 7 - 3.1); bad += look(l) != (~l & 15) || p[0].dx || p[0].dy || vpad_irq.dec[0]; }
	CHECK(!bad);
	for (unsigned s = 0; s < sizeof speed / sizeof *speed; s++) {
		memset(p, 0, sizeof p), p[0].was = VPAD_MENU;
		for (int t = 0; t < 40; t++) look(ball(pos, -speed[s], -speed[s]));
		for (unsigned w = 0; w < sizeof way / sizeof *way; w++) {
			int wrong = 0, down = 0, late = 0;
			for (int t = 0; t < 10; t++) look(ball(pos, 0, 0));
			for (int t = 0; t < 120; t++) { double v = speed[s] * (.75 + t / 240.); uint8_t b = look(ball(pos, way[w].x * v, way[w].y * v)); wrong += t > 5 && b & ~way[w].b, down += t > 5 && b == way[w].b; }
			for (int t = 0; t < 30; t++) { uint8_t b = look(ball(pos, 0, 0)); late += t > 6 && b; }
			CHECK(!wrong && down > 80 && !late);		// (the least where the speed passes a count a field)
			if (wrong || down <= 80 || late) printf("  speed %.1f way %d: %d wrong, %d of 114 down, %d late\n", speed[s], way[w].b, wrong, down, late);
		}
	}
	for (int t = 0; t < 4; t++) look(0xFF);
	look(0xFE), look(0xFF), look(0xFE), look(0xFF);			// (a stick again: up, twice)
	for (int t = 0; t < 200000; t++) {
		static const uint8_t d[9] = {15, 14, 13, 11, 7, 10, 6, 9, 5};
		uint8_t l = d[rand() % 9];
		for (int k = rand() % 4; k >= 0; k--) bad += look(0xF0 | l) != (l ^ 15);
	}
	CHECK(bad == 0);
	memset(p, 0, sizeof p), p[0].was = VPAD_MENU;
	for (int t = 0; t < 1000; t++) { uint8_t l = rand() & 0x0C; memcpy(in, idle, RAW_REGS), in[RAW_PORTA] = 0xF3 | l, in[RAW_POT0] = 90; vpad_scan(in, n0, p); bad += p[0].b >> 4 != (l ^ 12); }
	CHECK(bad == 0);
	CHECK(sizeof(vpad_t) == 14);
}

int main(void)
{
	ball_cases();
	pad_cases();
	key_cases();
	pair_cases();
	joy_cases();
	core_cases();
	gb_cases();
	enc_cases();
	scan_cases();
	set_cases();
	swap_cases();
	printf("test_vpad: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
