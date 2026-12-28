// Host tests of video.c, the video player's file reader and sound: the
// header's checks (both versions; a mode or a flag bit the version hasn't is
// refused); the made-up clips (tests/video/mkclip.py:
// version 1 files as release v0.3 made them, version 2 files written by the
// converter's a8v.py, packed sound and mode 2 among them) read against what
// they must give (STEM.expect, made
// without the .A8V); files that are cut short or damaged, streams that
// inflate to too little or too much, the stream length's limits; the level
// of every 8-bit sample and of packed sound made here bit by bit (records
// of 1 to 317 samples), the four voices for every level; the fades, out and
// in; the player's image (vplayer.h: its sign-in page, as the cart serves it
// before VID_START); a field's records for both ANTICs' line counts (262,
// 312), the picture at scan lines 32-223 on both, APAC's and mode 2's (mode 9
// on every line, nothing swapped), the fade's end; the colour tables (colortab.h: its
// rules, and rows and pixels of mkcolortab.py's written out here) and their
// use on a file of the other standard (video/vpos.h's vmap_pic, a pixel at
// a time); and each clip on each machine for 640 fields at the
// machine's measured rate (video/vpos.h): the nominal machines, machines 1%
// fast and slow, and one that changes by 1% half way: the sound and the
// pictures at the position the field stamps give, the step against the
// real ratio, the sound's place against real time. (The player, the
// screen's layout and the field order are checked by running them:
// tests/video/vsim.c.)
//   test_video V1NTSC V1PAL [STEM ...]
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "video.h"
#include "vplayer.h"
#include "video/vpos.h"

static int failures, cases;
#define CHECK(c, ...) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); exit(2); }
	fseek(f, 0, SEEK_END);
	*n = (size_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(*n + 1);
	if (fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
	fclose(f);
	return b;
}

// ---- a file in memory, as vid_stream_t reads it
typedef struct { const uint8_t *b; size_t n, pos; int seek_fails; } mem_t;
static int mem_read(void *c, void *buf, uint32_t n)
{
	mem_t *m = c;
	size_t k = m->pos + n <= m->n ? n : m->n - m->pos;
	memcpy(buf, m->b + m->pos, k);
	m->pos += k;
	return (int)k;
}
static int mem_seek(void *c, uint32_t off)
{
	mem_t *m = c;
	if (m->seek_fails || off > m->n)
		return -1;
	m->pos = off;
	return 0;
}
static vid_stream_t vs;
static mem_t mem;
static int open_mem(const uint8_t *b, size_t n)
{
	memset(&vs, 0, sizeof vs);
	mem = (mem_t){ .b = b, .n = n };
	vs.read = mem_read;
	vs.seek = mem_seek;
	vs.ctx = &mem;
	return vid_stream_open(&vs);
}

static void header_cases(void)
{
	uint8_t h[VID_HDR_SIZE] = { 'A', '8', 'V', '1', 1, 0, 1, 0, 0x2F, 0x01, 0, 0, 0x19, 0, 0, 0x01 };
	vid_header_t hd;
	CHECK(vid_parse_header(h, &hd) == VID_OK && hd.ver == 1 && hd.frames == 0x12F && hd.rate == 15699759 && hd.pal == 0,
		"a version 1 header: %u fields, %u mHz", hd.frames, hd.rate);
	h[5] = 1;		// version 1's rate is its standard's line rate, whatever the header's bytes 12-15 (its pictures)
	CHECK(vid_parse_header(h, &hd) == VID_OK && hd.rate == 15556557 && hd.pal == 1, "a version 1 PAL header: %u mHz", hd.rate);
	h[5] = 0;
	static const struct { int at, v, want; const char *what; } bad[] = {
		{ 3, '2', VID_ERR_MAGIC, "magic A8V2" },
		{ 0, 'a', VID_ERR_MAGIC, "magic a8V1" },
		{ 4, 3, VID_ERR_VERSION, "version 3" },
		{ 4, 0, VID_ERR_VERSION, "version 0" },
		{ 5, 2, VID_ERR_FORMAT, "standard 2" },
		{ 6, 0, VID_ERR_VERSION, "mode 0" },
		{ 6, 3, VID_ERR_VERSION, "mode 3" },
		{ 7, 2, VID_ERR_VERSION, "flags 2" },
		{ 7, 3, VID_ERR_VERSION, "flags 3" },
		{ 7, 0x80, VID_ERR_VERSION, "flags $80" },
	};
	for (int ver = 1; ver <= 2; ver++)
		for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
			uint8_t b[VID_HDR_SIZE];
			memcpy(b, h, sizeof b);
			b[4] = (uint8_t)ver;
			b[bad[i].at] = (uint8_t)bad[i].v;
			int r = vid_parse_header(b, &hd);
			CHECK(r == bad[i].want, "version %d, %s: %d, not %d", ver, bad[i].what, r, bad[i].want);
		}
	// mode 2 (hi-res grey) and flag bit 0 (the sound packed) are version 2's: a version 1 file has neither
	for (int ver = 1; ver <= 2; ver++)
		for (int k = 0; k < 4; k++) {
			uint8_t b[VID_HDR_SIZE];
			memcpy(b, h, sizeof b);
			b[4] = (uint8_t)ver; b[6] = (uint8_t)(1 + (k & 1)); b[7] = (uint8_t)(k >> 1);
			int r = vid_parse_header(b, &hd), want = ver == 1 && k ? VID_ERR_VERSION : VID_OK;
			CHECK(r == want && (r || (hd.mode == b[6] && hd.packed == b[7])), "version %d, mode %d, flags %d: %d, not %d (mode %d, packed %d)",
				ver, b[6], b[7], r, want, hd.mode, hd.packed);
		}
	uint8_t z[VID_HDR_SIZE];
	memcpy(z, h, sizeof z);
	memset(z + 8, 0, 4);
	CHECK(vid_parse_header(z, &hd) == VID_ERR_FORMAT, "no fields");
	memcpy(z, h, sizeof z);
	memset(z + 12, 0, 4);
	CHECK(vid_parse_header(z, &hd) == VID_ERR_FORMAT, "no pictures");
	// version 2: bytes 12-15 are the sound's rate, mHz, whatever the standard
	uint8_t v[VID_HDR_SIZE] = { 'A', '8', 'V', '1', 2, 1, 1, 0, 23, 0, 0, 0, 0x40, 0x6B, 0xEE, 0x00 };
	CHECK(vid_parse_header(v, &hd) == VID_OK && hd.ver == 2 && hd.frames == 23 && hd.rate == 15625024 && hd.pal == 1,
		"a version 2 header: %u frames, %u mHz", hd.frames, hd.rate);
	memset(v + 12, 0, 4);
	CHECK(vid_parse_header(v, &hd) == VID_ERR_FORMAT, "version 2: no rate");
	v[15] = 2;		// 2^25 mHz
	CHECK(vid_parse_header(v, &hd) == VID_ERR_FORMAT, "version 2: 33.5 kHz");
	v[15] = 1; v[14] = v[13] = v[12] = 0xFF;
	CHECK(vid_parse_header(v, &hd) == VID_OK && hd.rate == 0x1FFFFFF, "version 2: just under 33.5 kHz");
	memset(v + 8, 0, 4);
	CHECK(vid_parse_header(v, &hd) == VID_ERR_FORMAT, "version 2: no frames");
	CHECK(open_mem(h, 40) == VID_ERR_READ, "a file shorter than its header");
}

// the version 1 clip on its own machine before any stamp (the step 1.0):
// every field, twice round (field 0 again after the last, its picture XORed
// with zeros again), the file's fields one for one
static void clip_cases(const uint8_t *a8v, size_t an, const vexp_t *e)
{
	uint32_t fields = e->n;
	int r = open_mem(a8v, an);
	CHECK(r == VID_OK && vs.hdr.frames == fields && vs.hdr.ver == 1 && vs.hdr.rate == e->rate && fields > 10,
		"open: %d, %u fields, %u mHz (want %u, %u)", r, vs.hdr.frames, vs.hdr.rate, fields, e->rate);
	for (uint32_t i = 0; i < 2 * fields + 3; i++) {
		uint32_t f = i % fields;
		uint8_t audio[VID_LINES];		// (the parameter's size: gcc 13 checks it)
		r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
		CHECK(r == vexp_new(e, f), "field %u (%u of the file): %d, want %d", i, f, r, vexp_new(e, f));
		int bad = vexp_len(e, f) != VID_LINES_NTSC;
		for (uint32_t k = 0; k < VID_LINES_NTSC; k++)
			bad += audio[k] != vexp_lvl(e, e->start[f] + k);
		CHECK(!bad, "field %u: its sound's levels", i);
		CHECK(memcmp(vs.payload, vexp_pic(e, f), VID_PAYLOAD) == 0, "field %u: its picture", i);
	}
}

// the windows and COLBKs a machine (its GTIA: gpal) gets from the stream's
// picture, as video_run makes them, against the picture mapped a pixel at a
// time (vpos.h's vmap_pic, mode 2's vmap_grey: the same table, its own
// lookups). Mode 2 has one window, nothing swapped
static const uint8_t *win_line(const uint8_t *w, int j) { return w + (j < 102 ? j * VID_LINE_BYTES : 0x1000 + (j - 102) * VID_LINE_BYTES); }
static void show_cases(const char *what, int gpal)
{
	static uint8_t win[2][VID_WIN_SIZE], raw[VID_PAYLOAD], want[VID_PAYLOAD];
	uint8_t cb[VID_ROWS];
	int fpal = vs.hdr.pal, bad[2] = { 0, 0 }, grey = vs.hdr.mode == VID_MODE_GREY;
	const uint8_t *map = fpal != gpal ? vid_colortab[fpal] : NULL;
	const uint8_t *colbk = vs.payload + VID_SCREEN_BYTES;
	memcpy(raw, vs.payload, VID_PAYLOAD);
	memcpy(want, raw, VID_PAYLOAD);
	if (grey)
		vid_fill_grey(win[0], cb, vs.payload, map);
	else
		vid_fill_screen(win[0], win[1], vs.payload, map);
	if (map) {
		if (grey)
			vmap_grey(want, raw, map);
		else {
			vid_map_colbk(cb, colbk, map);
			vmap_pic(want, raw, map);
		}
		colbk = cb;
	}
	CHECK(memcmp(raw, vs.payload, VID_PAYLOAD) == 0, "%s: the stream's picture changed", what);
	for (int j = 0; j < VID_ROWS; j++)
		for (int sw = 0; sw < 2 - grey; sw++)
			bad[sw] += memcmp(win_line(win[sw], j ^ sw), want + j * VID_LINE_BYTES, VID_LINE_BYTES) != 0;
	CHECK(!bad[0] && !bad[1] && !memcmp(colbk, want + VID_SCREEN_BYTES, VID_ROWS), "%s: %d wrong screen lines, %d swapped, or the COLBKs", what, bad[0], bad[1]);
}

// A file on a machine: RUN machine fields of n lines (the file a dozen times
// round), field N lasting per[N >= change] ns as the Pico's timer sees it.
// As video_run does, field N (5 on) is made after the stamp of field N - 4
// (whole microseconds: the timer's) goes to vid_stream_clock. Against
// vpos.h's position, worked out from the same stamps: every line's sample,
// whether a picture came in, the picture shown (the record the field's last
// line is in: the sound is the clock, the pictures keep its time).
// And against the machine itself, not the model:
//  - the step is 1.0 until 16 fields are measured (field 21), then within a
//    last bit of the real ratio, the file's rate x the machine's line time,
//    and at most two neighbouring values while the machine is steady; 20
//    fields after a change of the machine's rate it is the new one (16
//    measured, 4 the ring's);
//  - a file of the machine's own standard on a nominal machine: exactly
//    1.0 all the time, the file's samples one for one;
//  - the sound's place in real time: from field 21 on (and again from 20
//    fields after the change) the samples played are the file's rate x the
//    time gone, to 2 samples, a sample a round of the file (the fraction
//    dropped at its end) and the step's last half bit (7.6 ppm of the
//    lines). The position is read from the stream's own state.
// Field times that aren't the machine's (bad_n fields from bad_at take
// twice, as after the 6502's resync or an underrun; `stale`: that field's
// stamp is the one before's again) must be left out of the measure: all the
// checks above hold through them, the step in its last bit as if nothing
// had happened (real time is counted on from after them: the sound doesn't
// catch up what the machine lost). A machine that changes by more than the
// 1/8 a field time may be off: the old step, to the bit, until 28 fields
// after (8 that don't fit, 16 measured, the ring's 4), then the new one.
#define RUN 640
static uint32_t stream_at(const vexp_t *e)	// the sample the next line plays (the file's end: its total)
{
	uint32_t r = vs.rec - 1, i = e->start[r] + vexp_len(e, r) - vs.left - vs.len + vs.at;
	return i < e->total ? i : e->total;
}
static void stream_cases(const char *file, const char *mach, const uint8_t *a8v, size_t an, const vexp_t *e, int n, const double per[2], uint32_t change,
	uint32_t bad_at, uint32_t bad_n, uint32_t stale)
{
	char what[96];
	snprintf(what, sizeof what, "%s, %s", file, mach);
	double ideal[2] = { e->rate * per[0] * 65536 / (n * 1e12), e->rate * per[1] * 65536 / (n * 1e12) };
	int own = fabs(ideal[0] - 65536) < 0.1 && per[0] == per[1];
	double by = fabs(per[1] / per[0] - 1);
	uint32_t settle = by > 0.125 ? VID_REJ + VID_AVG + VID_RING : VID_AVG + VID_RING;
	static uint32_t stamp[RUN + 1];
	static double tns[RUN + 1];
	double t = 4294960000.0 * 1000;		// (the timer's 32 bits go round 7 ms into the run: field 1's stamp is 9,392 or so)
	for (uint32_t N = 0; N <= RUN; N++) {
		tns[N] = t;
		stamp[N] = (uint32_t)(uint64_t)(t / 1000);
		t += per[N >= change] * (N >= bad_at && N < bad_at + bad_n ? 2 : 1);
	}
	if (stale < RUN)
		stamp[stale] = stamp[stale - 1];
	int r = open_mem(a8v, an);
	CHECK(r == VID_OK && vs.hdr.rate == e->rate && vs.hdr.frames == e->n, "%s: open: %d", what, r);
	vpos_t p;
	vpos_start(&p);
	uint32_t prev = UINT32_MAX, rounds = 0, lo = UINT32_MAX, hi = 0, conv = 0, last = 0;		// last: the line before's sample
	double anchor_u = 0, anchor_t = 0, worst = -99, lag_u = 0, lag_t = 0, lag = 0;
	uint32_t anchor = 0, anchor_rounds = 0;
	for (uint32_t N = 0; N < RUN; N++) {
		uint8_t audio[VID_LINES];
		int want_pic = 0, bad = 0, h = N >= change;
		uint32_t at0 = N ? stream_at(e) : 0;
		if (N && at0 == e->total) { at0 = 0; rounds++; }	// (the last line played the file's last sample)
		else if (N && at0 < prev) rounds++;
		prev = at0;
		// the sound's place against real time, from the measured step's first field on
		if (N == bad_at)
			anchor = 0;
		if (N == change) {		// while the change comes in the sound lags the machine: how far, when the step is there
			lag_u = (double)rounds * e->total + at0; lag_t = tns[N]; anchor = 0;
		}
		if (N == change + settle)
			lag = (double)rounds * e->total + at0 - lag_u - e->rate * (tns[N] - lag_t) / 1e12;
		if (N == 21 || N == change + settle || N == bad_at + bad_n) { anchor = N; anchor_u = (double)rounds * e->total + at0; anchor_t = tns[N]; anchor_rounds = rounds; }
		if (anchor) {
			double d = fabs((double)rounds * e->total + at0 - anchor_u - e->rate * (tns[N] - anchor_t) / 1e12);
			double tol = 2 + (rounds - anchor_rounds) + (double)(N - anchor) * n * 7.7e-6;
			if (d - tol > worst) worst = d - tol;
			CHECK(d <= tol, "%s: field %u: the sound is %.1f samples from its place in real time (%.1f allowed)", what, N, d, tol);
		}
		if (N > VID_RING) {
			vpos_stamp(&p, stamp[N - VID_RING], e->rate, (uint32_t)n);
			vid_stream_clock(&vs, stamp[N - VID_RING], n);
		}
		r = vid_stream_next(&vs, audio, n);
		CHECK(vs.step == p.step, "%s: field %u: step %u, the stamps give %u", what, N, vs.step, p.step);
		if (N < 21)
			CHECK(vs.step == 65536, "%s: field %u: step %u before 16 fields are measured", what, N, vs.step);
		else if (N < change || N >= change + settle) {
			CHECK(fabs(vs.step - ideal[h]) < 1, "%s: field %u: step %u, the machine's ratio is %.2f", what, N, vs.step, ideal[h]);
			if (!conv && h) { conv = N; lo = UINT32_MAX; hi = 0; }
			if (vs.step < lo) lo = vs.step;
			if (vs.step > hi) hi = vs.step;
			CHECK(hi - lo <= 1, "%s: field %u: the step wanders, %u to %u", what, N, lo, hi);
		} else if (by > 0.125)	// too far for a field time to fit: the old step until the measure has started again
			CHECK(fabs(vs.step - ideal[0]) < 1, "%s: field %u: step %u, still %.2f until field %u", what, N, vs.step, ideal[0], change + settle);
		else					// the change comes in: between the old ratio and the new
			CHECK(vs.step > fmin(ideal[0], ideal[1]) - 1 && vs.step < fmax(ideal[0], ideal[1]) + 1, "%s: field %u: step %u between %.2f and %.2f", what, N, vs.step, ideal[0], ideal[1]);
		if (own)
			CHECK(vs.step == 65536, "%s: field %u: step %u on the file's own machine", what, N, vs.step);
		for (int k = 0; k < n; k++) {
			uint32_t i = vpos_line(&p, e->total), rec = vexp_rec(e, i);
			bad += audio[k] != vexp_lvl(e, i);
			if ((N == 0 && k == 0) || i < last || rec != vexp_rec(e, last))		// a record's first sample played: its picture comes in
				want_pic |= vexp_new(e, rec);
			if (own && i != (uint32_t)(((uint64_t)N * n + k) % e->total)) bad++;
			last = i;
		}
		CHECK(r == want_pic, "%s: field %u: %d, want %d", what, N, r, want_pic);
		CHECK(!bad, "%s: field %u: %d wrong samples", what, N, bad);
		CHECK(memcmp(vs.payload, vexp_pic(e, vexp_rec(e, last)), VID_PAYLOAD) == 0, "%s: field %u: its picture (record %u)", what, N, vexp_rec(e, last));
		if (r == 1)
			show_cases(what, n == VID_LINES_PAL);
	}
	printf("%s: the machine's ratio %.2f/65536", what, ideal[0]);
	if (change < RUN)
		printf(", %.2f from field %u: the step there by field %u, the sound %+.1f samples against real time on the way", ideal[1], change, conv, lag);
	printf("; the step %u to %u at the end, %u rounds of the file, the sound at most %.1f samples inside its allowance in real time\n", lo, hi, rounds, -worst);
	CHECK(change >= RUN || (conv == change + settle && fabs(lag) < by * settle * n * fmax(ideal[0], ideal[1]) / 65536 + 4), "%s: the step isn't there %u fields after the change (field %u, the sound %+.1f samples)", what, settle, conv, lag);
}

// vid_stream_clock by itself, a PAL machine's stamps (20,056 us a field,
// rate 15,556,557 mHz: step 65536): which field times it keeps
static uint32_t clock_run(uint32_t t, uint32_t d, int n)	// n more stamps d apart from t on: the last
{
	for (int i = 0; i < n; i++)
		vid_stream_clock(&vs, t += d, VID_LINES_PAL);
	return t;
}
static void clock_cases(void)
{
	static const uint8_t h[VID_HDR_SIZE] = { 'A', '8', 'V', '1', 2, 1, 1, 0, 1, 0, 0, 0, 0x8D, 0x5F, 0xED, 0x00 };
	const uint32_t D = 20056, T0 = 5000000;
	uint32_t t;
#define OPEN() (open_mem(h, sizeof h), vs.step = 12345)	/* (a step that no measure gives: any change shows) */
	// the first stamp has none before it: 16 field times are 17 stamps
	OPEN();
	t = clock_run(T0 - D, D, 16);
	CHECK(vs.step == 12345 && vs.tn == 15 && vs.rej == 0, "16 stamps: step %u, %u kept", vs.step, vs.tn);
	t = clock_run(t, D, 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D, "17 stamps: step %u, sum %u", vs.step, vs.sum);
	// a first stamp under 65,536 (the timer has just gone round, or the video starts 60 ms after power-on) isn't a
	// field time either: 17 stamps all the same
	OPEN();
	t = clock_run(40000 - D, D, 16);
	CHECK(vs.step == 12345 && vs.tn == 15, "a small first stamp: step %u a stamp early, %u kept", vs.step, vs.tn);
	clock_run(t, D, 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D, "a small first stamp: step %u, sum %u", vs.step, vs.sum);
	// a stamp of 0 (a microsecond in 71 minutes) reads as none before the next: that field time is lost, no more
	OPEN();
	t = clock_run(0u - 17 * D, D, 17);		// (the 17th stamp is 0)
	CHECK(t == 0 && vs.step == 65536 && vs.sum == 16 * D && vs.rej == 0, "to a stamp of 0: step %u, sum %u", vs.step, vs.sum);
	clock_run(t, D, 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D && vs.rej == 1, "the stamp after 0: sum %u, %u in a row", vs.sum, vs.rej);
	clock_run(D, D, 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D && vs.rej == 0, "and the next: sum %u, %u in a row", vs.sum, vs.rej);
	// one that doesn't fit while the first 16 come in: left out, the measure a stamp later
	OPEN();
	t = clock_run(T0 - D, D, 9);
	t = clock_run(t, 2 * D, 1);
	t = clock_run(t, D, 7);
	CHECK(vs.step == 12345 && vs.tn == 15, "8 field times, one twice as long, 7: step %u, %u kept", vs.step, vs.tn);
	clock_run(t, D, 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D, "and the 16th: step %u, sum %u", vs.step, vs.sum);
	// the edge: 1/8 of the mean off fits, a microsecond more doesn't (sum 320,896: sum >> 3 is 40,112; 16 x 2,507 = 40,112)
	static const struct { int32_t off; int fits; } edge[] = { { 2507, 1 }, { -2507, 1 }, { 2508, 0 }, { -2508, 0 }, { 20056, 0 }, { -20056, 0 }, { 50000, 0 } };
	for (unsigned i = 0; i < sizeof edge / sizeof edge[0]; i++) {
		OPEN();
		t = clock_run(T0 - D, D, 17);
		uint32_t sum = vs.sum;
		vid_stream_clock(&vs, t + D + edge[i].off, VID_LINES_PAL);
		CHECK((vs.sum != sum) == edge[i].fits && vs.rej == !edge[i].fits, "a field time %d us off the mean: sum %u from %u, %u in a row", edge[i].off, vs.sum, sum, vs.rej);
	}
	// VID_REJ - 1 that don't fit, then one that does: nothing has moved, the count is back at 0;
	// VID_REJ: the measure is empty, the step stays, and comes again VID_AVG field times on
	OPEN();
	t = clock_run(T0 - D, D, 17);
	t = clock_run(t, 2 * D, VID_REJ - 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D && vs.rej == VID_REJ - 1, "%d field times twice as long: step %u, sum %u", VID_REJ - 1, vs.step, vs.sum);
	t = clock_run(t, D, 1);
	CHECK(vs.step == 65536 && vs.sum == 16 * D && vs.rej == 0, "and a good one: step %u, sum %u, %u in a row", vs.step, vs.sum, vs.rej);
	t = clock_run(t, 2 * D, VID_REJ);
	CHECK(vs.step == 65536 && vs.sum == 0 && vs.tn == 0 && vs.rej == 0, "%d twice as long: step %u, sum %u, %u kept", VID_REJ, vs.step, vs.sum, vs.tn);
	t = clock_run(t, 2 * D, VID_AVG - 1);
	CHECK(vs.step == 65536, "the new measure a field time short: step %u", vs.step);
	clock_run(t, 2 * D, 1);
	CHECK(vs.step == 131072 && vs.sum == 32 * D, "a machine twice as slow: step %u, sum %u", vs.step, vs.sum);
#undef OPEN
}

// the tables (video.h's layout; mkcolortab.py's criterion): a row's entry
// has only its tint and brightness bits; greys stay grey (tint 0 stays 0,
// and in its rows hue 0 stays 0: all 8 brightnesses, all 16 luminances); the
// tables aren't the identity and aren't each other; rows and pixels as
// mkcolortab.py printed them for the palettes of colortab.h's header,
// written here by hand (a table the wrong way round, or indexed another
// way, fails them): PAL's hues run a step behind NTSC's, its luminances a
// step lighter. And the use on a picture of every byte value: both lines of
// every row and both COLBKs mapped, in both windows, as vmap_pic maps them
// a pixel at a time; without a map the file's bytes; the picture itself
// (the XOR chain's) never touched
static void colour_cases(void)
{
	// [direction][k]: a row t * 8 + ci and its entry; a pixel's index 128 + row * 256 + l * 16 + h and its entry
	static const uint8_t rows[2][6][2] = {
		{ { 0x00, 0x00 }, { 0x01, 0x00 }, { 0x08, 0xE0 }, { 0x17, 0xFE }, { 0x44, 0x76 }, { 0x7F, 0xDE } },		// NTSC -> PAL: tint 1 -> E, 8 -> 7
		{ { 0x00, 0x02 }, { 0x08, 0x24 }, { 0x38, 0x82 }, { 0x77, 0x1E }, { 0x70, 0xF4 }, { 0x7F, 0x2E } } };	// PAL -> NTSC: tint 7 -> 8, E -> F or 1
	static const struct { uint16_t at; uint8_t v; } pix[2][4] = {
		{ { 128 + 0x44 * 256 + 0x88, 0x77 }, { 128 + 0x44 * 256 + 0x80, 0x60 }, { 128 + 0x25 * 256 + 0x9C, 0x8A }, { 128 + 0x6A * 256 + 0x3B, 0x29 } },
		{ { 128 + 0x44 * 256 + 0x88, 0xB9 }, { 128 + 0x44 * 256 + 0x80, 0xA0 }, { 128 + 0x25 * 256 + 0x9C, 0xFF }, { 128 + 0x6A * 256 + 0x3B, 0x5D } } };
	for (int d = 0; d < 2; d++) {
		const uint8_t *t = vid_colortab[d];
		int bits = 0, grey = 0, moved = 0, wrong = 0;
		for (int r = 0; r < VID_CT_ROWS; r++) {
			bits += t[r] & 0x01;
			grey += r < 8 && t[r] >> 4;
			for (int l = 0; l < 16 && r < 8; l++)
				grey += t[VID_CT_ROWS + r * 256 + l * 16] & 15;
		}
		for (int k = 0; k < 6; k++)
			wrong += t[rows[d][k][0]] != rows[d][k][1];
		for (int k = 0; k < 4; k++)
			wrong += t[pix[d][k].at] != pix[d][k].v;
		for (int i = 0; i < VID_CT_ROWS * 256; i++)
			moved += t[VID_CT_ROWS + i] != (uint8_t)i;
		CHECK(!bits && !grey && !wrong && moved > 8192 && memcmp(t, vid_colortab[!d], sizeof vid_colortab[0]),
			"the %s file's table: %d rows with bit 0, %d greys coloured, %d of the 10 written here wrong, %d pixels moved",
			d ? "PAL" : "NTSC", bits, grey, wrong, moved);
	}
	static uint8_t p[VID_PAYLOAD], raw[VID_PAYLOAD], want[VID_PAYLOAD], win[2][VID_WIN_SIZE];
	for (int i = 0; i < VID_PAYLOAD; i++)
		raw[i] = p[i] = (uint8_t)(i * 37 + (i >> 8));		// every byte value on both kinds of line, every COLBK
	for (int d = 0; d < 3; d++) {		// 2: no map
		const uint8_t *t = d < 2 ? vid_colortab[d] : NULL;
		const char *what = d == 2 ? "no map" : d ? "the PAL file's map" : "the NTSC file's map";
		int lum = 0, hue = 0, same = 0, cbs = 0;
		uint8_t cb[VID_ROWS];
		memcpy(want, raw, VID_PAYLOAD);
		if (t) {
			vmap_pic(want, raw, t);
			vid_map_colbk(cb, p + VID_SCREEN_BYTES, t);
		}
		memset(win, 0xEE, sizeof win);
		vid_fill_screen(win[0], win[1], p, t);
		for (int j = 0; j < VID_ROWS; j++) {
			const uint8_t *w = want + j * VID_LINE_BYTES;
			for (int sw = 0; sw < 2; sw++)
				*(j & 1 ? &hue : &lum) += memcmp(win_line(win[sw], j ^ sw), w, VID_LINE_BYTES) != 0;
			same += !memcmp(w, raw + j * VID_LINE_BYTES, VID_LINE_BYTES);
			cbs += t && (cb[j] != want[VID_SCREEN_BYTES + j] || cb[j] & (j & 1 ? 0xF1 : 0x0F));
		}
		CHECK(!hue && !lum, "%s: %d hue lines and %d luminance lines of the two windows aren't the picture's", what, hue, lum);
		CHECK(!cbs, "%s: %d COLBKs aren't the rows' entries", what, cbs);
		CHECK(t ? same < 8 : same == VID_ROWS, "%s: %d lines as the file has them", what, same);
		CHECK(memcmp(p, raw, VID_PAYLOAD) == 0, "%s: the picture changed", what);
	}
	// an APAC grey picture (tint 0, hue lines 0: the converter's --grey until 2026-12-18) on the other standard: its hue lines still 0, its tints 0
	for (int d = 0; d < 2; d++) {
		int col = 0;
		uint8_t cb[VID_ROWS];
		for (int j = 0; j < VID_ROWS; j++) {
			memset(p + j * VID_LINE_BYTES, j & 1 ? 0 : j * 5 + 3, VID_LINE_BYTES);
			for (int i = 0; i < VID_LINE_BYTES && !(j & 1); i++)
				p[j * VID_LINE_BYTES + i] += (uint8_t)(i * 29);
			p[VID_SCREEN_BYTES + j] = j & 1 ? (j >> 1) % 8 * 2 : 0;
		}
		vid_fill_screen(win[0], win[1], p, vid_colortab[d]);
		vid_map_colbk(cb, p + VID_SCREEN_BYTES, vid_colortab[d]);
		for (int j = 0; j < VID_ROWS; j++) {
			for (int i = 0; i < VID_LINE_BYTES; i++)
				col += (j & 1) && (win_line(win[0], j)[i] || win_line(win[1], j ^ 1)[i]);
			col += !(j & 1) && cb[j];
		}
		CHECK(!col, "a grey picture of the %s standard: %d hue line bytes or tints with a colour", d ? "PAL" : "NTSC", col);
	}
	// mode 2 (vid_fill_grey): no map, the file's bytes in the one window, its COLBKs left alone; on the other standard
	// every luminance and tint as vmap_grey has them (every byte value, every COLBK), a tint of 0 still 0, and the 16
	// luminances as written here by hand: the nearest L* of the other palette's greys (measured palettes: NTSC's
	// luminances 0-2 are black, PAL's run lighter), which the table's first slice has for all but PAL's B and C (11 and 13 nearest)
	static const uint8_t lum[2][16] = { { 0, 0, 0, 1, 2, 3, 5, 6, 6, 7, 9, 10, 11, 13, 14, 15 }, { 0, 3, 4, 5, 6, 6, 7, 9, 9, 10, 11, 12, 12, 13, 15, 15 } };
	for (int d = 0; d < 3; d++) {
		const uint8_t *t = d < 2 ? vid_colortab[d] : NULL;
		int bad = 0, cbs = 0, hand = 0;
		uint8_t cb[VID_ROWS];
		for (int i = 0; i < VID_PAYLOAD; i++)
			raw[i] = p[i] = (uint8_t)(i * 37 + (i >> 8));
		for (int j = 0; j < VID_ROWS; j += 16)
			raw[VID_SCREEN_BYTES + j] = p[VID_SCREEN_BYTES + j] = (uint8_t)(j >> 4);	// tint 0, with a low nibble (0 in a file: it doesn't choose)
		memcpy(want, raw, VID_PAYLOAD);
		memset(cb, 0xEE, sizeof cb);
		if (t)
			vmap_grey(want, raw, t);
		memset(win, 0xEE, sizeof win);
		vid_fill_grey(win[0], cb, p, t);
		for (int j = 0; j < VID_ROWS; j++) {
			bad += memcmp(win_line(win[0], j), want + j * VID_LINE_BYTES, VID_LINE_BYTES) != 0;
			cbs += cb[j] != (t ? want[VID_SCREEN_BYTES + j] : 0xEE) || (t && j % 16 == 0 && cb[j]);
		}
		for (int l = 0; l < 16 && t; l++)
			hand += t[VID_CT_ROWS + l * 16] != lum[d][l] << 4;
		CHECK(!bad && !cbs && !hand && !memcmp(p, raw, VID_PAYLOAD) && win[0][102 * VID_LINE_BYTES] == 0xEE && win[1][0] == 0xEE,
			"mode 2, %s: %d wrong lines, %d wrong COLBKs, %d of the 16 luminances not as written here", d == 2 ? "no map" : d ? "the PAL file's map" : "the NTSC file's map", bad, cbs, hand);
	}
}

static size_t chunk_at(const uint8_t *a8v, uint32_t field)	// where a version 1 field's chunk starts
{
	size_t at = VID_HDR_SIZE;
	for (uint32_t f = 0; f < field; f++)
		at += 2 + VID_LINES_NTSC + (a8v[at] | a8v[at + 1] << 8);
	return at;
}

// the clip cut short or damaged at record k: the fields before it play (n
// lines each, a record a field: k of them), the next gives `want`
static void broken(const char *what, const uint8_t *b, size_t n, uint32_t k, int want, const vexp_t *e)
{
	int r = open_mem(b, n);
	CHECK(r == VID_OK, "%s: open %d", what, r);
	for (uint32_t f = 0; f < k; f++) {
		uint8_t audio[VID_LINES];		// (the parameter's size: gcc 13 checks it)
		r = vid_stream_next(&vs, audio, (int)vexp_len(e, f));
		CHECK(r == vexp_new(e, f), "%s: field %u: %d", what, f, r);
	}
	uint8_t audio[VID_LINES];		// (the parameter's size: gcc 13 checks it)
	r = vid_stream_next(&vs, audio, (int)vexp_len(e, k));
	CHECK(r == want, "%s: field %u: %d, want %d", what, k, r, want);
}

static void damage_cases(const uint8_t *a8v, size_t an, const vexp_t *e)
{
	uint8_t *b = malloc(an + 20000);
	uint32_t k = 7;		// a field with a picture
	CHECK(vexp_new(e, k) == 1, "field %u has a picture", k);
	size_t at = chunk_at(a8v, k);
	unsigned zn = a8v[at] | a8v[at + 1] << 8;
	broken("cut in a stream", a8v, at + 2 + VID_LINES_NTSC + zn / 2, k, VID_ERR_READ, e);
	broken("cut in the sound", a8v, at + 2 + 100, k, VID_ERR_READ, e);
	broken("cut in a length", a8v, at + 1, k, VID_ERR_READ, e);
	memcpy(b, a8v, an);
	b[at + 2 + VID_LINES_NTSC] = 0x07;		// block type 3
	broken("a damaged stream", b, an, k, VID_ERR_DATA, e);
	memcpy(b, a8v, an);
	b[at] = 0x01; b[at + 1] = 0x20;	// 8,193
	broken("a stream over 8,192 bytes", b, an, k, VID_ERR_FORMAT, e);

	// field 0 without a picture
	memcpy(b, a8v, an);
	b[VID_HDR_SIZE] = b[VID_HDR_SIZE + 1] = 0;
	broken("field 0 with no picture", b, an, 0, VID_ERR_FORMAT, e);

	// field 0's picture made by hand: stored blocks of `len` bytes, the chunk
	// pic_len bytes long (junk after the stream's end)
	static const size_t lens[] = { 5, VID_PAYLOAD - 1, VID_PAYLOAD, VID_PAYLOAD + 1 };
	for (unsigned t = 0; t < 4; t++)
		for (int padded = 0; padded < 2; padded++) {
			size_t len = lens[t], n = VID_HDR_SIZE, z0;
			memcpy(b, a8v, VID_HDR_SIZE);
			z0 = n + 2 + VID_LINES_NTSC;
			memset(b + VID_HDR_SIZE + 2, 0x80, VID_LINES_NTSC);
			n = z0;
			b[n++] = 0x01;			// final, stored
			b[n++] = len & 0xFF; b[n++] = (uint8_t)(len >> 8);
			b[n++] = ~len & 0xFF; b[n++] = (uint8_t)(~len >> 8);
			for (size_t i = 0; i < len; i++)
				b[n++] = (uint8_t)(i * 7);
			if (padded)
				while (n - z0 < VID_PIC_MAX)
					b[n++] = 0xEE;
			b[VID_HDR_SIZE] = (n - z0) & 0xFF;
			b[VID_HDR_SIZE + 1] = (uint8_t)((n - z0) >> 8);
			int r = open_mem(b, n);
			uint8_t audio[VID_LINES];		// (the parameter's size: gcc 13 checks it)
			if (r == VID_OK)
				r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
			int want = len == VID_PAYLOAD ? 1 : VID_ERR_DATA;
			CHECK(r == want, "a picture of %zu bytes%s: %d, want %d", len,
				padded ? " in a stream of 8,192" : "", r, want);
			if (want == 1)
				CHECK(vs.payload[100] == (uint8_t)700 && vs.payload[VID_PAYLOAD - 1] == (uint8_t)((VID_PAYLOAD - 1) * 7),
					"a picture of %zu bytes: its bytes", len);
		}

	// the end: going back to the start fails
	open_mem(a8v, an);
	uint32_t fields = vs.hdr.frames;
	for (uint32_t f = 0; f < fields; f++) {
		uint8_t audio[VID_LINES];		// (the parameter's size: gcc 13 checks it)
		vid_stream_next(&vs, audio, VID_LINES_NTSC);
	}
	mem.seek_fails = 1;
	uint8_t audio[VID_LINES];		// (the parameter's size: gcc 13 checks it)
	int r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
	CHECK(r == VID_ERR_READ, "back to the start fails: %d", r);
	free(b);
}

// a version 2 file's records (u16 pic_len, u32 samples, the picture, the
// sound: a byte a sample, or packed 3 bytes for 4 samples in whole groups):
// one line at a time, so a fault shows at its own sample. Every
// record has a picture and some sound; a file cut anywhere in record k
// plays up to there
static int play_to(const uint8_t *b, size_t n, uint32_t lines)	// the first error, or 0 after `lines`
{
	int r = open_mem(b, n);
	for (uint32_t i = 0; i < lines && r >= 0; i++) {
		uint8_t audio[VID_LINES];
		r = vid_stream_next(&vs, audio, 1);
	}
	return r < 0 ? r : 0;
}
static void damage2_cases(const uint8_t *a8v, size_t an, const vexp_t *e)
{
	uint8_t *b = malloc(an);
	uint32_t k = 7;
	size_t at = VID_HDR_SIZE, piece = e->packed ? VID_LINES / 4 * 3 : VID_LINES;		// a piece of VID_LINES samples, in bytes
	for (uint32_t f = 0; f < k; f++)
		at += 6 + (a8v[at] | a8v[at + 1] << 8) + (e->packed ? (vexp_len(e, f) + 3) / 4 * 3 : vexp_len(e, f));
	unsigned zn = a8v[at] | a8v[at + 1] << 8;
	uint32_t s0 = e->start[k], sn = vexp_len(e, k);
	CHECK(vexp_u32(a8v + at + 2) == sn && sn > VID_LINES, "version 2: record %u has %u samples", k, vexp_u32(a8v + at + 2));
	CHECK(play_to(a8v, an, s0 + sn) == 0 && vs.rec == k + 1 && !memcmp(vs.payload, vexp_pic(e, k), VID_PAYLOAD), "version 2: plays through record %u", k);
	CHECK(play_to(a8v, at + 3, s0) == 0 && play_to(a8v, at + 3, s0 + 1) == VID_ERR_READ, "version 2: cut in a record's lengths");
	CHECK(play_to(a8v, at + 6 + zn / 2, s0) == 0 && play_to(a8v, at + 6 + zn / 2, s0 + 1) == VID_ERR_READ, "version 2: cut in a picture");
	// the sound comes a piece of VID_LINES at a time: cut 10 samples into the second
	CHECK(play_to(a8v, at + 6 + zn + piece + 10, s0 + VID_LINES) == 0 && play_to(a8v, at + 6 + zn + piece + 10, s0 + VID_LINES + 1) == VID_ERR_READ,
		"version 2: cut in a record's sound");
	// a packed record's last group is whole: cut a byte short of its end, the record's last piece fails (and the piece before plays)
	if (e->packed) {
		size_t end = at + 6 + zn + (sn + 3) / 4 * 3;
		uint32_t lastp = s0 + (sn - 1) / VID_LINES * VID_LINES;
		CHECK(play_to(a8v, end, s0 + sn) == 0 && play_to(a8v, end - 1, lastp) == 0 && play_to(a8v, end - 1, lastp + 1) == VID_ERR_READ,
			"version 2, packed: cut in a record's last group");
	}
	memcpy(b, a8v, an);
	b[at] = b[at + 1] = 0;
	CHECK(play_to(b, an, s0) == 0 && play_to(b, an, s0 + 1) == VID_ERR_FORMAT, "version 2: a record with no picture");
	memcpy(b, a8v, an);
	memset(b + at + 2, 0, 4);
	CHECK(play_to(b, an, s0 + 1) == VID_ERR_FORMAT, "version 2: a record with no sound");
	memcpy(b, a8v, an);
	b[at] = 0x01; b[at + 1] = 0x20;
	CHECK(play_to(b, an, s0 + 1) == VID_ERR_FORMAT, "version 2: a stream over 8,192 bytes");
	memcpy(b, a8v, an);
	b[at + 6] = 0x07;
	CHECK(play_to(b, an, s0 + 1) == VID_ERR_DATA, "version 2: a damaged stream");
	free(b);
}

// a version 2 file made here: records of ns[] samples, each a picture (a
// stored deflate block of zeros) and its sound: sample i of the file is
// snd(i). Not packed: a byte each. Packed: 6 bits each, written here as a
// row of bits, a record's sample i in the bits 6i to 6i + 5 of its sound's
// bytes (bit 0 a byte's lowest), the record's last group of 4 filled with
// samples of 63 (never played: a reader that takes one shows it)
static size_t make_v2(uint8_t *b, const uint32_t *ns, int n, int packed, uint8_t (*snd)(uint32_t))
{
	static const uint8_t h[16] = { 'A', '8', 'V', '1', 2, 0, 1, 0, 0, 0, 0, 0, 0x2F, 0x8F, 0xEF, 0x00 };
	size_t at = VID_HDR_SIZE;
	uint32_t i = 0;
	memset(b, 0, VID_HDR_SIZE);
	memcpy(b, h, sizeof h);
	b[7] = (uint8_t)packed;
	b[8] = (uint8_t)n;
	for (int r = 0; r < n; r++) {
		static const uint8_t rec[11] = { 5 + (VID_PAYLOAD & 0xFF), (5 + VID_PAYLOAD) >> 8, 0, 0, 0, 0,
			0x01, VID_PAYLOAD & 0xFF, VID_PAYLOAD >> 8, ~VID_PAYLOAD & 0xFF, (uint8_t)(~VID_PAYLOAD >> 8) };
		memcpy(b + at, rec, sizeof rec);
		b[at + 2] = ns[r] & 0xFF; b[at + 3] = (uint8_t)(ns[r] >> 8);
		at += sizeof rec;
		memset(b + at, 0, VID_PAYLOAD);
		at += VID_PAYLOAD;
		uint32_t m = packed ? (ns[r] + 3) / 4 * 4 : ns[r];
		memset(b + at, 0, m);
		for (uint32_t k = 0; k < m; k++) {
			uint8_t s = k < ns[r] ? snd(i++) : 63;
			if (!packed) { b[at + k] = s; continue; }
			for (int bit = 0; bit < 6; bit++)
				if (s >> bit & 1)
					b[at + (6 * k + bit) / 8] |= (uint8_t)(1 << (6 * k + bit) % 8);
		}
		at += packed ? m / 4 * 3 : m;
	}
	return at;
}
static uint8_t snd_levels(uint32_t i) { return (uint8_t)((i * 37 + i / 61) % 61); }	// every level 0-60, next to every other
static uint8_t snd_bytes(uint32_t i) { return (uint8_t)i; }

// POKEY's pin doesn't add the four volumes evenly (Altirra Hardware Reference Manual, 5.3 and E.2; De Re Atari, 7): its output, of 1023,
// for each total 0-60 of the four, as ASAP has it (pokey.fu's CompressedSums, github.com/epi/asap: "based on measurements of AMI-produced
// chips", by the sum of the four). Total 30, the rest before v0.4.2.2, is 834 already: 0.815 of the swing. The curve video.c's table is made for
static const uint16_t pokey_out[61] = { 0, 35, 73, 111, 149, 189, 228, 266, 304, 342, 379, 415, 450, 484, 516, 546, 575, 602, 628, 652, 674,
	695, 715, 733, 750, 766, 782, 796, 809, 822, 834, 846, 856, 867, 876, 886, 894, 903, 911, 918, 926, 933, 939, 946, 952, 958, 963, 969, 974, 979,
	984, 988, 993, 997, 1001, 1005, 1009, 1013, 1016, 1019, 1023 };

static void sound_cases(void)
{
	// a level's four voices: volume only, split evenly, and their total the one whose output is nearest the level's even step of the
	// swing, 1023 x level / 60 (none nearer: within half a total's step of it), so never down from level to level, 0 at 0 (the 6502's
	// own mute: no step at a session's ends) and 60 at 60; 61-63 (no level: a packed file not the converter's) silent
	for (int level = 0, was = 0; level <= 63; level++) {
		uint8_t audc[4];
		vid_audio_voices((uint8_t)level, audc);
		int sum = 0, lo = 15, hi = 0, dist = 1, near = 0;
		for (int i = 0; i < 4; i++) {
			int v = audc[i] & 15;
			dist &= (audc[i] & 0xF0) == 0x10;		// volume only (AUDC bit 4)
			sum += v;
			lo = v < lo ? v : lo;
			hi = v > hi ? v : hi;
		}
		for (int t = 1; t <= 60 && level <= 60; t++)
			if (abs(60 * pokey_out[t] - 1023 * level) < abs(60 * pokey_out[near] - 1023 * level))
				near = t;
		CHECK(dist && hi - lo <= 1 && sum == near && (sum >= was || level > 60) && (level != 60 || sum == 60),
			"level %d: voices %02X %02X %02X %02X, total %d; the nearest to its even step is %d, the level before has %d", level, audc[0], audc[1], audc[2], audc[3], sum, near, was);
		was = sum;
	}
	// the stream's levels. An 8-bit sample s plays as round(s x 60 / 255), every s; packed sound as it is, whatever
	// the records' lengths (1 to 5: a group and its spare samples; 311 to 317: the pieces of 312 and what is left),
	// read a line at a time and a field at a time, round the file twice (the first record again after the last)
	static uint8_t b[VID_HDR_SIZE + 12 * (11 + VID_PAYLOAD + 320)];
	static const uint32_t ns[12] = { 1, 2, 3, 4, 5, 311, 312, 313, 314, 315, 316, 317 }, one[1] = { 256 };
	uint32_t total = 0;
	for (int r = 0; r < 12; r++)
		total += ns[r];
	for (int m = 0; m < 3; m++) {		// 0: 8-bit; 1, 2: packed, a line and a field at a time
		size_t n = m ? make_v2(b, ns, 12, 1, snd_levels) : make_v2(b, one, 1, 0, snd_bytes);
		uint32_t tot = m ? total : 256, lines = m == 2 ? VID_LINES_PAL : 1;
		int r = open_mem(b, n), bad = 0;
		CHECK(r == VID_OK && vs.hdr.packed == (m != 0), "%s sound: open %d", m ? "packed" : "8-bit", r);
		for (uint32_t i = 0; i < 2 * tot + lines && r >= 0; i += lines) {
			uint8_t audio[VID_LINES];
			r = vid_stream_next(&vs, audio, (int)lines);
			for (uint32_t k = 0; k < lines; k++)
				bad += audio[k] != (m ? snd_levels((i + k) % tot) : (int)floor((i + k) % tot * 60.0 / 255.0 + 0.5));
		}
		CHECK(r >= 0 && !bad && n == mem.n, "%s sound, %u line%s at a time: %d, %d wrong levels", m ? "packed" : "8-bit", lines, lines > 1 ? "s" : "", r, bad);
	}
	uint8_t a[VID_LINES];
	vid_fade_audio(a, 200, VID_LINES_NTSC);
	int down = 1;
	for (int k = 1; k < VID_LINES_NTSC; k++)
		down &= a[k] <= a[k - 1];
	CHECK(a[0] == 200 && a[VID_LINES_NTSC - 1] == 0 && down && a[VID_LINES_NTSC / 2] > 90 && a[VID_LINES_NTSC / 2] < 110,
		"the fade from 200: %d ... %d ... %d", a[0], a[VID_LINES_NTSC / 2], a[VID_LINES_NTSC - 1]);
	vid_fade_audio(a, 0, VID_LINES_NTSC);
	int silent = 1;
	for (int k = 0; k < VID_LINES_NTSC; k++)
		silent &= a[k] == 0;
	CHECK(silent, "the fade from 0");
	// the fade in, a video's first field: line k of n has k / (n - 1) of its level, the first 0, the last as it was
	for (int n = VID_LINES_NTSC; n <= VID_LINES_PAL; n += VID_LINES_PAL - VID_LINES_NTSC) {
		int bad = 0;
		for (int k = 0; k < n; k++)
			a[k] = snd_levels((uint32_t)k);
		vid_fade_in(a, n);
		for (int k = 0; k < n; k++)
			bad += a[k] != snd_levels((uint32_t)k) * k / (n - 1);
		CHECK(!bad && a[0] == 0 && a[n - 1] == snd_levels((uint32_t)n - 1), "the fade in over %d lines: %d wrong", n, bad);
		memset(a, 30, sizeof a);		// the middle, a file's first level: up without a step back
		vid_fade_in(a, n);
		int up = a[0] == 0 && a[n - 1] == 30 && a[n / 2] >= 14 && a[n / 2] <= 15;
		for (int k = 1; k < n; k++)
			up &= a[k] >= a[k - 1] && a[k] - a[k - 1] <= 1;
		CHECK(up, "the fade in from 0 to the middle over %d lines: %d ... %d ... %d", n, a[0], a[n / 2], a[n - 1]);
	}
}

// the image's page 0 is the sign-in page core 1 serves before VID_START: +7
// WAIT (the 6502 starts again a field later), 'A8PC' at $D5FC (the menu's
// reboot stub waits for 'A8'); the marker is video.h's
static void sig_cases(void)
{
	CHECK(vplayer_img[7] == VP_WAIT && VP_WAIT != VID_MARK && VP_MARK == VID_MARK, "the sign-in page's +7 $%02X, WAIT $%02X, MARK $%02X",
		vplayer_img[7], VP_WAIT, VP_MARK);
	CHECK(memcmp(vplayer_img + 0xFC, "A8PC", 4) == 0, "'A8PC' at $D5FC");
}

// a field as vid_build_field makes it: as many records as the machine's ANTIC
// has lines (262 or 312, VID_START's VID_M_PAL_ANTIC) and one more, the
// picture at scan lines 32-223 on both (where the OS has its screen): there
// PRIOR mode 9 or 11 and the picture's COLBK (each row's two lines the other
// way round when swapped), mode 9 and COLBK 0 elsewhere; mode 2 (not APAC):
// the PRIOR given on every picture line (a video's VID_PRIOR_LUM: mode 9; a
// NES field B's VID_PRIOR_HIP10: mode 10), mode 9 on the blank lines, each
// line's own COLBK, never swapped; APAC ignores the PRIOR given; every line's
// sound. Record k: +0 PRIOR, +1 COLBK, +2 AUDC1 of line k, +3..+5 AUDC2-4 of
// line k - 1, +7 the marker; the last (k = lines): the last line's AUDC2-4,
// the marker, or 0 in the fade's field (end)
static void build_cases(void)
{
	static vid_field_t f;
	uint8_t colbk[VID_ROWS], audio[VID_LINES];
	for (int j = 0; j < VID_ROWS; j++)
		colbk[j] = (uint8_t)(j * 7 + 1);
	for (int k = 0; k < VID_LINES; k++)
		audio[k] = (uint8_t)(k * 13 % 61);
	for (int m = 0; m < 8; m++) {		// APAC as it is and swapped (the fade's end; on PAL given HIP10), then mode 2 given LUM, then HIP10
		int lines = m & 1 ? VID_LINES_PAL : VID_LINES_NTSC, swap = m >> 1 == 1, apac = m < 4, bad = 0, hues = 0, hip = 0;
		uint8_t prior = (apac ? m & 1 : m > 5) ? VID_PRIOR_HIP10 : VID_PRIOR_LUM;
		vid_build_field(&f, lines, colbk, audio, prior, apac, swap, swap);
		for (int k = 0; k <= lines; k++) {
			const uint8_t *r = &f.code[k * VID_STRIDE];
			int src = (k - 32) ^ swap, pic = k >= 32 && k < 224;
			uint8_t audc[4], prev[4];
			vid_audio_voices(audio[k < lines ? k : 0], audc);
			vid_audio_voices(audio[k ? k - 1 : 0], prev);
			hues += k < lines && r[0] == VID_PRIOR_HUE;
			hip += k < lines && r[0] == VID_PRIOR_HIP10;
			bad += (k < lines && (r[0] != (!pic ? VID_PRIOR_LUM : !apac ? prior : src & 1 ? VID_PRIOR_HUE : VID_PRIOR_LUM) || r[1] != (pic ? colbk[src] : 0)
				|| r[2] != audc[0])) || (k && memcmp(r + 3, prev + 1, 3)) || r[7] != (k == lines && swap ? 0 : VID_MARK);
		}
		CHECK(f.lines == lines && !bad && hues == (apac ? VID_ROWS / 2 : 0) && hip == (!apac && prior == VID_PRIOR_HIP10 ? VID_ROWS : 0),
			"a field of %d lines%s, PRIOR $%02X given: %u records, %d wrong, %d lines in mode 11, %d in mode 10", lines,
			!apac ? ", mode 2" : swap ? ", swapped, the fade's end" : "", prior, f.lines, bad, hues, hip);
	}
}

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: test_video V1NTSC V1PAL [STEM ...]\n"); return 2; }
	header_cases();
	// the machines' field times as the Pico's timer sees them, ns: lines x 114 CPU cycles (NTSC 1,789,772.5 Hz, PAL 1,773,447.5)
	static const struct { const char *name; int n; double ns; } m[2] = {
		{ "NTSC", VID_LINES_NTSC, 262 * 114 * 1e9 / 1789772.5 }, { "PAL", VID_LINES_PAL, 312 * 114 * 1e9 / 1773447.5 } };
	for (int c = 1; c < argc; c++) {
		char path[512], mach[80];
		size_t an, en;
		vexp_t e;
		snprintf(path, sizeof path, "%s.A8V", argv[c]);
		uint8_t *a8v = slurp(path, &an);
		snprintf(path, sizeof path, "%s.expect", argv[c]);
		uint8_t *ex = slurp(path, &en);
		if (vexp_load(&e, ex, en, a8v[7] & 1)) { fprintf(stderr, "%s: not a .expect file\n", path); return 2; }
		const char *file = strrchr(argv[c], '/') ? strrchr(argv[c], '/') + 1 : argv[c];
		if (c == 1) {
			clip_cases(a8v, an, &e);
			damage_cases(a8v, an, &e);
		}
		if (a8v[4] == 2 && e.n > 8)
			damage2_cases(a8v, an, &e);
		for (int i = 0; i < 2; i++) {
			static const double off[3] = { 1, 1.01, 0.99 };
			for (int o = 0; o < 3; o++) {
				double per[2] = { m[i].ns * off[o], m[i].ns * off[o] };
				snprintf(mach, sizeof mach, "%s machine%s", m[i].name, o == 1 ? " 1% slow" : o == 2 ? " 1% fast" : "");
				stream_cases(file, mach, a8v, an, &e, m[i].n, per, 2 * RUN, 2 * RUN, 0, 2 * RUN);
			}
			for (int o = 1; o < 3; o++) {
				double per[2] = { m[i].ns, m[i].ns * off[o] };
				snprintf(mach, sizeof mach, "%s machine, 1%% %s from field 300", m[i].name, o == 1 ? "slower" : "faster");
				stream_cases(file, mach, a8v, an, &e, m[i].n, per, 300, 2 * RUN, 0, 2 * RUN);
			}
			// field times that aren't the machine's: one field twice as long, 5 and 12 of them, a stamp that is the one before's
			static const struct { uint32_t n, stale; const char *what; } odd[] = {
				{ 1, 2 * RUN, "field 200 takes twice" }, { 5, 2 * RUN, "fields 200-204 take twice" }, { 12, 2 * RUN, "fields 200-211 take twice" },
				{ 0, 200, "field 200's stamp is 199's" } };
			for (unsigned o = 0; o < sizeof odd / sizeof odd[0]; o++) {
				double per[2] = { m[i].ns * (o & 1 ? 1.01 : 1), 0 };
				per[1] = per[0];
				snprintf(mach, sizeof mach, "%s machine%s, %s", m[i].name, o & 1 ? " 1% slow" : "", odd[o].what);
				stream_cases(file, mach, a8v, an, &e, m[i].n, per, 2 * RUN, 200, odd[o].n, odd[o].stale);
			}
			// a machine that changes by more than a field time may be off (1/8), and by nearly that
			static const double far[3] = { 1.10, 1.25, 0.80 };
			for (int o = 0; o < 3; o++) {
				double per[2] = { m[i].ns, m[i].ns * far[o] };
				snprintf(mach, sizeof mach, "%s machine, field time x %.2f from field 300", m[i].name, far[o]);
				stream_cases(file, mach, a8v, an, &e, m[i].n, per, 300, 2 * RUN, 0, 2 * RUN);
			}
		}
	}
	clock_cases();
	sound_cases();
	sig_cases();
	build_cases();
	colour_cases();
	printf("test_video: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
