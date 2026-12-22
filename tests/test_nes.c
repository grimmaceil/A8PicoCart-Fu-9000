// Host tests for nes_video.c, the NES cartridge's pure C side: the grey
// table, the line map (NES lines 5-234 to the 192 rows, a group of six's
// fifth and sixth lines blended into one: nes_mix, nes_blend), the HIP packer
// (NES columns 8-247 to field A's 80 GTIA 9 pixels and field B's 80 GTIA 10
// codes, against the rule written out here and, on 200,000 random lines,
// the packer before Task B3's word packer), the two pads from the six
// input registers, the sound level, the iNES check, the program ROM's
// sector table (nes_map, written before this test: pinned here), the
// busy-time statistics and /NESTIME.TXT's text (with the split's five
// lines), and the NES player's image (nplayer.h) beside the video player's.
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

// nes_row: lines 5-234 in groups of 6, a group's fifth and sixth lines one row (the user, 2026-12-21: blended, not
// the sixth dropped), 5 rows a group; 230 lines = 38 groups and 2 lines over (233, 234: rows 190, 191). The rows
// never go down, each of 0-191 has a line, and the 38 with r % 5 == 4, r < 190, two
static void row_cases(void)
{
	int n[192] = {0}, bad = 0, last = 0, two = 0;
	for (int y = 0; y < 240; y++) {
		int r = nes_row(y);
		if (y < 5 || y > 234) { bad += r != -1; continue; }
		if (r < last || r > 191) { bad++; continue; }
		n[last = r]++;
	}
	for (int r = 0; r < 192; r++) { bad += n[r] != (r % 5 == 4 && r < 190 ? 2 : 1); two += n[r] == 2; }
	CHECK(bad == 0 && two == 38);
	CHECK(nes_row(4) == -1 && nes_row(5) == 0 && nes_row(9) == 4 && nes_row(10) == 4 && nes_row(11) == 5);
	CHECK(nes_row(232) == 189 && nes_row(233) == 190 && nes_row(234) == 191 && nes_row(235) == -1);
}

// nes_mix: (a + b + 1) >> 1 a pixel, the backdrop mark (bit 15) not looked at and cleared; px untouched
static void mix_cases(void)
{
	static const uint16_t v[6][3] = {{0, 15, 8}, {15, 15, 15}, {0, 0, 0}, {7, 8, 8}, {0x8000 | 9, 3, 6}, {0x8000 | 9, 0x8000 | 3, 6}};	// keep, px, the mean
	uint16_t k[256], p[256];
	int bad = 0;
	for (int c = 0; c < 6; c++) {
		fill(k, v[c][0]); fill(p, v[c][1]);
		nes_mix(k, p);
		for (int i = 0; i < 256; i++) bad += k[i] != v[c][2] || p[i] != v[c][1];
	}
	CHECK(bad == 0);
	// a ramp, every entry its own pair: keep i & 15, px i >> 4 (the mark on odd i): all 256 pairs of levels
	for (int i = 0; i < 256; i++) k[i] = i & 15, p[i] = i >> 4 | (i & 1) << 15;
	nes_mix(k, p);
	bad = 0;
	for (int i = 0; i < 256; i++) bad += k[i] != (((i & 15) + (i >> 4) + 1) >> 1) || p[i] != (i >> 4 | (i & 1) << 15);
	CHECK(bad == 0);
}

// the whole picture as the session makes it: 240 lines, line y all luminance y & 15, in order through nes_blend
// (the session's step) and nes_pack. Field A: a plain row its line's level; a shared row the rounded mean of its two
static void picture_cases(void)
{
	static uint8_t A[192][40], B[192][40];
	static uint16_t keep[256] __attribute__((aligned(4)));
	memset(A, 0x5A, sizeof A);		// (not a flat level's byte: a row never packed shows)
	for (int y = 0; y < 240; y++) {
		const uint16_t *l = px;
		fill(px, y & 15);
		int r = nes_blend(y, &l, keep);
		if (r >= 0)
			nes_pack(l, A[r], B[r]);
	}
	int bad = 0;
	for (int r = 0; r < 192; r++) {
		int y = NES_Y0 + r / 5 * 6 + r % 5, L = y & 15;		// the row's (first) line
		if (r % 5 == 4 && r < 190)
			L = (L + ((y + 1) & 15) + 1) >> 1;
		for (int i = 0; i < 40; i++) bad += A[r][i] != (L << 4 | L);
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

// nes_pads: bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right; all Atari inputs are 0 = down.
// The buttons (the user, 2026-12-20): A = the trigger; B = SHIFT for player 1, the START console key for player 2;
// NES Select = SELECT and NES Start = OPTION, both players'; P pauses, ESC ends the session. No pad button is an
// ordinary key, so every button can be held with every other.
static const uint8_t idle[6] = {0xFF, 1, 1, 7, 0xFF, 0xFF};	// PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE
static uint8_t in[6], pad[2];
static void set(int i, uint8_t v) { memcpy(in, idle, 6); in[i] = v; nes_pads(in, pad); }

static void pad_cases(void)
{
	nes_pads(idle, pad); CHECK(pad[0] == 0 && pad[1] == 0);
	// stick 1: PORTA bits 0-3 up, down, left, right; stick 2: bits 4-7
	set(0, 0xFE); CHECK(pad[0] == 0x10 && pad[1] == 0);
	set(0, 0xFD); CHECK(pad[0] == 0x20);
	set(0, 0xFB); CHECK(pad[0] == 0x40);
	set(0, 0xF7); CHECK(pad[0] == 0x80);
	set(0, 0xEF); CHECK(pad[1] == 0x10 && pad[0] == 0);
	set(0, 0xDF); CHECK(pad[1] == 0x20);
	set(0, 0xBF); CHECK(pad[1] == 0x40);
	set(0, 0x7F); CHECK(pad[1] == 0x80 && pad[0] == 0);
	set(1, 0); CHECK(pad[0] == 0x01 && pad[1] == 0);			// the triggers: A
	set(2, 0); CHECK(pad[1] == 0x01 && pad[0] == 0);
	set(4, 0xF7); CHECK(pad[0] == 0x02 && pad[1] == 0);		// SHIFT (SKSTAT bit 3 low): player 1's B
	set(3, 6); CHECK(pad[1] == 0x02 && pad[0] == 0);			// START (CONSOL bit 0 low): player 2's B
	set(3, 5); CHECK(pad[0] == 0x04 && pad[1] == 0x04);		// SELECT (bit 1): NES Select, both
	set(3, 3); CHECK(pad[0] == 0x08 && pad[1] == 0x08);		// OPTION (bit 2): NES Start, both
	memcpy(in, idle, 6); in[3] = 0; in[4] = 0xF7; in[1] = in[2] = 0; nes_pads(in, pad);
	CHECK(pad[0] == 0x0F && pad[1] == 0x0F);					// everything held at once reads
	memcpy(in, idle, 6); in[0] = 0; nes_pads(in, pad); CHECK(pad[0] == 0xF0 && pad[1] == 0xF0);
	// P ($0A) and ESC ($1C): SKSTAT bit 2 low and the code, bits 6-7 (SHIFT, CONTROL) ignored; never a pad bit
	memcpy(in, idle, 6); in[4] = 0xFB; in[5] = 0x0A; nes_pads(in, pad);
	CHECK(nes_pause_key(in) == 1 && nes_quit_key(in) == 0 && pad[0] == 0 && pad[1] == 0);
	in[5] = 0x4A; CHECK(nes_pause_key(in) == 1);				// with SHIFT
	in[5] = 0x8A; CHECK(nes_pause_key(in) == 1);				// with CONTROL
	in[5] = 0x1C; nes_pads(in, pad); CHECK(nes_quit_key(in) == 1 && nes_pause_key(in) == 0 && pad[0] == 0 && pad[1] == 0);
	in[5] = 0xDC; CHECK(nes_quit_key(in) == 1);
	in[4] = 0xFF; in[5] = 0x0A; CHECK(nes_pause_key(in) == 0);	// the code of a key let go
	in[5] = 0x1C; CHECK(nes_quit_key(in) == 0);
	in[4] = 0xFB; in[5] = 0x17; nes_pads(in, pad); CHECK(nes_pause_key(in) == 0 && nes_quit_key(in) == 0 && pad[0] == 0 && pad[1] == 0);
	// the upper bits of TRIG and CONSOL are not looked at
	set(1, 0xFE); CHECK(pad[0] == 0x01);
	set(3, 0xFE); CHECK(pad[1] == 0x02 && pad[0] == 0);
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
	CHECK(16 + 2 * 16384 + 8192 == NES_FILE_MAX && (NES_FILE_MAX + 511) / 512 == NES_SECTORS);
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

// nes_map (nes_video.c): a file's sectors at shuffled places, as the flash file system may have them; every CPU
// address $8000-$FFFF read the way K6502_Read does
static uint8_t pool[100][512], piece[512], img[NES_FILE_MAX];
static void map_cases(unsigned len, unsigned prg16k)
{
	uintptr_t sec[NES_SECTORS];
	for (unsigned i = 0; i < len; i++) img[i] = (uint8_t)(((i * 131) ^ ((i >> 9) * 29)) + 0x35);
	for (unsigned k = 0; k < (len + 511) / 512; k++) {
		unsigned slot = (k * 37 + 11) % 100;					// 37 prime to 100: each sector its own slot
		memcpy(pool[slot], img + 512 * k, len - 512 * k < 512 ? len - 512 * k : 512);
		sec[k] = (uintptr_t)pool[slot];
	}
	memset(piece, 0, sizeof piece);
	nes_map(sec, prg16k, piece);
	int bad = 0, inpiece = 0;
	for (unsigned ad = 0x8000; ad < 0x10000; ad++) {
		const uint8_t *p = (const uint8_t *)(nes_prg[(ad - 0x7FF0) >> 9] + ad);
		bad += *p != img[16 + ((ad - 0x8000) & (prg16k == 1 ? 0x3FFF : 0x7FFF))];
		inpiece += p >= piece && p < piece + 512;
	}
	CHECK(bad == 0);
	CHECK(inpiece == (prg16k == 1 ? 512 : 0));	// a 16K program's $BFF0-$C1EF from the piece, nothing else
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
		"sound us 0 / 0\r\npicture us 0 / 0, blend and pack us 0 / 0\r\nwaits us 0 / 0\r\nms frames\r\n"));	// none counted: 0s
	t.s[1] = (nes_split_t){4, {39368, 21560, 3600, 24000, 12003, 4000}};	// 4 drawn: 9842 misses, 5390, 900, 6000, 3000.75, 1000 us
	t.s[0] = (nes_split_t){3, {6621, 12780, 2700, 0, 0, 36002}};			// 3 not: 2207, 4260, 900, 0, 0, 12000.67 (rounded down)
	nes_time_text(&t, 70000, 0, buf, sizeof buf);
	CHECK(strstr(buf, "underruns 0\r\nframes drawn 4 / not 3, a frame: flash cache misses 9842 / 2207\r\ncpu and the rest us 5390 / 4260\r\n"
		"sound us 900 / 900\r\npicture us 6000 / 0, blend and pack us 3000 / 0\r\nwaits us 1000 / 12000\r\nms frames\r\n16 70000\r\n"));
	memset(&t, 0xFF, sizeof t);						// the longest text: every number at its widest but the three counts,
	t.n = t.s[0].n = t.s[1].n = 1;					// 1 (every mean 10 digits): 913 characters less those counts' 27
	CHECK(nes_time_text(&t, 0xFFFFFFFF, 0xFFFFFFFF, buf, sizeof buf) == 913 - 27 && 913 < NES_TIME_TEXT);
	t.s[0].n = t.s[1].n = 0xFFFFFFFF;				// (the counts at 10 digits: their twelve means 1)
	CHECK(nes_time_text(&t, 0xFFFFFFFF, 0xFFFFFFFF, buf, sizeof buf) == 913 - 9 - 12 * 9);
}

// nplayer.h (tools/mkrom.py, from nplayer.asm): the sign-in page's bytes the menu and its reboot stub look for are
// vplayer's (the hpos token at +0-+3, +7 WAIT, 'A8PC' at $FC); the window's part (the display list, the start, the
// loader, the header) vplayer's byte for byte; the code within its 2 pages
static void player_cases(void)
{
	CHECK(memcmp(nplayer_img, vplayer_img, 8) == 0 && nplayer_img[7] == VP_WAIT);
	CHECK(memcmp(nplayer_img + 0xFC, vplayer_img + 0xFC, 4) == 0 && memcmp(nplayer_img + 0xFC, "A8PC", 4) == 0);
	CHECK(NP_MARK == VID_MARK && NP_RAM_END <= 0x07FF);
	CHECK(NP_LEN == VP_LEN && memcmp(nplayer_bin, vplayer_bin, VP_LEN) == 0);
}

int main(void)
{
	grey_cases();
	row_cases();
	mix_cases();
	pack_cases();
	picture_cases();
	pad_cases();
	level_cases();
	check_cases();
	map_cases(40976, 2);
	map_cases(24592, 1);
	time_cases();
	player_cases();
	printf("test_nes: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
