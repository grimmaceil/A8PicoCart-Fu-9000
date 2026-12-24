/**
 * The NES cartridge's pure C side, no SDK (nes_video.c), and the C interface
 * between the emulator's platform code (nes/nes_port.cpp, C++) and the
 * firmware (session.c) or the host test (tests/nes/nes_host.cpp).
 *
 * Design: docs/superpowers/specs/2026-12-19-nes-grey-first-build-design.md.
 */
#ifndef __NES_VIDEO_H__
#define __NES_VIDEO_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// called by nes_port.cpp; defined in session.c (firmware) and tests/nes/nes_host.cpp (host)
void *nes_alloc(unsigned n);				// the emulator's RAM, from cart_ram; never freed
void nes_line(int y, const uint16_t *px);	// a drawn NES line (y nes_y0 on, below), 256 grey levels 0-15 (bit 15: backdrop mark)
void nes_line2(int y, const uint16_t *px);	// ... the same line while nes_aspect is set (nes_pack2)
void nes_sound(int raw);					// one sample a NES scan line: upstream's mix weights, no DC blocker
int  nes_frame(uint8_t pad[2], int drawn);	// once a NES frame: publishes a field, waits for room; 1 = quit
// called by the firmware; defined in nes_port.cpp
int  nes_start(const uint8_t hdr[16], const uint16_t *list, uintptr_t base);
											// hdr: the file's first 16 bytes; list[k]: file sector k's (512 bytes) slot, at base + list[k] * 512
											// (the cart's form: the flash map's entry, bigcart_feed's list). 0 ok
void nes_main(void);						// InfoNES_Cycle(): returns when nes_frame returned 1
// The picture, sound and line set (Task C1): what runs every NES scan line apart from the 6502, InfoNES_Cycle and
// InfoNES_HSync down to nes_pack and nes_level, from RAM in a NES session. In flash it and step() pushed each other
// out of the 16K cache (v0.0.14 on the 800: 21,925 misses a drawn frame, ~56 cycles each). A function joins it by its
// section, as upstream's __not_in_flash_func did (InfoNES's UPSTREAM.md, edits 1 and 13): memmap_custom.ld's
// .nes_ram, past .bss, which game_open copies in (ov_load) before any of it runs. Calls out of the set go through the
// linker's veneers; the host runs it where it lies
#define NES_RAM(f)	__attribute__((section(".nes_ram." #f))) f
// the program ROM read in place (the flat view, nes_video.c); defined in nes_video.c, read by K6502_rw.h (which includes
// nes_video.h): the byte at CPU address a ($8000-$FFFF) is *(const uint8_t *)(nes_prg[((a - 0x7FF0) >> 9) + (a >> 13)] + a)
extern uintptr_t nes_prg[72];
// the graphics read in place, the same way (nes_video.c, Task D2): the PPU's eight 1K slots of three words, ROM in
// flash or the cartridge's graphics RAM (PPURAM), one view for both; read by InfoNES.cpp's picture code and K6502_rw.h's
// $2007. Tile ch (0-255) of pattern table t: its 16 bytes (plane 0's rows 0-7, then plane 1's) at NES_TILE(ch, 12 * t),
// the index 3 x slot + run, the word less the tile's offset in its 4K table (in InfoNES_DrawLine's tile loop 23 cycles
// with its three stack loads against PPUBANK's 22, the loop 113 a tile against 112: Task D2's report; and the misses).
// PPU address a (below $2000): its byte at NES_PPU(a), the index from a >> 4 as NES_TILE's (K6502_rw.h's $2007 read
// and write, tests/test_nes.c)
extern uintptr_t nes_chr[24];
#define NES_TILE(ch, t12)	((const uint8_t *)(nes_chr[(((ch) + 1) >> 5) + ((ch) >> 6) + (t12)] + ((ch) << 4)))
#define NES_PPU(a)			((uint8_t *)(nes_chr[((((a) >> 4) + 1) >> 5) + ((a) >> 10)] + ((a) & 0xFFF)))
// The cartridge (nes_video.c, Tasks D3-D5): its board's type from the header (nes_types: most of them one latch;
// 1: MMC1's serial port; 4: MMC3's registers), over the file's sector list (nes_start's). nes_map takes the type, the list
// and, for a board with graphics RAM, vram (PPURAM's first 8K, which the graphics view's words then point into); it
// fills no word: the mapper's init (Map0_Init, inside InfoNES_Reset after the name tables' setup) calls nes_on, the
// board's power-on, which fills the views and returns the board's write: MapperWrite, a 6502 write to $8000-$FFFF
// (K6502_rw.h), the banks, each slot whose bank changed refilled from the list, and the name tables where the board
// sets them. nes_f: the row's flags (nes_video.c's nes_types) and the header's four screens; the
// 6502 core reads NES_MMC1 (K6502_rw.h: a read-modify-write passes MMC1 its old value), Map0_Init NES_MMC3 (MapperHSync is
// nes_hsync, MMC3's scan line counter) and NES_LOW (a latch below $8000: the board's write is MapperSram, a write to
// $6000-$7FFF, and MapperApu, one to $4018-$5FFF, too), NES_LAT (MMC2, MMC4: tiles $FD and $FE the picture fetches go to nes_fetch) and
// NES_CNT (a counter of the 6502's cycles: MapperHSync is nes_cycles); it and NES_LEN: a frame as long as the chip's
// (InfoNES's own is 88 cycles longer). NES_SWAP: mapper 232's submapper 1
enum { NES_P16 = 1, NES_CROM = 2, NES_CRAM = 4, NES_ONE = 8, NES_MMC1 = 16, NES_MMC3 = 32, NES_4SCR = 64, NES_LOW = 128, NES_LAT = 256,
	NES_CNT = 512, NES_LEN = 1024, NES_SWAP = 2048 };
extern uint16_t nes_f;
// bit n: graphics slot n shows graphics RAM, so a $2007 write to it is stored (K6502_rw.h): all or none, but a board with both
// (mapper 119)
extern uint8_t nes_wr;
void nes_map(const uint8_t hdr[16], const uint16_t *list, uintptr_t base, uintptr_t vram);
void (*nes_on(void))(uint16_t a, uint8_t v);
void nes_hsync(void);
void nes_fetch(uint16_t a);
void nes_cycles(void);
void InfoNES_Mirroring(int nType);	// InfoNES.cpp's name tables, its numbers (0 horizontal, 1 vertical, 2 one screen
									// $2400, 3 one screen $2000, 4 four): C linkage for nes_video.c (UPSTREAM.md edit 14)
void InfoNES_GetSprHitY(void);		// its line of sprite 0's hit, from the scroll, name tables and sprites as they are now (edit 21)

// the picture, the sound and the file, as the Atari side takes them (nes_video.c; the pads: vpad.h); the sizes here,
// the places in cart_ram in arena.h (firmware only: it needs ff.h)
#define NES_HEAP		26920		// nes_alloc's bytes: RAM 2,048, SRAM 8,192, PPURAM 16,384, SPRRAM 256, the sound's 5 x 8
#define NES_FILE_MAX	1048592		// 16 + 1 MB: every game of the owner's folder but Action 52 (the mapper design's survey)
#define NES_SECTORS		2049		// its 512-byte file sectors: the list's entries (2 bytes each: 4,098, arena.h's AR_NES_SEC)
#define NES_X0			8			// the first NES column shown (240 of 256)
// The picture one to one (Task P2): NES line y on scan line y + 8, NTSC's lines 8-231 (224, what an NTSC TV showed:
// scan lines 16-239, centred), PAL's 0-238 (239: scan lines 8-246, ANTIC's 8-247 less 247, which mustn't be mode F
// while playfield DMA stays on: HRM 4.6). 224 lines of 40 bytes don't fit an 8K window, so a field is two of the
// ring's slots: its top (the 8K window: NES lines 0-191, records 0-NES_SPLIT) and its bottom (192-238 in a view of
// its own, the field's records NES_SPLIT + 1 on), where the 6502's VID_FIELD in scan line 199 takes core 1
extern uint8_t nes_y0, nes_ny;		// InfoNES's drawn lines, nes_y0 to nes_y0 + nes_ny - 1: 8, 224 until nes_dlist's (PAL 0, 239)
#define NES_SPLIT		200			// the bottom slot's first scan line (NES 192), both standards
#define NES_BOT_AT		0x16B8		// a bottom view's first byte ANTIC reads ($B6B8, NES 192); its block (NES_BOT_SIZE) from there
#define NES_BOT_SIZE	(0x2000 - NES_BOT_AT)	// 2,376: 47 lines, 1,880, and the player's $BE10-$BFFF, 496 (a RESET may find it shown)
#define NES_DL_AT		0x1E10		// the display list in a view ($BE10; nplayer.asm leaves it zeros)
#define NES_DL_MAX		248			// PAL's list (NTSC's 234)
// NES line y's 40 bytes in its view (from $A000): 0-101 at $A000, 102-191 at $B000 (the top view's 4K halves: ANTIC's
// counter can't cross $B000), 192-238 at $B6B8 (the bottom view's)
#define NES_AT(y)		((y) < 102 ? (y) * 40 : (y) < 192 ? 0x1000 + ((y) - 102) * 40 : NES_BOT_AT + ((y) - 192) * 40)
int  nes_dlist(uint8_t d[NES_DL_MAX], int pal);	// the machine's display list into d, its length (234 NTSC, 248 PAL); sets
									// nes_y0, nes_ny to match
extern const uint8_t nes_grey[64];	// NES colour -> luminance 0-15
void nes_pack(const uint16_t px[256], uint8_t a[40], uint8_t b[40]);	// field A: GTIA 9 nibbles; field B: GTIA 10 codes
void nes_pack2(const uint16_t px[256], uint8_t a[40], uint8_t b[40]);	// ... of columns 48-207, one a colour clock: the aspect view
extern uint8_t nes_aspect;			// 1: the aspect view. Read a drawn line (InfoNES_HSyncDraw, sms_main), so it changes only between pictures (ns_frame: Z)
// nes_sound's value to the player's level 0-60, 30 the rest: less its running mean m (x 64; 0 at a session's start),
// 1/64 of the way a sample: a high-pass at 39 Hz, for the console's (its output has no DC). DPCM's level is an offset
// under every voice: without it Super Mario Bros 3's passed the whole scale and took the music with it (39% of its
// frames lost over 40% of their swing, World 1-1 on the host; now 3%, Super Mario Bros / Duck Hunt 4 -> 0, Contra
// 6 -> 0, the others 0). Full scale NES_RAW_FULL (6,144 = 60 levels: x 5 >> 9), louder capped (SMB3 1.2% of samples)
#define NES_RAW_FULL	6144
uint8_t nes_level(int32_t *m, int raw);
const char *nes_check(const uint8_t hdr[16], unsigned len);	// the file's first 16 bytes and its size: NULL ok, else the menu's
									// message (<= 31 characters); the types and their sizes: nes_video.c's nes_types
// /NESTIME.TXT's split (the measuring build, v0.0.10): a frame's sums, apart for frames drawn and not. The flash cache's
// misses (XIP_CTRL's counters, session.h's ns_frame) and a frame's time in parts by the 1 us timer, each mark taking
// the time since the last into its part (session.h's ns_mark; nes_mark from the emulator): the 6502 and the rest
// (the frame less the others), the sound (InfoNES_pAPUHsync, marked around its call in InfoNES.cpp), the picture
// (InfoNES_PreDrawLine to InfoNES_PostDrawLine: InfoNES_DrawLine), nes_pack (ns_line), the wait (ns_frame's for the
// ring's room, which also covers the windows: not in the busy time). The four before the wait add up to the frame's
// busy time
enum { NES_MISS, NES_CPU, NES_SOUND, NES_PIC, NES_PACK, NES_WAIT, NES_SUMS };
void nes_mark(int part);			// the emulator's mark (InfoNES.cpp, nes_port.cpp; defined beside nes_line): the time since
									// the last mark into part (NES_CPU or NES_SOUND)
typedef struct { uint32_t n, sum[NES_SUMS]; } nes_split_t;	// frames, the sums (NES_MISS misses, the parts us)
typedef struct { uint32_t n, sum, min, max, hist[33]; nes_split_t s[2]; } nes_time_t;	// busy us; hist[k]: frames of k to
									// k+1 ms, [32] the rest; s[1] the split of frames drawn, s[0] of frames not
void nes_time_add(nes_time_t *t, uint32_t us);
#define NES_TIME_TEXT	928			// nes_time_text's n: its text is 903 characters at most (every number 10 digits)
int  nes_time_text(const char *name, const nes_time_t *t, uint32_t fields, uint32_t underruns, char *buf, int n);	// name: the
									// machine's, 3 characters at most (session.c: NES, GB, A26; GB's and A26's frames all drawn, their busy time all NES_CPU)

#ifdef __cplusplus
}
#endif

#endif
