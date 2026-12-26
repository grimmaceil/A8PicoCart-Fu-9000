// Host test for vis.c, the music player's pictures: each with each palette, on NTSC and PAL, the beat known (a tracker's) and found, over
// 600 fields of a made-up mix: a drum, a bass, a lead and hats, then (field 300 on) all of it cut in and out five times a second, the
// worst case for the flashes; from 500 on C every 25 fields.
//   rows_all_written   a field drawn twice from the same state, over two patterns: the same bytes, lines 0-159 and their words, and nothing
//                      beside them. The pattern goes over the FFT's numbers too (ear's macro), so none is left in the picture
//   flash_limit        a quarter of the picture brighter by 0.1 of white within 6 fields, then darker, or the other way: 3 a second at most
//                      (after WCAG 2.3.1, movement counted; blocks of 4 pixels x 4 lines, which take in both lines of a pair)
//   state_fits         vis_t in mu.vis, and no other byte of mu, cv written but the lines' words
// test_vis FOLDER    the palettes' (tools/a8video)
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "music.h"
#include "visart.h"
#include "ear.h"
static uint8_t fill;
#define ear(e, z)	(ear(e, z), memset(z, fill, 1024))
#include "vis.c"

cv_t cv;
mu_t mu;
#define N		600
#define BLOCKS	(40 * 20)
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

// the picture's blocks, their light: a pixel through GTIA (mode 9 its luminance in COLBK, 11 its hue, 0 black) and the palette
static void see(float *b, const float *y)
{
	memset(b, 0, BLOCKS * sizeof *b);
	for (int r = 0; r < MU_ROWS; r++)
		for (int x = 0; x < 80; x++) {
			int p = win[16 + 40 * r + x / 2] >> (x & 1 ? 0 : 4) & 15, c = mu_line[r] >> 16 & 255;
			b[r / 4 * 20 + x / 4] += y[mu_line[r] >> 8 & 0x80 ? p ? c | p << 4 : 0 : c | p] / 16;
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
		if (up >= BLOCKS / 4 && way != 1 && up >= down) turn[t] = 1, way = 1;
		else if (down >= BLOCKS / 4 && way != -1 && down >= up) turn[t] = 1, way = -1;
	}
	for (int t = 0, n = 0; t < N; t++) {
		n += turn[t] - (t >= hz ? turn[t - hz] : 0);
		if (n > most) most = n;
	}
	return most / 2.f;
}

static void run(int pic, int col, int pal, int known, float *worst)
{
	static cv_t cv0;
	static mu_t mu0;
	static uint8_t one[8192];
	static uint32_t lines[MU_ROWS];
	memset(&cv, 0, sizeof cv), memset(&mu, 0xA5, sizeof mu);
	cv.top = win, cv.k = mu.lines = pal ? 312 : 262, cv.mach = 0x80 | (pal ? VID_M_PAL_ANTIC : VID_M_NTSC_GTIA), cv.y0 = 24, cv.ny = 192;
	mu.voices = col == 6 ? 8 : col + 1;
	vis_open();
	for (int i = 0; i < pic; i++) vis_next();
	for (int i = 0; i < col; i++) vis_colour();
	for (int t = 0; t < N; t++) {
		memcpy(cv.snd[0], mix[pal][t].snd, VID_LINES);
		mu.beat = known ? mix[pal][t].beat : 0, mu.hit = mix[pal][t].hit;
		for (int i = 0; i < mu.voices; i++)
			memcpy(mu.wave[i], mix[pal][t].wave[i & 3], MU_POINTS), mu.vol[i] = 40, mu.note[i] = 60;
		if (t >= 500 && t % 25 == 0) vis_colour();
		memset(cv.col, 0x33, sizeof cv.col);
		cv0 = cv, mu0 = mu;
		memset(win, fill = 0x55, sizeof win), vis_frame(), memcpy(one, win, sizeof win), memcpy(lines, mu_line, sizeof lines);
		cv = cv0, mu = mu0;
		memset(win, fill = 0xAA, sizeof win), vis_frame();
		CHECK(!memcmp(one + 16, win + 16, 40 * MU_ROWS) && !memcmp(lines, mu_line, sizeof lines), "rows_all_written: picture %d palette %d field %d", pic, col, t);
		for (int i = 0; i < 8192; i++)
			CHECK((unsigned)(i - 16) < 40 * MU_ROWS || (one[i] == 0x55 && win[i] == 0xAA), "rows_all_written: picture %d field %d wrote byte %d", pic, t, i);
		for (int i = 0; i < CV_ROWS; i++)		// (a word is PRIOR and COLBK, no more, and one of music.h's two)
			CHECK((unsigned)(i - 24) < MU_ROWS ? !(cv.col[i] & 0xFF0000FF) && (cv.col[i] >> 8 & 0x7F) == 0x41 : cv.col[i] == 0x33333333, "rows_all_written: picture %d field %d row %d: %08x", pic, t, i, cv.col[i]);
		memcpy(cv.col, cv0.col, sizeof cv.col), memcpy(mu0.vis, mu.vis, sizeof mu.vis);
		CHECK(!memcmp(&cv, &cv0, sizeof cv) && !memcmp(&mu, &mu0, sizeof mu), "state_fits: picture %d wrote beside mu.vis", pic);
		memcpy(mu_line, lines, sizeof lines), see(L[t], light[pal]);
		if (known && t)			// (field 0's beat is the first: none before it to measure)
			CHECK(v->e.beats == t / 24 + 1 && (t < 24 || v->e.per == 96), "the known beat: field %d: %d beats, %d quarter fields", t, v->e.beats, v->e.per);
	}
	float n = flashes(pal ? 50 : 60);
	if (n > *worst) *worst = n;
	CHECK(n <= 3, "flash_limit: picture %d palette %d %s %s: %.1f a second", pic, col, pal ? "PAL" : "NTSC", known ? "known" : "found", n);
}

int main(int c, char **a)
{
	(void)c;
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
	float worst[6] = {0};
	for (int i = 0; i < 6 * 7 * 4; i++)
		run(i % 6, i / 6 % 7, i / 42 & 1, i / 84, &worst[i % 6]);
	printf("vis: state %zu of %zu bytes; flashes a second at worst:", sizeof(vis_t), sizeof mu.vis);
	for (int i = 0; i < 6; i++) printf(" %.1f", worst[i]);
	printf(failures ? "; %d FAILED\n" : "; all passed\n", failures);
	return failures != 0;
}
