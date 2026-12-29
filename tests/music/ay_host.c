/* The cores vgm and ay (FW/vgm, FW/ay) outside the cart, for run_ay.sh; X is the core's name (-DX=vgm). The session's side of music.h (mu, mu_list,
 * mu_read, mu_note), the file's sectors scattered as on the cart; under the address sanitizer what is not the file's, and what is behind the
 * core's memory, is out of bounds.
 *   host TUNE i				the texts, songs, voices and length, or the refusal (exit 3)
 *   host TUNE p SONG FIELDS OUT	the outputs, 32 bits each; FIELDS 0: to the tune's end. RATE: other outputs a second (62500: a step a chip tick, a 2 MHz chip's)
 *   host TUNE t SONG FROM LEN HZ...	what is heard from FROM to FROM + LEN ms: a tone within 1 Hz of each HZ, none at a -HZ; n: the voices' notes at FROM; e: the end's field
 *   host TUNE b				a bad file: every song begun, 300 fields, in a child: refused or played, music.h's promises kept
 *   host TUNE c N				the file cut at 25, 50 and 75%, then N times with bytes changed at random: each as b
 * LINES 262 (312: a PAL Atari). For the Pico (run_ay.sh arm) the main below, its BKPTs told to the simulator */
#include <stdlib.h>
#include <string.h>
#include "music.h"
#define J2(a, b) a##b
#define J(a, b) J2(a, b)
#define x_open J(X, _open)
#define x_song J(X, _song)
#define x_play J(X, _play)
const char *x_open(uint8_t *ram, uint32_t n); void x_song(int k), x_play(int32_t *out, int n);

mu_t mu; uint16_t mu_list[MU_SECTORS];
#ifdef __arm__
#define FLASH __attribute__((section(".flashcode"), noinline))		/* (as music.c's: in flash) */
#else
#define FLASH
#endif
FLASH void mu_read(void *to, uint32_t pos, uint32_t n)
{
	for (uint32_t k; n; to = (uint8_t *)to + k, pos += k, n -= k)
		k = 512 - (pos & 511), k = k < n ? k : n, memcpy(to, mu_at(pos), k);
}
FLASH uint8_t mu_note(uint32_t hz16)
{
	static const uint8_t step[12] = {135, 143, 151, 160, 170, 180, 191, 202, 214, 227, 240, 254};
	if (hz16 < 128)
		return 0;
	int n = 31 - __builtin_clz(hz16), m = hz16 >> (n - 7), k = 0;
	while (k < 12 && m >= step[k])
		k++;
	return 12 * (n - 7) + k;
}

#ifdef __arm__
#define CFG ((const struct { uint32_t size, fields, lines, song; } *)0x13000000)
#define TELL(n, a, b) do { register uint32_t r0 __asm("r0") = (uint32_t)(a), r1 __asm("r1") = (uint32_t)(b); __asm volatile("bkpt " #n : : "r"(r0), "r"(r1) : "memory"); } while (0)
int main(void)
{
	extern uint8_t __mu_end[];
	for (int k = 0; k < MU_SECTORS; k++) mu_list[k] = (k * 2657 + 11) & (MU_SECTORS - 1);
	mu.base = 0x10400000, mu.size = CFG->size, mu.lines = CFG->lines, mu.rate = 15700, mu.songs = 1;
	const char *e = x_open(__mu_end, RAM);
	if (e) TELL(5, e, 0);
	mu.rate = mu.lines == VID_LINES_PAL ? 15557 : 15700;
	TELL(6, 0, 0);
	x_song(CFG->song);
	for (unsigned i = 0; i < CFG->fields && !mu.end; i++) {
		TELL(1, 0, 0);
		x_play(mu.mix, mu.lines);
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
extern uint8_t __start_mu_core[], __stop_mu_core[];		/* (run_ay.sh renames the core's .bss so) */
static uint8_t *file, *flash, *ram; static long size; static const char *path;
#define FAIL(...) do { printf("FAIL %s: ", path), printf(__VA_ARGS__), putchar('\n'), fflush(stdout), _exit(4); } while (0)

__attribute__((no_sanitize_address)) static void clear(void) { for (volatile uint8_t *p = __start_mu_core; p < __stop_mu_core; p++) *p = 0; }	/* (between two statics is out of bounds, too) */
static const char *put_open(const uint8_t *d, long n)		/* the file's sectors into the drive, the core's statics cleared (music.c's core_open), its open, its message */
{
	memset(mu_list, 0xff, sizeof mu_list), ASAN_POISON_MEMORY_REGION(flash, MU_SECTORS * 512);
	for (long k = 0; k * 512 < n; k++) {
		int m = n - k * 512 < 512 ? n - k * 512 : 512;
		mu_list[k] = (k * 2657 + 11) & (MU_SECTORS - 1);
		ASAN_UNPOISON_MEMORY_REGION(flash + mu_list[k] * 512, m), memcpy(flash + mu_list[k] * 512, d + k * 512, m);
	}
	clear();
	mu.base = (uintptr_t)flash, mu.size = n, mu.lines = getenv("LINES") ? atoi(getenv("LINES")) : 262, mu.rate = 15700;		/* (game_open's, on PAL too) */
	mu.title[0] = mu.author[0] = mu.kind[0] = mu.song = mu.voices = mu.len = 0, mu.songs = 1;		/* (mus_open's) */
	const char *e = x_open(ram, RAM);
	if (mu.lines == VID_LINES_PAL) mu.rate = 15557;		/* (mus_main's: the Atari has told its standard) */
	if (getenv("RATE")) mu.rate = atoi(getenv("RATE"));
	if (e && (!*e || strlen(e) > 30)) FAIL("the message \"%s\"", e);
	if (!e && (!memchr(mu.title, 0, 40) || !memchr(mu.author, 0, 40) || !memchr(mu.kind, 0, 16) || !mu.kind[0])) FAIL("a text");
	if (!e && (!mu.songs || mu.song >= mu.songs || !mu.voices || mu.voices > MU_V)) FAIL("songs %d, song %d, voices %d", mu.songs, mu.song, mu.voices);
	return e;
}
static void song(int k) { mu.end = mu.beat = 0, memset(mu.note, 0, sizeof mu.note), x_song(k); }		/* (core_song's) */
static void field(void)
{
	static uint8_t mark, unset[MU_V];		/* (a wave that stands still may be the mark once, not three fields on end) */
	mark = mark % 97 + 1, memset(mu.note, 0, sizeof mu.note), memset(mu.wave, mark, sizeof mu.wave);
	x_play(mu.mix, mu.lines);
	for (int i = 0; i < mu.lines; i++)
		if (mu.mix[i] > 1 << 21 || mu.mix[i] < -(1 << 21)) FAIL("an output of %d", mu.mix[i]);
	for (int v = 0; v < mu.voices; v++) {
		if (mu.note[v] > 160) FAIL("note %d", mu.note[v]);
		int k = 0;
		while (k < mu.lines / 2 && mu.wave[v][k] == mark) k++;
		if (unset[v] = k == mu.lines / 2 ? unset[v] + 1 : 0, unset[v] > 2) FAIL("voice %d: no wave", v);
	}
	if (mu.end > 1) FAIL("end %d", mu.end);
}
static int broken(const uint8_t *d, long n)		/* in a child: 0 played, 3 refused, else its fault */
{
	int st;
	fflush(stdout);
	if (!fork()) {
		alarm(60);
		if (put_open(d, n)) _exit(3);
		for (int k = 0; k < mu.songs && k < 3; k++) { song(k ? k : mu.song); for (int i = 0; i < 300; i++) field(); }
		_exit(0);
	}
	wait(&st);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
static double power(const double *x, int n, double hz)		/* of a sine at hz in n outputs under a Hann window: its amplitude squared */
{
	double c = 0, s = 0, w = 2 * M_PI * hz / mu.rate;
	for (int i = 0; i < n; i++) c += x[i] * cos(w * i), s += x[i] * sin(w * i);
	return (c * c + s * s) * 16 / n / n;
}
static int tones(int c, char **v)
{
	int from = (long long)atoi(v[4]) * mu.rate / 1000, n = (long long)atoi(v[5]) * mu.rate / 1000, at = 0, bad = 0;
	double *x = calloc(n + 1, 8), mean = 0, all = 0;
	for (; at < from + n; ) {
		field();
		for (int i = 0; i < mu.lines; i++, at++) if (at >= from && at < from + n) x[at - from] = mu.mix[i], mean += (double)mu.mix[i] / n;
	}
	for (int i = 0; i < n; i++) x[i] = (x[i] - mean), all += x[i] * x[i] * 2 / n, x[i] *= .5 - .5 * cos(2 * M_PI * i / n);
	for (int k = 6; k < c; k++) {		/* a tone: its peak within 1 Hz, 34 dB under the whole at least; or 46 dB down where none must be */
		double hz = atof(v[k]), best = 0, at_hz = 0;
		for (double f = fabs(hz) - 8; f <= fabs(hz) + 8; f += .1) { double p = power(x, n, f); if (p > best) best = p, at_hz = f; }
		double db = 10 * log10(best / (all + 1e-9) + 1e-9);
		if (getenv("SAY")) printf("%s song %s: at %.1f Hz %.1f dB\n", path, v[3], at_hz, db);
		if (hz < 0 ? db > -46 : db < -34 || fabs(at_hz - hz) > 1) printf("FAIL %s song %s: %.1f Hz: the highest near it %.1f, %.1f dB\n", path, v[3], hz, at_hz, db), bad = 4;
	}
	return bad;
}
int main(int c, char **v)
{
	FILE *f = fopen(path = v[1], "rb");
	int bad = 0, took = 0, r, i, k;
	fseek(f, 0, SEEK_END), size = ftell(f), rewind(f);
	if (size > MU_SECTORS * 512) return printf("over 2 MB\n"), 3;		/* (music.c's) */
	file = calloc(size + 1, 1), flash = aligned_alloc(512, MU_SECTORS * 512), ram = aligned_alloc(8, RAM);
	if (fread(file, 1, size, f) != (size_t)size) return 2;
	memset(ram, 0x5a, RAM), memset(&mu, 0xa5, sizeof mu), mu.skip = 0;
	if (*v[2] == 'b') return r = broken(file, size), printf("%s: %s\n", path, r == 0 ? "played" : r == 3 ? "refused" : "FAIL"), r == 3 ? 0 : r;
	if (*v[2] == 'c') {
		uint8_t *z = malloc(size + 1);
		for (i = 25; i < 100; i += 25) { r = broken(file, size * i / 100); if (!r) took++; else if (r != 3) bad++, printf("FAIL %s cut at %d%%: %d\n", path, i, r); }
		for (i = 0; i < atoi(v[3]) && size; i++) {
			srand(i * 7919 + size), memcpy(z, file, size);
			for (k = 1 << (i % 6); k--; ) z[(rand() & 1 ? rand() : rand() % 160) % size] = rand() & 3 ? rand() : (rand() & 1) * 255;		/* (half of them in the header) */
			r = broken(z, size);
			if (!r) took++; else if (r != 3) bad++, printf("FAIL %s seed %d: %d\n", path, i, r);
		}
		return printf("%s: %d of %d played\n", path, took, size ? 3 + atoi(v[3]) : 3), bad ? 4 : 0;
	}
	const char *e = put_open(file, size);
	if (e) return printf("refused: %s\n", e), 3;
	if (*v[2] == 'i') return printf("%s|%s|%s|%d|%d|%d|%d\n", mu.title, mu.author, mu.kind, mu.songs, mu.song, mu.voices, mu.len), 0;
	song(k = atoi(v[3]));
	for (i = 0; i < 60; i++) field();
	song(k);		/* (again: the second start finds nothing of the first) */
	if (*v[2] == 't') return tones(c, v);
	if (*v[2] == 'n') { for (i = 0; i <= atoi(v[4]) * 60 / 1000; i++) field(); for (i = 0; i < mu.voices; i++) printf("%d ", mu.note[i]); return putchar('\n'), 0; }
	if (*v[2] == 'e') { for (i = 0; !mu.end && i < 60 * 600; i++) field(); return printf("%d\n", i), 0; }
	FILE *o = fopen(v[5], "wb");
	for (i = 0; atoi(v[4]) ? i < atoi(v[4]) : !mu.end; i++) field(), fwrite(mu.mix, 4, mu.lines, o);
	return fclose(o);
}
#endif
