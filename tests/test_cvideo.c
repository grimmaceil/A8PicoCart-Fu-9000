// Host tests for cvideo.c, what the Game Boy and the 2600 share: the four display lists of the design (section 3's table:
// lengths 234, 248, 227, 157), every byte written out here by hand as runs; the scan lines' records, every byte of the
// field's 313 for both machines, 262 and 312 lines, the end marker on and off, each picture's rows, against the design's
// table of the six writes (what the builder must leave alone, +6 above all, is $A5 before and after); cv_start over a cv
// full of $A5, as a second session finds it; cv_row's places.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cvideo.h"
#include "save.h"

static int failures, cases;
#define CHECK(c) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// a list as runs (count, byte), by hand: $70 8 blank lines, $30 4; $4E a: mode E's first line at a; $0E a line more
typedef struct { const char *name; int y0, ny, len, vcs; uint8_t run[24][2]; } pic_t;
static const pic_t pics[4] = {
	{"2600 NTSC", 8, 224, 234, 1, {{1, 0x70},									// row 8 at 8 x 40 = $140
		{1, 0x4E}, {1, 0x40}, {1, 0xA1}, {93, 0x0E}, {1, 0x4E}, {1, 0x00}, {1, 0xB0}, {89, 0x0E},
		{1, 0x4E}, {1, 0xB8}, {1, 0xB6}, {39, 0x0E}, {1, 0x41}, {1, 0x10}, {1, 0xBE}}},
	{"2600 PAL", 0, 239, 248, 1, {
		{1, 0x4E}, {1, 0x00}, {1, 0xA0}, {101, 0x0E}, {1, 0x4E}, {1, 0x00}, {1, 0xB0}, {89, 0x0E},
		{1, 0x4E}, {1, 0xB8}, {1, 0xB6}, {46, 0x0E}, {1, 0x41}, {1, 0x10}, {1, 0xBE}}},
	{"Game Boy", 12, 216, 227, 0, {{1, 0x70}, {1, 0x30},						// row 12 at $1E0
		{1, 0x4E}, {1, 0xE0}, {1, 0xA1}, {89, 0x0E}, {1, 0x4E}, {1, 0x00}, {1, 0xB0}, {89, 0x0E},
		{1, 0x4E}, {1, 0xB8}, {1, 0xB6}, {35, 0x0E}, {1, 0x41}, {1, 0x10}, {1, 0xBE}}},
	{"Game Boy 1:1", 48, 144, 157, 0, {{6, 0x70},								// row 48 at $780; its last row is 191
		{1, 0x4E}, {1, 0x80}, {1, 0xA7}, {53, 0x0E}, {1, 0x4E}, {1, 0x00}, {1, 0xB0}, {89, 0x0E},
		{1, 0x41}, {1, 0x10}, {1, 0xBE}}},
};

static void test_dlist(const pic_t *p)
{
	uint8_t d[NES_DL_MAX + 8], e[NES_DL_MAX + 8];
	int n = 0;
	memset(d, 0xA5, sizeof d), memset(e, 0xA5, sizeof e);
	for (int i = 0; p->run[i][0]; i++)
		for (int j = 0; j < p->run[i][0]; j++)
			e[n++] = p->run[i][1];
	CHECK(n == p->len);		// (the runs above are the design's length)
	CHECK(cv_dlist(d, p->y0, p->ny) == p->len);
	for (int i = 0; i < (int)sizeof d; i++) {
		cases++;
		if (d[i] != e[i]) { failures++; printf("FAIL %s: list byte %d is $%02X, want $%02X\n", p->name, i, d[i], e[i]); break; }
	}
}

// row y's colours in code order: background, playfield, players; the Game Boy's black, two greys, white. 0 beside the picture
static const uint8_t *shown(const pic_t *p, int y)
{
	static uint8_t black[4];
	return y < p->y0 || y >= p->y0 + p->ny ? black : (const uint8_t *)&cv.col[y];
}

static void test_records(const pic_t *p, int lines, bool end)
{
	static vid_field_t f, e;
	for (size_t i = 0; i < sizeof cv; i++)		// (any colours, all four bytes; only the sound has a range)
		((uint8_t *)&cv)[i] = (uint8_t)rand();
	for (int k = 0; k < VID_LINES; k++)
		cv.snd[0][k] = rand() % (p->vcs ? 16 : 61), cv.snd[1][k] = rand() % 16;
	cv.y0 = p->y0, cv.ny = p->ny;
	memset(&f, 0xA5, sizeof f), memset(&e, 0xA5, sizeof e);
	e.lines = lines;
	for (int k = 0; k <= lines; k++) {			// record k: line k's writes 1-3, line k - 1's 4-6
		uint8_t *r = e.code + 8 * k;
		int l = k < lines ? cv.snd[0][k] : 0, v = k ? cv.snd[0][k - 1] : 0;
		if (!p->vcs)		// the Game Boy's level plays as its total (vid_total, which test_video.c holds to POKEY's curve); the 2600's two are TIA's own
			l = vid_total[l], v = vid_total[v];
		const uint8_t *c = shown(p, k - 8), *b = shown(p, k - 9);		// line k's four colours, line k - 1's
		if (k < lines) {
			r[0] = c[1];								// COLPF0: COLUPF, the dark grey
			r[1] = c[2];								// COLPF1: COLUP0, the light grey
			r[2] = p->vcs ? c[3] : 0x10 + l / 4;		// COLPF2: COLUP1; AUDC1
		}
		if (k) {		// a total's voices: a quarter each, the remainder one more on the last ones
			r[3] = p->vcs ? b[0] : 0x10 + v / 4 + (v % 4 > 2);						// COLBK: COLUBK; AUDC2
			r[4] = p->vcs ? 0x10 + v : 0x10 + v / 4 + (v % 4 > 1);					// AUDC1: TIA channel 0; AUDC3
			r[5] = p->vcs ? 0x10 + cv.snd[1][k - 1] : 0x10 + v / 4 + (v % 4 > 0);	// AUDC2: channel 1; AUDC4
		}
		if (k < lines && !p->vcs && (k - 8 < p->y0 || k - 8 >= p->y0 + p->ny))
			r[0] = shown(p, p->y0)[3];		// beside the picture COLPF2's, the first row's white: the 6502 takes it there
		r[7] = k == lines && end ? 0 : 0xA8;
	}
	cv_t was = cv;
	cv_build_field(&f, lines, p->vcs, end);
	CHECK(!memcmp(&was, &cv, sizeof cv));
	CHECK(f.lines == lines);
	for (size_t i = 0; i < sizeof f; i++) {		// the whole of it: the bytes after the last record, win, next, t untouched
		cases++;
		if (((uint8_t *)&f)[i] != ((uint8_t *)&e)[i]) {
			failures++;
			printf("FAIL %s, %d lines%s: record %zu +%zu is $%02X, want $%02X\n", p->name, lines, end ? ", end" : "",
				i / 8, i % 8, ((uint8_t *)&f)[i], ((uint8_t *)&e)[i]);
			break;
		}
	}
}

static void test_start(void)
{
	static uint8_t top[8192], bot[8192];
	static const uint8_t up[RAW_REGS] = {0xFF, 1, 1, 7, 0xFF, 0xFF, 228, 228, 228, 228};	// PORTA, TRIG0-1, CONSOL, SKSTAT, KBCODE, POT0-3
	cv_t e;
	memset(&e, 0, sizeof e);
	e.top = top, e.bot = bot, e.key = 0xFF;
	memcpy(e.raw, up, sizeof up);
	memset(&cv, 0xA5, sizeof cv);
	cv_start(top, bot);
	for (size_t i = 0; i < sizeof cv; i++) {
		cases++;
		if (((uint8_t *)&cv)[i] != ((uint8_t *)&e)[i]) {
			failures++;
			printf("FAIL cv_start: byte %zu of cv is $%02X, want $%02X\n", i, ((uint8_t *)&cv)[i], ((uint8_t *)&e)[i]);
			break;
		}
	}
	CHECK(cv_row(0) == top && cv_row(101) == top + 4040 && cv_row(102) == top + 0x1000 && cv_row(191) == top + 0x1000 + 3560);
	CHECK(cv_row(192) == bot + 0x16B8 && cv_row(238) == bot + 0x16B8 + 1840);
}

// The sound (tone_frame): without a filter the levels are what the NES's nes_level and the Game Boy's audio_frame made themselves to v0.4.2.23, to the bit
static tone_t tone;
static void tone_same(void)
{
	int off = 0;
	memset(&tone, 0, sizeof tone), memset(&set.mus, 0, sizeof set.mus), tone_set(tone.f);
	for (int n = 0; n < 200; n++) {
		uint8_t nes[262], gb[262];
		int d[262];
		for (int i = 0; i < 262; i++) {
			d[i] = n < 100 ? rand() % 34135 - 17067 : rand() % 1000 - 500;
			int v = 30 + (d[i] * 5 >> 9), g = 30 + (d[i] % 256 * 3 >> 3);
			nes[i] = v < 0 ? 0 : v > 60 ? 60 : v, gb[i] = g < 0 ? 0 : g > 60 ? 60 : g;
		}
		for (cv.k = 0; cv.k < 262; cv.k++) cv.smp[cv.k] = d[cv.k] * 5 >> 2;
		tone_frame(&tone), off += memcmp(cv.snd[0], nes, 262) != 0;
		for (cv.k = 0; cv.k < 262; cv.k++) cv.smp[cv.k] = d[cv.k] % 256 * 48;
		tone_frame(&tone), off += memcmp(cv.snd[0], gb, 262) != 0;
	}
	CHECK(off == 0);
}
// a sine of a levels at hz through them, settled: its size after, in levels (least squares), and how many of a second's levels are at the ends
static int ends;
static double sine(double hz, double a)
{
	double s = 0, c = 0, w = 6.283185307 * hz / 15700;
	int N = 15700 / 262 * 262;
	memset(&tone, 0, sizeof tone), tone_set(tone.f), ends = 0;
	for (int i = 0; i < 2 * N; i++) {
		cv.smp[i % 262] = lrint(a * 128 * sin(w * i));
		if (i % 262 < 261)
			continue;
		cv.k = 262, tone_frame(&tone);
		for (int k = 0; i >= N && k < 262; k++) {
			int v = cv.snd[0][k];
			s += (v - 30) * sin(w * (i - 261 + k)), c += (v - 30) * cos(w * (i - 261 + k)), ends += !v || v >= 60;
		}
	}
	return hypot(s, c) * 2 / N;
}
#define NEAR(x, y, d) do { double got_ = x; cases++; if (fabs(got_ - (y)) > (d)) failures++, printf("FAIL %s:%d: %s is %.2f, not %.2f\n", __FILE__, __LINE__, #x, got_, (double)(y)); } while (0)
static void tone_filters(void)
{
	NEAR(sine(1000, 10), 10, .2);
	set.mus.high = 8; NEAR(sine(100, 20), .8, .3); NEAR(sine(3000, 20), 20, .3);		// 500 Hz: 28 dB down at 100
	set.mus.high = 0, set.mus.low = 7; NEAR(sine(4000, 20), .7, .4); NEAR(sine(100, 20), 20, .3);	// 1 kHz: 24 dB down at 4, and the warp's
	set.mus.low = 0, set.mus.eq[3] = 6; NEAR(sine(500, 5), 5, .2);		// (the equalizer off)
	set.mus.on = 1; NEAR(sine(500, 5), 19.9, .4); NEAR(sine(4000, 5), 5, .3);		// +12 dB is four times
	NEAR(sine(500, 20), 30, .5);				// four times 20 is 80 levels: turned down to the 60 there are, a sine still (the ends are its peaks alone; capped they were three quarters)
	CHECK(ends < 15700 / 8);
	set.mus.eq[3] = 1; NEAR(sine(500, 1), 1.26, .3);		// quiet stays quiet: no gain of its own
	memset(&set.mus, 0, sizeof set.mus);
}

int main(void)
{
	test_start();
	tone_same(), tone_filters();
	for (int i = 0; i < 4; i++) {
		test_dlist(&pics[i]);
		for (int m = 0; m < 4; m++)
			test_records(&pics[i], m & 1 ? 312 : 262, m >> 1);
	}
	printf("test_cvideo: %d cases, %d failures\n", cases, failures);
	return failures != 0;
}
