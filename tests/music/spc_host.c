/* The Super Nintendo's core (FW/spc) outside the cart, for run_spc.sh: the session's side of music.h (mu, mu_list, mu_read), the file's sectors scattered as on
 * the cart; under the address sanitizer what is not the file's, and what is behind the core's memory, is out of bounds.
 *   host TUNE i				the texts and length, or the refusal (exit 3)
 *   host TUNE t FROM LEN HZ...	what is heard from FROM to FROM + LEN ms: a tone within 1 Hz of each HZ, none at a -HZ; e: the tune's end, in fields; f AT: the level a
 *							field there, dB over the one at 1 s
 *   host TUNE b				a bad file: 300 fields, twice, in a child: refused or played, music.h's promises kept
 *   host TUNE c N				the file cut at 25, 50, 75 and 99.9%, then N times with bytes changed at random: each as b
 *   host TUNE r FIELDS			(with spc_ref.cpp) the level a field beside snes_spc's accurate DSP
 *   host TUNE s FIELDS			a sum of FIELDS fields' outputs, for run_spc.sh arm
 *   host - x SEED N			(with spc_ref.cpp) N machines of random bytes: the processor's memory and registers after a field, beside snes_spc's
 * LINES 262 (312: a PAL Atari). For the Pico (run_spc.sh arm) the main below, its BKPTs told to the simulator */
#include <stdlib.h>
#include <string.h>
#include "spc/spc.h"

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

#ifdef __arm__
#define CFG ((const struct { uint32_t size, fields, lines; } *)0x13000000)
#define TELL(n, a, b) do { register uint32_t r0 __asm("r0") = (uint32_t)(a), r1 __asm("r1") = (uint32_t)(b); __asm volatile("bkpt " #n : : "r"(r0), "r"(r1) : "memory"); } while (0)
static uint8_t ram[SPC_RAM] __attribute__((aligned(4)));
int main(void)
{
	for (int k = 0; k < MU_SECTORS; k++) mu_list[k] = (k * 2657 + 11) & (MU_SECTORS - 1);
	mu.base = 0x10400000, mu.size = CFG->size, mu.lines = CFG->lines, mu.rate = 15700, mu.songs = 1;
	const char *e = spc_open(ram, sizeof ram);
	if (e) TELL(5, e, 0);
	if (mu.lines == VID_LINES_PAL) mu.rate = 15557;
	spc_song(0);
	for (unsigned i = 0; i < CFG->fields; i++) {
		TELL(1, 0, 0);
		spc_play(mu.mix, mu.lines);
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
extern uint8_t __start_mu_spc[], __stop_mu_spc[];		/* (run_spc.sh renames the core's .bss so) */
static uint8_t *file, *flash, *ram; static long size; static const char *path;
#define FAIL(...) do { printf("FAIL %s: ", path), printf(__VA_ARGS__), putchar('\n'), fflush(stdout), _exit(4); } while (0)

__attribute__((no_sanitize_address)) static void clear(void) { for (volatile uint8_t *p = __start_mu_spc; p < __stop_mu_spc; p++) *p = 0; }	/* (between two statics is out of bounds, too) */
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
	const char *e = spc_open(ram, SPC_RAM);
	if (mu.lines == VID_LINES_PAL) mu.rate = 15557;		/* (mus_main's: the Atari has told its standard) */
	if (e && (!*e || strlen(e) > 30)) FAIL("the message \"%s\"", e);
	if (!e && (!memchr(mu.title, 0, 40) || !memchr(mu.author, 0, 40) || !memchr(mu.kind, 0, 16) || !mu.kind[0])) FAIL("a text");
	if (!e && (mu.songs != 1 || mu.song || mu.voices != 8)) FAIL("songs %d, song %d, voices %d", mu.songs, mu.song, mu.voices);
	return e;
}
static void song(void) { mu.end = mu.beat = 0, memset(mu.note, 0, sizeof mu.note), spc_song(0); }		/* (core_song's) */
static void field(void)
{
	static uint8_t mark, unset[MU_V];		/* (a wave that stands still may be the mark once, not three fields on end) */
	mark = (mark + 37) % 97 + 1, memset(mu.wave, mark, sizeof mu.wave);
	spc_play(mu.mix, mu.lines);
	for (int i = 0; i < mu.lines; i++) if (abs(mu.mix[i]) > 1 << 17) FAIL("an output of %d", mu.mix[i]);
	for (int v = 0; v < 8; v++) {
		if (mu.note[v]) FAIL("note %d", mu.note[v]);
		if (unset[v] = mu.wave[v][mu.lines / 2 - 1] == mark ? unset[v] + 1 : 0, unset[v] > 2) FAIL("voice %d: its wave ends early", v);
	}
	if (mu.end > 1 || mu.beat) FAIL("end %d, beat %d", mu.end, mu.beat);
	if (dsp.have < TAPS || dsp.have > TAPS + 6 || cpu.time > 0 || cpu.time < -12 || cpu.dsp < cpu.time - 29 || cpu.dsp > cpu.time + 68) FAIL("%d samples left, the times %d, %d", dsp.have, cpu.time, cpu.dsp);
}
static int broken(const uint8_t *d, long n)		/* in a child: 0 played, 3 refused, else its fault */
{
	int st;
	fflush(stdout);
	if (!fork()) {
		alarm(60);
		if (put_open(d, n)) _exit(3);
		for (int k = 0; k < 2; k++) { song(); for (int i = 0; i < 300; i++) field(); }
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
	int from = atoi(v[3]) * mu.rate / 1000, n = atoi(v[4]) * mu.rate / 1000, at = 0, bad = 0;
	double *x = calloc(n + 1, 8), mean = 0, all = 0;
	for (; at < from + n; ) {
		field();
		for (int i = 0; i < mu.lines; i++, at++) if (at >= from && at < from + n) x[at - from] = mu.mix[i], mean += (double)mu.mix[i] / n;
	}
	for (int i = 0; i < n; i++) x[i] = (x[i] - mean), all += x[i] * x[i] * 2 / n, x[i] *= .5 - .5 * cos(2 * M_PI * i / n);
	for (int k = 5; k < c; k++) {		/* a tone: its peak within 1 Hz, 34 dB under the whole at least; or 46 dB down where none must be */
		double hz = atof(v[k]), best = 0, at_hz = 0;
		for (double f = fabs(hz) - 8; f <= fabs(hz) + 8; f += .1) { double p = power(x, n, f); if (p > best) best = p, at_hz = f; }
		double db = 10 * log10(best / (all + 1e-9) + 1e-9);
		if (hz < 0 ? db > -46 : db < -34 || fabs(at_hz - hz) > 1) printf("FAIL %s: %.1f Hz: the highest near it %.1f, %.1f dB\n", path, hz, at_hz, db), bad = 4;
	}
	return bad;
}
static double level(void) { double m = 0, s = 0; for (int i = 0; i < mu.lines; i++) m += mu.mix[i]; for (int i = 0; i < mu.lines; i++) s += pow(mu.mix[i] - m / mu.lines, 2); return sqrt(s / mu.lines) + 1e-3; }

#ifdef REF
#include "spc/spc_tab.h"
void ref_load(const void *d, long n), ref_run(int samples, short *out); int ref_cpu(uint8_t **ram, int *regs, uint8_t **ops), ref_endx(void);
static int beside(int fields)		/* the two together, field by field; ours is later by a lag of a few samples, the same for every file */
{
	int n = mu.lines, total = 0, had = 0, endx = 0;		/* endx: fields at whose end not the same voices had been through their samples */
	double *a = calloc(fields * n, 8), *r = calloc(fields * 700 + 200, 8), *b = calloc(fields * n, 8);
	uint32_t *at = calloc(fields * n, 4); short s[1400];
	ref_load(file, size), song(), spc.end = 0;		/* (no fade: it has none) */
	for (int i = 0; i < fields; i++) {
		uint32_t p = spc.pos;
		for (int j = 0; j < n; j++, p += spc.step) at[total + j] = had * 32 + (p >> 16) * 32 + (p >> 11 & 31);
		field();
		for (int j = 0; j < n; j++) a[total++] = mu.mix[j];
		ref_run(p >> 16, s), endx += ref_endx() != dsp.reg[ENDX];
		for (int j = 0; j < (int)(p >> 16); j++) r[100 + had++] = (s[2 * j] + s[2 * j + 1]) * .5;
	}
	int best = 0; double least = 1e300, own = 0;
	for (int pass = 0; pass < 2; pass++)
		for (int lag = pass ? best : -30; lag <= (pass ? best : 30); lag++) {		/* the reference by the same filter, lag samples off */
			double e = 0; own = 0;
			for (int i = 0; i < total; i++) {
				const double *p = r + 100 + (at[i] >> 5) + lag; const int16_t *f = fir[at[i] & 31]; double y = 0;
				if (100 + (int)(at[i] >> 5) + lag + 16 < 100 + had && 100 + (int)(at[i] >> 5) + lag >= 0) for (int k = 0; k < 16; k++) y += p[k] * f[k];
				b[i] = y / 32768, e += pow(a[i] - b[i], 2), own += b[i] * b[i];
			}
			if (e < least) least = e, best = lag;
		}
	double top = 0, worst = 0, d, sum = 0, ma = a[0], mb = b[0]; int at_f = 0, counted = 0, over = 0;
	static double la[200000], lb[200000];
	for (int i = 0; i < fields; i++) {		/* each through music.c's high-pass, then the level a field */
		double x = 0, y = 0;
		for (int j = 0; j < n; j++) { double p = a[i * n + j] - ma, q = b[i * n + j] - mb; ma += p / 256, mb += q / 256, x += p * p, y += q * q; }
		la[i] = sqrt(x / n), lb[i] = sqrt(y / n), top = lb[i] > top ? lb[i] : top;
	}
	for (int i = 1; i < fields - 1; i++) if (lb[i] > top / 100) {
		d = 20 * log10((la[i] + 1e-9) / lb[i]), counted++, sum += fabs(d), over += fabs(d) > .5;
		if (fabs(d) > fabs(worst)) worst = d, at_f = i;
	}
	if (getenv("SHOW")) for (int i = 0; i < fields; i++) { double e = 0; for (int j = i * n; j < i * n + n; j++) e += pow(a[j] - b[j], 2); printf("%d %.1f %.1f %.2f %.1f\n", i, la[i], lb[i], 20 * log10((la[i] + 1e-9) / (lb[i] + 1e-9)), sqrt(e / n)); }
	printf("%s%-28s %d fields heard of %d, the level %.3f dB off on average, %.2f at most (field %d), %d over 0.5; the difference %.1f dB down; lag %d; loudest field %.0f; ENDX %d\n", over || !counted ? "FAIL " : "",
		strrchr(path, '/') ? strrchr(path, '/') + 1 : path, counted, fields, counted ? sum / counted : 0, worst, at_f, over, 10 * log10(own / (least + 1e-9)), best, top, endx);
	return over || !counted ? 4 : 0;
}
static int machines(int seed, int count)
{
	int ran = 0, rom = 0, ops = 0; static uint8_t did[256]; uint8_t *u;
	for (int k = 0; k < count; k++) {
		static uint8_t z[0x10200]; uint8_t *m; int g[7], i;
		srand(seed + k), memcpy(z, "SNES-SPC700 Sound File Data v0.30\x1a\x1a\x1b\x1e", 37);
		for (i = 37; i < 0x10200; i++) do z[i] = rand() >> 7; while (z[i] == 0xEF || z[i] == 0xFF || (z[i] == 0x0F && (seed + k) & 1));		/* (SLEEP and STOP end it at once) */
		z[0x1F1] &= 7, z[0x1016C] = 0x20, z[0x100 + 0xFFC0 + 0x3E] = 0xFF, z[0x100 + 0xFFC0 + 0x3F] = 0xC0;		/* no ROM, no echo writes: the DSP leaves the memory alone */
		size = sizeof z, put_open(z, size), ref_load(z, size), song();
		for (i = 0; i < 3; i++) {
			uint32_t p = spc.pos + mu.lines * spc.step; short s[1400];
			field(), ref_run(p >> 16, s);
			if (dsp.reg[FLG] != 0x20) break;		/* (it changed that: the two echoes write other things) */
		}
		if (ref_cpu(&m, g, &u)) { rom++; continue; }
		if (i < 3) continue;
		ran++;
		int o[7] = {cpu.pc, cpu.a, cpu.x, cpu.y, cpu.sp, cpu.psw, cpu.time};
		for (i = 0; i < 65536 && m[i] == ram[i]; i++) ;
		if (i < 65536 || memcmp(o, g, sizeof o)) return printf("FAIL machine %d: memory from %04X (%02X, want %02X); PC %04X A %02X X %02X Y %02X SP %02X PSW %02X time %d, want %04X %02X %02X %02X %02X %02X %d\n", seed + k, i,
			ram[i & 65535], m[i & 65535], o[0], o[1], o[2], o[3], o[4], o[5], o[6], g[0], g[1], g[2], g[3], g[4], g[5], g[6]), 4;
		for (i = 0; i < 256; i++) did[i] |= u[i];
	}
	for (int i = 0; i < 256; i++) ops += did[i];
	return printf("machines %d to %d: %d the same after 3 fields, %d of the 256 instructions in them; %d not to be compared (spc_ref.cpp's edge)\n", seed, seed + count - 1, ran, ops, rom), 0;
}
#endif
int main(int c, char **v)
{
	FILE *f = fopen(path = v[1], "rb");
	int bad = 0, took = 0, r, i, k, cuts[] = {250, 500, 750, 999};
	flash = aligned_alloc(512, MU_SECTORS * 512), ram = aligned_alloc(4, SPC_RAM), memset(&mu, 0xa5, sizeof mu), mu.skip = 0, memset(ram, 0x5a, SPC_RAM);
#ifdef REF
	if (*v[2] == 'x') return machines(atoi(v[3]), atoi(v[4]));
#endif
	fseek(f, 0, SEEK_END), size = ftell(f), rewind(f), file = calloc(size + 1, 1);
	if (fread(file, 1, size, f) != (size_t)size) return 2;
	if (*v[2] == 'b') return r = broken(file, size), printf("%s: %s\n", path, r == 0 ? "played" : r == 3 ? "refused" : "FAIL"), r == 3 ? 0 : r;
	if (*v[2] == 'c') {
		uint8_t *z = malloc(size + 1);
		for (i = 0; i < 4; i++) { r = broken(file, size * cuts[i] / 1000); if (!r) took++; else if (r != 3) bad++, printf("FAIL %s cut at %d: %d\n", path, cuts[i], r); }
		for (i = 0; i < atoi(v[3]) && size; i++) {
			srand(i * 7919 + size), memcpy(z, file, size);
			for (k = 1 << (i % 10); k--; ) z[(i & 1 ? rand() : rand() & 1 ? 0x10100 + rand() % 128 : rand() & 1 ? 0x1F0 + rand() % 16 : 0x100 + rand() % 0x1000) % size] = rand() & 3 ? rand() >> 7 : (rand() & 1) * 255;
			r = broken(z, size);
			if (!r) took++; else if (r != 3) bad++, printf("FAIL %s seed %d: %d\n", path, i, r);
		}
		return printf("%s: %d of %d played\n", path, took, 4 + atoi(v[3])), bad ? 4 : 0;
	}
	const char *e = put_open(file, size);
	if (e) return printf("refused: %s\n", e), 3;
	if (*v[2] == 'i') return song(), printf("%s|%s|%s|%d\n", mu.title, mu.author, mu.kind, mu.len), 0;
#ifdef REF
	if (*v[2] == 'r') return beside(atoi(v[3]));
#endif
	song();
	if (*v[2] == 's') {
		uint32_t sum = 0;
		for (i = 0; i < atoi(v[3]); i++) { field(); for (k = 0; k < mu.lines; k++) sum = (sum ^ mu.mix[k]) * 16777619u; }
		return printf("%08x\n", sum), 0;
	}
	for (i = 0; i < 60; i++) field();
	song();		/* (again: the second start finds nothing of the first) */
	if (*v[2] == 't') return tones(c, v);
	if (*v[2] == 'e') { for (i = 0; !mu.end && i < 60 * 600; i++) field(); return printf("%d\n", i), 0; }
	if (*v[2] == 'f') {
		double l1 = 0;
		for (i = 0; i < atoi(v[3]); i++) { field(); if (i == 60) l1 = level(); }
		return printf("%.1f\n", 20 * log10(level() / l1)), 0;
	}
	return 2;
}
#endif
