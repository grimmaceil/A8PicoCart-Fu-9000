/**
 * Register lists, VGM and VGZ (music.h's core vgm): the AY-3-8910 and YM2149 of the MSX, the CPC, the Spectrum, and of the Atari ST, whose tunes
 * tools/sndh2vgz converts on the PC. All of it, constants too, in the overlay .ov_vgm, but for the mix table; vgm_open.c reads the header.
 * A packed list is inflated as it plays, into a window of 32K. It uses core 0's hardware divider unsaved (ay.inc).
 */
#include <string.h>
#include "vgm.h"
#include "ay.inc"

vgm_t vgm;
uint8_t vgm_over;
static AY ay;
// Time is in 1/441 of a chip tick: a VGM's sample, 1/44100 s, is then clock / 800, whole for the ST's 2 MHz, so writes never slide against the tones nor
// change order with a tone's own edge: a SID voice, and a tone a timer starts again, are made of just that. A write is at the next whole tick
static uint32_t now, unit, skip;		// skip: bytes of a block of samples (for other chips) still to pass over
static int dac;
static uint8_t dacn;		// mu.wave's points of the DAC's voice

//////////////////////////////////////////////////////////////// the stream: inflate, a symbol at a time as it is asked for
#define QUICK	9							// codes of so many bits by a table, the rarer ones bit by bit
typedef struct { uint16_t count[16], sym[288], quick[1 << QUICK]; } HUF;		// quick, by the next bits: symbol | its bits << 9; 0 longer, or none
static struct { uint32_t pos, w, r, bits, stored; uint8_t cnt, last, in; HUF l, d; } z;		// w, r: bytes made and read; in: 1 a packed block, 2 a stored one
static uint8_t win[32768];

static inline void need(int n)				// n bits, 15 at most, there
{
	for (; z.cnt < n; z.cnt += 8)			// (past the end a few zeros: the last code's bits)
		z.bits |= (uint32_t)(z.pos < mu.size ? *mu_at(z.pos) : 0) << z.cnt, vgm_over |= z.pos++ > mu.size + 8;
}
static uint32_t bits(int n)
{
	need(n);
	uint32_t v = z.bits & ((1u << n) - 1);
	z.bits >>= n, z.cnt -= n;
	return v;
}
static FAST int symbol(const HUF *h)		// -1: no such code
{
	need(15);
	uint32_t b = z.bits, q = h->quick[b & ((1 << QUICK) - 1)];
	if (q) {
		z.bits = b >> (q >> 9), z.cnt -= q >> 9;
		return q & 511;
	}
	int code = 0, first = 0, at = 0, c;
	for (int n = 1; n < 16; n++) {			// canonical codes
		code |= b & 1, b >>= 1, c = h->count[n];
		if (code - c < first) {
			z.bits = b, z.cnt -= n;
			return h->sym[at + code - first];
		}
		at += c, first = (first + c) << 1, code <<= 1;
	}
	return -1;
}
static void codes(HUF *h, const uint8_t *len, int n)
{
	uint16_t to[17];
	int i, k, code, r;
	memset(h->count, 0, sizeof h->count), memset(h->quick, 0, sizeof h->quick);
	for (i = 0; i < n; i++)
		h->count[len[i]]++;
	for (h->count[0] = to[1] = 0, i = 1; i < 16; i++)
		to[i + 1] = to[i] + h->count[i];
	for (i = 0; i < n; i++)
		if (len[i])
			h->sym[to[len[i]]++] = i;
	for (i = k = 1, code = 0, n = 0; i <= QUICK; i++, code <<= 1)		// the codes in their order, each turned over: a stream's first bit is a code's highest
		for (k = h->count[i]; k--; code++, n++) {
			for (r = 0, to[0] = 0; to[0] < i; to[0]++)
				r |= (code >> to[0] & 1) << (i - 1 - to[0]);
			for (; r < 1 << QUICK; r += 1 << i)
				h->quick[r] = h->sym[n] | i << 9;
		}
}
static FAST void block(void)
{
	static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
	static uint8_t len[320];				// (not on the stack: it runs in a field)
	int i, k, n, s, nl = 288, nd = 30;
	z.last = bits(1), z.in = bits(2);
	if (!z.in) {							// stored: from the next byte on, its length and that turned over
		bits(z.cnt & 7), z.in = 2, z.stored = bits(8), z.stored |= bits(8) << 8, bits(8), bits(8);
		return;
	}
	if (z.in == 1)							// fixed codes
		for (i = 0; i < 318; i++)
			len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : i < 288 ? 8 : 5;
	else if (z.in == 2) {
		nl = bits(5) + 257, nd = bits(5) + 1, n = bits(4) + 4;
		memset(len, 0, 19);
		for (i = 0; i < n; i++)
			len[order[i]] = bits(3);
		codes(&z.l, len, 19);
		for (i = 0; i < nl + nd; ) {
			s = symbol(&z.l), k = 1, n = s;
			if (s > 15)
				n = s == 16 && i ? len[i - 1] : 0, k = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
			while (k-- && i < nl + nd)
				len[i++] = n & 15;
		}
	} else {
		vgm_over = 1;
		return;
	}
	z.in = 1, codes(&z.d, len + nl, nd), codes(&z.l, len, nl);
}
static FAST void more(void)					// the next symbol's bytes into the window
{
	static const uint16_t dist[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
	static const uint8_t run[29] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 255};	// (less 3)
	uint32_t w = z.w, f;
	int s, n;
	while (!vgm_over) {
		if (!z.in) {
			if (z.last)
				break;
			block();
		}
		if (z.in == 2) {
			if (z.stored--) {
				win[z.w++ & 32767] = bits(8);
				return;
			}
			z.in = 0;
			continue;
		}
		s = symbol(&z.l);
		if (s == 256) {
			z.in = 0;
			continue;
		}
		if (s < 256) {
			win[z.w++ & 32767] = s;
			return;
		}
		s -= 257;
		if (s > 28)
			break;
		n = run[s] + 3 + (s > 7 && s < 28 ? bits((s >> 2) - 1) : 0);
		s = symbol(&z.d);
		if ((unsigned)s > 29)
			break;
		f = w - dist[s] - (s > 3 ? bits((s >> 1) - 1) : 0);
		z.w = w + n;
		do
			win[w++ & 32767] = win[f++ & 32767];
		while (--n);
		return;
	}
	vgm_over = 1;
}
uint32_t vgm_get(void)
{
	if (vgm.pack) {
		if (z.r == z.w)
			more();
		if (z.r < z.w)
			return win[z.r++ & 32767];
	} else if (z.pos < mu.size)
		return *mu_at(z.pos++);
	vgm_over = 1;
	return 0x66;
}
void vgm_seek(uint32_t to)
{
	memset(&z, 0, sizeof z), vgm_over = 0;
	if (vgm.pack)
		for (z.pos = vgm.pack, z.r = to; z.w < to && !vgm_over; )
			more();
	else
		z.pos = to;
}

//////////////////////////////////////////////////////////////// the player
static uint32_t get2(void) { uint32_t v = vgm_get(); return v | vgm_get() << 8; }

void vgm_song(int k)
{
	(void)k;
	vgm_seek(vgm.data);
	snd_open(vgm.clk), ay_init(&ay, vgm.clk, 0);
	unit = vgm.clk / 800, now = 440, dac = 0, skip = 0;
}

static void dac_wave(uint32_t p, int v)		// the DAC's level is v from p on
{
	for (; dacn < p >> 23; dacn++)
		mu.wave[3][dacn] = dac;
	put(p, (v - dac) * 2), dac = v;
}
void vgm_play(int32_t *out, int n)
{
	int e = snd_end(n), t;
	uint32_t end = e * 441, c, r, most = 8192;	// (commands a field: a tune needs 1,100; a packed file could have a thousand million without a wait)
	dacn = 0;
	while (now < end && !mu.end && --most) {
		c = vgm_get();
		if (skip)
			skip = vgm_over ? 0 : skip - 1;
		else if (c == 0xA0)
			t = udiv(now, 441), r = vgm_get(), ay_to(&ay, t), ay_w(&ay, r, vgm_get());
		else if (c >> 4 == 7)
			now += ((c & 15) + 1) * unit;
		else if (c == 0x61)
			now += get2() * unit;
		else if (c == 0x52) {
			r = vgm_get(), c = vgm_get();
			if (r == 0x2A)
				dac_wave(snd.at + udiv(now, 441) * snd.spt, (int)c - 128);
		} else if (c == 0x62)
			now += 735 * unit;
		else if (c == 0x63)
			now += 882 * unit;
		else if (c == 0x66)
			for (mu.end = 1, ay_to(&ay, udiv(now, 441)), r = 8; r < 11; r++)
				ay_w(&ay, r, 0);
		else if (c == 0x67)					// samples, for other chips
			get2(), skip = get2(), skip |= get2() << 16;
		else {								// what else is for others: so many bytes, by the first digit; 8: a wait too
			if (c >> 4 == 8)
				now += (c & 15) * unit;
			for (r = c >> 4 == 9 ? "\4\4\5\12\1\4\0"[c & 7] : c == 0x4F || c == 0x50 ? 1 : "\0\0\0\1\2\2\0\0\0\0\2\2\3\3\4\4"[c >> 4]; r--; )
				vgm_get();
		}
	}
	if (now < end)
		now = end;
	if (vgm.dma)
		dac_wave(snd.at + e * snd.spt, mu.end ? 0 : dac);
	ay_end(&ay, e), snd_out(out, n, e), now -= end;
	if (mu.end)
		now = 440;
}
