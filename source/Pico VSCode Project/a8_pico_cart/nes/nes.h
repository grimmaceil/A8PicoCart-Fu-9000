/* nes.h - the NES, the Pico's side: the game's 6502 (a5200/cpu52.h), the picture chip by lines, the five voices, the pads. The game stays in the flash, read in
   place through the boards' views (../nes_video.h), which also says what the firmware and the tests call. Plain C, no SDK: the tests build the same files.
   Written from the NESdev wiki's pages (https://www.nesdev.org/wiki/), named at each part. This fork's own, MIT (the repository's LICENSE).
   Design: docs/superpowers/specs/2026-12-30-nes-core-design.md */
#ifndef NES_H
#define NES_H
#include "../nes_video.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8;
#ifdef __cplusplus
extern "C" {
#endif
#define NOINL	__attribute__((noinline))
#define NES_START(f)	__attribute__((noinline, section(".at_start"))) f		/* runs once, at a game's start: from flash (memmap_custom.ld) */
#define NEVER	(1 << 28)

typedef struct {
	/* the 6502 (cpu52.h). x: its cycle in the line; irq: who asks, 1 the frame counter, 2 the sample channel, 4 the board */
	int x, lim, wl; u32 pc, nz; u8 a, xr, y, s, c, p, irq, nmi;
	const u8 *b, *vs, *ve;		/* the piece the program is in: its bytes' address less the program's, its first byte, the last an instruction may start at, and one (0: look again) */
	/* the time. A line starts fr dots (0-2) after its cycle 0 and has n cycles; ev: the cycle an interrupt is due at; stall: cycles the sample channel took */
	int n, fr, ev, stall; u32 t0;	/* t0: the 6502's clock at the line's cycle 0 */
	/* the picture chip (PPU registers, PPU scrolling) */
	u16 v, t; u8 r0, r1, st, w, fine, io, rb, oa;	/* $2000, $2001, $2002's flags, the write toggle, fine x, the bus, $2007's buffer, $2003 */
	int sl, hit, hd;			/* the line, 0-261; the dot of sprite 0's hit (NOHIT: none), of the line's end (hblank) */
	u8 vis, dl, hb, draw, k, kn, od, pd;	/* a line that is fetched; ... and drawn; its end is done; a frame that is drawn; tiles drawn, of how many; OAM, palette changed */
	u8 ns, h, odd, bus; int ov; u32 lf, *dp;	/* the next line's sprites, their height; drawing at an odd fine x, its last pixel; the line with a ninth sprite; where the next tile goes */
	const u8 *nt[4];			/* the name tables */
	void (*wr)(uint16_t, uint8_t);	/* the board's write */
	u16 old; u8 strobe, rd[2]; u32 sh[2]; u8 knob, vb;	/* old: 256 + a read-modify-write's old value; sh: the pads as the strobe took them; vb: the blank's start was read (io_rd) */
	u8 pal[32]; u32 sp[8];		/* a sprite: 8 pixels of 2 bits, its attributes << 16, its x << 24 */
} nes_core_t;
extern nes_core_t NS;
extern u32 nes_pad[2];			/* the pads: bits 0-7 the buttons as a game shifts them out, 8-31 Arkanoid's knob (frame) */
#define NOHIT	999
extern u8 nes_ram[0x800], nes_wram[0x2000], nes_vram[0x3000], nes_oam[256];	/* nes_vram: the cartridge's graphics RAM, then the name tables' 4K */
u32 nes_fb(u32 a);				/* a byte as the 6502 sees it, nothing touched */

/* apu.c: the voices up to the 6502's cycle NS.x; a write to $4000-$4017, a read of $4015; the line is over: its sample; cycles from now to the next interrupt */
void apu_run(void); void apu_wr(u32 r, u32 v); u32 apu_rd(void); void apu_line(void); int apu_due(void); void apu_init(void);
typedef struct { u8 r0, r1, len, on, start, div, dec, pos, swd, swr, v; u16 t; int c; } pulse_t;	/* v: the volume it gives now; c: cycles left in its step */
typedef struct {
	int at, seq; u8 i, r17;			/* the line's cycle the voices are at; the frame counter: cycles to its next step, which, $4017 */
	int off;						/* where the samples' zero is, x 67 x 256 (apu_wr, $4011) */
	u32 sp, st, sn, sd;				/* the line's sums, level x cycles: both pulses, the triangle (halves), the noise, the samples */
	pulse_t p[2];
	struct { u8 r8, len, on, lin, rel, pos; u16 t; int c; } tr;
	struct { u8 r0, re, len, on, start, div, dec, v; u16 sr; int c; } no;
	struct { u8 r10, r12, r13, lvl, sh, bits, sil, buf, full; u16 ad, left, rate; int c; u32 wt; } dm;	/* wt: when $4011 was last written */
} apu_t;
extern apu_t AP;
#ifdef __cplusplus
}
#endif
#endif
