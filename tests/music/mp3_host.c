/* The MP3 core (FW/mp3) outside the cart, for run_mp3.sh: the session's side of music.h (mu, mu_list), the file's sectors scattered as on the cart, of a file
 * over 2 MB its clusters, with the drive's map; under the address sanitizer what is not the file's is out of bounds.
 *   host TUNE i				the texts, or the refusal (exit 3)
 *   host TUNE e				the fields to its end
 *   host TUNE l FROM LEN		the level from FROM to FROM + LEN ms, dB under a sine at full scale
 *   host TUNE b				a bad file: played to its end, 3,000 fields at most, twice, in a child: refused or played, music.h's promises kept
 *   host TUNE c N				the file cut at 25, 50, 75 and 99.9%, then N times with bytes changed at random: each as b, 300 fields
 *   host TUNE r				(with REF) beside minimp3
 *   host TUNE s FIELDS			a sum of FIELDS fields' outputs, for run_mp3.sh arm
 * LINES 262 (312: a PAL Atari). For the Pico (run_mp3.sh arm) the main below, its BKPTs told to the simulator */
#include <stdlib.h>
#include <string.h>
#include "mp3/mp3.h"

mu_t mu; uint16_t mu_list[MU_SECTORS];
#ifdef __arm__
uint16_t fs_map[4];		/* (files under 2 MB there) */
#define CFG ((const struct { uint32_t size, fields, lines; } *)0x13000000)
#define TELL(n, a, b) do { register uint32_t r0 __asm("r0") = (uint32_t)(a), r1 __asm("r1") = (uint32_t)(b); __asm volatile("bkpt " #n : : "r"(r0), "r"(r1) : "memory"); } while (0)
int main(void)
{
	for (int k = 0; k < MU_SECTORS; k++) mu_list[k] = (k * 2657 + 11) & (MU_SECTORS - 1);
	mu.base = 0x10400000, mu.size = CFG->size, mu.lines = CFG->lines, mu.rate = 15700, mu.songs = 1;
	const char *e = mp3_open(0, 0);
	if (e) TELL(5, e, 0);
	if (mu.lines == VID_LINES_PAL) mu.rate = 15557;
	mp3_song(0);
	for (unsigned i = 0; i < CFG->fields; i++) {
		TELL(1, 0, 0);
		mp3_play(mu.mix, mu.lines);
		TELL(2, mu.mix, mu.lines);
	}
	TELL(3, 0, 0);
	for (;;) ;
}
__attribute__((section(".start"), naked)) void entry(void)
{
	__asm volatile("ldr r0, =0x20042000\n mov sp, r0\n ldr r1, =__bss_start__\n ldr r2, =_end\n movs r3, #0\n1: cmp r1, r2\n bhs 2f\n stmia r1!, {r3}\n b 1b\n2: ldr r0, =main\n bx r0\n .ltorg");
}
#else
#include <math.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#else
#define ASAN_POISON_MEMORY_REGION(p, n) ((void)0)
#define ASAN_UNPOISON_MEMORY_REGION(p, n) ((void)0)
#endif
#define SLOTS 30716
uint16_t fs_map[4 + SLOTS];
static uint8_t *file, *flash; static long size; static const char *path;
#define FAIL(...) do { printf("FAIL %s: ", path), printf(__VA_ARGS__), putchar('\n'), fflush(stdout), _exit(4); } while (0)

static const char *put_open(const uint8_t *d, long n)		/* the file's sectors into the drive, the core's statics cleared (music.c's core_open), its open, its message */
{
	int big = n > MU_SECTORS * 512;
	memset(mu_list, 0x77, sizeof mu_list), memset(fs_map, 0xff, sizeof fs_map), ASAN_POISON_MEMORY_REGION(flash, SLOTS * 512);
	for (long k = 0; k * 512 < n; k++) {
		int m = n - k * 512 < 512 ? n - k * 512 : 512, slot = k * 2657 % 29989 + 15;
		if (big)			/* (piece k / 4's cluster of 4 sectors, somewhere; the map says where each sector is) */
			mu_list[k >> 2] = 83 + (k >> 2) * 5 % 7001 * 4, fs_map[4 + mu_list[k >> 2] + (k & 3)] = slot;
		else
			mu_list[k] = slot;
		ASAN_UNPOISON_MEMORY_REGION(flash + slot * 512, m), memcpy(flash + slot * 512, d + k * 512, m);
	}
	memset(&mp3, 0, sizeof mp3);
	mu.base = (uintptr_t)flash, mu.size = n, mu.lines = getenv("LINES") ? atoi(getenv("LINES")) : 262, mu.rate = 15700;		/* (game_open's, on PAL too) */
	mu.title[0] = mu.author[0] = mu.kind[0] = mu.song = mu.voices = mu.len = 0, mu.songs = 1;		/* (mus_open's) */
	const char *e = mp3_open(0, 0);
	if (mu.lines == VID_LINES_PAL) mu.rate = 15557;		/* (mus_main's: the Atari has told its standard) */
	if (e && (!*e || strlen(e) > 30)) FAIL("the message \"%s\"", e);
	if (!e && (!memchr(mu.title, 0, 40) || !memchr(mu.author, 0, 40) || !memchr(mu.kind, 0, 16) || !mu.kind[0])) FAIL("a text");
	if (!e && (mu.songs != 1 || mu.song || mu.voices || mu.len != 0xFFFF)) FAIL("songs %d, song %d, voices %d, len %d", mu.songs, mu.song, mu.voices, mu.len);
	return e;
}
static void song(void) { mu.end = mu.beat = 0, memset(mu.note, 0, sizeof mu.note), memset(mu.wave, 0, sizeof mu.wave), mp3_song(0); }		/* (core_song's) */
static void field(void)
{
	int end = mu.end;
	mp3_play(mu.mix, mu.lines);
	for (int i = 0; i < mu.lines; i++) if (abs(mu.mix[i]) > 1 << 18) FAIL("an output of %d", mu.mix[i]);
	if (mu.end > 1 || mu.end < end || mu.beat || mu.note[0]) FAIL("end %d, beat %d", mu.end, mu.beat);
}
static int broken(const uint8_t *d, long n, int fields)		/* in a child: 0 played, 3 refused, else its fault */
{
	int st;
	fflush(stdout);
	if (!fork()) {
		alarm(120);
		if (put_open(d, n)) _exit(3);
		for (int k = 0; k < 2; k++) { song(); for (int i = 0; i < fields && !mu.end; i++) field(); }
		field(), field(), _exit(0);
	}
	wait(&st);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

#ifdef REF
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_FLOAT_OUTPUT
#define MINIMP3_NO_SIMD
#include "minimp3.h"
#define N 1024
#define DB(p) (10 * log10((p) * 2 + 1e-20))		/* under a full sine, whose power is 1/2 */
static void fft(double *re, double *im)
{
	for (int i = 1, j = 0; i < N; i++) {
		int b = N >> 1;
		for (; j & b; b >>= 1) j ^= b;
		j ^= b;
		if (i < j) { double t = re[i]; re[i] = re[j], re[j] = t, t = im[i], im[i] = im[j], im[j] = t; }
	}
	for (int l = 2; l <= N; l <<= 1)
		for (int k = 0; k < l / 2; k++) {
			double c = cos(2 * M_PI * k / l), s = -sin(2 * M_PI * k / l);
			for (int i = k; i < N; i += l) {
				int j = i + l / 2; double x = re[j] * c - im[j] * s, y = re[j] * s + im[j] * c;
				re[j] = re[i] - x, im[j] = im[i] - y, re[i] += x, im[i] += y;
			}
		}
}
static double kaiser(double x) { double s = 1, t = 1, y = 9 * sqrt(x < 1 ? 1 - x * x : 0) / 2; for (int k = 1; k < 40; k++) t *= y / k * (y / k), s += t; return s; }
/* Ours to the file's end, and minimp3's own float output, left and right halved and added, low-passed where the core's lines end by a filter of 1,600 samples and
 * looked at in the places of our outputs. The difference in blocks of 1,024 outputs, by frequency: what lies round the cut, where a filter and lines left out
 * can't be the same (a band of the synthesis, 1/64 of the rate, to both sides), is not counted; nor are blocks where minimp3's own goes over twice full scale, before the filter or behind it: the
 * core holds it there */
static int beside(void)
{
	static mp3dec_t d; static float pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]; static double re[N], im[N], dsum[N / 2], *kern;
	int have = 0, room = 1 << 20, total = 0, frames = 0, lost = 0, hz = 0, changed = 0, max = mu.lines * 60 * 700;
	int ms = 0, is = 0, shorts = 0, mixed = 0, parts = 0, odd = 0;
	double *x = calloc(room + 4000, sizeof *x), *o = malloc(max * sizeof *o), *y;
	mp3dec_frame_info_t f;
	uint32_t p = mp3.first;
	song();
	mp3dec_init(&d);
	while (p < size) {
		int n = mp3dec_decode_frame(&d, file + p, size - p, pcm, &f);
		if (!f.frame_bytes) break;
		p += f.frame_bytes;
		if (!n && (f.layer != 3 || !d.header[0] || size - p < 4)) continue;		/* (junk, a tag) */
		if (hz && f.hz != hz) { changed = 1; break; }
		hz = f.hz, frames++, lost += !n;
		if (have + 1152 > room) x = realloc(x, ((room *= 2) + 4000) * sizeof *x), memset(x + have + 2000, 0, (room - have + 2000) * sizeof *x);
		/* where one channel becomes two or two one, minimp3's right one goes on from what it had long ago; here from what is heard */
		if (f.channels == 1 || (p + 4 <= size && file[p + 3] >> 6 == 3))
			for (int i = 0; i < 288 + 960; i += 1 + (i >= 288)) {
				float *a = i < 288 ? d.mdct_overlap[0] + i : d.qmf_state + i - 288, *b = i < 288 ? a + 288 : a + 1;
				*a = *b = f.channels == 1 ? *a : (*a + *b) / 2;
			}
		int m = hdr_frame_samples(d.header[0] ? d.header : file + p - f.frame_bytes);
		for (int i = 0; i < m; i++) x[2000 + have++] = !n ? 0 : f.channels == 1 ? pcm[i] : (pcm[2 * i] + pcm[2 * i + 1]) * .5;
	}
	while (!mu.end && total + mu.lines <= max) {
		uint32_t left = mp3.pos * 2 + mp3.gr;
		field();
		for (int i = 0; i < mu.lines; i++) o[total++] = mu.mix[i] / 32768.;
		if (mp3.pos * 2 + mp3.gr != left && mp3.ok) {
			const gr_t *g = mp3.g[mp3.gr - 1]; int two = mp3.two && (g[0].type != g[1].type || g[0].mixed != g[1].mixed);
			if (getenv("SHOW")) printf("%.3f s: two %d ext %d, types %d %d, mixed %d %d, gain %d %d big %d %d top %d %d %d\n", total / 15700., mp3.two, mp3.ext, g[0].type, g[1].type, g[0].mixed, g[1].mixed, g[0].gain, g[1].gain, g[0].big, g[1].big, mp3.top[0], mp3.top[1], mp3.top[2]);
			ms += mp3.ext >> 1, is += mp3.ext & 1, shorts += g->type == 2, mixed += g->type == 2 && g->mixed, parts += two && !mp3.ext, odd += two && mp3.ext;
		}
	}
	if (!hz) return printf("FAIL %s: minimp3 finds nothing\n", path), 4;
	double per = mp3.step / 65536. * (hz >= 44100 ? 2 : 1), cut = mp3.lim / 1152., top = 0;		/* the file's samples an output; the cut in cycles a sample */
	enum { W = 800, O = 256 };
	kern = malloc((W + 2) * O * sizeof *kern), y = calloc(total + 1, sizeof *y);
	for (int i = 0; i < (W + 2) * O; i++) { double t = i / (double)O; kern[i] = (i ? sin(2 * M_PI * cut * t) / (M_PI * t) : 2 * cut) * kaiser(t / W) / kaiser(0); }
	int end = (have - 2 * 1152) / per;		/* (minimp3 leaves out the last frame before a tag) */
	if (end > total) end = total;
	for (int i = 0; i < end; i++) {
		double t = i * per; int a = ceil(t - W), b = floor(t + W);
		if (a < -2000) a = -2000;
		for (int k = a; k <= b && k < have + 2000; k++) { double z = fabs(t - k) * O; int j = z; y[i] += x[2000 + k] * (kern[j] + (z - j) * (kern[j + 1] - kern[j])); }
		if (fabs(y[i]) > top) top = fabs(y[i]);
	}
	double all = 0, worst = 0, wide = 0, own = 0; int blocks = 0, at = 0, over = 0;
	for (int i = 0; i + N <= end; i += N / 2, blocks++) {
		double s = 0, high = 0;
		for (int k = (i - 200) * per; k < (i + N + 200) * per; k++) if (k >= 0 && k < have && fabs(x[2000 + k]) > high) high = fabs(x[2000 + k]);
		for (int k = 0; k < N; k++) if (fabs(y[i + k]) > high) high = fabs(y[i + k]);
		if (high > 1.99) { over++, blocks--; continue; }
		for (int k = 0; k < N; k++) { double w = .5 - .5 * cos(2 * M_PI * k / N); re[k] = (o[i + k] - y[i + k]) * w, im[k] = y[i + k] * w; }
		fft(re, im);
		for (int k = 0; k < N / 2; k++) {		/* (two real blocks in one: apart again) */
			int m = -k & (N - 1); double f0 = k * (double)mu.rate / N / hz;
			double e = (pow(re[k] + re[m], 2) + pow(im[k] - im[m], 2)) / 4, r = (pow(im[k] + im[m], 2) + pow(re[k] - re[m], 2)) / 4, g = 2 / (N * N * .375) * (k ? 1 : .5);
			wide += e * g, own += r * g, dsum[k] += e * g;
			if (fabs(f0 - cut) > 1 / 64.) s += e * g;
		}
		all += s;
		if (getenv("SHOW") && DB(s) > -65) {
			printf("block %.3f s: %.1f, cut %.0f;", i / 15700., DB(s), cut * hz);
			for (int k = 0; k < N / 2; k++) { int m = -k & (N - 1); double e = (pow(re[k] + re[m], 2) + pow(im[k] - im[m], 2)) / 4 * 2 / (N * N * .375); if (DB(e) > -75) printf(" %.0f %.0f", k * (double)mu.rate / N, DB(e)); }
			puts("");
		}
		if (s > worst) worst = s, at = i;
	}
	if (!blocks) return printf("FAIL %s: %d outputs\n", path, end), 4;
	if (getenv("SHOW")) for (int k = 0; k < N / 2; k += 8) { double s = 0; for (int j = 0; j < 8; j++) s += dsum[k + j]; printf("%5.0f Hz %.1f\n", k * (double)mu.rate / N, 10 * log10(s / blocks * 2 + 1e-20)); }
	int bad = changed || DB(worst) > -60;
	printf("%s%-34s %5d Hz %5d frames (%d lost), peak %.2f, level %5.1f; the difference %.1f dB, in the worst 65 ms %.1f (at %.2f s), the cut too %.1f; granules: middle/side %d, intensity %d, short %d, mixed %d, two kinds %d%s%s; %d blocks too loud\n", bad ? "FAIL " : "",
		strrchr(path, '/') ? strrchr(path, '/') + 1 : path, hz, frames, lost, top, DB(own / blocks), DB(all / blocks), DB(worst), at / (double)mu.rate, DB(wide / blocks), ms, is, shorts, mixed, parts, odd ? ", JOINT AND TWO KINDS" : "", changed ? ", the rate changes" : "", over);
	return bad ? 4 : 0;
}
#endif
int main(int c, char **v)
{
	FILE *f = fopen(path = v[1], "rb");
	int bad = 0, took = 0, r, i, k, cuts[] = {250, 500, 750, 999};
	(void)c, flash = aligned_alloc(512, SLOTS * 512), memset(&mu, 0xa5, sizeof mu), mu.skip = 0;
	fseek(f, 0, SEEK_END), size = ftell(f), rewind(f), file = calloc(size + 1, 1);
	if (fread(file, 1, size, f) != (size_t)size) return 2;
	if (*v[2] == 'b') return r = broken(file, size, 3000), printf("%s: %s\n", path, r == 0 ? "played" : r == 3 ? "refused" : "FAIL"), r == 3 ? 0 : r;
	if (*v[2] == 'c') {
		uint8_t *z = malloc(size + 1);
		for (i = 0; i < 4; i++) { r = broken(file, size * cuts[i] / 1000, 300); if (!r) took++; else if (r != 3) bad++, printf("FAIL %s cut at %d: %d\n", path, cuts[i], r); }
		for (i = 0; i < atoi(v[3]) && size; i++) {		/* (most in the first 20,000 bytes, which 300 fields come to) */
			srand(i * 7919 + size), memcpy(z, file, size);
			for (k = 1 << (i % 10); k--; ) z[(i & 1 ? rand() : rand() % 20000) % size] = rand() & 3 ? rand() >> 7 : (rand() & 1) * 255;
			r = broken(z, size, 300);
			if (!r) took++; else if (r != 3) bad++, printf("FAIL %s seed %d: %d\n", path, i, r);
		}
		return printf("%s: %d of %d played\n", path, took, 4 + atoi(v[3])), bad ? 4 : 0;
	}
	const char *e = put_open(file, size);
	if (e) return printf("refused: %s\n", e), 3;
	if (*v[2] == 'i') return printf("%s|%s|%s\n", mu.title, mu.author, mu.kind), 0;
#ifdef REF
	if (*v[2] == 'r') return beside();
#endif
	song();
	if (*v[2] == 's') {
		uint32_t sum = 0;
		for (i = 0; i < atoi(v[3]); i++) { field(); for (k = 0; k < mu.lines; k++) sum = (sum ^ mu.mix[k]) * 16777619u; }
		return printf("%08x\n", sum), 0;
	}
	for (i = 0; i < 60; i++) field();
	song();		/* (again: the second start finds nothing of the first) */
	if (*v[2] == 'e') { for (i = 0; !mu.end && i < 60 * 3600; i++) field(); return printf("%d\n", i), 0; }
	if (*v[2] == 'l') {
		int from = atoi(v[3]) * mu.rate / 1000, to = from + atoi(v[4]) * mu.rate / 1000; double s = 0;
		for (i = 0; i < to; ) { field(); for (k = 0; k < mu.lines; k++, i++) if (i >= from && i < to) s += pow(mu.mix[k] / 32768., 2); }
		return printf("%.1f\n", 10 * log10(s / (to - from) * 2 + 1e-20)), 0;
	}
	return 2;
}
#endif
