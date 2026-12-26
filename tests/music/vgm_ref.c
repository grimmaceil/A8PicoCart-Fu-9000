/* A VGM as the core plays it beside libvgm, for run_ay.sh sega: vgm_ref NAME OUT WAV LEAST [DB]
 *   OUT: ay_host p's outputs, 15,700 a second; WAV: vgm2wav's, 24 bits, two sides, 12 times as many: their mean over an output is what the core makes too.
 * In windows of a quarter of a second two likenesses, 1: the same but for loudness. The spectra's; and the waves', each less its mean, the other up to 3 outputs
 * early or late, by twelfths (it draws lines between a chip's samples): 1 only where all voices began at the same place of their turn. And the core's loudness
 * against the other's. FAIL: a window whose spectra are less alike than LEAST, or, with DB, the whole more than 1 dB away from that. SAY: every window */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N 3925
static void spectrum(const double *x, double *y)		/* the levels of N outputs under a Hann window, 2,048 of them */
{
	static double re[4096], im[4096];
	for (int i = 0, j = 0; i < 4096; i++) {
		re[j] = i < N ? x[i] * (.5 - .5 * cos(2 * M_PI * i / N)) : 0, im[j] = 0;
		int b = 2048;
		while (j & b) j ^= b, b >>= 1;
		j |= b;
	}
	for (int h = 1; h < 4096; h *= 2) for (int k = 0; k < h; k++) {
		double c = cos(M_PI * k / h), s = -sin(M_PI * k / h);
		for (int i = k; i < 4096; i += 2 * h) { double a = re[i + h] * c - im[i + h] * s, b = re[i + h] * s + im[i + h] * c; re[i + h] = re[i] - a, im[i + h] = im[i] - b, re[i] += a, im[i] += b; }
	}
	for (int i = 0; i < 2048; i++) y[i] = i < 6 ? 0 : hypot(re[i], im[i]);		/* (from 23 Hz on) */
}
static int up(const void *a, const void *b) { return (*(double *)a > *(double *)b) - (*(double *)a < *(double *)b); }
int main(int c, char **v)
{
	FILE *f = fopen(v[2], "rb"), *g = fopen(v[3], "rb");
	static uint8_t b[12]; int32_t *a; double *r, *s, least = 2, wave = 0, at = 0, *db; long n, m, k, i, w = 0, quiet = 0;
	if (!f || !g) return printf("FAIL %s: no output\n", v[1]), 1;
	fseek(f, 0, SEEK_END), n = ftell(f) / 4, rewind(f), a = malloc(n * 4), n = fread(a, 4, n, f), r = calloc(n * 12 + 13, 8), s = calloc(n * 12 + 13, 8), db = calloc(n / N + 1, 8);
	if (fread(b, 1, 12, g) != 12) return printf("FAIL %s: no output\n", v[1]), 1;
	while (fread(b, 1, 8, g) == 8 && memcmp(b, "data", 4)) fseek(g, b[4] | b[5] << 8 | b[6] << 16, SEEK_CUR);		/* the chunks up to the data */
	for (m = 0; m < n * 12 && fread(b, 1, 6, g) == 6; m++) for (i = 0; i < 6; i += 3) r[m] += (int32_t)((uint32_t)b[i + 2] << 24 | b[i + 1] << 16 | b[i] << 8) / 256;
	for (i = 0; i < m; i++) s[i + 1] = s[i] + r[i];		/* (a mean is a difference of two) */
	for (m /= 12, k = 4; k + N + 4 < m; k += N) {
		double best = -2, gain, ma = 0, aa = 0;
		for (i = 0; i < N; i++) ma += (double)a[k + i] / N;
		for (i = 0; i < N; i++) aa += (a[k + i] - ma) * (a[k + i] - ma);
		for (int l = -36; l <= 36; l++) {
			double *q = s + k * 12 + l, mr = (q[N * 12] - q[0]) / N / 12, rr = 0, ar = 0, x;
			for (i = 0; i < N; i++) x = (q[i * 12 + 12] - q[i * 12]) / 12 - mr, rr += x * x, ar += x * (a[k + i] - ma);
			if (rr / N < 500. * 500) { quiet++; best = 9; break; }		/* (24 bits: 84 dB down) */
			if (ar / sqrt(aa * rr + 1e-9) > best) best = ar / sqrt(aa * rr + 1e-9);
		}
		if (best > 1.1) continue;
		static double x[N], y[N], X[2048], Y[2048]; double xx = 0, yy = 0, xy = 0;
		for (i = 0; i < N; i++) x[i] = a[k + i] - ma, y[i] = (s[(k + i) * 12 + 12] - s[(k + i) * 12]) / 12;
		spectrum(x, X), spectrum(y, Y);
		for (i = 0; i < 2048; i++) xx += X[i] * X[i], yy += Y[i] * Y[i], xy += X[i] * Y[i];
		xy /= sqrt(xx * yy) + 1e-9, db[w++] = gain = 10 * log10(xx / yy + 1e-12), wave += best;
		if (getenv("SAY")) printf("%s %.2f s: %.4f, wave %.4f, %.2f dB\n", v[1], k / 15700., xy, best, gain);
		if (xy < least) least = xy, at = k / 15700.;
	}
	if (!w) return printf("FAIL %s: nothing to compare\n", v[1]), 1;
	qsort(db, w, 8, up);
	int bad = least < atof(v[4]) || (c > 5 && fabs(db[w / 2] - atof(v[5])) > 1);
	printf("%s%s: %.1f s, %ld silent; alike %.4f at the least (%.1f s), waves %.4f; %.2f dB, from %.2f to %.2f\n", bad ? "FAIL " : "", v[1], m / 15700., quiet, least, at, wave / w, db[w / 2], db[0], db[w - 1]);
	return bad;
}
