/* The trackers' core (FW/trk) on the PC, for run_trk.sh: the session's side of music.h (mu, mu_list, mu_note) and its mixing loop in C, the tune's
 * sectors scattered as on the cart; under the address sanitizer what is not the tune's, and between two blocks of the arena, is out of bounds.
 *   host TUNE N s|p			N ticks of whole outputs: the voices' states, or the sums. Built with -DREF: the same of the untouched libxmp
 *   host TUNE N f [OUT]		N fields through x_open, x_song, x_play: music.h's promises, tune 0 again the same, the others begun; OUT its outputs
 *   host TUNE N e			every tune of the file, N seconds at most: when mu.end comes, and mu.len
 *   host TUNE N c|z			the file cut at 25, 50, 75%, or N times with bytes changed at random: refused or 150 fields played, each in a child
 * RATE, LINES, ARENA: 15,700, 262, 100,000 (a PC's pointers are twice as long). A refusal: its message, exit 3 */
#ifndef REF
#include "common.h"
#include "mixer.h"
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef time
#endif
#include "common.h"
#include "player.h"
#ifdef REF
#include "mixer.h"
#endif
#include <sys/wait.h>
#include <unistd.h>
static int env(const char *n, int d) { return getenv(n) ? atoi(getenv(n)) : d; }
static void states(struct context_data *c, int fr)
{
	struct player_data *p = &c->p;
	printf("F %d %d %d %d %d %d\n", fr, p->ord, p->row, p->frame, p->speed, p->bpm);
	for (int i = 0; i < p->virt.maxvoc; i++) {
		struct mixer_voice *v = &p->virt.voice_array[i];
		if (v->chn < 0 || !v->vol) continue;
#ifdef REF
		if (v->fidx & FLAG_ACTIVE) printf("V %d %d %d %.3f %.3f\n", v->chn, v->smp, v->vol, (float)v->period, (float)v->pos);
#else
		if (v->flags & VOICE_ACTIVE) printf("V %d %d %d %.3f %.3f\n", v->chn, v->smp, v->vol, v->period, v->pos + v->frac / 65536.0f);
#endif
	}
}
#ifdef REF
time_t time(time_t *t) { return 0; }	/* (libxmp's random seed: ours) */
int main(int argc, char **argv)
{
	int n = atoi(argv[2]), e;
	xmp_context x = xmp_create_context();
	struct context_data *c = (struct context_data *)x;
	xmp_set_player(x, XMP_PLAYER_DEFPAN, 100);
	if ((e = xmp_load_module(x, argv[1]))) return printf("refused %d\n", e), 3;
	xmp_start_player(x, env("RATE", 15700), XMP_FORMAT_MONO);
	xmp_set_player(x, XMP_PLAYER_INTERP, XMP_INTERP_LINEAR);
	for (int fr = 0; fr < n && !xmp_play_frame(x); fr++)
		if (*argv[3] == 's') states(c, fr); else fwrite(c->s.buf32, 4, c->s.ticksize, stdout);
	return 0;
}
#else
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#else
#define ASAN_POISON_MEMORY_REGION(p, n) ((void)0)
#define ASAN_UNPOISON_MEMORY_REGION(p, n) ((void)0)
#endif
mu_t mu; uint16_t mu_list[MU_SECTORS];
uint8_t mu_note(uint32_t hz16)		/* (music.c's: 12 log2(hz16 / 16 / 440) + 69) */
{
	return hz16 < 128 ? 0 : (int)lrintf(69 + 12 * log2f(hz16 / 7040.f));
}
void trk_loop(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, int kind)		/* trk_loop.S's; NEAREST: as the original Hively player */
{
	for (; n--; p += step) {
		int i = (p >> 16) << (kind & 1), j = i + 1 + (kind & 1), x = kind & 2 ? b[i] - 128 : (int8_t)b[i], y = kind & 2 ? b[j] - 128 : (int8_t)b[j];
#ifdef NEAREST
		y = x;
#endif
		*o++ += (x + ((y - x) * (int)(p & 0xffff) >> 16)) * vol;
	}
}
void trk_steps(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, uint32_t inv)
{
	for (; n--; ) { int i = p >> 16, x = (int8_t)b[i]; p += step; *o++ += (x + (p >> 16 == i ? 0 : ((int8_t)b[p >> 16] - x) * (int)((p & 0xffff) * inv >> 16) >> 16)) * vol; }
}
static uint8_t *file, *flash, *ram; static long size; static int arena, hvl, lines;
#define FAIL(...) do { printf("FAIL " __VA_ARGS__), putchar('\n'), fflush(stdout), _exit(4); } while (0)
static const char *put_open(const uint8_t *data, long n)		/* the file's sectors into the drive, then the core's open; its message checked */
{
	const char *e;
	memset(mu_list, 0xff, sizeof mu_list), ASAN_POISON_MEMORY_REGION(flash, MU_SECTORS * 512);
	for (long k = 0; k * 512 < n; k++) {
		int m = n - k * 512 < 512 ? n - k * 512 : 512;
		mu_list[k] = (k * 2657 + 11) & (MU_SECTORS - 1);
		ASAN_UNPOISON_MEMORY_REGION(flash + mu_list[k] * 512, m), memcpy(flash + mu_list[k] * 512, data + k * 512, m);
	}
	memset(&mu, 0xa5, sizeof mu), mu.skip = 0, mu.base = (uintptr_t)flash, mu.size = n, mu.rate = 0, mu.lines = lines;
	hvl = !memcmp(data, "THX", 3) || !memcmp(data, "HVL", 3);
	e = hvl ? hvl_open(ram, arena) : trk_open(ram, arena);		/* (whatever the rate) */
	mu.rate = env("RATE", 15700);
	if (e && (!*e || strlen(e) > 30)) FAIL("the message \"%s\"", e);
	if (e) return e;
	if (!memchr(mu.title, 0, 40) || !memchr(mu.author, 0, 40) || !memchr(mu.kind, 0, 16)) FAIL("a text without its end");
	if (!mu.songs || mu.song >= mu.songs || mu.voices > MU_V) FAIL("songs %d, song %d, voices %d", mu.songs, mu.song, mu.voices);
	return 0;
}
static void song(int k) { if (hvl) hvl_song(k); else trk_song(k); if (mu.end || !mu.len) FAIL("end or no length at a song's start"); }
static uint32_t crc; static int beats, ends, most;
static void field(FILE *o)		/* one field, and what music.h says of it */
{
	memset(mu.note, 0xa5, sizeof mu.note), memset(mu.wave, 0xa5, sizeof mu.wave);
	if (hvl) hvl_play(mu.mix, lines); else trk_play(mu.mix, lines);
	if (~mu.beat & MU_BEATS || mu.end > 1) FAIL("beat %x, end %x", mu.beat, mu.end);
	beats += mu.beat & MU_BEAT, ends += mu.end;
	int i, v;
	for (i = 0; i < lines; i++) {
		int x = mu.mix[i], sum = 0, cut = 0;
		if (x > 1 << 21 || x < -(1 << 21)) FAIL("an output of %d", x);
		crc = (crc ^ x) * 16777619u + (crc >> 15);
		if (abs(x) > most) most = abs(x);
		if (i & 1) continue;
		x = trk_two[TRK_PAST + 2 * i] >> 4;		/* no voice beside those of wave: they add up to the mix, before its filter */
		for (v = 0; v < mu.voices; v++) sum += mu.wave[v][i / 2], cut |= abs(mu.wave[v][i / 2]) >= 127;
		if (!cut && (hvl ? mu.kind[4] < '9' && mu.kind[5] == ' ' : ~trk_ctx->m.quirk & QUIRK_VIRTUAL && trk_ctx->m.mod.chn <= MU_V) && (sum > (x >> 6) + 1 || sum < (x >> 6) - 9)) FAIL("output %d: %d, the voices' sum %d", i, x >> 6, sum);
	}
	for (v = 0; v < mu.voices; v++) if (mu.note[v] > 160) FAIL("note %d", mu.note[v]);
	if (o) fwrite(mu.mix, 4, lines, o);
}
static int broken(const uint8_t *d, long n)		/* in a child: 0 played, 3 refused, else its fault */
{
	int st;
	fflush(stdout);
	if (!fork()) {
		alarm(60);
		if (put_open(d, n)) _exit(3);
		for (int k = 0; k < mu.songs && k < 3; k++) { song(k); for (int i = 0; i < 150; i++) field(0); }
		_exit(0);
	}
	wait(&st);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
int main(int argc, char **argv)
{
	int n = atoi(argv[2]), mode = *argv[3], i, k, bad = 0, took = 0;
	const char *e;
	FILE *f = fopen(argv[1], "rb"), *o = argc > 4 ? fopen(argv[4], "wb") : 0;
	fseek(f, 0, SEEK_END), size = ftell(f), rewind(f);
	if (size > MU_SECTORS * 512) return puts("refused: over 2 MB"), 3;
	file = calloc(size + 4, 1), flash = aligned_alloc(512, MU_SECTORS * 512), arena = env("ARENA", 100000) & ~7, ram = calloc(arena, 1), lines = env("LINES", 262);
	i = fread(file, 1, size, f), memset(ram, 0x5a, arena);
	if (mode == 'c') {
		for (i = 25; i < 100; i += 25) { k = broken(file, size * i / 100); if (k == 0) took++; else if (k != 3) bad++, printf("FAIL cut at %d%%: %d %s\n", i, k, argv[1]); }
		return printf("%d played\n", took), bad ? 4 : 0;
	}
	if (mode == 'z') {
		uint8_t *z = calloc(size + 4, 1);
		for (i = 0; i < n; i++) {
			srand(i * 7919 + size), memcpy(z, file, size);
			for (k = 1 << (i % 6); k--; ) z[(rand() & 1 ? rand() : rand() % 1100) % size] = rand() & 3 ? rand() : (rand() & 1) * 255;	/* (half of them in the header) */
			int r = broken(z, size);
			if (!r) took++; else if (r != 3) bad++, printf("FAIL seed %d: %d %s\n", i, r, argv[1]);
		}
		return printf("%d played\n", took), bad ? 4 : 0;
	}
	if ((e = put_open(file, size))) return printf("refused: %s\n", e), 3;
	if (mode == 's' || mode == 'p') {		/* (ticks of whole outputs, as libxmp's own) */
		static int32_t t[65536];
		song(0), trk_ctx->s.freq = mu.rate;		/* (libxmp's own outputs, not the field's twice as many) */
		for (i = 0; i < n && !xmp_play_frame((xmp_context)trk_ctx); i++) {
			int d = trk_ctx->s.ticksize >> 16, at;
			memset(t, 0, d * 4);
			for (at = 0; at < d; at += k) k = d - at < 262 ? d - at : 262, trk_mix(trk_ctx, t + at, 0, k);
			if (mode == 's') states(trk_ctx, i); else fwrite(t, 4, d, stdout);
		}
		return 0;
	}
	if (mode == 'e') {
		for (k = 0; k < mu.songs; k++) {
			long at = 0;
			for (song(k); !mu.end && at < (long)n * mu.rate; at += lines) field(0);
			printf("%s %s %d/%d %.2f %d%s\n", argv[1], mu.kind, k, mu.songs, at / (float)mu.rate, mu.len, mu.end ? "" : " NO END");
		}
		return 0;
	}
	song(0);
	for (i = 0; i < n; i++) field(o);
	uint32_t c = crc; int b = beats, m = most, en = ends;
	for (k = 1; k < mu.songs; k++) { song(k); for (i = 0; i < 20; i++) field(0); }
	crc = beats = 0, song(0);
	for (i = 0; i < n; i++) field(0);
	if (crc != c || beats != b) FAIL("tune 0 again: %08x %d, not %08x %d", crc, beats, c, b);
	printf("%08x beats %d most %d ended %d songs %d len %d \"%s\" \"%s\"\n", c, b, m, en, mu.songs, mu.len, mu.kind, mu.title);
	return 0;
}
#endif
