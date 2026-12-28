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
 The boards (Tasks D3-D5), from the NESdev wiki's pages (UxROM, CNROM, AxROM, GxROM, MMC1, MMC3, INES, Mirroring; the later
 ones' INES_Mapper_NNN, https://www.nesdev.org/wiki/INES_Mapper_113 and so on; not
 upstream's mapper files). A row a type, in flash: no the mapper; am, ad where its latch is: a write whose address's high
 byte masked by am is ad ($8000-$FFFF; NES_LOW: below $8000, where K6502_rw.h's MapperSram and MapperApu bring it); ps, pm
 the program select's shift and mask (the
 latch's bits for it; MMC1: its PRG register's 4 bits and SUROM's fifth), NES_P16 if it counts 16K banks (UxROM: the select's 16K at $8000,
 the last 16K fixed at $C000), else 32K; cs, cm the graphics select's, an 8K bank (MMC1: 16 of 8K, the most its
 registers reach), ch the latch's bit that is the select's top one where the board wires that apart; ms the bit that sets
 the name tables: NES_ONE: which one screen, else 0 horizontal, 1 vertical mirroring; NES_CROM, NES_CRAM the graphics the board
 may have (8K of RAM: iNES's 0); NES_MMC1 (nes_video.h): its own write, nes_mmc1, and the 6502's read-modify-write rule (K6502_rw.h);
 NES_MMC3: its own write, nes_mmc3, and its scan line counter, nes_hsync (pm its 512K, cm its 256K). pm and cm are the
 sizes' limits too (nes_check). A
 bank is the select masked by the file's count of such banks less 1, a power of two (nes_check): a board wires only the
 bits its size needs. Bus conflicts (the boards of 2, 3, 11, 34, 66, 70, 89, 93, 94, 152, 180, 41 from $8000 on, and 7's AMROM
 and AOROM: the ROM's byte ANDed into the store's) not modelled but 144's: the licensed games are written round them, and of the
 user's 40 files of 11, 34 and 41 39 give the same 6,001 frames with them (measured; Free Fall's prototype doesn't).
   0 NROM   no latch: 16K (twice) or 32K, 8K of graphics ROM (mapper 0 is the latch path with no bits)
   1 MMC1   a serial port: nes_mmc1 below
   2 UxROM  xxxx pPPP (UNROM 2-0, UOROM 3-0; emulators all 8 bits, 6 the cart's 1 MB)
   3 CNROM  ..DC ..BA: BA the 8K graphics bank, DC security diodes, not emulated (oversize: DCBA, 128K); its program
            16K or 32K, unbanked
   4 MMC3   eight registers, a scan line counter: nes_mmc3 below
   7 AxROM  xxxM xPPP: a 32K bank (bit 3 the oversize boards', 512K), M the one screen (CIRAM A10: InfoNES's 3, page
            $2000, for 0; 2, $2400, for 1); the others' name tables the header's (solder pads: InfoNES_SetupPPU's)
  66 GxROM  xxPP xxCC: a 32K bank, an 8K graphics bank (MHROM: 64K, bit 5 unused)
 Of one latch, 32K banks: 11 Color Dreams CCCC LLPP (LL the lockout's; graphics RAM: as the one dump that says so, Wally Bear); 144 (Death
 Race) the same with a resistor in D0: the ROM's bit 0 wins each bus conflict; 34 BNROM (its page 2 bits, the rest oversize: 1 MB);
 38 xxxx CCPP at $7000-$7FFF; 79 and 146 NINA-03/06 xxxx PCCC at 010x xxx1 xxxx xxxx ($4100); 113 the same, MCPP PCCC;
 86 xCPP xxCC at $6000-$6FFF (its speech chip at $7000 not played); 87 xxxx xxLH, 101 xxxx xxHL (no program bank), 140
 xxPP CCCC, all at $6000-$7FFF; 240 PPPP CCCC at $4020-$5FFF. Of 16K banks: 70 PPPP CCCC; 89 CPPP MCCC; 93 xPPP xxxE (E, the
 graphics RAM's enable, not modelled); 94 xxxP PPxx; 152 MPPP CCCC. What a row can't say is nes_write's switch: 34 NINA-001, 41,
 71, 180, 184, 228, 232; 47, 118, 119 and 206 are MMC3's (nes_mmc3); 9 and 10 nes_mmc2's; 64, 65 and 69 nes_regs's
*/
typedef struct { uint8_t no, am, ad, ps, pm, cs, cm, ch, ms; uint16_t f; } nes_type_t;
static const nes_type_t nes_types[] = {
	{0, 0x80, 0x80, 0, 0, 0, 0, 0, 0, NES_CROM},
	{1, 0x80, 0x80, 0, 0x1F, 0, 0x0F, 0, 0, NES_MMC1 | NES_P16 | NES_CROM | NES_CRAM},
	{2, 0x80, 0x80, 0, 0x3F, 0, 0, 0, 0, NES_P16 | NES_CRAM},
	{3, 0x80, 0x80, 0, 0, 0, 0x0F, 0, 0, NES_CROM},
	{4, 0x80, 0x80, 0, 0x1F, 0, 0x1F, 0, 0, NES_MMC3 | NES_P16 | NES_CROM | NES_CRAM},
	{7, 0x80, 0x80, 0, 0x0F, 0, 0, 0, 0x10, NES_ONE | NES_CRAM},
	{9, 0, 0, 0, 7, 0, 0x0F, 0, 0, NES_LAT | NES_P16 | NES_CROM},
	{10, 0, 0, 0, 0x0F, 0, 0x0F, 0, 0, NES_LAT | NES_P16 | NES_CROM},
	{11, 0x80, 0x80, 0, 3, 4, 0x0F, 0, 0, NES_CROM | NES_CRAM},
	{144, 0x80, 0x80, 0, 3, 4, 0x0F, 0, 0, NES_CROM},					// (the row after 11's: nes_map)
	{34, 0x80, 0x80, 0, 0x1F, 0, 0, 0, 0, NES_CROM | NES_CRAM},			// BNROM; its page: graphics ROM past 8K is the row below
	{34, 0xFF, 0x7F, 0, 1, 0, 7, 0, 0, NES_LOW | NES_CROM},				// NINA-001 (nes_type)
	{38, 0xF0, 0x70, 0, 3, 2, 3, 0, 0, NES_LOW | NES_CROM},
	{41, 0, 0, 0, 7, 0, 0x0F, 0, 0, NES_LOW | NES_CROM},
	{47, 0, 0, 0, 0x0F, 0, 0x1F, 0, 0, NES_MMC3 | NES_LOW | NES_P16 | NES_CROM},
	{64, 0, 0, 0, 0x0F, 0, 0x1F, 0, 0, NES_CNT | NES_P16 | NES_CROM},
	{65, 0, 0, 0, 0x1F, 0, 0x1F, 0, 0, NES_CNT | NES_P16 | NES_CROM},
	{66, 0x80, 0x80, 4, 3, 0, 3, 0, 0, NES_CROM},
	{69, 0, 0, 0, 0x1F, 0, 0x1F, 0, 0, NES_CNT | NES_P16 | NES_CROM},
	{70, 0x80, 0x80, 4, 0x0F, 0, 0x0F, 0, 0, NES_P16 | NES_CROM},
	{71, 0x80, 0x80, 0, 0x0F, 0, 0, 0, 0, NES_P16 | NES_CRAM | NES_LEN},
	{79, 0xE1, 0x41, 3, 1, 0, 7, 0, 0, NES_LOW | NES_CROM},
	{86, 0xF0, 0x60, 4, 3, 0, 7, 0x40, 0, NES_LOW | NES_CROM},
	{87, 0xE0, 0x60, 0, 0, 1, 3, 0x01, 0, NES_LOW | NES_CROM},
	{89, 0x80, 0x80, 4, 7, 0, 0x0F, 0x80, 0x08, NES_P16 | NES_ONE | NES_CROM},
	{93, 0x80, 0x80, 4, 7, 0, 0, 0, 0, NES_P16 | NES_CRAM},
	{94, 0x80, 0x80, 2, 7, 0, 0, 0, 0, NES_P16 | NES_CRAM},
	{101, 0xE0, 0x60, 0, 0, 0, 3, 0, 0, NES_LOW | NES_CROM},
	{113, 0xE1, 0x41, 3, 7, 0, 0x0F, 0x40, 0x80, NES_LOW | NES_CROM},
	{118, 0x80, 0x80, 0, 0x1F, 0, 0x0F, 0, 0, NES_MMC3 | NES_4SCR | NES_P16 | NES_CROM},	// (4SCR: $A000 sets no name tables)
	{119, 0x80, 0x80, 0, 0x1F, 0, 0x0F, 0, 0, NES_MMC3 | NES_P16 | NES_CROM},
	{140, 0xE0, 0x60, 4, 3, 0, 0x0F, 0, 0, NES_LOW | NES_CROM},
	{146, 0xE1, 0x41, 3, 1, 0, 7, 0, 0, NES_LOW | NES_CROM},
	{152, 0x80, 0x80, 4, 7, 0, 0x0F, 0, 0x80, NES_P16 | NES_ONE | NES_CROM},
	{180, 0x80, 0x80, 0, 7, 0, 0, 0, 0, NES_P16 | NES_CRAM},
	{184, 0xE0, 0x60, 0, 0, 0, 3, 0, 0, NES_LOW | NES_CROM},
	{206, 0x80, 0x80, 0, 7, 0, 7, 0, 0, NES_MMC3 | NES_P16 | NES_CROM},
	{228, 0x80, 0x80, 0, 0x3F, 0, 0x3F, 0, 0, NES_P16 | NES_CROM},
	{232, 0x80, 0x80, 0, 0x0F, 0, 0, 0, 0, NES_P16 | NES_CRAM},
	{232, 0x80, 0x80, 0, 0x0F, 0, 0, 0, 0, NES_P16 | NES_CRAM | NES_SWAP},	// submapper 1, the Aladdin Deck Enhancer's (nes_map)
	{240, 0xE0, 0x40, 4, 0x0F, 0, 0x0F, 0, 0, NES_LOW | NES_CROM}};
static const nes_type_t *nes_t;		// the cartridge's row (nes_map)
uint16_t nes_f;						// its flags, for the 6502 (nes_video.h)
uint8_t nes_wr;						// the graphics slots that show RAM (nes_video.h)
static const uint16_t *nes_list;	// its sector list, the slots' base: nes_start's
static uintptr_t nes_base, nes_vram;	// nes_vram: PPURAM, its graphics RAM (8K) if it has that, the name tables' 4K past it
static uint8_t nes_pm, nes_cm;		// its 8K program banks less 1, its 4K graphics banks less 1 (each a power of two; RAM: 1)
static uint8_t nes_pb[4], nes_cb[8];	// the 8K bank each program slot shows, the 4K bank each pattern table shows (MMC3: the
									// 1K bank each graphics slot shows); 0xFF: none
static uint8_t nes_sr, nes_r[16];	// MMC1: its shift register, its registers Control, CHR 0, CHR 1, PRG (nes_mmc1); MMC3's R0-R7,
									// $A001 and mapper 47's block; the other boards' registers (nes_write, nes_mmc2, nes_regs)
static uint8_t nes_sel, nes_ie;		// MMC3: $8000's value, IRQs on (nes_mmc3); nes_regs's: the same, 0x80 its counter runs
static uint16_t nes_latch, nes_count;	// the counter's latch and count
static uint32_t nes_at;				// the 6502's cycle nes_count is right at (nes_cycles)
extern uint32_t K6502_Now(void);	// its clock, right inside an instruction too
extern uint8_t PPU_R1, IRQ_State;	// the emulator's (InfoNES.cpp, K6502.cpp): $2001; the 6502's IRQ line, bit 1 MMC3's (K6502.h)
extern uint16_t PPU_Scanline, SCAN_VBLANK_END;	// the line, the pre-render line's number
extern uint8_t *PPUBANK[], *SPRRAM;	// the PPU's 1K banks, 8-11 the name tables ($2000, $2400, $2800, $2C00); its sprites

// the row of the header's mapper (flags 6 and 7's high nibbles; NES 2.0's byte 8 above them); NULL: none. An old tool's name
// over bytes 7-15 ("DiskDude!") leaves flags 6's nibble alone: bytes 12-15 not all 0 without NES 2.0's mark say so (NESdev's
// INES page). The one place that reads the number: InfoNES itself is told mapper 0 (nes_port.cpp)
static const nes_type_t *nes_type(const uint8_t hdr[16])
{
	unsigned m = hdr[6] >> 4 | (hdr[7] & 0xF0);
	if ((hdr[7] & 0x0C) == 8)
		m |= (hdr[8] & 0x0F) << 8;
	else if (hdr[12] | hdr[13] | hdr[14] | hdr[15])
		m &= 15;
	for (const nes_type_t *t = nes_types; t < nes_types + sizeof nes_types / sizeof *nes_types; t++)
		if (t->no == m)
			return t + (m == 34 && hdr[5] > 1);
	return NULL;
}

// (Two games' headers name the plain board, theirs is the row after it: known by the CRC-32 of the file past its header, a bit at a
// time, under 0.1 s for 256K, once: Death Race, Quattro Sports for the Aladdin; its submapper in a NES 2.0 header says it too)
void nes_map(const uint8_t hdr[16], const uint16_t *list, uintptr_t base, uintptr_t vram)
{
	nes_t = nes_type(hdr);
	if (nes_t->no == 11 || nes_t->no == 232) {
		uint32_t c = ~0u;
		for (unsigned i = 16; i < 16 + 16384u * hdr[4] + 8192u * hdr[5]; i++) {
			c ^= *(const uint8_t *)(base + list[i >> 9] * 512u + (i & 511));
			for (int k = 0; k < 8; k++)
				c = c >> 1 ^ (0xEDB88320 & -(c & 1));
		}
		nes_t += c == ~0x5CAA3E61u || c == ~0x62EF6C79u || (nes_t->no == 232 && (hdr[7] & 0x0C) == 8 && hdr[8] >> 4 == 1);
	}
	nes_f = nes_t->f | (hdr[6] & 8) << 3, nes_list = list, nes_base = base, nes_vram = vram, nes_wr = hdr[5] ? 0 : 0xFF;
	nes_pm = 2 * hdr[4] - 1, nes_cm = hdr[5] ? 2 * hdr[5] - 1 : 1;
	memset(nes_pb, 0xFF, 4), memset(nes_cb, 0xFF, 8);	// (no bank shown: the power-on write fills every slot)
	nes_sr = 0x10, memset(nes_r, 0, sizeof nes_r);	// (MMC1: empty, its registers 0: nes_on's reset; MMC3's 0)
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
// slot s's 8K bank b
static inline __attribute__((always_inline)) void nes_p8(unsigned s, unsigned b)
{
	b &= nes_pm;
	if (b != nes_pb[s])
		nes_pb[s] = b, nes_fill(nes_prg + 4 + 17 * s, nes_list + 16 * b, nes_base + 16 - 0x8000 - 0x2000 * s);
}

// graphics slot n's 1K bank b (the boards of 1K banks: nes_cb[n]): its own 3 words, of the RAM where nes_wr says so (0x80: a mark)
static inline __attribute__((always_inline)) void nes_c1(unsigned n, unsigned b)
{
	unsigned ram = nes_wr >> n & 1;
	b = ram ? 0x80 | (b & 7) : b & (4 * nes_cm + 3);
	if (b != nes_cb[n]) {
		nes_cb[n] = b;
		const uint16_t *l = nes_list + 16 * (nes_pm + 1) + 2 * b;
		for (int r = 0; r < 3; r++)
			nes_chr[3 * n + r] = ram ? nes_vram + 1024 * (b & 7) - 1024 * (n & 3) : nes_base + 16 - 1024 * (n & 3) + (uintptr_t)(l[r] - r) * 512;
	}
}

// pattern table t's 4K bank b (in RAM: nes_fetch's in the middle of a line)
static void NES_RAM(nes_4k)(unsigned t, unsigned b)
{
	b &= nes_cm;
	if (b == nes_cb[t])
		return;
	nes_cb[t] = b;
	uintptr_t *w = nes_chr + 12 * t;
	if (nes_wr)
		for (int k = 0; k < 12; k++)
			w[k] = nes_vram + 4096 * b;
	else {
		const uint16_t *l = nes_list + 16 * (nes_pm + 1) + 8 * b;
		for (int n = 0; n < 4; n++, l += 2)
			for (int r = 0; r < 3; r++)
				w[3 * n + r] = nes_base + 16 - 1024 * n + (uintptr_t)(l[r] - r) * 512;
	}
}

static void nes_show(unsigned lo, unsigned hi, unsigned c0, unsigned c1)
{
	for (unsigned s = 0; s < 4; s++)
		nes_p8(s, 2 * (s >> 1 ? hi : lo) + (s & 1));
	nes_4k(0, c0), nes_4k(1, c1);
}

// a latch's write, MapperWrite (NES_LOW: MapperSram and MapperApu too), as its row says: the program select a 16K bank
// (UxROM's, the last at $C000) or a 32K one, the graphics select an 8K bank (as two 4K), the name tables. The switch:
//  34 NINA-001: three registers over the end of its RAM ($6000-$7FFF): $7FFD a 32K bank, $7FFE and $7FFF the 4K graphics banks
//     at $0000 and $1000
//  41 Caltron 6-in-1: $6000-$67FF by the address, ..MC CEPP: a 32K bank, the 32K of graphics, M horizontal; while E (bank 4-7)
//     $8000 on takes the 8K inside it
//  71 BF9093: the bank at $C000 on; BF9097 (Fire Hawk) the one screen at $9000-$9FFF, bit 4 (other games write $00 to $8000 at
//     their start: not there): it does so lines into the picture, after InfoNES worked out sprite 0's hit from the other screen,
//     so that again (UPSTREAM.md edit 21). 232 BF9096: the 64K block at $8000-$BFFF, bits 4-3 (the Aladdin's: 3-4, NESdev's NES 2.0
//     submappers), its 16K at $C000 on, the block's last fixed
// 144 the byte the board sees, ROM & (v | 1) (its page); the power-on's comes before any bank is shown
// 180 UNROM's 74HC08 for 74HC32: the first 16K fixed at $8000, the select at $C000
// 184 Sunsoft-1 .1HH .LLL: 4K graphics banks, the upper one of 4-7
// 228 Active Enterprises: the address 1.MH HPPP PPS. CCCC and the data ..CC: a 16K bank twice (S) or its 32K, M horizontal
static void nes_write(uint16_t a, uint8_t v)
{
	const nes_type_t *t = nes_t;
	uint8_t *r = nes_r;
	if ((a >> 8 & t->am) != t->ad)
		return;
	if (t->no == 144 && nes_pb[0] != 0xFF)
		v = *(const uint8_t *)(nes_prg[((a - 0x7FF0) >> 9) + (a >> 13)] + a) & (v | 1);
	unsigned lo = v >> t->ps & t->pm, hi = 0xFF, c = v >> t->cs & t->cm, m = !!(v & t->ms);
	if (!(t->f & NES_P16))
		lo *= 2, hi = lo + 1;
	if (t->ch)
		c = (c & t->cm >> 1) | (v & t->ch ? (t->cm + 1) >> 1 : 0);
	unsigned c0 = 2 * c, c1 = c0 + 1;
	switch (t->no) {
	case 34:
		if (t->f & NES_LOW) {
			if (a >= 0x7FFD)
				r[a & 3] = v;
			lo = 2 * r[1], hi = lo + 1, c0 = r[2], c1 = r[3];
		}
		break;
	case 41:
		if (a >> 11 == 0x6000 >> 11)
			r[0] = a;
		else if (a >> 15 && r[0] & 4)
			r[1] = v & 3;
		lo = 2 * (r[0] & 7), hi = lo + 1, c0 = 2 * ((r[0] >> 1 & 12) | r[1]), c1 = c0 + 1;
		InfoNES_Mirroring(!(r[0] & 0x20));
		break;
	case 71:
		r[a >> 14 & 1] = v, lo = r[1];
		if (a >> 12 == 9) {
			InfoNES_Mirroring(v & 0x10 ? 2 : 3);
			if (PPU_Scanline <= SPRRAM[0])		// (above the sprite, Y + 1 its first line)
				InfoNES_GetSprHitY();
		}
		break;
	case 180: hi = lo, lo = 0; break;
	case 184: c0 = v & 7, c1 = 4 | (v >> 4 & 3); break;
	case 228:
		lo = a >> 6 & 0x7F, hi = lo, c0 = 2 * ((a & 15) << 2 | (v & 3)), c1 = c0 + 1;
		if (!(a & 0x20))
			lo &= ~1u, hi |= 1;
		InfoNES_Mirroring(!(a & 0x2000));
		break;
	case 232:
		r[a >> 14 & 1] = v, lo = (t->f & NES_SWAP ? (r[0] & 8) | (r[0] >> 2 & 4) : r[0] >> 1 & 12) | (r[1] & 3), hi = lo | 3;
		break;
	}
	nes_show(lo, hi, c0, c1);
	if (t->ms)
		InfoNES_Mirroring(t->f & NES_ONE ? 3 - m : m);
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
 512K (SUROM: Dragon Warrior 3 and 4): CHR 0's bit 4 is PRG A18, the 256K all of it is in, the fixed banks too (past
 nes_show's mask in a smaller file).
 Not modelled: PRG's bit 4 (MMC1B: PRG-RAM off; $6000-$7FFF stays the emulator's SRAM, no battery save) and the SxROM
 boards' CHR bits for PRG-RAM banks. A read-modify-write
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
	unsigned c = nes_r[0], o = nes_r[1] & 16, p = (nes_r[3] & 15) | o, m = nes_pm > 3 ? c >> 2 & 3 : 0;
	nes_show(m < 2 ? p & ~1u : m == 2 ? o : p, m < 2 ? p | 1 : m == 2 ? p : o | 15,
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
 acknowledged; $E001 on. In use a write pair ($8000, $8001) a bank: $8000 looks at the slots only if its bits 7-6 changed.
 Its relatives: 206 (DxROM, Namco 108, the chip before it): $8000's bits 2-0 and $8001 only, the header's name tables. 118 (TxSROM):
 bit 7 of the graphics bank slot n (0-3) shows is which 1K of the NES's own RAM name table n is; $A000 nothing. 119 (TQROM):
 a graphics bank's bit 6 picks the 8K of graphics RAM, else 64K of ROM. 47: two games of 128K and 128K,
 the block bit 0 of a write to $6000-$7FFF while $A001 has the RAM on and not protected (%10xxxxxx)
*/
static void nes_mmc3(uint16_t a, uint8_t v)
{
	unsigned no = nes_t->no, pm = nes_pm, cm = 4 * nes_cm + 3, po = 0, co = 0;
	if (no == 206) {
		if (a >= 0xA000)
			return;
		if (!(a & 1))
			v &= 7;
	}
	uint8_t x = nes_sel ^ v;
	if (a < 0x8000) {					// (47's alone: NES_LOW)
		if (a < 0x6000 || nes_r[8] >> 6 != 2)
			return;
		nes_r[9] = v & 1;
	} else switch ((a >> 12 & 6) | (a & 1)) {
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
	case 3: nes_r[8] = v; return;
	}
	if (no == 47)
		pm >>= 1, cm >>= 1, po = nes_r[9] ? pm + 1 : 0, co = nes_r[9] ? cm + 1 : 0;
	for (unsigned s = 0; s < 4; s++)
		nes_p8(s, ((s == 3 ? 0xFF : s == 1 ? nes_r[7] : s >> 1 == (nes_sel >> 6 & 1) ? nes_r[6] : 0xFE) & pm) | po);
	for (unsigned n = 0; n < 8; n++) {
		unsigned k = n ^ (nes_sel >> 7 << 2), b = k < 4 ? (nes_r[k >> 1] & ~1u) | (k & 1) : nes_r[k - 2];
		if (no == 118 && n < 4)
			PPUBANK[8 + n] = (uint8_t *)nes_vram + 0x2000 + 1024 * (b >> 7);
		if (no == 119)
			nes_wr = (nes_wr & ~(1 << n)) | (b >> 6 & 1) << n, b &= 0x3F;
		nes_c1(n, (b & cm) | co);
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

/*
 MMC2 (9, Punch-Out) and MMC4 (10), from their NESdev pages: $A000 the program: MMC2 an 8K bank at $8000, the last three fixed;
 MMC4 a 16K bank, the last fixed. $B000, $C000 the 4K graphics banks at $0000 while its latch is $FD, $FE; $D000, $E000 those at
 $1000 (nes_r[1-4]); $F000 bit 0 the name tables, 1 horizontal mirroring. Power-on: the pages give none (0, latches $FD)
*/
static void nes_mmc2(uint16_t a, uint8_t v)
{
	unsigned k = (a >> 12) - 10, m2 = nes_t->no == 9;
	if (k == 5)
		InfoNES_Mirroring(~v & 1);
	if (k > 4)
		return;
	nes_r[k] = v;
	for (unsigned s = 0; s < 4; s++)
		nes_p8(s, m2 ? s ? 0xFC + s : nes_r[0] : s < 2 ? 2 * nes_r[0] + s : 0xFC + s);
	nes_4k(0, nes_r[1 + (nes_sel & 1)]), nes_4k(1, nes_r[3 + (nes_sel >> 1)]);
}

// the latches (nes_sel, bit t pattern table t's, 1: $FE), MapperPPU and MapperSprPPU: a is a tile $FD or $FE the picture fetches
// (table << 12 | tile << 4 | row << 1, InfoNES.cpp's edit 20), given once it is drawn: the tile itself comes from the old bank. MMC2's
// $0000 latch takes the tile's top row alone ("$0FD8"), the others every row. Not modelled: the $FF tiles the chip fetches for the
// sprites a line hasn't (8x16 ones: $FE of $1000)
void NES_RAM(nes_fetch)(uint16_t a)
{
	unsigned t = a >> 12, k = ~a >> 4 & 1;
	if (!t && a & 0x0E && nes_t->no == 9)
		return;
	nes_sel = (nes_sel & ~(1 << t)) | k << t;
	nes_4k(t, nes_r[1 + 2 * t + k]);
}

/*
 The boards of 8K and 1K banks and a counter of the 6502's cycles, each from its NESdev page (RAMBO-1, INES_Mapper_065, Sunsoft_FME-7):
 64 Tengen RAMBO-1: MMC3 with more registers: $8000 CPK. RRRR, $8001 R0-R9 and RF, the third program bank; K: R8 and R9 the odd 1K
    halves of R0's and R1's 2K. $C001 bit 0: the counter's clock, 0 the scan line (as MMC3's), 1 every fourth cycle
 65 Irem H3001: $8000, $A000 the program (bit 7 of $9000: $8000's at $C000, the last but one at $8000), $B000-$B007 the graphics,
    $9001 the name tables, $9003 counts, $9004 reloads, $9005 and $9006 the reload's halves
 69 Sunsoft FME-7: a command to $8000, its value to $A000: 0-7 the graphics, 9-11 the program, 12 the name tables, 13 the counter's
    switches, 14 and 15 its halves. Not modelled: 8, what $6000 shows (always the RAM here; Batman: Return of the Joker picks a ROM
    bank at its start and never reads it), and the sound of the chip's 5B version ($C000, $E000)
 nes_sr, 64's: bit 0 the clock, bit 1 $C001 written since the last one
*/
static void nes_regs(uint16_t a, uint8_t v)
{
	uint8_t *r = nes_r, p[3];
	unsigned no = nes_t->no, k = a & 7;
	if (no != 64 || nes_sr & 1)
		nes_cycles();						// (the count up to this store)
	if (no == 64) {
		switch ((a >> 12 & 6) | (a & 1)) {
		case 0: nes_sel = v; break;
		case 1: r[nes_sel & 15] = v; break;
		case 2: InfoNES_Mirroring(~v & 1); return;
		case 3: return;
		case 4: nes_latch = v; return;
		case 5: nes_sr = 2 | (v & 1), nes_count = 0, nes_at = K6502_Now(); return;
		case 6: nes_ie = 0, IRQ_State &= ~2; return;
		case 7: nes_ie = 1; return;
		}
		k = nes_sel >> 5 & 2;
		p[k] = r[6], p[1] = r[7], p[2 - k] = r[15];
	} else if (no == 65) {
		switch (a >> 12) {
		case 8: r[8] = v; break;
		case 9:
			if (k == 1)
				InfoNES_Mirroring(v & 0x40 ? 3 : ~v >> 7 & 1);
			if (k == 3)
				nes_ie = v & 0x80 ? 0x81 : 0;
			if (k == 4)
				nes_count = nes_latch;
			if (k == 5)
				nes_latch = (nes_latch & 0xFF) | v << 8;
			if (k == 6)
				nes_latch = (nes_latch & 0xFF00) | v;
			if (k == 3 || k == 4)
				IRQ_State &= ~2;
			if (k)
				return;
			nes_sel = v;
			break;
		case 10: r[9] = v; break;
		case 11: r[k] = v; break;
		default: return;
		}
		k = nes_sel >> 6 & 2;
		p[k] = r[8], p[1] = r[9], p[2 - k] = 0xFE;
	} else {
		k = nes_sel;
		if (a < 0xA000)
			nes_sel = v & 15;
		if (a < 0xA000 || a >= 0xC000)
			return;
		if (k == 12)
			InfoNES_Mirroring((v & 3) ^ 1);
		if (k == 13)
			nes_ie = v, IRQ_State &= ~2;
		if (k == 14)
			nes_count = (nes_count & 0xFF00) | v;
		if (k == 15)
			nes_count = (nes_count & 0xFF) | v << 8;
		if (k > 11)
			return;
		r[k] = v;
		memcpy(p, r + 9, 3);
	}
	for (unsigned s = 0; s < 4; s++)
		nes_p8(s, s < 3 ? p[s] : 0xFF);
	for (unsigned n = 0; n < 8; n++) {
		k = n;
		if (no == 64) {
			k ^= nes_sel >> 7 << 2;
			k = k > 3 ? k - 2 : k & 1 && nes_sel & 0x20 ? 8 + (k >> 1) : k >> 1;
		}
		nes_c1(n, no == 64 && k < 2 && !(nes_sel & 0x20) ? (r[k] & ~1u) | (n & 1) : r[k]);
	}
}

// their counters, MapperHSync at a line's end and before a store to their registers: the cycles since the last time at once, so an
// IRQ is taken as the next line's slice starts, as nes_hsync's is: the slices follow the vertical blank's NMI, a line's writes show
// from it on, and the chip's in its blanking from the next. 65 stops at 0 and that is its IRQ, 69 goes on, 0 to $FFFF is its;
// 64 (its page's rule): after $C001 the latch, ORed with 1 but for 0; at 0 the latch; else one less; then at 0 the IRQ. In RAM
void NES_RAM(nes_cycles)(void)
{
	unsigned n = K6502_Now() - nes_at, no = nes_t->no, hit = 0;
	if (no == 64) {
		if (nes_sr & 1)
			n >>= 2, nes_at += 4 * n;
		else
			n = PPU_R1 & 0x18 && (PPU_Scanline < 240 || PPU_Scanline == SCAN_VBLANK_END);
		while (n) {
			if (nes_sr & 2)
				nes_sr &= 1, nes_count = nes_latch ? nes_latch | 1 : 0, n--;
			else if (!nes_count)
				nes_count = nes_latch, n = nes_latch ? n - 1 : 0;	// (a latch of 0: every clock the same)
			else {
				unsigned k = n < nes_count ? n : nes_count;
				nes_count -= k, n -= k;
			}
			hit |= !nes_count;
		}
	} else {
		nes_at += n;
		if (!(nes_ie & 0x80))
			return;
		if (no == 65)
			hit = nes_count && n >= nes_count, n = n < nes_count ? n : nes_count;
		else
			hit = n > nes_count;
		nes_count -= n;
	}
	if (hit && nes_ie & 1)
		IRQ_State |= 2;
}

// the board's power-on, from the mapper's init (Map0_Init: after InfoNES_SetupPPU's header name tables, before the
// 6502's reset vector is read), and its write, MapperWrite: a latch's 0 (no page gives one: a 74161 with /Clear tied
// high; emulators use 0); MMC1's registers 0 (nes_map) and a reset: Control $0C, the last 16K at $C000 (the page: every
// version "seems to reliably power on in the last bank"), one screen $2000; MMC3's all 0 (nes_map; the page: unspecified, but
// the last 8K at $E000), IRQs off, its views filled by R0's 0, the header's name tables until $A000; 206's R7 1: 32K then lies straight, as
// on its boards without banks (3407, 3417, 3451: submapper 1; their games write a normal board's banks all the same, says its page)
void (*nes_on(void))(uint16_t, uint8_t)
{
	if (nes_f & NES_MMC1) {
		nes_mmc1(0x8000, 0x80);
		return nes_mmc1;
	}
	if (nes_f & NES_MMC3) {
		nes_r[7] = nes_t->no == 206;
		nes_mmc3(0x8001, 0);
		return nes_mmc3;
	}
	if (nes_f & NES_LAT) {
		nes_mmc2(0xA000, 0);
		return nes_mmc2;
	}
	if (nes_f & NES_CNT) {
		nes_r[9] = nes_t->no == 65;		// (65's page: "on powerup $A000 = $01"; the others' give nothing: 0)
		nes_regs(nes_t->no == 69 ? 0xA000 : 0x8001, 0);
		return nes_regs;
	}
	nes_write(nes_t->ad << 8, 0);		// (each latch's own address)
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
	if (nes_narrow) {		// (key X: the narrow view's packer, below; the test: a line 8 cycles more, 3,692 to 3,700)
		nes_pack3(px, a, b);
		return;
	}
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
 The aspect view (nes_aspect, key Z: session.h; an experiment, branch zoom): the whole line, all 256 columns, two to a colour clock:
 128 of the 160, clocks 16-143, black beside them. No thirds: A's pixel i (clocks 16 + 2i, 17 + 2i) is the mean of px[4i .. 4i+3], B's, a
 clock on, of px[4i+2 .. 4i+5]; B's -1 and 63 are half in the black. Rounded, and B's code, as nes_pack's: (lum + 1) >> 1 of (sum + 2) >> 2
 is (sum + 6) >> 3, 8 -> 7. Any line of 256 greys in bits 0-3, 4-aligned: the Master System's too. From the right, so that the pair B
 shares with the byte after is at hand (black at first) and nothing past px is read. a and b 4-aligned: the black is four words
*/
uint8_t nes_aspect;

void NES_RAM(nes_pack2)(const uint16_t px[256], uint8_t a[40], uint8_t b[40])
{
	typedef uint32_t __attribute__((may_alias)) word;
	const word *p = (const word *)(px + 256);
	((word *)a)[0] = ((word *)a)[9] = ((word *)b)[0] = ((word *)b)[9] = 0;
	unsigned s4 = 0;
	for (int j = 36; j-- > 4; ) {
		uint32_t w3 = *--p & 0x000F000F, w2 = *--p & 0x000F000F, w1 = *--p & 0x000F000F, w0 = *--p & 0x000F000F;	// two columns each
		unsigned s3 = (uint16_t)(w3 + (w3 >> 16)), s2 = (uint16_t)(w2 + (w2 >> 16)), s1 = (uint16_t)(w1 + (w1 >> 16)), s0 = (uint16_t)(w0 + (w0 >> 16));
		unsigned h = (s1 + s2 + 6) >> 3, l = (s3 + s4 + 6) >> 3;
		a[j] = (s0 + s1 + 2) >> 2 << 4 | (s2 + s3 + 2) >> 2;
		b[j] = (h - (h >> 3)) << 4 | (l - (l >> 3));
		s4 = s0;
	}
	b[3] = (s4 + 6) >> 3;		// (30 at most: 4)
}

/*
 The narrow view (nes_narrow, key X: session.h; the picture study's way "e", 2026-12-28; a test build's): each field one colour clock wide
 at its pixel's middle, where nes_pack's is its two clocks' area. A's pixel i: a quarter of px[8+3i] and of px[10+3i], px[9+3i] whole,
 (p0 + 4 p1 + p2 + 3) / 6; B's, a clock on: three quarters of px[10+3i] and of px[11+3i], its code (p2 + p3 + 2) >> 2, 8 -> 7. The eye's
 mix on a clock is then the area of the two clocks round its middle: edges kept 0.59 of the ideal 160's for 0.49, no weight below 0 (no
 overshoot), every NES pixel counts the same; the price is flicker, 1.28 luminance steps RMS for 0.89 (a 1-pixel stroke may lie in A alone).
 No divide, the rounding an immediate: x / 6 is x * 43 >> 8 while x < 128 (x / 6 + x / 768), so A is (43 s + 129) >> 8, s at most 90 ((s +
 3) * 171 becomes 171 s + 513, a constant gcc loads inside the loop); B's code with its 8 -> 7 is (31 s + 92) >> 7 for s 0-30 (31 / 128, a
 hair under a quarter: s = 30 gives 1022 / 128, 7, and each step still falls on s = 2, 6 .. 26). Two pixels a word as nes_pack: 4 p1 is w0
 >> 14 (p0 falls off), 4 p4 << 16 is w2 << 18 (p5 falls off); B's sums keep p3 and p7 above bit 15, which the byte's store drops. B first
 and A back from B's end, so that neither loop holds the other's pointer in a low register (the other way round: 38 + 29): 29 + 33 = 62
 cycles a byte pair (nes_pack: 35 + 56 = 91), a line 2,563 for 3,692. Never inlined: nes_pack's own loops keep their registers. The
 model's bytes (the study's hip.py) on 200,000 random lines (tests/test_nes.c)
*/
uint8_t nes_narrow;

__attribute__((noinline)) void NES_RAM(nes_pack3)(const uint16_t px[256], uint8_t a[40], uint8_t b[40])
{
	const uint32_t __attribute__((may_alias)) *p = (const uint32_t *)(px + NES_X0);
	const uint32_t M = 0x000F000F;
	for (int j = 0; j < 40; j++, p += 3) {
		uint32_t w1 = p[1] & M, h = w1 + (w1 >> 16), l = ((p[2] & M) >> 16) + (p[3] & M);	// p2 + p3, p5 + p6
		b[j] = (31 * h + 92) >> 7 << 4 | (31 * l + 92) >> 7;
	}
	for (int j = 40; j--; ) {
		p -= 3;
		uint32_t w0 = p[0] & M, w1 = p[1] & M, w2 = p[2] & M;	// p0 | p1 << 16, p2 | p3 << 16, p4 | p5 << 16
		a[j] = (43 * ((uint16_t)(w0 + w1) + (w0 >> 14)) + 129) >> 8 << 4 | (43 * ((w1 + w2 + (w2 << 18)) >> 16) + 129) >> 8;
	}
}

// nes_sound's value to the player's level (nes_video.h); a line's, so in RAM for a session. nes_hp (key H: session.h): the mean's step
// in 64ths of the way, 1 or 4 (a multiplier: d stays whole in its register, four registers, no push; 22 cycles a sample to 27). m's scale
// is x 64 at either, so the key moves the corner and the level takes no step
uint8_t nes_hp = 1;

uint8_t NES_RAM(nes_level)(int32_t *m, int raw)
{
	int d = raw - (*m >> 6), v = 30 + (d * 5 >> 9);		// (60 / NES_RAW_FULL)
	*m += d * nes_hp;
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
		return "NES: mapper not supported";
	if (hdr[6] & 4)
		return "NES file has a trainer";
	unsigned p = hdr[4], c = hdr[5];
	if (!p || p & (p - 1) || p > (t->pm + 1u) << !(t->f & NES_P16) || !(t->f & (c ? NES_CROM : NES_CRAM)) || c & (c - 1) || c > t->cm + 1u)
		return "NES: ROM size wrong for mapper";
	if (len != 16 + p * 16384 + c * 8192)
		return "NES file is wrong size";
	return NULL;
}
