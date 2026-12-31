// Host test for vis.c, the music player's pictures: each with each palette, on NTSC and PAL, the beat known (a tracker's) and found, over
// 600 fields of a made-up mix: a drum, a bass, a lead and hats, then (field 300 on) all of it cut in and out five times a second, the
// worst case for the flashes; from 500 on C every 25 fields.
// Each at both heights, over the panel and as a screen saver.
//   rows_all_written   a field drawn twice from the same state, over two patterns: the same bytes, mu.rows lines and their words, and nothing
//                      beside them. The waterfall has its past there: it gets what the buffer
//                      had three fields ago, both times
//   flash_limit        a quarter of the picture brighter by 0.1 of white within 6 fields, then darker, or the other way: 3 a second at most
//                      (after WCAG 2.3.1, movement counted; blocks of 4 pixels x 4 lines, which take in both lines of a pair)
//   state_fits         vis_t in mu.vis, and no other byte of mu (but mix, the FFT's room), cv written but the lines' words
//   scopes             nothing in them stands: silent, all of it is faint; and no two voices have a hue in common, whatever the field
//   sliders            the equalizer's: each knob where its level is, bright on black, in all rows; the spectrum behind dimmer than any knob
//   nothing            the last picture is black, all of it, always
//   turned             a picture turned up by n lines is the same picture, its first n lines last
//   crack              the crack intro's texts: both go to the left, as one reads; the large one's letters are whole, and each climbs and falls over
//                      the arch on its way, by half its own height at least, smoothly
//   even               the static is only that: as dense in every 8 lines of every field, no band, and new in each
//   feet               in every dance a foot is on the floor, 2 rows over it at most, for a third of the loop, and none goes 3 under it, nor the seat of a squat
//   hips               standing, his trousers are at the hips no more than 2 pixels wider than his shirt, and no shirt is seen under them
//   arms               his arms begin at his shirt: from each shoulder to the neck no gap, in every dance
//   head               the dancer's head is on his neck, not before his chest, in every dance, and all of it in the picture
// test_vis FOLDER [PICTURE]    the palettes' (tools/a8video); one picture's fields alone (run_tests.sh runs them side by side; 0: and the rest)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"
#include "visart.h"
#include "ear.h"
#include "vis.c"
#include "font8.h"

cv_t cv;
mu_t mu;
set_t set;
#define N		600
#define BLOCKS	(MU_ROWS / 4 * 20)
static struct { uint8_t snd[VID_LINES], hit, beat; int8_t wave[4][MU_POINTS]; } mix[2][N];
static uint8_t win[8192] __attribute__((aligned(4)));
static float light[2][256], L[N][BLOCKS];
static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL " __VA_ARGS__); putchar('\n'); return; } } while (0)

static void make(int pal)
{
	double ph[3] = {0};
	unsigned seed = 1;
	int lines = pal ? 312 : 262, rate = pal ? 15557 : 15700;
	for (int t = 0; t < N; t++) {
		double f[3] = {65 * pow(2, (t / 24 % 4) * 5 / 12.), 262 * pow(2, (t / 6 % 3) * 4 / 12.), 0}, on = t < 300 || t % 12 < 6;
		mix[pal][t].beat = t % 24 ? MU_BEATS : MU_BEATS | MU_BEAT, mix[pal][t].hit = t % 24 ? t % 6 ? 0 : 6 : 15;
		for (int i = 0; i < lines; i++) {
			f[2] = 40 + 200 * exp(-(t % 24 + i / 312.));
			for (int k = 0; k < 3; k++)
				ph[k] += f[k] / rate, ph[k] -= floor(ph[k]);
			seed = seed * 1103515245 + 12345;
			double w[4] = {(ph[0] < .5 ? .5 : -.5) * on, (ph[1] - .5) * on, sin(2 * M_PI * ph[2]) * exp(-(t % 24) / 6.) * on, ((seed >> 16 & 1023) / 1024. - .5) * exp(-(t % 12) / 3.) * on};
			mix[pal][t].snd[i] = lrint(30 + 29 * (w[0] + w[1] + w[2] + w[3]) / 2.5);
			for (int k = 0; k < 4 && !(i & 1); k++)
				mix[pal][t].wave[k][i / 2] = lrint(120 * w[k]);
		}
	}
}

// the picture's blocks, their light: a pixel through GTIA (mode 9 its luminance in COLBK, 11 its hue, 0 black; a line of text its 4 points, a fine one its 2 of 4 colours) and the palette
static void see(float *b, const float *y)
{
	memset(b, 0, BLOCKS * sizeof *b);
	for (int r = 0; r < mu.rows; r++)
		for (int x = 0; x < 80; x++) {
			int p = win[16 + 40 * r + x / 2] >> (x & 1 ? 0 : 4) & 15, c = mu_line[r] >> 16 & 255;
			if (mu_line[r] >> 12 & 1) {
				const uint8_t f[4] = {c, mu_line[0] >> 24, 14, 0};
				b[r / 4 * 20 + x / 4] += (y[f[p >> 2]] + y[f[p & 3]]) / 32;
				continue;
			}
			b[r / 4 * 20 + x / 4] += mu_line[r] == MU_TEXT ? y[14] * __builtin_popcount(p) / 64 : y[mu_line[r] >> 8 & 0x80 ? p ? c | p << 4 : 0 : c | p] / 16;
		}
}
static float flashes(int hz)			// a second's worst
{
	static uint8_t turn[N];
	int way = 0, most = 0;
	memset(turn, 0, N);
	for (int t = 6; t < N; t++) {
		int up = 0, down = 0;
		for (int i = 0; i < BLOCKS; i++) {
			float a = L[t - 6][i], b = L[t][i];
			up += b - a >= .1f && a < .8f, down += a - b >= .1f && b < .8f;
		}
		if (up >= mu.rows / 4 * 5 && way != 1 && up >= down) turn[t] = 1, way = 1;
		else if (down >= mu.rows / 4 * 5 && way != -1 && down >= up) turn[t] = 1, way = -1;
	}
	for (int t = 0, n = 0; t < N; t++) {
		n += turn[t] - (t >= hz ? turn[t - hz] : 0);
		if (n > most) most = n;
	}
	return most / 2.f;
}

static void start(int pic, int col, int pal, int rows)
{
	memset(&cv, 0, sizeof cv), memset(&mu, 0xA5, sizeof mu);
	strcpy(mu.name, "A name.mod"), strcpy(mu.title, "  a title"), strcpy(mu.author, ""), strcpy(mu.kind, "MOD");
	cv.top = win, cv.k = mu.lines = pal ? 312 : 262, cv.mach = 0x80 | (pal ? VID_M_PAL_ANTIC : VID_M_NTSC_GTIA), cv.y0 = 24, cv.ny = 192;
	mu.voices = col > 5 ? 8 : col + 1, mu.rows = rows, mu.roll = 0;
	vis_open(0);
	for (int i = 0; i < pic; i++) vis_next(1);
	for (int i = 0; i < col; i++) vis_colour(1);
}
static void field(int t, int pal, int known)
{
	memcpy(cv.snd[0], mix[pal][t].snd, VID_LINES);
	mu.beat = known ? mix[pal][t].beat : 0, mu.hit = mix[pal][t].hit;
	for (int i = 0; i < mu.voices; i++)
		memcpy(mu.wave[i], mix[pal][t].wave[i & 3], MU_POINTS), mu.vol[i] = 40, mu.note[i] = 60;
}
static void run(int pic, int col, int pal, int known, int rows, float *worst)
{
	static cv_t cv0;
	static mu_t mu0;
	static uint8_t one[8192];
	static uint32_t lines[MU_ROWS];
	static uint8_t past[3][8192];
	start(pic, col, pal, rows);
	for (int t = 0; t < N; t++) {
		field(t, pal, known);
		if (t >= 500 && t % 25 == 0) vis_colour(1);
		memset(cv.col, 0x33, sizeof cv.col);
		cv0 = cv, mu0 = mu;
		memset(win, 0x55, sizeof win);
		if (pic == VIS_FALL && t > 2) memcpy(win + 16, past[t % 3] + 16, 40 * rows);
		vis_frame(), memcpy(one, win, sizeof win), memcpy(lines, mu_line, sizeof lines);
		cv = cv0, mu = mu0;
		memset(win, 0xAA, sizeof win);
		if (pic == VIS_FALL && t > 2) memcpy(win + 16, past[t % 3] + 16, 40 * rows);
		vis_frame(), memcpy(past[t % 3], win, sizeof win);
		CHECK(!memcmp(one + 16, win + 16, 40 * rows) && !memcmp(lines, mu_line, sizeof lines), "rows_all_written: picture %d palette %d field %d", pic, col, t);
		for (int i = 0; i < 8192; i++)
			CHECK((unsigned)(i - 16) < 40u * rows || (one[i] == 0x55 && win[i] == 0xAA), "rows_all_written: picture %d field %d wrote byte %d", pic, t, i);
		for (int i = 0; i < CV_ROWS; i++)		// (a word is PRIOR and COLBK, no more, and one of music.h's three)
			CHECK((unsigned)(i - 24) < (unsigned)rows ? cv.col[i] == MU_TEXT || (uint16_t)cv.col[i] == 0x1100 || (!(cv.col[i] & 0xFF0000FF) && (cv.col[i] >> 8 & 0x7F) == 0x41) : cv.col[i] == 0x33333333, "rows_all_written: picture %d field %d row %d: %08x", pic, t, i, cv.col[i]);
		memcpy(cv.col, cv0.col, sizeof cv.col), memcpy(mu0.vis, mu.vis, sizeof mu.vis), memcpy(mu0.mix, mu.mix, sizeof mu.mix);
		CHECK(!memcmp(&cv, &cv0, sizeof cv) && !memcmp(&mu, &mu0, sizeof mu), "state_fits: picture %d wrote beside mu.vis", pic);
		memcpy(mu_line, lines, sizeof lines), see(L[t], light[pal]);
		if (known && t)			// (field 0's beat is the first: none before it to measure)
			CHECK(v->e.beats == t / 24 + 1 && (t < 24 || v->e.per == 96), "the known beat: field %d: %d beats, %d quarter fields", t, v->e.beats, v->e.per);
	}
	float n = flashes(pal ? 50 : 60);
	if (n > *worst) *worst = n;
	CHECK(n <= 3, "flash_limit: picture %d of %d lines palette %d %s %s: %.1f a second", pic, rows, col, pal ? "PAL" : "NTSC", known ? "known" : "found", n);
}

static int px(int x, int y) { return win[16 + 40 * y + x / 2] >> (x & 1 ? 0 : 4) & 15; }
static void scopes(void)
{
	for (int col = 0; col < PAL_N; col++)
		for (int pal = 0; pal < 2; pal++)
			for (int nv = 1; nv <= 8; nv++) {
				start(VIS_SCOPE, col, pal, 192), mu.voices = nv;
				for (int t = 0; t < 300; t++) {
					field(t, pal, 1);
					if (t >= 150) memset(mu.wave, 0, sizeof mu.wave), memset(mu.vol, 0, sizeof mu.vol);
					vis_frame();
					int of[16] = {0}, h = 192 / nv;
					for (int y = 0; y < nv * h; y++) {
						int hue = mu_line[y] >> 20 & 15;
						CHECK(col > PAL_RAINBOW || v->col > PAL_RAINBOW || (hue && (!of[hue] || of[hue] == y / h + 1 || pal)), "scopes: %d voices, field %d: line %d has the hue of voice %d", nv, t, y, of[hue] - 1);	// (PAL has two of a hue)
						of[hue] = y / h + 1;
						for (int x = 0; x < 80 && t > 150; x++)
							CHECK(px(x, y) <= 5, "scopes: silent, but luminance %d at %d, %d", px(x, y), x, y);
					}
				}
			}
}
static void sliders(void)
{
	static const int8_t eqs[3][MU_BANDS] = {{0}, {6, -6, 3, -3, 1, -1, 0}, {-6, -6, 6, 6, 6, -6, -6}};
	static uint8_t one[8192];
	for (int s = 0; s < 3; s++)
		for (mu.band = 0, start(0, s, 0, 128); mu.band < MU_BANDS; mu.band++) {
			memcpy(mus_set.eq, eqs[s], MU_BANDS);
			for (int t = 0; t < 40; t++) {
				field(t, 0, 1);
				mu_t m = mu;
				memset(win, 0x55, sizeof win), vis_eq(), memcpy(one, win, sizeof win), mu = m;
				memset(win, 0xAA, sizeof win), vis_eq();
				CHECK(!memcmp(one + 16, win + 16, 40 * 128) && win[15] == 0xAA && win[16 + 40 * 128] == 0xAA, "sliders: rows not all written");
			}
			for (int i = 0; i < MU_BANDS; i++)
				for (int y = 0; y < 112; y++) {
					int k = y - (48 - 8 * eqs[s][i]), want = k < -1 || k > 8 ? -1 : k < 0 || k > 7 ? 0 : k == 3 || k == 4 ? 2 : i == mu.band ? 15 : 10;
					for (int x = 0; want >= 0 && x < 8; x++)
						CHECK(px(3 + 10 * i + x, y) == (x && x < 7 ? want : 0), "sliders: band %d at %d: %d at %d, %d", i, eqs[s][i], px(3 + 10 * i + x, y), 3 + 10 * i + x, y);
				}
			for (int y = 0; y < 112; y++)
				CHECK(px(74, y) <= 7, "sliders: the spectrum is %d bright", px(74, y));
		}
	memset(&mus_set, 0, sizeof mus_set);
}
// deep space: a thing ends inside its box, whatever its turn (cut there, it showed as in a window), and is gone when its time is, on the tallest picture
static void whole(void)
{
	for (int k = 0; k < 16; k++) {
		int w = plan[k].what, r = plan[k].r, c, cut = 0, run = 0;
		if (!w)
			continue;
		for (int t = 0; t < 512; t += 7)
			for (int b = -90; b <= 90; b++)
				for (int a = -90; a <= 90; a++)
					cut += (abs(a) > r || abs(b) > r) && thing(w, a, b, t, &c) > 0;
		CHECK(!cut, "space %d: %d points outside its box", k, cut);
		start(VIS_SPACE, 0, 0, 192), v->u.way = k * 2048 + 2047, space();
		for (int y = 0; y < 192; y++)
			for (int x = 2; x < 80; x++)
				run += px(x, y) && px(x - 1, y) && px(x - 2, y);
		CHECK(run < 3, "space %d: still there in its last field, %d", k, run);
	}
}
static void nothing(void)
{
	start(VIS_NONE, 1, 0, 192);
	for (int t = 0; t < 60; t++) {
		field(t, 0, 1), vis_frame();
		for (int y = 0; y < 192; y++)
			for (int x = 0; x < 80; x++)
				CHECK(!px(x, y) && mu_line[y] == MU_LUM(0), "nothing: something at %d, %d", x, y);
	}
}
static void turned(void)
{
	static uint8_t one[8192];
	uint32_t lines[MU_ROWS];
	for (int pic = 0; pic < VIS_N; pic++)
		for (int n = 1; n < 192; n += 38) {
			start(pic, 1, 0, 192), field(0, 0, 1);
			mu_t m = mu;
			vis_frame(), memcpy(one, win, sizeof win), memcpy(lines, mu_line, sizeof lines), mu = m;
			mu.roll = n, vis_frame();
			for (int y = 0, s = pic == VIS_SPACE || pic == VIS_TOAST || pic == VIS_FALL ? 0 : n; y < 192; y++)		// (these move by themselves: what leaves at the top came in again below)
				CHECK(!memcmp(win + 16 + 40 * y, one + 16 + 40 * ((y + s) % 192), 40) && mu_line[y] == lines[(y + s) % 192], "turned: picture %d by %d: line %d", pic, n, y);
		}
}

static void crack(void)
{
	for (int rows = 128; rows <= 192; rows += 64) {
		int tall = rows > 128 ? 4 : 2, lo = 999, hi = 0, last = 0, col[2][80];
		start(VIS_DEMO, 0, 0, rows);
		for (int t = 0; t <= 192; t++) {
			field(t, 0, 1), vis_frame();
			if (t == 60 || t == 68) {		// the small text's columns, what is lit in them (12 on: a bar is 9 at most): 4 to the left in 8 fields
				memset(col[t > 60], 0, sizeof col[0]);
				for (int y = rows - 26; y < rows; y++)
					for (int x = 0; x < 80; x++) col[t > 60][x] += px(x, y) >= 12;
			}
			if (t < 120) continue;
			int x = 192 - t, up = 0;		// the P of PRESENTS, the text's 25th letter
			while (up < rows && !(px(x, up) >= 12 || px(x + 1, up) >= 12)) up++;
			for (int y = 0; y < 8 * tall && x < 73; y++)
				for (int k = 0; k < 8; k++)
					CHECK((px(x + k, up + y) >= 12) == (font8['P' - 32][y / tall] >> (7 - k) & 1), "crack: %d rows, field %d: the letter at %d, %d isn't whole", rows, t, x, up);
			CHECK(t == 120 || abs(up - last) <= 6, "crack: %d rows, field %d: the letter jumps from line %d to %d", rows, t, last, up);
			last = up, lo = up < lo ? up : lo, hi = up > hi ? up : hi;
		}
		CHECK(hi - lo >= 4 * tall, "crack: %d rows: the letter goes only from line %d to %d on its way", rows, lo, hi);
		int lit = 0;
		for (int x = 0; x < 76; x++) lit += col[1][x];
		CHECK(lit > 40 && !memcmp(col[1], col[0] + 4, 76 * sizeof(int)), "crack: %d rows: the small text doesn't go left", rows);
	}
}
static void even(void)
{
	static uint8_t was[7680];
	start(VIS_SNOW, 1, 0, 192);
	for (int t = 0; t < 600; t++) {
		field(t, 0, 1), vis_frame();
		for (int y = 0, n; y < 192; y += 8) {
			for (int i = n = 0; i < 320; i++) n += __builtin_popcount(win[16 + 40 * y + i]);
			CHECK(n > 1024 && n < 1536, "even: field %d: %d of 2,560 points lit in lines %d to %d", t, n, y, y + 7);
		}
		CHECK(memcmp(was, win + 16, 7680), "even: field %d is the one before", t);
		memcpy(was, win + 16, 7680);
	}
}
static void feet(void)
{
	start(VIS_DANCE, 0, 0, 192);
	for (int d = 0; d < N_DANCES; d++) {
		int on = 0;
		for (int k = 0; k < 256; k++) {
			pt_t p[JOINTS];
			pose(p, d, k << 8, 2 * dances[d].yaw, 40, 91, 60);
			int over = 91 * 16 - (p[FTL].y > p[FTR].y ? p[FTL].y : p[FTR].y);
			CHECK(over > -48, "feet: dance %d at %d/256: a foot %d/16 rows under the floor", d, k, -over);
			CHECK(p[HIP].y + 72 <= 91 * 16 + 48, "feet: dance %d at %d/256: he sits %d/16 rows under the floor", d, k, p[HIP].y + 72 - 91 * 16);
			on += over <= 32;
		}
		CHECK(on >= 85, "feet: dance %d: a foot on the floor for %d/256 of the loop", d, on);
	}
}
static void hips(void)
{
	int stood = 0;
	for (int rows = 128; rows <= 192; rows += 64)
		for (int d = 0; d < N_DANCES; d++)
			for (int k = 0; k < 64; k++) {
				pt_t p[JOINTS];
				int R = rows >> 1, h = R * 5 / 8, shirt = 0, legs = 0;
				start(VIS_DANCE, 0, 0, rows), memset(win, 0, sizeof win);
				pose(p, d, k << 10, 2 * dances[d].yaw, 40, R - 5, h);
				int hip = p[HIP].y >> 4;
				if (p[KNL].y - p[HIP].y < h * 3 || p[KNR].y - p[HIP].y < h * 3)		// (a knee up: a thigh is where it must be)
					continue;
				person(p, R - 5, h), stood++;
				for (int y = (p[NECK].y >> 4) + 3; y <= hip + h / 20; y++) {		// (under his shoulders)
					int a[2] = {80, 80}, b[2] = {0, 0};
					for (int x = 0; x < 80; x++)
						for (int i = 0; i < 2; i++)
							if ((px(x, 2 * y) << 4 | px(x, 2 * y + 1)) == hue(i ? C(5, 0) : C(5, 8))) a[i] = x < a[i] ? x : a[i], b[i] = x + 1;
					CHECK(y <= hip || !b[0], "hips: %d rows, dance %d at %d/64: shirt under the hips", rows, d, k);
					shirt = b[0] - a[0] > shirt ? b[0] - a[0] : shirt, legs = b[1] - a[1] > legs ? b[1] - a[1] : legs;
				}
				CHECK(shirt && legs <= shirt + 2, "hips: %d rows, dance %d at %d/64: the legs start %d pixels wide, the shirt is %d", rows, d, k, legs, shirt);
			}
	CHECK(stood > 400, "hips: he stood in %d", stood);
}
static void arms(void)
{
	for (int rows = 128; rows <= 192; rows += 64)
		for (int d = 0; d < N_DANCES; d++)
			for (int k = 0; k < 256 * 3; k++) {			// (the view as it swings: at either end, and between)
				pt_t p[JOINTS];
				int R = rows >> 1, h = R * 5 / 8, gap = 0;
				start(VIS_DANCE, 0, 0, rows), memset(win, 0xFF, sizeof win);		// (no colour of his)
				pose(p, d, k / 3 << 8, 2 * dances[d].yaw + (k % 3 - 1) * 31, 40, R - 5, h), person(p, R - 5, h);
				for (int s = 0; s < 2; s++)
					for (int i = 0; i <= 16; i++) {
						pt_t *a = p + (s ? SHR : SHL);
						int x = (a->x * (16 - i) + p[NECK].x * i) >> 8, y = (a->y * (16 - i) + p[NECK].y * i) >> 8;
						gap += (px(x, 2 * y) & px(x, 2 * y + 1)) == 15;
					}
				CHECK(gap < 2, "arms: %d rows, dance %d at %d/256: a gap of %d/16 between an arm and the shirt", rows, d, k / 3, gap);
			}
}
static void head(void)
{
	for (int rows = 128; rows <= 192; rows += 64)
		for (int d = 0; d < N_DANCES; d++)
			for (int k = 0; k < 64; k++) {
				pt_t p[JOINTS];
				int R = rows >> 1, h = R * 5 / 8, n = (h * 23 + 30) / 60, top = 0;
				start(VIS_DANCE, 0, 0, rows), memset(win, 0, sizeof win);
				pose(p, d, k << 10, 2 * dances[d].yaw, 40, R - 5, h), person(p, R - 5, h);
				for (int lit = 0; top < R && !lit; top += !lit)		// (nothing over his hair but an arm)
					for (int x = 0; x < 80; x++) {
						int c = px(x, 2 * top) << 4 | px(x, 2 * top + 1);
						lit |= c == hue(C(3, 1)) || c == hue(C(5, 1));
					}
				int chin = top + n - 1, neck = p[NECK].y >> 4;
				CHECK(top > 2 && chin >= neck - 4 && chin <= neck + 3, "head: %d rows, dance %d at %d/64: the hair from row %d, the chin at %d, the neck at %d", rows, d, k, top, chin, neck);
			}
}

// the menu's screen saver, no tune at all: every picture that may come by chance is lit and moves within a second, at any palette, and no more flashes
static void alone(void)
{
	static uint8_t was[7680];
	static const uint8_t want[] = {VIS_FLOW, VIS_TOAST, VIS_SIX, VIS_WARP, VIS_WORKS, VIS_LAVA, VIS_SPACE, VIS_SNOW, VIS_DANCE};
	unsigned seen[2] = {0}, all = 0;
	for (unsigned i = 0; i < sizeof want; i++) all |= 1 << want[i];
	for (int r = 0; r < 200; r++) {
		start(0, 0, r & 1, 192);
		mu.voices = 0, mu.name[0] = mu.title[0] = mu.kind[0] = 0, memset(cv.snd, 0, sizeof cv.snd), memset(mu.wave, 0, sizeof mu.wave), memset(mu.vol, 0, sizeof mu.vol), mu.beat = mu.hit = 0;
		vis_any(r * 40503u >> 3);
		int pic = vis_look() & 255, still = 0, lit = 0;
		CHECK(all >> pic & 1, "alone: picture %d came", pic);
		if (seen[r & 1] >> pic & 1) continue;		// (NTSC and PAL, each once)
		seen[r & 1] |= 1 << pic;
		for (int t = 0; t < N; t++) {
			vis_frame(), see(L[t], light[r & 1]);
			for (int y = lit = 0; y < 192; y++)
				for (int x = 0; x < 80; x++) lit += mu_line[y] == MU_TEXT ? 1 : px(x, y) > 0 || mu_line[y] >> 8 & 0x80;
			still = memcmp(was, win + 16, 7680) ? 0 : still + 1, memcpy(was, win + 16, 7680);
			CHECK(t < 90 || (lit > 20 && still < 60), "alone: picture %d field %d: %d pixels lit, still for %d fields", pic, t, lit, still);
		}
		float n = flashes(r & 1 ? 50 : 60);
		CHECK(n <= 3, "alone: picture %d flashes %.1f a second", pic, n);
	}
	CHECK(seen[0] == all && seen[1] == all, "alone: seen %x, %x of %x", seen[0], seen[1], all);
}

int main(int c, char **a)
{
	for (int s = 0; s < 2; s++) {
		char path[1024];
		uint8_t rgb[768];
		snprintf(path, sizeof path, "%s/%s", a[1], s ? "pal_vbxe126.act" : "ntsc.act");
		FILE *f = fopen(path, "rb");
		if (!f || fread(rgb, 1, 768, f) != 768) return printf("FAIL %s\n", path), 1;
		fclose(f);
		for (int i = 0; i < 256; i++)
			for (int k = 0; k < 3; k++) {
				double x = rgb[3 * i + k] / 255.;
				light[s][i] += (double[]){.2126, .7152, .0722}[k] * (x <= .04045 ? x / 12.92 : pow((x + .055) / 1.055, 2.4));
			}
		make(s);
	}
	float worst[VIS_N] = {0};
	int only = c > 2 ? atoi(a[2]) : -1;
	for (int i = 0; i < VIS_N * PAL_N * 8; i++) {
		int k = i / VIS_N;
		if (only >= 0 && only != i % VIS_N)
			continue;
		run(i % VIS_N, k % PAL_N, k / PAL_N & 1, k / PAL_N & 2, k / PAL_N & 4 ? 192 : 128, &worst[i % VIS_N]);
	}
	if (only < 1)
		scopes(), sliders(), nothing(), whole(), turned(), crack(), even(), feet(), hips(), arms(), head();
	if (only < 0 || only == VIS_N)
		alone();
	printf("vis: state %zu of %zu bytes; flashes a second at worst:", sizeof(vis_t), sizeof mu.vis);
	for (int i = 0; i < VIS_N; i++) printf(" %.1f", worst[i]);
	printf(failures ? "; %d FAILED\n" : "; all passed\n", failures);
	return failures != 0;
}
