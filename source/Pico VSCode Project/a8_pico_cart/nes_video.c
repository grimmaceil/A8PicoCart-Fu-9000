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
 word points at its own; a bank switch refills a slot's 17 words (nes_write,
 below). In uintptr_t from base on, left to right: the host's words are 64
 bits.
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
 picture code never asks which, and never switched
*/
uintptr_t nes_prg[72], nes_chr[24];

/*
 The boards (Task D3), from the NESdev wiki's pages (UxROM, CNROM, AxROM,
 GxROM, INES, Mirroring; not upstream's mapper files): each one latch, written
 at any address of $8000-$FFFF, its bits the banks. A row a type, in flash:
 ps, pm the program select's shift and mask (the latch's bits for it), NES_P16
 a 16K bank at $8000 with the last 16K fixed at $C000, else a 32K bank; cs, cm
 the graphics select's, an 8K bank, on a board with graphics ROM (NES_CHR;
 else 8K of graphics RAM, never switched); NES_ONE: bit 4 picks the one
 screen (CIRAM A10: InfoNES's 3, page $2000, for 0; 2, $2400, for 1), the
 others' name tables the header's (solder pads: InfoNES_SetupPPU's). A bank is
 the select masked by the file's count of such banks less 1, a power of two
 (nes_check): a board wires only the bits its size needs. Power-on: no page
 gives the latch's (a 74161 with /Clear tied high); 0, as emulators, is
 Map0_Init's write. Bus conflicts (the boards of 2, 3, 66, and 7's AMROM and
 AOROM) not modelled: the licensed games are written round them.
   0 NROM   no latch: 16K (twice) or 32K, 8K of graphics ROM (mapper 0 is the
            same path with no bits)
   2 UxROM  xxxx pPPP (UNROM 2-0, UOROM 3-0; emulators: all 8 bits)
   3 CNROM  ..DC ..BA: BA the 8K graphics bank, DC security diodes, not
            emulated (oversize: DCBA, 128K); its program 16K or 32K, unbanked
   7 AxROM  xxxM xPPP: a 32K bank (bit 3 the oversize boards', 512K), M the screen
  66 GxROM  xxPP xxCC: a 32K bank, an 8K graphics bank (MHROM: 64K, bit 5 unused)
 A switch refills only the slots whose bank changed: a program slot's 17
 words, a 1K graphics slot's 3, each in a plain loop (Task D3's report counts
 them); a write of the bank already shown costs its compares
*/
enum { NES_P16 = 1, NES_CHR = 2, NES_ONE = 4 };
typedef struct { uint8_t no, ps, pm, cs, cm, f; } nes_type_t;
static const nes_type_t nes_types[] = {
	{0, 0, 0, 0, 0, NES_CHR}, {2, 0, 0xFF, 0, 0, NES_P16}, {3, 0, 0, 0, 0x0F, NES_CHR}, {7, 0, 0x0F, 0, 0, NES_ONE},
	{66, 4, 3, 0, 3, NES_CHR}};
static const nes_type_t *nes_t;		// the cartridge's row (nes_map)
static const uint16_t *nes_list;	// its sector list, the slots' base: nes_start's
static uintptr_t nes_base;
static uint8_t nes_pm, nes_cm;		// its 8K program banks less 1, its 1K graphics banks less 1 (each a power of two)
static uint8_t nes_pb[4], nes_cb;	// the 8K bank each program slot shows, the 1K bank graphics slot 0 shows (0xFF: none)

// the row of the header's mapper, InfoNES_Reset's number (flags 6 and 7's high nibbles; NES 2.0's byte 8 above
// them, which InfoNES would drop for a lower number it has); NULL: none
static const nes_type_t *nes_type(const uint8_t hdr[16])
{
	unsigned m = hdr[6] >> 4 | (hdr[7] & 0xF0) | ((hdr[7] & 0x0C) == 8 ? (hdr[8] & 0x0F) << 8 : 0);
	for (const nes_type_t *t = nes_types; t < nes_types + sizeof nes_types / sizeof *nes_types; t++)
		if (t->no == m)
			return t;
	return NULL;
}

void nes_map(const uint8_t hdr[16], const uint16_t *list, uintptr_t base, uintptr_t vram)
{
	nes_t = nes_type(hdr), nes_list = list, nes_base = base;
	nes_pm = 2 * hdr[4] - 1, nes_cm = 8 * hdr[5] - 1;
	memset(nes_pb, 0xFF, 4), nes_cb = 0xFF;		// (no bank shown: the first write fills every slot)
	for (unsigned w = 0; w < 24 && !(nes_t->f & NES_CHR); w++)
		nes_chr[w] = vram + 4096 * (w >= 12);	// (slots 4-7, words 12-23: pattern table 1)
}

void nes_write(uint16_t a, uint8_t v)
{
	(void)a;		// (each latch decodes all of $8000-$FFFF)
	const nes_type_t *t = nes_t;
	unsigned k = t->f & NES_P16 ? 1 : 2, p = (v >> t->ps & t->pm) << k;	// the select's first 8K bank (16K x 2, 32K x 4)
	for (unsigned s = 0; s < 4; s++) {
		unsigned b = ((s >> k ? 0xFFu << k : p) | (s & ((1 << k) - 1))) & nes_pm;	// (UxROM's $C000, s >> 1: the last 16K)
		if (b != nes_pb[s]) {		// slot s's 17 words: file sector 16b + i, at base + list * 512 + 16 - 512i - the CPU address
			nes_pb[s] = b;			// ((list - i) * 512: a load, a subtract, a shift, an add, a store a word, no constant)
			const uint16_t *l = nes_list + 16 * b;
			uintptr_t *w = nes_prg + 4 + 17 * s, o = nes_base + 16 - 0x8000 - 0x2000 * s;
			for (int i = 0; i < 17; i++)
				w[i] = o + (uintptr_t)(l[i] - i) * 512;		// ((uintptr_t) of an int: the host's 64 bits too)
		}
	}
	if (t->f & NES_CHR) {
		unsigned c = (v >> t->cs & t->cm) << 3 & nes_cm;	// slot 0's 1K bank: the 8K bank's first
		if (c != nes_cb) {		// slot n's 3 words: 1K bank c + n, the graphics' sectors 2(c + n) + r (after the program's, 32 a 16K)
			nes_cb = c;
			const uint16_t *l = nes_list + 16 * (nes_pm + 1) + 2 * c;
			for (int n = 0; n < 8; n++, l += 2)
				for (int r = 0; r < 3; r++)
					nes_chr[3 * n + r] = nes_base + 16 - 1024 * (n & 3) + (uintptr_t)(l[r] - r) * 512;
		}
	}
	if (t->f & NES_ONE)
		InfoNES_Mirroring(v & 0x10 ? 2 : 3);	// M: CIRAM A10 in all four name tables, page $2400 or $2000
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

// the iNES file the cart plays: "NES\x1A", a board of nes_types (the header's mapper), no trainer, its program's 16K
// banks and its graphics ROM's 8K banks each a power of two its latch reaches (graphics ROM on a board with it, none
// on one with RAM), nothing before or after them
const char *nes_check(const uint8_t hdr[16], unsigned len)
{
	const nes_type_t *t;
	if (len < 16)
		return "NES file too short";
	if (memcmp(hdr, "NES\x1A", 4))
		return "Not an iNES file";
	if (!(t = nes_type(hdr)))
		return "NES: mapper 0 2 3 7 66 only";
	if (hdr[6] & 4)
		return "NES file has a trainer";
	unsigned p = hdr[4], c = hdr[5];
	if (!p || p & (p - 1) || p > (t->pm + 1u) << !(t->f & NES_P16) || !c != !(t->f & NES_CHR) || c & (c - 1) || c > t->cm + 1u)
		return "NES: ROM sizes wrong for mapper";
	if (len != 16 + p * 16384 + c * 8192)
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
