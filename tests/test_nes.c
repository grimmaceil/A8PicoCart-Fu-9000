// Host tests for nes_video.c, the NES cartridge's pure C side: the grey
// table, the display list one to one (nes_dlist: NTSC's and PAL's byte for
// byte, InfoNES's lines; NES_AT, a NES line's place in its view), the HIP packer
// (NES columns 8-247 to field A's 80 GTIA 9 pixels and field B's 80 GTIA 10
// codes, against the rule written out here and, on 200,000 random lines,
// the packer before Task B3's word packer), the sound level, the iNES check,
// the program ROM's flat view (nes_map over a sector list: every CPU address
// against the file) and the graphics view (every tile and row of both tables
// and every PPU address below $2000, ROM words and RAM words), the busy-time
// statistics and /NESTIME.TXT's text (with the split's five lines), and the
// NES player's image (nplayer.h) beside the video player's (its window part:
// the list's room zeros, then vplayer's start and loader). The pads:
// test_vpad.c.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nes_video.h"
#include "video.h"
#include "vplayer.h"
#include "nplayer.h"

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

static void level_cases(void)
{
	CHECK(nes_level(0) == 0);
	CHECK(nes_level(NES_RAW_FULL / 2) == 30);		// nes_level's full scale is nes_video.h's NES_RAW_FULL: half of it is level 30
	int bad = 0;
	for (int r = 0, p = 0; r < 40000; r += 7) { int v = nes_level(r); bad += v < p || v > 60; p = v; }
	CHECK(bad == 0);
	CHECK(nes_level(40000) == 60);
}

static void check_cases(void)
{
	// "NES\x1A", PRG 1 or 2 (16K units), CHR 1 (8K units), mapper 0; flags 6 bit 0 (mirroring) as a game has it
	uint8_t h1[16] = {'N', 'E', 'S', 0x1A, 1, 1}, h2[16] = {'N', 'E', 'S', 0x1A, 2, 1, 0x01}, h[16];
	CHECK(nes_check(h1, 24592) == NULL && nes_check(h2, 40976) == NULL);
	CHECK(NES_FILE_MAX == 16 + 1048576 && (NES_FILE_MAX + 511) / 512 == NES_SECTORS);		// (nes_open's limit: 1 MB and its header)
	// each refused with its own message: too short; bad magic; mapper != 0; trainer; CHR not 1; PRG 0 or > 2;
	// a file of the wrong size (padded or cut)
	const char *m[7];
	m[0] = nes_check(h1, 15);
	memcpy(h, h1, 16); h[3] = 0x1B; m[1] = nes_check(h, 24592);
	memcpy(h, h1, 16); h[6] = 0x10; m[2] = nes_check(h, 24592);
	memcpy(h, h1, 16); h[7] = 0x10; CHECK(m[2] && nes_check(h, 24592) == m[2]);		// flags 7 high nibble: the mapper too
	memcpy(h, h1, 16); h[6] = 0x04; m[3] = nes_check(h, 24592 + 512);
	memcpy(h, h1, 16); h[5] = 0; m[4] = nes_check(h, 16 + 16384);
	memcpy(h, h1, 16); h[5] = 2; CHECK(m[4] && nes_check(h, 16 + 16384 + 16384) == m[4]);
	memcpy(h, h1, 16); h[4] = 0; m[5] = nes_check(h, 16 + 8192);
	memcpy(h, h1, 16); h[4] = 3; CHECK(m[5] && nes_check(h, 16 + 3 * 16384 + 8192) == m[5]);
	m[6] = nes_check(h1, 24593);
	CHECK(m[6] && nes_check(h1, 24591) == m[6] && nes_check(h2, 40975) == m[6] && nes_check(h1, 40976) == m[6]);
	int bad = 0;
	for (int i = 0; i < 7; i++) {
		if (!m[i] || strlen(m[i]) > 31) { bad++; continue; }		// every message fits the menu's 31 characters
		for (int j = 0; j < i; j++) bad += m[j] && strcmp(m[i], m[j]) == 0;
	}
	CHECK(bad == 0);
}

// nes_map (nes_video.c): the flat view over a file's sector list, the cart's form (bigcart_feed's: a sector's slot,
// at base + slot * 512), its sectors at shuffled slots of one block as the flash file system may have them (one block:
// a 64-bit host's words are base + slot * 512 as the Pico's); every CPU address $8000-$FFFF read the way K6502_Read
// does, against the file; the index 4 + 17 x slot + step, never outside nes_prg's words 4-71. Then the graphics view
static uint8_t pool[100 * 512], img[40976];
static uint16_t list[NES_SECTORS];
static void view_cases(unsigned len, unsigned prg16k)
{
	for (unsigned i = 0; i < len; i++) img[i] = (uint8_t)(((i * 131) ^ ((i >> 9) * 29)) + 0x35);
	memset(pool, 0, sizeof pool);
	for (unsigned k = 0; k < (len + 511) / 512; k++) {
		list[k] = (k * 37 + 11) % 100;							// 37 prime to 100: each sector its own slot
		memcpy(pool + 512 * list[k], img + 512 * k, len - 512 * k < 512 ? len - 512 * k : 512);
	}
	memset(nes_prg, 0, sizeof nes_prg);
	nes_map(list, (uintptr_t)pool, prg16k, 0);
	int bad = 0, badix = 0;
	for (unsigned ad = 0x8000; ad < 0x10000; ad++) {
		unsigned ix = ((ad - 0x7FF0) >> 9) + (ad >> 13), o = ad & 0x1FFF;
		badix += ix != 4 + 17 * ((ad >> 13) - 4) + ((o + 16) >> 9);
		bad += *(const uint8_t *)(nes_prg[ix] + ad) != img[16 + ((ad - 0x8000) & (prg16k == 1 ? 0x3FFF : 0x7FFF))];
	}
	CHECK(bad == 0);
	CHECK(badix == 0 && ((0x8000 - 0x7FF0) >> 9) + (0x8000 >> 13) == 4 && ((0xFFFF - 0x7FF0) >> 9) + (0xFFFF >> 13) == 71);
	CHECK(sizeof nes_prg / sizeof nes_prg[0] == 72 && nes_prg[0] == 0 && nes_prg[3] == 0);	// (words 0-3 never filled nor read)
	// the graphics view (Task D2), from the same scattered file: every tile 0-255 of both tables, rows 0-7, both planes
	// (NES_TILE, the picture code's fetch; its index 3 x slot + run) and every PPU address $0000-$1FFF ($2007's form,
	// the index from a >> 4 alone), against the file's 8K after its program (ROM words), then against a cartridge's 8K
	// of graphics RAM (RAM words: into vram), where a store through the $2007 form lands at vram[a]
	static uint8_t vram[8192];
	for (int i = 0; i < 8192; i++) vram[i] = (uint8_t)(i * 7 + (i >> 10) * 13 + 1);
	for (int ram = 0; ram < 2; ram++) {
		const uint8_t *g = ram ? vram : img + 16 + 16384 * prg16k;
		nes_map(list, (uintptr_t)pool, prg16k, ram ? (uintptr_t)vram : 0);
		int badt = 0, bada = 0, badw = 0;
		for (int t = 0; t < 2; t++)
			for (int ch = 0; ch < 256; ch++)
				for (int r = 0; r < 8; r++) {
					const uint8_t *p = NES_TILE(ch, 12 * t) + r;
					badt += p[0] != g[4096 * t + 16 * ch + r] || p[8] != g[4096 * t + 16 * ch + 8 + r]
						|| ((ch + 1) >> 5) + (ch >> 6) + 12 * t != 3 * (4 * t + (ch >> 6)) + (((ch & 63) + 1) >> 5);
				}
		for (unsigned a = 0; a < 0x2000; a++) {
			unsigned ix = (((a >> 4) + 1) >> 5) + (a >> 10);
			bada += ix != 3 * (a >> 10) + (((a & 0x3FF) + 16) >> 9) || *(const uint8_t *)(nes_chr[ix] + (a & 0xFFF)) != g[a];
		}
		for (unsigned a = 0; ram && a < 0x2000; a++) {
			*(uint8_t *)(nes_chr[(((a >> 4) + 1) >> 5) + (a >> 10)] + (a & 0xFFF)) = (uint8_t)(a ^ 0x5A);
			badw += vram[a] != (uint8_t)(a ^ 0x5A);
		}
		CHECK(badt == 0);
		CHECK(bada == 0);
		CHECK(badw == 0);
	}
}

static void time_cases(void)
{
	nes_time_t t;
	char buf[NES_TIME_TEXT];
	memset(&t, 0, sizeof t);
	CHECK(nes_time_text(&t, 0, 0, buf, sizeof buf) < NES_TIME_TEXT && strstr(buf, "mean 0"));	// no frame yet
	for (int i = 0; i < 100; i++) nes_time_add(&t, 12000);
	nes_time_add(&t, 40000);
	CHECK(t.n == 101 && t.sum == 1240000 && t.min == 12000 && t.max == 40000 && t.hist[12] == 100 && t.hist[32] == 1);
	nes_time_add(&t, 100000); CHECK(t.max == 100000 && t.hist[32] == 2);		// a frame over 65 ms as it was
	nes_time_add(&t, 999); CHECK(t.min == 999 && t.hist[0] == 1);
	nes_time_add(&t, 31999); nes_time_add(&t, 32000); CHECK(t.hist[31] == 1 && t.hist[32] == 3 && t.n == 105);
	int n = nes_time_text(&t, 210, 3, buf, sizeof buf);
	CHECK(n > 0 && n < NES_TIME_TEXT && strstr(buf, "mean") && strstr(buf, "min") && strstr(buf, "max") && strstr(buf, "underruns"));
	CHECK(strstr(buf, "mean 13380") != NULL && strstr(buf, "max 100000") != NULL);	// (1,240,000 + 100,000 + 999 + 31,999 + 32,000) / 105
	// a session over 18 minutes: 70,000 frames of 16 ms, one bucket past 16 bits (1,120,000,000 us in sum)
	memset(&t, 0, sizeof t);
	for (int i = 0; i < 70000; i++) nes_time_add(&t, 16000);
	CHECK(t.n == 70000 && t.sum == 1120000000u && t.hist[16] == 70000);
	nes_time_text(&t, 70000, 0, buf, sizeof buf);
	CHECK(strstr(buf, "NES frames 70000,") && strstr(buf, "mean 16000 ") && strstr(buf, "\n16 70000\r"));
	// the split's five lines (nes_video.h), after the fields line, before the histogram: a frame's means, drawn / not
	CHECK(strstr(buf, "underruns 0\r\nframes drawn 0 / not 0, a frame: flash cache misses 0 / 0\r\ncpu and the rest us 0 / 0\r\n"
		"sound us 0 / 0\r\npicture us 0 / 0, pack us 0 / 0\r\nwaits us 0 / 0\r\nms frames\r\n"));	// none counted: 0s
	t.s[1] = (nes_split_t){4, {39368, 21560, 3600, 24000, 12003, 4000}};	// 4 drawn: 9842 misses, 5390, 900, 6000, 3000.75, 1000 us
	t.s[0] = (nes_split_t){3, {6621, 12780, 2700, 0, 0, 36002}};			// 3 not: 2207, 4260, 900, 0, 0, 12000.67 (rounded down)
	nes_time_text(&t, 70000, 0, buf, sizeof buf);
	CHECK(strstr(buf, "underruns 0\r\nframes drawn 4 / not 3, a frame: flash cache misses 9842 / 2207\r\ncpu and the rest us 5390 / 4260\r\n"
		"sound us 900 / 900\r\npicture us 6000 / 0, pack us 3000 / 0\r\nwaits us 1000 / 12000\r\nms frames\r\n16 70000\r\n"));
	memset(&t, 0xFF, sizeof t);						// the longest text: every number at its widest but the three counts,
	t.n = t.s[0].n = t.s[1].n = 1;					// 1 (every mean 10 digits): 903 characters less those counts' 27
	CHECK(nes_time_text(&t, 0xFFFFFFFF, 0xFFFFFFFF, buf, sizeof buf) == 903 - 27 && 903 < NES_TIME_TEXT);
	t.s[0].n = t.s[1].n = 0xFFFFFFFF;				// (the counts at 10 digits: their twelve means 1)
	CHECK(nes_time_text(&t, 0xFFFFFFFF, 0xFFFFFFFF, buf, sizeof buf) == 903 - 9 - 12 * 9);
}

// nplayer.h (tools/mkrom.py, from nplayer.asm): the sign-in page's bytes the menu and its reboot stub look for are
// vplayer's (the hpos token at +0-+3, +7 WAIT, 'A8PC' at $FC), its +6 0 (the tag: page 0 reads "top"); the window's
// part (Task P2): the display list's room, $BE10-$BF07, zeros (core 0 writes the list there), then the start (as
// long as vplayer's), the loader (vplayer's byte for byte: the same rinit) and the header (CARTCS the start, the
// cartridge byte and the options vplayer's, CARTAD its rts); the code within its 2 pages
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
}

int main(void)
{
	grey_cases();
	dlist_cases();
	pack_cases();
	level_cases();
	check_cases();
	view_cases(40976, 2);
	view_cases(24592, 1);
	time_cases();
	player_cases();
	printf("test_nes: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
