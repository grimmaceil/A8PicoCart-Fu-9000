/**
 * Pro Tracker 3 modules (.PT3, Vortex Tracker II's too), for the core ay: a frame's registers from the module, which is read in place, byte by byte. In flash:
 * 0.7 ms of a field at most. After Bulba's (S. V. Bulba's) player for the Z80, by way of Volutar's C version, https://github.com/Volutar/pt3player aaa5c32,
 * MIT License (LICENSE, beside this file); two slips of that against the original put right (marked). TurboSound: two modules in a file, "02TS" at its
 * end, each on a chip of its own.
 * The module: 99 the tone table, 100 the delay, 102 the loop's position, 103 the patterns, 105 32 samples, 169 16 ornaments, 201 the list, 255 its end
 */
#include <string.h>
#include "ay.h"

static const uint8_t vol34[16][16] = {		// to version 3.4; later (volume x level) / 15, rounded
	{0}, {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1}, {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2}, {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3},
	{0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4}, {0, 0, 0, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5}, {0, 0, 0, 1, 1, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6},
	{0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7}, {0, 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6, 7, 7, 8}, {0, 0, 1, 1, 2, 3, 3, 4, 5, 5, 6, 6, 7, 8, 8, 9},
	{0, 0, 1, 2, 2, 3, 4, 4, 5, 6, 6, 7, 8, 8, 9, 10}, {0, 0, 1, 2, 3, 3, 4, 5, 6, 6, 7, 8, 9, 9, 10, 11}, {0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 8, 9, 11, 11, 12},
	{0, 0, 1, 2, 3, 4, 5, 6, 7, 7, 8, 9, 10, 11, 12, 13}, {0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}};
static const uint16_t notes[7][96] = {		// the four tone tables; 0, 3, 5: as they were to version 3.3
	{3105, 2931, 2766, 2611, 2464, 2326, 2195, 2072, 1956, 1846, 1742, 1645, 1552, 1465, 1383, 1305, 1232, 1163, 1097, 1036, 978, 923, 871, 822, 776,
	732, 691, 652, 616, 581, 548, 518, 489, 461, 435, 411, 388, 366, 345, 326, 308, 290, 274, 259, 244, 230, 217, 205, 194, 183, 172, 163, 154, 145,
	137, 129, 122, 115, 108, 102, 97, 91, 86, 81, 77, 72, 68, 64, 61, 57, 54, 51, 48, 45, 43, 40, 38, 36, 34, 32, 30, 28, 27, 25, 24, 22, 21, 20, 19,
	18, 17, 16, 15, 14, 13, 12},		// 0: Pro Tracker
	{3106, 2931, 2767, 2611, 2465, 2327, 2196, 2073, 1956, 1847, 1743, 1645, 1553, 1466, 1383, 1306, 1232, 1163, 1098, 1036, 978, 923, 871, 823, 776,
	733, 692, 653, 616, 582, 549, 518, 489, 462, 436, 411, 388, 366, 346, 326, 308, 291, 274, 259, 245, 231, 218, 206, 194, 183, 173, 163, 154, 145,
	137, 130, 122, 115, 109, 103, 97, 92, 86, 82, 77, 73, 69, 65, 61, 58, 54, 51, 49, 46, 43, 41, 39, 36, 34, 32, 31, 29, 27, 26, 24, 23, 22, 20, 19,
	18, 17, 16, 15, 14, 13, 12},
	{3832, 3600, 3424, 3200, 3032, 2856, 2696, 2544, 2400, 2272, 2136, 2016, 1916, 1800, 1712, 1600, 1516, 1428, 1348, 1272, 1200, 1136, 1068, 1021,
	958, 900, 856, 800, 758, 714, 674, 636, 600, 568, 534, 504, 479, 450, 428, 400, 379, 357, 337, 318, 300, 284, 266, 252, 239, 225, 214, 200, 189,
	178, 168, 159, 150, 142, 133, 126, 119, 112, 107, 100, 94, 89, 84, 79, 75, 71, 66, 63, 59, 56, 53, 50, 47, 44, 42, 39, 37, 35, 33, 31, 29, 28, 26,
	25, 23, 22, 21, 19, 18, 17, 16, 15},		// 1: Sound Tracker
	{3390, 3200, 3020, 2850, 2690, 2540, 2396, 2262, 2136, 2016, 1902, 1796, 1695, 1600, 1510, 1425, 1345, 1270, 1198, 1131, 1068, 1008, 951, 898, 847,
	800, 755, 712, 673, 635, 599, 566, 534, 504, 476, 449, 424, 400, 377, 356, 336, 317, 300, 283, 267, 252, 238, 224, 212, 200, 189, 178, 168, 159,
	150, 141, 133, 126, 119, 112, 106, 100, 94, 89, 84, 80, 75, 71, 67, 63, 60, 56, 53, 50, 47, 45, 42, 40, 38, 36, 34, 32, 30, 29, 27, 26, 25, 24, 21,
	20, 19, 18, 17, 16, 15, 14},		// 2: ASC
	{3344, 3157, 2980, 2812, 2655, 2506, 2365, 2232, 2107, 1989, 1877, 1772, 1672, 1578, 1490, 1406, 1327, 1253, 1182, 1116, 1053, 994, 939, 886, 836,
	789, 745, 703, 664, 626, 591, 558, 527, 497, 469, 443, 418, 395, 372, 352, 332, 313, 296, 279, 263, 249, 235, 221, 209, 197, 186, 176, 166, 157,
	148, 140, 132, 124, 117, 111, 105, 99, 93, 88, 83, 78, 74, 70, 66, 62, 59, 55, 52, 49, 47, 44, 41, 39, 37, 35, 33, 31, 29, 28, 26, 25, 23, 22, 21,
	20, 18, 17, 16, 15, 14, 13},
	{3290, 3106, 2931, 2767, 2611, 2465, 2327, 2196, 2073, 1956, 1847, 1743, 1645, 1553, 1466, 1383, 1306, 1232, 1163, 1098, 1036, 978, 923, 871, 823,
	776, 733, 692, 653, 616, 582, 549, 518, 489, 462, 436, 411, 388, 366, 346, 326, 308, 291, 275, 259, 245, 231, 218, 206, 194, 183, 173, 163, 154,
	145, 137, 130, 122, 115, 109, 103, 97, 92, 86, 82, 77, 73, 69, 65, 61, 58, 54, 51, 49, 46, 43, 41, 39, 36, 34, 32, 31, 29, 27, 26, 24, 23, 22, 20,
	19, 18, 17, 16, 15, 14, 13},		// 3: natural
	{3290, 3106, 2931, 2767, 2611, 2465, 2327, 2196, 2073, 1956, 1847, 1743, 1645, 1553, 1466, 1383, 1306, 1232, 1163, 1098, 1036, 978, 923, 871, 823,
	776, 733, 692, 653, 616, 582, 549, 518, 489, 462, 436, 411, 388, 366, 346, 326, 308, 291, 274, 259, 245, 231, 218, 206, 194, 183, 173, 163, 154,
	145, 137, 130, 122, 115, 109, 103, 97, 92, 86, 82, 77, 73, 69, 65, 61, 58, 54, 51, 49, 46, 43, 41, 39, 36, 34, 32, 31, 29, 27, 26, 24, 23, 22, 20,
	19, 18, 17, 16, 15, 14, 13}};
typedef struct {
	uint16_t at, orn, smp;				// where in the module: the pattern's next byte, the ornament, the sample
	int16_t tone, acc, slide, step, delta;
	uint8_t orns, ornl, ornp, smps, smpl, smpp;		// loop, length, place
	uint8_t vol, note, to, amp, env, on, skip, left, count, delay, gliss, flip, ond, offd;
	int8_t as; uint8_t ns, es;			// what amplitude, noise and envelope have slid by
} CH;
static struct {
	uint32_t base;						// where in the file the module begins
	CH ch[3];
	const uint16_t *notes;
	uint16_t env; int16_t eslide, eadd;
	uint8_t ver, tick, delay, noise, addn, ecount, edelay, pos, row;
} pt[2];
static uint32_t rd(int m, uint32_t a) { return ay_rd(pt[m].base + (uint16_t)a); }
static uint32_t rd2(int m, uint32_t a) { return rd(m, a) | rd(m, a + 1) << 8; }

const char *pt3_open(void)
{
	uint32_t n = mu.size, i;
	af.chips = 1;
	if (n > 16 && ay_rd(n - 4) == '0' && ay_rd(n - 2) == 'T' && ay_rd(n - 1) == 'S') {
		if (ay_rd(n - 3) != '2')
			return "PT3: three chips, not played";
		af.chips = 2, pt[1].base = ay_rd(n - 12) | ay_rd(n - 11) << 8;
	}
	for (int m = 0; m < af.chips; m++)
		if (pt[m].base + 202 > n || pt[m].base + rd2(m, 103) >= n || rd(m, 201) == 255 || !rd(m, 100))
			return "Not a YM, VTX, PT3, AY or KSS";
	if (ay_rd(62) == ' ' && ay_rd(63) == 'b' && ay_rd(64) == 'y' && ay_rd(65) == ' ') {		// "... compilation of TITLE by AUTHOR"
		mu_read(mu.title, 30, 32), mu_read(mu.author, 66, 32);
		for (i = 32; i && mu.title[i - 1] <= ' '; )
			mu.title[--i] = 0;
		mu.title[32] = 0;
		for (i = 32; i && mu.author[i - 1] <= ' '; )
			mu.author[--i] = 0;
		mu.author[32] = 0;
	}
	af.kind = K_PT3, af.clk = 1773400, af.rate = 50, mu.voices = af.chips * 3, mu.len = 0xFFFF;
	strcpy(mu.kind, af.chips == 2 ? "PT3 2 x AY8910" : "PT3 AY8910");
	return 0;
}

static void orn(int m, CH *c, uint32_t i) { c->orn = rd2(m, 169 + i * 2), c->orns = rd(m, c->orn), c->ornl = rd(m, c->orn + 1), c->orn += 2, c->ornp = 0; }
static void smp(int m, CH *c, uint32_t at) { c->smp = rd2(m, 105 + at), c->smps = rd(m, c->smp), c->smpl = rd(m, c->smp + 1), c->smp += 2; }
static void place(int m)				// the list's position: three patterns
{
	uint32_t a = rd2(m, 103) + rd(m, 201 + pt[m].pos) * 2;
	for (int i = 0; i < 3; i++, a += 2)
		pt[m].ch[i].at = rd2(m, a);
	pt[m].noise = pt[m].row = 0;
}
void pt3_song(void)
{
	for (int m = 0; m < af.chips; m++) {
		uint32_t base = pt[m].base, v = rd(m, 13) - '0';
		memset(pt + m, 0, sizeof *pt);
		pt[m].base = base, pt[m].ver = v = v < 10 ? v : 6, pt[m].delay = rd(m, 100), pt[m].tick = 1;
		static const uint8_t table[2][4] = {{1, 2, 4, 6}, {0, 2, 3, 5}};
		pt[m].notes = notes[table[v < 4][rd(m, 99) & 3]];
		for (CH *c = pt[m].ch; c < pt[m].ch + 3; c++)
			orn(m, c, 0), smp(m, c, 2), c->vol = 15, c->left = 1;
		place(m);
	}
}

static void row(int m, CH *c, uint8_t *r)		// a channel's next note
{
	uint8_t fx[8];
	uint32_t n = 0, k, op, was = c->note;
	int slid = c->slide;
	for (k = 0; k < 256; k++) {					// (a good one ends itself)
		op = rd(m, c->at++);
		if (op >= 0xF0)
			orn(m, c, op & 15), smp(m, c, rd(m, c->at++)), c->env = 0;
		else if (op > 0xD0)
			smp(m, c, (op - 0xD0) * 2);
		else if (op == 0xD0)
			break;
		else if (op > 0xC0)
			c->vol = op & 15;
		else if (op == 0xC0 || (op >= 0x50 && op < 0xB0)) {		// a rest, a note
			c->on = op != 0xC0;
			if (c->on)
				c->note = op - 0x50;
			c->smpp = c->ornp = c->as = c->ns = c->es = c->count = c->flip = 0, c->slide = c->acc = 0;
			break;
		} else if (op == 0xB1)
			c->skip = rd(m, c->at++);
		else if (op == 0xB0)
			c->env = c->ornp = 0;
		else if (op >= 0x40 && op < 0x50)
			orn(m, c, op & 15);
		else if (op >= 0x20 && op < 0x40)
			pt[m].noise = op - 0x20;
		else if (op >= 0x10) {					// $B2-$BF, $11-$1F: the envelope, the latter with a sample; $10: none, a sample
			c->env = op != 0x10, c->ornp = 0;
			if (c->env)
				r[13] = op >= 0xB2 ? op - 0xB1 : op - 0x10, pt[m].env = rd(m, c->at) << 8 | rd(m, c->at + 1), c->at += 2, pt[m].eslide = 0, pt[m].ecount = 0;
			if (op < 0x20)
				smp(m, c, rd(m, c->at++));
		} else if (op && n < 8)
			fx[n++] = op;
	}
	while (n--)
		switch (fx[n]) {						// what the effects take follows the note, the last one's first
		case 1:									// a slide: every so many frames, by
			c->delay = c->count = rd(m, c->at), c->step = rd2(m, c->at + 1), c->at += 3, c->gliss = 1, c->flip = 0;
			if (!c->count && pt[m].ver >= 7)
				c->count = 1;
			break;
		case 2:									// a slide to the note (its goal in the file is the wrong way round: not read)
			c->delay = c->count = rd(m, c->at), c->step = rd2(m, c->at + 3), c->at += 5, c->gliss = c->flip = 0;
			if (c->step < 0)
				c->step = -c->step;
			c->delta = pt[m].notes[c->note % 96] - pt[m].notes[was % 96], c->to = c->note, c->note = was;
			if (pt[m].ver >= 6)
				c->slide = slid;
			if ((int16_t)(c->delta - c->slide) < 0)
				c->step = -c->step;
			break;
		case 3: c->smpp = rd(m, c->at++); break;
		case 4: c->ornp = rd(m, c->at++); break;
		case 5: c->ond = c->flip = rd(m, c->at), c->offd = rd(m, c->at + 1), c->at += 2, c->count = 0, c->slide = 0; break;		// on and off
		case 8: pt[m].edelay = pt[m].ecount = rd(m, c->at), pt[m].eadd = rd2(m, c->at + 1), c->at += 3; break;
		case 9: pt[m].delay = rd(m, c->at++);
		}
	c->left = c->skip;
}

int pt3_frame(int m, uint8_t *r)
{
	int got = 0, i, t, mix = 0;
	uint8_t adde = 0;							// (8 bits, as in the original)
	CH *c = pt[m].ch;
	r[13] = 255;
	if (!--pt[m].tick) {
		for (i = 0; i < 3; i++, c++)
			if (!--c->left) {
				if (!i && !rd(m, c->at)) {
					if (rd(m, 201 + ++pt[m].pos) == 255 || !pt[m].pos)
						pt[m].pos = rd(m, 102), got = 2;
					place(m);
				}
				row(m, c, r);
			}
		pt[m].tick = pt[m].delay, got |= !(pt[m].row++ & 3);
	}
	for (i = 0, c = pt[m].ch; i < 3; i++, c++) {
		c->amp = 0;
		if (c->on) {
			uint32_t s = c->smp + c->smpp * 4, b0 = rd(m, s), b1 = rd(m, s + 1), j;
			t = rd2(m, s + 2) + c->acc;
			if (b1 & 0x40)
				c->acc = t;
			j = (uint8_t)(c->note + rd(m, c->orn + c->ornp));
			c->tone = (t + c->slide + pt[m].notes[j > 127 ? 0 : j > 95 ? 95 : j]) & 0xFFF;
			if (c->count && !--c->count) {
				c->slide += c->step, c->count = c->delay;
				if (!c->gliss && (c->step < 0 ? c->slide <= c->delta : c->slide >= c->delta))
					c->note = c->to, c->count = 0, c->slide = 0;
			}
			if (b0 & 0x80)
				c->as += b0 & 0x40 ? c->as < 15 : -(c->as > -15);
			t = (b1 & 15) + c->as, t = t < 0 ? 0 : t > 15 ? 15 : t;
			c->amp = pt[m].ver < 5 ? vol34[c->vol][t] : (c->vol * t * 2 + 15) / 30;
			if (!(b0 & 1) && c->env)
				c->amp |= 16;
			if (b1 & 0x80) {					// the envelope's period: 5 bits, signed, on what it has slid by (slip 1: the C version's precedence)
				j = (b0 >> 1 & 15) - (b0 >> 1 & 16) + c->es, adde += j;
				if (b1 & 0x20)
					c->es = j;
			} else {
				pt[m].addn = (b0 >> 1) + c->ns;
				if (b1 & 0x20)
					c->ns = pt[m].addn;
			}
			mix |= b1 >> 1 & 0x48;
			if (++c->smpp >= c->smpl)
				c->smpp = c->smps;
			if (++c->ornp >= c->ornl)
				c->ornp = c->orns;
		}
		mix >>= 1;
		if (c->flip && !--c->flip)
			c->on = !c->on, c->flip = c->on ? c->ond : c->offd;
		r[i * 2] = c->tone, r[i * 2 + 1] = c->tone >> 8, r[8 + i] = c->amp;
	}
	t = pt[m].env + (int8_t)adde + pt[m].eslide;		// (slip 2: signed)
	r[6] = (pt[m].noise + pt[m].addn) & 31, r[7] = mix, r[11] = t, r[12] = t >> 8;
	if (pt[m].ecount && !--pt[m].ecount)
		pt[m].ecount = pt[m].edelay, pt[m].eslide += pt[m].eadd;
	return got;
}
