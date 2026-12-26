/**
 * The core mos's files (mos.h): a SID's, a SAP's, an NSF's header read into mos and mu. In flash: it runs once a file. A header may say anything:
 * bytes past the file's end are 0 (mos_b), addresses are 16 bits, a song's number is held under the songs' count, and mos.c keeps the 6502 in its 64K.
 */
#include <string.h>
#include "mos.h"

static int be(uint32_t p) { return mos_b(p) << 8 | mos_b(p + 1); }
static uint32_t le4(uint32_t p) { return mos_w(p) | (uint32_t)mos_w(p + 2) << 16; }

static void timing(uint32_t clk, int frame) { mos.clk = clk, mos.frame = frame; }
// The machine's clock into the steps' numbers: cycles a quarter line, quarter lines a cycle
void mos_rate(void)
{
	uint32_t clk = mos.clk;
	mos.cpq = (((uint64_t)clk << 14) + mu.rate / 2) / mu.rate;
	mos.qpc = (((uint64_t)mu.rate << 26) + clk / 2) / clk;
	mos.apuk = ((uint64_t)clk << 22) / mu.rate;
	// pi fc / fs, 24 bits, fs four times the rate; fc 6 Hz a step of the cutoff on the 8580, 8.29 and 1,366 steps lower on the 6581 (cRSID)
	mos.fa = (mos.flags & M8580 ? 10 : -1366) * 13176795LL / mu.rate;
	mos.fb = (mos.flags & M8580 ? 600 : 829) * 13176795LL / 100 / mu.rate;
}
static void songs(int n, int first)
{
	mu.songs = n < 1 ? 1 : n > 255 ? 255 : n;
	mu.song = first >= 0 && first < mu.songs ? first : 0;
}
static void text(char *to, uint32_t p, uint32_t n)		// up to n bytes, or to their NUL
{
	n = n > 39 ? 39 : n;
	for (; n-- && mos_b(p); p++)
		*to++ = mos_b(p);
	*to = 0;
}

static const char *open_sid(void)
{
	int ver = be(4), f = ver > 1 ? be(0x76) : 0, off = be(6);
	if (off < 0x76 || off + 2u >= mu.size)
		return "SID: cut short";
	mos.mach = C64;
	if (mos_b(0) == 'R') {
		mos.flags = RSID;
		if (f & 2)
			return "SID: a BASIC tune, not played";
	} else if (f & 1)
		return "SID: MUS data, not played";
	if ((f >> 2 & 3) == 2)
		mos.flags |= NTSC;
	if ((f >> 4 & 3) == 2)
		mos.flags |= M8580;
	if (ver > 2 && be(0x7A))		// the second and third SID's addresses
		mos.flags |= MORE;
	mos.load = be(8), mos.init = be(10), mos.play = be(12);
	if (!mos.load)
		mos.load = mos_w(off), off += 2;
	if (!mos.init)
		mos.init = mos.load;
	mos.data = off, mos.end = mu.size;
	if (mos.flags & NTSC)
		timing(1022727, 263 * 65);
	else
		timing(985248, 312 * 63);
	songs(be(14), be(16) - 1), mu.voices = 3;
	text(mu.title, 0x16, 32), text(mu.author, 0x36, 32), strcpy(mu.kind, mos.flags & M8580 ? "SID 8580" : "SID 6581");
	return 0;
}

static int number(const char *s, int base)		// up to the first character that is no digit
{
	int v = 0, c;
	for (; (c = *s | 32) >= '0' && (c -= c > '9' ? 'a' - 10 : '0') >= 0 && c < base && v < 0x100000; s++)
		v = v * base + c;
	return v;
}
static void quoted(char *to, const char *s)		// NAME "...": empty where it says <?>
{
	int i = 0;
	if (*s++ == '"' && strncmp(s, "<?>", 3))
		for (; i < 39 && s[i] && s[i] != '"'; i++)
			to[i] = s[i];
	to[i] = 0;
}
static const char *open_sap(void)
{
	uint32_t p = 0, e;
	int n = 1, first = 0, times = 0, i, k;
	char l[48];						// (NAME and 39 characters)
	for (;; p = e) {				// lines of text; what is no such line is the data (TYPE R has no other sign)
		for (e = p, i = 0; (k = mos_b(e++)) >= 32 && k < 127; )
			if (i < (int)sizeof l - 1)
				l[i++] = k;
		if (k == 13)
			k = mos_b(e++);
		if (k != 10)
			break;
		l[i] = 0;
		if (!strncmp(l, "TYPE ", 5)) mos.type = l[5];
		else if (!strncmp(l, "INIT ", 5)) mos.init = number(l + 5, 16);
		else if (!strncmp(l, "PLAYER ", 7)) mos.play = number(l + 7, 16);
		else if (!strncmp(l, "MUSIC ", 6)) mos.music = number(l + 6, 16);
		else if (!strncmp(l, "COVOX ", 6)) mos.covox = number(l + 6, 16) >> 8;
		else if (!strncmp(l, "FASTPLAY ", 9)) mos.every = number(l + 9, 10);
		else if (!strncmp(l, "SONGS ", 6)) n = number(l + 6, 10);
		else if (!strncmp(l, "DEFSONG ", 8)) first = number(l + 8, 10);
		else if (!strncmp(l, "STEREO", 6)) mos.flags |= STEREO;
		else if (!strncmp(l, "NTSC", 4)) mos.flags |= NTSC;
		else if (!strncmp(l, "NAME ", 5)) quoted(mu.title, l + 5);
		else if (!strncmp(l, "AUTHOR ", 7)) quoted(mu.author, l + 7);
		else if (!strncmp(l, "TIME ", 5) && times < 256) {		// a song's, m:ss with a fraction: seconds, rounded up
			const char *s = strchr(l, ':'), *f = strchr(l, '.');
			i = s ? number(l + 5, 10) * 60 + number(s + 1, 10) + !!f : 0;
			mos.len[times++] = i < 65535 ? i : 0;
		}
	}
	if (!mos.type || !strchr("BCDSR", mos.type))
		return "SAP: no such TYPE";
	if (mos.type == 'C' ? !mos.play : mos.type != 'R' && (!mos.init || (mos.type == 'B' && !mos.play)))
		return "SAP: no INIT or PLAYER";
	if (mos.type == 'C')
		mos.play += 6;
	mos.data = p, mos.end = mu.size;
	if (p >= mu.size)
		return "SAP: cut short";
	if (mos.type == 'R')
		n = 1, mos.len[0] = 0xFFFF;		// (its end is the file's)
	songs(n, first), strcpy(mu.kind, "SAP  "), mu.kind[4] = mos.type;
	return 0;
}
static void atari(void)			// the machine of a SAP's, a tracker's: mos.every is lines so far
{
	mos.mach = ATARI;
	int k = mos.every;
	if (mos.flags & NTSC)
		timing(1789773, 262 * 114), k = k ? k : 262;
	else
		timing(1773447, 312 * 114), k = k ? k : 312;
	mos.every = 114 * (mos.type == 'S' ? 78 : k);
	mu.voices = mos.flags & STEREO ? 8 : 4;
	if (mos.flags & STEREO)
		strcat(mu.kind, " stereo");
}

static const char *open_nsf(void)
{
	int us = 0, chip = 0, region = 0, any = 0, i;
	mos.mach = NES, mos.end = mu.size;
	if (mos_b(4) == 0x1A) {
		mos.load = mos_w(8), mos.init = mos_w(10), mos.play = mos_w(12);
		region = mos_b(0x7A), chip = mos_b(0x7B), us = mos_w((region & 3) == 1 ? 0x78 : 0x6E);
		for (i = 0; i < 8; i++)
			any |= mos.bank[i] = mos_b(0x70 + i);
		songs(mos_b(6), mos_b(7) - 1), mos.data = 0x80;
		text(mu.title, 0x0E, 32), text(mu.author, 0x2E, 32);
	} else							// NSFe: chunks, a length and a name each
		for (uint32_t p = 4, n; p + 8 <= mu.size; p += n) {
			uint32_t id = le4(p + 4);
			n = le4(p), p += 8;
			if (n > mu.size - p)
				n = mu.size - p;
			if (id == 0x4F464E49) {			// INFO
				mos.load = mos_w(p), mos.init = mos_w(p + 2), mos.play = mos_w(p + 4), region = mos_b(p + 6), chip = mos_b(p + 7);
				songs(mos_b(p + 8), n > 9 ? mos_b(p + 9) : 0);
			} else if (id == 0x4B4E4142)	// BANK
				for (i = 0; i < 8 && i < (int)n; i++)
					any |= mos.bank[i] = mos_b(p + i);
			else if (id == 0x45544152)		// RATE
				us = mos_w(p);
			else if (id == 0x656D6974) {	// time: a song's ms, below 0 not known
				for (i = 0; i < 256 && i * 4u + 4 <= n; i++) {
					uint32_t ms = le4(p + i * 4);
					mos.len[i] = ms < 65000000 ? (ms + 999) / 1000 : 0;
				}
			} else if (id == 0x68747561) {	// auth: the game, the artist
				text(mu.title, p, n);
				for (i = 0; i < (int)n && mos_b(p + i); i++) ;
				text(mu.author, p + i + 1, n - i);
			} else if (id == 0x41544144)	// DATA
				mos.data = p, mos.end = p + n;
			else if (id == 0x444E454E)		// NEND
				break;
		}
	if (chip)
		return "NSF: expansion chip, not played";
	if (!mos.data || mos.data >= mos.end)
		return "NSF: cut short";
	bool pal = (region & 3) == 1;
	uint32_t clk = pal ? 1662607 : 1789773;
	mos.flags = (pal ? 0 : NTSC) | (any ? BANKED : 0);
	timing(clk, clk / 60);
	mos.every = us ? (int)((uint64_t)us * clk / 1000000) : pal ? 33247 : 29781;
	mu.voices = 5, strcpy(mu.kind, "NSF");
	return 0;
}

const char *mos_open(uint8_t *ram, uint32_t n)
{
	(void)n;						// (64K at least: memmap_custom.ld)
	mos.mem = ram;
	uint32_t id = le4(0);
	if (id == 0x44495350 || id == 0x44495352)		// PSID, RSID
		return open_sid();
	if (id == 0x4D53454E || id == 0x4546534E)		// NESM, NSFE
		return open_nsf();
	const char *m = (id & 0xFFFFFF) == 0x504153 ? open_sap() : mod6_open();
	if (!m)
		atari();
	return m;
}
