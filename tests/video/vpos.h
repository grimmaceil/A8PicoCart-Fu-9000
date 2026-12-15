// What a clip must give and where in its sound the video player is, for its
// tests (test_video.c and vsim.c; tests/sim/video_sim.mjs has the same rules
// in its own words): worked out here from the file's description
// (STEM.expect, tests/video/mkclip.py) and the machine's field times, not
// taken from video.c.
//
// The file: a row of records, each a number of sound samples at the file's
// rate and the picture that shows while they play. The machine plays a
// sample a scan line. The position in the file's sound goes on by `step`
// file samples a machine line (16 bits of fraction, the sample it is in
// plays); after the file's last sample its first again, the fraction
// dropped.
// The step is the machine's, measured: each field but the first is stamped
// when it starts (microseconds, the Pico's 1 MHz timer); the step of field
// N is 1.0 until 16 fields lie between the stamps of fields N - 20 and
// N - 4 (core 0 makes field N while N - 3 plays), then
//   rate (mHz) x (stamp[N - 4] - stamp[N - 20]) x 65536 / (16 x lines x 1e9)
// to the nearest: the file's samples in the time of 16 fields, a line.
#include <stdint.h>
#include <stdlib.h>

#define VEXP_PIC 7872

typedef struct {
	uint32_t rate, n, total;	// the sound's rate (mHz), the records, all their samples
	const uint8_t **rec;		// each record: u8 a picture comes with it, u32 samples, the samples, the picture shown
	uint32_t *start;			// its first sample's number (start[n]: total)
} vexp_t;

static inline uint32_t vexp_u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static inline int vexp_load(vexp_t *e, const uint8_t *b, size_t len)	// 0, or -1: not a .expect file
{
	if (len < 8)
		return -1;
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

typedef struct {
	uint32_t i, frac, step;		// the sample the next line plays, its fraction, the step (both 16.16)
	uint32_t stamp[16], stamps;	// the last 16 fields' stamps, how many there have been
} vpos_t;

static inline void vpos_start(vpos_t *p) { p->i = p->frac = p->stamps = 0; p->step = 65536; }
// the stamp of the field 4 before the one about to be made (fields 5 on: field 1's is the first there is)
static inline void vpos_stamp(vpos_t *p, uint32_t t, uint32_t rate, uint32_t lines)
{
	if (p->stamps >= 16) {
		uint64_t den = 16ull * lines * 1000000000ull;
		p->step = (uint32_t)(((uint64_t)rate * (uint32_t)(t - p->stamp[p->stamps % 16]) * 65536 + den / 2) / den);
	}
	p->stamp[p->stamps++ % 16] = t;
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
