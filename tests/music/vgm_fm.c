/* The YM2612 (FW/vgm/fm.c) at one line a sample beside another, sample for sample; for run_ay.sh.
 *   vgm_fm study FIELDS		(-DSTUDY, with chips/bench/fm.c, fmregs.h in MUS_DIR) the study's made-up tune, fields of 889 samples, after every write what it makes
 *   vgm_fm mame SEED SAMPLES	(with libvgm's emu/cores/fmopn.c, a copy of MAME's fm.cpp) writes by chance to all registers but the SSG-EG's, all algorithms, channels
 *							that clip, both sides, the third channel's own notes, the LFO. First the tables: every phase at every attenuation
 * Says how many samples there were, how many not the same, and in how many a channel was over its 14 bits. Exit 1 where one differs */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vgm.h"
#ifndef STUDY
#include "fmtab.h"
#endif
mu_t mu;
uint8_t mu_note(uint32_t hz16) { return hz16 != 0; }
#define RATE	53267
static fm_t fm;
static int32_t out[VID_LINES];
static int made;				/* samples of this field */
static void w(int p, int r, int v)
#ifdef STUDY
;
void fm_run(int32_t *acc, int n), fm_write(int p, int r, int v), fm_init_chip(void);
#include "fmregs.h"
static void w(int p, int r, int v) { fm_write(p, r, v), fm_w(&fm, made * FM_S, p, r, v); }
static void other(int32_t *a, int n) { fm_run(a, n); for (int i = 0; i < n; i++) a[i] *= 2; }
#else
{
	extern void *chip; void ym2612_write(void *c, uint8_t a, uint8_t v);
	ym2612_write(chip, p * 2, r), ym2612_write(chip, p * 2 + 1, v), fm_w(&fm, made * FM_S, p, r, v);
}
int mame_level(int phase, int att); extern long over;
void *chip, *ym2612_init(void *, uint32_t, uint32_t, void *, void *); void ym2612_reset_chip(void *), ym2612_update_one(void *, uint32_t, int32_t **), ym2612_set_options(void *, uint32_t);
static void other(int32_t *a, int n)
{
	static int32_t l[VID_LINES], r[VID_LINES]; int32_t *b[2] = {l, r};
	ym2612_update_one(chip, n, b);
	for (int i = 0; i < n; i++) a[i] = l[i] + r[i];
}
#endif
static int32_t ref[VID_LINES]; static long all, bad;
#ifdef STUDY
static long over;
#endif
static void go(int n)				/* n samples of both, the field's end where it is full */
{
	while (n) {
		int k = mu.lines - made < n ? mu.lines - made : n;
		other(ref + made, k), made += k, n -= k;
		if (made < mu.lines) continue;
		fm_end(&fm, mu.lines * FM_S), made = 0;
		for (int i = 0; i < mu.lines; i++, all++) if (out[i] != ref[i] * 256 && !bad++) printf("sample %ld: %d, the other %d\n", all, out[i] / 256, ref[i]);
		memset(out, 0, sizeof out);
	}
}
int main(int c, char **v)
{
	(void)c, mu.rate = RATE, mu.lines = 127, fm_song(&fm, RATE * 144), fm.out = out;
#ifdef STUDY
	fm_init_chip(), fm_init();
	for (int i = 0; i < atoi(v[2]); i++) fm_field(i), go(889);
#else
	chip = ym2612_init(0, RATE * 144, RATE, 0, 0), ym2612_reset_chip(chip), ym2612_set_options(chip, 0), srand(atoi(v[2]));
	for (int p = 0; p < 1024; p++) for (int a = 0; a < 1024; a++) {
		int at = fm_tab[p] + a * 16;
		if ((at < 2048 + 832 * 16 ? fm_tab[at / 2] : 0) != mame_level(p, a)) return printf("FAIL the tables: phase %d, attenuation %d\n", p, a), 1;
	}
	w(0, 0x22, 0);			/* (its reset leaves the LFO's level at 0, not at rest) */
	for (int i = 0; i < 6; i++) for (int o = 0; o < 16; o += 4) w(i / 3, 0x50 + o + i % 3, rand() % 32 | (rand() & 192)), w(i / 3, 0x40 + o + i % 3, rand() % 40), w(i / 3, 0xB0 + i % 3, rand() & 63);
	while (all < atol(v[3])) {
		int p = rand() & 1, k = rand() % 3, o = rand() & 12, x = rand() & 255;
		switch (rand() % 14) {
		case 0: case 1: case 2: case 3: w(0, 0x28, (rand() % 7) | (rand() & 1 ? 0xF0 : x & 0xF0)); break;
		case 4: case 5: w(p, 0xA4 + k, x & 63), w(p, 0xA0 + k, rand() & 255); break;
		case 6: w(0, 0xAC + k, x & 63), w(0, 0xA8 + k, rand() & 255); break;
		case 7: w(p, 0x30 + o + k, x); break;
		case 8: w(p, 0x40 + o + k, x % 50); break;
		case 9: w(p, 0x50 + 16 * (rand() & 1) + o + k, rand() & 1 ? x | 24 : x); break;
		case 10: w(p, 0x70 + 16 * (rand() & 1) + o + k, x & (rand() & 1 ? 255 : 0xE7)); break;
		case 11: w(p, 0xB0 + k, x & 63); break;
		case 12: w(p, 0xB4 + k, x | 64 << (rand() & 1)); break;
		case 13: rand() & 3 ? w(0, 0x22, x & 15) : w(0, 0x27, x & 0xC0);
		}
		go(rand() & 3 ? rand() % 12 : rand() % 900);
	}
#endif
	printf("%s%ld samples, %ld not the same; %ld over\n", bad ? "FAIL " : "", all, bad, over);
	return bad != 0;
}
