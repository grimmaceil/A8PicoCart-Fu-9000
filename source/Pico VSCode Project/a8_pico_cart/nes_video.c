/**
 * The NES cartridge's pure C side, no SDK: see nes_video.h.
 */
#include <stdio.h>
#include <string.h>
#include "nes_video.h"

/*
 The program ROM is read in place from the cart's flash file system, 512
 bytes at a time, the way the cartridge engine reads a cartridge (bigcart.h,
 "the engine": a word a 512-byte piece, the piece's address less its offset).
 A read is one table load and one add, as the upstream bank lookup it
 replaces. File sector k holds the file's bytes 512k on; the program starts
 16 bytes in (the iNES header), so CPU address a is file byte a - $8000 + 16,
 in sector (a - $7FF0) >> 9, and entry k = sec[k] - 512k + 16 - $8000. A 32K
 program: entries 0-64 (64: $FFF0-$FFFF, the vectors, the last 16 bytes; the
 graphics follow them in that sector). A 16K program is at $8000 and again at
 $C000: entries 33-64 read sectors 1-32 again, $4000 higher, and entry 32
 ($BFF0-$C1EF) is where the two copies meet, the program's last 16 bytes
 (sector 32's first) then its first 496 (sector 0's from byte 16): a piece
 put together in RAM.
*/
uintptr_t nes_prg[65];

void nes_map(const uintptr_t *sec, unsigned prg16k, uint8_t *piece)
{
	unsigned m = prg16k == 1 ? 33 : 65;	// the first entry of the $C000 copy
	for (unsigned k = 0; k < 65; k++) {
		unsigned s = k < m ? k : k - 32;	// the file sector
		nes_prg[k] = sec[s] - 512 * s + 16 - (k < m ? 0x8000 : 0xC000);
	}
	if (m == 33) {
		memcpy(piece, (const uint8_t *)sec[32], 16);
		memcpy(piece + 16, (const uint8_t *)sec[0] + 16, 496);
		nes_prg[32] = (uintptr_t)piece - 0xBFF0;
	}
}

/*
 The NES colours as GTIA 9's 16 luminances (nes_start copies them into the
 emulator's NesPalette, so its line buffer is grey already). Each colour's
 luma 0.299 R + 0.587 G + 0.114 B, scaled so white ($20, $30) is 15 and black
 ($xE, $xF, $0D, $1D) 0, rounded, from FCEUX's default palette (its
 src/palettes/palettes.h, "Default palette": 6-bit levels x, 8-bit x << 2 |
 x >> 4). $00 is a grey, not 0: InfoNES_RefreshPalTable takes a 0 for an
 entry the game has not written. The 800's screen may move them.
*/
const uint8_t nes_grey[64] = {
	 7,  2,  1,  2,  3,  3,  3,  2,  3,  2,  3,  2,  3,  0,  0,  0,
	11,  6,  4,  4,  5,  5,  5,  6,  6,  5,  6,  5,  5,  0,  0,  0,
	15,  9,  9, 10, 10, 10,  9, 10, 11, 10, 10, 11, 10,  7,  0,  0,
	15, 13, 13, 13, 13, 13, 12, 13, 14, 14, 13, 13, 13, 12,  0,  0,
};

// NES lines 5-234 (230 of the 240) to the 192 rows in groups of six lines, five rows: a group's fifth and sixth
// lines share its fifth row, blended (nes_blend; the user, 2026-12-21: a dropped sixth line took a row of pixels
// out of small text). 38 groups and 2 lines over (233, 234: rows 190, 191). A line before 5 wraps d to a large
// unsigned: not shown either. g = d / 6 with no divide call (the M0+ has no divide instruction, and GCC calls the
// SDK's divider twice, for d / 6 and d % 6): d * 171 >> 10 is d / 6 + d / 3072, short of the next whole number
// while d < 512
int nes_row(int y)
{
	unsigned d = y - NES_Y0, g = d * 171 >> 10;
	if (d >= 230)
		return -1;
	return d - g - (d - 6 * g == 5);
}

// a shared row's two lines, a pixel's luminance (a + b + 1) >> 1 (GTIA 9 has 16 levels: the mean is a level too),
// into keep. A pixel is a level 0-15 and bit 15, InfoNES's backdrop mark (PalTable's slots 0, 4, ... 28: set by
// InfoNES.cpp's InfoNES_RefreshPalTable and K6502_rw.h's $3F00 write): the mark in one or both adds $4000 or $8000
// after the shift, the one & 15 drops it
void nes_mix(uint16_t keep[256], const uint16_t px[256])
{
	for (int i = 0; i < 256; i++)
		keep[i] = (keep[i] + px[i] + 1) >> 1 & 15;
}

// nes_line's step, the one copy (nes_session.h, the host's tests): a line whose row the next line shares waits in
// keep (InfoNES draws every line into one buffer), the next is mixed into it and the row packed from keep
int nes_blend(int y, const uint16_t **px, uint16_t keep[256])
{
	int r = nes_row(y);
	if (r < 0)
		return -1;
	if (r == nes_row(y + 1)) {
		memcpy(keep, *px, 512);
		return -1;
	}
	if (r == nes_row(y - 1)) {
		nes_mix(keep, *px);
		*px = keep;
	}
	return r;
}

/*
 HIP: GTIA 9 (16 luminances) one field, GTIA 10 the next, the eye mixes
 them. Across, NES columns 8-247 (240) are the line's 160 colour clocks, 3
 NES pixels to 2 clocks; a GTIA 9 or 10 pixel is 2 clocks, 80 a line, two a
 byte, high nibble left. Field A (GTIA 9) pixel i covers clocks 2i and 2i+1:
 the rounded mean of px[8+3i .. 8+3i+2]. Field B (GTIA 10, which shows its
 pixels a clock to the right by itself) covers clocks 2i+1 and 2i+2: px[9+3i]
 and px[12+3i] half, px[10+3i] and px[11+3i] whole, weights 1,2,2,1, lum =
 (sum + 3) / 6 rounded; its code c picks COLPM0-3/COLPF0-3, which the player
 sets to $00, $02 .. $0E: luminance 2c, c = (lum + 1) >> 1, at most 7 (code 8
 would be COLBK). The divide by 6 and (lum + 1) >> 1 in one: c = (sum + 9) /
 12. No divide: x * 171 >> 9 is x / 3 and x * 171 >> 11 is x / 12 while x <
 512 (x / 3 + x / 1536 and x / 12 + x / 6144: short of the next whole number;
 x is at most 46 and 99 here). Bit 15 (InfoNES's backdrop mark) is not looked
 at. A byte a step: six NES columns, B reads two more (the last byte px[249]),
 which are the next byte's first two.
 Two pixels a 32-bit word, a pass a field (Task B3, the cycle notes' option
 5): px is 4-aligned (InfoNES's line buffer, nes_port.cpp; ns_keep), column
 8 starts a word and a step is three words. A word & 0x000F000F is two levels,
 the left one low (little-endian); a sum of halves keeps each in its half (at
 most 45), (uint16_t) takes the low one. One field's few live values a pass
 fit the M0+'s eight low registers (one loop for both spilled): 98 cycles a
 byte pair to about 91 (the survey: -108 us a frame on Pac-Man's start). The
 same bytes as the one-loop packer on 200,000 random lines (tests/test_nes.c).
*/
void nes_pack(const uint16_t px[256], uint8_t a[40], uint8_t b[40])
{
	const uint32_t __attribute__((may_alias)) *p = (const uint32_t *)(px + NES_X0), *q = p;	// (words over uint16_t)
	const uint32_t M = 0x000F000F;
	for (int j = 0; j < 40; j++, p += 3) {
		uint32_t w0 = p[0] & M, w1 = p[1] & M, w2 = p[2] & M;	// p0 | p1 << 16, p2 | p3 << 16, p4 | p5 << 16
		a[j] = ((uint16_t)(w0 + (w0 >> 16) + w1) + 1) * 171 >> 9 << 4 | ((w1 >> 16) + (uint16_t)(w2 + (w2 >> 16)) + 1) * 171 >> 9;
	}
	uint32_t w0 = q[0] & M;									// p0 | p1 << 16: the step before's p6 | p7 << 16
	for (int j = 0; j < 40; j++, q += 3) {
		uint32_t w1 = q[1] & M, w2 = q[2] & M, w3 = q[3] & M;	// p2 | p3 << 16, p4 | p5 << 16, p6 | p7 << 16
		unsigned p4 = (uint16_t)w2;
		unsigned h = ((w0 >> 16) + 2 * (uint16_t)(w1 + (w1 >> 16)) + p4 + 9) * 171 >> 11;
		unsigned l = (p4 + 2 * ((w2 >> 16) + (uint16_t)w3) + (w3 >> 16) + 9) * 171 >> 11;
		b[j] = (h - (h >> 3)) << 4 | (l - (l >> 3));		// 8 (a white run) -> 7
		w0 = w3;
	}
}

/*
 The pads (bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right)
 from the Atari's inputs, every one 0 = down (HRM: PORTA, TRIG, CONSOL,
 SKSTAT). Sticks: PORTA's low nibble player 1's up, down, left, right, its
 high nibble player 2's. A: the triggers (bit 0; the rest of TRIG not looked
 at). B: SHIFT (SKSTAT bit 3) for player 1, START (CONSOL bit 0) for player
 2. NES Select and Start: SELECT and OPTION (CONSOL bits 1, 2), both
 players'. None is an ordinary key (KBCODE holds one key at a time; SHIFT, in
 SKSTAT, and the console keys, in GTIA's CONSOL, read beside it), so every
 button holds with every other.
*/
void nes_pads(const uint8_t in[6], uint8_t pad[2])
{
	unsigned c = ~in[3] & 7, s = (c & 6) << 1;	// the console keys down; SELECT, OPTION -> bits 2, 3
	pad[0] = (~in[0] & 0x0F) << 4 | s | (~in[4] & 8) >> 2 | (~in[1] & 1);
	pad[1] = (~in[0] & 0xF0) | s | (c & 1) << 1 | (~in[2] & 1);
}

// a key down (SKSTAT bit 2 low) and its code (KBCODE, bits 6-7 SHIFT and CONTROL not looked at): ESC $1C, P $0A
int nes_quit_key(const uint8_t in[6]) { return !(in[4] & 4) && (in[5] & 0x3F) == 0x1C; }
int nes_pause_key(const uint8_t in[6]) { return !(in[4] & 4) && (in[5] & 0x3F) == 0x0A; }

// nes_sound's value to the player's level 0-60 (NES_RAW_FULL: nes_video.h), louder capped
uint8_t nes_level(int raw)
{
	unsigned v = (unsigned)raw * 60 / NES_RAW_FULL;
	return v > 60 ? 60 : v;
}

// the iNES file the cart plays: "NES\x1A", mapper 0 (flags 6 and 7 high nibbles), no trainer, 8K of graphics
// ROM, 16K or 32K of program, nothing before or after them
const char *nes_check(const uint8_t hdr[16], unsigned len)
{
	if (len < 16)
		return "NES file too short";
	if (memcmp(hdr, "NES\x1A", 4))
		return "Not an iNES file";
	if ((hdr[6] | hdr[7]) & 0xF0)
		return "NES: mapper 0 (NROM) only";
	if (hdr[6] & 4)
		return "NES file has a trainer";
	if (hdr[5] != 1)
		return "NES: needs 8K CHR ROM";
	if (hdr[4] - 1u > 1)
		return "NES: needs 16K or 32K PRG ROM";
	if (len != 16 + hdr[4] * 16384u + 8192)
		return "NES file is wrong size";
	return NULL;
}

// a NES frame's busy time. 32 bits each: n and a bucket fill in 2 years at 60 frames a second; sum, the busy
// microseconds, in 71 minutes of busy time (85 of a session at 14 ms a frame), longer than a measurement runs
void nes_time_add(nes_time_t *t, uint32_t us)
{
	if (!t->n || us < t->min)
		t->min = us;
	if (us > t->max)
		t->max = us;
	t->n++;
	t->sum += us;
	t->hist[us < 32000 ? us / 1000 : 32]++;
}

// the summary /NESTIME.TXT holds: at most 913 characters (every number 10 digits), so n NES_TIME_TEXT always fits and
// no snprintf below reaches its cap (k stays below n). The split's five lines (nes_video.h): a frame's means, drawn / not
int nes_time_text(const nes_time_t *t, uint32_t fields, uint32_t underruns, char *buf, int n)
{
	unsigned long m[2][NES_SUMS];
	for (int d = 0; d < 2; d++)
		for (int i = 0; i < NES_SUMS; i++)
			m[d][i] = t->s[d].n ? t->s[d].sum[i] / t->s[d].n : 0;
	int k = snprintf(buf, n, "NES frames %lu, busy us: mean %lu min %lu max %lu\r\nfields %lu underruns %lu\r\n"
		"frames drawn %lu / not %lu, a frame: flash cache misses %lu / %lu\r\ncpu and the rest us %lu / %lu\r\nsound us %lu / %lu\r\n"
		"picture us %lu / %lu, blend and pack us %lu / %lu\r\nwaits us %lu / %lu\r\nms frames\r\n",
		(unsigned long)t->n, (unsigned long)(t->n ? t->sum / t->n : 0), (unsigned long)t->min, (unsigned long)t->max,
		(unsigned long)fields, (unsigned long)underruns, (unsigned long)t->s[1].n, (unsigned long)t->s[0].n,
		m[1][NES_MISS], m[0][NES_MISS], m[1][NES_CPU], m[0][NES_CPU], m[1][NES_SOUND], m[0][NES_SOUND],
		m[1][NES_PIC], m[0][NES_PIC], m[1][NES_PACK], m[0][NES_PACK], m[1][NES_WAIT], m[0][NES_WAIT]);
	for (int i = 0; i < 33; i++)
		if (t->hist[i])
			k += snprintf(buf + k, n - k, i < 32 ? "%2d %lu\r\n" : "%d+ %lu\r\n", i, (unsigned long)t->hist[i]);
	return k;
}
