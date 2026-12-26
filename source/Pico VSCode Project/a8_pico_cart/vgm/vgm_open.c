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
	// the other chips' clocks in the header: by name what the packs on the net have most of
	static const struct { uint8_t at; char say[27]; } other[] = {
		{0x2C, "VGM: YM2612, not played"}, {0x0C, "VGM: SN76489, not played"}, {0x10, "VGM: YM2413, not played"}, {0x30, "VGM: YM2151, not played"}, {0x44, "VGM: YM2203, not played"},
		{0x48, "VGM: YM2608, not played"}, {0x4C, "VGM: YM2610, not played"}, {0x50, "VGM: YM3812, not played"}, {0x5C, "VGM: YMF262, not played"}, {0x58, "VGM: Y8950, not played"},
		{0x80, "VGM: Game Boy, not played"}, {0x84, "VGM: NES, not played"}, {0x9C, "VGM: SCC, not played"}, {0xA4, "VGM: HuC6280, not played"}};
	uint32_t h[64], p, i;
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
	vgm.clk = h[29] & 0x3FFFFFFF, vgm.dma = vgm.clk && h[11];
	for (i = !!vgm.clk; i < sizeof other / sizeof *other; i++)		// (beside the AY too, but the YM2612, whose DAC is the STE's)
		if (h[other[i].at >> 2])
			return other[i].say;
	if (!vgm.clk)
		return "VGM: no chip the cart has";
	if (h[29] >> 30)
		return "VGM: two AY8910, not played";
	if (vgm.clk < 250000 || vgm.clk > 4000000)
		return "VGM: no such clock";
	mu.voices = 3 + vgm.dma, strcpy(mu.kind, h[30] & 0x10 ? "VGM YM2149" : "VGM AY8910");
	i = h[6] / 44100 + 1, mu.len = h[6] && i < 65535 ? i : 0xFFFF;		// (and the end comes)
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
