/**
 * The core vgm's files (vgm.h): the header of a .VGM or .VGZ, the texts behind its list. In flash: it runs once a file. What a header may say wrong costs
 * nothing: past a file's end is the end's command (vgm_get), a clock is held to what chips have.
 */
#include <string.h>
#include "vgm.h"

static uint32_t le4(void)
{
	uint32_t v = 0;
	for (int i = 0; i < 32; i += 8)
		v |= vgm_get() << i;
	return v;
}
static void wide(char *to, int n)		// a text of 16-bit characters, to its 0; 7 bits of them have a picture
{
	for (int c, most = 500; c = vgm_get(), (c |= vgm_get() << 8) && !vgm_over && --most; )
		if (n > 1)
			*to++ = c < 127 ? c : '?', n--;
	*to = 0;
}

const char *vgm_open(uint8_t *ram, uint32_t n)
{
	// the chips the cart hasn't, by their clocks in the header: what the packs on the net have most of
	static const struct { uint8_t at; char say[27]; } other[] = {
		{0x10, "VGM: YM2413, not played"}, {0x30, "VGM: YM2151, not played"}, {0x44, "VGM: YM2203, not played"}, {0x6C, "VGM: RF5C164, not played"}, {0x70, "VGM: 32X PWM, not played"},
		{0x48, "VGM: YM2608, not played"}, {0x4C, "VGM: YM2610, not played"}, {0x50, "VGM: YM3812, not played"}, {0x5C, "VGM: YMF262, not played"}, {0x58, "VGM: Y8950, not played"},
		{0x80, "VGM: Game Boy, not played"}, {0x84, "VGM: NES, not played"}, {0x9C, "VGM: SCC, not played"}, {0xA4, "VGM: HuC6280, not played"}};
	uint32_t h[64], p, i, c;
	const uint8_t *g = mu_at(0);
	(void)ram, (void)n;
	if (mu.size < 64)
		return "VGM: cut short";
	if (g[0] == 0x1F && g[1] == 0x8B) {		// gzip's header: an extra field, a name, a comment, a check
		for (p = 10, i = g[3] & 4 ? 2u + g[10] + g[11] * 256 : 0; i; i--)
			p++;
		for (i = (g[3] >> 3 & 1) + (g[3] >> 4 & 1); i && p < mu.size; p++)
			i -= !*mu_at(p);
		vgm.pack = p + (g[3] & 2);
	}
	vgm_seek(0);
	for (i = 0; i < 64; i++)
		h[i] = le4();
	if (h[0] != 0x206D6756)
		return "Not a VGM file";
	vgm.data = h[2] >= 0x150 && h[13] ? 0x34 + (h[13] & 0xFFFF) : 0x40;
	for (i = vgm.data >> 2; i < 64; i++)	// (an older version's header is shorter: the list's bytes there)
		h[i] = 0;
	if (h[2] < 0x110 && h[4] > 5000000)		// (before version 1.10 the YM2612 had the YM2413's place)
		h[11] = h[4], h[4] = 0;
	const uint32_t K = 0x3FFFFFFF;			// (bit 31: a variant of the chip; bit 30: two of it)
	vgm.ay = h[29] & K, vgm.fm = vgm.ay ? 0 : h[11] & K, vgm.sn = h[3] & K, vgm.dma = vgm.ay && h[11];		// (the YM2612 beside the AY is only its DAC, the STE's)
	if (vgm.sn)								// (the Master System's extra: without it the PSG plays the whole tune)
		h[4] = 0;
	for (i = 0; i < sizeof other / sizeof *other; i++)
		if (h[other[i].at >> 2])
			return other[i].say;
	if (vgm.ay && vgm.sn)
		return "VGM: AY8910+SN76489, not played";
	if (!(vgm.ay | vgm.fm | vgm.sn))
		return "VGM: no chip the cart has";
	if (h[29] >> 30 & 1)
		return "VGM: two AY8910, not played";
	if (h[3] >> 30 & 1)
		return "VGM: two SN76489, not played";
	if (vgm.fm && h[11] >> 30 & 1)
		return "VGM: two YM2612, not played";
	if ((c = vgm.ay | vgm.sn) && (c < 250000 || c > 4000000))
		return "VGM: no such clock";
	if (vgm.fm && (vgm.fm < 4000000 || vgm.fm > 8100000))
		return "VGM: no such clock";
	// a packed list with the DAC's samples: more than the window holds. All of it is passed through, 8 MB at most, 3 s
	if (vgm.pack && vgm.fm)
		for (vgm_seek(vgm.data), p = 1 << 23; p && (c = vgm_get()) != 0x66; p--) {
			i = c == 0x61 ? 2 : VGM_ARGS(c);
			if (c == 0x67) {
				vgm_get(), c = vgm_get(), i = le4();
				if (!(c & 0xBF))
					return "VGZ with samples: unpack to VGM";
			}
			for (; i && !vgm_over && p > 1; i--, p--)
				vgm_get();
		}
	mu.voices = vgm.ay ? 3 + vgm.dma : (vgm.fm ? 7 : 0) + !!vgm.sn;
	strcpy(mu.kind, vgm.ay ? h[30] & 0x10 ? "VGM YM2149" : "VGM AY8910" : !vgm.fm ? "VGM SN76489" : vgm.sn ? "VGM YM2612+PSG" : "VGM YM2612");
	i = h[7] + 0x1C;						// where it is played again from: heard twice
	if (h[8] && i >= vgm.data && (vgm.pack || i < mu.size))
		vgm.loop = i, h[6] += h[8];
	i = h[6] / 44100 + 1, mu.len = h[6] && i < 65535 ? i : 0xFFFF;		// (without a loop the end comes)
	if (h[5]) {								// the texts: the tune, the game, the system, the author, each in English and in Japanese; the date
		char year[12];
		vgm_seek(0x14 + (h[5] & 0x1FFFFFF));	// (32 MB unpacked: 2 s)
		if (le4() == 0x20336447) {
			le4(), le4();
			wide(mu.title, 40), wide(year, 1);
			wide(mu.title[0] ? year : mu.title, mu.title[0] ? 1 : 40), wide(year, 1), wide(year, 1), wide(year, 1);
			wide(mu.author, 34), wide(year, 1), wide(year, 5);
			if (year[0])
				strcat(strcat(mu.author, mu.author[0] ? ", " : ""), year);
		}
	}
	return 0;
}
