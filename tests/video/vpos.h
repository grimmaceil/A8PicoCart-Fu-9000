// What a clip must give and where in its sound the video player is, for its
// tests (test_video.c and vsim.c; tests/sim/video_sim.mjs has the same rules
// in its own words): worked out here from the file's description
// (STEM.expect, tests/video/mkclip.py) and the machine's field times, not
// taken from video.c: the rule written a second time, so a slip in either
// copy shows and a fault both share doesn't (test_video.c's step against the
// real ratio and its sound against real time check the rule itself).
//
// The file: a row of records, each a number of sound samples at the file's
// rate and the picture that shows while they play. The machine plays a
// sample a scan line, as a level 0-60 on POKEY's four voices: of an 8-bit
// sample s round(s x 60 / 255); a packed file (its header's byte 7, bit 0)
// has the levels themselves, and so has its .expect (vexp_lvl). The position in the file's sound goes on by `step`
// file samples a machine line (16 bits of fraction, the sample it is in
// plays); after the file's last sample its first again, the fraction
// dropped.
// The step is the machine's, measured: each field but the first is stamped
// when it starts (microseconds, the Pico's 1 MHz timer), and core 0, making
// field N while N - 3 plays, takes the stamp of field N - 4 (fields 5 on). A
// stamp less the one before is a field's time. The last 16 field times that
// fit are kept; with 16 kept the step is
//   rate (mHz) x their sum x 65536 / (16 x lines x 1e9)
// to the nearest (the file's samples in the time of 16 fields, a line), and
// before that what it was: 1.0 at first, so field 21's is the first measured.
// A field time fits when it is under 65,536 us and, if any are kept, within
// 1/8 of their mean (|n x d - sum| <= sum / 8, whole numbers); the first
// stamp has none before it and gives no field time (it counts as one that
// doesn't fit; so does the stamp after a stamp of 0). One that
// doesn't fit is left out. The 8th in a row that doesn't: the kept ones are
// dropped, the measure starts again with the next field time.
#include <stdint.h>
#include <stdlib.h>

#define VEXP_PIC 7872

typedef struct {
	int packed;					// the .A8V's header byte 7 bit 0: the samples here are levels
	uint32_t rate, n, total;	// the sound's rate (mHz), the records, all their samples
	const uint8_t **rec;		// each record: u8 a picture comes with it, u32 samples, the samples, the picture shown
	uint32_t *start;			// its first sample's number (start[n]: total)
} vexp_t;

static inline uint32_t vexp_u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static inline int vexp_load(vexp_t *e, const uint8_t *b, size_t len, int packed)	// 0, or -1: not a .expect file
{
	if (len < 8)
		return -1;
	e->packed = packed;
	e->rate = vexp_u32(b);
	e->n = vexp_u32(b + 4);
	e->rec = malloc(e->n * sizeof *e->rec);
	e->start = malloc((e->n + 1) * sizeof *e->start);
	size_t at = 8;
	e->total = 0;
	for (uint32_t r = 0; r < e->n; r++) {
		if (at + 5 > len)
			return -1;
		e->rec[r] = b + at;
		e->start[r] = e->total;
		e->total += vexp_u32(b + at + 1);
		at += 5 + vexp_u32(b + at + 1) + VEXP_PIC;
	}
	e->start[e->n] = e->total;
	return at == len && e->n ? 0 : -1;
}
static inline uint32_t vexp_rec(const vexp_t *e, uint32_t i)		// the record sample i is in
{
	uint32_t lo = 0, hi = e->n;
	while (hi - lo > 1) {
		uint32_t m = (lo + hi) / 2;
		if (e->start[m] <= i) lo = m; else hi = m;
	}
	return lo;
}
static inline int vexp_new(const vexp_t *e, uint32_t r) { return e->rec[r][0]; }
static inline uint32_t vexp_len(const vexp_t *e, uint32_t r) { return e->start[r + 1] - e->start[r]; }
static inline const uint8_t *vexp_sound(const vexp_t *e, uint32_t r) { return e->rec[r] + 5; }
static inline const uint8_t *vexp_pic(const vexp_t *e, uint32_t r) { return e->rec[r] + 5 + vexp_len(e, r); }
static inline uint8_t vexp_snd(const vexp_t *e, uint32_t i) { uint32_t r = vexp_rec(e, i); return vexp_sound(e, r)[i - e->start[r]]; }
static inline int vexp_lvl(const vexp_t *e, uint32_t i) { int s = vexp_snd(e, i); return e->packed ? s : (int)(s * 60.0 / 255.0 + 0.5); }	// the level sample i plays

// A file's picture as the other standard's GTIA must get it (video.h,
// colortab.h's layout), in this file's words: a pixel at a time, from the
// payload's nibbles to the mapped payload's, where video.c does a byte of
// two lines at once into two windows. tab is vid_colortab[the file's
// standard]: the firmware's own table, shared (32,768 entries a direction
// can't be written out again by hand), so this checks the lookups, the
// windows and the COLBKs, not the table's values: those are test_video.c's
// spot checks against mkcolortab.py's printed rows, and the colours they
// give tools/a8video/tests/test_colortab.py's
static inline void vmap_pic(uint8_t out[VID_PAYLOAD], const uint8_t in[VID_PAYLOAD], const uint8_t *tab)
{
	for (int r = 0; r < VID_ROWS / 2; r++) {
		const uint8_t *cb = in + VID_SCREEN_BYTES + 2 * r;
		int row = (cb[0] >> 4) * 8 + (cb[1] >> 1) % 8;		// tint, brightness / 2
		out[VID_SCREEN_BYTES + 2 * r] = tab[row] & 0xF0;
		out[VID_SCREEN_BYTES + 2 * r + 1] = tab[row] & 0x0E;
		for (int x = 0; x < 2 * VID_LINE_BYTES; x++) {
			int lum = 2 * r * VID_LINE_BYTES + x / 2, hue = lum + VID_LINE_BYTES, sh = x & 1 ? 0 : 4;	// the left pixel: the high nibble
			uint8_t v = tab[128 + row * 256 + (in[lum] >> sh & 15) * 16 + (in[hue] >> sh & 15)];
			out[lum] = (uint8_t)(x & 1 ? out[lum] | v >> 4 : v & 0xF0);
			out[hue] = (uint8_t)(x & 1 ? out[hue] | (v & 15) : v << 4);
		}
	}
}

// Mode 2 (hi-res grey: every line 80 luminances and its own COLBK, its tint)
// on the other standard's GTIA: each luminance l becomes the one the table
// has for a grey pixel of tint 0 over a black hue line (row 0: tab[128 +
// l * 16] >> 4), each line's tint its row entry's (tab[tint * 8] & 0xF0)
static inline void vmap_grey(uint8_t out[VID_PAYLOAD], const uint8_t in[VID_PAYLOAD], const uint8_t *tab)
{
	for (int x = 0; x < VID_SCREEN_BYTES; x++)
		out[x] = (uint8_t)((tab[128 + (in[x] >> 4) * 16] >> 4) << 4 | tab[128 + (in[x] & 15) * 16] >> 4);
	for (int j = 0; j < VID_ROWS; j++)
		out[VID_SCREEN_BYTES + j] = tab[(in[VID_SCREEN_BYTES + j] >> 4) * 8] & 0xF0;
}

typedef struct {
	uint32_t i, frac, step;		// the sample the next line plays, its fraction, the step (both 16.16)
	uint32_t last, kept[16], n, bad;	// the stamp before; the field times kept, oldest first, how many; those in a row that didn't fit
} vpos_t;

static inline void vpos_start(vpos_t *p) { p->i = p->frac = p->last = p->n = p->bad = 0; p->step = 65536; }
// the stamp of the field 4 before the one about to be made (fields 5 on: field 1's is the first there is)
static inline void vpos_stamp(vpos_t *p, uint32_t t, uint32_t rate, uint32_t lines)
{
	uint32_t d = p->last ? t - p->last : 65536;
	int64_t sum = 0;
	p->last = t;
	for (uint32_t k = 0; k < p->n; k++)
		sum += p->kept[k];
	if (d >= 65536 || (p->n && llabs((int64_t)p->n * d - sum) > sum / 8)) {
		if (++p->bad == 8)
			p->n = p->bad = 0;
		return;
	}
	p->bad = 0;
	if (p->n == 16) {
		sum -= p->kept[0];
		for (uint32_t k = 1; k < 16; k++)
			p->kept[k - 1] = p->kept[k];
		p->n = 15;
	}
	p->kept[p->n++] = d;
	sum += d;
	if (p->n == 16) {
		uint64_t den = 16ull * lines * 1000000000ull;
		p->step = (uint32_t)(((uint64_t)rate * (uint64_t)sum * 65536 + den / 2) / den);
	}
}
// the file's sample a machine line plays; then on to the next line's
static inline uint32_t vpos_line(vpos_t *p, uint32_t total)
{
	uint32_t i = p->i;
	p->frac += p->step;
	p->i += p->frac >> 16;
	p->frac &= 0xFFFF;
	if (p->i >= total)
		p->i = p->frac = 0;
	return i;
}
