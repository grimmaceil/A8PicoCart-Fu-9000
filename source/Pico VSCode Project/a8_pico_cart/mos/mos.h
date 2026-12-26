/**
 * The core mos's parts (music.h's x is mos): mos_open.c reads a file's header, in flash, into the description mos; mos.c starts from it and
 * plays, in the overlay .ov_mos with its constants (mos_tab.h). mos_mod.c, in flash, makes a SAP of the Atari trackers' files. mos_wave.c has the
 * one table that stays in flash.
 */
#ifndef __MOS_H__
#define __MOS_H__

#include "../music.h"

const char *mos_open(uint8_t *ram, uint32_t n);		// SID (PSID, RSID), SAP, NSF, NSFe, the Atari trackers' files; ram: 65,536 bytes of it
void mos_song(int k), mos_play(int32_t *out, int n);
const char *mod6_open(void);		// an Atari tracker's file, by its name, into mos and mu
void mos_rate(void);				// the numbers that hang on mu.rate, at a song's start: at the first open the Atari's standard isn't known yet
void mod6_load(void);				// it and its player into the 64K: a SAP's machine from there on

enum { C64, ATARI, NES };								// mos.mach
// mos.flags. MORE: than one SID; STEREO: two POKEYs; KHZ15: a MD1's samples
enum { NTSC = 1, RSID = 2, M8580 = 4, MORE = 8, STEREO = 16, BANKED = 32, KHZ15 = 64 };

typedef struct {
	uint8_t *mem;			// the machine's 64K
	uint8_t mach, flags, type;	// type: SAP's letter
	uint8_t covox;			// SAP: the page of its four DACs, 0 none
	uint8_t bank[8];		// NSF: the 4K banks at the start
	uint16_t load, init, play, music;	// play 0: none (a PSID's interrupt handler, a SAP D's own loop)
	uint32_t data, end;		// the program's bytes in the file
	uint32_t clk;			// the machine's clock, Hz
	uint32_t cpq, qpc;		// (mos_rate) the machine's cycles a quarter line, 16.16; quarter lines a cycle, 0.24
	int frame, every;		// cycles a field of the machine; ... from one play call to the next (SAP, NSF)
	int fa, fb;				// SID: the filter's coefficient at cutoff 0, and a step's
	uint32_t apuk;			// NSF: a pulse's phase a quarter line at period 1, 1/16 of it
	uint16_t len[256];		// a song's seconds, where the file says
	uint8_t mod, pos[32];	// an Atari tracker's file (mos_mod.c's kinds + 1), 0 a SAP; where its songs begin
	uint16_t bug, smp;		// ... a MPT's bytes too many, a MD1's or MD2's samples' bytes
} mos_t;
extern mos_t mos;
extern const uint8_t mos_waves[4][1024];

// a byte of the file, 0 past its end: headers are read without a look at their size
static inline int mos_b(uint32_t p) { return p < mu.size ? *mu_at(p) : 0; }
static inline int mos_w(uint32_t p) { return mos_b(p) | mos_b(p + 1) << 8; }

#endif
