/**
 * The Atari's paddles as the Master System's (HPD-200): a made-up program asks both ports as Sega's own routine does, the one in all seven games
 * that take a paddle: $3F = $DD, a wait, the place's low half; $3F = $FD, a wait, its high half; TR (button 2) follows TH. Not asked, a paddle in the
 * Atari's port 1 shows the halves in turn, as the real one does by its own clock (Super Racing finds it so). Every count of the pot; either
 * port of the Atari's, the first paddle player 1's, the second player 2's; their buttons; a stick in the other port; no paddle: the pads as they were.
 * test_pdl [FOLDER]: the user's games, by name (GAMES): each finds the paddle and has its place, all the way (SKIP without them).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sms/sms.h"

enum { UP = 16, DOWN = 32, LEFT = 64, RIGHT = 128 };		// (nes_frame's order: A B Select Start, then these)
static uint8_t heap[CV_HEAP] __attribute__((aligned(8))), ram[SMS_RAM] __attribute__((aligned(8)));
static uint8_t rom[1 << 18] __attribute__((aligned(4)));
static uint16_t list[NES_SECTORS];
static const uint8_t *const mem = ((sms_t *)heap)->ram;		// $C000
static int fr, fails, cases;
static int (*step)(uint8_t *pad);
#define CHECK(c, ...) do { cases++; if (!(c)) { if (fails++ < 20) printf("FAIL " __VA_ARGS__), putchar('\n'); } } while (0)

void nes_line(int y, const uint16_t *px) { (void)y, (void)px; }
void nes_line2(int y, const uint16_t *px) { (void)y, (void)px; }
void nes_sound(int raw) { (void)raw; }
int nes_frame(uint8_t pad[2], int drawn) { (void)drawn; pad[0] = pad[1] = 0; return fr++, step(pad); }

static void pots(int a, int b, int c, int d) { nes_pot[0] = a, nes_pot[1] = b, nes_pot[2] = c, nes_pot[3] = d; }
static int place(int pot) { return (228 - pot) * 255 / 228; }		// 0 all the way left (228), 255 right
static void run(uint32_t size, int (*f)(uint8_t *))
{
	for (int i = 0; i < NES_SECTORS; i++) list[i] = i;
	const char *e = sms_open(heap, ram, list, (uintptr_t)rom, size);
	if (e) printf("FAIL %s\n", e), exit(1);
	pots(228, 228, 228, 228), fr = 0, step = f, sms_main();		// (as ns_open leaves them)
}

static const uint8_t prog[] = {0xF3, 0x31, 0xF0, 0xDF, 0x21, 0x01, 0xC0,
	0x3E, 0xDD, 0xD3, 0x3F, 0x06, 0x37, 0x10, 0xFE, 0xDB, 0xDC, 0x77, 0x23, 0xDB, 0xDD, 0x77, 0x23,		// $C001, 2
	0x3E, 0xFD, 0xD3, 0x3F, 0x06, 0x0D, 0x10, 0xFE, 0xDB, 0xDC, 0x77, 0x23, 0xDB, 0xDD, 0x77, 0x23,		// $C003, 4
	0x3E, 0xFF, 0xD3, 0x3F, 0xDB, 0xDC, 0x77, 0x23, 0xDB, 0xDD, 0x77, 0x23,		// $C005, 6
	0x06, 0x0F, 0x10, 0xFE, 0xDB, 0xDC, 0x77, 0x23, 0xDB, 0xDD, 0x77, 0x23, 0x18, 0xC3};		// $C007, 8: a line later
// what a port's six pins were in the pass's read r (0 TH low, 1 high, 2 let go, 3 a line after it), and its place
static int pins(int p, int r) { const uint8_t *m = mem + 1 + 2 * r; return (p ? m[0] >> 6 | m[1] << 2 : m[0]) & 0x3F; }
static int got(int p) { return (pins(p, 0) & 15) | (pins(p, 1) & 15) << 4; }

// a step holds its inputs for four frames (two running make a paddle; the program's pass; the frame after), then it is looked at
static int q, turns;		// the paddles' port, 0 or 1; the passes whose two reads a line apart found TR the other way
static int sweep(uint8_t *pad)
{
	int k = (fr - 9) / 4, a = k + 1, b = 228 - k, f = k & 3;		// k 0-226: every count but an empty plug's; f: the buttons
	if (k > 226 || fr < 9)
		return k > 226;
	q ? pots(228, 228, a, b) : pots(a, b, 228, 228);
	pad[q] = (f & 1 ? LEFT : 0) | (f & 2 ? RIGHT : 0), pad[!q] = q && k & 4 ? UP | RIGHT : 0;
	if (fr % 4 || a < 8 || b < 8 || a > 227 || b > 227)
		return 0;
	CHECK(got(0) == place(a) && got(1) == place(b), "port %d, pots %d %d: places %d %d, want %d %d", q + 1, a, b, got(0), got(1), place(a), place(b));
	for (int p = 0; p < 2; p++) {
		CHECK(!(pins(p, 0) & 32) && pins(p, 1) & 32, "port %d, player %d: TR isn't TH", q + 1, p + 1);
		for (int r = 0; r < 4; r++)
			CHECK((~pins(p, r) >> 4 & 1) == (f >> p & 1), "port %d, player %d, read %d: the button", q + 1, p + 1, r);
	}
	for (int r = 2; r < 4; r++) {
		int w = q ? (k & 4 ? 0x26 : 0x2F) : pins(0, r) & 32 ? 32 | place(a) >> 4 : place(a) & 15;
		CHECK((pins(0, r) & 0x2F) == w && (pins(1, r) & 0x2F) == 0x2F, "port %d, not asked: the pins %02X %02X, want %02X 2F", q + 1, pins(0, r) & 0x2F, pins(1, r) & 0x2F, w);
	}
	turns += (pins(0, 2) ^ pins(0, 3)) >> 5 & 1;
	return 0;
}
// no paddle, or a pot for one frame alone (a Joy2B+'s button let go): the pads in all three reads
static int pads(uint8_t *pad)
{
	int k = (fr - 9) / 4;
	if (k > 255 || fr < 9)
		return k > 255;
	int one = fr % 4 == 1 && k & 1;
	pots(one ? 100 : 228, 228, 228, one ? 100 : 1);
	pad[0] = (k & 15) << 4 | (k >> 4 & 3), pad[1] = (~k & 15) << 4 | (k >> 6 & 3);
	for (int p = 0; p < 2 && !(fr % 4); p++) {
		int w = ~(pad[p] >> 4 | (pad[p] & 3) << 4) & 0x3F;
		for (int r = 0; r < 4; r++)
			CHECK(pins(p, r) == w, "no paddle: player %d's pins %02X in read %d, want %02X", p + 1, pins(p, r), r, w);
	}
	return 0;
}

// the user's games: where each keeps its place (the mean of the last one and the new: so four frames and more), its second player's
static const struct { const char *name; uint16_t at, at2; } games[] = {{"woody", 0x12, 0}, {"galac", 0x243, 0x443}, {"megumi", 0x45, 0}, {"bmx", 0x22, 0},
	{"outrun", 0x106, 0}, {"outrun3d", 0x16, 0}, {"racing", 0x10B, 0}};
static int g, seen, seen2;
static int play(uint8_t *pad)
{
	static const uint8_t at[4] = {228 - 20, 114, 20, 160};
	int k = fr / 30, a = at[k & 3], b = at[(k + 1) & 3];
	fr < 4 ? pots(228, 228, 228, 228) : pots(a, b, 228, 228);		// (the cart's first two fields are made before the Atari's first inputs, the scan is a field older)
	pad[0] = fr % 90 < 4 ? LEFT : 0;			// (the paddle's button: the title, the start)
	if (fr % 30 == 29)
		seen += abs(mem[games[g].at] - place(a)) < 3, seen2 += games[g].at2 && abs(mem[games[g].at2] - place(b)) < 3;
	return fr >= 6000;
}

int main(int c, char **v)
{
	memcpy(rom, prog, sizeof prog);
	for (q = 0; q < 2; q++) {
		turns = 0, run(32768, sweep);
		CHECK(q ? !turns : turns > 180, "port %d, not asked: TR turned in %d of 220", q + 1, turns);
	}
	run(32768, pads);			// (after a session with paddles: they are forgotten)
	for (g = 0; c > 1 && *v[1] && g < 7; g++) {
		char path[512];
		snprintf(path, sizeof path, "%s/%s.sms", v[1], games[g].name);
		FILE *f = fopen(path, "rb");
		if (!f) { printf("SKIP test_pdl's %s: not in SMS_PADDLE\n", games[g].name); continue; }
		uint32_t n = fread(rom, 1, sizeof rom, f);
		fclose(f), seen = seen2 = 0, run(n, play);
		CHECK(seen > 10 && (!games[g].at2 || seen2 > 5), "%s: its place is the paddle's in %d of 200 looks, player 2's in %d", games[g].name, seen, seen2);
		if (getenv("V")) printf("%s: %d, %d of 200\n", games[g].name, seen, seen2);
	}
	if (c < 2 || !*v[1]) puts("SKIP test_pdl's games: set SMS_PADDLE");
	printf("test_pdl: %s (%d of %d cases failed)\n", fails ? "FAIL" : "PASS", fails, cases);
	return fails != 0;
}
