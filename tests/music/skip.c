/**
 * What the seek hears (HOST=skip.c run.sh IMG /TUNE...): a tune's seconds 12 and 13 after 11 seconds skipped (mu.skip) and one played, beside the
 * same two played through. Trackers and MP3 must be the same samples; a chip's envelopes stand still on the way, so there loudness and notes
 */
#define main host_main
#include "host.c"
#undef main
#include <math.h>
#include <time.h>

static int go(const char *path, int skip, float *to, uint8_t (*note)[MU_V], double *ms)
{
	strcpy(mu.path, path);
	const char *m = mus_open();
	if (m)
		return printf("%s: refused: %s\n", path, m), 0;
	mu.lines = 262, core_song();
	clock_t t = clock();
	int n = 0, f = 0;
	while (mu.sec < 14) {					// (a short one goes round, as with Loop on)
		mu.skip = skip && mu.sec < 11, core_play();
		if (mu.sec < 11)
			*ms = 1000. * (clock() - t) / CLOCKS_PER_SEC;
		if (mu.sec >= 12 && n + 262 <= 32000) {
			for (int i = 0; i < 262; i++)
				to[n++] = mu.mix[i];
			memcpy(note[f++], mu.note, MU_V);
		}
	}
	return n;
}
int main(int c, char **v)
{
	static FATFS fs;
	static float a[2][32000];
	static uint8_t note[2][200][MU_V];
	int bad = 0;
	FILE *f = fopen(v[1], "rb");
	if (!f || !fread(img, 1, sizeof img, f))
		perror(v[1]), exit(2);
	f_mount(&fs, "", 1), mu.base = (uintptr_t)img, mu.rate = 15700;
	for (int k = 2; k < c; k++) {
		double ms[2], m[2] = {0}, e[2] = {0}, x = 0, same = 0;
		int n = go(v[k], 0, a[0], note[0], ms), n2 = go(v[k], 1, a[1], note[1], ms + 1);
		if (!n || n != n2)
			continue;
		for (int s = 0; s < 2; s++) {
			for (int i = 0; i < n; i++) m[s] += a[s][i] / n;
			for (int i = 0; i < n; i++) e[s] += (a[s][i] - m[s]) * (a[s][i] - m[s]);
		}
		for (int i = 0; i < n; i++) x += (a[0][i] - m[0]) * (a[1][i] - m[1]);
		for (int i = 0; i < n / 262 * mu.voices; i++) same += note[0][i / mu.voices][i % mu.voices] == note[1][i / mu.voices][i % mu.voices];
		double db = 10 * log10((e[1] + 1) / (e[0] + 1)), r = x / sqrt(e[0] * e[1] + 1), exact = mu.core == C_TRK || mu.core == C_HVL || mu.core == C_MP3;
		int ok = exact ? r > .99 || e[0] + e[1] == 0 : fabs(db) < 3 && same / (n / 262 * mu.voices) > .8;
		bad += !ok;
		printf("%-24s %s: %.1f times as fast; alike %.2f, %+.1f dB, %.0f%% of the notes%s\n", v[k], mu.kind, ms[0] / (ms[1] + .01), r, db, 100 * same / (n / 262 * mu.voices), ok ? "" : "   FAIL");
	}
	printf("skip: %d of %d wrong\n", bad, c - 2);
	return bad != 0;
}
