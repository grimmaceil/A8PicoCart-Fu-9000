/* a52.h - Atari 5200, the Pico's side: the game's 6502, what it can see of ANTIC, GTIA and POKEY, and the field made of it for the real chips:
   the window ($8000-$BFFF: display list, players, screen bytes, character sets, as ANTIC fetched them) and the stream (6502 code: every register
   write at the game's own cycle). Plain C, no SDK: tests/a5200 builds the same files.
   Design: docs/superpowers/specs/2026-12-26-atari5200-design.md. */
#ifndef A52_H
#define A52_H
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16;

#define WINSZ	0x3C00		/* ANTIC's part of the window */
#define NPIECE	48			/* a field's stream, most: pieces of a page, shown at $BE00 (even) and $BF00 (odd) in turn, an even number of them */
#define NCHORE	14
typedef struct fld {		/* what the cart shows of one field; core 1 (emulate_a52) reads it by these places */
	struct fld *next;		/* the one after it, itself until that is made: then it is shown again */
	u8 *pg[32];				/* $A000-$BFFF by pages; the last two walk through str, core 1's alone */
	u8 win[WINSZ];			/* $8000 */
	u8 code[512];			/* $BC00: the player's (a5player.asm), the same in every field */
	u8 str[NPIECE*256];		/* an odd piece ends in the 64 fixed bytes, $BFC0-$BFFF: the slide, the wait for line 0, the cartridge's header */
} fld_t;

typedef struct {			/* a line's cycles: the CPU's n-th free cycle <-> ANTIC's cycle */
	u8 c[128];				/* free cycle -> cycle */
	u8 a4, a6, a12, a106, a107, a114;	/* cycle -> free cycle */
} lmap_t;

typedef struct { s16 x; u8 r, v; } ev_t;	/* a register write, done with the free cycle x of its line: r 0-31 GTIA, 32-47 ANTIC, 48-63 POKEY */
#define NEV 64

typedef struct {
	/* the 6502 */
	int x, lim, wl; u32 pc, nz; u8 a, xr, y, s, c, p, irq, dly;
	/* ANTIC */
	const lmap_t *m; int line; u8 halt, dlyw, dmactl, chactl, hscrol, vscrol, pmbase, chbase, nmien, nmist, dmad, dmav;
	u8 ir, mode, dctr, last, need_dl, voff, vflag, nojvb, need_load, lmsok; u16 dl, sa;
	/* GTIA */
	u8 hpos[8], size[5], graf[5], vdelay, gractl, prior, conmask, consol, trig[4], tlatch[4]; u8 pf[8], pl[8]; u8 colon, pfok, nob; s16 colx, hitx; struct { u32 b; s16 x; u8 n, id; } ob[16];
	/* POKEY */
	u8 pot[8], irqen, irqst, skctl, skstat, kbcode, audctl, audf[4], pend; u16 potl; u32 rnd; int div[4], dmax[4], at, ph15;
	/* the field being made */
	fld_t *f; u8 *lp, *sp, *ln; u16 chtop; u8 dirty[16], chs[64], *chp; u8 last_[64]; int x0p, xj; u8 chore;
	/* the stream */
	u8 *o, *oe; int oc, sx, wm; s16 rv[3]; ev_t ev[NEV]; u8 en, car;
	u32 P[4][8];			/* a line's playfield, a bit a colour clock from HPOS 32: PF0-PF3 */
	u8 all;					/* 1: the next field sends every register (START, RESET) */
	u8 state; const u8 *img;	/* Bounty Bob's banks: which are in, the eight's start */
} a52_t;
extern a52_t S;
extern u8 mem[0xC000];		/* RAM 0-$3FFF, the cartridge $4000-$BFFF */
extern u8 bios[0x800];
extern const u8 poly17[], poly9[]; extern const lmap_t lmaps[];	/* a52_tab.c */
void a52_init(void);
void a52_field(fld_t *f);
extern u8 fixed[64];		/* $BFC0-$BFFF */
#endif
