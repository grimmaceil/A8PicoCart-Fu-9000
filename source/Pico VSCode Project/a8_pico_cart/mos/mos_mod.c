/**
 * The Atari trackers' own files, known by their names: CMC CM3 CMR CMS DMC, DLT, MPT MPD MD1 MD2, RMT, TMC TM8, TM2, FC. A tracker's 6502 player
 * (players.h) and the module go into the 64K with a few bytes that start them, the ones ASAP's converter writes: from there on it is a SAP file.
 * After ASAP (asapinfo.fu, asap.fu, asapwriter.fu; Piotr Fusik, GPL 2 or later). In flash: it runs once a file, and once a start.
 * Opening reads the module into the 64K as it is and walks each song's positions and patterns for its length: a song is what no song before went
 * through. A module may say anything: M() stays in the 64K, a walk ends after ROWS rows.
 */
#include <string.h>
#include <strings.h>
#include "ff.h"
#include "flash_fs.h"
#include "mos.h"
#include "players.h"

enum { CMC, CM3, CMR, CMS, DLT, MPT, MD1, MD2, RMT, TMC, TM2, FC };
static const struct { char e[4]; uint8_t t; } names[] = {{"CMC", CMC}, {"CM3", CM3}, {"CMR", CMR}, {"CMS", CMS}, {"DMC", CMC}, {"DLT", DLT},
	{"MPT", MPT}, {"MPD", MPT}, {"MD1", MD1}, {"MD2", MD2}, {"RMT", RMT}, {"TMC", TMC}, {"TM8", TMC}, {"TM2", TM2}, {"FC", FC}};
#define M(i)	mos.mem[(uint16_t)(i)]
#define ROWS	100000				// of all songs together (0.2 s here; 32 songs of 3 minutes at 3 calls a row are 96,000)
#define SONGS	32
static int left;					// of ROWS
static uint8_t done[256], seen[256];	// the positions some song went through, this one (not on the stack: f_open comes on top of it)

static int w(int i) { return M(i) | M(i + 1) << 8; }
static void add(int calls, int lines)		// a song's end: its length, rounded up to a second
{
	uint32_t ms = (int64_t)calls * lines * 38000 / 591149;		// (114 cycles a line, 1,773,447 a second)
	mos.len[mu.songs++] = ms < 65534000 ? (ms + 999) / 1000 : 65534;
}

static void cmc_song(int pos, int t, int lines)
{
	int tempo = M(0x19), calls = 0, from = 0, to = 0, times = 0, i;
	memset(seen, 0, 0x55);			// 1: since the last row was played, 2 before, 3 in a repeat
	while (pos >= 0 && pos < 0x55 && left-- > 0) {
		if (pos == to && times > 0) {
			for (i = 0; i < 0x55; i++)
				if (seen[i] & 1)
					seen[i] = 0;
			times--, pos = from;
		}
		if (seen[pos])
			break;
		seen[pos] = 1;
		int a = M(0x206 + pos), b = M(0x25B + pos), c = M(0x2B0 + pos);
		if (a == 0xFE || b == 0xFE || c == 0xFE) {
			pos++;
			continue;
		}
		switch (a | (t == CMS ? 7 : 15)) {
		case 0x97:					// (CMS: a pause)
			if (b < 128)
				calls += b + (c < 128 ? c * 50 : 0);
			/* fall through */
		case 0x87: case 0xA7: pos++; break;		// (CMS: volume, mode)
		case 0x8F: case 0xEF: pos = -1; break;
		case 0x9F: pos = b; break;
		case 0xAF: pos -= b; break;
		case 0xBF: pos += b; break;
		case 0xCF:
			if (b < 128)
				tempo = b, pos++;
			else
				pos = -1;
			break;
		case 0xDF: from = ++pos, to = pos + b, times = c - 1; break;
		default:
			for (i = 0; i < 0x55; i++)
				if (seen[i] == 1)
					seen[i] = times > 0 ? 3 : 2;
			calls += tempo * (t == CM3 ? 48 : 64), pos++;
		}
	}
	add(calls, lines);
}

static bool dlt_empty(int pos) { return M(0x2006 + pos) >= 0x43 && M(0x2106 + pos) >= 0x40 && M(0x2206 + pos) >= 0x40 && M(0x2306 + pos) >= 0x40; }
static bool dlt_end(int pos, int i)		// a pattern's last row in one of the four voices
{
	for (int c = 0; c < 4; c++) {
		int p = M(0x2006 + (c << 8) + pos), o = 6 + (p << 7) + (i << 1);
		if (p < 64 && !(M(o) & 0x80) && M(o + 1) & 0x80)
			return 1;
	}
	return 0;
}
static void dlt_song(int pos)
{
	int calls = 0, tempo = 6, i;
	while (pos < 128 && !done[pos] && dlt_empty(pos))
		done[pos++] = 1;
	mos.pos[mu.songs] = pos;
	while (pos < 128 && !done[pos]) {
		int a = M(0x2006 + pos);
		done[pos] = 1;
		if (a == 0x40 || dlt_empty(pos))
			break;
		if (a == 0x41)
			pos = M(0x2086 + pos);
		else if (a == 0x42)
			tempo = M(0x2086 + pos++);
		else {
			for (i = 0; i < 64 && !dlt_end(pos, i); i++)
				calls += tempo;
			pos++;
		}
	}
	if (calls)
		add(calls, 312);
}

static int mpt_track(int c) { return M(0x1C6 + c) | M(0x1CA + c) << 8; }
static int mpt_first(void)			// the first instrument's or pattern's address: the tracks' end
{
	for (int i = 6; i < 0xC6; i += 2)
		if (w(i))
			return w(i);
	return w(4) + 1;
}
static void mpt_song(int n, int pos, int lines)
{
	int o = w(2) - 6 - mos.bug, t0 = mpt_track(1) - mpt_track(0), tempo = M(0x1CF), calls = 0, at[4], gap[4] = {0}, wait[4], c, i;
	memset(seen, 0, 256);
	while (pos < n && !seen[pos] && left > 0) {
		seen[pos] = done[pos] = 1;
		if (M(0x1D0 + pos * 2) == 0xFF) {
			pos = M(0x1D1 + pos * 2);
			continue;
		}
		for (c = 3; c >= 0; c--) {
			i = M((mos.bug ? 0x1D0 + c * t0 : mpt_track(c) - o) + pos * 2);
			if (i >= 0x40)
				break;
			i = w(0x46 + i * 2), at[c] = i ? i - o : 0, wait[c] = 0;
		}
		if (c >= 0)
			break;
		for (int rows = M(0x1CE); --rows >= 0 && left-- > 0; calls += tempo)
			for (c = 3; c >= 0; c--) {
				if (!at[c] || --wait[c] >= 0)
					continue;
				while ((i = M(at[c]++)) >= 0x40 && i != 0xFE && left-- > 0)
					if (i >= 0xE0)
						rows = 0;
					else if (i >= 0xD0)
						tempo = i - 0xCF;
					else if (i >= 0x80 && i < 0xC0)
						gap[c] = i - 0x80;
				wait[c] = gap[c];
			}
		pos++;
	}
	if (calls)
		add(calls, lines);
}

// The calls an instrument is heard for, begun at volume vol and age calls old
static int rmt_heard(int ins, int vol, int age, bool second)
{
	static const uint8_t least[16] = {16, 8, 4, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1};		// the envelope's volume that makes a sound
	int o = w(2) - 6, per = M(0xC), call = age * per, calls = call, slide = 128;
	bool quiet = 0;
	ins = w(0xE) - o + ins * 2;
	if (!M(ins + 1))
		return 0;
	ins = w(ins) - o;
	int i = M(ins) + 1 + call * 3, end = M(ins + 2) + 3, loop = M(ins + 3), depth = M(ins + 6), min = M(ins + 7);
	if (loop >= end)
		return 0;
	if (i >= end)
		i = (i - end) % (end - loop) + loop;
	else
		for (; i < end; i += 3, call++)
			if ((M(ins + i) >> (second ? 4 : 0) & 15) >= least[vol])
				calls = call + 1;
	while (depth) {
		if (i >= end) {
			if (quiet)
				break;
			quiet = 1, i = loop;
		}
		if ((M(ins + i) >> (second ? 4 : 0) & 15) >= least[vol])
			calls = call + 1, quiet = 0;
		call++, i += 3, slide -= depth;
		if (slide < 0) {
			slide += 256;
			if (--vol <= min)
				break;
		}
	}
	return calls / per;
}
static void rmt_song(int n, int sh, int pos)
{
	struct { int16_t gap; uint8_t ins, vol; int from, at, begun, set; } v[8];		// begun, set: when the instrument began, the volume was set
	int o = w(2) - 6, tempo = M(0xB), t = 0, song = w(0x14) - o, lo = w(0x10) - o, hi = w(0x12) - o, i, c, most = 0;
	memset(v, 0, sizeof v), memset(seen, 0, 256);
	while (pos < n && !seen[pos] && left > 0) {
		int l = song + (pos << sh);
		seen[pos] = done[pos] = 1;
		if (M(l) == 0xFE) {
			pos = M(l + 1);
			continue;
		}
		for (c = 0; c < 1 << sh; c++) {
			i = M(l + c), v[c].gap = i == 0xFF ? 256 : 0;
			if (i != 0xFF && (v[c].from = v[c].at = (M(lo + i) | M(hi + i) << 8) - o) < 0)
				return;
		}
		for (int rows = M(0xA); --rows >= 0 && left-- > 0; ) {
			for (c = 0; c < 1 << sh && rows >= 0; c++) {
				if (--v[c].gap > 0)
					continue;
				for (;;) {
					i = M(v[c].at++);
					if ((i & 63) < 62) {			// a note, or (61) a volume alone
						i |= M(v[c].at++) << 8;
						if ((i & 63) != 61)
							v[c].ins = i >> 10, v[c].begun = t;
						v[c].vol = i >> 6 & 15, v[c].set = t;
					} else if ((i & 63) == 62)
						v[c].gap = i == 62 ? M(v[c].at++) : i >> 6;
					else if (i == 0xFF)
						rows = -1;
					else {
						if (i == 0xBF)
							v[c].at = v[c].from + M(v[c].at);
						else
							tempo = M(v[c].at++);
						if (left-- > 0)
							continue;
					}
					break;
				}
			}
			if (rows >= 0)
				t += tempo;
		}
		pos++;
	}
	for (c = 0; c < 1 << sh; c++) {
		i = v[c].begun + rmt_heard(v[c].ins, v[c].vol, v[c].set - v[c].begun, c > 3);
		most = i > most ? i : most;
	}
	if (t > most)					// (silence at the end is no part of it)
		t = most;
	if (t)
		add(t, 312);
}

static void tmc_song(int pos)
{
	int o = w(2) - 6, tempo = M(0x24) + 1, calls = 0, at[8], gap[8], c, i;
	for (; pos < 0x4000 && M(0x1B5 + pos) < 0x80 && left > 0; pos += 16) {
		for (c = 7; c >= 0; c--)
			i = M(0x1B5 + pos - 2 * c), at[c] = (M(0xA6 + i) | M(0x126 + i) << 8) - o, gap[c] = 0;
		for (int rows = 64; --rows >= 0 && left-- > 0; calls += tempo)
			for (c = 7; c >= 0; c--) {
				if (--gap[c] >= 0)
					continue;
				while ((i = M(at[c]++)) >= 0x80 && i < 0xC0 && left-- > 0) ;
				if (i >= 0xC0)
					gap[c] = i - 0xBF;
				else {
					if (i >= 0x40) {
						int b = M(at[c]++);
						if (b & 0x7F)
							tempo = (b & 0x7F) + 1;
						else
							rows = 0;
						if (i == 0x40 && b < 0x80)
							continue;
					}
					at[c]++;
				}
			}
	}
	add(calls, 312);
}
static void tm2_song(int pos, int lines)
{
	int o = w(2) - 6, tempo = M(0x24) + 1, calls = 0, at[8], gap[8], c, i, rows;
	for (; pos < 0x4000 && (rows = M(0x396 + pos)) && rows < 0x80 && left > 0; pos += 17) {
		for (c = 7; c >= 0; c--)
			i = M(0x395 + pos - 2 * c), at[c] = (M(0x106 + i) | M(0x206 + i) << 8) - o, gap[c] = 0;
		for (; --rows >= 0 && left-- > 0; calls += tempo)
			for (c = 7; c >= 0; c--) {
				if (--gap[c] >= 0)
					continue;
				while ((i = M(at[c]++)) >= 0xC0 && i < 0xD0 && left-- > 0)
					tempo = i - 0xBF;
				if (!i || (i >= 0x40 && i < 0x80) || (i >= 0xD0 && i < 0xE0))
					at[c]++;
				else if (i < 0x40)
					at[c] += M(at[c]) >= 0x80 ? 2 : 1;
				else if (i == 0x80)
					gap[c] = M(at[c]++);
				else if (i >= 0xF0)
					gap[c] = i == 0xFF ? 64 : i - 0xF0;
				else if (i >= 0xE0)
					at[c] += 2;
			}
	}
	add(calls, lines);
}

static int fc_cmd(const int *at, int c) { return M(3 + (c << 8) + at[c]); }
static bool fc_over(const int *at)		// a voice at its STOP, or all three at their LOOP
{
	int loops = 0;
	for (int c = 0; c < 3; c++) {
		if (at[c] > 255 || fc_cmd(at, c) == 0xFE)
			return 1;
		loops += fc_cmd(at, c) == 0xFF;
	}
	return loops == 3;
}
static bool fc_songs(void)
{
	uint16_t pat[64];
	int o = 0x383, i, c, pos = 0;
	for (i = 0; i < 64 + 32; i++) {		// the patterns, then the envelopes, each to its $FF
		if (i < 64)
			pat[i] = o;
		while (M(o) != 0xFF)
			if (++o >= (int)mu.size)
				return 0;
		o++;
	}
	while (pos < 256 && mu.songs < SONGS && left > 0) {
		int at[3] = {pos, pos, pos}, wait[3] = {0}, dur[3] = {0}, in[3] = {0}, calls = 0;
		while (!fc_over(at) && left-- > 0) {
			for (c = 0; c < 3; c++) {
				if (fc_cmd(at, c) == 0xFF || wait[c]-- > 0)
					continue;
				while (at[c] < 256 && (i = fc_cmd(at, c)) < 0xFE && left-- > 0)
					if (i < 0x40) {
						i = M(pat[i] + in[c]++);
						if (i < 0x40) {
							wait[c] = dur[c];
							break;
						}
						if (i < 0x60)
							dur[c] = i - 0x40;
						else if (i == 0xFF)
							wait[c] = dur[c] = in[c] = 0, at[c]++;
					} else
						at[c] += i == 0x40 ? 2 : 1;
			}
			if (fc_over(at))
				break;
			calls += M(2);
		}
		for (pos = c = 0; c < 3; c++) {
			i = at[c] + (in[c] > 0) + 1;
			pos = i > pos ? i : pos;
		}
		if (pos <= 256)
			add(calls, 312);
	}
	return 1;
}

// A MD1's, a MD2's samples: the file beside it, .D15 or .D8. Its sectors go behind the module's in mu_list, its head (16 first pages, 16 last
// ones + 1) is checked; its bytes as far as those say, or 0. (As mus_open's list: a seek one byte into a sector leaves its place in f.sect)
static int samples(const char *ext)
{
	FIL f;
	uint8_t h[32];
	int k = (mu.size + 511) >> 9, n, i, end = 0;
	char *e = strrchr(mu.path, '.') + 1, was[4];
	memcpy(was, e, 4), strcpy(e, ext);
	i = f_open(&f, mu.path, FA_READ), memcpy(e, was, 4);
	if (i != FR_OK)
		return 0;
	n = f_size(&f), n = n > 12320 ? 12320 : n;
	for (i = 0; i < n; i += 512)
		f_lseek(&f, i + 1), mu_list[k + (i >> 9)] = (flash_fs_sector_offset(f.sect) - HW_FLASH_STORAGE_BASE) >> 9;
	f_close(&f);
	if (n < 288)
		return 0;
	mu_read(h, k << 9, 32);
	for (i = 0; i < 16 && h[i]; i++) {
		if ((i && h[i] != end) || h[16 + i] <= h[i])
			return 0;
		end = h[16 + i];
	}
	i = ((end - h[0]) << 8) + 32;		// (what is behind them could go past the 64K)
	return end && n >= i ? i : 0;
}

const char *mod6_open(void)
{
	const char *e = strrchr(mu.path, '.');
	unsigned i;
	int t, n, x, last, pos, k, lines = 312;
	for (i = 0; !e || strcasecmp(e + 1, names[i].e); )
		if (!e || ++i == sizeof names / sizeof *names)
			return "Not a SID, SAP or NSF file";
	t = names[i].t, strcpy(mu.kind, names[i].e);
	if (mu.size > 0xFE00)
		return "Atari tune: over 64K";
	memset(mos.mem, 0, 65536), mu_read(mos.mem, 0, mu.size);
	left = ROWS, mu.songs = 0, mos.mod = t + 1, mos.type = t < DLT ? 'C' : 'B';
	if (t == FC) {					// (no addresses: always at $0A00)
		if (w(0) != 0x2326 || mu.size > 0xC600 || !fc_songs())
			return "FC: not such a file";
		mos.music = 0xA00;
	} else {
		mos.music = w(2), last = w(4), n = last + 1 - mos.music, x = mu.size - 6 - n;		// x: bytes behind it
		if ((w(0) != 0xFFFF && w(0)) || n < (t == RMT ? 0x2A : 0x1CA) || (mos.music < 0xD800 && last >= 0xD000))
			return "Not such an Atari tune";
		if (x < 0)
			return "Atari tune: cut short";
		switch (t) {
		case CMC: case CM3: case CMR: case CMS:
			if (n < 0x300)
				return "Atari tune: cut short";
			if (names[i].e[0] == 'D')
				lines = 156;
			mos.flags |= t == CMS ? STEREO : 0;
			for (n = 0x53; n >= 0 && M(0x206 + n) >= 0xB0 && M(0x25B + n) >= 0x40 && M(0x2B0 + n) >= 0x40 &&		// the last line in use
				(t != CMS || (M(0x306 + n) >= 0xB0 && M(0x35B + n) >= 0x40 && M(0x3B0 + n) >= 0x40)); n--) ;
			cmc_song(0, t, lines);
			for (pos = 0; pos < n && mu.songs < SONGS; pos++)
				if (M(0x206 + pos) == 0x8F || M(0x206 + pos) == 0xEF)
					cmc_song(pos + 1, t, lines);
			break;
		case DLT:
			if (mos.music != 0x2000 || n < 0x2C00)
				return "DLT: not such a file";
			for (pos = 0; pos < 128 && mu.songs < SONGS; pos++)
				if (!done[pos])
					dlt_song(pos);
			break;
		case MPT: case MD1: case MD2:
			if (names[i].e[2] == 'D')
				lines = 156;
			n = mpt_track(1) - mpt_track(0);
			if (x) {				// the tracker's own fault: all tracks as long as the first, the addresses as if without the FF FF at the others' ends
				pos = 3 * n + mpt_track(1) - mpt_first();
				if (pos == x)
					for (mos.bug = x, pos = 1; pos < 4; pos++)
						if ((pos == 3 ? mpt_first() : mpt_track(pos + 1)) < mpt_track(pos) || mpt_first() > last + 1)
							return "MPT: not such a file";
			}
			if (mpt_track(0) != mos.music + 0x1CA || n < 0 || n > 0x1FD)
				return "MPT: not such a file";
			for (pos = 0; pos < n >> 1 && mu.songs < SONGS; pos++)
				if (!done[pos])
					mos.pos[mu.songs] = pos, mpt_song(n >> 1, pos, lines);
			if (t != MPT) {			// without its samples it plays as a MPT, less their notes
				if (t == MD1 && (mos.smp = samples("D15")))
					mos.flags |= KHZ15;
				else
					mos.smp = samples("D8");
				if (mos.smp)
					mos.type = 'D';
				else
					mos.mod = MPT + 1;
			}
			break;
		case RMT:
			if (M(6) != 'R' || M(7) != 'M' || M(8) != 'T' || M(0xD) != 1 || (M(9) != '4' && M(9) != '8') || M(0xC) < 1 || M(0xC) > 4)
				return "RMT: not such a file";
			k = M(9) == '8' ? 3 : 2;
			mos.flags |= k == 3 ? STEREO : 0;
			pos = last + 1 - w(0x14);
			if (k == 3 && pos & 4 && M(2 + n) == 0xFE)		// (a last line cut behind its jump)
				pos += 4;
			if (pos < 0 || (pos >>= k) > 255)
				return "RMT: not such a file";
			for (n = pos, pos = 0; pos < n && mu.songs < SONGS; pos++)
				if (!done[pos])
					mos.pos[mu.songs] = pos, rmt_song(n, k, pos);
			lines = 312 / M(0xC);
			n = last + 1 - mos.music;
			for (pos = 0; pos < 39 && x > 4 && (mu.title[pos] = M(10 + n + pos)); pos++) ;	// its name, behind the module as a block of its own
			mu.title[pos] = 0;
			break;
		default:					// TMC, TM2
			if (M(0x25) < 1 || M(0x25) > 4 || (t == TM2 && n < 0x39E))
				return "TMC: not such a file";
			lines = 312 / M(0x25), x = t == TM2 ? 17 : 16;
			mos.flags |= t == TMC || M(0x1F) ? STEREO : 0;
			int line = t == TM2 ? 0x396 : 0x1B5;		// a line's last byte: how it goes on
			last = 0xFFFF;							// the first instrument (TMC), or what comes first of all (TM2): the song's end
			if (t == TMC) {
				for (n = 0; n < 64 && !M(0x66 + n); n++) ;
				last = n < 64 ? M(0x66 + n) << 8 | M(0x26 + n) : 0;
			} else
				for (n = 0; n < 0x180; n++) {
					pos = n < 0x80 ? M(0x86 + n) | M(0x306 + n) << 8 : M(0x86 + n) | M(0x186 + n) << 8;
					last = pos && pos < last ? pos : last;
				}
			last -= mos.music + (t == TM2 ? 0x380 : 0x1B0);
			if (last > 0x4000)
				return "TMC: not such a file";
			do									// (jumps and stops at its end start no song)
				last -= x;
			while (last >= 0 && (M(line + last) >= 0x80 || (t == TM2 && !M(line + last))));
			if (last < 0)
				return "TMC: no song in it";
			for (pos = -x; pos < last && mu.songs < SONGS; pos += x)
				if (pos < 0 || M(line + pos) >= 0x80 || (t == TM2 && !M(line + pos))) {
					if (t == TM2)
						tm2_song(pos + x, lines);
					else
						tmc_song(pos + x);
				}
			for (n = t == TM2 ? 0x27 : 6, pos = 0; pos < 30; pos++)		// 30 characters; the Polish letters' codes as the letters
				x = M(n + pos) & 127, mu.title[pos] = x > 0 && x < 27 ? x + 96 : x;
			for (; pos && mu.title[pos - 1] == ' '; pos--) ;
			mu.title[pos] = 0;
		}
	}
	if (!mu.songs)
		return "Atari tune: no song in it";
	n = t == TM2 ? 0x1400 : 0x1000;		// (below it is the player's: such a module goes up to there)
	mos.music = mos.music < n && t != FC ? n : mos.music, mos.every = lines;
	return 0;
}

// The start code, ASAP's converter's byte for byte: what a SAP file's INIT would do. In it these stand for
// the module's address, low and high; the player's, and + $100; the songs' positions'; the samples' page; their rate
enum { ML = 0xF0, MH, PL, PX, TAB, PG, HZ };
#define LDXY	0xA0, ML, 0xA2, MH					// LDY #<module, LDX #>module
static const uint8_t c_dlt[] = {0xA0, 0, 0x4C, PX}, c_dlt2[] = {0xAA, 0xBC, TAB, 0x4C, PX},
	c_mpt[] = {LDXY, 0xA9, 0, 0x20, PL}, c_mpt2[] = {0x48, LDXY, 0xA9, 0, 0x20, PL}, c_smp[] = {0xA0, 0xE0, 0xA2, PG, 0xA9, 3, 0x20, PL},
	c_pos[] = {0xA2, 0, 0xA9, 2}, c_pos2[] = {0x68, 0xA8, 0xBE, TAB, 0xA9, 2}, c_md1[] = {0x20, PL, 0xA2, HZ, 0xA9, 5}, c_md2[] = {0x20, PL, 0xA9, 6},
	c_rmt[] = {0xA9, 0, 0xA2, ML, 0xA0, MH, 0x4C, PL}, c_rmt2[] = {0xA8, 0xB9, TAB, 0xA2, ML, 0xA0, MH, 0x4C, PL},
	c_tmc[] = {LDXY, 0xA9, 0x70, 0x20, PL}, c_tmc2[] = {0x48, LDXY, 0xA9, 0x70, 0x20, PL}, c_one[] = {0xA9, 0x60}, c_many[] = {0x68, 0xAA, 0xA9, 0},
	c_tm2[] = {0xA9, 0, 0xAA, 0x4C, PL}, c_tm22[] = {0x68, 0xAA, 0xA9, 0, 0x4C, PL},
	c_two[] = {6, 0, 0x4C, PL, 0xA5, 0, 0xE6, 0, 0x4A, 0x90, 5, 0xB0, 6},		// TMC 2 to 4 times a picture: a new row's call, then the others'
	c_four[] = {0xA0, 1, 0x84, 0, 0xD0, 10, 0xC6, 0, 0xD0, 12, 0xA0, 0, 0x84, 0, 0xD0, 3};
#define PUT(c)	(at = put(at, c, sizeof c))
static uint16_t player, tab, page;		// what they stand for

static int put(int at, const uint8_t *c, int n)
{
	int p = player;
	for (; n--; c++)
		switch (*c) {
		case ML: M(at++) = mos.music; break;
		case MH: M(at++) = mos.music >> 8; break;
		case PX: p += 0x100;
			/* fall through */
		case PL: M(at++) = p, M(at++) = p >> 8; break;
		case TAB: M(at++) = tab, M(at++) = tab >> 8; break;
		case PG: M(at++) = page - 1; break;
		case HZ: M(at++) = mos.flags & KHZ15 ? 1 : 0; break;
		default: M(at++) = *c;
		}
	return at;
}
static void move(int lo, int hi, int n, int d)		// n addresses in the module, low and high bytes apart, by d
{
	for (lo += mos.music, hi += mos.music; n-- > 0; lo++, hi++) {
		int a = M(lo) | M(hi) << 8;
		if (a && a != 0xFFFF)
			a += d, M(lo) = a, M(hi) = a >> 8;
	}
}
static void words(int at, int end, int d)			// as move, the bytes side by side
{
	for (; at < end; at += 2)
		move(at, at + 1, 1, d);
}

void mod6_load(void)		// the player, the module at mos.music, the start code: into the 64K, cleared before; mos.init and mos.play
{
	static const uint8_t *const pl[] = {pl_cmc, pl_cm3, pl_cmr, pl_cms, pl_dlt, pl_mpt, pl_mpt, pl_mpt, pl_rmt4, pl_tmc, pl_tm2, pl_fc};
	int t = mos.mod - 1, many = mu.songs > 1, s = mu.songs, m = mos.music, at, i, n;
	int d = t == FC ? 0 : m - mos_w(2), len = t == FC ? (int)mu.size : mos_w(4) + 1 - mos_w(2);
	const uint8_t *p = t == RMT && mos.flags & STEREO ? pl_rmt8 : pl[t];
	player = p[0] | p[1] << 8;
	memcpy(mos.mem + player, p + 4, (p[2] | p[3] << 8) + 1 - player);
	mu_read(mos.mem + m, t == FC ? 0 : 6, len);
	player = t == RMT ? 0x600 : t == TM2 ? 0x800 : player, mos.play = player + 3;		// (those two's tables come first)
	switch (t) {
	case CMC: case CM3: case CMR: case CMS: move(0x14, 0x54, 64, d), mos.play = player + 6; break;
	case DLT:
		at = mos.init = player - (many ? 7 : 5), tab = at - s, mos.play = player + 0x103;
		many ? PUT(c_dlt2) : PUT(c_dlt);
		break;
	case MPT: case MD1: case MD2:
		words(0, 0xC0, d), move(0x1C0, 0x1C4, 4, d);
		if (mos.bug) {				// each track by itself, its end cut or made
			int a = m + 0x1CA, from = 0x1D0, k[5], end = m + len;
			for (i = 0; i < 4; i++)
				k[i] = M(m + 0x1C0 + i) | M(m + 0x1C4 + i) << 8;
			for (k[4] = i = 0; i < 0xC0 && !k[4]; i += 2)
				k[4] = w(m + i);
			k[4] = k[4] ? k[4] : end, n = k[1] - k[0];
			for (i = 0; i < 4; i++, from += n) {
				int l = k[i + 1] - k[i], c = l < n ? l : n;
				mu_read(mos.mem + a, from, c), memset(mos.mem + a + c, 0xFF, l - c), a += l;
			}
			mu_read(mos.mem + a, from, end - a);
		}
		at = mos.init = player - (t == MPT ? 13 : t == MD1 ? 29 : 27) - many * 4, tab = at - s;
		many ? PUT(c_mpt2) : PUT(c_mpt);
		if (t != MPT) {				// the samples: where they say, or, if the module is there or the player, elsewhere
			uint8_t h[32];
			int pos = (mu.size + 511) & ~511;
			mu_read(h, pos, 32);
			page = h[0], n = page * 256 - 32;
			if (n < 0xF00 || (m + (int)mu.size - 5 >= n && m < n + mos.smp))
				page = 0xFE0 + mos.smp <= m ? 0x10 : (0xD020 - mos.smp) >> 8;
			for (i = 0, n = page - h[0]; i < 32; i++)
				h[i] += h[i] ? n : 0;
			mu_read(mos.mem + page * 256 - 32, pos, mos.smp), memcpy(mos.mem + page * 256 - 32, h, 32);
			PUT(c_smp);
		}
		many ? PUT(c_pos2) : PUT(c_pos);
		if (t != MPT)
			t == MD1 ? PUT(c_md1) : PUT(c_md2);
		break;
	case RMT: {
		int lo = w(m + 0xA) - mos_w(2), hi = w(m + 0xC) - mos_w(2), k = mos.flags & STEREO ? 8 : 4;
		i = w(m + 0xE) - mos_w(2);
		words(8, lo, d), move(lo, hi, hi - lo, d);
		for (; i >= 0 && i + 4 <= len; i += k)		// the song's jumps
			if (M(m + i) == 0xFE)
				words(i + 2, i + 4, d);
		at = mos.init = 0xC80, tab = 0xC8B;
		many ? PUT(c_rmt2) : PUT(c_rmt);
		break;
	}
	case TMC:
		move(0x20, 0x60, 64, d), move(0xA0, 0x120, 128, d);
		i = M(m + 0x1F);
		mos.play = player + (i == 1 ? 3 : i == 2 ? -9 : -10), at = mos.init = mos.play - (i == 1 ? 14 : i == 2 ? 16 : 17) - many * 3;
		many ? (PUT(c_tmc2), PUT(c_many)) : (PUT(c_tmc), PUT(c_one));
		if (i == 2)
			PUT(c_two);
		else if (i > 2)
			PUT(c_four), M(player - 5) = i;
		break;
	case TM2:
		move(0x80, 0x300, 128, d), move(0x100, 0x200, 256, d);
		at = mos.init = 0x1380;
		many ? (PUT(c_tmc2), PUT(c_tm22)) : (PUT(c_tmc), PUT(c_tm2));
		break;
	case FC: mos.init = player;
	}
	if (many && (t == DLT || t == RMT || (t >= MPT && t <= MD2)))
		memcpy(mos.mem + tab, mos.pos, s);
}
