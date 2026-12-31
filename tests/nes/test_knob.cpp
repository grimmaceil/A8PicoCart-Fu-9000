// Arkanoid's knob from Atari paddles (nes/nes.c: frame, paddle, $4016 and $4017; nes_map's NES_KNOB), through the real core: a program that
// strobes and reads both ports eight times a frame, in a file made up to have the game's CRC-32 (its last four bytes). NESdev's Arkanoid controller page: the
// knob's eight bits, the highest first, inverted, its button not. The NES's: $4017 bits 4 and 3, Arkanoid's $62 (left) to $F2 (its ship's last place; the knob turns on to $102); the
// Famicom's: $4017 bit 1 and $4016 bit 1, a second one chained on it $4017 bits 4 and 3; Arkanoid II's from $4D to $F2. The paddles: a port's two pots (228 all the
// way left, 1 right), their buttons its stick's left and right. Usage: test_knob [ARKANOID.NES] (the user's game: its own Vaus, end to end, both players)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nes/nes.h"

void nes_line(int, const uint16_t *) {}
void nes_line2(int, const uint16_t *) {}
void nes_sound(int) {}

static int bad, cases;
#define CHECK(c, ...) do { cases++; if (!(c)) { bad++; printf("FAIL test_knob: " __VA_ARGS__); putchar('\n'); } } while (0)

static uint8_t *img;
static uint16_t list[NES_SECTORS];
static long f;
static void (*step)(uint8_t pad[2]);	// a frame: what the last one's pads gave, then this one's
static int stop;
int nes_frame(uint8_t pad[2], int) { pad[0] = pad[1] = 0; step(pad); f++; return stop; }
static void start(unsigned len)
{
	for (unsigned k = 0; k < (len + 511) / 512; k++) list[k] = k;
	memset(nes_pot, 228, 4);
	f = stop = 0;
	if (nes_check(img, len) || nes_start(img, list, (uintptr_t)img))
		puts("test_knob: the file refused"), exit(1);
	nes_main();
}

static uint32_t crc(uint32_t c, const uint8_t *p, unsigned n)
{
	while (n--) {
		c ^= *p++;
		for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320 & -(c & 1));
	}
	return c;
}
static void run(int m, uint32_t want, void (*s)(uint8_t *))		// mapper m, a file of the CRC want
{
	static const uint8_t code[] = {0x78, 0xA9, 0x80, 0x8D, 0x00, 0x20, 0x4C, 0x06, 0xC0, 0xA2, 1, 0x8E, 0x16, 0x40, 0xCA, 0x8E, 0x16, 0x40,	// SEI, the NMI on, JMP to itself; the NMI ($C009): strobe
		0xAD, 0x16, 0x40, 0x9D, 0x00, 0x02, 0xAD, 0x17, 0x40, 0x9D, 0x08, 0x02, 0xE8, 0xE0, 8, 0xD0, 0xEF, 0x40};	// eight of each to $200, $208. (Not by $2002 in a loop: that misses a blank now and then, on the chip too)
	unsigned len = 16 + 49152;
	memset(img, 0xEA, len), memcpy(img, "NES\x1A\2\2", 6), img[6] = m << 4, img[7] = m & 0xF0, memset(img + 8, 0, 8);
	memcpy(img + 16 + 16384, code, sizeof code), memcpy(img + 16 + 32768 - 6, "\x09\xC0\x00\xC0", 4);
	uint32_t t = ~want, w;
	for (int k = 0; k < 32; k++) t = t >> 31 ? (t ^ 0xEDB88320) << 1 | 1 : t << 1;	// back over the four bytes
	w = t ^ crc(~0u, img + 16, len - 20), memcpy(img + len - 4, &w, 4);
	step = s, start(len);
}
static int bits(int a, int b)			// port a's (0 $4016, 1 $4017) bit b, the eight reads, the first the highest
{
	int v = 0;
	for (int i = 0; i < 8; i++) v = v << 1 | (nes_ram[0x200 + 8 * a + i] >> b & 1);
	return v;
}
static void pots(int a, int b, int c, int d) { nes_pot[0] = a, nes_pot[1] = b, nes_pot[2] = c, nes_pot[3] = d; }

// each line four frames, its reads looked at in the last
static const struct { uint8_t pot[4], pad[2], turn; int16_t knob, fire, knob1, fire1; const char *what; } t[] = {	// ($4017 bits 4, 3, 1, $4016 bit 1; the NES's: 4 and 3 alone)
	{{228, 228, 228, 228}, {0x41, 0x80}, 0, 0, 0, 0, 0, "no paddle: the pads alone"},
	{{1, 228, 1, 1}, {0x41, 0x80}, 0, 0, 0, 0, 0, "a Joy2B+ in each port: the pads alone"},
	{{100, 228, 228, 228}, {0, 0}, 0, 0x4C, 0, 0x4C, 0, "port 1's paddles"},		// $62 + 128 * 144 / 227 = $B3
	{{228, 228, 228, 228}, {0, 0}, 0, 0x9D, 0, 0x9D, 0, "all the way left"},
	{{1, 228, 228, 228}, {0x40, 0}, 0, 0x0D, 0xFF, 0x0D, 0xFF, "all the way right, its button"},
	{{1, 100, 228, 228}, {0x80, 0}, 0, 0x0D, 0, 0x0D, 0, "the other paddle's button and place: not player 1's"},
	{{1, 100, 228, 228}, {0x80, 0}, 1, 0x4C, 0xFF, 0, 0, "player 2's turn: the port's second paddle"},
	{{1, 100, 228, 228}, {0x48, 0}, 1, 0x4C, 0, 0, 0, "... and its button alone; START"},
	{{228, 228, 100, 50}, {0, 0x40}, 0, 0x4C, 0xFF, 0, 0, "port 2's paddles"},
	{{228, 228, 100, 100}, {0, 0x80}, 1, 0x4C, 0xFF, 0, 0, "... player 2's"},
};
static void nes(uint8_t *pad)
{
	int i = f / 4, k = f % 4;
	if (i == sizeof t / sizeof *t) { stop = 1; return; }
	if (k == 3) {
		uint8_t p0 = 0, p1 = 0;
		for (int b = 0; b < 8; b++) p0 |= (bits(0, 0) >> (7 - b) & 1) << b, p1 |= (bits(1, 0) >> (7 - b) & 1) << b;
		CHECK(bits(1, 4) == t[i].knob && bits(1, 3) == t[i].fire && !bits(1, 1) && !bits(0, 1), "%s: knob $%02X, button $%02X (want $%02X, $%02X)", t[i].what,
			bits(1, 4), bits(1, 3), t[i].knob, t[i].fire);
		CHECK(p0 == (t[i].pad[0] & (i < 2 ? 0xFF : 0x0F)) && p1 == (t[i].pad[1] & (i < 2 ? 0xFF : 0x0F)), "%s: the pads $%02X $%02X", t[i].what, p0, p1);
	}
	memcpy(nes_pot, t[i].pot, 4), memcpy(pad, t[i].pad, 2), nes_ram[0x19] = t[i].turn;
}
// the whole turn, a count a frame: the place a count or none further each, from $62, or for Arkanoid II $4D, to $F2
static int from, last;
enum { to = 0xF2 };
static void turn(uint8_t *)
{
	if (f > 3) {
		int p = ~bits(1, nes_f & NES_KNOB ? 4 : 1) & 0xFF;
		if (f == 4) CHECK(p <= from + 2, "the turn starts at $%02X (want $%02X)", p, from);
		else if (p - last < 0 || p - last > 1) CHECK(0, "at pot %ld the place goes from $%02X to $%02X", 230 - f, last, p);
		if (f == 230) { CHECK(p == to, "the turn ends at $%02X (want $%02X)", p, to); stop = 1; }
		last = p;
	}
	pots(f < 2 ? 227 : f > 228 ? 1 : 229 - f, 228, 228, 228);
}
static void once(uint8_t *)				// a Joy2B+'s button let go while the pots are read: one frame between
{
	if (f == 5) { CHECK(!bits(1, 4), "one reading between: a knob, $%02X", bits(1, 4)); stop = 1; }
	pots(f == 2 ? 90 : f > 2 ? 1 : 228, 228, 228, 228);
}
static void other(uint8_t *pad)			// any other game: nothing
{
	if (f == 6) { CHECK(!bits(1, 4) && !bits(1, 3) && !bits(1, 1) && !bits(0, 1) && bits(0, 0) == 0x02, "another game sees the knob"); stop = 1; }
	pots(100, 100, 100, 100), pad[0] = 0x40;
}
static void fc(uint8_t *pad)			// the Famicom's: both paddles at once, each its own knob, no turn
{
	int a = from == 0x62 ? 0x4C : 0x55, b = from == 0x62 ? 0x2D : 0x31;		// ($4D + 128 * 165 / 227 = $AA; 178: $D2, $CE)
	if (f == 5) CHECK(bits(1, 1) == a && !bits(0, 1) && bits(1, 4) == b && bits(1, 3) == 0xFF && !bits(0, 0), "the Famicom's: $%02X, button $%02X; the second $%02X, $%02X",
		bits(1, 1), bits(0, 1), bits(1, 4), bits(1, 3));
	if (f == 9) { CHECK(bits(1, 1) == a && bits(0, 1) == 0xFF && !bits(1, 3), "the Famicom's first button"); stop = 1; }
	pots(100, 50, 228, 228), pad[0] = f < 5 ? 0x80 : 0x40, nes_ram[0x19] = 1;
}

// the game itself, two players: its Vaus at $011A ($10 left to $A0), $19 whose turn: player 1's by paddle A, then, its balls let fall, player 2's by paddle B
static void game(uint8_t *pad)
{
	static const uint8_t p[] = {114, 1, 228, 60, 180}, x[] = {0x58, 0xA0, 0x10, 0x7A, 0x2E};
	static long at;
	pots(228, 228, 228, 228);
	if (f < 10) pots(100, 100, 228, 228);
	pad[0] = f >= 200 && f < 210 ? 0x04 : f >= 300 && f < 310 ? 0x08 : 0;		// Select: two players; Start
	if (f == 1000 || (!at && f > 1200 && nes_ram[0x19] == 1)) at = f + (f == 1000 ? 0 : 300);
	int g = f - at, i = g / 20, two = f >= 1200;
	if (at && g >= 0 && i < 5) {
		nes_pot[two] = p[i];
		if (g % 20 == 19) CHECK(nes_ram[0x19] == two && abs(nes_ram[0x11A] - x[i]) <= 1, "Arkanoid: player %d's turn, player %d's paddle at %d, the Vaus at $%02X (want $%02X)", nes_ram[0x19] + 1,
			two + 1, p[i], nes_ram[0x11A], x[i]);
	} else if (f == 1200)
		at = 0;
	else if (at && i == 5 && two)
		stop = 1;
	if (f == 9000) { CHECK(0, "Arkanoid: player 2's turn never came"); stop = 1; }
}

int main(int argc, char **argv)
{
	img = (uint8_t *)calloc(1, 1 << 20);
	run(3, 0x32FB0583, nes);
	from = 0x62, run(3, 0x32FB0583, turn), run(3, 0xD89E5A67, turn);
	run(3, 0x32FB0583, once), run(3, 0x12345678, other), run(66, 0x32FB0583, other);
	run(3, 0xD89E5A67, fc);
	from = 0x4D, run(152, 0x0F141525, turn), run(152, 0x0F141525, fc);
	FILE *h = argc > 1 ? fopen(argv[1], "rb") : NULL;
	if (h)
		step = game, start(fread(img, 1, 1 << 20, h));
	printf("test_knob: %s (%d cases%s)\n", bad ? "FAIL" : "PASS", cases, h ? ", the game's own Vaus" : "; SKIP the game's own");
	return bad != 0;
}
