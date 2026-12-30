/* a78.h - Atari 7800, the Pico's side: the game's 6502, MARIA, the RIOT and the TIA's sound, and the field made of them for the real chips: ANTIC's
   window and the stream of register writes, the 5200's (a5200/: stream52.h, cpu52.h, core 1's loop). The game stays in the flash, read in place
   through the file's sector list. Plain C, no SDK: the tests build the same files.
   Design: docs/superpowers/specs/2026-12-28-atari7800-design.md. Licence: GPL-3 (LICENSE, UPSTREAM.md): it follows Pi7800 (Ivan Vettori). */
#ifndef A78_H
#define A78_H
#include "../a5200/types52.h"
#include "../savekey.h"

enum { B_RAM = 4, B_ROM4 = 8, B_ACT = 0x100, B_ABS = 0x200, B_SG = 2, B_P4000 = 1, B_P450 = 0x40 };	/* S.type: the .a78 header's bits 53-54 */

typedef struct {
	/* the 6502 (cpu52.h) */
	int x, lim, wl; u32 pc, nz; u8 a, xr, y, s, c, p;
	/* MARIA */
	u8 reg[32];					/* $20-$3F as written; palette n's colour c: reg[n * 4 + c] */
	u16 dll; u8 left, off, hole, wmode;	/* the zone's entry in the list of lists, its lines left, the row, holey DMA (bits 6, 5), the write mode */
	u8 pend, first, dli, nmi, vb, ws, newcol;	/* pend: the list of lists starts at the next line with DMA */
	int sl, nl, carry;			/* the line of the frame, the frame's lines, MARIA clocks the last instruction ran over */
	u32 lt, t0;					/* the clock at the line's start, at the 6502's first cycle in it; in MARIA's (4 a cycle; 454 a line) */
	/* the RIOT, the TIA's inputs */
	u8 swcha, swchb, in[16];
	u8 knob, own, dump, pot[4]; u32 tp;	/* paddles (vpad_paddles): the ports that had them; VBLANK's bit 7; INPT0-3's pots, 0 none; when the lines were let go */
	u8 tv, tsh, tread, stick, oa, da; u32 tt;	/* the timer: its value, 2^tsh cycles a tick, read since, started at; port A: the sticks, its output, its direction */
	/* the TIA's sound; POKEY's registers, the cartridge's: as written, which still have to go to the Atari's */
	struct { u8 c, f, v, n, b, p4, p5, d3, d31; u16 p9; } ch[2]; u8 lv[2], vo[2];	/* lv: the level POKEY's voice vo has */
	u8 pk[16]; u16 pkn;
	/* the board: its kind, where the file's bytes begin, 16K banks, the bank in the window; cartridge RAM */
	u16 type; u8 hdr, banks, bank;
	/* the field being made; the stream (stream52.h) */
	u8 chore, all, mute, en, car; int line, room, x0p, xj, oc, sx, wm; s16 rv[3]; ev_t ev[NEV];
	/* pointers last: what lies before them is the same on the PC and the Pico (the timing test moves it) */
	const u8 *b, *vs;			/* the 128 bytes the program is in: their address less the program's, their start (0: look again) */
	fld_t *f; u8 *o, *oe, *chp, *lp; const lmap_t *m;
	skey_t card;				/* the memory card on port 2 (a78_port) */
} a78_t;
extern a78_t S7;
#define NOW()	((S7.t0 >> 2) + ((S7.t0 & 3) + S7.x * 4 >> 2))		/* the clock, in cycles */
extern u8 ram7[0x1000], cram7[0x4000];	/* $1800-$27FF; the cartridge's at $4000 */
void a78_init(const u16 *list, uintptr_t base, u32 size);	/* power-on; S7's type, hdr and nl are set: the board, the first banks, the 6502 at its RESET */
void a78_field(fld_t *f);
void a78_port(u32 a, u32 v);	/* a write to SWCHA, SWACNT (a & 1), the TIA's VBLANK */
void a78_skip(void);

/* a78_pic.c: a line of MARIA's 160 cells (palette * 4 + colour, a byte each, 40 words) as the Atari shows it, col[] each cell's colour. out: 40 bytes of
   ANTIC mode pic_ir; pl[0, 256, 512, 768]: the players' bytes. ev: the writes it takes, from the free cycle t0 on; how many */
extern u8 col7[32], preg[16], pic_ir, pic_gen;	/* col7: a change counts pic_gen up. preg: COLBK, COLPF0-2, COLPM0-3, HPOSP0-3, SIZEP0-3 as they will be when the line is over; pic_ir: the line's ANTIC mode, 14 or 15 */
int pic_line(const u32 *cells, int mode, u8 *out, u8 *pl, ev_t *ev, int t0);
#define AT_START	__attribute__((noinline, section(".at_start")))	/* runs once, at a game's start: from flash (memmap_custom.ld), not in the overlay */
void pic_init(void); extern lmap_t mpic, mblk;	/* ANTIC's cycles: a drawn line's, a blank one's */
#endif
