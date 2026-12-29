/**
 * MP3 (music.h's core mp3): all that runs in a field, in the overlay .ov_mp3. The rules and most tables are minimp3's (43ca0d8, CC0: UPSTREAM.md); the
 * arithmetic, whole numbers for the Cortex-M0+, and the order of work are ours.
 *
 * What isn't heard isn't made. The Atari gets one channel at 15,700 a second: the lines from 7,740 Hz on (or 7/16 of a low rate) are neither read nor
 * transformed, which is the low-pass before the rate change; a middle and side frame's side is passed over, left and right are added as lines (only where
 * their blocks differ as the inverse MDCT's output). From 44.1 kHz on the synthesis makes every second output, with half its sums. That leaves so little that
 * the two transforms are plain sums of products: a granule takes about 1.5 ms, and is decoded when the rate change runs out of samples.
 *
 * Full scale: lines 2^21 (4 times that at most), the blocks' halves 2^19, from there on 16 bits, 2^13.
 */
#include <string.h>
#include "mp3.h"
#include "mp3_tab.h"

#define FAST		__attribute__((noinline))	// (a function of its own: its registers for itself)
#define SCAN		4096			// bytes looked through for the next frame at a time, 1 to 2 ms; a granule's silence each
#define ALIKE(a, b)	(!(((a) ^ (b)) & 0xFFFE0C00))	// two headers: version, layer and rate
// x * c >> 16 in two of the 32-bit multiplies there are: c has 16 bits, and an unsigned one makes the sum unsigned, right for a signed x too
#define MUL(x, c)	(((x) >> 16) * (c) + (((x) & 0xFFFF) * (c) >> 16))
#define CLAMP(x, m)	do { if ((x) > (m)) (x) = (m); else if ((x) < -(m)) (x) = -(m); } while (0)

mp3_t mp3;

// A header: the 4 bytes at p; its rate; its kbit, 0: no Layer III header with a rate; its frame's bytes
uint32_t mp3_head(uint32_t p) { return *mp3_at(p) << 24 | *mp3_at(p + 1) << 16 | *mp3_at(p + 2) << 8 | *mp3_at(p + 3); }
uint32_t mp3_hz(uint32_t h)
{
	static const uint16_t hz[4] = {44100, 48000, 32000};
	return hz[h >> 10 & 3] >> (h >> 20 & 1 ? ~h >> 19 & 1 : 2);
}
uint32_t mp3_kbit(uint32_t h)
{
	static const uint16_t kbit[2][16] = {{0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}, {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}};
	return h >> 21 == 0x7FF && (h >> 19 & 3) != 1 && (h >> 17 & 3) == 1 && (h >> 10 & 3) != 3 ? kbit[h >> 19 & 1][h >> 12 & 15] : 0;
}
uint32_t mp3_len(uint32_t h)
{
	uint32_t k = mp3_kbit(h);
	return k ? (h >> 19 & 1 ? 144000 : 72000) * k / mp3_hz(h) + (h >> 9 & 1) : 0;
}

// To the next frame: mp3.pos its place, mp3.head its header; 0: none within n bytes, or (mu.end) none any more. In step, right behind the last one, a header
// like that one's is enough; after a gap, or where the rate changes, the header behind the frame must be like it, or the file end there, and what the frames
// before left of main data is of no use
int mp3_sync(uint32_t n)
{
	uint32_t p = mp3.pos, h = 0, l;
	if (p + 4 <= mu.size && !ALIKE(mp3_head(p), mp3.head))
		p = mp3.pos += mp3_tag(p);			// (files joined: the next one's)
	for (n += p; p < n; p++) {
		if (p + 4 > mu.size)
			return mu.end = 1, 0;
		h = p == mp3.pos ? mp3_head(p) : h << 8 | *mp3_at(p + 3);
		if (h >> 21 != 0x7FF || !(l = mp3_len(h)) || p + l > mu.size)
			continue;
		if (p != mp3.pos || !ALIKE(h, mp3.head)) {
			if (p + l != mu.size && (p + l + 4 > mu.size || !ALIKE(h, mp3_head(p + l))))
				continue;
			mp3.res = 0;
		}
		return mp3.pos = p, mp3.head = h, 1;
	}
	return mp3.pos = p, mp3.head = 0, 0;
}

static void copy(uint8_t *to, uint32_t pos, uint32_t n)		// (mu_read knows files up to 2 MB)
{
	for (uint32_t k; n; to += k, pos += k, n -= k)
		k = 512 - (pos & 511), k = k < n ? k : n, memcpy(to, mp3_at(pos), k);
}

#define PEEK(p, bit)	(((uint32_t)(p)[0] << 24 | (p)[1] << 16 | (p)[2] << 8 | (p)[3]) << ((bit) & 7))		// 25 bits at least, from the top
static uint32_t bits(int n)			// the next n, 1-25
{
	const uint8_t *p = mp3.bs + (mp3.bit >> 3);
	uint32_t v = PEEK(p, mp3.bit) >> (32 - n);
	mp3.bit += n;
	return v;
}

// The next frame: its side information into g, its main data behind the last KEEP bytes of what came before. ok 0: none here, a side information that can't be,
// or main data from before a cut
static FAST void frame(void)
{
	uint8_t s[32 + 3];				// (bits() looks 3 bytes ahead)
	mp3.ok = 0, mp3.left = 1, mp3.gr = 0;
	if (!mp3_sync(SCAN))
		return;
	uint32_t h = mp3.head, p = mp3.pos + (h >> 16 & 1 ? 4 : 6), hz = mp3_hz(h);
	int v1 = h >> 19 & 1, two = (h >> 6 & 3) != 3, side = v1 ? two ? 32 : 17 : two ? 17 : 9, n, keep = mp3.res < KEEP ? mp3.res : KEEP, sum = 0, share[2];
	mp3.pos += mp3_len(h);
	mp3.left = 1 + v1, mp3.v1 = v1, mp3.two = two, mp3.ext = (h >> 6 & 3) == 1 ? h >> 4 & 3 : 0;
	if (mp3.hz != hz) {
		int half = hz >= 44100, lim = 7740 * 1152 / hz;
		mp3.hz = hz, mp3.n = half ? 16 : 32, mp3.step = (hz >> half << 16) / mu.rate;
		mp3.lim = lim = lim < 504 ? lim : 504, mp3.nb = (lim + 17) / 18;
		mp3.sr = (v1 + (h >> 20 & 1)) * 3 + (h >> 10 & 3), mp3.sr -= mp3.sr > 0;
		memset(mp3.v, 0, sizeof mp3.v), memset(mp3.ov, 0, sizeof mp3.ov);
	}
	copy(s, p, side), n = mp3.pos - p - side;
	memmove(mp3.main, mp3.main + mp3.res - keep, keep), copy(mp3.main + keep, p + side, n);
	mp3.res = n += keep;
	memset(mp3.main + n, 0, PAST);		// (what a lying length reads: zeros, as upstream's)
	mp3.bs = s, mp3.bit = 0;
	keep -= bits(8 + v1);			// where this frame's main data begins
	bits(v1 ? two ? 3 : 5 : two ? 2 : 1);
	for (int c = 0; v1 && c <= two; c++)
		share[c] = bits(4);
	for (int i = 0; i <= v1; i++)
		for (int c = 0; c <= two; c++) {
			gr_t *g = &mp3.g[i][c];
			sum += g->bits = bits(12), g->big = bits(9), g->gain = bits(8), g->comp = bits(v1 ? 4 : 9);
			g->type = g->mixed = g->table[2] = 0, g->bands[2] = 255;
			if (bits(1)) {
				g->type = bits(2);
				if (bits(1))
					g->mixed = mp3.sr == 1 ? 4 : 2;
				g->table[0] = bits(5), g->table[1] = bits(5);
				for (int w = 0; w < 3; w++)
					g->sub[w] = bits(3);
				g->bands[0] = 7 + (g->type == 2 && !g->mixed), g->bands[1] = 255;
				if (!g->type)
					return;
				if (g->type == 2)
					share[c] = 0;
			} else {
				for (int w = 0; w < 3; w++)
					g->table[w] = bits(5);
				g->bands[0] = bits(4), g->bands[1] = bits(3);
			}
			g->pre = v1 ? bits(1) : g->comp >= 500, g->scale = bits(1), g->four = bits(1);
			g->share = i ? share[c] : 0;
			if (g->big > 288)
				return;
		}
	mp3.bs = mp3.main, mp3.bit = keep * 8;
	mp3.ok = keep >= 0 && keep * 8 + sum <= n * 8;
}

// A channel's lines of a granule, added to x: its scale factors, then its lines up to lim (at least; none for lim 0). down: how much softer, quarters of a
// factor 2. A short block's three windows lie side by side in x, line by line
static FAST void lines(const gr_t *g, int ch, int32_t *x, int down, int lim)
{
	static const uint8_t len1[16] = {0, 1, 2, 3, 12, 5, 6, 7, 9, 10, 11, 13, 14, 15, 18, 19};		// MPEG 1: the first two lengths * 4 | the last two
	static const uint8_t len2[6][4] = {{5, 5, 4, 4}, {5, 5, 4, 1}, {4, 3, 1, 1}, {5, 6, 6, 1}, {4, 4, 4, 1}, {4, 3, 1, 1}};	// MPEG 2: a number's four digits
	static const uint8_t pre[10] = {1, 1, 1, 1, 2, 2, 3, 3, 3, 2};
	int is2 = g->type == 2, nl = !is2 ? 22 : g->mixed ? mp3.v1 ? 8 : 6 : 0, all = is2 ? g->mixed ? nl + 30 : 39 : 22, sh = g->scale + 1, share = g->share;
	const uint8_t *part = scf_part[is2 + (is2 && !g->mixed)], *sfb = (!is2 ? scf_long[mp3.sr] : g->mixed ? scf_mixed[mp3.sr] : scf_short[mp3.sr]);
	uint8_t scf[40], size[4], *f = scf, *ist = mp3.ist[ch];
	uint32_t end = mp3.bit + g->bits;
	if (mp3.v1)
		size[0] = size[1] = len1[g->comp] >> 2, size[2] = size[3] = len1[g->comp] & 3;
	else {
		int right = mp3.ext & ch, c = g->comp >> right, k = right * 3, n;
		while (n = len2[k][0] * len2[k][1] * len2[k][2] * len2[k][3], c >= n)
			c -= n, k++;
		for (int i = 4; i--; c /= len2[k][i])
			size[i] = c % len2[k][i];
		part += 4 + 4 * k;
	}
	for (int i = 0; i < 4; i++, share <<= 1)
		for (int n = part[i]; n--; ist++) {
			if (!(share & 8)) {
				int s = size[i] ? bits(size[i]) : 0;
				*ist = !mp3.v1 && size[i] && s == (1 << size[i]) - 1 ? 255 : s;		// (MPEG 2: the highest is no place)
				*f++ = s;
			} else
				*f++ = *ist;
		}
	f[0] = f[1] = f[2] = 0;				// (the last band has none)
	if (is2)
		for (int i = nl; i < all; i += 3)
			for (int w = 0; w < 3; w++)
				scf[i + w] += g->sub[w] << (3 - sh);
	else if (g->pre)
		for (int i = 0; i < 10; i++)
			scf[11 + i] += pre[i];

	// Two lines a round: from a table by the region, up to 15 and more, then of four of 0 or 1. All of it is read from w, the next 25 bits
	const int16_t *tab = book;
	int8_t *top = mp3.top;
	int left = 0, reg = 0, more = 0, r = 0, at = 0, win = 0, step = 1, b = 0, q = 0, lin = 0;
	uint32_t o = 0, w = 0, bit = mp3.bit;
	int32_t *d = x;
	top[0] = top[1] = top[2] = -1;
	for (int n = 0; ; n++) {
		if (!left--) {					// a band; its factor: o >> r
			if ((!win && at >= lim) || !sfb[b])
				break;
			if (n < g->big && !more--)
				lin = linbits[g->table[reg]], tab = book + book_at[g->table[reg]], more = g->bands[reg++];
			r = (scf[b] << sh) + 214 - g->gain + down;		// (the format's 2^((gain - 210) / 4), and 4 more: pow43 is << 22, full scale 2^21)
			r = r < 0 ? 0 : r, o = quarter[r & 3], r = r > 127 ? 31 : r >> 2;
			d = x + at + win, top = mp3.top + win, left = (sfb[b] >> 1) - 1;
			if (b < nl)
				at += sfb[b];
			else if (step = 3, ++win == 3)
				win = 0, at += 3 * sfb[b];
			b++;
		}
		if (n < g->big) {
			if (bit > end)
				break;
			w = PEEK(mp3.bs + (bit >> 3), bit);
			int k = 5;
			q = tab[w >> 27];
			while (q < 0)
				w <<= k, bit += k, k = q & 7, q = tab[(w >> (32 - k)) - (q >> 3)];
			w <<= q >> 8, bit += q >> 8;
		} else if (!((n - g->big) & 1)) {		// (the second round of a four finds its two in q)
			w = PEEK(mp3.bs + (bit >> 3), bit);
			int k = four[g->four][w >> 28];
			if (!(k & 8))
				k = four[g->four][(k >> 3) + (w << 4 >> (32 - (k & 3)))];
			w <<= k & 7, bit += k & 7;
			if (bit > end)
				break;
			q = k >> 7 | (k >> 2 & 0x10) | (k << 3 & 0x100) | (k << 8 & 0x1000);
		}
		for (int i = 0; i < 2; i++, d += step, q >>= 4) {
			uint32_t v = q & 15, y;
			int e = r, c = 0;
			if (!v)
				continue;
			if (v == 15 && lin) {
				w = PEEK(mp3.bs + (bit >> 3), bit), v += w >> (32 - lin), bit += lin, w = PEEK(mp3.bs + (bit >> 3), bit);
				if (v > 128)			// (v / 8)^(4/3) * 16 or (v / 64)^(4/3) * 256, straight from one of the table to the next: 0.02% off at most
					c = v < 1024 ? 3 : 6, e -= c == 3 ? 4 : 8;
			}
			y = pow43[v >> c];
			if (c)
				y += ((pow43[(v >> c) + 1] - y) >> 6) * (v << (6 - c) & 63);
			y = e < 0 ? 1 << 23 : MUL(y, o) >> e;
			if (y > 1 << 23)
				y = 1 << 23;
			*d += w >> 31 ? -(int32_t)y : (int32_t)y;
			w <<= 1, bit++, *top = b - 1;
		}
	}
	mp3.bit = end;
}

// Intensity: above the right channel's last band with anything in it (a window's own, of short blocks) the left one's lines are both channels', and the right
// one's scale factors say how much goes where; the two parts' sum is all that is left of it here: 1 for MPEG 1, 1 and a power of 2 for MPEG 2. A place that
// is none: a band as any other. x is so far what lines() made of both: half their sum, or the middle, by the root of 2 larger. g: the left one's
static FAST void intensity(const gr_t *g, int32_t *x)
{
	int is2 = g->type == 2, nl = !is2 ? 22 : g->mixed ? mp3.v1 ? 8 : 6 : 0, all = is2 ? g->mixed ? nl + 30 : 39 : 22, blocks = is2 ? 3 : 1, at = 0, win = 0;
	const uint8_t *sfb = (!is2 ? scf_long[mp3.sr] : g->mixed ? scf_mixed[mp3.sr] : scf_short[mp3.sr]);
	uint8_t *ist = mp3.ist[1];
	int8_t *top = mp3.top;
	if (nl) {							// (all three windows' the highest)
		int m = top[0] > top[1] ? top[0] : top[1];
		top[0] = top[1] = top[2] = m > top[2] ? m : top[2];
	}
	for (int i = all - blocks; i < all; i++)		// (the last band, which has no scale factor, goes where the one before it does)
		ist[i] = top[i - all + blocks] >= i - blocks ? mp3.v1 ? 3 : 0 : ist[i - blocks];
	for (int b = 0; b < all; b++) {
		int32_t *d = x + at + win;
		int step = b < nl ? 1 : 3, k = ist[b], e = (k + 1) >> 1 << (g[1].comp & 1);
		if (b > top[win] && k < (mp3.v1 ? 7 : 64)) {
			uint32_t f = mp3.v1 ? 32768 : 32768 + (quarter[e & 3] >> 1 >> (e >> 2));		// (<< 15)
			if (mp3.ext & 2)
				f = f * 46341 >> 16;
			for (int n = sfb[b]; n--; d += step)
				*d = MUL(*d, f) * 2;
		}
		if (b < nl)
			at += sfb[b];
		else if (++win == 3)
			win = 0, at += 3 * sfb[b];
	}
}

// The inverse MDCT of a block of 2n lines (9: long, 3: one of three short ones, whose lines are 3 apart), its two halves under their windows added to t. c: the
// sums' cosines; a: the first half's window, z: the second's, from its end
static FAST void imdct(int32_t *t, const int32_t *x, int n, const int16_t *c, const int16_t *a, const int16_t *z)
{
	int step = n == 9 ? 1 : 3;
	for (int i = 0; i < 2 * n; i++) {
		int32_t y = 0;
		for (int k = 0; k < 2 * n * step; k += step, c++)
			y += MUL(x[k], *c);
		if (i < n)						// the first half is its own mirror image upside down, the second upright
			t[i] += MUL(y, a[i]), t[2 * n - 1 - i] -= MUL(y, a[2 * n - 1 - i]);
		else
			t[n + i] += MUL(y, z[3 * n - 1 - i]), t[5 * n - 1 - i] += MUL(y, z[i - n]);
	}
}

// The 32-band synthesis, or its first 16 bands at half the rate: 18 time slots of the bands' samples to pcm. The standard's matrix, then its window over 16
// slots' values. A slot keeps cos(pi / 64 a(2k + 1)) sums for the angles a 16-47 (an even age looks at those) and 48-79 (an odd one); all are, but for
// the sign, one of 0-31. At half the rate every second of all of them
static FAST void synth(void)
{
	int n = mp3.n, h = n >> 1, sc = 32 / n;
	for (int t = 0; t < 18; t++) {
		int16_t *v = mp3.v[15 + t];
		for (int a = 0; a < n; a++) {
			int32_t y = 1 << 14;
			for (int k = 0, i = a * sc; k < mp3.nb; k++, i += 2 * a * sc)
				y += (uint32_t)mp3.s[t][k] * cos64[i & 127];
			y >>= 15;
			if (a < h)
				v[32 + h + a] = v[32 + h - a] = -y;
			else if (a == h)
				v[0] = y, v[32] = -y, v[h] = 0;
			else
				v[a - h] = y, v[3 * h - a] = -y;
		}
		for (int j = 0; j < n; j++) {
			const int16_t *p = v + j, *d = window[j * sc];
			int32_t y = 1 << 13;
			for (int m = 0; m < 8; m++, p -= 128, d += 2)
				y += p[0] * d[0] + p[-32] * d[1];
			y >>= 14;
			CLAMP(y, 16383);
			mp3.pcm[mp3.have++] = y;
		}
	}
	memcpy(mp3.v, mp3.v[18], sizeof mp3.v[0] * 15);
}

// A granule behind what the rate change still needs of pcm
static FAST void granule(void)
{
	uint32_t i = mp3.at >> 16;
	mp3.have -= i, mp3.at &= 0xFFFF, memmove(mp3.pcm, mp3.pcm + i, mp3.have * 2);
	if (!mp3.left)
		frame();
	mp3.left--;
	const gr_t *g = mp3.g[mp3.gr++];
	if (mu.skip) {						// (unheard: its bits are kept for the next, no more)
		mp3.have += 18 * mp3.n;
		return;
	}
	int parts = 1, nb = mp3.nb;			// 2: left and right have different blocks, each its own transform
	memset(mp3.x, 0, sizeof mp3.x);
	if (mp3.ok) {
		int ms = mp3.ext & 2;			// (then an encoder gives both the same blocks)
		parts += mp3.two && !mp3.ext && (g[0].type != g[1].type || g[0].mixed != g[1].mixed);
		lines(g, 0, mp3.x[0], ms ? 2 : mp3.two ? 4 : 0, mp3.lim);
		if (mp3.two)					// (the side: read only for where intensity begins)
			lines(g + 1, 1, mp3.x[ms || parts > 1], 4, mp3.ext & 1 ? 576 : ms ? 0 : mp3.lim);
		if (mp3.ext & 1)
			intensity(g, mp3.x[0]);
		for (int p = 0; p < parts; p++) {		// between two bands of long blocks 8 butterflies
			int32_t *x = mp3.x[p];
			memset(x + mp3.lim, 0, (nb * 18 - mp3.lim) * 4);
			for (int b = g[p].type == 2 ? g[p].mixed : nb; --b > 0; ) {
				x += 18;
				for (int i = 0; i < 8; i++) {
					int32_t u = x[i], d = x[-1 - i];
					uint32_t c = alias[i][0], s = alias[i][1];
					x[i] = MUL(u, c) - MUL(d, s), x[-1 - i] = MUL(u, s) + MUL(d, c);
				}
			}
		}
	}
	for (int b = 0; b < nb; b++) {
		int32_t t[36] = {0};
		for (int p = 0; mp3.ok && p < parts; p++) {
			const int32_t *x = mp3.x[p] + b * 18;
			int type = b < g[p].mixed ? 0 : g[p].type;
			if (type == 2)
				for (int w = 0; w < 3; w++)
					imdct(t + 6 + 6 * w, x + w, 3, mdct12, win[1] + 6, win[1] + 6);
			else
				imdct(t, x, 9, mdct36, win[type == 3], win[type == 1]);
		}
		for (int i = 0; i < 18; i++) {
			int32_t y = (t[i] + mp3.ov[b][i] + 32) >> 6;
			mp3.ov[b][i] = t[18 + i];
			CLAMP(y, 32767);
			mp3.s[i][b] = i & b & 1 ? -y : y;
		}
	}
	synth();
}

void mp3_song(int k)
{
	uint32_t p = mp3.first;
	(void)k;
	memset(&mp3, 0, sizeof mp3);
	mp3.first = mp3.pos = p, mp3.have = TAPS / 2 - 1;		// (the first output is the first sample)
}

void mp3_play(int32_t *out, int n)
{
	for (; n--; mp3.at += mp3.step) {
		if ((mp3.at >> 16) + TAPS > mp3.have)
			granule();
		if (mu.skip)
			continue;
		const int16_t *x = mp3.pcm + (mp3.at >> 16), *f = fir[mp3.at >> 10 & 63];
		int32_t a = 1 << 12, b = a;		// the filter at the 64ths before and behind the output's place, then straight from one to the other
		for (int i = 0; i < TAPS; i++)
			a += x[i] * f[i], b += x[i] * f[i + TAPS];
		a >>= 13, b >>= 13;
		*out++ = a + ((b - a) * (int)(mp3.at & 1023) >> 10);
	}
}
