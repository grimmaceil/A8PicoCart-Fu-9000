/* session52.h - core 0's side of a session on the Atari's own chips, as text for a5200/a52_open.c and a7800/a78_open.c (calls through pointers tests/stack_room.sh can't follow): the
   keys, the loop. The includer has S (mute, all, chore), PORTS, inputs(), and LATE, before a field is made */
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "../a5player.h"
extern volatile uint8_t vid_quit_req;	/* atari_cart.c's: the 6502 is back in its RAM, the menu next */
#ifndef LATE
#define LATE
#endif
static vpad_t pad[2]; static u8 kd;

/* a key newly down (0xFF: none), and what every console's keys do at once: S changes the two ports over, P is the pause's */
static int key(void)
{
	int q = a52_raw[RAW_SKSTAT] & 4 ? 0xFF : a52_raw[RAW_KBCODE] & 0x3F, k = q != kd ? q : 0xFF;
	kd = q;
	if (k == 0x3E) vpad_set(k, pad), PORTS;
	if (k == 0x0A) S.mute ^= 1;
	return k;
}

static int inputs(void);
/* until the menu has the 6502 again. A field is made while core 1 shows the other, and handed over by the other's next; core 1's take of it (a52_f)
   frees that one. Late: the old field is shown again, whole. That is the pause too (P, as in every console: a quarter of the games
   do nothing on the controller's PAUSE, SELECT here): one more field, with every register and no volume, stays until P or ESC. It must be one that reads
   the Atari's inputs, or the P would never be seen (a game's own writes may take those lines: then the next); the last of them, POT3, ends a field */
static inline __attribute__((always_inline)) void session(void field(fld_t *))
{
	for (u32 n = 1; ; n++) {
		fld_t *f = &fl[n & 1]; int end = 0;
		while (a52_f == f && !vid_quit_req) __wfe();
		if (S.mute) { S.all = 1;						/* (the game's volumes again, if it goes on) */
			while (S.mute && S.chore == NCHORE && !end && !vid_quit_req) {
				a52_raw[RAW_POT0 + 3] = 0xFF; while (a52_raw[RAW_POT0 + 3] == 0xFF && !vid_quit_req) __wfe();
				end = key() == 0x1C; } }
		if (vid_quit_req) return;
		if (a52_raw[10]) {				/* A5_GO: the player is at go, so the RAM under the window is filled (a5player.asm, fill). Nothing writes that RAM while the cartridge is on,
			and it stays on from here to the session's end: start's JMP fill, the 3 bytes before go, becomes JMP go in both fields. A RESET then finds the cartridge on the bus
			all through (a second RESET in a fill's 110 ms left it off for good: Memo Pad until the cart's button), and its picture is back 110 ms sooner */
			a52_raw[10] = 0; S.all = 1;
			for (int i = 0; i < 2; i++) fl[i].code[A5_GO - A5_START - 2] = A5_GO & 255, fl[i].code[A5_GO - A5_START - 1] = A5_GO >> 8; }
		end |= inputs(); S.all |= S.mute; LATE;
		f->next = f; field(f);
		if (end) f->str[0] = 0x4C, f->str[1] = A5_GONE & 255, f->str[2] = A5_GONE >> 8;
		__dmb(); fl[~n & 1].next = f;
	}
}
