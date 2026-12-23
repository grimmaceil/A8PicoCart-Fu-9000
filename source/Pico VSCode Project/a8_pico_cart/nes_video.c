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
 word points at its own; a bank switch refills a slot's 17 words (nes_show,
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
 $2007 writes), word = vram + 4096 x (the table's 4K bank) for all three
 runs: one view, the picture code never asks which (MMC1 switches it,
 4K banks 0 and 1; and MMC3, 1K banks 0-7, a slot's three words vram + 1024
 x (its bank - (n & 3)))
*/
uintptr_t nes_prg[72], nes_chr[24];

/*
 The boards (Tasks D3-D5), from the NESdev wiki's pages (UxROM, CNROM, AxROM, GxROM, MMC1, MMC3, INES, Mirroring; not
 upstream's mapper files). A row a type, in flash: no the mapper; ps, pm a latch's program select's shift and mask (the
 latch's bits for it; MMC1: its PRG register's 4 bits), NES_P16 if it counts 16K banks (UxROM: the select's 16K at $8000,
 the last 16K fixed at $C000), else 32K; cm the graphics select's mask, an 8K bank (MMC1: 16 of 8K, the most its
 registers reach); NES_CROM, NES_CRAM the graphics the board may have (8K of RAM: iNES's 0); NES_ONE: bit 4 picks the
 one screen; NES_MMC1 (nes_video.h): its own write, nes_mmc1, and the 6502's read-modify-write rule (K6502_rw.h);
 NES_MMC3: its own write, nes_mmc3, and its scan line counter, nes_hsync (pm its 512K, cm its 256K). A
 bank is the select masked by the file's count of such banks less 1, a power of two (nes_check): a board wires only the
 bits its size needs. Bus conflicts (the boards of 2, 3, 66, and 7's AMROM and AOROM) not modelled: the licensed games
 are written round them.
   0 NROM   no latch: 16K (twice) or 32K, 8K of graphics ROM (mapper 0 is the latch path with no bits)
   1 MMC1   a serial port: nes_mmc1 below
   2 UxROM  xxxx pPPP (UNROM 2-0, UOROM 3-0; emulators all 8 bits, 6 the cart's 1 MB)
   3 CNROM  ..DC ..BA: BA the 8K graphics bank, DC security diodes, not emulated (oversize: DCBA, 128K); its program
            16K or 32K, unbanked
   4 MMC3   eight registers, a scan line counter: nes_mmc3 below
   7 AxROM  xxxM xPPP: a 32K bank (bit 3 the oversize boards', 512K), M the one screen (CIRAM A10: InfoNES's 3, page
            $2000, for 0; 2, $2400, for 1); the others' name tables the header's (solder pads: InfoNES_SetupPPU's)
  66 GxROM  xxPP xxCC: a 32K bank, an 8K graphics bank (MHROM: 64K, bit 5 unused)
*/
typedef struct { uint8_t no, ps, pm, cm, f; } nes_type_t;
static const nes_type_t nes_types[] = {
	{0, 0, 0, 0, NES_CROM}, {1, 0, 0x0F, 0x0F, NES_MMC1 | NES_P16 | NES_CROM | NES_CRAM}, {2, 0, 0x3F, 0, NES_P16 | NES_CRAM},
	{3, 0, 0, 0x0F, NES_CROM}, {4, 0, 0x1F, 0x1F, NES_MMC3 | NES_P16 | NES_CROM | NES_CRAM}, {7, 0, 0x0F, 0, NES_ONE | NES_CRAM}, {66, 4, 3, 3, NES_CROM}};
static const nes_type_t *nes_t;		// the cartridge's row (nes_map)
uint8_t nes_f;						// its flags, for the 6502 (nes_video.h)
static const uint16_t *nes_list;	// its sector list, the slots' base: nes_start's
static uintptr_t nes_base, nes_vram;	// nes_vram: its graphics RAM (PPURAM), 0 for graphics ROM
static uint8_t nes_pm, nes_cm;		// its 8K program banks less 1, its 4K graphics banks less 1 (each a power of two; RAM: 1)
static uint8_t nes_pb[4], nes_cb[8];	// the 8K bank each program slot shows, the 4K bank each pattern table shows (MMC3: the
									// 1K bank each graphics slot shows); 0xFF: none
static uint8_t nes_sr, nes_r[8];	// MMC1: its shift register, its registers Control, CHR 0, CHR 1, PRG (nes_mmc1); MMC3's R0-R7
static uint8_t nes_sel, nes_latch, nes_count, nes_ie;	// MMC3: $8000's value, the counter's latch and count, IRQs on (nes_mmc3)
extern uint8_t PPU_R1, IRQ_State;	// the emulator's (InfoNES.cpp, K6502.cpp): $2001; the 6502's IRQ line, bit 1 MMC3's (K6502.h)
extern uint16_t PPU_Scanline, SCAN_VBLANK_END;	// the line, the pre-render line's number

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
	nes_t = nes_type(hdr), nes_f = nes_t->f | (hdr[6] & 8) << 3, nes_list = list, nes_base = base, nes_vram = hdr[5] ? 0 : vram;
	nes_pm = 2 * hdr[4] - 1, nes_cm = hdr[5] ? 2 * hdr[5] - 1 : 1;
	memset(nes_pb, 0xFF, 4), memset(nes_cb, 0xFF, 8);	// (no bank shown: the power-on write fills every slot)
	nes_sr = 0x10, memset(nes_r, 0, 8);		// (MMC1: empty, its registers 0: nes_on's reset; MMC3's 0)
	nes_sel = nes_latch = nes_count = nes_ie = 0;
}

// a program slot's 17 words w from its 8K bank's sectors l on, o the slot's base less the CPU address (nes_show's):
// ((l[i] - i) * 512: ldrh, subs, lsls, adds, str, 7 cycles a word, 121 the slot). A function of its own: inline among
// nes_show's live values GCC's M0+ allocator spent 11 instructions a word on it (Task D4's report)
static __attribute__((noinline)) void nes_fill(uintptr_t *w, const uint16_t *l, uintptr_t o)
{
	for (int i = 0; i < 17; i++)
		w[i] = o + (uintptr_t)(l[i] - i) * 512;		// ((uintptr_t) of an int: the host's 64 bits too)
}

// The views from the banks a board shows: lo, hi the 16K program banks at $8000 and $C000 (0xFF: the last), c0, c1 the
// 4K graphics banks of pattern tables 0 and 1, each masked to the file's. Only a slot whose bank changed is refilled
// (Task D4's report counts the paths; a write of the banks already shown costs the compares): a program slot's 17 words,
// file sector 16b + i of its 8K bank b at base + list * 512 + 16 - 512i - the CPU address; a pattern table's 12, its
// 4K bank b's 1K slot n run r, the graphics' sector 8b + 2n + r (after the program's, 32 a 16K), less 1024n; graphics
// RAM (8K, banks & 1): all 12 at vram + 4096b
static void nes_show(unsigned lo, unsigned hi, unsigned c0, unsigned c1)
{
	for (unsigned s = 0; s < 4; s++) {
		unsigned b = (2 * (s >> 1 ? hi : lo) + (s & 1)) & nes_pm;	// slot s's 8K bank
		if (b != nes_pb[s])
			nes_pb[s] = b, nes_fill(nes_prg + 4 + 17 * s, nes_list + 16 * b, nes_base + 16 - 0x8000 - 0x2000 * s);
	}
	for (unsigned t = 0; t < 2; t++) {
		unsigned b = (t ? c1 : c0) & nes_cm;
		if (b != nes_cb[t]) {
			nes_cb[t] = b;
			uintptr_t *w = nes_chr + 12 * t;
			if (nes_vram)
				for (int k = 0; k < 12; k++)
					w[k] = nes_vram + 4096 * b;
			else {
				const uint16_t *l = nes_list + 16 * (nes_pm + 1) + 8 * b;
				for (int n = 0; n < 4; n++, l += 2)
					for (int r = 0; r < 3; r++)
						w[3 * n + r] = nes_base + 16 - 1024 * n + (uintptr_t)(l[r] - r) * 512;
			}
		}
	}
}

// a latch's write, MapperWrite (mappers 0, 2, 3, 7, 66): its program select a 16K bank (UxROM's, the last at $C000) or a
// 32K one, its graphics select an 8K bank (as two 4K), and AxROM's one screen
static void nes_write(uint16_t a, uint8_t v)
{
	(void)a;		// (each latch decodes all of $8000-$FFFF)
	const nes_type_t *t = nes_t;
	unsigned p = v >> t->ps & t->pm, c = 2 * (v & t->cm);
	if (t->f & NES_P16)
		nes_show(p, 0xFF, c, c + 1);
	else
		nes_show(2 * p, 2 * p + 1, c, c + 1);
	if (t->f & NES_ONE)
		InfoNES_Mirroring(v & 0x10 ? 2 : 3);
}

/*
 MMC1 (Task D4, D4-facts.md from its NESdev page), MapperWrite for mapper 1: a serial port at $8000-$FFFF, bit 0 of five
 writes, LSB first, into the register the fifth's address bits 14-13 pick: Control ($8000), CHR 0 ($A000), CHR 1
 ($C000), PRG ($E000). Bit 7 set resets the port and ORs Control with $0C (PRG mode 3; the rest not altered). nes_sr
 holds the bits so far under a 1, which reaches bit 0 at the fifth write (0x10: none). Control CPPMM: MM the name
 tables (0 one screen $2000, 1 one screen $2400, 2 vertical, 3 horizontal: InfoNES's 3, 2, 1, 0, MM ^ 3); PP the
 program (0, 1: a 32K bank, PRG's bit 0 ignored; 2: the first 16K at $8000, PRG's at $C000; 3: PRG's at $8000, the last
 at $C000); C the graphics (0: an 8K bank, CHR 0's bit 0 ignored; 1: CHR 0's 4K at $0000, CHR 1's at $1000). 32K of
 program (SEROM, SHROM, SH1ROM: Tetris's): PRG A14 not through the MMC1, the 32K unbanked: as PP 0 (any PRG, masked).
 Not modelled: PRG's bit 4 (MMC1B: PRG-RAM off; $6000-$7FFF stays the emulator's SRAM, no battery save) and the SxROM
 boards' CHR bits for PRG-RAM banks or SUROM's 256K outer bank (nes_check: 256K of program at most). A read-modify-write
 passes its old value here, then its new only where the new alone has bit 7 (K6502_rw.h, NES_MMC1): the port ignores the
 second, consecutive write, all but its reset. A load or a reset sets the banks and the name tables (InfoNES_Mirroring,
 42 cycles)
*/
static void nes_mmc1(uint16_t a, uint8_t v)
{
	if (v & 0x80)
		nes_sr = 0x10, nes_r[0] |= 0x0C;
	else if (nes_sr & 1)
		nes_r[a >> 13 & 3] = nes_sr >> 1 | (v & 1) << 4, nes_sr = 0x10;
	else {
		nes_sr = nes_sr >> 1 | (v & 1) << 4;
		return;
	}
	unsigned c = nes_r[0], p = nes_r[3], m = nes_pm > 3 ? c >> 2 & 3 : 0;	// (PRG's bit 4: past nes_show's mask at 256K)
	nes_show(m < 2 ? p & ~1u : m == 2 ? 0 : p, m < 2 ? p | 1 : m == 2 ? p : 0xFF,
		c & 0x10 ? nes_r[1] : nes_r[1] & ~1u, c & 0x10 ? nes_r[2] : nes_r[1] | 1);
	InfoNES_Mirroring((c & 3) ^ 3);
}

/*
 MMC3 (Task D5, D5-facts.md from its NESdev page), MapperWrite for mapper 4: eight registers by A14, A13 and A0.
 $8000 (even): bits 2-0 the register R0-R7 that $8001 (odd) writes, bit 6 the program mode, bit 7 the graphics halves
 exchanged. Program, 8K slots: R7 at $A000, the last bank at $E000; R6 at $8000 and the second-last at $C000, or (bit 6)
 the other way round. Graphics, 1K slots: R0 and R1 2K each (bit 0 ignored) at $0000 and $0800, R2-R5 1K each at $1000 on;
 bit 7: slot n is n ^ 4's. Only a slot whose bank changed is refilled, as nes_show's (graphics ROM: the 1K bank's sector
 2b + r after the program's; RAM, 8K: banks & 7). $A000: the name tables, 0 "horizontal arrangement" (vertical mirroring,
 InfoNES's 1), 1 the other (0); nothing on a four-screen board (TR1ROM, TVROM: InfoNES_SetupPPU's four stay). $A001, the PRG
 RAM's enable and protect: not modelled, $6000-$7FFF always there (as many emulators: the page), no battery save.
 $C000 the counter's latch; $C001 the count to 0, which reloads at the next clock; $E000 IRQs off and the pending one
 acknowledged; $E001 on. In use a write pair ($8000, $8001) a bank: $8000 looks at the slots only if its bits 7-6 changed
*/
static void nes_mmc3(uint16_t a, uint8_t v)
{
	uint8_t x = nes_sel ^ v;
	switch ((a >> 12 & 6) | (a & 1)) {
	case 0:
		nes_sel = v;
		if (!(x & 0xC0))
			return;
		break;
	case 1: nes_r[nes_sel & 7] = v; break;
	case 2:
		if (!(nes_f & NES_4SCR))
			InfoNES_Mirroring(~v & 1);
		return;
	case 4: nes_latch = v; return;
	case 5: nes_count = 0; return;
	case 6: nes_ie = 0, IRQ_State &= ~2; return;
	case 7: nes_ie = 1; return;
	case 3: return;
	}
	for (unsigned s = 0; s < 4; s++) {
		unsigned b = (s == 3 ? 0xFF : s == 1 ? nes_r[7] : s >> 1 == (nes_sel >> 6 & 1) ? nes_r[6] : 0xFE) & nes_pm;
		if (b != nes_pb[s])
			nes_pb[s] = b, nes_fill(nes_prg + 4 + 17 * s, nes_list + 16 * b, nes_base + 16 - 0x8000 - 0x2000 * s);
	}
	for (unsigned n = 0; n < 8; n++) {
		unsigned k = n ^ (nes_sel >> 7 << 2), b = (k < 4 ? (nes_r[k >> 1] & ~1u) | (k & 1) : nes_r[k - 2]) & (4 * nes_cm + 3);
		if (b != nes_cb[n]) {
			nes_cb[n] = b;
			const uint16_t *l = nes_list + 16 * (nes_pm + 1) + 2 * b;
			for (int r = 0; r < 3; r++)
				nes_chr[3 * n + r] = nes_vram ? nes_vram + 1024 * b - 1024 * (n & 3) : nes_base + 16 - 1024 * (n & 3) + (uintptr_t)(l[r] - r) * 512;
		}
	}
}

// MMC3's scan line counter, MapperHSync for mapper 4 (Map0_Init; the other boards keep the empty one), at the end of every
// line's 6502 slice, drawn or not. The chip counts rises of PPU A12: with the background's tiles at $0000 and the
// sprites' at $1000 one a line while $2001 shows either, at the line's cycle 260 (the sprites' fetches), lines 0-239 and
// the pre-render line. InfoNES has no A12, so that is what is counted whatever $2000 says: another setup (the tables the
// other way round: cycle 324 of the line before; 8x16 sprites from both; $2006 writes) counts differently on the chip.
// The clock: the latch at 0, else one less; then at 0 with IRQs on, the IRQ (Sharp's MMC3B/C, "new": every clock at 0),
// a level until $E000. The IRQ's line is right: InfoNES draws a line after its slice, so a slice is the CPU's time from
// cycle 260 or so of the line before; the IRQ of line y is taken as line y + 1's slice starts, and its first 114 cycles
// of writes show from y + 1, the next from y + 2, as the chip's in y's blanking and in y + 1's. In RAM (nes_video.h's set)
void NES_RAM(nes_hsync)(void)
{
	if (PPU_R1 & 0x18 && (PPU_Scanline < 240 || PPU_Scanline == SCAN_VBLANK_END)) {
		nes_count = nes_count ? nes_count - 1 : nes_latch;
		if (!nes_count && nes_ie)
			IRQ_State |= 2;
	}
}

// the board's power-on, from the mapper's init (Map0_Init: after InfoNES_SetupPPU's header name tables, before the
// 6502's reset vector is read), and its write, MapperWrite: a latch's 0 (no page gives one: a 74161 with /Clear tied
// high; emulators use 0); MMC1's registers 0 (nes_map) and a reset: Control $0C, the last 16K at $C000 (the page: every
// version "seems to reliably power on in the last bank"), one screen $2000; MMC3's all 0 (nes_map; the page: unspecified, but
// the last 8K at $E000), IRQs off, its views filled by R0's 0, the header's name tables until $A000
void (*nes_on(void))(uint16_t, uint8_t)
{
	if (nes_f & NES_MMC1) {
		nes_mmc1(0x8000, 0x80);
		return nes_mmc1;
	}
	if (nes_f & NES_MMC3) {
		nes_mmc3(0x8001, 0);
		return nes_mmc3;
	}
	nes_write(0x8000, 0);
	return nes_write;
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

// nes_sound's value to the player's level (nes_video.h); a line's, so in RAM for a session
uint8_t NES_RAM(nes_level)(int32_t *m, int raw)
{
	int d = raw - (*m >> 6), v = 30 + (d * 5 >> 9);		// (60 / NES_RAW_FULL)
	*m += d;
	return v < 0 ? 0 : v > 60 ? 60 : v;
}

// the iNES file the cart plays: "NES\x1A", a board of nes_types (the header's mapper), no trainer, its program's 16K
// banks and its graphics ROM's 8K banks each a power of two its register reaches (graphics ROM or none, 8K of RAM, as
// the board may have), nothing before or after them
const char *nes_check(const uint8_t hdr[16], unsigned len)
{
	const nes_type_t *t;
	if (len < 16)
		return "NES file too short";
	if (memcmp(hdr, "NES\x1A", 4))
		return "Not an iNES file";
	if (!(t = nes_type(hdr)))
		return "NES: mapper 0 1 2 3 4 7 66 only";
	if (hdr[6] & 4)
		return "NES file has a trainer";
	unsigned p = hdr[4], c = hdr[5];
	if (!p || p & (p - 1) || p > (t->pm + 1u) << !(t->f & NES_P16) || !(t->f & (c ? NES_CROM : NES_CRAM)) || c & (c - 1) || c > t->cm + 1u)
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

// the summary /NESTIME.TXT holds (/GBTIME.TXT, /A26TIME.TXT the same): at most 903 characters (every number 10 digits, a name of 3), so n NES_TIME_TEXT always fits and
// no snprintf below reaches its cap (k stays below n). The split's five lines (nes_video.h): a frame's means, drawn / not
int nes_time_text(const char *name, const nes_time_t *t, uint32_t fields, uint32_t underruns, char *buf, int n)
{
	unsigned long m[2][NES_SUMS];
	for (int d = 0; d < 2; d++)
		for (int i = 0; i < NES_SUMS; i++)
			m[d][i] = t->s[d].n ? t->s[d].sum[i] / t->s[d].n : 0;
	int k = snprintf(buf, n, "%s frames %lu, busy us: mean %lu min %lu max %lu\r\nfields %lu underruns %lu\r\n"
		"frames drawn %lu / not %lu, a frame: flash cache misses %lu / %lu\r\ncpu and the rest us %lu / %lu\r\nsound us %lu / %lu\r\n"
		"picture us %lu / %lu, pack us %lu / %lu\r\nwaits us %lu / %lu\r\nms frames\r\n",
		name, (unsigned long)t->n, (unsigned long)(t->n ? t->sum / t->n : 0), (unsigned long)t->min, (unsigned long)t->max,
		(unsigned long)fields, (unsigned long)underruns, (unsigned long)t->s[1].n, (unsigned long)t->s[0].n,
		m[1][NES_MISS], m[0][NES_MISS], m[1][NES_CPU], m[0][NES_CPU], m[1][NES_SOUND], m[0][NES_SOUND],
		m[1][NES_PIC], m[0][NES_PIC], m[1][NES_PACK], m[0][NES_PACK], m[1][NES_WAIT], m[0][NES_WAIT]);
	for (int i = 0; i < 33; i++)
		if (t->hist[i])
			k += snprintf(buf + k, n - k, i < 32 ? "%2d %lu\r\n" : "%d+ %lu\r\n", i, (unsigned long)t->hist[i]);
	return k;
}
