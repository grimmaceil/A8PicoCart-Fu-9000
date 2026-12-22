/**
 * The NES cartridge's pure C side, no SDK: see nes_video.h.
 */
#include <stdio.h>
#include <string.h>
#include "nes_video.h"

/*
 The program ROM is read in place from the cart's flash file system, 512
 bytes at a time, the way the cartridge engine reads a cartridge (bigcart.h's
 row, "the engine": 17 words an 8K bank, word i the address of the 512 bytes
 holding the bank's offsets 512i - 16 on, less that offset). The flat view
 (Task D1): the CPU's four 8K slots ($8000, $A000, $C000, $E000) of 17 words
 each in one array from word 4 (0-3 never read). CPU address a, slot s =
 (a >> 13) - 4, o = a & $1FFF, is word ((a - $7FF0) >> 9) + (a >> 13) =
 4 + 17s + i, i = (o + 16) >> 9 (0-16: the iNES header's 16 bytes put every
 bank 16 bytes into a file sector, so an 8K bank lies in 17). Slot s showing
 8K bank b: its byte o is file byte 16 + 8192b + o, in file sector 16b + i at
 16 + o - 512i, so word 4 + 17s + i = base + list[16b + i] * 512 + 16 - 512i
 - ($8000 + $2000s), and a read is one index, one load and one add (13 cycles
 compiled alone against the 65-word table's 11: Task D1's report counts it in
 step()). No piece in RAM: where two banks meet inside a sector each slot's
 word points at its own. Mapper 0: 32K, slots 0-3 banks 0-3; 16K, banks 0, 1,
 0, 1 (at $8000 and again at $C000). In uintptr_t from base on, left to right:
 the host's words are 64 bits.
 The graphics the same way (Task D2): the PPU's eight 1K slots, 0-3 pattern
 table 0 ($0000) and 4-7 table 1 ($1000), of three words each: a 1K bank's
 byte o is file byte 16 + 16384p + 1024b + o (p the program's 16K banks), so
 its 64 tiles lie in three sectors, tiles 0-30, 31-62 and 63 (run r =
 (o + 16) >> 9 = (c + 1) >> 5 for tile c, rows < 16). Tile ch (0-255) of
 table t is word ((ch + 1) >> 5) + (ch >> 6) + 12t = 3 x slot + r, slot 4t +
 (ch >> 6), and each word is the run's sector address less the tile's offset
 in its 4K table (16ch, 1024 x (slot & 3) + 16c), so a tile's 16 bytes are
 word + (ch << 4) on and PPU address a's byte word + (a & $FFF), the index
 from a >> 4 alone (9 bits: 12t folds in). Slot n showing 1K bank b, run r:
 base + list[32p + 2b + r] * 512 + 16 - 512r - 1024 x (n & 3). No tile
 straddles a sector (16-byte tiles from 16 + a multiple of 512), so a tile
 is one fetch and a row two bytes 8 apart; an 8x16 sprite's second tile is a
 fetch of its own (tiles 30/31 and 62/63 lie in two sectors). A cartridge
 with graphics RAM: the words point into it (PPURAM's first 8K, which
 $2007 writes), word = vram + 4096t for all three runs: one view, the
 picture code never asks which. Mapper 0: slot n bank n
*/
uintptr_t nes_prg[72], nes_chr[24];

void nes_map(const uint16_t *list, uintptr_t base, unsigned prg16k, uintptr_t vram)
{
	for (unsigned s = 0; s < 4; s++)
		for (unsigned i = 0, b = prg16k == 1 ? s & 1 : s; i < 17; i++)
			nes_prg[4 + 17 * s + i] = base + list[16 * b + i] * 512 + 16 - 512 * i - 0x8000 - 0x2000 * s;
	for (unsigned n = 0; n < 8; n++)
		for (unsigned r = 0; r < 3; r++)
			nes_chr[3 * n + r] = vram ? vram + 4096 * (n >> 2) : base + list[32 * prg16k + 2 * n + r] * 512 + 16 - 512 * r - 1024 * (n & 3);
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

/*
 The display list (nes_video.h's lines), ANTIC mode F (GTIA 9 or 10 by PRIOR), 40 bytes a line: NTSC one
 instruction of 8 blank lines (scan lines 8-15), then NES 8-231 on scan lines 16-239; PAL NES 0-238 on 8-246;
 an LMS at the first line, at NES 102 ($B000: a 4K run can't cross it) and at NES 192 (scan line 200: the bottom
 view's $B6B8); the JVB back to $BE10 on scan line 240 (NTSC) or 247 (PAL: not a mode F line). NTSC 234 bytes
 ($BE10-$BEF9), PAL 248 ($BE10-$BF07): one 1K block (ANTIC's list counter wraps in 1K: HRM 4.6). Made once a
 session (ns_frame's first field, when the 6502 has said the machine), with InfoNES's lines to match (frame 0 is
 drawn before: NTSC's 8, 224)
*/
uint8_t nes_y0 = 8, nes_ny = 224;

int nes_dlist(uint8_t d[NES_DL_MAX], int pal)
{
	uint8_t *p = d;
	nes_y0 = pal ? 0 : 8, nes_ny = pal ? 239 : 224;
	if (!pal)
		*p++ = 0x70;
	for (int y = nes_y0; y < nes_y0 + nes_ny; y++)
		if (y == nes_y0 || y == 102 || y == 192) {
			unsigned a = 0xA000 + NES_AT(y);
			*p++ = 0x4F, *p++ = a, *p++ = a >> 8;
		} else
			*p++ = 0x0F;
	*p++ = 0x41, *p++ = 0x10, *p++ = 0xBE;
	return p - d;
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
 5): px is 4-aligned (InfoNES's line buffer, nes_port.cpp), column
 8 starts a word and a step is three words. A word & 0x000F000F is two levels,
 the left one low (little-endian); a sum of halves keeps each in its half (at
 most 45), (uint16_t) takes the low one. One field's few live values a pass
 fit the M0+'s eight low registers (one loop for both spilled): 98 cycles a
 byte pair to about 91 (the survey: -108 us a frame on Pac-Man's start). The
 same bytes as the one-loop packer on 200,000 random lines (tests/test_nes.c).
*/
void NES_RAM(nes_pack)(const uint16_t px[256], uint8_t a[40], uint8_t b[40])	// (in RAM for a session: nes_video.h)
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

// nes_sound's value to the player's level 0-60 (NES_RAW_FULL: nes_video.h), louder capped; a line's, so in RAM for a
// session (the divide is the SDK's, in flash: a veneer)
uint8_t NES_RAM(nes_level)(int raw)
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

// the summary /NESTIME.TXT holds: at most 903 characters (every number 10 digits), so n NES_TIME_TEXT always fits and
// no snprintf below reaches its cap (k stays below n). The split's five lines (nes_video.h): a frame's means, drawn / not
int nes_time_text(const nes_time_t *t, uint32_t fields, uint32_t underruns, char *buf, int n)
{
	unsigned long m[2][NES_SUMS];
	for (int d = 0; d < 2; d++)
		for (int i = 0; i < NES_SUMS; i++)
			m[d][i] = t->s[d].n ? t->s[d].sum[i] / t->s[d].n : 0;
	int k = snprintf(buf, n, "NES frames %lu, busy us: mean %lu min %lu max %lu\r\nfields %lu underruns %lu\r\n"
		"frames drawn %lu / not %lu, a frame: flash cache misses %lu / %lu\r\ncpu and the rest us %lu / %lu\r\nsound us %lu / %lu\r\n"
		"picture us %lu / %lu, pack us %lu / %lu\r\nwaits us %lu / %lu\r\nms frames\r\n",
		(unsigned long)t->n, (unsigned long)(t->n ? t->sum / t->n : 0), (unsigned long)t->min, (unsigned long)t->max,
		(unsigned long)fields, (unsigned long)underruns, (unsigned long)t->s[1].n, (unsigned long)t->s[0].n,
		m[1][NES_MISS], m[0][NES_MISS], m[1][NES_CPU], m[0][NES_CPU], m[1][NES_SOUND], m[0][NES_SOUND],
		m[1][NES_PIC], m[0][NES_PIC], m[1][NES_PACK], m[0][NES_PACK], m[1][NES_WAIT], m[0][NES_WAIT]);
	for (int i = 0; i < 33; i++)
		if (t->hist[i])
			k += snprintf(buf + k, n - k, i < 32 ? "%2d %lu\r\n" : "%d+ %lu\r\n", i, (unsigned long)t->hist[i]);
	return k;
}
