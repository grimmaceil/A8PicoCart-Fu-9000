/**
 * The core gbs's parts (music.h's x is gbs): gbs_open.c reads a file's header, in flash, into the description gbs; gbs.c starts from it and
 * plays, in the overlay .ov_gbs with its constants. The processor and the sound are the Game Boy core's, gb/peanut_gb.h and gb/gb_apu.c, compiled
 * a second time inside gbs.c; gbs_mem.h is the machine round them.
 */
#ifndef __GBS_H__
#define __GBS_H__

#include "../music.h"

const char *gbs_open(uint8_t *ram, uint32_t n);		// GBS, version 1; ram: GBS_RAM bytes of it, less than 64K
void gbs_song(int k), gbs_play(int32_t *out, int n);

#define GBS_LOAD	0x200		// a file loads here at the lowest (the format says $400): the 512 bytes below it are gbs_mem.h's own
#define GBS_POOL	95			// the ROM's pieces of 512 bytes in RAM at a time
// ram: the pool, 4 bytes for it to move in, the RAM of $A000-$DFFF
#define GBS_RAM_AT	(GBS_POOL * 512 + 4)
#define GBS_RAM		(GBS_RAM_AT + 0x4000)

typedef struct {
	uint8_t *mem;				// ram
	uint16_t load, init, play, sp;
	uint8_t tma, tac;			// the play calls' rate: bit 2 of tac the timer's, else the VBlank's; bit 7: at the Color's double speed
	uint8_t last, mask;			// the file's last ROM bank; a bank number's bits that count
} gbs_t;
extern gbs_t gbs;

#endif
