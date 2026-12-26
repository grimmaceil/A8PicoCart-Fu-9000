/**
 * The core ay's parts (music.h's x is ay): the AY-3-8910's and YM2149's files that aren't a VGM. In flash: ay_open.c tells the files apart and reads the
 * Z80's, ym.c the register dumps, pt3.c plays the tracker's. In the overlay .ov_ay: ay.c, the chips (../vgm/ay.inc) and the dumps' player, and z80run.c,
 * the Z80 (../sms/sms_z80.c once more) with the Spectrum, the CPC and the MSX around it, and Konami's SCC.
 */
#ifndef __AY_H__
#define __AY_H__

#include "../music.h"

const char *ay_open(uint8_t *ram, uint32_t n);		// YM, VTX, PT3, AY, KSS
void ay_song(int k), ay_play(int32_t *out, int n);

enum { K_DUMP, K_PT3, K_Z80 };
typedef struct {				// what the file is: ay_open's
	uint8_t kind, chips, hz;	// frames a second (a dump's may be up to 1000: rate)
	uint32_t clk, rate;			// the chip's clock, Hz
	// a dump
	uint8_t *pk;				// its columns packed again, and its drums, two 4-bit levels a byte
	uint32_t frames, base, by, col[16], dr[32], dl[32];		// base, by, inc: a plain file's, read in place: register c of frame f is at base + f * inc + c * by
	uint8_t cols, inc, five, drums;		// five: YM5's effects, not YM6's; inc 0: packed
	// the Z80's
	uint8_t *mem, msx, cpc, bank0, banks, bank8, ram;		// its 64K; the machine; the MSX's banks, from number bank0 on; bank8: of 8K, not 16K; ram: no banks, no SCC
	uint32_t data, per;			// where in the file the first bank is; clocks between interrupts
	uint16_t init, play, sp, regs;	// AF and the others at the start
} ayf_t;
extern ayf_t af;
static inline uint32_t ay_rd(uint32_t pos) { return pos < mu.size ? *mu_at(pos) : 0; }

const char *ym_open(uint8_t *ram, uint32_t n), *pt3_open(void);
void ay_load(int k);			// tune k into the Z80's memory, mu's title and length
void pt3_song(void);
int pt3_frame(int c, uint8_t *r);		// chip c's registers for the next 50th; r[13] 255: not written. Bit 0: a fourth row began; 1: the list is over
void z80_song(int k), z80_field(int e);		// the field up to tick e
extern uint8_t ay_beat;
uint32_t ay_reg(int r);

// ay.c's, for z80run.c: at the Z80's clock t of this field
#define T_TICK	(af.cpc ? 5 : 4)		// a tick is 8 of the chip's clocks, 16 of the Z80's; the CPC's Z80 has 4 for the chip's 1
void ay_port(int t, int r, int v);
void ay_level(int t, int v, int l);		// voice v of mu.wave, the beeper or one of the SCC's: its level is l now

#endif
