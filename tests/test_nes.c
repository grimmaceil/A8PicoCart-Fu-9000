// Host tests for nes_video.c, the NES cartridge's pure C side: the grey
// table, the display list one to one (nes_dlist: NTSC's and PAL's byte for
// byte, InfoNES's lines; NES_AT, a NES line's place in its view), the HIP packer
// (NES columns 8-247 to field A's 80 GTIA 9 pixels and field B's 80 GTIA 10
// codes, against the rule written out here and, on 200,000 random lines,
// the packer before Task B3's word packer; the aspect view's, 256 columns to 128,
// against its own rule; the narrow view's, key X, against the picture study's
// model), the sound level and its high-pass's two corners (key H), the iNES check
// (the boards and their sizes), the boards (Tasks D3-D5: mappers 0, 1, 2, 3,
// 4, 7, 66 against a model of their wiring, random writes, after each every CPU
// address of the program's flat view and every tile and PPU address below
// $2000 of the graphics view, ROM words and RAM words; MMC1's serial port,
// its resets, modes and read-modify-writes; MMC3's scan line counter and its
// IRQ line, frame by frame), and the
// NES player's image (nplayer.h) beside the video player's (its window part:
// the list's room zeros, then vplayer's start and loader; the record's
// pointers, Task E3). The pads: test_vpad.c.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nes_video.h"
#include "video.h"
#include "vplayer.h"
#include "nplayer.h"
#include "vpad.h"
#include "nes/boards.h"

static int failures, cases;
#define CHECK(c) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t px[256] __attribute__((aligned(4)));	// (nes_pack reads words: its line buffers are 4-aligned)
static uint8_t a[40], b[40];
static void fill(uint16_t *p, uint16_t v) { for (int i = 0; i < 256; i++) p[i] = v; }

// the packer's rule, straight: A pixel i the rounded mean of px[8+3i .. +2]; B pixel i px[9+3i .. +3] weighted
// 1,2,2,1 (half a colour clock right), rounded, its code (lum + 1) >> 1 up to 7; high nibble left; bit 15 not looked at
static void pack_ref(const uint16_t *p, uint8_t *ra, uint8_t *rb)
{
	memset(ra, 0, 40);
	memset(rb, 0, 40);
	for (int i = 0; i < 80; i++) {
		const uint16_t *q = p + 8 + 3 * i;
		int A = ((q[0] & 15) + (q[1] & 15) + (q[2] & 15) + 1) / 3;
		int L = ((q[1] & 15) + 2 * (q[2] & 15) + 2 * (q[3] & 15) + (q[4] & 15) + 3) / 6, c = (L + 1) >> 1;
		if (c > 7) c = 7;
		ra[i >> 1] |= A << (i & 1 ? 0 : 4);
		rb[i >> 1] |= c << (i & 1 ? 0 : 4);
	}
}

// nes_pack before Task B3 (v0.0.10's, word for word: one loop, a pixel a load): the word packer must give its bytes
static void pack_old(const uint16_t px[256], uint8_t a[40], uint8_t b[40])
{
	const uint16_t *p = px + NES_X0;
	unsigned p0 = p[0] & 15, p1 = p[1] & 15;
	for (int j = 0; j < 40; j++, p += 6) {
		unsigned p2 = p[2] & 15, p3 = p[3] & 15, p4 = p[4] & 15, p5 = p[5] & 15, p6 = p[6] & 15, p7 = p[7] & 15;
		unsigned h = (p1 + 2 * (p2 + p3) + p4 + 9) * 171 >> 11, l = (p4 + 2 * (p5 + p6) + p7 + 9) * 171 >> 11;
		a[j] = ((p0 + p1 + p2 + 1) * 171 >> 9) << 4 | (p3 + p4 + p5 + 1) * 171 >> 9;
		b[j] = (h - (h >> 3)) << 4 | (l - (l >> 3));	// 8 (a white run) -> 7
		p0 = p6;
		p1 = p7;
	}
}

// the aspect view's packer's rule (nes_pack2), straight: all 256 columns, two to a colour clock, 128 of the 160, in the middle: A pixel i
// (clocks 16 + 2i, 17 + 2i) the rounded mean of columns 4i to 4i + 3, B pixel i a clock on, of 4i + 2 to 4i + 5, its code as nes_pack's;
// B's -1 and 63 have half of theirs in the black beside the picture
static void pack2_ref(const uint16_t *p, uint8_t *ra, uint8_t *rb)
{
	memset(ra, 0, 40);
	memset(rb, 0, 40);
	for (int i = -1; i < 64; i++) {
		int A = 2, B = 2, at = 8 + i, up = at & 1 ? 0 : 4;
		for (int x = 4 * i; x < 4 * i + 4; x++)
			A += x < 0 ? 0 : p[x] & 15, B += x + 2 < 0 || x + 2 > 255 ? 0 : p[x + 2] & 15;
		int c = (B / 4 + 1) / 2;
		ra[at >> 1] |= A / 4 << up;
		rb[at >> 1] |= (c > 7 ? 7 : c) << up;
	}
}

// the narrow view's rule (nes_pack3; the picture study's model, hip.py's narrow(), a pixel at a time): each field one colour clock wide at
// its pixel's middle: A pixel i = (p0 + 4 p1 + p2 + 3) / 6 of px[8+3i .. +2], B pixel i's code = (p2 + p3 + 2) >> 2 of px[10+3i], px[11+3i],
// 8 -> 7; high nibble left; bits 4-15 not looked at
static void pack3_ref(const uint16_t *p, uint8_t *ra, uint8_t *rb)
{
	memset(ra, 0, 40);
	memset(rb, 0, 40);
	for (int i = 0; i < 80; i++) {
		const uint16_t *q = p + 8 + 3 * i;
		int A = ((q[0] & 15) + 4 * (q[1] & 15) + (q[2] & 15) + 3) / 6, c = ((q[2] & 15) + (q[3] & 15) + 2) >> 2;
		ra[i >> 1] |= A << (i & 1 ? 0 : 4);
		rb[i >> 1] |= (c - (c >> 3)) << (i & 1 ? 0 : 4);
	}
}

// nes_grey: 0-15, white ($20, $30) 15, the blacks 0; $00 a grey, not 0 (InfoNES_RefreshPalTable takes an entry
// of 0 for one the game has not written)
static void grey_cases(void)
{
	int bad = 0;
	for (int i = 0; i < 64; i++) bad += nes_grey[i] > 15 || ((i & 15) >= 14 && nes_grey[i] != 0);
	CHECK(bad == 0);
	CHECK(nes_grey[0x20] == 15 && nes_grey[0x30] == 15 && nes_grey[0x0D] == 0 && nes_grey[0x0F] == 0 && nes_grey[0x1D] == 0);
	CHECK(nes_grey[0x00] > 0 && nes_grey[0x00] < nes_grey[0x10] && nes_grey[0x10] < nes_grey[0x20]);
}

// nes_dlist (nes_video.c): the machine's display list (Task P2), written out here as the design's table has it: NTSC
// one instruction of 8 blank lines ($70), then NES 8-231 on scan lines 16-239; PAL NES 0-238 on 8-246; mode F a line,
// an LMS ($4F) at the first line, at NES 102 ($B000: no 4K run crosses it) and NES 192 (the bottom view's $B6B8, scan
// line 200), the JVB ($41) to $BE10 on scan line 240 / 247 (not a mode F line: HRM 4.6); 234 / 248 bytes from $BE10,
// in one 1K block; InfoNES's lines set to match. NES_AT: lines 0-101 from $A000, 102-191 from $B000, 192-238 from
// $B6B8, each line inside one 4K run and its part (the top's below $BE10, the bottom's from its block's start)
static void dlist_cases(void)
{
	static const uint8_t ntsc[][4] = {{0, 0x70}, {1, 0x4F, 0x40, 0xA1}, {97, 0x4F, 0x00, 0xB0}, {189, 0x4F, 0xB8, 0xB6}, {231, 0x41, 0x10, 0xBE}};
	static const uint8_t pal[][4] = {{0, 0x4F, 0x00, 0xA0}, {104, 0x4F, 0x00, 0xB0}, {196, 0x4F, 0xB8, 0xB6}, {245, 0x41, 0x10, 0xBE}};
	uint8_t d[NES_DL_MAX];
	for (int p = 0; p < 2; p++) {
		int n = nes_dlist(d, p), k = p ? 4 : 5, bad = 0, lines = 0, at = 0, sl = 8;
		const uint8_t (*t)[4] = p ? pal : ntsc;
		CHECK(n == (p ? 248 : 234) && n <= NES_DL_MAX && (0xBE10 >> 10) == ((0xBE10 + n - 1) >> 10));
		CHECK(nes_y0 == (p ? 0 : 8) && nes_ny == (p ? 239 : 224));
		for (int i = 0; i < k; i++)		// the table's bytes
			bad += d[t[i][0]] != t[i][1] || (t[i][1] != 0x70 && (d[t[i][0] + 1] != t[i][2] || d[t[i][0] + 2] != t[i][3]));
		while (at < n && d[at] != 0x41) {		// the list walked as ANTIC walks it: scan lines from 8
			uint8_t ins = d[at];
			if (ins == 0x70) { sl += 8; at++; continue; }
			int y = sl - 8;		// (NES line y on scan line y + 8: mode F, an LMS at the three, to NES_AT's place)
			bad += (ins & 0xBF) != 0x0F || (ins == 0x4F) != (y == nes_y0 || y == 102 || y == 192)
				|| (ins == 0x4F && (d[at + 1] | d[at + 2] << 8) != 0xA000 + NES_AT(y));
			at += ins == 0x4F ? 3 : 1;
			lines++, sl++;
		}
		bad += lines != nes_ny || sl != (p ? 247 : 240) || at != n - 3;
		CHECK(bad == 0);
	}
	CHECK(NES_AT(0) == 0 && NES_AT(8) == 0x140 && NES_AT(101) == 0xFC8 && NES_AT(102) == 0x1000 && NES_AT(191) == 0x1DE8
		&& NES_AT(192) == NES_BOT_AT && NES_BOT_AT == 0x16B8 && NES_AT(238) == 0x1DE8 && NES_BOT_SIZE == 2376 && NES_DL_AT == 0x1E10);
	int bad = 0;
	for (int y = 0; y < 239; y++) {
		int a = NES_AT(y), lo = y < 102 ? 0 : y < 192 ? 0x1000 : NES_BOT_AT;
		bad += a < lo || a + 40 > (y < 102 ? 0x1000 : NES_DL_AT) || (a >> 12) != ((a + 39) >> 12) || (y && y != 102 && y != 192 && a != NES_AT(y - 1) + 40);
	}
	CHECK(bad == 0);
}

static void pack_cases(void)
{
	// flat: every pixel luminance L -> A all (L << 4 | L); B all (c << 4 | c), c = (L + 1) >> 1 capped at 7
	for (int L = 0; L < 16; L++) {
		fill(px, L);
		nes_pack(px, a, b);
		int c = (L + 1) >> 1;
		if (c > 7) c = 7;
		for (int i = 0; i < 40; i++) CHECK(a[i] == (L << 4 | L) && b[i] == (c << 4 | c));
	}
	fill(px, 0x8000 | 9); nes_pack(px, a, b); CHECK(a[0] == 0x99);		// bit 15 (the backdrop mark) is ignored
	// geometry: B pixel 0 reads px[9..12] = 15, 15, 0, 0: (15 + 30 + 3) / 6 = 8, code 4
	fill(px, 0); px[8] = px[9] = px[10] = 15; nes_pack(px, a, b); CHECK(a[0] == 0xF0); CHECK((b[0] >> 4) == 4);
	fill(px, 0); px[7] = 15; nes_pack(px, a, b); CHECK(a[0] == 0 && b[0] == 0);		// column 7 is not shown
	fill(px, 0); px[248] = 15; nes_pack(px, a, b); CHECK(a[39] == 0);				// A stops at column 247
	// 200,000 random lines (the backdrop mark at random too) against the rule and the packer before Task B3: every sum
	// of either weighting met; a third of the lines every bit at random (the masks' work)
	uint8_t ra[40], rb[40], oa[40], ob[40];
	int bad = 0, old = 0;
	srand(1);
	for (int n = 0; n < 200000; n++) {
		for (int i = 0; i < 256; i++) px[i] = n % 3 == 2 ? rand() & 0xFFFF : (rand() & 0x8000) | (n & 1 ? rand() & 15 : 12 + (rand() & 3));
		nes_pack(px, a, b);
		pack_ref(px, ra, rb);
		pack_old(px, oa, ob);
		bad += memcmp(a, ra, 40) != 0 || memcmp(b, rb, 40) != 0;
		old += memcmp(a, oa, 40) != 0 || memcmp(b, ob, 40) != 0;
	}
	CHECK(bad == 0);
	CHECK(old == 0);
}

// the aspect view's packer (nes_pack2) against its rule: a flat line of each luminance, black beside it; a column alone at the picture's
// edges: every one of the 256 shows; every two luminances with their step at every column, the edges' too; 200,000 random lines, a
// third every bit at random (the backdrop mark and the bits above it not looked at)
static void pack2_cases(void)
{
	uint8_t ra[40], rb[40];
	int bad = 0;
#define PACK2() (nes_pack2(px, a, b), pack2_ref(px, ra, rb), memcmp(a, ra, 40) || memcmp(b, rb, 40))
	for (int L = 0; L < 16; L++) {
		fill(px, L);
		bad += PACK2();
		int c = L == 15 ? 7 : (L + 1) >> 1;
		for (int i = 0; i < 40; i++) CHECK(a[i] == (i > 3 && i < 36 ? L * 17 : 0) && (i == 3 || i == 35 || b[i] == (i > 3 && i < 35 ? c * 17 : 0)));
	}
	static const struct { uint8_t x, a4, a35, b3, b4, b35; } e[6] = {{0, 0x40, 0, 2, 0, 0}, {1, 0x40, 0, 2, 0, 0}, {2, 0x40, 0, 0, 0x20, 0},
		{253, 0, 4, 0, 0, 0x20}, {254, 0, 4, 0, 0, 2}, {255, 0, 4, 0, 0, 2}};
	for (int i = 0; i < 6; i++) {
		fill(px, 0), px[e[i].x] = 15;
		bad += PACK2();
		CHECK(a[4] == e[i].a4 && a[35] == e[i].a35 && b[3] == e[i].b3 && b[4] == e[i].b4 && b[35] == e[i].b35);
	}
	for (int l = 0; l < 256; l++)
		for (int x = 0; x <= 256; x++) {
			for (int i = 0; i < 256; i++) px[i] = i < x ? l >> 4 : l & 15;
			bad += PACK2();
		}
	srand(2);
	for (int n = 0; n < 200000; n++) {
		for (int i = 0; i < 256; i++) px[i] = n % 3 == 2 ? rand() & 0xFFFF : (rand() & 0x8000) | (n & 1 ? rand() & 15 : 12 + (rand() & 3));
		bad += PACK2();
	}
	CHECK(bad == 0);
}

// the narrow view's packer (nes_pack3, and nes_pack while nes_narrow: key X) against the model: flat lines, black and white among them,
// are nes_pack's; a white pixel alone at each of the three places under a pixel pair (the middle one lies in field A alone), a black one
// on white, the picture's edges; every two luminances with their step at every column; one pixel of every column alone, white on black
// and black on white; 200,000 random lines, a third every bit at random, each also through nes_pack with the flag by turns: the model's
// bytes with it, today's without
static void pack3_cases(void)
{
	uint8_t ra[40], rb[40], ta[40], tb[40];
	int bad = 0, flag = 0;
#define PACK3() (nes_pack3(px, a, b), pack3_ref(px, ra, rb), memcmp(a, ra, 40) || memcmp(b, rb, 40))
	for (int L = 0; L < 16; L++) {
		fill(px, L);
		bad += PACK3();
		int c = L == 15 ? 7 : (L + 1) >> 1;
		for (int i = 0; i < 40; i++) CHECK(a[i] == L * 17 && b[i] == c * 17);
	}
	fill(px, 0x8000 | 9); bad += PACK3(); CHECK(a[0] == 0x99 && b[0] == 0x55);		// bit 15 (the backdrop mark) is ignored
	// pixel 1 is px[11..13], B's px[13], px[14]; B pixel 0's px[10], px[11]
	fill(px, 0); px[11] = 15; bad += PACK3(); CHECK(a[0] == 0x03 && b[0] == 0x40 && !a[1] && !b[1]);	// its left quarter in A, B 0's right half: (15 + 2) >> 2
	fill(px, 0); px[12] = 15; bad += PACK3(); CHECK(a[0] == 0x0A && !b[0] && !a[1] && !b[1]);			// the middle: (60 + 3) / 6 in A, nothing in B
	fill(px, 0); px[13] = 15; bad += PACK3(); CHECK(a[0] == 0x03 && b[0] == 0x04 && !a[1] && !b[1]);	// its right quarter, B 1's left half
	fill(px, 15); px[12] = 0; bad += PACK3(); CHECK(a[0] == 0xF5 && b[0] == 0x77);						// black on white: (30 + 3) / 6
	fill(px, 15); px[13] = 0; bad += PACK3(); CHECK(a[0] == 0xFD && b[0] == 0x74);							// (75 + 3) / 6; (0 + 15 + 2) >> 2
	fill(px, 0); px[7] = 15; bad += PACK3(); CHECK(!a[0] && !b[0]);							// column 7 is not shown
	fill(px, 0); px[8] = 15; bad += PACK3(); CHECK(a[0] == 0x30 && !b[0]);
	fill(px, 0); px[247] = 15; bad += PACK3(); CHECK(a[39] == 0x03 && b[39] == 0x04);
	fill(px, 0); px[248] = 15; bad += PACK3(); CHECK(!a[39] && b[39] == 0x04);				// B's last pixel has half of column 248
	fill(px, 0); px[249] = 15; bad += PACK3(); CHECK(!a[39] && !b[39]);
	for (int l = 0; l < 256; l++)
		for (int x = 0; x <= 256; x++) {
			for (int i = 0; i < 256; i++) px[i] = i < x ? l >> 4 : l & 15;
			bad += PACK3();
		}
	for (int x = 0; x < 256; x++)
		for (int w = 0; w < 16; w += 15) {
			fill(px, w), px[x] = 15 - w;
			bad += PACK3();
		}
	srand(3);
	for (int n = 0; n < 200000; n++) {
		for (int i = 0; i < 256; i++) px[i] = n % 3 == 2 ? rand() & 0xFFFF : (rand() & 0x8000) | (n & 1 ? rand() & 15 : 12 + (rand() & 3));
		bad += PACK3();
		nes_narrow = n >> 1 & 1;
		nes_pack(px, ta, tb);
		if (!nes_narrow)
			pack_ref(px, ra, rb);
		flag += memcmp(ta, ra, 40) != 0 || memcmp(tb, rb, 40) != 0;
	}
	nes_narrow = 0;
	CHECK(bad == 0);
	CHECK(flag == 0);
}

// today's nes_level, and with its mean 1/16 of the way a sample as the sound study wrote it (the mean x 16, read >> 4)
static uint8_t level_ref(int32_t *m, int raw, int sh)
{
	int d = raw - (*m >> sh), v = 30 + (d * 5 >> 9);
	*m += d;
	return v < 0 ? 0 : v > 60 ? 60 : v;
}

// the high-pass's two corners (nes_hp, key H): 1, a game's start: today's levels, sample for sample; 4: the study's, the same way. By the
// step response: a step of a third of the scale, 20 levels, falls as a one-pole's whose mean goes 1/64 of the way a sample (a corner of
// 15,734 Hz / 64 / 2 pi = 39 Hz) or 4/64 (156 Hz), level for level; half of it is gone after 38 samples, or after 10. The key itself
// moves no sample: the first after it is the one without it, and from there the mean goes the other corner's way
static void hp_cases(void)
{
	for (int hp = 1; hp <= 4; hp += 3) {
		int32_t m = 0, r = 0;
		int bad = 0, off = 0, over = 0;
		nes_hp = hp;
		srand(4);
		for (int n = 0, raw = 0; n < 200000; n++) {
			raw = n % 500 ? raw + rand() % 257 - 128 : rand() % 12000 - 3000;		// a walk, a jump now and then: under, on and over the scale
			bad += nes_level(&m, raw) != level_ref(&r, raw, hp == 1 ? 6 : 4);
		}
		CHECK(bad == 0);
		double mean = 0;
		m = 0;
		for (int n = 0; n < 400; n++) {
			int v = nes_level(&m, 2048), f = 30 + (int)((2048 - mean) * 5 / 512);
			mean += (2048 - mean) * hp / 64;
			off += v != f, over += v > 40;
			CHECK(n || v == 50);
		}
		CHECK(off == 0);
		CHECK(over == (hp == 1 ? 38 : 10));
		CHECK(nes_level(&m, 2048) == 30);			// gone: the rest
		m = r = 0;									// the key in mid-step
		for (int n = 0; n < 8; n++)
			nes_level(&m, 2048), nes_level(&r, 2048);
		int d = 2048 - (m >> 6), v = nes_level(&r, 2048);
		nes_hp ^= 5;
		CHECK(nes_level(&m, 2048) == v && m - r == (hp == 1 ? 3 : -3) * d);
	}
	nes_hp = 1;
}

static void level_cases(void)
{
	int32_t m = 0;
	int bad = 0, lo = 60, hi = 0;
	CHECK(nes_level(&m, 0) == 30);			// silence is the rest
	for (int r = -NES_RAW_FULL, p = 0; r < 40000; r += 7) { m = 0; int v = nes_level(&m, r); bad += v < p || v > 60; p = v; }
	CHECK(bad == 0);						// rising, 0-60, capped
	m = 0;
	CHECK(nes_level(&m, NES_RAW_FULL / 2) == 60);
	m = 0;
	CHECK(nes_level(&m, -NES_RAW_FULL / 2) == 0);
	// a DPCM offset as large as the scale under a full pulse (17 x 15 x 9, 32 samples a wave): gone after 1,000 samples, the pulse whole
	m = 0;
	for (int k = 0; k < 2000; k++) {
		int v = nes_level(&m, 63 * 134 + (k & 16 ? 2295 : 0));
		if (k >= 1000)
			lo = v < lo ? v : lo, hi = v > hi ? v : hi;
	}
	CHECK(lo > 0 && hi < 60 && hi - lo >= 22 && lo + hi >= 58 && lo + hi <= 62);
}

// nes_check: the boards nes_video.c plays, each with the sizes its register reaches, every
// count a power of two, graphics ROM or RAM as the board has it (MMC1: either), the file exactly its header's sizes
static uint8_t *hdr(uint8_t h[16], int m, unsigned p, unsigned c)	// "NES\x1A", p 16K, c 8K, mapper m (+ 256 x submapper, NES 2.0), vertical
{
	memset(h, 0, 16);
	memcpy(h, "NES\x1A", 4);
	h[4] = p, h[5] = c, h[6] = (m & 15) << 4 | 1, h[7] = (m & 0xF0) | (m >> 8 ? 8 : 0), h[8] = m >> 8 << 4;
	return h;
}
#define LEN(p, c)	(16 + 16384u * (p) + 8192u * (c))
static void check_cases(void)
{
	uint8_t h[16];
	static const uint8_t ok[][3] = {{0, 1, 1}, {0, 2, 1}, {2, 8, 0}, {2, 16, 0}, {2, 2, 0}, {2, 64, 0}, {3, 2, 4}, {3, 1, 2},
		{3, 2, 16}, {7, 8, 0}, {7, 4, 0}, {7, 16, 0}, {7, 32, 0}, {66, 4, 2}, {66, 8, 4}, {66, 2, 1}, {1, 2, 2}, {1, 16, 0},
		{1, 8, 16}, {1, 16, 16}, {1, 1, 1}, {1, 4, 0}, {1, 32, 0}, {4, 16, 16}, {4, 2, 2}, {4, 32, 32}, {4, 32, 0}, {4, 4, 4},
		{11, 8, 16}, {11, 2, 4}, {11, 8, 0}, {34, 8, 0}, {34, 8, 1}, {34, 4, 8}, {38, 8, 4}, {41, 16, 16}, {70, 8, 16}, {71, 16, 0}, {71, 4, 0}, {79, 4, 8},
		{79, 2, 4}, {86, 8, 8}, {87, 2, 4}, {89, 8, 16}, {93, 8, 0}, {94, 8, 0}, {101, 2, 4}, {113, 16, 16}, {140, 8, 16}, {146, 4, 8}, {152, 8, 16},
		{180, 8, 0}, {184, 2, 4}, {206, 8, 8}, {228, 16, 16}, {232, 16, 0}, {240, 32, 16}, {118, 8, 16}, {119, 8, 8}, {119, 8, 16}, {47, 16, 32},
		{9, 8, 16}, {10, 16, 16}, {64, 16, 32}, {65, 32, 32}, {69, 32, 32}, {144, 4, 8}};
	// (Contra's 2/8/0, SMB/Duck Hunt's 66/4/2, Tetris's 1/2/2, Super Mario Bros 3's 4/16/16; 1 MB: 2/64/0; MMC3's most: 4/32/32;
	// Impossible Mission II's 34/4/8, Caltron's 41/16/16, the Quattros' 232/16/0, Cheetahmen II's 228/16/16)
	int bad = 0;
	for (unsigned i = 0; i < sizeof ok / sizeof *ok; i++)
		bad += nes_check(hdr(h, ok[i][0], ok[i][1], ok[i][2]), LEN(ok[i][1], ok[i][2])) != NULL;
	CHECK(bad == 0);
	hdr(h, 2, 8, 0); h[7] |= 0x08; CHECK(nes_check(h, LEN(8, 0)) == NULL);		// NES 2.0, mapper 2 (byte 8 0)
	hdr(h, 4, 8, 8); h[6] |= 0x08; CHECK(nes_check(h, LEN(8, 8)) == NULL);		// four screens (TR1ROM, TVROM)
	CHECK(NES_FILE_MAX == 16 + 1048576 && (NES_FILE_MAX + 511) / 512 == NES_SECTORS && LEN(64, 0) == NES_FILE_MAX);
	// an old tool's name in the header ("DiskDude!" from byte 7, "DisNi0330"): bytes 12-15 not all 0 and no NES 2.0: the mapper is
	// its low 4 bits (NESdev's INES page): 65 is MMC1, 71 AxROM; a NES 2.0 header's bytes 12-15 are its own (12: the region)
	hdr(h, 1, 8, 16); memcpy(h + 7, "DiskDude!", 9); CHECK(nes_check(h, LEN(8, 16)) == NULL);
	nes_map(h, NULL, 0, 0); CHECK(nes_f & NES_MMC1);
	hdr(h, 7, 8, 0); memcpy(h + 7, "DisNi0330", 9); CHECK(nes_check(h, LEN(8, 0)) == NULL);
	nes_map(h, NULL, 0, 0); CHECK(nes_f & NES_ONE);
	hdr(h, 66, 4, 2); h[7] |= 0x08; h[12] = 1; CHECK(nes_check(h, LEN(4, 2)) == NULL);
	// each refused with its own message: too short; bad magic; another mapper (5, 13, 105, and NES 2.0's 258, which
	// is 2 in its low 8 bits); a trainer; sizes the board can't have (graphics ROM on a RAM board and none on
	// a ROM board, a count not a power of two, past the register's bits: MMC1's 1 MB, 256K of graphics, MMC3's 1 MB, 512K of graphics; no
	// program); a file of the wrong size
	const char *m[6];
	m[0] = nes_check(hdr(h, 0, 1, 1), 15);
	h[3] = 0x1B; m[1] = nes_check(h, LEN(1, 1));
	m[2] = nes_check(hdr(h, 5, 8, 16), LEN(8, 16));
	CHECK(m[2] && nes_check(hdr(h, 13, 2, 0), LEN(2, 0)) == m[2] && nes_check(hdr(h, 105, 16, 0), LEN(16, 0)) == m[2]);
	hdr(h, 2, 8, 0); h[7] |= 0x08; h[8] = 1; CHECK(nes_check(h, LEN(8, 0)) == m[2]);
	hdr(h, 0, 1, 1); h[6] |= 0x04; m[3] = nes_check(h, LEN(1, 1) + 512);
	m[4] = nes_check(hdr(h, 0, 1, 0), LEN(1, 0));
	static const uint8_t no[][3] = {{0, 1, 2}, {0, 0, 1}, {0, 4, 1}, {2, 8, 1}, {2, 6, 0}, {3, 2, 0}, {3, 2, 32}, {3, 2, 3},
		{7, 8, 1}, {7, 64, 0}, {66, 4, 0}, {66, 16, 2}, {66, 4, 8}, {66, 12, 2}, {1, 64, 0}, {1, 2, 32}, {1, 3, 2}, {1, 0, 2},
		{1, 8, 3}, {4, 64, 0}, {4, 8, 64}, {4, 12, 16}, {4, 8, 12}, {11, 32, 64}, {34, 4, 32}, {71, 8, 1}, {79, 8, 8}, {79, 2, 0}, {87, 2, 8},
			{113, 32, 16}, {184, 4, 4}, {206, 16, 8}, {206, 8, 16}, {232, 16, 1}, {232, 32, 0}, {118, 8, 32}, {119, 8, 0}, {47, 32, 32},
		{9, 16, 16}, {9, 8, 0}, {10, 8, 32}, {64, 32, 16}, {64, 8, 0}, {65, 8, 0}, {69, 8, 0}, {69, 64, 32}};
	for (unsigned i = 0; i < sizeof no / sizeof *no; i++)
		bad += nes_check(hdr(h, no[i][0], no[i][1], no[i][2]), LEN(no[i][1], no[i][2])) != m[4];
	CHECK(m[4] && bad == 0);
	m[5] = nes_check(hdr(h, 0, 1, 1), LEN(1, 1) + 1);
	CHECK(m[5] && nes_check(h, LEN(1, 1) - 1) == m[5] && nes_check(hdr(h, 2, 8, 0), LEN(8, 0) + 8192) == m[5]
		&& nes_check(hdr(h, 66, 4, 2), LEN(4, 1)) == m[5]);
	for (int i = 0; i < 6; i++) {
		if (!m[i] || strlen(m[i]) > 30) { bad++; continue; }		// every message fits the menu's 30 characters
		for (int j = 0; j < i; j++) bad += m[j] && strcmp(m[i], m[j]) == 0;
	}
	CHECK(bad == 0);
}

// The boards (Tasks D3-D5) as the NESdev wiki's pages wire them (.superpowers/sdd/2026-12-21-ram-then-nes-cartridges/
// D3-facts.md, D4-facts.md, D5-facts.md), written out here apart from nes_video.c's rows: with the latch at v (MMC1: its registers,
// mm), the file offset CPU address a ($8000-$FFFF) reads, the one PPU address g ($0000-$1FFF) reads (graphics RAM, 8K:
// -1 - its offset in it), the one screen or MMC1's name tables (InfoNES's numbers; -1: the header's, no call). p 16K
// program banks, c 8K graphics banks, powers of two; a bank is the register's bits for it masked by the count less 1 (a
// board wires only the bits its size needs).
// MMC1 (its page): a port at $8000-$FFFF taking bit 0 of five writes, LSB first, into the register the fifth's address
// bits 14-13 pick (Control, CHR 0, CHR 1, PRG); bit 7 resets it, the writes so far forgotten and Control ORed with $0C. A
// write on the cycle after a write (a read-modify-write's second: the 6502 writes the old value, then the new) is
// ignored, all but its reset, which is never ignored. Power-on: Control $0C, the rest 0 (what the page allows)
static unsigned mm_n, mm_d, mm[4];			// MMC1: the writes so far and their bits; Control, CHR 0, CHR 1, PRG
static void model_mmc1(unsigned a, unsigned v, int second)
{
	if (v & 0x80) {
		mm_n = mm_d = 0, mm[0] |= 0x0C;
		return;
	}
	if (second)
		return;
	mm_d |= (v & 1) << mm_n;
	if (++mm_n == 5)
		mm[(a - 0x8000) / 0x2000] = mm_d, mm_n = mm_d = 0;
}
// MMC3 (its page): four register pairs by A14, A13 and A0. $8000 bits 2-0 the register R0-R7 that $8001 writes, bit 6 the
// program mode, bit 7 the graphics halves exchanged; $A000 bit 0 the name tables (0 vertical mirroring, 1 horizontal;
// none on a four-screen board); $A001 the PRG RAM's (left out: always there); $C000 the counter's latch, $C001 its reload;
// $E000 IRQs off and the pending one acknowledged, $E001 on. The counter's clock: 0 or a reload asked for: the latch, else
// one less; then at 0 with IRQs on, the IRQ, which stays until $E000
static struct { unsigned sel, r[8], latch, count, reload, on, irq; int scr; } m3;
static void model_mmc3(unsigned a, unsigned v, int four)
{
	switch ((a & 0x6000) | (a & 1)) {
	case 0x0000: m3.sel = v; break;
	case 0x0001: m3.r[m3.sel & 7] = v; break;
	case 0x2000: if (!four) m3.scr = v & 1 ? 0 : 1; break;
	case 0x4000: m3.latch = v; break;
	case 0x4001: m3.count = 0, m3.reload = 1; break;
	case 0x6000: m3.on = m3.irq = 0; break;
	case 0x6001: m3.on = 1; break;
	}
}
static void model_clock(void)
{
	if (!m3.count || m3.reload)
		m3.count = m3.latch, m3.reload = 0;
	else
		m3.count--;
	if (!m3.count && m3.on)
		m3.irq = 1;
}
static const int mm_scr[4] = {3, 2, 1, 0};	// Control's MM: one screen $2000, one screen $2400, vertical, horizontal
static long model_prg(int m, unsigned v, unsigned a, unsigned p)
{
	unsigned o = a & 0x7FFF, hi = a >= 0xC000;	// NROM, CNROM: unbanked (16K twice)
	if (m == 2)								// UxROM xxxx pPPP: the selected 16K at $8000, the last at $C000
		o = 16384 * (hi ? p - 1 : v) + (a & 0x3FFF);
	if (m == 7)								// AxROM xxxM xPPP (bit 3: the oversize boards'): a 32K bank
		o += 32768 * (v & 15);
	if (m == 66)							// GxROM xxPP xxCC: a 32K bank
		o += 32768 * (v >> 4 & 3);
	if (m == 1 && p > 2) {					// MMC1: PRG's 16K (bits 3-0) by Control's PP: 0, 1 a 32K bank (PRG's bit 0
		unsigned r = mm[3] & 15, pp = mm[0] >> 2 & 3;	// ignored), 2 the first 16K fixed at $8000, 3 the last at $C000;
		o = 16384 * (pp < 2 ? (r & 14) + hi : pp == 2 ? (hi ? r : 0) : (hi ? 15 : r)) + (a & 0x3FFF);	// 32K: SEROM's
		if (p == 32) o += 262144 * (mm[1] >> 4 & 1);	// A14 is the CPU's, unbanked. SUROM: CHR 0's bit 4 which 256K
	}
	if (m == 4) {							// MMC3: $A000 R7, $E000 the last 8K; $8000 and $C000 R6 and the second-last
		unsigned s = (a >> 13) - 4, last = 2 * p - 1;
		o = 8192 * (s == 3 ? last : s == 1 ? m3.r[7] : (s == 2) == (m3.sel >> 6 & 1) ? m3.r[6] : last - 1) + (a & 0x1FFF);
	}
	return 16 + (o & (16384 * p - 1));
}
static long model_chr(int m, unsigned v, unsigned g, unsigned p, unsigned c)
{
	unsigned o = g;							// NROM; UxROM's, AxROM's 8K of RAM
	if (m == 3 || m == 66)					// CNROM ..DC ..BA (oversize DCBA), GxROM's CC: an 8K bank
		o += 8192 * (v & (m == 3 ? 15 : 3));
	if (m == 1)								// MMC1, Control's C: 0 an 8K bank (CHR 0, its bit 0 ignored), 1 two 4K (CHR 0
		o = 4096 * (mm[0] & 0x10 ? mm[1 + (g >> 12)] : (mm[1] & 30) + (g >> 12)) + (g & 0xFFF);	// at $0000, CHR 1 at $1000)
	if (m == 4) {							// MMC3: R0, R1 2K at $0000, $0800 (bit 0 ignored), R2-R5 1K at $1000-$1C00; bit 7: the
		unsigned h = g ^ (m3.sel & 0x80 ? 0x1000 : 0);	// halves exchanged; 8K of RAM the same (TGROM: its 13 address lines)
		o = h < 0x1000 ? 1024 * (m3.r[h >> 11] & 0xFE) + (g & 0x7FF) : 1024 * m3.r[(h >> 10) - 2] + (g & 0x3FF);
	}
	return c ? (long)(16 + 16384 * p + (o & (8192 * c - 1))) : -1 - (long)(o & 8191);
}
static int scr;								// the last InfoNES_Mirroring's number (the emulator's: nes_video.h)
void InfoNES_Mirroring(int n) { scr = n; }
static uint8_t oam[256];
uint8_t *SPRRAM = oam;						// its sprites and the line of sprite 0's hit (mapper 71's: nes/test_fetch.cpp)
void InfoNES_GetSprHitY(void) {}
uint16_t PPU_Scanline, SCAN_VBLANK_END = 261;	// the emulator's, nes_hsync's (InfoNES.cpp, K6502.cpp): the line, the pre-render
uint8_t PPU_R1, IRQ_State = 1;				// line, $2001, the IRQ line (bit 0 low: the APU's; bit 1: MMC3's)

// nes_map, nes_on and the board's write over a file's sector list, the cart's form (bigcart_feed's: a sector's slot, at
// base + slot * 512), its sectors at scattered slots of one block as the flash file system may have them (one block: a
// 64-bit host's words are base + slot * 512 as the Pico's); the power-on (Map0_Init's nes_on), then random writes (values
// and addresses $8000-$FFFF, repeats among them: a slot whose bank didn't change keeps its words), and after each every
// CPU address $8000-$FFFF read as K6502_Read does (the flat view's index 4 + 17 x slot + step, never outside words 4-71),
// every tile 0-255 of both tables, rows 0-7, both planes (NES_TILE, the picture code's fetch; its index 3 x slot + run)
// and every PPU address below $2000 (NES_PPU, $2007's read; its index from a >> 4 alone, the same word), against the
// model; the name tables against it. A RAM board's words: into vram, where a store through NES_PPU lands. MMC1: two bits
// in, INC on a $FF byte (the 6502's old value $FF, a reset; its new, $00, on the next cycle, ignored), PRG 1 and CHR 0 2
// loaded; then writes with bit 7 one in 16, and one in four a read-modify-write of the ROM byte at its address (INC,
// DEC, ASL, LSR, ROL, ROR): the port given what the 6502 core gives it (K6502_rw.h: the old value, then the new where it
// alone has bit 7), the model the hardware's two writes (the second ignored but for its reset); every program and
// graphics mode seen, and a reset by a new value's bit 7 after an old without it (Shinsenden's case)
#define SLOTS 2111							// (a prime: 37 k + 11 mod it scatters 2,049 sectors over distinct slots)
static uint8_t pool[SLOTS * 512], img[NES_FILE_MAX], vram[16384];	// (vram: PPURAM's 8K of graphics, then the name tables')
uint8_t *PPUBANK[16];						// the emulator's, the PPU's 1K banks: 8-11 the name tables
static uint32_t now;						// the 6502's clock
uint32_t K6502_Now(void) { return now; }
static uint16_t list[NES_SECTORS];
// a file of the checksum crc (the CRC-32 past the header, nes_map's): its last 4 bytes made to give it
static uint32_t forge;
static uint32_t crc_bits(uint32_t c, int n) { while (n--) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0); return c; }
static uint32_t crc_of(const uint8_t *d, unsigned n) { uint32_t c = ~0u; while (n--) c = crc_bits(c ^ *d++, 8); return c; }
static void forge_end(uint8_t *end, uint32_t c, uint32_t want)	// c the register before them; want's bits run back 32
{
	want = ~want;
	for (int i = 0; i < 32; i++) want = want >> 31 ? (want ^ 0xEDB88320) << 1 | 1 : want << 1;
	for (int i = 0; i < 4; i++) end[i] = (c ^ want) >> 8 * i;
}
static void cart(int m, unsigned p, unsigned c, int four)
{
	unsigned len = LEN(p, c), ns = (len + 511) / 512;
	for (unsigned i = 0; i < len; i++) img[i] = (uint8_t)(((i * 131) ^ ((i >> 9) * 29) ^ ((i >> 13) * 7)) + 0x35);
	img[16 + 16384 * ((m == 1 && p > 16 ? 16 : p) - 1)] = 0xFF;	// (MMC1's $C000 at power-on, its INC: the last 16K, of the first 256K)
	hdr(img, m, p, c);
	img[6] |= four << 3;
	if (forge) {
		forge_end(img + len - 4, crc_of(img + 16, len - 20), forge);
		CHECK(~crc_of(img + 16, len - 16) == forge);
	}
	memset(pool, 0, sizeof pool);
	for (unsigned k = 0; k < ns; k++) {
		list[k] = (k * 37 + 11) % SLOTS;
		memcpy(pool + 512 * list[k], img + 512 * k, len - 512 * k < 512 ? len - 512 * k : 512);
	}
	for (int i = 0; i < 8192; i++) vram[i] = (uint8_t)(i * 7 + (i >> 10) * 13 + 1);
	CHECK(nes_check(img, len) == NULL);
	memset(nes_prg, 0, sizeof nes_prg);
	memset(nes_chr, 0, sizeof nes_chr);
	scr = -1;
	nes_map(img, list, (uintptr_t)pool, (uintptr_t)vram);
}
static void mapper_cases(int m, unsigned p, unsigned c, int writes)	// (m + 256: a four-screen header)
{
	int four = m >> 8;
	m &= 255;
	cart(m, p, c, four);
	memset(mm, 0, sizeof mm), mm_n = mm_d = 0, model_mmc1(0x8000, 0x80, 0);	// MMC1's power-on
	memset(&m3, 0, sizeof m3), m3.scr = -1, IRQ_State = 1;
	void (*w)(uint16_t, uint8_t) = nes_on();
	int badp = 0, badix = 0, badt = 0, bada = 0, bads = 0, badq = 0, seen = 0;
	unsigned v = 0;							// the latch (its power-on 0)
	srand(m * 1000 + p * 10 + c);
	static const uint16_t sa[13] = {0x8000, 0x8000, 0xC000, 0xE000, 0xE000, 0xE000, 0xE000, 0xE000, 0xA000, 0xA000, 0xA000, 0xA000, 0xA000};
	static const uint8_t sd[13] = {1, 1, 0xFF, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0};	// (sd[2]: the byte at $C000, INC's old value)
	for (int n = 0; n <= writes; n++) {
		unsigned a = 0x8000 + (rand() & 0x7FFF), d = rand() & (rand() & 15 ? 0x7F : 0xFF);
		if (!n)
			;								// (the power-on's views)
		else if (m == 4) {					// (one in two a bank: $8000 or $8001; the scan lines between, the APU's line as it was)
			if (n & 1)
				a &= 0x9FFF;
			d = rand() & 0xFF, w(a, d), model_mmc3(a, d, four);
			seen |= 1 << (m3.sel >> 6);
			PPU_Scanline = rand() % 262, PPU_R1 = rand(), IRQ_State = (IRQ_State & 2) | (rand() & 1);
			int apu = IRQ_State & 1;
			nes_hsync();
			if ((PPU_R1 & 0x18) && (PPU_Scanline < 240 || PPU_Scanline == 261))
				model_clock();
			badq += IRQ_State != (apu | m3.irq << 1);
		} else if (m != 1)
			w(a, v = rand() & 0xFF);
		else if (n <= 13) {
			w(sa[n - 1], sd[n - 1]), model_mmc1(sa[n - 1], sd[n - 1], 0);
			if (n == 3)
				model_mmc1(0xC000, 0x00, 1);	// (INC's new value on the next cycle)
		} else if (n % 4)
			w(a, d), model_mmc1(a, d, 0);
		else {
			unsigned o = *(const uint8_t *)(nes_prg[((a - 0x7FF0) >> 9) + (a >> 13)] + a), k = rand() % 6, cy = rand() & 1;
			unsigned nv = (k == 0 ? o + 1 : k == 1 ? o - 1 : k == 2 ? o << 1 : k == 3 ? o >> 1 : k == 4 ? o << 1 | cy : o >> 1 | cy << 7) & 0xFF;
			w(a, o), model_mmc1(a, o, 0), model_mmc1(a, nv, 1);
			if (nv & ~o & 0x80)
				w(a, nv), seen |= 64;
		}
		if (m == 1)
			seen |= 1 << (mm[0] >> 2 & 3) | 16 << (mm[0] >> 4 & 1);
		for (unsigned ad = 0x8000; ad < 0x10000; ad++) {
			unsigned ix = ((ad - 0x7FF0) >> 9) + (ad >> 13), o = ad & 0x1FFF;
			badix += ix != 4 + 17 * ((ad >> 13) - 4) + ((o + 16) >> 9);
			badp += *(const uint8_t *)(nes_prg[ix] + ad) != img[model_prg(m, v, ad, p)];
		}
		for (int t = 0; t < 2; t++)
			for (int ch = 0; ch < 256; ch++)
				for (int r = 0; r < 8; r++) {
					const uint8_t *q = NES_TILE(ch, 12 * t) + r;
					long g0 = model_chr(m, v, 4096 * t + 16 * ch + r, p, c), g1 = model_chr(m, v, 4096 * t + 16 * ch + 8 + r, p, c);
					badt += q[0] != (g0 < 0 ? vram[-1 - g0] : img[g0]) || q[8] != (g1 < 0 ? vram[-1 - g1] : img[g1])
						|| ((ch + 1) >> 5) + (ch >> 6) + 12 * t != 3 * (4 * t + (ch >> 6)) + (((ch & 63) + 1) >> 5);
				}
		for (uint16_t a = 0; a < 0x2000; a++) {	// (a WORD, as K6502_rw.h's addr)
			long g = model_chr(m, v, a, p, c);
			bada += NES_PPU(a) != (uint8_t *)(nes_chr[3 * (a >> 10) + (((a & 0x3FF) + 16) >> 9)] + (a & 0xFFF)) || *NES_PPU(a) != (g < 0 ? vram[-1 - g] : img[g]);
		}
		bads += scr != (m == 7 ? (v & 0x10 ? 2 : 3) : m == 1 ? mm_scr[mm[0] & 3] : m == 4 ? m3.scr : -1);
	}
	int badw = 0;
	for (uint16_t a = 0; !c && a < 0x2000; a++) {
		*NES_PPU(a) = (uint8_t)(a ^ 0x5A);
		badw += vram[-1 - model_chr(m, v, a, p, c)] != (uint8_t)(a ^ 0x5A);
	}
	CHECK(m != 1 || seen == 0x7F);			// (MMC1: program modes 0-3, graphics modes 8K and 4K, a new value's reset)
	CHECK(m != 4 || seen == 0x0F);			// (MMC3: both program modes with both graphics halves)
	CHECK(badq == 0);
	CHECK(badp == 0);
	CHECK(badix == 0 && ((0x8000 - 0x7FF0) >> 9) + (0x8000 >> 13) == 4 && ((0xFFFF - 0x7FF0) >> 9) + (0xFFFF >> 13) == 71);
	CHECK(sizeof nes_prg / sizeof nes_prg[0] == 72 && nes_prg[0] == 0 && nes_prg[3] == 0);	// (words 0-3 never filled nor read)
	CHECK(badt == 0);
	CHECK(bada == 0);
	CHECK(bads == 0);
	CHECK(badw == 0);
	if (badp | badt | bada | bads | badw) printf("  (mapper %d, %u x 16K, %u x 8K: program %d, tiles %d, PPU %d, screen %d, RAM %d)\n", m, p, c, badp, badt, bada, bads, badw);
}

// The other boards (nes/boards.h's model, each from its page): random writes over $4020-$FFFF, a register's address most
// of them, given to the board's write as K6502_Write does (below $8000 only a board with NES_LOW: Map0_Init's hooks);
// after each every CPU address and every PPU address below $2000 through the views, and the name tables, against the
// model; every program and graphics bank of the file seen in some slot before the end. MMC2 and MMC4 (NES_LAT): between two
// writes a random tile's fetch, one of the four that count half the time, given to the engine as InfoNES_DrawLine and its
// sprites do (table, tile, the row's bits 1-3)
static void board_cases(int m, unsigned p, unsigned c, int writes)
{
	board_t b;
	static uint8_t sp[256], sc[512];
	int badp = 0, badc = 0, bads = 0, badt = 0, unseen = 0;
	cart(forge ? m == 144 ? 11 : 232 : m, p, c, 0);
	void (*w)(uint16_t, uint8_t) = nes_on();
	board_on(&b, m, p, c), b.img = img;
	memset(sp, 0, sizeof sp), memset(sc, 0, sizeof sc);
	srand(m * 1000 + p * 10 + c);
	for (int n = 0; n <= writes; n++) {
		if (n) {
			unsigned a = board_addr(m), v = rand() & 0xFF;
			if (a >= 0x8000 || nes_f & NES_LOW) w(a, v);
			board_write(&b, m, a, v);
			if (nes_f & NES_LAT) {
				unsigned h = rand() & 1, t = 0xFD + (rand() & 1), y = rand() & 1 ? 0 : rand() & 7;
				nes_fetch(h << 12 | t << 4 | y << 1), board_fetch(&b, m, h << 12 | t << 4 | 8 | y);
			}
		}
		for (unsigned a = 0x8000; a < 0x10000; a++) {
			unsigned k = b.prg[(a >> 13) - 4] & (2 * p - 1);
			sp[k] = 1, badp += *(const uint8_t *)(nes_prg[((a - 0x7FF0) >> 9) + (a >> 13)] + a) != img[16 + 8192 * k + (a & 0x1FFF)];
		}
		for (uint16_t a = 0; a < 0x2000; a++) {
			int ram = BIT(b.ram, a >> 10);
			unsigned k = b.chr[a >> 10] & (ram ? 7 : 8 * c - 1);
			sc[k] |= 1 << ram, badc += *NES_PPU(a) != (ram ? vram : img + 16 + 16384 * p)[1024 * k + (a & 0x3FF)];
			badt += NES_TILE(a >> 4 & 0xFF, a >> 12 ? 12 : 0) + (a & 15) != NES_PPU(a);
		}
		badc += nes_wr != b.ram;
		for (int i = 0; i < 4 && b.nt == -2; i++) bads += PPUBANK[8 + i] != vram + 0x2000 + 0x400 * b.pg[i];
		bads += scr != (b.nt == -2 ? -1 : b.nt);
	}
	for (unsigned k = 0; k < 2 * p; k++) unseen += !sp[k];
	for (unsigned k = 0; k < (m == 119 ? 64 : 8 * c); k++) unseen += !(sc[k] & 1);
	for (int k = 0; k < 8 && (!c || m == 119); k++) unseen += !(sc[k] & 2);
	CHECK(badp == 0);
	CHECK(badc == 0 && badt == 0);
	CHECK(bads == 0);
	CHECK(unseen == 0);
	if (badp | badc | badt | bads | unseen) printf("  (mapper %d, %u x 16K, %u x 8K: program %d, graphics %d, tiles %d, screen %d, banks not seen %d)\n", m, p, c, badp, badc, badt, bads, unseen);
}

// MMC3's IRQ, whole frames of 262 lines as InfoNES runs them (the hook at each line's end, lines 0-261, 261 the pre-render
// line) with the picture on: latch n and a reload written in the vertical blank, $E000 then $E001: the IRQ at the end of
// line n - 1 (0: of the pre-render line), then, its handler's $E000, $E001 at once, n + 1 lines on (the page: the
// period), clocked 241 times a frame; none with $E001 not written, none with the picture off
static void mmc3_cases(void)
{
	void (*w)(uint16_t, uint8_t);
	int bad = 0;
	hdr(img, 4, 2, 1);
	nes_map(img, list, (uintptr_t)pool, (uintptr_t)vram);
	w = nes_on();
	for (int mode = 0; mode < 3; mode++)
		for (int n = 0; n < 256; n++) {
			PPU_R1 = mode == 2 ? 0 : n & 1 ? 0x10 : 0x08, IRQ_State = 1;
			w(0xC000, n), w(0xC001, 0), w(0xE000, 0);
			if (mode != 1)
				w(0xE001, 0);
			int next = mode ? -1 : n, k = 0;		// (clocks from the pre-render line's, 0)
			for (int l = 250; l < 250 + 3 * 262; l++) {
				PPU_Scanline = l % 262;
				nes_hsync();
				int clock = PPU_Scanline < 240 || PPU_Scanline == 261;
				bad += IRQ_State != (clock && k == next ? 3 : 1);
				if (IRQ_State & 2)
					next += n + 1, w(0xE000, 0), w(0xE001, 0), bad += IRQ_State != 1;
				k += clock;
			}
			bad += k != 3 * 241;
		}
	CHECK(bad == 0);
}

// nplayer.h (tools/mkrom.py, from nplayer.asm): the sign-in page's bytes the menu and its reboot stub look for are
// vplayer's (the hpos token at +0-+3, +7 WAIT, 'A8PC' at $FC), its +6 0 (the tag: page 0 reads "top"); the window's
// part (Task P2): the display list's room, $BE10-$BF07, zeros (core 0 writes the list there), then the start (as
// long as vplayer's), the loader (vplayer's byte for byte: the same rinit) and the header (CARTCS the start, the
// cartridge byte and the options vplayer's, CARTAD its rts); the code within its 2 pages. The record (Task E3): its
// pointers in the window part (zsrc, copied into zero page at RD by rinit's rz), RD+X the register and WR+X (RD+20+X)
// its $D5Ex, X = 18 - 2r at the field end's line LN-11 + r: register r of vpad.h's RAW_* to VID_REG_IN + r, both
// sides' order at once; the 40 bytes in zero page, after the player's LASTV-KEYS ($81-$84)
static void player_cases(void)
{
	CHECK(memcmp(nplayer_img, vplayer_img, 8) == 0 && nplayer_img[7] == VP_WAIT && nplayer_img[6] == 0);
	CHECK(memcmp(nplayer_img + 0xFC, vplayer_img + 0xFC, 4) == 0 && memcmp(nplayer_img + 0xFC, "A8PC", 4) == 0);
	CHECK(NP_MARK == VID_MARK && NP_RAM_END <= 0x07FF);
	int z = 0;
	for (int i = 0; i < NES_DL_MAX; i++)
		z |= nplayer_bin[i];
	CHECK(NP_LEN == VP_LEN && NP_DLIST == 0xBE10 && z == 0 && NP_START == 0xBE10 + NES_DL_MAX && NP_RINIT == VP_RINIT);
	CHECK(NP_LDSRC - NP_START == VP_LDSRC - VP_START && NP_LDR_END - NP_LDSRC == VP_LDR_END - VP_LDSRC
		&& memcmp(nplayer_bin + (NP_LDSRC - NP_BASE), vplayer_bin + (VP_LDSRC - VP_BASE), VP_LDR_END - VP_LDSRC) == 0);
	CHECK((nplayer_bin[0x1EA] | nplayer_bin[0x1EB] << 8) == NP_START && memcmp(nplayer_bin + 0x1EC, vplayer_bin + 0x1EC, 2) == 0
		&& nplayer_bin[(nplayer_bin[0x1EE] | nplayer_bin[0x1EF] << 8) - NP_BASE] == 0x60);
	static const uint16_t reg[RAW_REGS] = {0xD300, 0xD010, 0xD011, 0xD01F, 0xD20F, 0xD209, 0xD200, 0xD201, 0xD202, 0xD203};
	const uint8_t *zs = nplayer_bin + (NP_ZSRC - NP_BASE);
	for (int r = 0; r < RAW_REGS; r++)
		CHECK((zs[18 - 2 * r] | zs[19 - 2 * r] << 8) == reg[r] && (zs[38 - 2 * r] | zs[39 - 2 * r] << 8) == (0xD500 | (VID_REG_IN + r)));
	CHECK(NP_RD == 0x85 && NP_RD + 40 <= 0xFF && NP_ZSRC + 40 <= 0xBFFA);
}

// The counters of 64, 65 and 69 against the model's, stepped a cycle at a time: random writes to their registers with some
// cycles between, a line's end (nes_cycles, MapperHSync) now and then, on a drawn line or not (64's own clock, but by the
// CPU's cycles); the 6502's IRQ line after each line's end is the model's
static void counter_cases(void)
{
	static const uint8_t m[3] = {64, 65, 69};
	for (int i = 0; i < 3; i++) {
		board_t b;
		int bad = 0, irqs = 0;
		cart(m[i], 8, 16, 0);
		void (*w)(uint16_t, uint8_t) = nes_on();
		board_on(&b, m[i], 8, 16), srand(m[i]), now = rand(), IRQ_State = 1;
		CHECK(nes_f & NES_CNT);
		for (int n = 0; n < 200000; n++) {
			unsigned k = rand() % 8, t = rand() % (n & 1024 ? 900 : 60), a, v = rand() & 0xFF, r = rand() % 6;
			for (now += t; t; t--) board_cycle(&b, m[i]);
			if (k < 5) {
				PPU_Scanline = rand() % 262, PPU_R1 = rand();
				nes_cycles();
				if (m[i] == 64 && !b.cyc && PPU_R1 & 0x18 && (PPU_Scanline < 240 || PPU_Scanline == 261)) board_clock(&b);
				bad += IRQ_State != (1 | b.irq << 1), irqs += b.irq;
				continue;
			}
			if (m[i] == 64) a = (r < 2 ? 0xC000 : r < 5 ? 0xE000 : 0x8000) | (rand() & 1), v >>= rand() & 7;
			else if (m[i] == 65) a = 0x9003 + r % 4, v = r == 0 ? v | (rand() & 3 ? 0x80 : 0) : r == 2 ? v & 7 : v;
			else {												// (69: the command first)
				w(0x8000, 10 + r), board_write(&b, 69, 0x8000, 10 + r);
				a = 0xA000, v = r == 3 ? v | (rand() & 3 ? 0x81 : 0) : r == 5 ? v & 7 : v;
			}
			w(a, v), board_write(&b, m[i], a, v);
		}
		CHECK(bad == 0);
		CHECK(irqs > 1000 && irqs < 120000);
		if (bad) printf("  (mapper %d: %d wrong, %d with the IRQ)\n", m[i], bad, irqs);
	}
}

int main(void)
{
	grey_cases();
	dlist_cases();
	pack_cases();
	pack2_cases();
	pack3_cases();
	level_cases();
	hp_cases();
	check_cases();
	mapper_cases(0, 2, 1, 4);		// NROM 32K (a write changes nothing)
	mapper_cases(0, 1, 1, 4);		// NROM 16K, at $8000 and $C000
	mapper_cases(2, 8, 0, 200);		// UNROM 128K, graphics RAM: Contra (U)'s board
	mapper_cases(2, 16, 0, 100);	// UOROM 256K
	mapper_cases(2, 64, 0, 50);		// 1 MB, the cart's limit (2,049 sectors)
	mapper_cases(3, 2, 4, 100);		// CNROM 32K + 32K
	mapper_cases(3, 1, 2, 50);		// 16K + 16K
	mapper_cases(3, 2, 16, 100);	// oversize, 128K of graphics
	mapper_cases(7, 8, 0, 200);		// AMROM/ANROM 128K, graphics RAM, one screen
	mapper_cases(7, 4, 0, 50);		// AN1ROM 64K
	mapper_cases(7, 32, 0, 100);	// oversize 512K
	mapper_cases(66, 4, 2, 200);	// MHROM 64K + 16K: Super Mario Bros - Duck Hunt (U)'s board
	mapper_cases(66, 8, 4, 200);	// GNROM 128K + 32K
	mapper_cases(1, 2, 2, 1000);	// SEROM 32K + 16K: Tetris (U)'s board (the program unbanked)
	mapper_cases(1, 16, 0, 1000);	// SNROM / SGROM 256K, 8K of graphics RAM (its 4K banks & 1)
	mapper_cases(1, 32, 0, 1000);	// SUROM 512K: Dragon Warrior 3 and 4
	mapper_cases(1, 8, 16, 1000);	// 128K + 128K (CHR A16)
	mapper_cases(1, 4, 4, 500);		// SAROM-like 64K + 32K
	mapper_cases(1, 1, 1, 500);		// 16K + 8K
	mapper_cases(4, 16, 16, 1500);	// TLROM / TSROM 256K + 128K: Super Mario Bros 3 (U)'s board
	mapper_cases(4, 2, 2, 500);		// TEROM 32K + 16K
	mapper_cases(4, 32, 32, 800);	// 512K + 256K, the registers' most
	mapper_cases(4, 8, 0, 800);		// TGROM 128K, 8K of graphics RAM (its 1K banks & 7)
	mapper_cases(4 + 256, 8, 8, 500);	// TR1ROM 128K + 64K, four screens ($A000 nothing)
	mmc3_cases();
	static const uint16_t bc[][3] = {{11, 8, 16}, {11, 2, 4}, {11, 8, 0}, {34, 8, 0}, {34, 32, 0}, {34, 4, 8}, {38, 8, 4}, {41, 16, 16}, {70, 16, 16},
		{71, 16, 0}, {71, 4, 0}, {79, 4, 8}, {79, 2, 4}, {86, 8, 8}, {87, 2, 4}, {87, 1, 2}, {89, 8, 16}, {93, 8, 0}, {94, 8, 0}, {101, 2, 4},
		{113, 16, 16}, {113, 4, 8}, {140, 8, 16}, {146, 4, 8}, {152, 8, 16}, {180, 8, 0}, {184, 2, 4}, {206, 8, 8}, {206, 2, 4},
		{228, 16, 16}, {228, 32, 64}, {232, 16, 0}, {240, 32, 16}, {118, 8, 16}, {118, 16, 8}, {119, 8, 8}, {119, 8, 16}, {47, 16, 32},
		{9, 8, 16}, {10, 8, 16}, {64, 8, 16}, {64, 16, 32}, {65, 16, 32}, {69, 8, 32}, {69, 32, 16}, {144, 4, 8}, {232 + 256, 16, 0}};
	for (unsigned i = 0; i < sizeof bc / sizeof *bc; i++)
		board_cases(bc[i][0], bc[i][1], bc[i][2], bc[i][0] == 47 || (bc[i][0] >= 64 && bc[i][0] < 70) ? 16000 : bc[i][0] == 118 || bc[i][0] == 119 ? 8000 : 2500);	// (two stores a bank)
	forge = 0x5CAA3E61, board_cases(144, 4, 8, 2500);			// Death Race under mapper 11, Quattro Sports (Aladdin) under a plain 232
	forge = 0x62EF6C79, board_cases(232 + 256, 16, 0, 2500), forge = 0;
	counter_cases();
	player_cases();
	printf("test_nes: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
