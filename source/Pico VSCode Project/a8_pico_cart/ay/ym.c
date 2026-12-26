/**
 * The core ay's register dumps (ay.h): YM3!, YM3b, YM5!, YM6!, in an LHA archive or plain, and VTX. In flash: it runs once a file.
 * A packed dump is unpacked here and each of its columns, a register's bytes one after the other, packed again, so that playing needs 256 bytes a column
 * (ay.c's dump): 1-32K in all. What a header says of effects: AtariAudio's YmRenderer (Arnaud Carre, MIT)
 */
#include <string.h>
#include "ay.h"
#include "lh5.h"

typedef struct {
	uint8_t ring[16][256];			// ay.c's, while it plays
	uint8_t pk[];
} KEPT;
static struct { LH5 y; uint8_t b[512]; uint16_t last[256], prev[256]; } *D;		// at ram's end, while the file is opened
static uint32_t pos, most;			// a plain file's place; pk's room
static uint8_t packed;

static uint32_t get(void) { return packed ? lget(&D->y) : pos < mu.size ? *mu_at(pos++) : (pos++, 0); }
static uint32_t be(int n)
{
	uint32_t v = 0;
	while (n--)
		v = v << 8 | get();
	return v;
}
static void text(char *to, int n)
{
	for (int c, most = 500; (c = get()) && (packed ? !D->y.over : pos < mu.size) && --most; )
		if (n > 1)
			*to++ = c, n--;
	*to = 0;
}
// The next n bytes, a register's column, to pk + o as tokens: under 128: so many + 1 bytes follow; else so many - 125 bytes from a distance, which follows.
// Returns the end, 0: no room
static __attribute__((optimize("O2"))) uint32_t pack(uint32_t n, uint32_t o)
{
	uint8_t *b = D->b, *pk = af.pk;			// b: 255 bytes back, 131 on; last, prev: the places (+ 1) of a byte's last coming, and of the one before
	uint32_t i = 0, in = 0, lit = 0, best, d, max, p, k;
	memset(D->last, 0, sizeof D->last);
	while (i < n) {
		best = d = 0, max = n - i < 130 ? n - i : 130;
		while (in < n && in < i + 131)
			b[in++ & 511] = get();
		for (p = D->last[b[i & 511]]; p && i - p + 1 < 256; p = D->prev[p & 255]) {
			if (b[(p - 1 + best) & 511] != b[(i + best) & 511])		// (no longer than the best: most, in a run)
				continue;
			for (k = 1; k < max && b[(p - 1 + k) & 511] == b[(i + k) & 511]; )
				k++;
			if (k > best) {
				best = k, d = i - p + 1;
				if (k == max)
					break;
			}
		}
		if (best > 2)
			pk[o++] = best + 125, pk[o++] = d, lit = 0;
		else {
			best = 1;
			if (!lit)
				lit = o++, pk[lit] = 255;
			pk[o++] = b[i & 511];
			if (++pk[lit] == 127)
				lit = 0;
		}
		for (; best--; D->prev[i & 255] = D->last[k], D->last[k] = i)
			k = b[i++ & 511];
		if (o > most || D->y.over)
			return 0;
	}
	return o;
}

const char *ym_open(uint8_t *ram, uint32_t n)
{
	// a drum's 8 linear bits to a volume, Mad Max's table
	static const uint8_t lev[16] = {0, 7, 9, 10, 11, 12, 12, 13, 13, 13, 14, 14, 14, 15, 15, 15};
	static const char big[] = "YM: too much for the RAM", cut[] = "YM: cut short";
	uint32_t o = 0, rate = 50, flags = 1, size = mu.size, s, k, d, h, v;
	D = (void *)(ram + n - ((sizeof *D + 7) & ~7u)), most = (uint8_t *)D - ((KEPT *)ram)->pk - 8, af.pk = ((KEPT *)ram)->pk, pos = 0;
	af.clk = 2000000, af.kind = K_DUMP, af.cols = 14, mu.voices = 3;
	memset(&D->y, 0, sizeof D->y - sizeof D->y.win);
	packed = ay_rd(2) == '-' && ay_rd(3) == 'l' && ay_rd(4) == 'h';
	if (packed) {				// an archive's first file: header level 0 or 1 (a name of any length; then further headers), 2 (all of it in so many bytes)
		if (ay_rd(5) != '5' || ay_rd(20) > 2)
			return "YM: packed another way";
		size = ay_rd(11) | ay_rd(12) << 8 | ay_rd(13) << 16, k = ay_rd(20) == 2 ? ay_rd(0) | ay_rd(1) << 8 : ay_rd(0) + 2;
		if (ay_rd(20) == 1)
			while (k < mu.size && (s = ay_rd(k - 2) | ay_rd(k - 1) << 8))
				k += s;
		D->y.pos = k, D->y.end = mu.size;
	}
	h = be(2);
	if (h == ('a' << 8 | 'y') || h == ('y' << 8 | 'm')) {		// VTX: the same columns, 14 of them, and -lh5- without its header
#define LE2	(k = get(), k | get() << 8)
		get(), LE2, af.clk = LE2, af.clk |= LE2 << 16, rate = get(), LE2, size = LE2, size |= LE2 << 16;
		text(mu.title, 40), text(mu.author, 40), text(mu.kind, 1), text(mu.kind, 1), text(mu.kind, 1);
		strcpy(mu.kind, h >> 8 == 'a' ? "VTX AY8910" : "VTX YM2149");
		D->y.pos = pos, D->y.end = mu.size, packed = 1, af.frames = size / 14;
	} else {
		h = h << 16 | be(2), v = h >> 8 & 255;
		if (h == 0x4D495831)						// MIX1, a list of samples
			return "YM: Digimix, not played";
		if (h >> 16 != ('Y' << 8 | 'M'))
			return "Not a YM, VTX, PT3, AY or KSS";
		if (h == 0x594D5472 || h == 0x594D5431 || h == 0x594D5432)		// YMTr, YMT1, YMT2
			return "YM Tracker, not played";
		if (v == '5' || v == '6') {
			be(4), be(4), af.frames = be(4), flags = be(4), d = be(2), af.clk = be(4), rate = be(2), be(4);
			for (s = be(2); s--; )
				get();
			for (k = 0; k < d; k++) {
				s = be(4);
				if (s > most * 2 || o + s / 2 > most)
					return big;
				if (k < 32)					// (a frame can name no other)
					af.dr[k] = o * 2, af.dl[k] = s, af.drums = k + 1;
				for (h = 0; h < s; h++) {
					uint32_t x = get();
					x = flags & 4 ? x & 15 : lev[x >> 4];
					if (h & 1)
						af.pk[o++] |= x;
					else
						af.pk[o] = x << 4;
				}
				o += s & 1;
			}
			text(mu.title, 40), text(mu.author, 40), text(mu.kind, 1);
			if (!strcmp(mu.title, "name") && !strcmp(mu.author, "author"))
				mu.title[0] = mu.author[0] = 0;		// (a converter's own words, in many: the file's name tells more)
			af.cols = 16, af.five = v == '5';
		} else if (v == '3')
			af.frames = (size - 4 - ((h & 255) == 'b') * 4) / 14;
		else
			return v == '2' ? "YM2, not played" : v == '4' ? "YM4, not played" : "YM: another kind, not played";
		strcpy(mu.kind, "YM5 YM2149"), mu.kind[2] = v;
	}
	if (af.clk < 250000 || af.clk > 4000000 || rate < 10 || rate > 1000)
		return "YM: no such clock";
	af.rate = rate;
	if (packed) {
		if (!(flags & 1))
			return "YM: packed, but by frames";
		if (!af.frames || af.frames > 4 << 20)
			return cut;
		for (k = 0; k < af.cols; k++) {
			af.col[k] = o;
			if (!(o = pack(af.frames, o)))
				return D->y.over ? cut : big;
		}
	} else {								// a plain file is read in place, by registers or by frames (the newer converters')
		s = mu.size > pos ? (mu.size - pos) / af.cols : 0, af.base = pos;
		if (flags & 1)
			af.by = af.frames, af.inc = 1;
		else
			af.by = 1, af.inc = af.cols;
		if (!s || af.frames > s)
			return cut;
	}
	k = af.frames / rate + 1, mu.len = k < 65535 ? k : 0xFFFF;
	return 0;
}
