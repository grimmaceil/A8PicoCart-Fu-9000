/* a5200.h - a 5200 game's session: the field, as core 0 makes it and core 1 serves it (cart_engines.h, emulate_a52), and session.c's two calls.
   Design: docs/superpowers/specs/2026-12-26-atari5200-design.md */
#ifndef A5200_H
#define A5200_H
#include <stdint.h>
#define WINSZ	0x3C00		/* ANTIC's part of the window */
#define NPIECE	48			/* a field's stream, most: pieces of a page, shown at $BE00 (even) and $BF00 (odd) in turn, an even number of them */
#define A52_RAM	__attribute__((section(".a52_run")))	/* core 1's: in the core's RAM set (memmap_custom.ld, .ov_a52), by a name no other set takes */
typedef struct fld {
	uint8_t win[WINSZ];		/* $8000; first: core 1's pointer to a field is its window's */
	uint8_t code[512];		/* $BC00: the player's (a5player.asm), the same in every field; its second page $D5xx's too */
	uint8_t str[NPIECE*256];	/* an odd piece ends in the 64 fixed bytes, $BFC0-$BFFF: the slide, the wait for line 0, the cartridge's header */
	struct fld *next;		/* the one after it, itself until that is made: then it is shown again */
	uint8_t *pg[32];		/* $A000-$BFFF by pages; the last two walk through str, core 1's alone */
} fld_t;
extern fld_t *volatile a52_f;			/* the one core 1 shows */
extern volatile uint8_t a52_raw[16];	/* the 6502's writes to $D5E0-$D5EF: vpad.h's RAW_*, then A5_GO */
const char *a52_open(const uint16_t *l, uintptr_t b, uint32_t size);	/* l: the file's sector list; 0, or the menu's message */
void a52_main(void);
#endif
