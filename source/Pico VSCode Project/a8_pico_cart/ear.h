/**
 * vis.c's ear: 15 bands of half an octave from 45 Hz to 7 kHz, and the beat, out of the levels the Atari plays (cv.snd[0], 0-60 a scan
 * line, 15.7 kHz), once a field. A real FFT of the last 512 levels (33 ms: this field and most of the one before), as 256 complex points,
 * radix 2; its work (1 KB) lies in mu.mix, whose outputs are levels by then. The beat is the core's where it knows it (MU_BEATS), else found here.
 */
#ifndef __EAR_H__
#define __EAR_H__

typedef struct {
	uint8_t ring[512];			// the last 512 levels
	uint16_t at, ref;			// the oldest's place; the loudest band of late, 16 a doubling of power: full scale
	int16_t lg[15];				// the bands' power last field, 16 a doubling
	uint8_t band[15];			// 0-255: how high the bar stands (up at once, down at its own pace)
	uint8_t top[15], drop[15];	// the peak on it, and its fall: holds for 20 fields, then faster and faster
	uint8_t loud;				// 0-255: the bands' mean, slow
	uint8_t gap;				// fields since the core's last beat
	uint16_t per;				// the beat's period in quarter fields
	uint16_t ph, mean;			// the beat's phase, 65536 a beat, 0 on it; the onsets' mean x 16
	int16_t trim;				// what the phase loop adds to 65536 / per
	uint16_t n, beats;			// fields, beats
	int8_t past[128];			// the last 128 fields' onsets
	int32_t ac[128];			// the onsets against themselves n fields before, a leaky sum
} ear_t;
typedef int16_t __attribute__((may_alias)) fft_t;		// (the picture's words are drawn over it)

// i in 1/512 of a circle; cos is 128 on
#define SIN(i)	vis_sin[i]

static void ear_fft(fft_t *z)		// 256 points in bit-reversed order, halved a stage
{
	for (fft_t *a = z; a < z + 512; a += 8) {			// the first two stages in one: no products
		int r0 = a[0] + a[2], i0 = a[1] + a[3], r1 = a[0] - a[2], i1 = a[1] - a[3];
		int r2 = a[4] + a[6], i2 = a[5] + a[7], r3 = a[4] - a[6], i3 = a[5] - a[7];
		a[0] = (r0 + r2) >> 2, a[1] = (i0 + i2) >> 2, a[2] = (r1 + i3) >> 2, a[3] = (i1 - r3) >> 2;
		a[4] = (r0 - r2) >> 2, a[5] = (i0 - i2) >> 2, a[6] = (r1 - i3) >> 2, a[7] = (i1 + r3) >> 2;
	}
	for (int h = 4, s = 64; h < 256; h <<= 1, s >>= 1)
		for (int j = 0; j < h; j++) {
			int c = SIN(j * s + 128), n = SIN(j * s);
			for (fft_t *a = z + 2 * j; a < z + 512; a += 4 * h) {
				fft_t *b = a + 2 * h;
				int x = b[0], y = b[1], r = (x * c + y * n) >> 15, i = (y * c - x * n) >> 15;
				x = a[0], b[0] = (x - r) >> 1, a[0] = (x + r) >> 1;
				y = a[1], b[1] = (y - i) >> 1, a[1] = (y + i) >> 1;
			}
		}
}

static int lg16(uint32_t p)			// 16 log2 p
{
	int n = 31 - __builtin_clz(p | 1);
	return n * 16 + ((n > 4 ? p >> (n - 4) : p << (4 - n)) & 15);
}

static uint32_t ear_pow(const fft_t *z, int k)		// bin k's power: the two halves' spectra apart, put together: the real signal's
{
	const fft_t *a = z + 2 * k, *m = z + 512 - 2 * k;
	int er = a[0] + m[0], ei = a[1] - m[1], or = a[1] + m[1], oi = m[0] - a[0], c = SIN(k + 128), n = SIN(k);
	int x = (er + ((or * c + oi * n) >> 15)) >> 1, y = (ei + ((oi * c - or * n) >> 15)) >> 1;
	return x * x + y * y;
}

static void ear(ear_t *e, fft_t *z)
{
	static const uint8_t edge[16] = {1, 2, 3, 4, 6, 8, 11, 16, 22, 31, 43, 60, 84, 118, 164, 229};		// bins of 30.7 Hz
	for (int k = 0; k < cv.k; k++)
		e->ring[e->at++ & 511] = cv.snd[0][k];
	for (int i = 0, r = 0; i < 256; i++) {			// Hann's window, the even levels real, the odd imaginary
		int o = e->at + 2 * i;
		z[2 * r] = ((e->ring[o & 511] - 30) * ((32767 - SIN(2 * i + 128)) >> 1)) >> 5;
		z[2 * r + 1] = ((e->ring[(o + 1) & 511] - 30) * ((32767 - SIN(2 * i + 129)) >> 1)) >> 5;
		int b = 128;
		while (r & b)
			r ^= b, b >>= 1;
		r |= b;
	}
	ear_fft(z);
	int most = 0, on = 0, sum = 0;
	for (int b = 0, k = 1; b < 15; b++) {
		uint32_t p = 0;
		for (; k < edge[b + 1]; k++)
			p += ear_pow(z, k);
		int l = lg16(p) + 4 * b, up = l - e->lg[b];		// (4: music falls off by some 3 dB an octave more than the bands widen)
		e->lg[b] = l;
		if (l > most)
			most = l;
		if (up > 0 && l > e->ref - 160)
			on += (up > 64 ? 64 : up) << (b < 4);		// (the drum and the bass count twice)
		int h = (l - e->ref + 170) * 3 / 2;				// 32 dB from top to bottom
		h = h < 0 ? 0 : h > 255 ? 255 : h;
		int v = e->band[b];
		e->band[b] = v = h > v ? (v + 3 * h + 3) >> 2 : v > h + 7 ? v - 7 : h;
		sum += v;
		if (v >= e->top[b])
			e->top[b] = v, e->drop[b] = 0;
		else if (++e->drop[b] > 20) {
			int t = e->top[b] - ((e->drop[b] - 20) >> 2) - 1;
			e->top[b] = t < v ? v : t;
		}
	}
	e->loud += (sum / 15 - e->loud) >> 3;
	if (most > e->ref)
		e->ref = most;
	else if (e->ref > 260 && !(e->n & 7))				// 1.4 dB a second down; no lower than a whisper: silence stays dark
		e->ref--;
	int k = e->n++;
	if (mu.beat & MU_BEATS) {							// the core's: the phase runs at the last beat's pace and waits at its end for the next
		e->gap += e->gap < 255;
		if (mu.beat & MU_BEAT) {
			if (e->gap > 7)								// (a tune's first has none before it)
				e->per = 4 * e->gap;
			e->beats++, e->gap = e->ph = 0;
		} else {
			uint32_t p = e->ph + 262144 / e->per;
			e->ph = p > 65535 ? 65535 : p;
		}
		return;
	}
	// found: the onsets, over their mean (under it below 0: so a lag that doesn't fit counts against itself)
	e->mean += on - (e->mean >> 4);
	int x = on - (e->mean >> 4);
	x = x > 1016 ? 127 : x >> 3;
	// the period, per / 4 fields (16 to 63): the lag at which the onsets fit themselves best, with its double and (to 32) its fourfold, so
	// that a pattern in threes over the beat loses; near two a second rather than elsewhere
	for (int l = 16; l < 128; l++)
		e->ac[l] += x * e->past[(k - l) & 127] - (e->ac[l] >> 8);
	e->past[k & 127] = x;
	int best = 0, own = 0, per = e->per;
	for (int c = 64; c < 254; c++) {
		int s = c < 128 ? 2 * ((e->ac[c] >> 6) + (e->ac[c >> 1] >> 6) + (e->ac[(c + 1) >> 2] >> 6)) :
			3 * ((e->ac[c >> 1] >> 6) + (e->ac[(c + 1) >> 2] >> 6));
		s *= c < 120 ? c + 72 : 252 - (c >> 1);
		if (s > best)
			best = s, per = c;
		if (c == e->per)
			own = s;
	}
	if (best > own + (own >> 3))
		e->per = per, e->trim = 0;
	// the phase: every onset pulls it towards 0, the nearer way, and the pace a little with it
	int inc = 262144 / e->per, pull = x > 0 ? (x * SIN(e->ph >> 7)) >> 10 : 0;		// (to 4,064: 1/16 of a beat)
	e->trim -= pull >> 6;
	if (e->trim > inc >> 6) e->trim = inc >> 6;
	if (e->trim < -(inc >> 6)) e->trim = -(inc >> 6);
	uint32_t p = e->ph + inc + e->trim - pull;
	if (p >> 16 & 1 && !(p >> 31))
		e->beats++;
	e->ph = p;
}

#endif
