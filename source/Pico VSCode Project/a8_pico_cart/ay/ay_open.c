/**
 * The core ay's files (ay.h), told apart by their first bytes; and the Z80's: .AY (ZXAYEMUL, Sergey Bulba's format: machine code and data in blocks, big-endian
 * pointers from where they stand) and .KSS (the MSX's; https://github.com/digital-sound-antiques/libkss has the format). In flash: once a tune
 */
#include <string.h>
#include "ay.h"

static uint32_t be2(uint32_t p) { return ay_rd(p) << 8 | ay_rd(p + 1); }
static uint32_t le2(uint32_t p) { return ay_rd(p) | ay_rd(p + 1) << 8; }
static uint32_t rel(uint32_t p) { return p + (int16_t)be2(p); }
static void text(char *to, uint32_t p, int n)
{
	int c;
	while (--n && (c = ay_rd(p++)))
		*to++ = c;
	*to = 0;
}
static void put(uint32_t a, uint32_t from, uint32_t n)		// n of the file's bytes to the Z80's a: no more than there are, nor than fit
{
	n = n < 65536 - a ? n : 65536 - a;
	if (from < mu.size)
		mu_read(af.mem + a, from, n < mu.size - from ? n : mu.size - from);
}

const char *ay_open(uint8_t *ram, uint32_t n)
{
	uint32_t h = ay_rd(0) << 24 | ay_rd(1) << 16 | be2(2), d, k;
	af.chips = 1;
	if (h == 0x5A584159) {						// "ZXAY"
		if (be2(4) != 0x454D || be2(6) != 0x554C)
			return "AY: another kind, not played";		// ("ZXAYAMAD" ...)
		k = ay_rd(16) + 1, mu.songs = k < 255 ? k : 255, mu.song = ay_rd(17) < mu.songs ? ay_rd(17) : 0;
		text(mu.author, rel(12), 40), strcpy(mu.kind, "AY Z80");
		if (!be2(rel(rel(rel(18) + mu.song * 4 + 2) + 12)))
			return "AY: cut short";
	} else if (h == 0x4B534343 || h == 0x4B535358) {		// "KSCC", "KSSX": load address and length, init, play, bank, banks, more header, devices
		k = ay_rd(15);
		if (k & 2)
			return "KSS: SN76489, not played";
		if (k & 1)
			return "KSS: YM2413, not played";
		if (k & 0x18)
			return "KSS: MSX-AUDIO, not played";
		d = h & 0x10 ? ay_rd(14) : 0, mu.songs = 255;
		if (d >= 16)
			k = le2(16 + 10) + 1, mu.songs = k < 255 ? k : 255, k = le2(16 + 8), mu.song = k < mu.songs ? k : 0;
		af.msx = 1, af.ram = ay_rd(15) >> 2 & 1, af.per = 3579545 / (ay_rd(15) & 0x40 ? 50 : 60);
		af.bank0 = ay_rd(12), af.banks = ay_rd(13) & 127, af.bank8 = ay_rd(13) >> 7, af.data = 16 + d + le2(6);
		if (16 + d >= mu.size)
			return "KSS: cut short";
		strcpy(mu.kind, "KSS PSG+SCC");
	} else {
		k = h >> 16;							// (a dump: "YM", "MI", "ym", "ay", or an archive with "-lh")
		return k == 0x594D || k == 0x4D49 || k == 0x796D || k == 0x6179 || (ay_rd(2) == '-' && ay_rd(3) == 'l') ? ym_open(ram, n) : pt3_open();
	}
	af.kind = K_Z80, af.mem = ram, mu.voices = 4 + af.msx * 4;
	return n < 65536 ? "No room for this kind" : 0;
}

void ay_load(int k)
{
	uint8_t *m = af.mem;
	uint32_t d, a, p, i;
	if (af.msx) {								// the BIOS's WRTPSG and RDPSG, called through $0093 and $0096
		static const uint8_t bios[] = {0xD3, 0xA0, 0xF5, 0x7B, 0xD3, 0xA1, 0xF1, 0xC9, 0xD3, 0xA0, 0xDB, 0xA2, 0xC9}, jumps[] = {0xC3, 1, 0, 0xC3, 9, 0};
		memset(m, 0xC9, 0x4000), memset(m + 0x4000, 0, 0xC000), memcpy(m + 1, bios, sizeof bios), memcpy(m + 0x93, jumps, sizeof jumps);
		put(le2(4), af.data - le2(6), le2(6));
		af.init = le2(8), af.play = le2(10), af.sp = 0xF380, af.regs = k << 8;
		return;
	}
	memset(m, 0xC9, 0x100), memset(m + 0x100, 0xFF, 0x3F00), memset(m + 0x4000, 0, 0xC000);
	d = rel(18) + k * 4, text(mu.title, rel(d), 40), d = rel(d + 2);
	mu.len = be2(d + 4) / 50, af.regs = be2(d + 8), p = rel(d + 10), af.sp = be2(p), af.init = be2(p + 2), af.play = be2(p + 4);
	for (i = 0, p = rel(d + 12); i < 64 && (a = be2(p)); i++, p += 6) {		// (64: a bad file's list has no end)
		if (!af.init)
			af.init = a;
		put(a, rel(p + 4), be2(p + 2));
	}
}
